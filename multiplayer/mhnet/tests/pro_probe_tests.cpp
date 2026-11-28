#include "pro_probe.hpp"
#include "pdp_capture_fixture.hpp"
#include "mhnet/room.hpp"
#include "fake_transport.hpp"
#include "loopback_control_fixture.hpp"
#include <algorithm>
#include <cerrno>
#include <limits>
#include <sstream>
using namespace mhnet;
namespace {
class Clock final : public probe::Runtime {
public:
    TransportTime time{1000}, cancel_at{std::numeric_limits<TransportTime>::max()};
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
        time+=elapsed; return wait_status;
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
    SocketCall poll(int,bool read,bool write,SocketReady& out) noexcept override {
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
void suite() {
    validation(); progression(); optional_observation_and_errors(); failures(); explicit_source_binding(); reconnect_delay();
    shared_arguments(); shared_group_guards(); shared_success(); shared_failures(); shared_boundary_failures(); shared_epoch_predicate(); pdp_diagnostic();
    CHECK(opened_total==close_total && live_total==0 && duplicate_total==0);
    std::cout<<"Probe scripted descriptors: "<<opened_total<<" opened, "<<close_total<<" close calls, "<<live_total<<" live, "<<duplicate_total<<" duplicate closes\n";
}
}
int main() { return test::run("pro_probe (scripted; no OS sockets)",suite); }
