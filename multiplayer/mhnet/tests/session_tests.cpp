#include "mhnet/session.hpp"
#include "mhnet/identity.hpp"
#include "fake_transport.hpp"
#include "allocation_failure.hpp"
#include <set>
using namespace mhnet;
using test::peer;
using test::input;
namespace {
SessionConfiguration configuration(bool synthetic = true) {
    SessionConfiguration c; c.local = peer(1); c.server = {{127,0,0,1},27312}; c.synthetic_transport_io = synthetic; return c;
}
std::unique_ptr<Session> make(test::FakeTransport& io, const SessionConfiguration& c = configuration()) {
    std::unique_ptr<Session> s; CHECK(Session::create(c, io, s) == Status::ok && s); return s;
}
SessionSnapshot snap(Session& s) { SessionSnapshot out; CHECK(s.snapshot(out) == Status::ok); return out; }
std::vector<SessionEvent> collect(Session& s) {
    std::vector<SessionEvent> all;
    for (int n = 0; n < 100; ++n) {
        const auto status = s.pump(); CHECK(status == Status::ok || status == Status::capacity_reached);
        std::vector<SessionEvent> batch; CHECK(s.poll_events(256, batch) == Status::ok);
        if (status == Status::ok && batch.empty()) return all;
        all.insert(all.end(), batch.begin(), batch.end());
    }
    CHECK(false); return all;
}
ProBytes connect_wire(PeerConfig p) {
    ProBytes b(139,0); b[0]=2; CHECK(p.nickname.size()<=128);
    std::copy(p.nickname.begin(),p.nickname.end(),b.begin()+1);
    std::copy(p.mac.begin(),p.mac.end(),b.begin()+129); std::copy(p.ipv4.begin(),p.ipv4.end(),b.begin()+135); return b;
}
ProBytes bssid() { return {6,2,0x4d,0x48,0,0,9}; }
void receive(Session& s, ProConnectionId c, const ProBytes& b) { CHECK(s.receive_control(c,{b.data(),b.size()}) == Status::ok); }
ProBytes flush_control(Session& s, ProConnectionId c) {
    ProPendingWrite w; CHECK(s.pending_control_write(c,w)==Status::ok);
    CHECK(s.report_control_write(w.token,{ProWriteDisposition::progress,w.bytes.size(),0})==Status::ok); return w.bytes;
}
ProConnectionId logged(Session& s) {
    ProConnectionId c; ProOperationToken op;
    CHECK(s.transport_established(c)==Status::ok); CHECK(s.login(op)==Status::ok);
    CHECK(flush_control(s,c).size()==144); collect(s);
    CHECK(snap(s).control.phase==ProControlPhase::login_sent && !snap(s).control.server_responsive); return c;
}
ProOperationToken begin_join(Session& s, ProConnectionId c) {
    ProOperationToken op; CHECK(s.join(op)==Status::ok); CHECK(flush_control(s,c).size()==9); collect(s); return op;
}
void joined(Session& s, ProConnectionId c, std::uint8_t peers = 1) {
    begin_join(s,c); ProBytes all;
    for (std::uint8_t n=2;n<2+peers;++n) { const auto b=connect_wire(peer(n)); all.insert(all.end(),b.begin(),b.end()); }
    const auto b=bssid(); all.insert(all.end(),b.begin(),b.end()); receive(s,c,all); collect(s); CHECK(snap(s).health.backend_joined);
}
TransportHandle connected(Session& s) {
    TransportHandle h; TransportOperation op; CHECK(s.ptp_open(0,peer(2).mac,1,h)==Status::ok);
    CHECK(s.ptp_connect(h,op)==Status::pending); CHECK(s.ptp_complete_connect(op,Status::ok)==Status::ok); collect(s); return h;
}
TransportBytes record(bool native, const MacAddress& destination, std::uint16_t message = 0x6001) {
    TransportBytes b(native?30:20,0); b[0]=2; b[1]=0x10; b[2]=static_cast<std::uint8_t>(message>>8U); b[3]=static_cast<std::uint8_t>(message);
    if (native) { NativePeerAlias a{}; CHECK(encode_unicast(destination,a)==Status::ok); std::copy(a.begin(),a.end(),b.begin()+10); b[28]=255;b[29]=255; }
    else { std::copy(destination.begin(),destination.end(),b.begin()+10); b[18]=255;b[19]=255; }
    return b;
}
TransportBytes datagram(TransportBytes record) { TransportBytes b{0x12,0x34,0x56,0x78}; b.insert(b.end(),record.begin(),record.end()); return b; }
TransportBytes identity_record(const MacAddress& identity, const MacAddress& destination) {
    auto r=record(true,destination,0x6507);r[0]=1;r[5]=18;r.push_back(0);r.push_back(16);
    NativePeerAlias alias{};CHECK(encode_unicast(identity,alias)==Status::ok);r.insert(r.end(),alias.begin(),alias.end());return r;
}
void initialization() {
    test::FakeTransport io; auto s=make(io); auto snapshot=snap(*s);
    CHECK(snapshot.configured && snapshot.game_synchronization_unavailable && snapshot.control.phase==ProControlPhase::disconnected);
    CHECK(!snapshot.health.backend_joined && !snapshot.roster.membership_active && io.created==0);
    const auto* original=s.get();
    for (int field=0;field<15;++field) {
        auto c=configuration();
        switch(field) {
        case 0:c.local.mac={};break;case 1:c.local.nickname="";break;case 2:c.local.ipv4={0,1,2,3};break;
        case 3:c.product[0]='X';break;case 4:c.room.index=24;break;case 5:c.server.ipv4={};break;case 6:c.server.port=0;break;
        case 7:c.pdp.profile.relay=true;break;case 8:c.ptp.profile.remote_offset=1;break;case 9:c.control.events=3;break;
        case 10:c.pdp.owners=17;break;case 11:c.ptp.receive_bytes=32769;break;case 12:c.events=7;break;
        case 13:c.diagnostics=129;break;case 14:c.room.product[0]='X';break;
        }
        CHECK(Session::create(c,io,s)!=Status::ok && s.get()==original && io.created==0);
    }
    for (int n=0;n<12;++n) {
        auto c=configuration(); std::unique_ptr<Session> result;
        test::fail_allocation_after=n; const auto status=Session::create(c,io,result); test::fail_allocation_after=-1;
        CHECK(status==Status::ok || status==Status::resource_exhausted); CHECK(bool(result)==(status==Status::ok)); CHECK(io.created==0);
    }
    snapshot.configuration.local.nickname="changed"; CHECK(snap(*s).configuration.local.nickname=="Peer");
    CHECK(s->reset_control(false)==Status::invalid_argument && !s->health().requires_control_closure);
}
void progression_and_gates() {
    test::FakeTransport io; auto s=make(io); ProConnectionId c; ProOperationToken op; TransportHandle h;
    CHECK(s->pdp_acquire(10000,h)==Status::invalid_state);
    CHECK(s->transport_established(c)==Status::ok); CHECK(!snap(*s).control.login_fully_written);
    CHECK(s->login(op)==Status::ok); ProPendingWrite w; CHECK(s->pending_control_write(c,w)==Status::ok);
    CHECK(s->report_control_write(w.token,{ProWriteDisposition::progress,100,0})==Status::ok);
    CHECK(snap(*s).control.phase==ProControlPhase::login_queued); collect(*s);
    CHECK(s->pending_control_write(c,w)==Status::ok && w.bytes.size()==44 && w.token.offset==100);
    CHECK(s->report_control_write(w.token,{ProWriteDisposition::progress,44,0})==Status::ok); collect(*s);
    std::vector<SessionDiagnostic> write_diagnostics;CHECK(s->diagnostics(write_diagnostics)==Status::ok);bool separate_id=false;
    for(const auto& d:write_diagnostics)if(d.write_record!=0){CHECK(d.operation==0 && d.connection==c);separate_id=true;}CHECK(separate_id);
    CHECK(snap(*s).control.login_fully_written && !snap(*s).control.server_responsive);
    CHECK(s->scan(op)==Status::ok && flush_control(*s,c)==ProBytes{4}); receive(*s,c,{5}); collect(*s);
    CHECK(snap(*s).scan_completed && snap(*s).control.server_responsive && snap(*s).control.scan_results.empty());
    CHECK(s->scan(op)==Status::ok); flush_control(*s,c);
    receive(*s,c,{4,'M','H','P','2','A','0','2','3',2,0x4d,0x48,0,0,9,5}); collect(*s);
    CHECK(snap(*s).control.scan_results.size()==1 && snap(*s).control.scan_results[0].supported_room->index==23);
    op=begin_join(*s,c); const auto p=connect_wire(peer(2)); receive(*s,c,p); collect(*s);
    auto provisional=snap(*s); CHECK(provisional.provisional_membership && !provisional.health.backend_joined);
    CHECK(provisional.roster.peers.size()==1 && !provisional.roster.membership_active);
    CHECK(s->pdp_acquire(10000,h)==Status::invalid_state && io.created==0);
    receive(*s,c,p); receive(*s,c,bssid()); const auto events=collect(*s);
    std::size_t results=0; for (const auto& e:events) if (const auto* r=std::get_if<SessionControlResult>(&e.data)) {
        CHECK(r->original.token.operation==op.operation && r->status==Status::ok && r->joined_roster && r->joined_roster->peers.size()==2); ++results;
    }
    CHECK(results==1 && snap(*s).roster.peers.size()==2 && !snap(*s).provisional_membership);
    CHECK(snap(*s).peer_readiness==SessionPeerReadiness::awaiting_transports);
    TransportHandle game; CHECK(s->pdp_acquire(10000,h)==Status::ok && s->pdp_acquire(20001,game)==Status::ok);
    const auto reliable=connected(*s); CHECK(snap(*s).peer_readiness==SessionPeerReadiness::simulated_transports_ready);
    CHECK(snap(*s).game_synchronization_unavailable);
    CHECK(s->ptp_close(reliable)==Status::ok); CHECK(snap(*s).peer_readiness==SessionPeerReadiness::awaiting_transports);
    s.reset(); io.all_closed();
    auto local=make(io); c=logged(*local); joined(*local,c,0);
    CHECK(snap(*local).peer_readiness==SessionPeerReadiness::local_only && snap(*local).remote_peers==0); local.reset(); io.all_closed();
}
void membership_conflicts_and_removal() {
    for (int conflict=0;conflict<4;++conflict) {
        test::FakeTransport io; auto s=make(io); const auto c=logged(*s); begin_join(*s,c);
        auto all=connect_wire(peer(2)); auto bad=peer(conflict==3?5:2);
        if(conflict==0)bad.nickname="different"; if(conflict==1)bad.mac[0]=4; if(conflict==2){bad.mac[5]=3;bad.ipv4=peer(2).ipv4;}
        if(conflict==3) { const auto p3=connect_wire(peer(3)),p4=connect_wire(peer(4)); all.insert(all.end(),p3.begin(),p3.end()); all.insert(all.end(),p4.begin(),p4.end()); }
        const auto wire=connect_wire(bad); all.insert(all.end(),wire.begin(),wire.end()); const auto b=bssid();all.insert(all.end(),b.begin(),b.end());
        receive(*s,c,all); const auto events=collect(*s);
        CHECK(!s->health().backend_joined && s->health().requires_control_closure);
        CHECK(snap(*s).roster.peers.size()==1 && !snap(*s).roster.membership_active);
        std::size_t failures=0; for(const auto& e:events)if(const auto* r=std::get_if<SessionControlResult>(&e.data)) {
            CHECK(r->original.kind==ProOperationKind::join && r->original.status==Status::ok && r->status!=Status::ok && r->layer==SessionLayer::membership); ++failures;
        }
        CHECK(failures==1); s.reset(); io.all_closed();
    }
    test::FakeTransport io; auto s=make(io); const auto c=logged(*s); joined(*s,c,2);
    TransportHandle udp,listen; CHECK(s->pdp_acquire(10000,udp)==Status::ok); const auto tcp=connected(*s);
    CHECK(s->ptp_listen(2,peer(2).mac,1,listen)==Status::ok); TransportOperation accept; CHECK(s->ptp_accept(listen,accept)==Status::pending);
    TransportBytes bytes{1,2,3}; std::vector<TransportOperation> fanout; TransportOperation send;
    CHECK(s->pdp_send_synthetic(udp,test::broadcast_mac,10000,input(bytes),fanout)==Status::ok && fanout.size()==2);
    CHECK(s->ptp_send_synthetic(tcp,input(bytes),send)==Status::ok && s->ptp_incoming(tcp,input(bytes))==Status::ok);
    receive(*s,c,{3,192,168,1,99}); collect(*s); CHECK(snap(*s).roster.peers.size()==3);
    receive(*s,c,{3,192,168,1,2}); const auto events=collect(*s); auto snapshot=snap(*s);
    CHECK(snapshot.health.backend_joined && snapshot.roster.peers.size()==2 && snapshot.roster.retiring.size()==1);
    CHECK(snapshot.ptp.resources==0 && snapshot.ptp.received_bytes==0 && snapshot.pdp.pending==1 && io.live==1);
    std::size_t removals=0,terminals=0;for(const auto& e:events) {
        if(const auto* m=std::get_if<SessionMembershipChange>(&e.data)){CHECK(m->change==SessionPeerChange::removed && m->roster.retiring.size()==1);++removals;}
        if(std::holds_alternative<PtpOutcome>(e.data))++terminals;
    }
    CHECK(removals==1 && terminals==2);
    const auto removed=identity_record(peer(2).mac,peer(3).mac);LobbyBytes unchanged{99};
    CHECK(s->encode_lobby_record({removed.data(),removed.size()},unchanged)==Status::missing_membership && unchanged==LobbyBytes{99});
    // Stage 4D.3C: the departed peer returns (same MAC and IP) and is admitted as a new incarnation.
    // It inherits nothing: the old PTP connection stays terminal and holds no resource, and the
    // fan-out queued before departure is not re-addressed to it.
    receive(*s,c,connect_wire(peer(2))); collect(*s);
    snapshot=snap(*s);
    CHECK(s->health().backend_joined && s->health().released_retiring==1 && snapshot.roster.peers.size()==3 && snapshot.roster.retiring.empty());
    CHECK(s->ptp_send_synthetic(tcp,input(bytes),send)!=Status::ok && snapshot.ptp.resources==0 && snapshot.ptp.received_bytes==0);
    CHECK(snapshot.pdp.pending<=1);
    LobbyBytes again; CHECK(s->encode_lobby_record({removed.data(),removed.size()},again)==Status::ok);
    s.reset(); io.all_closed();
}
void codec_and_synthetic_boundaries() {
    test::FakeTransport io; auto s=make(io); auto c=logged(*s); joined(*s,c,2);
    TransportHandle udp; CHECK(s->pdp_acquire(10000,udp)==Status::ok);
    const auto native=record(true,peer(3).mac); const auto dat=datagram(native); std::vector<TransportOperation> ops;
    LobbyBytes converted; CHECK(s->encode_lobby_record({native.data(),native.size()},converted)==Status::ok && converted==record(false,peer(3).mac));
    CHECK(s->send_lobby(udp,test::broadcast_mac,{dat.data(),dat.size()},ops)==Status::ok && ops.size()==2);
    CHECK(snap(*s).transport_operations.size()==2);
    for(const auto op:ops) { PdpPendingSend w; CHECK(s->pdp_pending(op,w)==Status::ok && w.bytes==datagram(record(false,peer(3).mac)));
        CHECK(s->pdp_report(op,{TransportWriteDisposition::progress,w.bytes.size(),0})==Status::ok); }
    collect(*s); CHECK(snap(*s).transport_operations.empty()); const auto before=snap(*s).pdp.pending;
    const auto identity=identity_record(peer(2).mac,peer(3).mac);
    CHECK(s->encode_lobby_record({identity.data(),identity.size()},converted)==Status::ok && converted.size()==30 && converted[5]==10);
    auto unsupported=dat;unsupported[4]=1;unsupported[6]=0x64;unsupported[7]=2;
    CHECK(s->send_lobby(udp,test::broadcast_mac,{unsupported.data(),unsupported.size()},ops)==Status::unsupported_schema && snap(*s).pdp.pending==before);
    auto malformed=dat;malformed.pop_back(); CHECK(s->send_lobby(udp,test::broadcast_mac,{malformed.data(),malformed.size()},ops)==Status::truncated);
    CHECK(s->send_lobby(udp,peer(99).mac,{dat.data(),dat.size()},ops)==Status::not_found && snap(*s).pdp.pending==0);
    auto psp=datagram(record(false,peer(1).mac)); PdpDatagram received; received.bytes={99};
    CHECK(s->pdp_incoming(udp,{peer(2).ipv4,10000},10000,input(psp))==Status::ok);
    LobbyReceiveEvidence evidence; auto r=s->receive_lobby(udp,received,&evidence); CHECK(r.status==Status::ok && r.consumed && received.bytes==datagram(record(true,peer(1).mac)));
    CHECK(evidence.valid && evidence.source==peer(2).mac && evidence.original_size==psp.size());
    CHECK(std::equal(psp.begin(),psp.end(),evidence.original.begin()));
    CHECK(evidence.translated_size==received.bytes.size() && std::equal(received.bytes.begin(),received.bytes.end(),evidence.translated.begin()));
    CHECK(evidence.peers==3 && evidence.macs[0]==peer(1).mac && evidence.ipv4[1]==peer(2).ipv4);
    CHECK(received.source==peer(2).mac && received.source_port==10000 && received.destination_port==10000);
    psp[4]=1;psp[6]=0x64;psp[7]=2; CHECK(s->pdp_incoming(udp,{peer(2).ipv4,10000},10000,input(psp))==Status::ok);
    received.bytes={99};r=s->receive_lobby(udp,received,&evidence);CHECK(!evidence.valid);CHECK(r.status==Status::unsupported_schema && r.consumed && received.bytes==TransportBytes{99});
    CHECK(s->receive_lobby(udp,received).status==Status::would_block);
    CHECK(s->pdp_incoming(udp,{peer(99).ipv4,10000},10000,input(psp))==Status::not_found);
    const auto tcp=connected(*s); std::vector<TransportBytes> frames; TransportBytes fragment{10,1,0};
    CHECK(s->diagnose_gameplay(tcp,input(fragment),frames)==Status::ok && frames.empty());
    CHECK(s->synthetic_lobby_feed(peer(2).mac,LobbyDirection::psp_to_native,{converted.data(),3},converted)==Status::ok);
    CHECK(snap(*s).diagnostic_buffered_bytes==3 && snap(*s).synthetic_streams==1);
    s->invalidate(); collect(*s); CHECK(snap(*s).diagnostic_buffered_bytes==0 && snap(*s).synthetic_streams==0);
    s.reset(); io.all_closed();
    auto disabled=make(io,configuration(false)); c=logged(*disabled); joined(*disabled,c);
    CHECK(disabled->pdp_acquire(10000,udp)==Status::ok);
    CHECK(disabled->pdp_send_synthetic(udp,peer(2).mac,10000,{},ops)==Status::unsupported_profile);
    CHECK(disabled->send_lobby(udp,peer(2).mac,{dat.data(),dat.size()},ops)==Status::missing_membership); // Inner peer3 absent, no blanket forwarding.
    disabled.reset();io.all_closed();
}
void lifecycle_and_backpressure() {
    test::FakeTransport io; auto s=make(io); auto c=logged(*s); auto join=begin_join(*s,c);
    receive(*s,c,connect_wire(peer(2))); collect(*s);
    CHECK(s->cancel_control(join)==Status::ok && s->health().requires_control_closure); collect(*s);
    CHECK(s->receive_control(c,{bssid().data(),7})==Status::invalid_state);
    CHECK(s->reset_control(false)==Status::invalid_argument);CHECK(s->reset_control(true)==Status::ok);collect(*s);
    const auto old_c=c; c=logged(*s);CHECK(c!=old_c);joined(*s,c);
    TransportHandle udp;CHECK(s->pdp_acquire(10000,udp)==Status::ok);const auto tcp=connected(*s);
    TransportBytes bytes{1,2,3};TransportOperation send;CHECK(s->ptp_send_synthetic(tcp,input(bytes),send)==Status::ok);
    CHECK(s->ptp_incoming(tcp,input(bytes))==Status::ok); PtpPendingWrite old_write;CHECK(s->ptp_pending(tcp,old_write)==Status::ok);
    const auto old_generation=s->health().generation;
    CHECK(s->control_eof(c)==Status::ok && !s->health().backend_joined && io.live==0);
    collect(*s);CHECK(snap(*s).ptp.received_bytes==0 && snap(*s).pdp.endpoints==0);
    std::vector<SessionDiagnostic> records;CHECK(s->diagnostics(records)==Status::ok);bool old_result=false;
    for(const auto& d:records)if(d.layer==SessionLayer::ptp && d.operation==send.id){CHECK(d.generation==old_generation);old_result=true;}CHECK(old_result);
    CHECK(s->reset_control(true)==Status::ok);collect(*s);c=logged(*s);joined(*s,c);
    CHECK(s->ptp_report(old_write.token,{TransportWriteDisposition::progress,1,0})==Status::stale_generation);
    CHECK(s->receive_control(old_c,{bssid().data(),7})==Status::stale_operation && s->health().backend_joined);
    const auto idle_tcp=connected(*s);TransportHandle idle_udp;CHECK(s->pdp_acquire(10000,idle_udp)==Status::ok);
    CHECK(s->ptp_failed(idle_tcp,-54)==Status::ok && s->pdp_failed(idle_udp,-55)==Status::ok && s->health().backend_joined);
    std::vector<SessionDiagnostic> losses;CHECK(s->diagnostics(losses)==Status::ok);bool tcp_loss=false,udp_loss=false;
    for(const auto& d:losses){if(d.transport_error==-54){CHECK(d.layer==SessionLayer::ptp && d.status==Status::transport_failure);tcp_loss=true;}if(d.transport_error==-55){CHECK(d.layer==SessionLayer::pdp && d.status==Status::transport_failure);udp_loss=true;}}
    CHECK(tcp_loss && udp_loss);collect(*s);
    TransportHandle listener;CHECK(s->ptp_listen(2,peer(2).mac,1,listener)==Status::ok);TransportOperation accept;
    CHECK(s->ptp_accept(listener,accept)==Status::pending);PtpAccepted accepted;
    CHECK(s->ptp_complete_accept(accept,Status::ok,{peer(2).ipv4,20001},accepted)==Status::ok);collect(*s);
    CHECK(!same_handle(listener,accepted.handle));CHECK(s->ptp_close(listener)==Status::ok);
    CHECK(s->ptp_incoming(accepted.handle,input(bytes))==Status::ok && s->ptp_eof(accepted.handle)==Status::ok);
    TransportBytes out;CHECK(s->ptp_receive(accepted.handle,99,out)==Status::ok && out==bytes);
    CHECK(s->ptp_receive(accepted.handle,99,out)==Status::disconnected);
    CHECK(s->advance_time(2000)==Status::ok); ProOperationToken leave;CHECK(s->leave(leave)==Status::ok && io.live==0);
    CHECK(flush_control(*s,c)==ProBytes{3});collect(*s);CHECK(s->health().requires_control_closure);
    CHECK(s->reset_control(true)==Status::ok);collect(*s);c=logged(*s);
    CHECK(s->join(join)==Status::ok);ProPendingWrite partial;CHECK(s->pending_control_write(c,partial)==Status::ok);
    CHECK(s->report_control_write(partial.token,{ProWriteDisposition::progress,2,0})==Status::ok);collect(*s);
    CHECK(s->leave(leave)==Status::ok && same_handle({leave.connection,leave.operation},{join.connection,join.operation}));collect(*s);
    CHECK(s->pending_control_write(c,partial)==Status::invalid_state && s->health().requires_control_closure);
    s.reset();io.all_closed();
    auto config=configuration();config.events=8;config.diagnostics=2;s=make(io,config);c=logged(*s);joined(*s,c);
    const auto h=connected(*s);std::array<TransportOperation,8> ops{};
    for(auto& op:ops)CHECK(s->ptp_send_synthetic(h,input(bytes),op)==Status::ok);
    for(auto op:ops){PtpPendingWrite w;CHECK(s->ptp_pending(h,w)==Status::ok && same_operation(w.token.operation,op));CHECK(s->ptp_report(w.token,{TransportWriteDisposition::progress,w.bytes.size(),0})==Status::ok);}
    CHECK(s->pump()==Status::ok && s->health().events==8);
    s->invalidate();CHECK(io.live==0 && !s->health().backend_joined);
    auto events=collect(*s);std::set<std::uint64_t> ids;std::uint64_t previous=0;std::size_t terminal=0;
    for(const auto& e:events){CHECK(e.sequence>previous);previous=e.sequence;if(const auto* r=std::get_if<PtpOutcome>(&e.data)){CHECK(ids.insert(r->result.operation.id).second);++terminal;}}
    CHECK(terminal==8 && s->health().diagnostic_drops>0);
    std::vector<SessionDiagnostic> diagnostics;CHECK(s->diagnostics(diagnostics)==Status::ok && diagnostics.size()==2 && diagnostics[0].sequence<diagnostics[1].sequence);
    s.reset();io.all_closed();
}
void clocks_and_allocation() {
    test::FakeTransport io;auto s=make(io);auto c=logged(*s);joined(*s,c);TransportHandle h;TransportOperation op;
    CHECK(s->ptp_open(0,peer(2).mac,1,h)==Status::ok && s->ptp_connect(h,op)==Status::pending);
    CHECK(s->advance_time(4999)==Status::ok);collect(*s);CHECK(snap(*s).ptp.pending==1);
    CHECK(s->advance_time(4998)==Status::invalid_argument && s->health().now==4999);
    CHECK(s->advance_time(5000)==Status::ok);auto events=collect(*s);bool timed=false;
    for(const auto& e:events)if(const auto* r=std::get_if<PtpOutcome>(&e.data))timed=r->result.status==Status::timeout;
    CHECK(timed && s->health().backend_joined);s.reset();io.all_closed();
    s=make(io);c=logged(*s);begin_join(*s,c);receive(*s,c,{4,'M'});CHECK(s->control_eof(c)==Status::ok);collect(*s);
    CHECK(s->health().last_failure==Status::truncated && !s->health().backend_joined);s.reset();io.all_closed();
    for(int n=0;n<14;++n){
        s=make(io);c=logged(*s);const auto g=s->health().generation;
        ProOperationToken joining;test::fail_allocation_after=n;const auto result=s->join(joining);test::fail_allocation_after=-1;
        CHECK(result==Status::ok || result==Status::resource_exhausted);
        if(result!=Status::ok)CHECK(s->health().generation==g && !snap(*s).provisional_membership);
        s.reset();io.all_closed();
    }
    for(int n=0;n<22;++n){
        s=make(io);c=logged(*s);const auto token=begin_join(*s,c);auto bytes=connect_wire(peer(2));const auto b=bssid();bytes.insert(bytes.end(),b.begin(),b.end());receive(*s,c,bytes);
        test::fail_allocation_after=n;const auto status=s->pump();test::fail_allocation_after=-1;
        CHECK(status==Status::ok || status==Status::resource_exhausted);
        const auto all=collect(*s);CHECK(snap(*s).roster.peers.size()==2 && s->health().backend_joined);
        std::size_t count=0;for(const auto& e:all)if(const auto* r=std::get_if<SessionControlResult>(&e.data))if(r->original.token.operation==token.operation)++count;
        CHECK(count==1);s.reset();io.all_closed();
    }
    s=make(io);c=logged(*s);joined(*s,c);CHECK(s->pdp_acquire(10000,h)==Status::ok);
    TransportBytes bytes{1};std::vector<TransportOperation> ops;CHECK(s->pdp_send_synthetic(h,peer(2).mac,10000,input(bytes),ops)==Status::ok);
    CHECK(s->pdp_report(ops[0],{TransportWriteDisposition::progress,1,0})==Status::ok);CHECK(s->pump()==Status::ok);
    std::vector<SessionEvent> out;test::fail_allocation_after=0;const auto status=s->poll_events(256,out);test::fail_allocation_after=-1;
    CHECK(status==Status::resource_exhausted && out.empty() && s->health().events==1);
    CHECK(collect(*s).size()==1);s->invalidate();collect(*s);s.reset();io.all_closed();
    for(int n=0;n<18;++n){
        s=make(io);c=logged(*s);joined(*s,c);const auto tcp=connected(*s);
        CHECK(s->ptp_send_synthetic(tcp,input(bytes),op)==Status::ok);
        receive(*s,c,{3,192,168,1,2});
        test::fail_allocation_after=n;const auto processed=s->pump();test::fail_allocation_after=-1;
        CHECK(processed==Status::ok || processed==Status::resource_exhausted);
        const auto all=collect(*s);const auto state=snap(*s);
        CHECK(state.health.backend_joined && state.roster.peers.size()==1 && state.roster.retiring.size()==1 && state.ptp.resources==0);
        std::size_t changes=0,results=0;for(const auto& e:all){if(std::holds_alternative<SessionMembershipChange>(e.data))++changes;if(std::holds_alternative<PtpOutcome>(e.data))++results;}
        CHECK(changes==1 && results==1);s.reset();io.all_closed();
    }
}
// Stage 4C.3B.1 (review M1): Session::translate_outbound_lobby applies the same routing
// preflight as PdpBridge::submit_lobby, so a datagram the bridge would refuse at preflight is
// rejected here too and can never be counted as translated by the dry-run owner.
void outbound_lobby_route_preflight() {
    test::FakeTransport io; auto s=make(io); auto c=logged(*s); joined(*s,c,1);
    const MacAddress peer2=peer(2).mac, peer3=peer(3).mac, non_unicast{1,0,0,0,0,0};
    NativePeerAlias a2{},a3{},ab{};
    CHECK(encode_unicast(peer2,a2)==Status::ok); CHECK(encode_unicast(peer3,a3)==Status::ok);
    CHECK(encode_broadcast(kBroadcastMac,ab)==Status::ok);
    auto native_record=[&](const NativePeerAlias& dest){
        TransportBytes b(30,0); b[0]=2; b[1]=0x10; b[2]=0x60; b[3]=0x03;
        std::copy(dest.begin(),dest.end(),b.begin()+10); b[28]=255; b[29]=255; return b;
    };
    auto native_datagram=[&](std::initializer_list<const NativePeerAlias*> dests){
        TransportBytes d{0x12,0x34,0x56,0x78};
        for (const auto* dest:dests){ const auto r=native_record(*dest); d.insert(d.end(),r.begin(),r.end()); }
        return d;
    };
    const auto input=[](const TransportBytes& d){ return LobbyInput{d.data(),d.size()}; };
    LobbyBytes out{};
    // Valid unicast: the single record's destination equals the outer request.
    auto d=native_datagram({&a2});
    CHECK(s->translate_outbound_lobby(peer2,input(d),out)==Status::ok && out.size()==24);
    // Valid broadcast.
    out.clear(); d=native_datagram({&ab});
    CHECK(s->translate_outbound_lobby(kBroadcastMac,input(d),out)==Status::ok && out.size()==24);
    // Outer destination and record destination mismatch.
    out.clear(); d=native_datagram({&a3});
    CHECK(s->translate_outbound_lobby(peer2,input(d),out)==Status::invalid_endpoint && out.empty());
    // Conflicting unicast destinations (two records, two different peers).
    out.clear(); d=native_datagram({&a2,&a3});
    CHECK(s->translate_outbound_lobby(peer2,input(d),out)==Status::invalid_endpoint && out.empty());
    // Mixed broadcast and unicast records.
    out.clear(); d=native_datagram({&ab,&a2});
    CHECK(s->translate_outbound_lobby(kBroadcastMac,input(d),out)==Status::invalid_endpoint && out.empty());
    // Invalid destination alias: a non-unicast outer MAC with unicast records. Unreachable from
    // the hooks (tickets come from the adapter), so this is defense in depth for direct callers.
    out.clear(); d=native_datagram({&a2});
    CHECK(s->translate_outbound_lobby(non_unicast,input(d),out)==Status::invalid_mac && out.empty());
    s.reset(); io.all_closed();
}
void suite(){initialization();progression_and_gates();membership_conflicts_and_removal();codec_and_synthetic_boundaries();lifecycle_and_backpressure();clocks_and_allocation();outbound_lobby_route_preflight();}
}
int main(){return test::run("session",suite);}
