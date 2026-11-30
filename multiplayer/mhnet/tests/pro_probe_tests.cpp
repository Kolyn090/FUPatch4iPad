#include "pro_probe.hpp"
#include "pdp_capture_fixture.hpp"
#include "hall_probe_fixture.hpp"
#include "hall_announce.hpp"
#include "mhnet/room.hpp"
#include "fake_transport.hpp"
#include "loopback_control_fixture.hpp"
#include <algorithm>
#include <cerrno>
#include <limits>
#include <sstream>
#include <functional>
#include <unistd.h>
using namespace mhnet;
namespace {
class Clock final : public probe::Runtime {
public:
    TransportTime time{1000}, cancel_at{std::numeric_limits<TransportTime>::max()};
    TransportTime jump_at{std::numeric_limits<TransportTime>::max()}, jump_by{}; // One-shot delayed scheduler tick.
    std::size_t waits{}, idle_waits{}; Status wait_status{Status::ok}, idle_wait_status{Status::ok};
    TransportTime idle_elapsed{}, cancel_idle_after{std::numeric_limits<TransportTime>::max()};
    unsigned maximum_idle_wait{}; const unsigned* live_resources{};
    bool idle_invariant_failed{}, freeze_idle{}, reverse_idle{};
    std::optional<TransportTime> cancel_after_idle_finished{}; unsigned checks_after_finish{};
    TransportTime now() noexcept override { return time; }
    bool cancelled() noexcept override {
        if(cancel_after_idle_finished && idle_elapsed>=*cancel_after_idle_finished && ++checks_after_finish>1) return true;
        return time>=cancel_at;
    }
    int error() const noexcept override { return wait_status==Status::ok && idle_wait_status==Status::ok?0:EIO; }
    Status wait(ControlSocketView view,unsigned max) noexcept override {
        ++waits; const auto elapsed=std::min(max,10U);
        if(view.phase==ControlSocketPhase::idle && view.opened>0) {
            ++idle_waits; maximum_idle_wait=std::max(maximum_idle_wait,max);
            if(view.token.descriptor>=0 || view.opened!=view.confirmed_closes || (live_resources && *live_resources)) idle_invariant_failed=true;
            if(reverse_idle) --time; else if(!freeze_idle) { time+=elapsed; idle_elapsed+=elapsed; }
            if(idle_elapsed>=cancel_idle_after) cancel_at=time;
            return idle_wait_status;
        }
        time+=elapsed;
        if(time>=jump_at) { time+=jump_by; jump_at=std::numeric_limits<TransportTime>::max(); }
        return wait_status;
    }
};
// No OS sockets. Independent scripted wire expectations reused from the Stage 4B.1 fixture.
std::size_t opened_total{}, close_total{}, live_total{}, duplicate_total{};
class Server final : public ControlSocketSyscalls {
public:
    enum class Mode { success, empty_scan, reject_join, eof, refused, stalled, scan_timeout, join_timeout, uncertain_close };
    Mode mode{Mode::success}; unsigned opened{}, closes{}, live{}, duplicates{}, logins{}, scans{}, joins{}, pings{}, leaves{};
    std::size_t send_chunk{7}, receive_chunk{3}; bool would_block{}, early_peer{true};
    std::array<std::uint8_t,8192> history{}, responses{}; std::size_t history_size{}, response_begin{}, response_end{}, record_begin{}, expected_size{144};
    bool logged{}, group{}, protocol_error{};
    Clock* clock{}; std::array<TransportTime,2> opened_at{},closed_at{};
    unsigned binds{}, connects{}, order{}, bind_order{}, connect_order{}; int bind_error{};
    std::optional<TransportEndpoint> bound_source{}; std::optional<Ipv4Address> reported_source{};
    bool missing_group{}, ambiguous_group{}, duplicate_scan{}, duplicate_peer{}, peers_after_bssid{}, first_cycle_only{}, remove_peer{}, drop_after_join{}, wrong_bssid{}, combined_removal{}; int departure_error{};
    ProBytes join_peers{test::peer_bytes()}; bool deferred{}, removed{}, dropped{}; TransportTime joined_at{};
    ~Server() override { opened_total+=opened; close_total+=closes; live_total+=live; duplicate_total+=duplicates; }
    SocketCall open() noexcept override { if(clock && opened<opened_at.size()) opened_at[opened]=clock->time; ++opened; ++live; logged=group=false; response_begin=response_end=0; record_begin=history_size; expected_size=144; return {42,0}; }
    SocketCall nonblocking(int) noexcept override { return {0,0}; }
    SocketCall close_on_exec(int) noexcept override { return {0,0}; }
    SocketCall no_sigpipe(int) noexcept override { return {0,0}; }
    SocketCall bind(int,TransportEndpoint endpoint) noexcept override {
        ++binds; bind_order=++order; bound_source=endpoint; return bind_error?SocketCall{-1,bind_error}:SocketCall{0,0};
    }
    SocketCall connect(int,TransportEndpoint) noexcept override { ++connects; connect_order=++order; return {-1,EINPROGRESS}; }
    std::function<void()> on_poll{};
    SocketCall poll(int,bool read,bool write,SocketReady& out) noexcept override {
        if(on_poll) on_poll();
        if(group && clock && clock->time>=joined_at+50 && !deferred && peers_after_bssid) { queue(join_peers); if(combined_removal) queue(test::disconnect_bytes()); deferred=true; }
        if(group && clock && clock->time>=joined_at+100 && !removed && remove_peer) { queue(test::disconnect_bytes()); removed=true; }
        if(group && clock && clock->time>=joined_at+100 && drop_after_join) dropped=true;
        out={read&&(response_begin<response_end||dropped||(logged&&mode==Mode::eof)||(joins && mode==Mode::reject_join)),write&&mode!=Mode::stalled,false,false}; return {1,0};
    }
    SocketCall socket_error(int) noexcept override { return {mode==Mode::refused?ECONNREFUSED:0,0}; }
    SocketCall peer(int,TransportEndpoint& out) noexcept override { out={{127,0,0,1},27312}; return {0,0}; }
    SocketCall local(int,TransportEndpoint& out) noexcept override { out={reported_source.value_or(bound_source?bound_source->ipv4:Ipv4Address{127,0,0,1}),49152}; return {0,0}; }
    void queue(const ProBytes& bytes) {
        CHECK(response_end+bytes.size()<=responses.size()); std::copy(bytes.begin(),bytes.end(),responses.begin()+static_cast<std::ptrdiff_t>(response_end)); response_end+=bytes.size();
    }
    SocketCall send(int,const std::uint8_t* data,std::size_t size) noexcept override {
        if(would_block) { would_block=false; return {-1,EAGAIN}; }
        if(departure_error && logged && group && size && data[0]==3) return {-1,departure_error};
        if(logged && record_begin==history_size && size && data[0]==2) expected_size=9;
        const auto n=std::min(size,send_chunk); if(history_size+n>history.size()) return {-1,ENOBUFS};
        std::copy_n(data,n,history.data()+history_size); history_size+=n;
        if(history_size-record_begin==expected_size) {
            const auto opcode=history[record_begin];
            if(!logged) {
                // Expected LOGIN independently derived from the wire specification, not MHNet's encoder.
                auto expected=test::login_bytes(); std::fill(expected.begin()+7,expected.begin()+135,0);
                const char name[]="MHNetProbe"; std::copy(name,name+10,expected.begin()+7);
                if(!std::equal(expected.begin(),expected.end(),history.begin()+static_cast<std::ptrdiff_t>(record_begin))) protocol_error=true;
                logged=true; ++logins;
            } else if(opcode==4) {
                if(group) protocol_error=true; ++scans;
                if(mode!=Mode::empty_scan && mode!=Mode::scan_timeout) {
                    auto first=test::scan_bytes(); if(!missing_group) queue(first);
                    if(duplicate_scan) queue(first);
                    auto second=first; if(!ambiguous_group) second[8]='1'; second[14]=10; queue(second);
                }
                if(mode!=Mode::scan_timeout) queue({5});
            } else if(opcode==2) {
                const auto expected=test::group_bytes();
                if(!std::equal(expected.begin(),expected.end(),history.begin()+static_cast<std::ptrdiff_t>(record_begin))) protocol_error=true;
                ++joins;
                // A legacy rejection closes the stream; there is no join-rejection ACK.
                if(mode!=Mode::reject_join && mode!=Mode::join_timeout) {
                    group=true; joined_at=clock?clock->time:0; deferred=removed=dropped=false;
                    if(early_peer && !peers_after_bssid && (!first_cycle_only || opened==1)) { queue(join_peers); if(duplicate_peer) queue(join_peers); }
                    auto bssid=test::bssid_bytes(); if(wrong_bssid) bssid[6]=10; queue(bssid);
                }
            } else if(opcode==0) ++pings;
            else if(opcode==3) { if(!group) protocol_error=true; ++leaves; group=false; }
            else protocol_error=true;
            record_begin=history_size; expected_size=1;
        }
        return {static_cast<std::int64_t>(n),0};
    }
    SocketCall receive(int,std::uint8_t* data,std::size_t size) noexcept override {
        if(response_begin==response_end) return dropped||(logged&&mode==Mode::eof)||(joins&&mode==Mode::reject_join)?SocketCall{0,0}:SocketCall{-1,EAGAIN};
        const auto n=std::min({size,receive_chunk,response_end-response_begin}); std::copy_n(responses.data()+response_begin,n,data); response_begin+=n;
        return {static_cast<std::int64_t>(n),0};
    }
    SocketCall close(int) noexcept override { if(clock && closes<closed_at.size()) closed_at[closes]=clock->time; ++closes; if(live) --live; else ++duplicates; response_begin=response_end=0; return mode==Mode::uncertain_close?SocketCall{-1,EINTR}:SocketCall{0,0}; }
    ProBytes wire() const { return {history.begin(),history.begin()+static_cast<std::ptrdiff_t>(history_size)}; }
};
void validation() {
    for(const auto& args: std::vector<std::vector<std::string_view>>{
        {},{"--help"},{"--dry-run"},{"--dry-run","--cycles","2"},
        {"--execute","--server","8.8.8.8"},{"--execute","--server","localhost"},{"--execute","--server","127.0.0.2"},
        {"--execute","--server","0.0.0.0"},{"--execute","--server","::1"},{"--execute","--port","0"},{"--execute","--port","65536"},
        {"--execute","--room-index","24"},{"--execute","--room-family","B"},{"--execute","--timeout-ms","99"},
        {"--execute","--timeout-ms","60001"},{"--execute","--observe-ms","30001"},{"--execute","--cleanup-ms","99"},
        {"--execute","--cycles","3"},{"--execute","--nickname",""},{"--execute","--nickname","bad\nname"},
        {"--execute","--mac","02:00:00:00:00:zz"},{"--execute","--mac","01:00:00:00:00:01"},
        {"--execute","--mac","00:01:02:03:04:05"},{"--execute","--port","-1"},{"--execute","--port","1x"},
        {"--execute","--port","999999999999999999999"},{"--execute","--execute"},{"--execute","--dry-run"},
        {"--execute","--port"},{"--wat"}}) {
        Server io; Clock clock; std::ostringstream output; const auto code=probe::command_line(args,clock,io,output);
        const bool valid=!args.empty() && (args[0]=="--help" || args[0]=="--dry-run");
        CHECK(code==(valid?0:2)); CHECK(io.opened==0 && io.closes==0);
    }
    probe::Options parsed; std::string error;
    CHECK(probe::parse({"--dry-run","--server","127.0.0.1","--port","27312","--mac","02:4D:48:00:00:01","--nickname","MHNetProbe","--room-family","Q","--room-index","0"},parsed,error)==Status::ok);
    GroupName group{}; CHECK(format_room(parsed.room,group)==Status::ok && group==GroupName({'M','H','P','2','Q','0','0','0'}));
    Server io; Clock clock; std::ostringstream out; CHECK(probe::run(parsed,clock,io,out).exit_code==0 && io.opened==0);
    parsed.server.ipv4={192,168,1,2}; parsed.dry_run=false; parsed.execute=true;
    CHECK(probe::run(parsed,clock,io,out).exit_code==2 && io.opened==0);
}
void progression() {
    for(bool empty:{false,true}) for(unsigned cycles:{1U,2U}) {
        Server io; Clock clock; std::ostringstream output; probe::Options options; options.execute=true; options.cycles=cycles;
        if(empty) io.mode=Server::Mode::empty_scan; io.would_block=true;
        const auto result=probe::run(options,clock,io,output);
        if(result.exit_code) std::cerr<<output.str();
        CHECK(result.exit_code==0 && result.completed_cycles==cycles);
        CHECK(io.opened==cycles && io.closes==cycles && !io.live && !io.duplicates && !io.protocol_error);
        CHECK(io.logins==cycles && io.scans==cycles && io.joins==cycles && io.leaves==cycles && io.pings>=cycles);
        for(unsigned n=0;n<cycles;++n) {
            const auto& c=result.cycles[n]; CHECK(c.tcp_connected && c.login_sent && c.server_responsive && c.backend_joined && c.left && c.cleanup_complete);
            CHECK(c.admitted==4 && c.terminal==4 && c.heartbeats==1);
        }
        CHECK(result.final_owner.opened==cycles && result.final_owner.confirmed_closes==cycles && result.final_owner.input_bytes==0 && !result.final_owner.receipt_pending);
        CHECK(output.str().find(empty?"observations=0":"observations=2")!=std::string::npos);
        CHECK(output.str().find("heartbeat transmitted")!=std::string::npos && output.str().find("game_synchronization_unavailable=true")!=std::string::npos);
        auto login=test::login_bytes(); std::fill(login.begin()+7,login.begin()+135,0); const char name[]="MHNetProbe"; std::copy(name,name+10,login.begin()+7);
        ProBytes one=login; test::append(one,{4}); test::append(one,test::group_bytes()); test::append(one,{0,3});
        ProBytes expected; for(unsigned n=0;n<cycles;++n) test::append(expected,one);
        CHECK(io.wire()==expected); // Existing wire assertions remain untouched; new tool emits the same records.
    }
}
void optional_observation_and_errors() {
    for(TransportTime duration:{0ULL,100ULL,2000ULL}) {
        Server io; Clock clock; probe::Options options; options.execute=true; options.observe_ms=duration; std::ostringstream output;
        const auto result=probe::run(options,clock,io,output);
        CHECK(result.exit_code==0 && result.cycles[0].cleanup_complete);
        CHECK(io.opened==1 && io.closes==1 && !io.live);
        if(duration>=2000) CHECK(result.cycles[0].heartbeats==1);
        else CHECK(result.cycles[0].heartbeats==0); // One-byte DISCONNECT is not a heartbeat.

    }
    Server io; Clock clock; clock.wait_status=Status::transport_failure; probe::Options options; options.execute=true; std::ostringstream output;
    const auto failed=probe::run(options,clock,io,output);
    CHECK(failed.exit_code==1 && failed.cycles[0].error==EIO && io.opened==io.closes && io.live==0);
    Server command_io; Clock command_clock; std::ostringstream command_output;
    CHECK(probe::command_line({"--execute","--observe-ms","0"},command_clock,command_io,command_output)==0);
    Server rejected; rejected.mode=Server::Mode::refused; Clock rejected_clock;
    CHECK(probe::command_line({"--execute"},rejected_clock,rejected,command_output)==1);
    CHECK(rejected.opened==1 && rejected.closes==1 && rejected.live==0);
}
void failures() {
    for(auto mode:{Server::Mode::reject_join,Server::Mode::eof,Server::Mode::refused,Server::Mode::stalled,Server::Mode::scan_timeout,Server::Mode::join_timeout,Server::Mode::uncertain_close}) {
        Server io; io.mode=mode; Clock clock; probe::Options options; options.execute=true; options.observe_ms=0; options.timeout_ms=500;
        std::ostringstream output; const auto result=probe::run(options,clock,io,output);
        CHECK(result.exit_code==1 && result.completed_cycles==0);
        CHECK(io.opened==1 && io.closes==1 && !io.live && !io.duplicates);
        CHECK(result.cycles[0].cleanup_complete==(mode!=Server::Mode::uncertain_close));
        CHECK(result.cycles[0].terminal==result.cycles[0].admitted);
        if(mode==Server::Mode::refused) CHECK(result.cycles[0].status==Status::refused);
        if(mode==Server::Mode::stalled || mode==Server::Mode::scan_timeout || mode==Server::Mode::join_timeout) CHECK(result.cycles[0].status==Status::timeout);
        if(mode==Server::Mode::reject_join) CHECK(result.cycles[0].login_sent && result.cycles[0].server_responsive && !result.cycles[0].backend_joined);
        if(mode==Server::Mode::uncertain_close) CHECK(result.final_owner.phase==ControlSocketPhase::closure_uncertain);
    }
    for(TransportTime cancel:{1000ULL,1010ULL,1100ULL,1400ULL,1800ULL}) {
        Server io; Clock clock; clock.cancel_at=cancel; probe::Options options; options.execute=true; std::ostringstream output;
        const auto result=probe::run(options,clock,io,output);
        CHECK(result.exit_code==130 && result.cycles[0].status==Status::cancelled);
        CHECK(result.cycles[0].cleanup_complete && result.cycles[0].terminal==result.cycles[0].admitted);
        CHECK(io.opened==io.closes && !io.live && !io.duplicates);
    }
}
void explicit_source_binding() {
    for(const char* ip:{"127.0.0.1","127.0.0.2"}) {
        Server io; Clock clock; std::ostringstream out; probe::Options options; std::string error;
        CHECK(probe::parse({"--execute","--source-ip",ip,"--observe-ms","0","--cycles","2"},options,error)==Status::ok);
        const auto result=probe::run(options,clock,io,out);
        CHECK(result.exit_code==0 && result.completed_cycles==2 && io.binds==2 && io.connects==2);
        CHECK(io.bound_source && io.bound_source->ipv4==*options.source_ip && io.bound_source->port==0 && io.bind_order<io.connect_order);
        CHECK(result.final_owner.effective_source && result.final_owner.effective_source->ipv4==*options.source_ip && result.final_owner.effective_source->port==49152);
        CHECK(out.str().find(std::string("requested_source=")+ip+":0")!=std::string::npos);
        CHECK(out.str().find(std::string("effective_source=")+ip+":49152")!=std::string::npos);
        CHECK(out.str().find(std::string("ipv4=")+ip)!=std::string::npos); // Reserved local identity matches the explicit source.
        CHECK(result.cycles[1].cleanup_complete && io.opened==io.closes && io.live==0);
        auto expected=test::login_bytes(); std::fill(expected.begin()+7,expected.begin()+135,0);
        const char name[]="MHNetProbe"; std::copy(name,name+10,expected.begin()+7);
        test::append(expected,{4}); test::append(expected,test::group_bytes()); test::append(expected,{3});
        const auto one=expected; test::append(expected,one); CHECK(io.wire()==expected); // Source IPv4 adds no wire fields.
    }
    for(const char* ip:{"0.0.0.0","127.0.0.3","127.1.0.1","192.168.1.1","224.0.0.1","255.255.255.255","localhost","::1","127.000.000.002"}) {
        Server io; Clock clock; std::ostringstream out;
        CHECK(probe::command_line({"--execute","--source-ip",ip},clock,io,out)==2 && io.opened==0 && io.binds==0 && io.connects==0);
    }
    {
        Server io; Clock clock; std::ostringstream out;
        CHECK(probe::command_line({"--dry-run","--source-ip","127.0.0.2"},clock,io,out)==0);
        CHECK(io.opened==0 && io.binds==0 && io.connects==0 && out.str().find("requested_source=127.0.0.2:0")!=std::string::npos);
        CHECK(out.str().find("effective_source=unavailable")!=std::string::npos);
        probe::Options raw; raw.execute=true; raw.source_ip=Ipv4Address{127,0,0,3}; CHECK(probe::run(raw,clock,io,out).exit_code==2 && io.opened==0);
        CHECK(probe::command_line({"--execute","--server","127.0.0.2","--source-ip","127.0.0.2"},clock,io,out)==2 && io.opened==0);
    }
    for(int error:{EADDRNOTAVAIL,EACCES}) {
        Server io; Clock clock; std::ostringstream out; probe::Options options; options.execute=true; options.source_ip=Ipv4Address{127,0,0,2}; io.bind_error=error;
        const auto result=probe::run(options,clock,io,out);
        CHECK(result.exit_code==1 && result.cycles[0].cleanup_complete && result.cycles[0].error==error);
        CHECK(io.binds==1 && io.connects==0 && io.opened==1 && io.closes==1 && io.live==0);
        CHECK(out.str().find("errno="+std::to_string(error))!=std::string::npos && out.str().find("effective_source=unavailable")!=std::string::npos);
    }
    {
        Server io; Clock clock; std::ostringstream out; probe::Options options; options.execute=true; options.source_ip=Ipv4Address{127,0,0,2}; io.reported_source=Ipv4Address{127,0,0,1};
        const auto result=probe::run(options,clock,io,out);
        CHECK(result.exit_code==1 && !result.cycles[0].tcp_connected && result.cycles[0].status==Status::invalid_endpoint && result.cycles[0].cleanup_complete);
        CHECK(io.binds==1 && io.connects==1 && io.logins==0 && io.closes==1 && io.live==0);
        CHECK(out.str().find("requested_source=127.0.0.2:0")!=std::string::npos && out.str().find("effective_source=127.0.0.1:49152")!=std::string::npos);
    }
    {
        Server io; Clock clock; std::ostringstream out;
        CHECK(probe::command_line({"--execute","--observe-ms","0"},clock,io,out)==0);
        CHECK(io.binds==0 && io.connects==1 && io.closes==1 && io.live==0);
        CHECK(out.str().find("requested_source=automatic")!=std::string::npos && out.str().find("effective_source=127.0.0.1:49152")!=std::string::npos);
    }
}
void reconnect_delay() {
    for(std::string_view invalid:{"-1","30001","1x","18446744073709551616"}) {
        Server io; Clock clock; std::ostringstream out;
        CHECK(probe::command_line({"--execute","--reconnect-delay-ms",invalid},clock,io,out)==2 && io.opened==0);
    }
    for(const auto& args:std::vector<std::vector<std::string_view>>{{"--execute","--reconnect-delay-ms"},{"--execute","--reconnect-delay-ms","1","--reconnect-delay-ms","2"}}) {
        Server io; Clock clock; std::ostringstream out; CHECK(probe::command_line(args,clock,io,out)==2 && io.opened==0);
    }
    {
        Server io; Clock clock; std::ostringstream out;
        CHECK(probe::command_line({"--dry-run","--source-ip","127.0.0.2","--cycles","2","--reconnect-delay-ms","1000"},clock,io,out)==0);
        CHECK(io.opened==0 && clock.idle_waits==0 && out.str().find("reconnect_delay_ms=1000")!=std::string::npos);
        probe::Options raw; raw.execute=true; raw.reconnect_delay_ms=30001; CHECK(probe::run(raw,clock,io,out).exit_code==2 && io.opened==0);
    }
    for(TransportTime delay:{0ULL,25ULL,1000ULL,30000ULL}) {
        Server io; Clock clock; io.clock=&clock; clock.live_resources=&io.live; std::ostringstream out;
        probe::Options options; options.execute=true; options.source_ip=Ipv4Address{127,0,0,2}; options.observe_ms=0; options.cycles=2; options.reconnect_delay_ms=delay;
        const auto result=probe::run(options,clock,io,out); if(result.exit_code) std::cerr<<out.str();
        CHECK(result.exit_code==0 && result.completed_cycles==2 && io.opened==2 && io.closes==2 && io.live==0);
        CHECK(io.opened_at[1]-io.closed_at[0]==delay && clock.idle_elapsed==delay && !clock.idle_invariant_failed && clock.maximum_idle_wait<=20);
        CHECK((clock.idle_waits==0)==(delay==0));
        CHECK(out.str().find("actual_inter_cycle_ms="+std::to_string(delay))!=std::string::npos);
        CHECK(result.cycles[0].cleanup_complete && result.cycles[1].cleanup_complete && result.cycles[0].terminal==4 && result.cycles[1].terminal==4);
        CHECK(result.final_owner.token.incarnation==2 && !result.final_owner.receipt_pending && !result.final_owner.input_bytes);
        auto expected=test::login_bytes(); std::fill(expected.begin()+7,expected.begin()+135,0); const char name[]="MHNetProbe"; std::copy(name,name+10,expected.begin()+7);
        test::append(expected,{4}); test::append(expected,test::group_bytes()); test::append(expected,{3}); const auto first=expected; test::append(expected,first);
        CHECK(io.wire()==expected && io.logins==2 && io.scans==2 && io.joins==2 && io.leaves==2); // Fresh same-owner/fd42 lifetime; no replay.
    }
    for(bool failed:{false,true}) {
        Server io; Clock clock; io.clock=&clock; clock.live_resources=&io.live; std::ostringstream out;
        probe::Options options; options.execute=true; options.observe_ms=0; options.reconnect_delay_ms=1000;
        if(failed) { options.cycles=2; io.mode=Server::Mode::refused; }
        const auto result=probe::run(options,clock,io,out);
        CHECK(result.exit_code==(failed?1:0) && io.opened==1 && io.closes==1 && io.live==0 && clock.idle_waits==0);
        CHECK(out.str().find("reconnect wait requested_ms=")==std::string::npos); // No delay for single/failing final cycle.
    }
    for(int scenario=0;scenario<5;++scenario) {
        Server io; Clock clock; io.clock=&clock; clock.live_resources=&io.live; std::ostringstream out;
        probe::Options options; options.execute=true; options.observe_ms=0; options.cycles=2; options.reconnect_delay_ms=1000;
        if(scenario==0) clock.cancel_idle_after=50;
        if(scenario==1) clock.idle_wait_status=Status::transport_failure;
        if(scenario==2) clock.reverse_idle=true;
        if(scenario==3) clock.freeze_idle=true;
        if(scenario==4) clock.cancel_after_idle_finished=1000;
        const auto result=probe::run(options,clock,io,out);
        CHECK(result.exit_code==((scenario==0 || scenario==4)?130:1) && result.completed_cycles==1);
        CHECK(io.opened==1 && io.closes==1 && io.live==0 && !clock.idle_invariant_failed);
        CHECK(result.cycles[0].cleanup_complete && result.cycles[0].terminal==4 && result.final_owner.phase==ControlSocketPhase::idle);
        if(scenario!=4) CHECK(out.str().find("cycle=2")==std::string::npos);
        else CHECK(result.cycles[1].status==Status::cancelled && result.cycles[1].cleanup_complete && result.cycles[1].admitted==0);
        if(scenario==0) CHECK(clock.idle_elapsed==50 && out.str().find("reconnect wait status=cancelled")!=std::string::npos);
        if(scenario==1) CHECK(out.str().find("reconnect wait status=transport_failure")!=std::string::npos);
        if(scenario==2) CHECK(out.str().find("reconnect wait status=invalid_argument")!=std::string::npos);
        if(scenario==3) CHECK(clock.idle_waits==100000 && out.str().find("reconnect wait status=resource_exhausted")!=std::string::npos);
    }
}
probe::Options shared_options() {
    probe::Options o; o.execute=true; o.require_existing_group=true;
    o.expect_peer_mac=MacAddress{2,0x4d,0x48,0,0,2}; o.expect_peer_ip=Ipv4Address{192,168,1,2};
    o.timeout_ms=500; o.observe_ms=200; return o;
}
void shared_arguments() {
    const std::vector<std::string_view> base{"--dry-run","--require-existing-group","--expect-peer-mac","f8:3c:60:7e:1b:b7","--expect-peer-ip","127.0.0.1","--source-ip","127.0.0.2"};
    Server io; Clock clock; std::ostringstream out; probe::Options o; std::string error;
    CHECK(probe::parse(base,o,error)==Status::ok && o.require_existing_group && o.expect_peer_mac && o.expect_peer_ip);
    CHECK(probe::command_line(base,clock,io,out)==0 && !io.opened && !io.connects);
    CHECK(out.str().find("expect_peer_mac=f8:3c:60:7e:1b:b7")!=std::string::npos && out.str().find("data_plane=disabled")!=std::string::npos);
    for(const auto& args:std::vector<std::vector<std::string_view>>{
        {"--execute","--require-existing-group"},{"--execute","--expect-peer-mac","02:4d:48:00:00:02"},
        {"--execute","--expect-peer-ip","192.168.1.2"},
        {"--execute","--require-existing-group","--expect-peer-mac","02:4d:48:00:00:02"},
        {"--execute","--require-existing-group","--expect-peer-ip","192.168.1.2"}}) {
        CHECK(probe::command_line(args,clock,io,out)==2 && !io.opened);
    }
    for(const char* mac:{"garbage","01:00:00:00:00:01","00:00:00:00:00:00","ff:ff:ff:ff:ff:ff","02:4d:48:00:00:01"}) {
        auto args=base; args[3]=mac; CHECK(probe::command_line(args,clock,io,out)==2 && !io.opened);
    }
    for(const char* ip:{"localhost","127.000.0.1","::1","0.0.0.0","224.0.0.1","255.255.255.255","127.0.0.2","127.0.0.1.1","1.2.3","1.2.3.256","1..2.3"}) {
        auto args=base; args[5]=ip; CHECK(probe::command_line(args,clock,io,out)==2 && !io.opened);
    }
    auto raw=shared_options(); raw.observe_ms=0; CHECK(probe::run(raw,clock,io,out).exit_code==2 && !io.opened);
    raw=shared_options(); raw.expect_peer_mac.reset(); CHECK(probe::run(raw,clock,io,out).exit_code==2 && !io.opened);
}
void shared_group_guards() {
    for(bool ambiguous:{false,true}) {
        Server io; Clock clock; io.clock=&clock; io.receive_chunk=4096;
        io.ambiguous_group=ambiguous; io.missing_group=!ambiguous; auto o=shared_options(); std::ostringstream out;
        const auto r=probe::run(o,clock,io,out); const auto& c=r.cycles[0];
        CHECK(r.exit_code==1 && !c.shared_membership_verified && !io.joins && !io.leaves);
        CHECK(c.status==(ambiguous?Status::identity_conflict:Status::not_found));
        CHECK(c.cleanup_complete && c.admitted==2 && c.terminal==2 && io.opened==1 && io.closes==1 && !io.live);
        CHECK(out.str().find("CONNECT_not_sent=true")!=std::string::npos);
    }
}
void shared_success() {
    for(bool late:{false,true}) for(bool duplicate:{false,true}) {
        Server io; Clock clock; io.clock=&clock; io.receive_chunk=4096; io.peers_after_bssid=late;
        io.duplicate_peer=duplicate; io.duplicate_scan=duplicate; auto o=shared_options(); std::ostringstream out;
        // Remote-controlled nickname bytes must never inject a second diagnostic line.
        io.join_peers[1]='"'; io.join_peers[2]='\\';
        const auto r=probe::run(o,clock,io,out); const auto& c=r.cycles[0];
        if(r.exit_code) std::cerr<<out.str();
        CHECK(r.exit_code==0 && r.completed_cycles==1 && c.shared_membership_verified);
        CHECK(c.expected_peer_observed && c.expected_peer_active && !c.expected_peer_removed);
        CHECK(c.verification_status==Status::ok && c.left && c.cleanup_complete && c.admitted==4 && c.terminal==4);
        CHECK(io.joins==1 && io.leaves==1 && io.opened==1 && io.closes==1 && !io.live && !io.duplicates && !io.protocol_error);
        const auto text=out.str();
        CHECK(text.find("roster initial entries=")!=std::string::npos && text.find("roster final_before_departure entries=2")!=std::string::npos);
        CHECK(text.find("ipv4=192.168.1.2 nickname=\"\\x22\\x5cmote\" local=false")!=std::string::npos);
        CHECK(text.find("generation=1 connection=1 incarnation=1")!=std::string::npos);
        CHECK(text.find("evidence=MHNet_only PPSSPP_side_observation=unverified")!=std::string::npos);
        CHECK(text.find("game_synchronization_unavailable=true")!=std::string::npos);
        if(late) CHECK(text.find("changed peer mac=02:4d:48:00:00:02 ipv4=192.168.1.2")!=std::string::npos && text.find("roster membership_update entries=2")!=std::string::npos);
        auto wire=test::login_bytes(); std::fill(wire.begin()+7,wire.begin()+135,0); const char name[]="MHNetProbe"; std::copy(name,name+10,wire.begin()+7);
        test::append(wire,{4}); test::append(wire,test::group_bytes()); test::append(wire,{3});
        CHECK(io.wire()==wire && io.pings==0); // Only unchanged control records; no data-plane bytes.
    }
}
void shared_failures() {
    // Wrong IP, wrong MAC, split matching fields, absent peer, removal, EOF, cancellation.
    for(unsigned scenario=0;scenario<7;++scenario) {
        Server io; Clock clock; io.clock=&clock; io.receive_chunk=4096; auto o=shared_options(); std::ostringstream out;
        if(scenario==0) io.join_peers[138]=3;
        if(scenario==1) io.join_peers[134]=3;
        if(scenario==2) {
            io.join_peers[138]=3; auto other=test::peer_bytes(); other[134]=3; test::append(io.join_peers,other);
        }
        if(scenario==3) io.early_peer=false;
        if(scenario==4) io.remove_peer=true;
        if(scenario==5) io.drop_after_join=true;
        if(scenario==6) { io.early_peer=false; clock.cancel_at=1400; }
        const auto r=probe::run(o,clock,io,out); const auto& c=r.cycles[0];
        CHECK(r.exit_code==(scenario==6?130:1) && !c.shared_membership_verified && c.backend_joined);
        CHECK(c.cleanup_complete && c.terminal==c.admitted && io.opened==1 && io.closes==1 && !io.live && !io.duplicates);
        CHECK(!c.expected_peer_active);
        if(scenario<4) {
            CHECK(c.status==Status::timeout && c.verification_status==Status::timeout && clock.time<2000);
            CHECK(c.departure_attempted && c.departure_status==Status::ok && c.left && io.leaves==1 && c.admitted==4);
            CHECK(!c.expected_peer_observed);
        }
        if(scenario==4) {
            CHECK(c.status==Status::not_found && c.expected_peer_observed && c.expected_peer_removed);
            CHECK(c.departure_attempted && c.left && c.departure_status==Status::ok);
            CHECK(out.str().find("state=removed")!=std::string::npos && out.str().find("changed peer mac=02:4d:48:00:00:02 ipv4=192.168.1.2 nickname=\"Remote\" local=false")!=std::string::npos);
            CHECK(out.str().find("roster membership_update entries=1")!=std::string::npos);
        }
        if(scenario==5) CHECK(c.status==Status::transport_failure && c.expected_peer_observed && c.expected_peer_removed && !c.departure_attempted);
        if(scenario==6) CHECK(c.status==Status::cancelled && !c.departure_attempted);
        CHECK(out.str().find("final_before_departure_failure")!=std::string::npos);
    }
    // A fresh connection/generation cannot inherit the first cycle's successful verification.
    for(bool missing_second:{false,true}) {
        Server io; Clock clock; io.clock=&clock; io.receive_chunk=4096; io.first_cycle_only=missing_second;
        auto o=shared_options(); o.cycles=2; o.reconnect_delay_ms=100; std::ostringstream out;
        const auto r=probe::run(o,clock,io,out);
        CHECK(r.exit_code==(missing_second?1:0) && r.completed_cycles==(missing_second?1U:2U));
        CHECK(r.cycles[0].shared_membership_verified && r.cycles[1].shared_membership_verified==!missing_second);
        CHECK(r.cycles[1].expected_peer_observed==!missing_second && r.cycles[1].cleanup_complete);
        CHECK(io.opened==2 && io.closes==2 && !io.live && !io.duplicates);
        CHECK(out.str().find("incarnation=2")!=std::string::npos);
    }
}
void shared_boundary_failures() {
    for(unsigned scenario=0;scenario<6;++scenario) {
        Server io; Clock clock; io.clock=&clock; io.receive_chunk=4096; auto o=shared_options(); std::ostringstream out;
        if(scenario==0) { io.early_peer=false; io.departure_error=EPIPE; }
        if(scenario==1) io.wrong_bssid=true;
        if(scenario==2) { io.peers_after_bssid=true; io.combined_removal=true; }
        if(scenario==3) clock.cancel_at=1300;
        if(scenario==4) io.join_peers[1]='\n'; // Registry rejects nonprintable names before publication.
        if(scenario==5) io.departure_error=EPIPE;
        const auto r=probe::run(o,clock,io,out); const auto& c=r.cycles[0];
        if(r.exit_code!=(scenario==3?130:1) || c.shared_membership_verified!=(scenario==5) || !c.cleanup_complete) std::cerr<<"boundary scenario="<<scenario<<"\n"<<out.str();
        CHECK(r.exit_code==(scenario==3?130:1) && c.shared_membership_verified==(scenario==5) && c.cleanup_complete);
        CHECK(io.opened==1 && io.closes==1 && !io.live && !io.duplicates && c.terminal==c.admitted);
        if(scenario==0) CHECK(c.status==Status::timeout && c.verification_status==Status::timeout && c.departure_attempted && c.departure_status==Status::transport_failure && !c.left);
        if(scenario==1) CHECK(c.status==Status::identity_conflict && c.departure_attempted && c.left);
        if(scenario==2) CHECK(c.expected_peer_observed && c.expected_peer_removed && !c.expected_peer_active && c.left);
        if(scenario==3) CHECK(c.expected_peer_observed && c.expected_peer_active && !c.departure_attempted && c.status==Status::cancelled);
        if(scenario==4) CHECK(c.status==Status::invalid_nickname && !c.backend_joined && !c.expected_peer_observed);
        if(scenario==5) CHECK(c.status==Status::transport_failure && c.verification_status==Status::ok && c.departure_attempted && c.departure_status==Status::transport_failure && !c.left);
    }
}
void shared_epoch_predicate() {
    const auto o=shared_options(); SessionSnapshot s; ControlSocketView v;
    v.phase=ControlSocketPhase::connected; v.connection=7; v.token.incarnation=9;
    s.health.backend_joined=true; s.health.connection=7; s.health.generation=8;
    s.control.phase=ProControlPhase::backend_joined; s.control.connection=7; s.control.membership_generation=8;
    s.roster.membership_active=true; s.roster.generation=8;
    PeerEntry remote; remote.peer={*o.expect_peer_mac,*o.expect_peer_ip,"Remote"}; remote.generation=8; remote.membership=PeerMembership::active;
    s.roster.peers.push_back(remote); const probe::PeerEpoch epoch{7,8,9};
    CHECK(probe::expected_peer_active(o,s,v,epoch));
    for(unsigned scenario=0;scenario<16;++scenario) {
        auto changed=s; auto owner=v; auto stale=epoch;
        if(scenario==0) changed.roster.peers[0].local=true;
        if(scenario==1) changed.roster.peers[0].membership=PeerMembership::retiring;
        if(scenario==2) changed.roster.peers[0].generation=7;
        if(scenario==3) changed.roster.generation=7;
        if(scenario==4) changed.roster.membership_active=false;
        if(scenario==5) changed.control.membership_generation=7;
        if(scenario==6) changed.control.connection=6;
        if(scenario==7) changed.health.generation=7;
        if(scenario==8) changed.health.requires_control_closure=true;
        if(scenario==9) changed.health.backend_joined=false;
        if(scenario==10) owner.token.incarnation=8;
        if(scenario==11) owner.connection=6;
        if(scenario==12) owner.phase=ControlSocketPhase::closed;
        if(scenario==13) stale.generation=0;
        if(scenario==14) changed.control.requires_connection_reset=true;
        if(scenario==15) { changed.roster.peers[0].peer.ipv4[3]=3; auto other=remote; other.peer.mac[5]=3; changed.roster.peers.push_back(other); }
        CHECK(!probe::expected_peer_active(o,changed,owner,stale));
    }
}
void pdp_diagnostic() {
    for(unsigned mode=0;mode<7;++mode) {
        Server io; Clock clock; io.clock=&clock; io.receive_chunk=4096; test::CaptureCalls udp; std::ostringstream out;
        auto options=shared_options(); options.source_ip=Ipv4Address{127,0,0,2}; options.observe_ms=300;
        options.pdp_receive=true; options.pdp_port_offset=0; options.pdp_capture={4,1000,200};
        bool emitted=false;
        udp.on_bind=[&] { CHECK(io.joins==0 && io.scans==1); };
        udp.before_receive=[&] {
            if(mode==5 && io.joins && clock.time>=io.joined_at+60) udp.read_error=EIO;
            if(!emitted && io.joins && clock.time>=io.joined_at+60 && mode!=1 && mode!=4) {
                test::CapturePacket packet{test::capture_payload(),{*options.expect_peer_ip,10000}};
                udp.packets.push_back(packet); emitted=true;
            }
        };
        if(mode==2) udp.bind_error=EADDRINUSE;
        if(mode==3) io.drop_after_join=true;
        if(mode==4) clock.cancel_at=1250;
        if(mode==6) udp.close_error=EINTR;
        const auto result=probe::run(options,clock,io,out,&udp); const auto& c=result.cycles[0];
        if(mode==0 && result.exit_code) std::cerr<<out.str();
        CHECK(result.exit_code==(mode==0?0:mode==4?130:1));
        CHECK(c.cleanup_complete==(mode!=6) && c.terminal==c.admitted && io.opened==io.closes && !io.live && !io.duplicates);
        CHECK(udp.opened==1 && udp.closes==1 && !udp.live && !udp.duplicates);
        CHECK(c.pdp.opened==1 && c.pdp.close_calls==1 && c.pdp.confirmed_closes==(mode==6?0U:1U) && c.pdp.descriptor<0);
        if(mode==0) CHECK(c.pdp.accepted==1 && c.shared_membership_verified && c.left && out.str().find("inspection=ok")!=std::string::npos);
        if(mode==1) CHECK(c.status==Status::not_found && c.left && c.departure_attempted && c.pdp.accepted==0);
        if(mode==2) CHECK(io.joins==0 && c.pdp.error==EADDRINUSE);
        if(mode==3 || mode==4 || mode==5) CHECK(!c.shared_membership_verified);
        if(mode==5) CHECK(c.left && c.departure_status==Status::ok);
        if(mode==6) CHECK(c.left && c.departure_status==Status::ok && !c.shared_membership_verified && c.verification_status==Status::transport_failure && c.pdp.closure_uncertain);
    }
    const std::vector<std::string_view> base{"--dry-run","--source-ip","127.0.0.2","--require-existing-group","--expect-peer-mac","02:4d:48:00:00:02","--expect-peer-ip","127.0.0.1","--pdp-receive","--pdp-port-offset","0"};
    Server io; Clock clock; test::CaptureCalls udp; std::ostringstream out; probe::Options parsed; std::string error;
    CHECK(probe::parse(base,parsed,error)==Status::ok);
    CHECK(probe::run(parsed,clock,io,out,&udp).exit_code==0 && !io.opened && !udp.opened);
    for(const auto& extra:std::vector<std::vector<std::string_view>>{{"--cycles","2"},{"--pdp-max-packets","0"},{"--pdp-max-packets","257"},{"--pdp-max-bytes","0"},{"--pdp-max-bytes","1048577"},{"--pdp-capture-ms","99"},{"--pdp-capture-ms","30001"},{"--pdp-capture-ms","3000"}}) {
        auto args=base; args.insert(args.end(),extra.begin(),extra.end());
        CHECK(probe::parse(args,parsed,error)!=Status::ok && !io.opened && !udp.opened);
    }
    auto invalid=base; invalid.back()="1"; CHECK(probe::parse(invalid,parsed,error)!=Status::ok);
    invalid=base; invalid.erase(invalid.end()-2,invalid.end()); CHECK(probe::parse(invalid,parsed,error)!=Status::ok);
    invalid=base; invalid[2]="127.0.0.1"; CHECK(probe::parse(invalid,parsed,error)!=Status::ok);
    CHECK(probe::parse({"--execute","--pdp-receive","--pdp-port-offset","0"},parsed,error)!=Status::ok);
    CHECK(probe::parse({"--execute","--pdp-max-packets","2"},parsed,error)!=Status::ok);
    probe::Options legacy; legacy.execute=true; legacy.observe_ms=0;
    CHECK(probe::run(legacy,clock,io,out,&udp).exit_code==0 && !udp.opened && !udp.binds && !udp.receives);
}

probe::Options hall_options() {
    auto o=shared_options(); o.source_ip=Ipv4Address{127,0,0,2}; o.pdp_port_offset=0; o.observe_ms=20;
    o.hall_announce=o.experimental_hall=o.allow_hall_transmission=o.accept_unverified_hunter_fields=true;
    o.product=std::string("ULUS10391"); o.response_ms=500; o.overall_ms=5000; return o;
}
const std::vector<std::string_view> hall_base{"--dry-run","--source-ip","127.0.0.2","--require-existing-group","--expect-peer-mac","02:4d:48:00:00:02",
    "--expect-peer-ip","127.0.0.1","--pdp-port-offset","0","--hall-announce","--experimental-hall","--allow-hall-announce-transmission",
    "--accept-unverified-zero-hunter-fields","--product","ULUS10391"};
void hall_arguments() {
    probe::Options parsed; std::string error;
    CHECK(probe::parse(hall_base,parsed,error)==Status::ok && parsed.hall_announce && parsed.announce_copies==2);
    { Server io; Clock clock; hall_test::ScriptedPeer udp; std::ostringstream out;
      const auto r=probe::run(parsed,clock,io,out,nullptr,&udp);
      CHECK(r.exit_code==0 && !io.opened && !udp.opened && !udp.binds);
      const auto text=out.str();
      CHECK(text.find("key=0x6201 native_bytes=242 psp_bytes=206 codec=ok round_trip=1")!=std::string::npos);
      CHECK(text.find("key=0x6205 native_bytes=34 psp_bytes=24 codec=ok round_trip=1")!=std::string::npos);
      CHECK(text.find("outbound_allowlist=0x6201x2,0x6205x1 status2_minidata=never")!=std::string::npos); }
    // Every explicit opt-in is required; incomplete or conflicting configurations open nothing.
    for(std::size_t drop:{std::size_t{1},std::size_t{3},std::size_t{4},std::size_t{6},std::size_t{8},std::size_t{10},std::size_t{11},std::size_t{12},std::size_t{13},std::size_t{14}}) {
        std::vector<std::string_view> args;
        for(std::size_t n=0;n<hall_base.size();++n) {
            const bool valued=n==1||n==4||n==6||n==8||n==14;
            if(n==drop) { if(valued) ++n; continue; }
            args.push_back(hall_base[n]);
        }
        Server io; Clock clock; std::ostringstream out; CHECK(probe::command_line(args,clock,io,out)==2 && !io.opened);
    }
    for(const auto& extra:std::vector<std::vector<std::string_view>>{{"--pdp-receive"},{"--cycles","2"},{"--announce-copies","0"},{"--announce-copies","3"},
        {"--response-ms","499"},{"--response-ms","10001"},{"--overall-ms","999"},{"--overall-ms","60001"},{"--overall-ms","3000"},
        {"--hall-max-datagrams","0"},{"--hall-max-datagrams","1025"},{"--hall-name",""},{"--hall-name","NineChars"},{"--hall-name","Bad\x7f"}}) {
        auto args=hall_base; args.insert(args.end(),extra.begin(),extra.end());
        CHECK(probe::parse(args,parsed,error)!=Status::ok);
    }
    auto args=hall_base; args[15]="ULJM05500"; CHECK(probe::parse(args,parsed,error)==Status::unsupported_product);
    args=hall_base; args[2]="127.0.0.1"; args[7]="192.168.1.2"; CHECK(probe::parse(args,parsed,error)!=Status::ok);
    args=hall_base; args[9]="1"; CHECK(probe::parse(args,parsed,error)!=Status::ok);
    // Hall options never apply to the existing modes, which stay receive-only.
    for(const auto& stray:std::vector<std::vector<std::string_view>>{{"--experimental-hall"},{"--allow-hall-announce-transmission"},{"--accept-unverified-zero-hunter-fields"},
        {"--product","ULUS10391"},{"--hall-name","X"},{"--announce-copies","1"},{"--response-ms","600"},{"--overall-ms","9000"},{"--hall-max-datagrams","5"}}) {
        std::vector<std::string_view> legacy{"--dry-run"}; legacy.insert(legacy.end(),stray.begin(),stray.end());
        CHECK(probe::parse(legacy,parsed,error)==Status::invalid_argument);
    }
    std::vector<std::string_view> offset_only{"--dry-run","--pdp-port-offset","0"}; CHECK(probe::parse(offset_only,parsed,error)!=Status::ok);
    // The blocker is named explicitly when the hunter-field acknowledgement is missing.
    args.clear(); for(const auto a:hall_base) if(a!="--accept-unverified-zero-hunter-fields") args.push_back(a);
    CHECK(probe::parse(args,parsed,error)==Status::invalid_argument && error.find("participant record blocker")!=std::string::npos);
}
void hall_data_plane_isolation() {
    // Default owners keep the fail-closed data plane; only an explicit data io exposes the Session.
    Server io; std::unique_ptr<ControlSocket> owner; SessionConfiguration config; config.server={{127,0,0,1},27312};
    config.local={{2,0x4d,0x48,0,0,1},{127,0,0,2},"MHNetProbe"}; config.room={kInitialProduct,RoomFamily::q,0};
    CHECK(ControlSocket::create(config,{},owner,io)==Status::ok && owner->data_plane_session()==nullptr);
    hall_test::ScriptedPeer udp; PdpSocketIo data(udp); std::unique_ptr<ControlSocket> explicit_owner;
    CHECK(ControlSocket::create(config,{},explicit_owner,io,data)==Status::ok && explicit_owner->data_plane_session()!=nullptr);
    explicit_owner.reset(); owner.reset(); CHECK(udp.opened==0 && io.opened==0);
    // Existing shared and receive-only modes never construct a bridge or send UDP, even with a seam supplied.
    for(bool capture:{false,true}) {
        Server pro; Clock clock; pro.clock=&clock; pro.receive_chunk=4096; hall_test::ScriptedPeer peer; test::CaptureCalls rx; std::ostringstream out;
        auto o=shared_options();
        if(capture) { o.source_ip=Ipv4Address{127,0,0,2}; o.observe_ms=300; o.pdp_receive=true; o.pdp_port_offset=0; o.pdp_capture={4,1000,200}; }
        const auto r=probe::run(o,clock,pro,out,&rx,&peer);
        CHECK(r.exit_code==(capture?1:0) && peer.opened==0 && peer.sent.empty() && !r.cycles[0].hall.requested);
        CHECK(out.str().find("data_plane=disabled")!=std::string::npos && out.str().find("hall ")==std::string::npos);
    }
}
void hall_construction() {
    TransportBytes native; CHECK(probe::build_hall_announcement({2,0x4d,0x48,0,0,1},"MHNet",native)==Status::ok);
    CHECK(native.size()==probe::kNativeAnnounceBytes && native[3]==1 && native[30]==2 && native[33]==0xff);
    probe::NativeLobbyView view; CHECK(probe::inspect_native_lobby(native,view)==Status::ok);
    CHECK(view.key==0x6201 && view.transaction==1 && view.status==0 && view.repeat==2 && view.participant && view.descriptor_terminated && view.lobby_status==1);
    CHECK(std::equal(kBroadcastAlias.begin(),kBroadcastAlias.end(),view.destination.begin()));
    // Game-owned 0x00..0x70 zero; only the synthetic save ID, flag 0 and status 1 are set.
    const std::size_t m=4+30+2+18+2; for(std::size_t n=0;n<0xBA;++n) {
        const auto b=native[m+n];
        if(n==0x73) CHECK(b==1); else if(n==0xB9) CHECK(b==1); else CHECK(b==0);
    }
    const PeerConfig local{{2,0x4d,0x48,0,0,1},{127,0,0,2},"MHNetProbe"}, remote{{2,0x4d,0x48,0,0,2},{192,168,1,2},"Expected"};
    const auto a=probe::verify_hall_construction(local,remote,native,probe::kPspAnnounceBytes);
    CHECK(a.status==Status::ok && a.psp_bytes==206 && a.round_trip);
    TransportBytes departure; CHECK(probe::build_hall_departure(departure)==Status::ok && departure.size()==34);
    const auto d=probe::verify_hall_construction(local,remote,departure,probe::kPspDepartureBytes); CHECK(d.status==Status::ok && d.psp_bytes==24 && d.round_trip);
    for(const char* bad:{"","NineChars","\xc3\xa9","a\tb"}) { TransportBytes x; CHECK(probe::build_hall_announcement(local.mac,bad,x)!=Status::ok && x.empty()); }
    TransportBytes x; CHECK(probe::build_hall_announcement({1,0,0,0,0,1},"MHNet",x)==Status::invalid_mac);
    // A status-2 or nonzero-unknown record is not what the builder produces; tampering is caught by the codec.
    auto tampered=native; tampered[m+0x80]=1; CHECK(probe::verify_hall_construction(local,remote,tampered,206).status!=Status::ok);
    auto wrong_size=native; wrong_size.push_back(0); CHECK(probe::verify_hall_construction(local,remote,wrong_size,206).status!=Status::ok);
    CHECK(probe::inspect_native_lobby(TransportBytes(10,0),view)==Status::truncated);
}
// Scenario-driven scripted run: PRO via Server, remote PSP via ScriptedPeer (synthetic fixtures).
enum class Hall { accepted, hall_full, silent, wrong_recipient, unknown_source, unrelated, before, second_copy, peer_removed, invalidated,
                  send_failure, cancelled, uncertain_close, two_peers, bind_failure, single_copy, budget, conflicting,
                  peer_joins_before_send, peer_joins_in_response };
struct HallRun { probe::Result result; std::string text; hall_test::ScriptedPeer udp; Server io; };
void hall_run(Hall mode,HallRun& run) {
    Clock clock; run.io.clock=&clock; run.io.receive_chunk=4096; auto o=hall_options();
    const MacAddress local=o.mac; const TransportEndpoint peer{*o.expect_peer_ip,10000};
    auto& udp=run.udp; unsigned announces=0; std::ostringstream out;
    // Unexpected second peer arrives over PRO after the gate approved (before the physical send),
    // or after the first local send (during the response window).
    bool arrived=false;
    if(mode==Hall::peer_joins_before_send || mode==Hall::peer_joins_in_response) run.io.on_poll=[&] {
        const auto marker=mode==Hall::peer_joins_before_send?"hall tx accepted kind=0x6201_announce copy=1":"hall tx result kind=0x6201_announce";
        if(!arrived && out.str().find(marker)!=std::string::npos) {
            auto other=test::peer_bytes(); other[134]=3; other[138]=3; run.io.queue(other); arrived=true;
        }
    };
    if(mode==Hall::silent || mode==Hall::single_copy || mode==Hall::peer_joins_in_response || mode==Hall::peer_removed || mode==Hall::invalidated || mode==Hall::cancelled) o.response_ms=600;
    if(mode==Hall::single_copy) o.announce_copies=1;
    if(mode==Hall::budget) o.hall_max_datagrams=2;
    if(mode==Hall::two_peers) { auto other=test::peer_bytes(); other[134]=3; other[138]=3; test::append(run.io.join_peers,other); }
    if(mode==Hall::bind_failure) udp.bind_error=EADDRINUSE;
    if(mode==Hall::send_failure) udp.send_error=EPERM;
    if(mode==Hall::uncertain_close) udp.close_error=EINTR;
    bool pre=false;
    udp.before_receive=[&] {
        if(mode==Hall::before && !pre && run.io.joins) { udp.inbound.push_back({peer,hall_test::synthetic_reply(local,0)}); pre=true; }
        if(mode==Hall::budget && run.io.joins && udp.inbound.size()<2) udp.inbound.push_back({peer,hall_test::synthetic_presence()});
    };
    udp.on_send=[&](const TransportBytes& bytes) {
        if(hall_test::key_of(bytes)!=0x6201) return;
        ++announces;
        if(announces==1) {
            if(mode==Hall::peer_removed) { run.io.queue(test::disconnect_bytes()); return; }
            if(mode==Hall::invalidated) { run.io.dropped=true; return; }
            if(mode==Hall::cancelled) { clock.cancel_at=clock.time+60; return; }
        }
        switch(mode) {
        case Hall::accepted: case Hall::uncertain_close: udp.inbound.push_back({peer,hall_test::synthetic_reply(local,0)}); break;
        case Hall::conflicting: udp.inbound.push_back({peer,hall_test::synthetic_reply(local,0)}); udp.inbound.push_back({peer,hall_test::synthetic_reply(local,0x8072)}); break;
        case Hall::hall_full: udp.inbound.push_back({peer,hall_test::synthetic_reply(local,0x8072)}); break;
        case Hall::wrong_recipient: udp.inbound.push_back({peer,hall_test::synthetic_reply({2,0x4d,0x48,0,0,7},0)}); break;
        case Hall::unknown_source: udp.inbound.push_back({{{192,168,1,9},10000},hall_test::synthetic_reply(local,0)}); break;
        case Hall::unrelated: udp.inbound.push_back({peer,hall_test::synthetic_minidata()}); udp.inbound.push_back({peer,hall_test::synthetic_presence()}); break;
        case Hall::second_copy: if(announces==2) udp.inbound.push_back({peer,hall_test::synthetic_reply(local,0)}); break;
        default: break;
        }
    };
    run.result=probe::run(o,clock,run.io,out,nullptr,&udp); run.text=out.str(); run.io.on_poll=nullptr;
}
void hall_scenarios() {
    const auto announce=hall_test::expected_announcement(), departure=hall_test::expected_departure();
    for(unsigned m=0;m<=static_cast<unsigned>(Hall::peer_joins_in_response);++m) {
        const auto mode=static_cast<Hall>(m); HallRun run; hall_run(mode,run);
        const auto& c=run.result.cycles[0]; const auto& h=c.hall; const auto& udp=run.udp;
        const bool accepted=mode==Hall::accepted || mode==Hall::second_copy || mode==Hall::uncertain_close;
        const int expected_exit=(mode==Hall::accepted || mode==Hall::second_copy)?0:(mode==Hall::cancelled?130:1);
        if(run.result.exit_code!=expected_exit) std::cerr<<"hall scenario="<<m<<"\n"<<run.text;
        CHECK(run.result.exit_code==expected_exit);
        // Universal invariants: only allowlisted keys, exact bytes, one destination, bounded counts.
        for(const auto& [remote,bytes]:udp.sent) {
            CHECK(remote.port==10000 && remote.ipv4==Ipv4Address({192,168,1,2}));
            const auto key=hall_test::key_of(bytes); CHECK(key==0x6201 || key==0x6205);
            if(key==0x6201) CHECK(bytes==announce); else CHECK(bytes==departure);
        }
        CHECK(udp.count(0x6201)<=2 && udp.count(0x6205)<=1 && udp.count(0x6101)==0 && udp.count(0x6402)==0 && udp.count(0x6404)==0);
        CHECK(udp.sent.size()==h.announce_sent+h.departure_sent && h.refused==0);
        CHECK(udp.live==0 && udp.opened==udp.closes && run.io.opened==run.io.closes && !run.io.live && c.terminal==c.admitted);
        CHECK(h.requested && h.construction_verified && h.native_bytes==242 && h.psp_bytes==206);
        CHECK(run.text.find("hall_report.12_verdict verdict="+std::string(probe::verdict_name(h.verdict)))!=std::string::npos);
        CHECK(run.text.find("hall_report.01_configuration")!=std::string::npos && run.text.find("hall_report.11_resources")!=std::string::npos);
        // Departure exactly when an announcement may have reached the game and the transport is still valid.
        const bool depart=h.announce_sent>0 && mode!=Hall::peer_removed && mode!=Hall::invalidated && mode!=Hall::cancelled && mode!=Hall::peer_joins_in_response;
        CHECK(h.departure_attempted==depart && udp.count(0x6205)==(depart?1U:0U));
        if(depart) CHECK(h.departure_status==Status::ok && h.departure_sent==1);
        CHECK(h.response_verified==(accepted || mode==Hall::conflicting));
        switch(mode) {
        case Hall::accepted:
            CHECK(h.verdict==probe::HallVerdict::accepted_response && h.announce_sent==1 && h.replies==1 && h.remote_lobby_status==2);
            CHECK(c.left && c.cleanup_complete && c.shared_membership_verified && h.sockets.opened==2 && h.sockets.confirmed_closes==2);
            CHECK(run.text.find("causal_proof=false")!=std::string::npos && run.text.find("hall_report.12_verdict verdict=accepted_response remote_acceptance=strong_evidence_not_causal_proof outbound_total=2 status2_minidata_sent=0")!=std::string::npos);
            CHECK(run.io.leaves==1 && run.text.find("\"Peer\"")==std::string::npos); break;
        case Hall::hall_full: CHECK(h.verdict==probe::HallVerdict::hall_full && h.hall_full_replies==1 && h.announce_sent==1 && c.left); break;
        case Hall::silent: CHECK(h.verdict==probe::HallVerdict::no_response && h.announce_sent==2 && c.status==Status::timeout && c.left); break;
        case Hall::wrong_recipient: CHECK(h.verdict==probe::HallVerdict::no_response && h.translation_rejected>=1 && h.replies==0); break;
        case Hall::unknown_source: CHECK(h.verdict==probe::HallVerdict::no_response && h.bridge.rejected_source>=1 && h.replies==0); break;
        case Hall::unrelated: CHECK(h.verdict==probe::HallVerdict::no_response && h.unrelated>=4 && h.replies==0); break;
        case Hall::before: CHECK(h.verdict==probe::HallVerdict::no_response && h.pre_announcement==1 && h.replies==0); break;
        case Hall::second_copy: CHECK(h.verdict==probe::HallVerdict::accepted_response && h.announce_sent==2 && h.response_latency_ms>=250); break;
        case Hall::peer_removed: CHECK(h.verdict==probe::HallVerdict::peer_lost && h.departure_status==Status::not_found && c.expected_peer_removed); break;
        case Hall::invalidated: CHECK(h.verdict==probe::HallVerdict::session_invalidated && !h.departure_attempted && h.departure_status==Status::stale_generation && h.sockets.live==0); break;
        case Hall::send_failure: CHECK(h.verdict==probe::HallVerdict::send_failed && h.announce_failed==1 && h.announce_sent==0 && udp.sent.empty() && c.left); break;
        case Hall::cancelled: CHECK(h.verdict==probe::HallVerdict::cancelled && h.departure_status==Status::cancelled && c.status==Status::cancelled); break;
        case Hall::uncertain_close: CHECK(h.verdict==probe::HallVerdict::accepted_response && !c.cleanup_complete && h.bridge_state==PdpBridgeState::closure_uncertain && h.sockets.uncertain_closes>0 && c.left); break;
        case Hall::two_peers: CHECK(h.verdict==probe::HallVerdict::aborted_before_transmission && udp.sent.empty() && c.status==Status::identity_conflict && c.left); break;
        case Hall::bind_failure: CHECK(h.verdict==probe::HallVerdict::aborted_before_transmission && udp.sent.empty() && !h.bridge_opened && c.left); break;
        case Hall::single_copy: CHECK(h.verdict==probe::HallVerdict::no_response && h.announce_sent==1); break;
        case Hall::budget: CHECK(h.verdict==probe::HallVerdict::aborted_before_transmission && c.status==Status::resource_exhausted && udp.sent.empty()); break;
        case Hall::conflicting: CHECK(h.verdict==probe::HallVerdict::failed && h.hall_full_replies==1); break;
        case Hall::peer_joins_before_send:
            CHECK(h.verdict==probe::HallVerdict::membership_changed && h.membership_change==probe::HallMembershipChange::before_announcement);
            CHECK(udp.sent.empty() && h.announce_submitted==1 && h.announce_sent==0 && h.cancelled_pending==1 && !h.departure_attempted && c.left);
            CHECK(run.text.find("membership_change=before_announcement reason=unexpected_peer_present active_remote_peers=2 cancelled_pending=1")!=std::string::npos); break;
        case Hall::peer_joins_in_response:
            CHECK(h.verdict==probe::HallVerdict::membership_changed && h.membership_change==probe::HallMembershipChange::after_announcement);
            CHECK(udp.count(0x6201)==1 && udp.count(0x6205)==0 && h.announce_sent==1 && h.departure_status==Status::identity_conflict && c.left);
            CHECK(run.text.find("membership_change=after_announcement")!=std::string::npos); break;
        }
    }
}

// SYNTHETIC hunter template: invented values in the observed structural form (not captured data).
TransportBytes synthetic_template() {
    TransportBytes t(probe::kHunterTemplateBytes,0);
    for(std::size_t slot=0;slot<5;++slot) { t[5+4*slot+1]=t[5+4*slot+2]=t[5+4*slot+3]=0xff; }
    t[0x1C]=0x11; t[0x1D]=0x22; t[0x1E]=0x33; t[0x20]=0x44; t[0x21]=0x55; t[0x6E]=7; return t;
}
std::string write_temp(const TransportBytes& bytes) {
    char name[]="/tmp/mhnet-hunter-template-XXXXXX"; const int fd=::mkstemp(name); CHECK(fd>=0);
    if(!bytes.empty()) CHECK(::write(fd,bytes.data(),bytes.size())==static_cast<ssize_t>(bytes.size()));
    CHECK(::close(fd)==0); return name;
}
void hall_template() {
    const auto t=synthetic_template(); probe::HunterTemplateSummary summary;
    CHECK(probe::validate_hunter_template(t,summary)==Status::ok && summary.empty_armor_slots==5 && summary.nonzero==21);
    auto bad=t; bad.pop_back(); CHECK(probe::validate_hunter_template(bad,summary)==Status::invalid_length);
    bad=t; bad.push_back(0); CHECK(probe::validate_hunter_template(bad,summary)==Status::invalid_length);
    bad=t; bad[0x1A]=1; CHECK(probe::validate_hunter_template(bad,summary)==Status::malformed_record);
    CHECK(probe::validate_hunter_template(TransportBytes(probe::kHunterTemplateBytes,0),summary)==Status::invalid_argument);
    bad=t; bad[5]=1; CHECK(probe::validate_hunter_template(bad,summary)==Status::ok && summary.empty_armor_slots==4);
    // Builder copies only 0x00..0x70; name, save ID, status, headers stay synthetic.
    const MacAddress mac{2,0x4d,0x48,0xa1,0xb2,0xc3}; TransportBytes native;
    CHECK(probe::build_hall_announcement(mac,"MHNet",native,&t)==Status::ok);
    const std::size_t m=4+30+2+18+2;
    CHECK(std::equal(t.begin(),t.end(),native.begin()+static_cast<std::ptrdiff_t>(m)));
    CHECK(native[m+0x71]==0xa1 && native[m+0x72]==0xb2 && native[m+0x73]==0xc3 && native[m+0x74]==0 && native[m+0xB9]==1 && native[m+0xB8]==0);
    TransportBytes plain; CHECK(probe::build_hall_announcement(mac,"MHNet",plain)==Status::ok);
    for(std::size_t n=0;n<native.size();++n) if(n<m || n>=m+probe::kHunterTemplateBytes) CHECK(native[n]==plain[n]);
    bad=t; bad[0x19]=9; TransportBytes x; CHECK(probe::build_hall_announcement(mac,"MHNet",x,&bad)!=Status::ok && x.empty());
    const PeerConfig local{mac,{127,0,0,2},"MHNetProbe"}, remote{{2,0x4d,0x48,0,0,2},{192,168,1,2},"Expected"};
    const auto v=probe::verify_hall_construction(local,remote,native,probe::kPspAnnounceBytes); CHECK(v.status==Status::ok && v.round_trip);
    // Local file loading: exact size only, bounded read.
    TransportBytes loaded; std::string error;
    const auto good=write_temp(t), shorter=write_temp(TransportBytes(112,1)), longer=write_temp(TransportBytes(200,1)), empty=write_temp({});
    CHECK(probe::load_hunter_template(good,loaded,summary,error)==Status::ok && loaded==t);
    CHECK(probe::load_hunter_template(shorter,loaded,summary,error)==Status::invalid_length);
    CHECK(probe::load_hunter_template(longer,loaded,summary,error)==Status::invalid_length);
    CHECK(probe::load_hunter_template(empty,loaded,summary,error)==Status::invalid_length);
    CHECK(probe::load_hunter_template("/nonexistent/mhnet-template.bin",loaded,summary,error)==Status::not_found);
    // Options: exactly one of template / zero acknowledgement; template only in hall mode.
    probe::Options parsed; std::vector<std::string_view> args;
    for(const auto a:hall_base) if(a!="--accept-unverified-zero-hunter-fields") args.push_back(a);
    auto with=args; with.push_back("--hunter-template"); with.push_back(good); CHECK(probe::parse(with,parsed,error)==Status::ok && parsed.hunter_template);
    auto both=hall_base; both.push_back("--hunter-template"); both.push_back(good); CHECK(probe::parse(both,parsed,error)==Status::invalid_argument);
    std::vector<std::string_view> stray{"--dry-run","--hunter-template",good}; CHECK(probe::parse(stray,parsed,error)==Status::invalid_argument);
    { Server io; Clock clock; hall_test::ScriptedPeer udp; std::ostringstream out; auto o=hall_options(); o.accept_unverified_hunter_fields=false; o.dry_run=true; o.execute=false;
      o.hunter_template=longer; CHECK(probe::run(o,clock,io,out,nullptr,&udp).exit_code==1 && !io.opened && !udp.opened && out.str().find("hunter template rejected")!=std::string::npos);
      o.hunter_template=good; std::ostringstream ok; CHECK(probe::run(o,clock,io,ok,nullptr,&udp).exit_code==0 && !io.opened && !udp.opened);
      CHECK(ok.str().find("game_fields_0x00_0x70=template(bytes=113,nonzero=21,empty_armor_slots=5/5)")!=std::string::npos); }
    // End to end: the transmitted PSP announcement differs from the zero form only in 0x00..0x70.
    { Server io; Clock clock; io.clock=&clock; io.receive_chunk=4096; hall_test::ScriptedPeer udp; std::ostringstream out;
      auto o=hall_options(); o.accept_unverified_hunter_fields=false; o.hunter_template=good;
      udp.on_send=[&](const TransportBytes& b) { if(hall_test::key_of(b)==0x6201) udp.inbound.push_back({{*o.expect_peer_ip,10000},hall_test::synthetic_reply(o.mac,0)}); };
      const auto r=probe::run(o,clock,io,out,nullptr,&udp); const auto& h=r.cycles[0].hall;
      if(r.exit_code) std::cerr<<out.str();
      CHECK(r.exit_code==0 && h.verdict==probe::HallVerdict::accepted_response && h.hunter_template && h.template_empty_armor_slots==5);
      CHECK(udp.count(0x6201)==1 && udp.count(0x6205)==1 && udp.sent.size()==2 && !udp.live);
      auto expected=hall_test::expected_announcement(); std::copy(t.begin(),t.end(),expected.begin()+46);
      CHECK(udp.sent[0].second==expected && udp.sent[1].second==hall_test::expected_departure());
      CHECK(out.str().find("hall_report.01_configuration verified=true opt_ins=execute,hall_announce,experimental_hall,allow_hall_announce_transmission,hunter_template")!=std::string::npos); }
    for(const auto& f:{good,shorter,longer,empty}) CHECK(::unlink(f.c_str())==0);
}

// ---- Stage 4B.6.3A visibility mode (scripted; SYNTHETIC hunter template, pose and peer messages) ----
struct VisFiles { std::string hunter, pose; VisFiles() : hunter(write_temp(synthetic_template())), pose(write_temp(hall_test::synthetic_pose())) {}
    ~VisFiles() { ::unlink(hunter.c_str()); ::unlink(pose.c_str()); } };
probe::Options visibility_options(const VisFiles& f) {
    auto o=hall_options(); o.accept_unverified_hunter_fields=false; o.hunter_template=f.hunter;
    o.hall_visibility=o.allow_status2=true; o.pose_template=f.pose; o.overall_ms=20000; return o;
}
void visibility_arguments() {
    VisFiles f; probe::Options parsed; std::string error;
    std::vector<std::string_view> base;
    for(const auto a:hall_base) if(a!="--accept-unverified-zero-hunter-fields") base.push_back(a);
    base.push_back("--hunter-template"); base.push_back(f.hunter);
    auto vis=base; for(const char* a:{"--hall-visibility","--allow-status2-transmission"}) vis.push_back(a);
    vis.push_back("--pose-template"); vis.push_back(f.pose);
    CHECK(probe::parse(vis,parsed,error)==Status::ok && parsed.hall_visibility && parsed.allow_status2 && parsed.visibility_ms==10000);
    { Server io; Clock clock; hall_test::ScriptedPeer udp; std::ostringstream out; CHECK(probe::run(parsed,clock,io,out,nullptr,&udp).exit_code==0 && !io.opened && !udp.opened);
      const auto t=out.str();
      CHECK(t.find("max_outbound=20 hall_movement=0 departure_grace_ms=500")!=std::string::npos && t.find("key=0x6404_type15 native_bytes=92 psp_bytes=74 codec=ok round_trip=1")!=std::string::npos);
      CHECK(t.find("key=0x6101_status2 native_bytes=222 psp_bytes=186 codec=ok round_trip=1")!=std::string::npos && t.find("key=0x6003 native_bytes=34 psp_bytes=24")!=std::string::npos); }
    // Separate authorization: each visibility gate is required; announcement-only rejects visibility options.
    for(const char* drop:{"--hall-visibility","--allow-status2-transmission","--pose-template"}) {
        std::vector<std::string_view> args; for(std::size_t n=0;n<vis.size();++n) { if(vis[n]==drop) { if(vis[n]=="--pose-template") ++n; continue; } args.push_back(vis[n]); }
        CHECK(probe::parse(args,parsed,error)!=Status::ok);
    }
    for(const auto& extra:std::vector<std::vector<std::string_view>>{{"--allow-status2-transmission"},{"--pose-template",f.pose},{"--visibility-observe-ms","5000"}}) {
        auto args=base; args.insert(args.end(),extra.begin(),extra.end()); CHECK(probe::parse(args,parsed,error)==Status::invalid_argument);
    }
    auto args=vis; args.push_back("--visibility-observe-ms"); args.push_back("999"); CHECK(probe::parse(args,parsed,error)!=Status::ok);
    args=vis; args.push_back("--visibility-observe-ms"); args.push_back("10001"); CHECK(probe::parse(args,parsed,error)!=Status::ok);
    args=vis; args.push_back("--overall-ms"); args.push_back("15000"); CHECK(probe::parse(args,parsed,error)!=Status::ok); // < observe+response+3000+10000+500.
    std::vector<std::string_view> zero; for(std::size_t n=0;n<vis.size();++n) { if(vis[n]=="--hunter-template") { ++n; continue; } zero.push_back(vis[n]); }
    zero.push_back("--accept-unverified-zero-hunter-fields"); CHECK(probe::parse(zero,parsed,error)!=Status::ok);
    std::vector<std::string_view> no_announce{"--dry-run","--hall-visibility","--allow-status2-transmission","--pose-template",f.pose}; CHECK(probe::parse(no_announce,parsed,error)!=Status::ok);
    // Allowlist: announcement-only mode permits 0x6201 and 0x6205 only; status 2 never.
    using K=probe::HallOutbound;
    for(const auto k:{K::presence,K::status2,K::state_reply,K::status1}) CHECK(!probe::hall_outbound_permitted(false,k) && probe::hall_outbound_cap(false,k,2)==0);
    CHECK(probe::hall_outbound_permitted(false,K::announce) && probe::hall_outbound_permitted(false,K::departure));
    unsigned total=0; for(const auto k:{K::announce,K::presence,K::status2,K::state_reply,K::departure,K::status1}) { CHECK(probe::hall_outbound_permitted(true,k)); total+=probe::hall_outbound_cap(true,k,2); }
    CHECK(total==20 && probe::kMaxVisibilityOutbound==20 && probe::hall_outbound_cap(true,K::announce,1)==1);
    // Joiner counters (4B.4.8 progression: 1, 207, 231, 255, 441).
    probe::HallSequencer q; CHECK(q.sequenced(206)==1 && q.transaction()==1 && q.sequenced(24)==207 && q.transaction()==2 && q.sequenced(24)==231 && q.sequenced(186)==255 && q.next_prefix()==441 && q.next_transaction()==3);
    // Pose template validation and builders.
    const auto pose=hall_test::synthetic_pose(); CHECK(probe::validate_pose_template(pose)==Status::ok);
    auto bad=pose; bad.pop_back(); CHECK(probe::validate_pose_template(bad)==Status::invalid_length);
    bad=pose; bad[3]=0x7f; bad[2]=0x80; bad[1]=0; bad[0]=0; CHECK(probe::validate_pose_template(bad)==Status::malformed_record); // +inf X.
    bad=pose; bad[7]=0x7f; bad[6]=0xc0; CHECK(probe::validate_pose_template(bad)==Status::malformed_record);                  // NaN Z.
    CHECK(probe::validate_pose_template(TransportBytes(14,0))==Status::invalid_argument);
    for(std::size_t at=0xA;at<=0xD;++at) { bad=pose; bad[at]=1; CHECK(probe::validate_pose_template(bad)==Status::unsupported_profile); } // Stationary entrance profile only.
    { bad=pose; bad[0xB]=1; const auto file=write_temp(bad); TransportBytes l; CHECK(probe::load_pose_template(file,l,error)==Status::unsupported_profile && error.find("stationary")!=std::string::npos); ::unlink(file.c_str()); }
    TransportBytes loaded; CHECK(probe::load_pose_template(f.pose,loaded,error)==Status::ok && loaded==pose);
    CHECK(probe::load_pose_template("/nonexistent/pose.bin",loaded,error)==Status::not_found);
    TransportBytes b; CHECK(probe::build_hall_minidata({2,0x4d,0x48,0,0,1},synthetic_template(),3,231,3,b)==Status::invalid_argument && b.empty());
    CHECK(probe::build_hall_state_reply("MHNet",kBroadcastMac,pose,4,b)==Status::invalid_mac && b.empty());
    TransportBytes reply; CHECK(probe::build_hall_state_reply("MHNet",{2,0x4d,0x48,0,0,2},pose,4,reply)==Status::ok);
    probe::NativeLobbyView v; CHECK(probe::inspect_native_lobby(reply,v)==Status::ok && v.message && v.x_type==15 && v.key==0x6404 && v.x_destination==v.destination);
}
enum class Vis { full, silent, many_requests, early_request, foreign_requests, peer_joins, peer_leaves, hall_full, status2_fails, cancelled, grace_membership, announce_only_request,
                 late_full_hold, late_full_visible, presence_fails, reply_fails, grace_degraded };
struct VisRun { probe::Result result; std::string text; hall_test::ScriptedPeer udp; Server io; TransportTime departure_at{}, status2_at{}, accepted_at{}; };
void vis_run(Vis mode,VisRun& run,const VisFiles& f) {
    Clock clock; run.io.clock=&clock; run.io.receive_chunk=4096; auto o=visibility_options(f);
    if(mode==Vis::announce_only_request) { o=hall_options(); }
    const MacAddress local=o.mac; const TransportEndpoint peer{*o.expect_peer_ip,10000};
    auto& udp=run.udp; udp.now=[&] { return clock.time; }; std::ostringstream out; bool joined=false; unsigned status2_seen=0;
    if(mode==Vis::status2_fails) udp.fail_send=[](const TransportBytes& b) { return hall_test::key_of(b)==0x6101 ? EPERM : 0; };
    unsigned presence_attempts=0;
    if(mode==Vis::presence_fails) udp.fail_send=[&](const TransportBytes& b) { return hall_test::key_of(b)==0x6003 && ++presence_attempts==3 ? EPERM : 0; };
    if(mode==Vis::reply_fails) udp.fail_send=[](const TransportBytes& b) { return hall_test::key_of(b)==0x6404 ? EPERM : 0; };
    run.io.on_poll=[&] {
        const bool second=(mode==Vis::peer_joins && status2_seen) || (mode==Vis::grace_membership && out.str().find("hall application departure attempted=true")!=std::string::npos);
        if(second && !joined) { auto other=test::peer_bytes(); other[134]=3; other[138]=3; run.io.queue(other); joined=true; }
        if(mode==Vis::peer_leaves && status2_seen && !joined) { run.io.queue(test::disconnect_bytes()); joined=true; }
        if(mode==Vis::grace_degraded && !joined && out.str().find("hall application departure attempted=true")!=std::string::npos) { run.io.dropped=true; joined=true; }
    };
    udp.on_send=[&](const TransportBytes& b) {
        const auto key=hall_test::key_of(b);
        if(key==0x6201 && !run.accepted_at) {
            udp.inbound.push_back({peer,hall_test::synthetic_reply(local,mode==Vis::hall_full?0x8072:0)}); run.accepted_at=clock.time;
            if(mode==Vis::early_request || mode==Vis::announce_only_request) udp.inbound.push_back({peer,hall_test::synthetic_state_request()});
        }
        if(key==0x6003 && mode==Vis::late_full_hold && !status2_seen && hall_test::prefix_of(b)==231)
            udp.inbound.push_back({peer,hall_test::synthetic_reply(local,0x8072)}); // Second presence: inside the join hold, after acceptance.
        if(key==0x6101 && b[26+0x9F]==2) {
            if(!status2_seen++) run.status2_at=clock.time;
            if(status2_seen==1) {
                if(mode==Vis::full || mode==Vis::early_request || mode==Vis::grace_membership || mode==Vis::reply_fails || mode==Vis::grace_degraded)
                    udp.inbound.push_back({peer,hall_test::synthetic_state_request()});
                if(mode==Vis::late_full_visible) udp.inbound.push_back({peer,hall_test::synthetic_reply(local,0x8072)});
                if(mode==Vis::many_requests) for(int n=0;n<4;++n) udp.inbound.push_back({peer,hall_test::synthetic_state_request()});
                if(mode==Vis::foreign_requests) {
                    udp.inbound.push_back({{{192,168,1,9},10000},hall_test::synthetic_state_request()});           // Unknown sender.
                    udp.inbound.push_back({peer,hall_test::synthetic_state_request({2,0x4d,0x48,0,0,7})});        // Not broadcast: wrong recipient.
                }
                if(mode==Vis::cancelled) clock.cancel_at=clock.time+3000;
            }
        }
        if(key==0x6205) run.departure_at=clock.time;
    };
    run.result=probe::run(o,clock,run.io,out,nullptr,&udp); run.text=out.str(); run.io.on_poll=nullptr;
}
void visibility_scenarios() {
    VisFiles f; const auto hunter=synthetic_template(), pose=hall_test::synthetic_pose(); const MacAddress peer_mac{2,0x4d,0x48,0,0,2};
    for(unsigned m=0;m<=static_cast<unsigned>(Vis::grace_degraded);++m) {
        const auto mode=static_cast<Vis>(m); VisRun run; vis_run(mode,run,f);
        const auto& c=run.result.cycles[0]; const auto& h=c.hall; const auto& udp=run.udp;
        const bool success=mode==Vis::full || mode==Vis::silent || mode==Vis::early_request || mode==Vis::foreign_requests || mode==Vis::grace_membership || mode==Vis::announce_only_request;
        const int expected=success?0:mode==Vis::cancelled?130:1;
        if(run.result.exit_code!=expected) std::cerr<<"visibility scenario="<<m<<"\n"<<run.text;
        CHECK(run.result.exit_code==expected);
        // Exact bytes and counter progression for every datagram, in send order, to the expected peer only.
        unsigned prefix=207, txn=2; TransportBytes last_status2; std::array<unsigned,6> counts{};
        for(const auto& [remote,b_]:udp.sent) CHECK(remote.ipv4==Ipv4Address({192,168,1,2}) && remote.port==10000);
        for(std::size_t n=0;n<udp.attempted.size();++n) {
            const auto& b=udp.attempted[n];
            const auto key=hall_test::key_of(b);
            if(key==0x6201) {
                auto expected_announce=hall_test::expected_announcement();
                if(mode!=Vis::announce_only_request) std::copy(hunter.begin(),hunter.end(),expected_announce.begin()+46);
                CHECK(b==expected_announce); ++counts[0]; continue;
            }
            if(key==0x6101 && b==last_status2) { ++counts[2]; continue; }                         // Copy 2: identical bytes, counters not advanced.
            CHECK(hall_test::txn_of(b)==txn);
            if(key==0x6003) { CHECK(b==hall_test::expected_presence(prefix,txn)); prefix+=24; ++counts[1]; }
            else if(key==0x6101 && b[26+0x9F]==2) { CHECK(b==hall_test::expected_minidata(prefix,txn,hunter,2)); last_status2=b; prefix+=186; ++counts[2]; }
            else if(key==0x6404) { CHECK(b==hall_test::expected_state_reply(txn,peer_mac,pose)); ++counts[3]; }
            else if(key==0x6205) { CHECK(b==hall_test::psp(0,0x6205,0,txn,0,kBroadcastMac,0)); ++counts[4]; }
            else if(key==0x6101 && b[26+0x9F]==1) { CHECK(b==hall_test::expected_minidata(prefix,txn,hunter,1)); prefix+=186; ++counts[5]; CHECK(n>0 && hall_test::key_of(udp.attempted[n-1])==0x6205); }
            else CHECK(false);
            ++txn;
        }
        CHECK(counts[0]<=2 && counts[1]<=7 && counts[2]<=6 && counts[3]<=3 && counts[4]<=1 && counts[5]<=1 && udp.sent.size()<=20);
        CHECK(counts[1]>=h.presence_sent && counts[2]>=h.status2_sent && counts[3]>=h.state_replies_sent && counts[4]==h.departure_sent && counts[5]==h.status1_sent);
        if(mode!=Vis::status2_fails && mode!=Vis::presence_fails && mode!=Vis::reply_fails) CHECK(counts[1]==h.presence_sent && counts[2]==h.status2_sent && counts[3]==h.state_replies_sent && udp.attempted.size()==udp.sent.size());
        CHECK(udp.count(0x6402)==0 && h.refused==0 && udp.live==0 && udp.opened==udp.closes && run.io.opened==run.io.closes && !run.io.live && c.terminal==c.admitted);
        CHECK(run.text.find("hall_report.12_verdict")!=std::string::npos && run.text.find("hall_report.14_departure_grace")!=std::string::npos);
        // Presence schedule: first right after acceptance, then every 2 s; status 2 after the 3 s join hold.
        std::vector<TransportTime> presence; for(std::size_t n=0;n<udp.sent.size();++n) if(hall_test::key_of(udp.sent[n].second)==0x6003) presence.push_back(udp.sent_at[n]);
        for(std::size_t n=1;n<presence.size();++n) CHECK(presence[n]-presence[n-1]>=2000 && presence[n]-presence[n-1]<=(mode==Vis::presence_fails?4040U:2040U));
        if(!presence.empty()) CHECK(presence[0]-run.accepted_at<=40);
        if(run.status2_at) CHECK(run.status2_at-run.accepted_at>=3000);
        // Grace: PRO socket closure no earlier than 500 ms after the last departure datagram.
        if(h.departure_sent && mode!=Vis::grace_membership && mode!=Vis::grace_degraded) CHECK(h.grace_completed && h.grace_ms>=500 && run.io.closed_at[0]>=udp.sent_at.back()+500);
        if(mode==Vis::grace_membership) CHECK(h.grace_ms<500 && run.io.closed_at[0]>=udp.sent_at.back());
        switch(mode) {
        case Vis::full:
            CHECK(h.response_verified && h.status2_sent==5 && h.presence_sent==7 && h.state_requests_valid==1 && h.state_replies_sent==1 && h.initialization_evidence);
            CHECK(h.observation_completed && h.observation_ms>=10000 && h.departure_sent==1 && h.status1_sent==1 && h.grace_completed && c.left && c.cleanup_complete);
            CHECK(udp.sent.size()==16 && run.departure_at>=run.status2_at+10000 && std::string(h.visibility_outcome)=="complete" && run.text.find("outcome=complete")!=std::string::npos);
            CHECK(run.text.find("rendered_visibility=operator_confirmation_required")!=std::string::npos && run.text.find("status2_minidata_sent=5")!=std::string::npos); break;
        case Vis::silent: CHECK(h.status2_sent==6 && h.state_replies_sent==0 && !h.initialization_evidence && h.observation_completed && h.status1_sent==1); break;
        case Vis::many_requests:
            CHECK(h.state_requests_valid==4 && h.state_replies_sent==3 && h.state_requests_unanswered==1 && h.observation_completed);
            CHECK(std::string(h.visibility_outcome)=="partial" && counts[4]==1 && counts[5]==1 && run.text.find("outcome=partial")!=std::string::npos); break;
        case Vis::early_request: CHECK(h.state_requests_early==1 && h.state_requests_valid==1 && h.state_replies_sent==1); break;
        case Vis::foreign_requests: CHECK(h.state_replies_sent==0 && h.state_requests_valid==0 && h.bridge.rejected_source>=1 && h.translation_rejected>=1); break;
        case Vis::peer_joins:
            CHECK(h.verdict==probe::HallVerdict::accepted_response && h.membership_change==probe::HallMembershipChange::after_announcement && !h.observation_completed);
            CHECK(!h.departure_attempted && h.departure_status==Status::identity_conflict && counts[4]==0 && counts[5]==0 && c.left); break;
        case Vis::peer_leaves: CHECK(h.departure_status==Status::not_found && counts[4]==0 && !h.observation_completed && c.left); break;
        case Vis::hall_full: CHECK(h.late_hall_full_replies==0 && h.verdict==probe::HallVerdict::hall_full && counts[1]==0 && counts[2]==0 && counts[4]==1 && counts[5]==0); break;
        case Vis::status2_fails: CHECK(h.status2_sent==0 && h.other_failed>=1 && h.visibility_status==Status::transport_failure && counts[4]==1 && counts[5]==0 && c.left); break;
        case Vis::cancelled: CHECK(h.departure_status==Status::cancelled && counts[4]==0 && c.status==Status::cancelled && !h.observation_completed); break;
        case Vis::grace_membership: CHECK(h.observation_completed && counts[4]==1 && counts[5]==1 && !h.grace_completed && h.grace_status==Status::identity_conflict && c.left); break;
        case Vis::announce_only_request:
            CHECK(!h.visibility_requested && h.state_requests_early==1 && counts[1]==0 && counts[2]==0 && counts[3]==0 && counts[5]==0 && counts[4]==1 && h.grace_completed);
            CHECK(run.text.find("hall_report.13_visibility")==std::string::npos); break;
        case Vis::late_full_hold:   // Conflicting hall-full before status 2: activation aborted, departure only.
            CHECK(h.verdict==probe::HallVerdict::accepted_response && h.late_hall_full_replies==1 && h.visibility_status==Status::refused);
            CHECK(counts[2]==0 && counts[4]==1 && counts[5]==0 && h.status2_sent==0 && !h.observation_completed && c.left && c.cleanup_complete); break;
        case Vis::late_full_visible: // After status 2: visibility traffic stops, departure and status 1 follow.
            CHECK(h.late_hall_full_replies==1 && h.visibility_status==Status::refused && h.status2_sent>=1 && !h.observation_completed);
            CHECK(counts[4]==1 && counts[5]==1 && run.departure_at<run.status2_at+500 && c.left); break;
        case Vis::presence_fails:
            CHECK(h.presence_failed==1 && h.observation_completed && std::string(h.visibility_outcome)=="partial" && counts[4]==1 && counts[5]==1);
            CHECK(run.text.find("presence_failed=1")!=std::string::npos); break;
        case Vis::reply_fails:
            CHECK(h.state_reply_failed==1 && h.state_replies_sent==0 && h.state_requests_valid==1 && std::string(h.visibility_outcome)=="partial" && counts[4]==1); break;
        case Vis::grace_degraded:   // Control loss during the grace: never reported as a healthy grace.
            CHECK(h.observation_completed && counts[4]==1 && counts[5]==1 && !h.grace_completed && h.grace_status!=Status::ok && h.grace_ms<500); break;
        }
    }
}

// ---- Stage 4B.6.4A movement mode (scripted; SYNTHETIC template, pose, path and peer messages) ----
struct MoveFiles : VisFiles { std::string path; MoveFiles() : path(write_temp(hall_test::encode_path(hall_test::synthetic_path()))) {} ~MoveFiles() { ::unlink(path.c_str()); } };
probe::Options movement_options(const MoveFiles& f) {
    auto o=visibility_options(f); o.hall_movement=o.allow_movement=true; o.movement_template=f.path; return o;
}
void movement_arguments() {
    MoveFiles f; probe::Options parsed; std::string error;
    std::vector<std::string_view> vis;
    for(const auto a:hall_base) if(a!="--accept-unverified-zero-hunter-fields") vis.push_back(a);
    for(const auto& a:std::vector<std::string_view>{"--hunter-template",f.hunter,"--hall-visibility","--allow-status2-transmission","--pose-template",f.pose}) vis.push_back(a);
    auto mv=vis; for(const auto& a:std::vector<std::string_view>{"--hall-movement","--allow-movement-transmission","--movement-template",f.path}) mv.push_back(a);
    CHECK(probe::parse(mv,parsed,error)==Status::ok && parsed.hall_movement && parsed.allow_movement);
    { Server io; Clock clock; hall_test::ScriptedPeer udp; std::ostringstream out; CHECK(probe::run(parsed,clock,io,out,nullptr,&udp).exit_code==0 && !io.opened && !udp.opened);
      const auto t=out.str();
      CHECK(t.find("hall movement template samples=4 walking=2 standing=2 path_ms=2668 key=0x6402_type10 native_bytes=92 psp_bytes=74 codec_round_trip=1 fits_window=1")!=std::string::npos);
      CHECK(t.find("0x6402_type10x15 max_outbound=35 hall_movement=1")!=std::string::npos); }
    for(const char* drop:{"--hall-movement","--allow-movement-transmission","--movement-template"}) {
        std::vector<std::string_view> args; for(std::size_t n=0;n<mv.size();++n) { if(mv[n]==drop) { if(mv[n]=="--movement-template") ++n; continue; } args.push_back(mv[n]); }
        CHECK(probe::parse(args,parsed,error)!=Status::ok);
    }
    // Movement requires visibility: drop the visibility opt-in.
    std::vector<std::string_view> no_vis; for(const auto a:mv) if(a!="--hall-visibility") no_vis.push_back(a); CHECK(probe::parse(no_vis,parsed,error)!=Status::ok);
    for(const auto& extra:std::vector<std::vector<std::string_view>>{{"--allow-movement-transmission"},{"--movement-template",f.path}}) {
        auto args=vis; args.insert(args.end(),extra.begin(),extra.end()); CHECK(probe::parse(args,parsed,error)==Status::invalid_argument);
        std::vector<std::string_view> legacy{"--dry-run"}; legacy.insert(legacy.end(),extra.begin(),extra.end()); CHECK(probe::parse(legacy,parsed,error)==Status::invalid_argument);
    }
    // Type 10 is permitted only in movement mode, with exact caps.
    using K=probe::HallOutbound; using M=probe::HallMode;
    for(const auto m:{M::announce,M::visibility}) for(const auto k:{K::walk,K::stationary}) CHECK(!probe::hall_outbound_permitted(m,k) && probe::hall_outbound_cap(m,k,2)==0);
    CHECK(probe::hall_outbound_cap(M::movement,K::walk,2)==6 && probe::hall_outbound_cap(M::movement,K::stationary,2)==15 && probe::kMaxType10==15);
    CHECK(probe::hall_outbound_total_cap(M::announce,2)==3 && probe::hall_outbound_total_cap(M::visibility,2)==20 && probe::hall_outbound_total_cap(M::movement,2)==35);
    for(const auto k:{K::announce,K::presence,K::status2,K::state_reply,K::departure,K::status1}) CHECK(probe::hall_outbound_cap(M::movement,k,2)==probe::hall_outbound_cap(M::visibility,k,2));
    // Template validation (synthetic paths).
    const auto pose=hall_test::synthetic_pose(); std::vector<probe::MovementSample> out;
    CHECK(probe::parse_movement_template(hall_test::encode_path(hall_test::synthetic_path()),pose,out)==Status::ok && out.size()==4 && out[1].x==290.F && out[3].motion==0);
    auto path=hall_test::synthetic_path();
    const auto bad=[&](std::vector<hall_test::SyntheticSample> p,Status expected,std::uint8_t state=0) { std::vector<probe::MovementSample> o; CHECK(probe::parse_movement_template(hall_test::encode_path(p,state),pose,o)==expected && o.empty()); };
    bad({path[0]},Status::invalid_length);                                                          // One sample.
    { auto p=path; p.insert(p.end(),{path[3],path[3],path[3]}); bad(p,Status::invalid_length); }     // Seven samples.
    bad(path,Status::unsupported_profile,6);                                                        // State 6.
    { auto p=path; p[1].motion=2; bad(p,Status::unsupported_profile); }                              // Running.
    { auto p=path; p[3].motion=1; bad(p,Status::unsupported_profile); }                              // Missing final standing (walking after stop).
    { auto p=path; p.pop_back(); p.back().motion=1; bad(p,Status::unsupported_profile); }           // Ends walking.
    { auto p=path; p[0].x=250.F; bad(p,Status::too_large); }                                          // Spawn mismatch: 150 from spawn.
    { auto p=path; p[1].x=330.F; bad(p,Status::too_large); }                                          // Step 152.
    { auto p=path; p[0].heading=0xC000; bad(p,Status::malformed_record); }                           // Faces -X while walking +X.
    { auto p=path; p[3].heading=0x5000; bad(p,Status::malformed_record); }                           // Standing turns.
    { auto p=path; p[1].z=std::numeric_limits<float>::quiet_NaN(); bad(p,Status::malformed_record); }
    { TransportBytes t=hall_test::encode_path(path); t.pop_back(); std::vector<probe::MovementSample> o; CHECK(probe::parse_movement_template(t,pose,o)==Status::invalid_length); }
    { std::vector<probe::MovementSample> o; auto moving=pose; moving[0xC]=1; CHECK(probe::parse_movement_template(hall_test::encode_path(path),moving,o)==Status::invalid_argument); }
    TransportBytes file_bytes; const auto bad_file=write_temp(hall_test::encode_path(path,6));
    CHECK(probe::load_movement_template(bad_file,pose,out,error)==Status::unsupported_profile && error.find("state 0")!=std::string::npos); ::unlink(bad_file.c_str());
    // Builder: native type 10 round-trips through the codec to the expected PSP size.
    TransportBytes native; CHECK(probe::build_hall_movement("MHNet",{178.F,200.F,0x4000,0,1},6,native)==Status::ok && native.size()==92);
    const PeerConfig local{{2,0x4d,0x48,0,0,1},{127,0,0,2},"MHNetProbe"}, remote{{2,0x4d,0x48,0,0,2},{192,168,1,2},"Expected"};
    const auto v=probe::verify_hall_construction(local,remote,native,probe::kPspMovementBytes); CHECK(v.status==Status::ok && v.round_trip);
    probe::NativeLobbyView view; CHECK(probe::inspect_native_lobby(native,view)==Status::ok && view.message && view.x_type==10 && view.key==0x6402 && view.repeat==0 && view.sequence==0);
    TransportBytes x; CHECK(probe::build_hall_movement("MHNet",{1.F,2.F,0,6,0},6,x)==Status::malformed_record && x.empty());
}
enum class Mv { full, no_init, window_short, send_fail, peer_joins, delayed_tick, late_full, would_block, deadline_cross, scheduler_delay };
void movement_scenarios() {
    MoveFiles f; const auto hunter=synthetic_template(), pose=hall_test::synthetic_pose(); const MacAddress peer_mac{2,0x4d,0x48,0,0,2};
    const auto path=hall_test::synthetic_path();
    for(unsigned m=0;m<=static_cast<unsigned>(Mv::scheduler_delay);++m) {
        const auto mode=static_cast<Mv>(m);
        Clock clock; Server io; io.clock=&clock; io.receive_chunk=4096; hall_test::ScriptedPeer udp; udp.now=[&] { return clock.time; };
        auto o=movement_options(f); if(mode==Mv::window_short) o.visibility_ms=1000; if(mode==Mv::deadline_cross || mode==Mv::scheduler_delay) o.visibility_ms=4000;
        const TransportEndpoint peer{*o.expect_peer_ip,10000}; std::ostringstream out;
        bool accepted=false, requested=false, second=false, joined=false; unsigned moves=0;
        if(mode==Mv::send_fail) udp.fail_send=[&](const TransportBytes& b) { return hall_test::key_of(b)==0x6402 && ++moves==2 ? EPERM : 0; };
        // would_block: the 2nd type-10 update is blocked (EAGAIN) for 400 ms, then succeeds.
        // deadline_cross: the 4th trajectory update is blocked past the observation deadline.
        std::vector<TransportBytes> distinct; TransportTime blocked_since=0;
        if(mode==Mv::would_block || mode==Mv::deadline_cross) udp.fail_send=[&](const TransportBytes& b) {
            if(hall_test::key_of(b)!=0x6402) return 0;
            if(std::find(distinct.begin(),distinct.end(),b)==distinct.end()) distinct.push_back(b);
            const std::size_t index=static_cast<std::size_t>(std::find(distinct.begin(),distinct.end(),b)-distinct.begin());
            const std::size_t target=mode==Mv::would_block?1:3;
            if(index!=target) return 0;
            if(!blocked_since) blocked_since=clock.time;
            return clock.time<blocked_since+(mode==Mv::would_block?400U:2000U) ? EAGAIN : 0;
        };
        io.on_poll=[&] { if(mode==Mv::peer_joins && !joined && udp.count(0x6402)>=2) { auto other=test::peer_bytes(); other[134]=3; other[138]=3; io.queue(other); joined=true; } };
        udp.on_send=[&](const TransportBytes& b) {
            const auto key=hall_test::key_of(b);
            if(key==0x6201 && !accepted) { udp.inbound.push_back({peer,hall_test::synthetic_reply(o.mac,0)}); accepted=true; }
            if(key==0x6101 && b[26+0x9F]==2 && !requested && mode!=Mv::no_init) { udp.inbound.push_back({peer,hall_test::synthetic_state_request()}); requested=true; }
            if(key==0x6402) {
                if(mode==Mv::delayed_tick && udp.count(0x6402)==1) { clock.jump_at=clock.time; clock.jump_by=3000; }
                if(mode==Mv::scheduler_delay && udp.count(0x6402)==1) { clock.jump_at=clock.time; clock.jump_by=3000; }
                if(mode==Mv::late_full && udp.count(0x6402)==2) udp.inbound.push_back({peer,hall_test::synthetic_reply(o.mac,0x8072)});
                // After the path: a second state request must be answered with the latest transmitted target.
                if(mode==Mv::full && !second && b[58+0xC]==0 && udp.count(0x6402)==static_cast<std::size_t>(path.size())) { udp.inbound.push_back({peer,hall_test::synthetic_state_request()}); second=true; }
            }
        };
        const auto r=probe::run(o,clock,io,out,nullptr,&udp); const auto text=out.str(); io.on_poll=nullptr;
        const auto& c=r.cycles[0]; const auto& h=c.hall;
        const int expected=mode==Mv::full||mode==Mv::delayed_tick||mode==Mv::would_block?0:1;
        if(r.exit_code!=expected) std::cerr<<"movement scenario="<<m<<"\n"<<text;
        CHECK(r.exit_code==expected);
        // Exact bytes and counter progression of every attempted datagram (sent or failed).
        unsigned prefix=207, txn=2, path_index=0; TransportBytes last_status2; std::vector<TransportTime> move_at; TransportTime first_reply_at=0;
        TransportBytes latest_pose=pose; std::size_t replies=0;
        for(std::size_t n=0;n<udp.attempted.size();++n) {
            const auto& b=udp.attempted[n]; const auto key=hall_test::key_of(b);
            if(key==0x6201) continue;
            if(key==0x6402 && std::find(udp.attempted.begin(),udp.attempted.begin()+static_cast<std::ptrdiff_t>(n),b)!=udp.attempted.begin()+static_cast<std::ptrdiff_t>(n)) continue; // Same operation retried after would_block.
            if(key==0x6101 && b==last_status2) continue;
            CHECK(hall_test::txn_of(b)==txn);
            if(key==0x6003) { CHECK(b==hall_test::expected_presence(prefix,txn)); prefix+=24; }
            else if(key==0x6101 && b[26+0x9F]==2) { CHECK(b==hall_test::expected_minidata(prefix,txn,hunter,2)); last_status2=b; prefix+=186; }
            else if(key==0x6101) { CHECK(b==hall_test::expected_minidata(prefix,txn,hunter,1)); prefix+=186; }
            else if(key==0x6404) { CHECK(b==hall_test::expected_state_reply(txn,peer_mac,latest_pose)); ++replies; }
            else if(key==0x6205) CHECK(b==hall_test::psp(0,0x6205,0,txn,0,kBroadcastMac,0));
            else if(key==0x6402) {
                const auto& s=path[std::min<std::size_t>(path_index,path.size()-1)];
                CHECK(b==hall_test::expected_movement(txn,s.x,s.z,s.heading,s.motion));
                const bool ok=std::find_if(udp.sent.begin(),udp.sent.end(),[&](const auto& e) { return e.second==b; })!=udp.sent.end();
                if(ok) { latest_pose=pose; std::memcpy(latest_pose.data(),&s.x,4); std::memcpy(latest_pose.data()+4,&s.z,4); latest_pose[8]=static_cast<std::uint8_t>(s.heading); latest_pose[9]=static_cast<std::uint8_t>(s.heading>>8); latest_pose[0xC]=s.motion; }
                ++path_index;
            } else CHECK(false);
            ++txn;
        }
        for(std::size_t n=0;n<udp.sent.size();++n) {
            const auto key=hall_test::key_of(udp.sent[n].second);
            if(key==0x6402) move_at.push_back(udp.sent_at[n]);
            if(key==0x6404 && !first_reply_at) first_reply_at=udp.sent_at[n];
            CHECK(udp.sent[n].first.ipv4==Ipv4Address({192,168,1,2}));
        }
        // Caps, schedule and closure.
        CHECK(udp.count(0x6402)<=15 && udp.sent.size()<=35 && udp.count(0x6205)<=1 && h.refused==0);
        CHECK(udp.live==0 && udp.opened==udp.closes && io.opened==io.closes && !io.live && c.terminal==c.admitted);
        if(!move_at.empty()) {
            CHECK(first_reply_at && move_at[0]>=first_reply_at+1000);
            // Successful-send spacing (not submission spacing), and no successful type 10 after the window.
            const bool delayed=mode==Mv::delayed_tick||mode==Mv::would_block||mode==Mv::scheduler_delay||mode==Mv::deadline_cross;
            for(std::size_t n=1;n<move_at.size();++n) CHECK(move_at[n]-move_at[n-1]>=667 && (delayed || move_at[n]-move_at[n-1]<=700));
            TransportTime status2_at=0; for(std::size_t n=0;n<udp.sent.size();++n) if(!status2_at && hall_test::key_of(udp.sent[n].second)==0x6101 && udp.sent[n].second[26+0x9F]==2) status2_at=udp.sent_at[n];
            for(const auto t:move_at) CHECK(t<status2_at+o.visibility_ms);
        }
        CHECK(text.find("hall_report.15_movement")!=std::string::npos);
        switch(mode) {
        case Mv::full:
            CHECK(h.movement_started && h.movement_completed && std::string(h.movement_status)=="completed" && h.walk_sent==4 && h.stationary_sent>=1);
            CHECK(h.replies_after_movement==1 && std::string(h.reply_pose)=="latest_transmitted_target" && replies==2 && h.status1_sent==1 && h.departure_sent==1);
            CHECK(h.walking_motion_sent==2 && h.trajectory_standing_sent==2 && text.find("trajectory_sent=4/4 walking_updates=2 trajectory_standing_updates=2 final_standing_repeats=")!=std::string::npos);
            CHECK(std::string(h.visibility_outcome)=="complete" && h.grace_completed && udp.count(0x6402)==h.walk_sent+h.stationary_sent); break;
        case Mv::no_init: CHECK(udp.count(0x6402)==0 && !h.movement_started && std::string(h.movement_status)=="not_started_no_state_exchange" && h.departure_sent==1); break;
        case Mv::window_short: CHECK(udp.count(0x6402)==0 && std::string(h.movement_status)=="not_started_window" && h.state_replies_sent==1); break;
        case Mv::send_fail:
            CHECK(h.walk_sent==1 && h.type10_failed==1 && udp.count(0x6402)==1 && std::string(h.movement_status)=="send_failed" && udp.attempted.size()>udp.sent.size());
            CHECK(h.departure_sent==1 && h.status1_sent==1 && c.left); break;
        case Mv::peer_joins: CHECK(h.membership_change==probe::HallMembershipChange::after_announcement && !h.departure_attempted && udp.count(0x6205)==0 && udp.count(0x6402)<=3); break;
        case Mv::delayed_tick: CHECK(h.movement_completed && h.walk_sent==4); break;
        case Mv::would_block:
            CHECK(h.movement_completed && h.walk_sent==4 && h.type10_failed==0 && move_at.size()>=2 && move_at[1]-move_at[0]>=1000 && move_at[2]-move_at[1]>=667); break;
        case Mv::deadline_cross:
            CHECK(!h.movement_completed && h.walk_sent==3 && h.type10_failed==0 && std::string(h.movement_status)=="incomplete_window" && udp.count(0x6402)==3);
            CHECK(std::string(h.visibility_outcome)=="partial" && h.departure_sent==1 && h.status1_sent==1 && udp.attempted.size()>udp.sent.size()); break;
        case Mv::scheduler_delay:
            CHECK(!h.movement_completed && h.walk_sent==1 && std::string(h.movement_status)=="incomplete_window" && h.departure_sent==1); break;
        case Mv::late_full: CHECK(h.late_hall_full_replies==1 && udp.count(0x6402)==2 && h.departure_sent==1 && h.status1_sent==1 && std::string(h.movement_status)=="stopped"); break;
        }
    }
}
void suite() {
    validation(); progression(); optional_observation_and_errors(); failures(); explicit_source_binding(); reconnect_delay();
    shared_arguments(); shared_group_guards(); shared_success(); shared_failures(); shared_boundary_failures(); shared_epoch_predicate(); pdp_diagnostic();
    hall_arguments(); hall_data_plane_isolation(); hall_construction(); hall_scenarios(); hall_template(); visibility_arguments(); visibility_scenarios(); movement_arguments(); movement_scenarios();
    CHECK(opened_total==close_total && live_total==0 && duplicate_total==0);
    std::cout<<"Probe scripted descriptors: "<<opened_total<<" opened, "<<close_total<<" close calls, "<<live_total<<" live, "<<duplicate_total<<" duplicate closes\n";
}
}
int main() { return test::run("pro_probe (scripted; no OS sockets)",suite); }
