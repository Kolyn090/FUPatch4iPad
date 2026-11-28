#include "mhnet/control_socket.hpp"
#include "fake_transport.hpp"
#include "loopback_control_fixture.hpp"
#include "allocation_failure.hpp"
#include <deque>
#include <limits>
#include <string_view>
#include <iomanip>
#include <sstream>
using namespace mhnet;
namespace {
SessionConfiguration config(std::size_t events=128) {
    SessionConfiguration c; c.local=test::peer(1); c.server={{127,0,0,1},27312}; c.events=events; return c;
}
std::size_t scripted_opened{}, scripted_closes{}, scripted_live{}, scripted_duplicates{};
// Scripted OS results, not claims about kernel behavior. Fixed storage in noexcept calls.
class Calls final : public ControlSocketSyscalls {
public:
    int fd{42}, setup_error{}, cloexec_error{}, sigpipe_error{}, bind_error{}, connect_error{EINPROGRESS}, so_error{}, peer_error{}, read_error{}, close_error{}, open_error{}, poll_error{};
    bool ready{true}, eof{}, bad_peer{}, bad_local{}, fail_after_send{}, fail_after_read{}, fail_after_error{}, fail_after_eof{};
    std::size_t opened{}, closes{}, live{}, duplicate_closes{}, sends{}, reads{}, max_read{}, binds{};
    std::array<std::uint8_t,32768> transmitted{}, incoming{}; std::size_t sent{}, in_begin{}, in_end{};
    std::array<SocketCall,32> send_script{}; std::size_t script_size{}, script_cursor{};
    std::size_t read_chunk{4096};
    std::optional<TransportEndpoint> local_override{}; TransportEndpoint last_bind{};
    std::size_t connects{}, call_order{}, bind_order{}, connect_order{}; int local_error{};
    ~Calls() override { scripted_opened+=opened; scripted_closes+=closes; scripted_live+=live; scripted_duplicates+=duplicate_closes; }
    SocketCall open() noexcept override { if(open_error)return{-1,open_error}; ++opened; ++live; return{fd,0}; }
    SocketCall nonblocking(int) noexcept override { return setup_error?SocketCall{-1,setup_error}:SocketCall{0,0}; }
    SocketCall close_on_exec(int) noexcept override { return cloexec_error?SocketCall{-1,cloexec_error}:SocketCall{0,0}; }
    SocketCall no_sigpipe(int) noexcept override { return sigpipe_error?SocketCall{-1,sigpipe_error}:SocketCall{0,0}; }
    SocketCall bind(int,TransportEndpoint endpoint) noexcept override { ++binds; last_bind=endpoint; bind_order=++call_order; return bind_error?SocketCall{-1,bind_error}:SocketCall{0,0}; }
    SocketCall connect(int,TransportEndpoint) noexcept override { ++connects; connect_order=++call_order; return connect_error?SocketCall{-1,connect_error}:SocketCall{0,0}; }
    SocketCall poll(int,bool read,bool write,SocketReady& out) noexcept override {
        if(poll_error) { const auto e=poll_error; poll_error=0; return{-1,e}; }
        out={read&&(in_begin<in_end||eof||read_error),write&&ready,false,eof}; return{1,0};
    }
    SocketCall socket_error(int) noexcept override { return{so_error,0}; }
    SocketCall peer(int,TransportEndpoint& out) noexcept override {
        if(peer_error) return{-1,peer_error}; out={{127,0,0,1},static_cast<std::uint16_t>(bad_peer?123:27312)}; return{0,0};
    }
    SocketCall local(int,TransportEndpoint& out) noexcept override {
        if(local_error) return {-1,local_error};
        out=local_override.value_or(TransportEndpoint{{127,0,0,static_cast<std::uint8_t>(bad_local?2:1)},49152}); return {0,0};
    }
    SocketCall send(int,const std::uint8_t* data,std::size_t size) noexcept override {
        ++sends; SocketCall r{static_cast<std::int64_t>(size),0};
        if(script_cursor<script_size) { r=send_script[script_cursor++]; if(r.value>static_cast<std::int64_t>(size)) r.value=static_cast<std::int64_t>(size); }
        if(r.value>0) { const auto n=static_cast<std::size_t>(r.value); if(sent+n>transmitted.size()) return{-1,ENOBUFS};
            std::copy_n(data,n,transmitted.data()+sent); sent+=n; if(fail_after_send) { test::fail_allocation_after=0; fail_after_send=false; } }
        if(r.value<0 && fail_after_error) { test::fail_allocation_after=0; fail_after_error=false; }
        return r;
    }
    SocketCall receive(int,std::uint8_t* data,std::size_t size) noexcept override {
        ++reads; max_read=std::max(max_read,size);
        if(read_error) { const auto e=read_error; read_error=0; return{-1,e}; }
        if(in_begin==in_end) {
            if(eof && fail_after_eof) { test::fail_allocation_after=0; fail_after_eof=false; }
            return eof?SocketCall{0,0}:SocketCall{-1,EAGAIN};
        }
        const auto n=std::min({size,read_chunk,in_end-in_begin}); std::copy_n(incoming.data()+in_begin,n,data); in_begin+=n;
        if(fail_after_read) { test::fail_allocation_after=0; fail_after_read=false; }
        return{static_cast<std::int64_t>(n),0};
    }
    SocketCall close(int) noexcept override { ++closes; if(!live) ++duplicate_closes; else --live; in_begin=in_end=0; eof=false; return close_error?SocketCall{-1,close_error}:SocketCall{0,0}; }
    void input(const ProBytes& b) { CHECK(in_end+b.size()<=incoming.size()); std::copy(b.begin(),b.end(),incoming.begin()+static_cast<std::ptrdiff_t>(in_end)); in_end+=b.size(); }
    ProBytes wire() const { return {transmitted.begin(),transmitted.begin()+static_cast<std::ptrdiff_t>(sent)}; }
};
std::unique_ptr<ControlSocket> make(Calls& io, ControlSocketOptions options={}, SessionConfiguration c=config()) {
    std::unique_ptr<ControlSocket> s; CHECK(ControlSocket::create(c,options,s,io)==Status::ok); return s;
}
std::vector<SessionEvent> drain(ControlSocket& s) {
    std::vector<SessionEvent> all;
    for(int i=0;i<20;++i) {
        std::vector<SessionEvent> batch; CHECK(s.poll_events(256,batch)==Status::ok);
        if(batch.empty()) return all;
        all.insert(all.end(),batch.begin(),batch.end());
    }
    CHECK(false); return all;
}
SessionSnapshot snap(ControlSocket& s) { SessionSnapshot x; CHECK(s.snapshot(x)==Status::ok); return x; }
void steps(ControlSocket& s,int count=40,TransportTime time=0,bool consume=true) {
    for(int i=0;i<count && s.view().token.descriptor>=0;++i) {
        const auto r=s.step(s.view().token,time);
        CHECK(r==Status::ok || r==Status::would_block || r==Status::capacity_reached || r==Status::resource_exhausted ||
              r==Status::truncated || r==Status::disconnected || r==Status::unsupported_opcode || r==Status::transport_failure || r==Status::timeout || r==Status::invalid_state);
        if(consume) drain(s);
    }
}
void establish(ControlSocket& s) {
    CHECK(s.start(0)==Status::pending); steps(s); CHECK(s.view().phase==ControlSocketPhase::connected); drain(s);
}
void logged(ControlSocket& s,Calls& io) {
    establish(s); ProOperationToken op; CHECK(s.login(op)==Status::ok); steps(s,350);
    CHECK(io.wire()==test::login_bytes()); CHECK(snap(s).control.login_fully_written); CHECK(!snap(s).control.server_responsive); CHECK(!s.view().want_write && !s.view().needs_step);
}
void establishment() {
    for(auto ip: {Ipv4Address{0,0,0,0},Ipv4Address{127,0,0,2},Ipv4Address{192,168,1,2},Ipv4Address{224,0,0,1},Ipv4Address{255,255,255,255},Ipv4Address{8,8,8,8}}) {
        Calls io; auto c=config(); c.server.ipv4=ip; std::unique_ptr<ControlSocket> s;
        CHECK(ControlSocket::create(c,{},s,io)==Status::invalid_endpoint && !s && io.opened==0);
    }
    Calls io; auto c=config(); c.server.port=0; std::unique_ptr<ControlSocket> s;
    CHECK(ControlSocket::create(c,{},s,io)==Status::invalid_endpoint);
    c=config(); c.synthetic_transport_io=true; CHECK(ControlSocket::create(c,{},s,io)==Status::unsupported_profile);
    ControlSocketOptions o; o.source=TransportEndpoint{{0,0,0,0},0}; CHECK(ControlSocket::create(config(),o,s,io)==Status::invalid_endpoint);
    for(int scenario=0;scenario<10;++scenario) {
        Calls f; auto owner=make(f);
        if(scenario==0) f.open_error=EMFILE;
        if(scenario==1) f.setup_error=EINVAL;
        if(scenario==2) f.connect_error=ECONNREFUSED;
        if(scenario==3) f.so_error=ECONNREFUSED;
        if(scenario==4) f.bad_peer=true;
        if(scenario==5) f.bad_local=true;
        if(scenario==6) f.peer_error=ENOTCONN;
        if(scenario==7) f.ready=false;
        if(scenario==8) f.connect_error=0;
        if(scenario==9) f.poll_error=EINTR;
        const auto r=owner->start(0);
        if(scenario<=2) CHECK(r==(scenario==2?Status::refused:Status::transport_failure));
        else {
            CHECK(r==Status::pending);
            for(int n=0;n<8 && owner->view().token.descriptor>=0;++n) owner->step(owner->view().token,0);
            if(scenario==3) CHECK(owner->view().status==Status::refused && owner->health().connection==0);
            if(scenario==4 || scenario==5) CHECK(owner->view().status==Status::invalid_endpoint && owner->health().connection==0);
            if(scenario==6 || scenario==7) {
                CHECK(owner->health().connection==0);
                CHECK(owner->step(owner->view().token,5000)==Status::timeout);
            }
            if(scenario==8 || scenario==9) CHECK(owner->view().phase==ControlSocketPhase::connected);
        }
        owner.reset(); CHECK(f.opened==f.closes && f.live==0 && f.duplicate_closes==0);
    }
    for(bool sigpipe: {false,true}) {
        Calls failed; if(sigpipe) failed.sigpipe_error=ENOPROTOOPT; else failed.cloexec_error=EINVAL;
        auto owner=make(failed); CHECK(owner->start(0)==Status::transport_failure); CHECK(failed.closes==1);
    }
    Calls bound; o={}; o.source=TransportEndpoint{{127,0,0,1},0}; auto b=make(bound,o); establish(*b); CHECK(bound.binds==1);
    CHECK(b->step(b->view().token,1)!=Status::invalid_argument); CHECK(b->step(b->view().token,0)==Status::invalid_argument); b->shutdown();
    Calls denied; denied.bind_error=EADDRINUSE; auto d=make(denied,o); CHECK(d->start(0)==Status::transport_failure); CHECK(denied.closes==1);
    Calls overflow; auto v=make(overflow); CHECK(v->start(std::numeric_limits<TransportTime>::max())==Status::invalid_argument && overflow.opened==0);
    Calls cancelled; auto a=make(cancelled); CHECK(a->start(0)==Status::pending); CHECK(a->shutdown()==Status::ok); CHECK(a->reset()==Status::ok);
}
void exact_wire_and_lifecycle() {
    Calls io; ControlSocketOptions o; o.write_chunk=7; auto s=make(io,o); logged(*s,io);
    auto expected=test::login_bytes(); ProOperationToken op; CHECK(s->scan(op)==Status::ok); steps(*s); test::append(expected,{4}); CHECK(io.wire()==expected);
    auto scan=test::scan_bytes(); test::append(scan,{5}); io.read_chunk=2; io.input(scan); steps(*s);
    CHECK(snap(*s).scan_completed && snap(*s).control.scan_results.size()==1);
    CHECK(s->join(op)==Status::ok); steps(*s); test::append(expected,test::group_bytes()); CHECK(io.wire()==expected);
    auto peers=test::peer_bytes(); test::append(peers,test::bssid_bytes()); io.read_chunk=4096; io.input(peers); steps(*s);
    auto joined=snap(*s); CHECK(joined.health.backend_joined && joined.remote_peers==1 && joined.game_synchronization_unavailable);
    CHECK(joined.peer_readiness==SessionPeerReadiness::awaiting_transports && !joined.configuration.synthetic_transport_io);
    io.input(test::disconnect_bytes()); steps(*s); CHECK(snap(*s).remote_peers==0);
    steps(*s,40,2000); test::append(expected,{0}); CHECK(io.wire()==expected); // No pong.
    CHECK(s->leave(op)==Status::ok); steps(*s,40,2000); test::append(expected,{3}); CHECK(io.wire()==expected); // No leave ACK.
    CHECK(s->view().phase==ControlSocketPhase::closed && io.closes==1); drain(*s);
    const auto old=s->view().token; CHECK(s->reset()==Status::ok); CHECK(s->start(2000)==Status::pending); steps(*s,40,2000);
    CHECK(s->view().token.descriptor==42 && s->view().token.incarnation!=old.incarnation);
    CHECK(s->step(old,2000)==Status::stale_operation);
    CHECK(s->login(op)==Status::ok); steps(*s,80,2000); test::append(expected,test::login_bytes()); CHECK(io.wire()==expected);
    CHECK(s->scan(op)==Status::ok); steps(*s,40,2000); test::append(expected,{4}); CHECK(io.wire()==expected);
    CHECK(s->cancel_control(op)==Status::ok); drain(*s); CHECK(io.opened==2 && io.closes==2 && io.live==0);
    CHECK(s->view().input_bytes==0 && !s->view().receipt_pending);
}
void write_faults() {
    Calls io; io.send_script[0]={-1,EINTR}; io.send_script[1]={-1,EAGAIN}; io.send_script[2]={0,0}; io.send_script[3]={13,0}; io.script_size=4;
    auto s=make(io); logged(*s,io); CHECK(io.sends>=5); s->shutdown();
    for(bool discard: {false,true}) {
        Calls f; ControlSocketOptions o; o.work_per_step=1; auto a=make(f,o); establish(*a);
        ProOperationToken op; CHECK(a->login(op)==Status::ok);
        // First step prepares, second physically sends; receipt lives until the next step.
        steps(*a,1); CHECK(f.sent==0); steps(*a,1); CHECK(f.sent==144 && a->view().receipt_pending);
        const auto send_calls=f.sends;
        if(discard) {
            CHECK(a->shutdown()==Status::ok); CHECK(!a->view().receipt_pending); drain(*a); CHECK(a->reset()==Status::ok);
            CHECK(a->start(0)==Status::pending); steps(*a); CHECK(f.sends==send_calls); CHECK(a->login(op)==Status::ok); steps(*a);
            CHECK(f.sent==288 && f.wire()==[] { auto b=test::login_bytes();test::append(b,b);return b; }());
        } else {
            test::fail_allocation_after=0; const auto r=a->step(a->view().token,0); test::fail_allocation_after=-1;
            CHECK(r==Status::resource_exhausted && a->view().receipt_pending && f.sends==send_calls);
            steps(*a); CHECK(!a->view().receipt_pending && f.sent==144 && f.sends==send_calls && snap(*a).control.login_fully_written);
        }
    }
    Calls f; f.fail_after_send=true; auto a=make(f); establish(*a); ProOperationToken op; CHECK(a->login(op)==Status::ok);
    for(int n=0;n<8 && !a->view().receipt_pending;++n) steps(*a,1,0,false);
    test::fail_allocation_after=-1; CHECK(a->view().receipt_pending && f.sent==144 && a->view().receipt_retries>0);
    steps(*a); CHECK(f.sent==144 && f.wire()==test::login_bytes());
    for(bool deferred: {false,true}) {
        Calls fatal; fatal.send_script[0]={-1,EPIPE}; fatal.script_size=1; fatal.fail_after_error=deferred;
        auto b=make(fatal); establish(*b); CHECK(b->login(op)==Status::ok); steps(*b,40,0,false); test::fail_allocation_after=-1;
        CHECK(b->view().error==EPIPE && fatal.closes==1); auto events=drain(*b); bool found=false;
        for(const auto& e:events) if(const auto* r=std::get_if<SessionControlResult>(&e.data)) if(r->original.kind==ProOperationKind::login) found=r->original.status==Status::transport_failure && r->original.transport_error==EPIPE;
        CHECK(found);
    }
}
void receipt_capacity() {
    Calls f; ControlSocketOptions o; o.work_per_step=1; auto a=make(f,o,config(8)); logged(*a,f);
    for(int n=0;n<2;++n) {
        ProOperationToken op; CHECK(a->scan(op)==Status::ok); steps(*a,3,0,false); f.input({5}); steps(*a,3,0,false);
    }
    CHECK(a->health().events==6);
    steps(*a,3,2000,false); CHECK(a->health().events==7 && !a->view().receipt_pending);
    steps(*a,2,4000,false); CHECK(a->view().receipt_pending && a->health().events==7);
    ProOperationToken op; CHECK(a->scan(op)==Status::ok); CHECK(a->health().events==8);
    const auto sends=f.sends, bytes=f.sent;
    CHECK(a->step(a->view().token,4000)==Status::capacity_reached);
    CHECK(a->view().receipt_pending && f.sent==bytes && f.sends==sends);
    drain(*a); steps(*a,20,4000); CHECK(!a->view().receipt_pending && f.sent==149);
    auto expected=test::login_bytes(); test::append(expected,{4,4,0,0,4}); CHECK(f.wire()==expected); a->shutdown();
}
void read_pressure() {
    for(std::size_t chunk: {std::size_t{1},std::size_t{4096}}) {
        Calls io; io.read_chunk=chunk; auto s=make(io); logged(*s,io);
        ProOperationToken op; CHECK(s->scan(op)==Status::ok); steps(*s); ProBytes maximum; for(int n=0;n<273;++n) test::append(maximum,test::scan_bytes()); maximum.push_back(5);
        CHECK(maximum.size()==4096); io.input(maximum);
        for(int n=0;n<10000 && (io.in_begin<io.in_end || s->view().input_bytes);++n) steps(*s,1,0,false);
        CHECK(io.in_begin==4096 && s->view().input_bytes==0 && io.max_read==4096);
        auto events=drain(*s); std::size_t completions=0;
        for(const auto& e:events) if(const auto* r=std::get_if<SessionControlResult>(&e.data)) if(r->original.token.operation==op.operation) ++completions;
        CHECK(completions==1); CHECK(snap(*s).scan_completed && s->view().received==4096);
        if(chunk==4096) CHECK(s->view().input_retries>0);
        std::vector<ControlSocketDiagnostic> diagnostics; CHECK(s->diagnostics(diagnostics)==Status::ok && diagnostics.size()<=64);
        if(chunk==1) CHECK(s->view().diagnostic_drops>0);
        s->shutdown(); CHECK(io.live==0);
    }
    Calls io; ControlSocketOptions o; o.work_per_step=1; auto s=make(io,o,config(8)); logged(*s,io);
    ProOperationToken op; CHECK(s->join(op)==Status::ok); steps(*s); auto b=test::peer_bytes(); test::append(b,test::bssid_bytes()); io.input(b);
    steps(*s,1); CHECK(s->view().input_bytes==146);
    test::fail_allocation_after=0; CHECK(s->step(s->view().token,0)==Status::resource_exhausted); test::fail_allocation_after=-1;
    CHECK(s->view().input_bytes==146); steps(*s); CHECK(s->health().backend_joined && snap(*s).remote_peers==1);
    // More central events than capacity: accepted bytes are not replayed while publication drains.
    io.input(test::disconnect_bytes()); steps(*s,1); steps(*s,1,0,false); CHECK(s->view().input_bytes==0); steps(*s); CHECK(snap(*s).remote_peers==0);
    s->shutdown();
    for(bool unknown: {false,true}) {
        Calls f; auto a=make(f); logged(*a,f); CHECK(a->scan(op)==Status::ok); steps(*a);
        f.input(unknown?ProBytes{255}:ProBytes{4,'M'}); f.eof=!unknown; f.fail_after_eof=!unknown;
        std::vector<SessionEvent> events;
        for(int i=0;i<40 && a->view().token.descriptor>=0;++i) { steps(*a,1,0,false); auto batch=drain(*a); events.insert(events.end(),batch.begin(),batch.end()); }
        auto batch=drain(*a); events.insert(events.end(),batch.begin(),batch.end());
        CHECK(a->view().phase==ControlSocketPhase::closed && f.closes==1 && a->view().input_bytes==0);
        bool outcome=false; for(const auto& e:events) if(const auto* r=std::get_if<SessionControlResult>(&e.data)) if(r->original.token.operation==op.operation) outcome=r->original.status==(unknown?Status::unsupported_opcode:Status::truncated);
        CHECK(outcome);
    }
}
void input_allocation_retry() {
    Calls f; auto s=make(f); logged(*s,f); ProOperationToken op; CHECK(s->join(op)==Status::ok); steps(*s);
    auto bytes=test::peer_bytes(); test::append(bytes,test::bssid_bytes()); f.input(bytes); f.fail_after_read=true;
    steps(*s,1,0,false); test::fail_allocation_after=-1;
    CHECK(s->view().input_bytes==146 && s->view().input_retries>0);
    steps(*s,20,0,false); const auto events=drain(*s);
    std::size_t memberships=0, outcomes=0;
    for(const auto& e:events) {
        if(const auto* m=std::get_if<SessionMembershipChange>(&e.data)) if(m->change==SessionPeerChange::connected) ++memberships;
        if(const auto* r=std::get_if<SessionControlResult>(&e.data)) if(r->original.token.operation==op.operation) { ++outcomes; CHECK(r->status==Status::ok); }
    }
    CHECK(memberships==0 && outcomes==1 && s->health().backend_joined && s->view().received==146 && s->view().input_bytes==0);
    s->shutdown(); CHECK(f.live==0);
}
void staged_input_disposal() {
    Calls f; ControlSocketOptions o; o.work_per_step=1; auto s=make(f,o); logged(*s,f);
    ProOperationToken op; CHECK(s->join(op)==Status::ok); steps(*s); auto bytes=test::peer_bytes(); test::append(bytes,test::bssid_bytes()); f.input(bytes);
    steps(*s,1); CHECK(s->view().input_bytes==146); const auto old=s->view().token;
    CHECK(s->shutdown()==Status::ok); CHECK(s->view().input_bytes==0); drain(*s); CHECK(s->reset()==Status::ok);
    CHECK(s->start(0)==Status::pending); steps(*s); CHECK(s->step(old,0)==Status::stale_operation);
    CHECK(s->login(op)==Status::ok); steps(*s,350); CHECK(s->scan(op)==Status::ok); steps(*s);
    auto expected=test::login_bytes(); test::append(expected,test::group_bytes()); test::append(expected,test::login_bytes()); test::append(expected,{4});
    CHECK(f.wire()==expected && !s->health().backend_joined && s->view().input_bytes==0); s->shutdown(); CHECK(f.closes==2 && f.live==0);
}
void accepted_input_pressure() {
    Calls f; ControlSocketOptions o; o.work_per_step=1; auto s=make(f,o,config(8)); logged(*s,f);
    ProBytes record(193,0); record[0]=7; record[1]='a'; record[65]='P';
    ProBytes bytes; for(int n=0;n<10;++n) test::append(bytes,record); f.input(bytes);
    steps(*s,1,0,false); CHECK(s->view().input_bytes==1930);
    steps(*s,1,0,false); CHECK(s->view().input_bytes==0); // Whole feed accepted, no downstream pump yet.
    CHECK(s->step(s->view().token,0)==Status::capacity_reached);
    const auto reads=f.reads; CHECK(s->health().events==8 && !s->view().want_read);
    CHECK(s->step(s->view().token,0)==Status::capacity_reached && f.reads==reads);
    const auto events=drain(*s); std::size_t chats=0;
    for(const auto& e:events) if(std::holds_alternative<ProChatEvent>(e.data)) ++chats;
    CHECK(chats==10 && s->view().received==1930 && s->view().input_bytes==0);
    s->shutdown(); CHECK(f.closes==1);
}
void loss_handoff_regression() {
    test::FakeTransport io; std::unique_ptr<Session> s; CHECK(Session::create(config(8),io,s)==Status::ok);
    ProConnectionId c; ProOperationToken op; CHECK(s->transport_established(c)==Status::ok); CHECK(s->login(op)==Status::ok);
    ProPendingWrite w; CHECK(s->pending_control_write(c,w)==Status::ok);
    // Six short progress receipts fill all eight central slots while LOGIN remains active.
    for(int n=0;n<6;++n) { CHECK(s->report_control_write(w.token,{ProWriteDisposition::progress,1,0})==Status::ok); ++w.token.offset; }
    CHECK(s->health().events==8); CHECK(s->control_failed(c,EPIPE)==Status::capacity_reached);
    test::fail_allocation_after=0; CHECK(s->defer_control_loss(c,false,EPIPE)==Status::ok); CHECK(test::fail_allocation_after==0); test::fail_allocation_after=-1;
    CHECK(s->health().requires_control_closure); CHECK(s->defer_control_loss(c,false,ECONNRESET)==Status::ok);
    CHECK(s->defer_control_loss(c+1,false,EPIPE)==Status::stale_operation); CHECK(s->reset_control(false)==Status::invalid_argument);
    std::vector<SessionEvent> events; CHECK(s->poll_events(256,events)==Status::ok); CHECK(s->pump()==Status::ok); CHECK(s->poll_events(256,events)==Status::ok);
    bool found=false; for(const auto& e:events) if(const auto* r=std::get_if<SessionControlResult>(&e.data)) if(r->original.token.operation==op.operation) found=r->original.status==Status::transport_failure && r->original.transport_error==EPIPE;
    CHECK(found); CHECK(s->reset_control(true)==Status::ok);
}
void read_faults() {
    for(int error: {EINTR,EAGAIN,ECONNRESET}) {
        Calls f; auto s=make(f); logged(*s,f); ProOperationToken op; CHECK(s->scan(op)==Status::ok); steps(*s);
        auto response=test::scan_bytes(); test::append(response,{5}); f.input(response); f.read_error=error; steps(*s,40,0,false);
        const auto events=drain(*s); std::size_t outcomes=0;
        for(const auto& e:events) if(const auto* r=std::get_if<SessionControlResult>(&e.data)) if(r->original.token.operation==op.operation) {
            ++outcomes; CHECK(r->original.status==(error==ECONNRESET?Status::transport_failure:Status::ok));
            if(error==ECONNRESET) CHECK(r->original.transport_error==error);
        }
        CHECK(outcomes==1);
        if(error!=ECONNRESET) CHECK(snap(*s).scan_completed && s->view().received==16);
        else CHECK(f.closes==1 && s->view().error==error);
        s->shutdown(); CHECK(f.closes==1 && f.live==0);
    }
}
void prelogin_reads() {
    Calls f; auto s=make(f); establish(*s);
    ProBytes chat(193,0); chat[0]=7; chat[1]='a'; f.input(chat); steps(*s,1,0,false);
    CHECK(s->view().input_bytes==193 && !snap(*s).control.login_fully_written);
    ProOperationToken op; CHECK(s->login(op)==Status::ok); steps(*s,40,0,false);
    CHECK(f.wire()==test::login_bytes() && s->view().input_bytes==0 && snap(*s).control.login_fully_written);
    const auto events=drain(*s); std::size_t chats=0; for(const auto& e:events) if(std::holds_alternative<ProChatEvent>(e.data)) ++chats;
    CHECK(chats==1); s->shutdown();
    Calls closed; auto owner=make(closed); establish(*owner); closed.eof=true; steps(*owner);
    CHECK(owner->view().phase==ControlSocketPhase::closed && owner->view().status!=Status::timeout && closed.closes==1);
}
void timers_and_close() {
    for(int mode=0;mode<3;++mode) {
        Calls io; auto s=make(io); ProOperationToken op;
        if(mode==0) { establish(*s); CHECK(s->login(op)==Status::ok); io.ready=false; }
        else { logged(*s,io); CHECK((mode==1?s->scan(op):s->join(op))==Status::ok); steps(*s); }
        CHECK(s->step(s->view().token,5000)==Status::timeout); CHECK(io.closes==1); drain(*s);
    }
    Calls io; io.close_error=EINTR;
    { auto s=make(io); establish(*s); CHECK(s->shutdown()==Status::transport_failure); CHECK(s->view().phase==ControlSocketPhase::closure_uncertain); CHECK(s->reset()==Status::invalid_state); CHECK(s->shutdown()==Status::transport_failure); }
    CHECK(io.closes==1);
    Calls active; { auto s=make(active); establish(*s); } CHECK(active.opened==1 && active.closes==1 && active.live==0);
}
struct LoopbackTrace {
    const char* checkpoint{};
    TransportTime base{}, wall_deadline{}, owner_now{};
    std::optional<TransportTime> login_completed{};
    Status last_step{Status::ok}; std::size_t steps{};
};
std::optional<std::size_t> first_difference(const ProBytes& expected,const ProBytes& actual) {
    const auto common=std::min(expected.size(),actual.size());
    for(std::size_t n=0;n<common;++n) if(expected[n]!=actual[n]) return n;
    return expected.size()==actual.size()?std::nullopt:std::optional<std::size_t>{common};
}
void dump_bytes(std::ostream& out,const char* label,const ProBytes& bytes) {
    out<<label<<" ("<<bytes.size()<<" bytes):";
    const auto flags=out.flags(); const auto fill=out.fill();
    for(std::size_t n=0;n<bytes.size();++n) {
        out<<(n%16==0?"\n  ":" ")<<std::hex<<std::setfill('0')<<std::setw(2)<<static_cast<unsigned>(bytes[n]);
    }
    out.flags(flags); out.fill(fill); out<<'\n';
}
// Test-only reporting; no I/O or protocol mutation is added to the production owner.
// The caller invokes this only on failure (the regression captures its rendering in memory).
void dump_loopback_failure(std::ostream& out,const ProBytes& expected,const ProBytes& actual,
                           const test::LoopbackControlFixture::State& fixture,ControlSocket& owner,
                           const LoopbackTrace& trace) {
    const auto view=owner.view(); const auto health=owner.health();
    out<<"Loopback failure at "<<trace.checkpoint<<"\nexpected_byte_count="<<expected.size()<<" actual_byte_count="<<actual.size()<<'\n';
    const auto difference=first_difference(expected,actual);
    out<<"first_differing_byte_offset=";
    if(difference) out<<*difference<<(actual.size()==*difference?" (actual ended)":expected.size()==*difference?" (expected ended)":"");
    else out<<"none (histories equal; progression/deadline failure)";
    out<<'\n'; dump_bytes(out,"expected_hex",expected); dump_bytes(out,"actual_hex",actual);
    out<<"owner phase="<<static_cast<unsigned>(view.phase)<<" fd="<<view.token.descriptor<<" incarnation="<<view.token.incarnation
       <<" connection="<<view.connection<<" status="<<static_cast<unsigned>(view.status)<<" errno="<<view.error
       <<" read_interest="<<view.want_read<<" write_interest="<<view.want_write<<" needs_step="<<view.needs_step
       <<" retained_receipt="<<view.receipt_pending<<" staged_input="<<view.input_bytes<<'\n'
       <<"owner sent="<<view.sent<<" received="<<view.received<<" receipt_retries="<<view.receipt_retries<<" input_retries="<<view.input_retries
       <<" opened="<<view.opened<<" close_calls="<<view.close_calls<<" confirmed_closes="<<view.confirmed_closes
       <<" diagnostic_drops="<<view.diagnostic_drops<<'\n'
       <<"fixture listener="<<fixture.listener<<" accepted="<<fixture.accepted<<" port="<<fixture.port
       <<" history="<<fixture.history_bytes<<" response_bytes="<<fixture.response_bytes<<" response_sent="<<fixture.response_sent
       <<" response_pending="<<fixture.response_pending<<" response_chunk="<<fixture.response_chunk
       <<" last_read="<<fixture.last_read.value<<" read_errno="<<fixture.last_read.error
       <<" last_write="<<fixture.last_write.value<<" write_errno="<<fixture.last_write.error<<" peer_eof="<<fixture.peer_eof
       <<" ticks="<<fixture.ticks<<" waits="<<fixture.waits<<" opened="<<fixture.opened<<" closes="<<fixture.closes<<" live="<<fixture.live<<'\n'
       <<"time base="<<trace.base<<" owner_now="<<trace.owner_now<<" session_now="<<health.now
       <<" wall_now="<<ControlSocket::monotonic_ms()<<" wall_deadline="<<trace.wall_deadline
       <<" last_step="<<static_cast<unsigned>(trace.last_step)<<" steps="<<trace.steps<<" login_completed=";
    if(trace.login_completed) out<<*trace.login_completed; else out<<"not observed";
    out<<'\n'<<"health joined="<<health.backend_joined<<" requires_closure="<<health.requires_control_closure
       <<" events="<<health.events<<" pending_control_events="<<health.pending_control_events
       <<" failure="<<static_cast<unsigned>(health.last_failure)<<'\n';
    // snapshot() may pump staged Session publication; the view/health above were captured first.
    SessionSnapshot snapshot; const auto status=owner.snapshot(snapshot);
    out<<"session_snapshot_status="<<static_cast<unsigned>(status)<<" (snapshot may pump publication)\n";
    if(status==Status::ok) {
        const auto interval=snapshot.configuration.control.heartbeat_ms;
        out<<"control phase="<<static_cast<unsigned>(snapshot.control.phase)<<" login_fully_written="<<snapshot.control.login_fully_written
           <<" responsive="<<snapshot.control.server_responsive<<" pending_outbound_bytes="<<snapshot.control.queued_bytes
           <<" pending_outbound_records="<<snapshot.control.queued_records<<" heartbeat_ms="<<interval
           <<" control_now="<<snapshot.control.now_ms<<" requires_reset="<<snapshot.control.requires_connection_reset<<'\n';
        if(trace.login_completed) out<<"first_heartbeat_due="<<*trace.login_completed+interval
                                   <<" old_start_based_target="<<trace.base+interval<<'\n';
        if(snapshot.control.pending) out<<"pending_operation connection="<<snapshot.control.pending->connection<<" operation="<<snapshot.control.pending->operation<<'\n';
    }
    std::vector<ControlSocketDiagnostic> diagnostics; const auto observed=owner.diagnostics(diagnostics);
    out<<"owner_diagnostics_status="<<static_cast<unsigned>(observed)<<'\n';
    for(const auto& d:diagnostics) out<<"  time="<<d.now<<" action="<<static_cast<unsigned>(d.action)<<" status="<<static_cast<unsigned>(d.status)
                                    <<" errno="<<d.error<<" bytes="<<d.bytes<<" incarnation="<<d.token.incarnation<<" fd="<<d.token.descriptor<<'\n';
    std::vector<SessionDiagnostic> session; const auto captured=owner.session_diagnostics(session);
    out<<"session_diagnostics_status="<<static_cast<unsigned>(captured)<<'\n';
    for(const auto& d:session) out<<"  time="<<d.timestamp<<" status="<<static_cast<unsigned>(d.status)<<" errno="<<d.transport_error
                               <<" connection="<<d.connection<<" record="<<d.write_record<<" bytes="<<d.bytes<<" outbound="<<d.outbound<<'\n';
}
void check_loopback_history(test::LoopbackControlFixture& fixture,const ProBytes& expected,ControlSocket& owner,const LoopbackTrace& trace) {
    if(fixture.history!=expected) dump_loopback_failure(std::cerr,expected,fixture.history,fixture.state(),owner,trace);
    CHECK(fixture.history==expected);
}
void delayed_login_heartbeat_regression() {
    Calls io; auto owner=make(io); constexpr TransportTime base=1000, completed=1125;
    CHECK(owner->start(base)==Status::pending); steps(*owner,40,base); drain(*owner);
    ProOperationToken operation; CHECK(owner->login(operation)==Status::ok); steps(*owner,350,completed);
    CHECK(snap(*owner).control.login_fully_written);
    CHECK(owner->scan(operation)==Status::ok); steps(*owner,40,completed); io.input({5}); steps(*owner,40,completed);
    CHECK(owner->join(operation)==Status::ok); steps(*owner,40,completed);
    auto peer=test::peer_bytes(); test::append(peer,test::bssid_bytes()); io.input(peer); steps(*owner,40,completed);
    io.input(test::disconnect_bytes()); steps(*owner,40,completed);
    auto expected=test::login_bytes(); test::append(expected,{4}); test::append(expected,test::group_bytes());
    CHECK(io.wire()==expected && expected.size()==154);
    const auto old_target=base+config().control.heartbeat_ms;
    steps(*owner,40,old_target); CHECK(io.wire()==expected && !owner->view().receipt_pending);
    CHECK(snap(*owner).control.queued_bytes==0); // No PING is due: only1875ms since LOGIN completion.
    test::append(expected,{0}); CHECK(expected.size()==155);
    LoopbackTrace trace{"delayed LOGIN reproduction",base,base+3000,old_target,completed,Status::would_block,40};
    test::LoopbackControlFixture::State fixture; fixture.history_bytes=io.sent;
    std::ostringstream diagnostics; dump_loopback_failure(diagnostics,expected,io.wire(),fixture,*owner,trace);
    const auto report=diagnostics.str();
    for(const char* text: {"expected_byte_count=155 actual_byte_count=154","first_differing_byte_offset=154 (actual ended)",
                         "expected_hex (155 bytes):","actual_hex (154 bytes):","owner sent=154","retained_receipt=0",
                         "pending_outbound_bytes=0","first_heartbeat_due=3125 old_start_based_target=3000"}) CHECK(report.find(text)!=std::string::npos);
    CHECK(first_difference({1,2},{1,3})==1); CHECK(first_difference({1},{1,2})==1); CHECK(!first_difference({1},{1}));
    // The repaired driver advances from its current protocol clock, not connection start.
    const auto heartbeat_time=snap(*owner).control.now_ms+config().control.heartbeat_ms;
    steps(*owner,40,heartbeat_time); CHECK(io.wire()==expected && !owner->view().receipt_pending);
    CHECK(owner->view().sent==155 && owner->view().close_calls==0); owner->shutdown(); CHECK(io.closes==1);
}
void explicit_source_binding() {
    for(Ipv4Address ip:{Ipv4Address{127,0,0,1},Ipv4Address{127,0,0,2}}) {
        Calls io; io.local_override=TransportEndpoint{ip,49152}; ControlSocketOptions options; options.source=TransportEndpoint{ip,0};
        auto owner=make(io,options); CHECK(!owner->view().effective_source); establish(*owner);
        CHECK(io.binds==1 && io.connects==1 && io.last_bind.ipv4==ip && io.last_bind.port==0);
        CHECK(io.bind_order<io.connect_order && io.bind_order>0);
        CHECK(owner->view().effective_source && owner->view().effective_source->ipv4==ip && owner->view().effective_source->port==49152);
        const auto old=owner->view().token; CHECK(owner->shutdown()==Status::ok); drain(*owner); CHECK(owner->reset()==Status::ok);
        CHECK(owner->view().effective_source->ipv4==ip); // Retain last observation for postmortem output.
        io.local_override=TransportEndpoint{ip,49153}; CHECK(owner->start(0)==Status::pending); CHECK(!owner->view().effective_source);
        steps(*owner); CHECK(owner->view().phase==ControlSocketPhase::connected && owner->view().effective_source->port==49153);
        CHECK(owner->step(old,0)==Status::stale_operation); owner->shutdown(); CHECK(io.opened==2 && io.closes==2 && io.live==0);
    }
    for(Ipv4Address ip:{Ipv4Address{0,0,0,0},Ipv4Address{127,0,0,3},Ipv4Address{127,1,0,1},Ipv4Address{192,168,1,1},Ipv4Address{224,0,0,1},Ipv4Address{255,255,255,255}}) {
        Calls io; ControlSocketOptions options; options.source=TransportEndpoint{ip,0}; std::unique_ptr<ControlSocket> owner;
        CHECK(ControlSocket::create(config(),options,owner,io)==Status::invalid_endpoint && !owner && io.opened==0);
    }
    for(int error:{EADDRNOTAVAIL,EACCES}) {
        Calls io; io.bind_error=error; ControlSocketOptions options; options.source=TransportEndpoint{{127,0,0,2},0}; auto owner=make(io,options);
        CHECK(owner->start(0)==Status::transport_failure && owner->view().error==error);
        CHECK(io.binds==1 && io.connects==0 && io.opened==1 && io.closes==1 && owner->view().confirmed_closes==1);
        CHECK(!owner->view().effective_source); owner->shutdown(); CHECK(io.closes==1); // No second bind, connect, or close fallback.
    }
    for(int scenario=0;scenario<5;++scenario) {
        Calls io; ControlSocketOptions options;
        if(scenario!=2) options.source=TransportEndpoint{{127,0,0,2},0};
        io.local_override=TransportEndpoint{{127,0,0,static_cast<std::uint8_t>(scenario==0?1:2)},static_cast<std::uint16_t>(scenario==3?0:49152)};
        if(scenario==1) options.source=TransportEndpoint{{127,0,0,1},0};
        if(scenario==4) io.local_error=EIO;
        auto owner=make(io,options); CHECK(owner->start(0)==Status::pending);
        for(unsigned n=0;n<8 && owner->view().token.descriptor>=0;++n) owner->step(owner->view().token,0);
        CHECK(owner->view().phase==ControlSocketPhase::closed && owner->health().connection==0 && io.sends==0);
        CHECK(owner->view().status==(scenario==4?Status::transport_failure:Status::invalid_endpoint));
        CHECK(io.connects==1 && io.closes==1 && io.live==0);
        if(scenario==4) CHECK(!owner->view().effective_source && owner->view().error==EIO);
        else CHECK(owner->view().effective_source && owner->view().effective_source->ipv4==io.local_override->ipv4);
    }
}
void scripted_suite() {
    establishment(); exact_wire_and_lifecycle(); write_faults(); receipt_capacity(); read_pressure(); input_allocation_retry();
    staged_input_disposal(); accepted_input_pressure(); loss_handoff_regression(); read_faults(); prelogin_reads(); timers_and_close(); delayed_login_heartbeat_regression(); explicit_source_binding();
    CHECK(scripted_opened==scripted_closes && scripted_live==0 && scripted_duplicates==0);
    std::cout<<"Scripted descriptors: "<<scripted_opened<<" opened, "<<scripted_closes<<" close calls, "<<scripted_live<<" live, "<<scripted_duplicates<<" duplicate closes\n";
}

void real_suite(test::FixtureCounters& counts) {
    for(int lifetime=0;lifetime<3;++lifetime) {
        test::LoopbackControlFixture fixture(counts); auto c=config(); c.server.port=fixture.port();
        ControlSocketOptions options; options.write_chunk=7; std::unique_ptr<ControlSocket> s;
        CHECK(ControlSocket::create(c,options,s)==Status::ok);
        const auto base=ControlSocket::monotonic_ms(); CHECK(s->start(base)==Status::pending);
        const auto deadline=base+3000;
        // Wall time bounds the fixture; protocol time is deliberately injected. Mixing
        // wall-time LOGIN completion with a frozen start+2000 target can miss the PING.
        LoopbackTrace trace{"connect",base,deadline,base,{},Status::pending,0};
        ProBytes expected;
        auto drive=[&](auto predicate) {
            for(std::size_t n=0;n<20000;++n) {
                if(ControlSocket::monotonic_ms()>=deadline) {
                    dump_loopback_failure(std::cerr,expected,fixture.history,fixture.state(),*s,trace);
                    CHECK(ControlSocket::monotonic_ms()<deadline);
                }
                fixture.tick();
                if(s->view().token.descriptor>=0) {
                    trace.last_step=s->step(s->view().token,trace.owner_now); ++trace.steps;
                    if(trace.last_step!=Status::ok && trace.last_step!=Status::would_block && trace.last_step!=Status::capacity_reached && trace.last_step!=Status::disconnected)
                        dump_loopback_failure(std::cerr,expected,fixture.history,fixture.state(),*s,trace);
                    CHECK(trace.last_step==Status::ok || trace.last_step==Status::would_block || trace.last_step==Status::capacity_reached || trace.last_step==Status::disconnected);
                }
                for(const auto& event:drain(*s)) if(const auto* result=std::get_if<SessionControlResult>(&event.data))
                    if(result->original.kind==ProOperationKind::login && result->status==Status::ok) trace.login_completed=event.timestamp;
                if(predicate()) return;
                fixture.wait(s->view());
            }
            dump_loopback_failure(std::cerr,expected,fixture.history,fixture.state(),*s,trace); CHECK(false);
        };
        drive([&] { return s->view().phase==ControlSocketPhase::connected; });
        ProOperationToken op; CHECK(s->login(op)==Status::ok);
        trace.checkpoint="LOGIN144"; expected=test::login_bytes();
        drive([&] { return fixture.history.size()>=expected.size() && !s->view().receipt_pending; });
        check_loopback_history(fixture,expected,*s,trace); CHECK(!snap(*s).control.server_responsive);
        CHECK(trace.login_completed && *trace.login_completed==trace.owner_now);
        CHECK(s->scan(op)==Status::ok); test::append(expected,{4}); trace.checkpoint="SCAN1";
        drive([&] { return fixture.history.size()>=expected.size(); }); check_loopback_history(fixture,expected,*s,trace);
        auto scan=test::scan_bytes(); test::append(scan,{5}); fixture.queue(scan,2);
        drive([&] { return snap(*s).scan_completed; }); CHECK(snap(*s).control.scan_results.size()==1);
        CHECK(s->join(op)==Status::ok); test::append(expected,test::group_bytes()); trace.checkpoint="CONNECT9";
        drive([&] { return fixture.history.size()>=expected.size(); }); check_loopback_history(fixture,expected,*s,trace);
        auto join=test::peer_bytes(); test::append(join,test::bssid_bytes()); fixture.queue(join);
        drive([&] { return s->health().backend_joined; }); CHECK(snap(*s).game_synchronization_unavailable && snap(*s).remote_peers==1);
        fixture.queue(test::disconnect_bytes()); drive([&] { return snap(*s).remote_peers==0; });
        // Advance one full heartbeat interval from current protocol time. The same
        // clock governs subsequent receipt acceptance and leave; watchdog stays real.
        trace.owner_now=snap(*s).control.now_ms+c.control.heartbeat_ms;
        trace.checkpoint="PING1"; test::append(expected,{0});
        drive([&] { return fixture.history.size()>=expected.size() && !s->view().receipt_pending; });
        check_loopback_history(fixture,expected,*s,trace);
        drain(*s); CHECK(s->leave(op)==Status::ok); trace.checkpoint="DISCONNECT1"; test::append(expected,{3});
        // Local close is not remote consumption: keep draining after owner closure.
        drive([&] { return s->view().token.descriptor<0 && fixture.history.size()>=expected.size(); });
        check_loopback_history(fixture,expected,*s,trace);
        CHECK(s->view().opened==1 && s->view().close_calls==1 && s->view().confirmed_closes==1 && !s->view().receipt_pending && s->view().input_bytes==0);
        CHECK(s->reset()==Status::ok); fixture.stop_client();
    }
    // Independent terminal response/EOF paths, each with a finite readiness watchdog.
    for(int scenario=0;scenario<4;++scenario) {
        test::LoopbackControlFixture fixture(counts); auto c=config(); c.server.port=fixture.port();
        ControlSocketOptions o; o.source=TransportEndpoint{{127,0,0,1},0}; std::unique_ptr<ControlSocket> s;
        CHECK(ControlSocket::create(c,o,s)==Status::ok); const auto begin=ControlSocket::monotonic_ms();
        CHECK(s->start(begin)==Status::pending);
        for(int n=0;n<20000 && s->view().phase!=ControlSocketPhase::connected;++n) {
            CHECK(ControlSocket::monotonic_ms()-begin<3000); fixture.tick(); s->step(s->view().token,ControlSocket::monotonic_ms()); fixture.wait(s->view());
        }
        CHECK(s->view().phase==ControlSocketPhase::connected); ProOperationToken op; CHECK(s->login(op)==Status::ok);
        for(int n=0;n<20000 && !snap(*s).control.login_fully_written;++n) {
            CHECK(ControlSocket::monotonic_ms()-begin<3000); fixture.tick(); s->step(s->view().token,ControlSocket::monotonic_ms()); drain(*s); fixture.wait(s->view());
        }
        CHECK(snap(*s).control.login_fully_written);
        if(scenario==1) fixture.queue({4,'M'}); // incomplete scan record, later clean EOF
        if(scenario==2) fixture.queue({255});
        if(scenario==1 || scenario==2) {
            for(int n=0;n<20000 && s->view().token.descriptor>=0 && s->view().received<(scenario==1?2U:1U);++n) {
                CHECK(ControlSocket::monotonic_ms()-begin<3000); fixture.tick(); s->step(s->view().token,ControlSocket::monotonic_ms()); drain(*s); fixture.wait(s->view());
            }
        }
        if(scenario!=2) fixture.stop_client(scenario==3); // clean EOF / RST are distinct fixture actions
        for(int n=0;n<20000 && s->view().token.descriptor>=0;++n) {
            CHECK(ControlSocket::monotonic_ms()-begin<3000); s->step(s->view().token,ControlSocket::monotonic_ms()); drain(*s); fixture.wait(s->view());
        }
        CHECK(s->view().phase==ControlSocketPhase::closed && s->view().close_calls==1 && s->view().confirmed_closes==1);
        CHECK(snap(*s).control.last_failure==(scenario==1?Status::truncated:scenario==2?Status::unsupported_opcode:Status::transport_failure));
        CHECK(s->view().input_bytes==0 && !s->view().receipt_pending); drain(*s); CHECK(s->reset()==Status::ok);
    }
    {
        test::LoopbackControlFixture fixture(counts); auto c=config(); c.server.port=fixture.port(); fixture.stop_listener();
        std::unique_ptr<ControlSocket> s; CHECK(ControlSocket::create(c,{},s)==Status::ok);
        const auto begin=ControlSocket::monotonic_ms(); const auto start=s->start(begin); CHECK(start==Status::pending || start==Status::refused);
        for(int n=0;n<20000 && s->view().token.descriptor>=0;++n) {
            CHECK(ControlSocket::monotonic_ms()-begin<3000); s->step(s->view().token,ControlSocket::monotonic_ms());
            pollfd fd{s->view().token.descriptor,POLLOUT,0}; CHECK(::poll(&fd,1,2)>=0 || errno==EINTR);
        }
        CHECK(s->view().status==Status::refused && s->view().connection==0 && s->view().confirmed_closes==1);
    }
    CHECK(counts.live==0 && counts.opened==counts.closes);
    std::cout<<"Loopback fixture descriptors: "<<counts.opened<<" opened, "<<counts.closes<<" closed\n";
}
}
int main(int argc,char** argv) {
    if(argc>1 && std::string_view(argv[1])=="--loopback") {
        test::FixtureCounters counts;
        try { real_suite(counts); std::cout<<"control_socket_loopback: "<<test::checks<<" checks passed\n"; return 0; }
        catch(const test::LoopbackDenied& e) {
            std::cout<<"SKIP: "<<e.what()<<"; fixture descriptors "<<counts.opened<<" opened, "<<counts.closes<<" closed, "<<counts.live<<" live\n";
            return counts.live==0 && counts.opened==counts.closes ? 77 : 1;
        }
        catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
    }
    return test::run("control_socket (scripted OS seam)",scripted_suite);
}
