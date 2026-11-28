#include "pro_probe.hpp"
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
        out={read&&(response_begin<response_end||(logged&&mode==Mode::eof)||(joins && mode==Mode::reject_join)),write&&mode!=Mode::stalled,false,false}; return {1,0};
    }
    SocketCall socket_error(int) noexcept override { return {mode==Mode::refused?ECONNREFUSED:0,0}; }
    SocketCall peer(int,TransportEndpoint& out) noexcept override { out={{127,0,0,1},27312}; return {0,0}; }
    SocketCall local(int,TransportEndpoint& out) noexcept override { out={reported_source.value_or(bound_source?bound_source->ipv4:Ipv4Address{127,0,0,1}),49152}; return {0,0}; }
    void queue(const ProBytes& bytes) {
        CHECK(response_end+bytes.size()<=responses.size()); std::copy(bytes.begin(),bytes.end(),responses.begin()+static_cast<std::ptrdiff_t>(response_end)); response_end+=bytes.size();
    }
    SocketCall send(int,const std::uint8_t* data,std::size_t size) noexcept override {
        if(would_block) { would_block=false; return {-1,EAGAIN}; }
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
                    auto first=test::scan_bytes(); queue(first); auto second=first; second[8]='1'; second[14]=10; queue(second);
                }
                if(mode!=Mode::scan_timeout) queue({5});
            } else if(opcode==2) {
                const auto expected=test::group_bytes();
                if(!std::equal(expected.begin(),expected.end(),history.begin()+static_cast<std::ptrdiff_t>(record_begin))) protocol_error=true;
                ++joins;
                // A legacy rejection closes the stream; there is no join-rejection ACK.
                if(mode!=Mode::reject_join && mode!=Mode::join_timeout) { group=true; if(early_peer) queue(test::peer_bytes()); queue(test::bssid_bytes()); }
            } else if(opcode==0) ++pings;
            else if(opcode==3) { if(!group) protocol_error=true; ++leaves; group=false; }
            else protocol_error=true;
            record_begin=history_size; expected_size=1;
        }
        return {static_cast<std::int64_t>(n),0};
    }
    SocketCall receive(int,std::uint8_t* data,std::size_t size) noexcept override {
        if(response_begin==response_end) return (logged&&mode==Mode::eof)||(joins&&mode==Mode::reject_join)?SocketCall{0,0}:SocketCall{-1,EAGAIN};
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
void suite() {
    validation(); progression(); optional_observation_and_errors(); failures(); explicit_source_binding(); reconnect_delay();
    CHECK(opened_total==close_total && live_total==0 && duplicate_total==0);
    std::cout<<"Probe scripted descriptors: "<<opened_total<<" opened, "<<close_total<<" close calls, "<<live_total<<" live, "<<duplicate_total<<" duplicate closes\n";
}
}
int main() { return test::run("pro_probe (scripted; no OS sockets)",suite); }
