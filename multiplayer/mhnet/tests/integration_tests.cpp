#include "integration_harness.hpp"
#include "allocation_failure.hpp"
#include <iostream>
using namespace integration;
namespace {
struct Totals{unsigned executions{};};
template<class Body> std::string run(Totals& totals,const Schedule& schedule,const char* name,unsigned natives,Body body,SessionConfiguration config={}){
    Network net(schedule,natives,schedule.id==2?'A':'Q',schedule.id==2?23:0,config);++totals.executions;
    try{body(net);const auto signature=net.fingerprint();net.finish();return signature;}
    catch(const std::exception& e){throw std::runtime_error(std::string("scenario=")+name+" schedule="+schedule.name+" step="+std::to_string(net.steps)+" ("+net.last_step+"): "+e.what());}
}
void scenario_a(Network& n){n.step("A independent packed control records");CHECK(login(peer(1)).size()==144&&notification(peer(4)).size()==139&&scan(group('Q',0)).size()==15&&bssid().size()==7);
    n.log_in(0);CHECK(n.control.empty());n.empty_scan=true;n.scan_rooms(0);CHECK(n.snapshot(0).control.scan_results.empty()&&n.snapshot(0).control.server_responsive);
    n.empty_scan=false;n.scan_rooms(0);const auto scans=n.snapshot(0).control.scan_results;CHECK(scans.size()==3&&scans[0].supported_room&&scans[1].supported_room&&!scans[2].supported_room);
    CHECK(scans[0].wire.group==group('Q',0)&&scans[1].wire.group==group('A',23));
    const auto selected=n.node(0).room;CHECK(selected.size()==8);n.join_room(0);CHECK(n.snapshot(0).health.backend_joined&&n.snapshot(0).peer_readiness==SessionPeerReadiness::awaiting_transports);
    Bytes expected=login(n.node(0).identity);append(expected,{4,4});append(expected,connect(selected));CHECK(n.node(0).actual_control_wire==expected);
    n.tick(2000);n.flush_control(0);CHECK(n.pings==1&&n.control.empty());CHECK(n.snapshot(0).game_synchronization_unavailable);
}
void scenario_b(Network& n){n.step("B pre-BSSID visibility and independent sessions");n.log_in(0);const auto join=n.join_room(0,false);CHECK(!n.control.empty());
    // Deliver complete peer records separately while retaining the fixture's BSSID.
    std::vector<ControlDelivery> saved=std::move(n.control);n.control.clear();Bytes joined_bytes;for(const auto& d:saved)append(joined_bytes,d.bytes);
    CHECK(joined_bytes.size()>=7);const Bytes tail(joined_bytes.end()-7,joined_bytes.end());CHECK(tail==bssid());joined_bytes.resize(joined_bytes.size()-7);
    n.queue_control(0,joined_bytes);n.deliver_control();auto provisional=n.snapshot(0);CHECK(provisional.provisional_membership&&!provisional.health.backend_joined&&provisional.roster.peers.size()==1);
    TransportHandle blocked;CHECK(n.session(0).pdp_acquire(10000,blocked)==Status::invalid_state&&n.node(0).io.created==0);
    n.queue_control(0,tail);n.deliver_control();CHECK(n.snapshot(0).roster.peers.size()==2);
    bool join_result=false;for(const auto& e:n.node(0).events)if(const auto* r=std::get_if<SessionControlResult>(&e.data))if(r->original.token.operation==join.operation){CHECK(r->status==Status::ok&&r->joined_roster&&r->joined_roster->peers.size()==2);join_result=true;}CHECK(join_result);
    for(std::size_t i=1;i<n.nodes.size();++i){n.log_in(static_cast<int>(i));n.join_room(static_cast<int>(i));}
    for(std::size_t i=0;i<n.nodes.size();++i){const auto s=n.snapshot(static_cast<int>(i));CHECK(s.roster.peers.size()==n.nodes.size()+1&&!s.provisional_membership);CHECK(s.game_synchronization_unavailable);}
    n.queue_control(0,notification(peer(4)));n.queue_control(0,disconnect(ip(99)));n.deliver_control();CHECK(n.snapshot(0).roster.peers.size()==n.nodes.size()+1);
    // Ambiguous IPv4 is rejected at admission; no private registry corruption is used.
    auto conflict=peer(9);conflict.ipv4=ip(4);n.queue_control(0,notification(conflict));n.queue_control(0,disconnect(ip(4)));n.deliver_control();
    CHECK(!n.snapshot(0).health.backend_joined&&n.snapshot(0).health.requires_control_closure);
    CHECK(n.snapshot(0).roster.peers.size()==1);
}
void scenario_c(Network& n){n.setup();const auto a=n.acquire(0,10000);const auto b=n.acquire(1,10000);(void)b;
    n.step("C literal golden packets");CHECK(golden22(false).size()==34&&golden22(true).size()==52&&golden28(false).size()==27&&golden28(true).size()==37);
    auto operations=n.send_lobby(0,a,mac(4),golden22(true));CHECK(operations.size()==1);n.send_datagram(0,operations[0]);CHECK(n.psp_received.empty());n.deliver();CHECK(n.psp_received.back()==golden22(false));
    n.psp_datagram(0,10000,golden22(false));n.deliver();PdpDatagram out;auto r=n.session(0).receive_lobby(a,out);CHECK(r.status==Status::ok&&r.consumed&&out.bytes==golden22(true)&&out.source==mac(4));
    for(const auto& row:supported){n.step("C all supported schemas both directions");const std::array<MacAddress,2> identities{mac(2),mac(1)};
        const auto native=datagram(record(row,true,mac(4),identities));const auto expected=datagram(record(row,false,mac(4),identities));
        operations=n.send_lobby(0,a,mac(4),native);n.send_datagram(0,operations[0]);n.deliver();CHECK(n.psp_received.back()==expected);
        const auto incoming=datagram(record(row,false,mac(1),identities,3,row.identities!=0));const auto expected_native=datagram(record(row,true,mac(1),identities));
        n.psp_datagram(0,10000,incoming);n.deliver();r=n.session(0).receive_lobby(a,out);CHECK(r.status==Status::ok&&r.consumed&&out.bytes==expected_native);
        CHECK(out.source==mac(4)&&out.source_port==10000&&out.destination_port==10000);
    }
    n.step("C actual native-to-native virtual PDP and targeted inner broadcast");const auto inner=record(supported[12],true,mac(2));const auto psp_inner=record(supported[12],false,mac(2));
    operations=n.send_lobby(0,a,test::broadcast_mac,datagram(inner));CHECK(operations.size()==2);
    for(const auto op:operations)n.send_datagram(0,op);CHECK(n.snapshot(1).pdp.received==0);n.deliver();
    CHECK(n.psp_received.back()==datagram(psp_inner));CHECK(n.session(1).receive_lobby(*n.node(1).udp[0],out).status==Status::ok&&out.bytes==datagram(inner)&&out.source==mac(1));
    Bytes combined=record(supported[0],true,mac(4));append(combined,record(supported[13],true,mac(4)));Bytes expected=record(supported[0],false,mac(4));append(expected,record(supported[13],false,mac(4)));
    operations=n.send_lobby(0,a,mac(4),datagram(combined,{0,0,0,0}));n.send_datagram(0,operations[0]);n.deliver();CHECK(n.psp_received.back()==datagram(expected,{0,0,0,0}));
    n.step("C all 23 default-disabled rows remain rejected");
    for(const auto& row:unsupported){const auto native=datagram(record(row,true,mac(4)));std::vector<TransportOperation> unchanged{{{99,99},99}};
        CHECK(n.session(0).send_lobby(a,mac(4),lobby_input(native),unchanged)==Status::unsupported_schema&&unchanged[0].id==99&&n.snapshot(0).pdp.pending==0);
        n.psp_datagram(0,10000,datagram(record(row,false,mac(1))));n.deliver();out.bytes={99};r=n.session(0).receive_lobby(a,out);CHECK(r.status==Status::unsupported_schema&&r.consumed&&out.bytes==Bytes{99});
    }
    std::vector<TransportOperation> rejected;const auto bad=golden28(true);CHECK(n.session(0).send_lobby(a,mac(4),lobby_input(bad),rejected)==Status::unsupported_schema);
    n.psp_datagram(0,10000,golden28(false));n.deliver();CHECK(n.session(0).receive_lobby(a,out).status==Status::unsupported_schema);
    auto malformed=datagram(record(supported[0],true,mac(4)));malformed.pop_back();CHECK(n.session(0).send_lobby(a,mac(4),lobby_input(malformed),rejected)==Status::truncated&&n.snapshot(0).pdp.pending==0);
    malformed=datagram(record(supported[0],false,mac(1)));malformed.pop_back();n.psp_datagram(0,10000,malformed);n.deliver();out.bytes={99};r=n.session(0).receive_lobby(a,out);
    CHECK(r.status==Status::truncated&&r.consumed&&out.bytes==Bytes{99});
}
void scenario_d(Network& n){n.setup();auto first=n.acquire(0,10000);const auto shared=n.acquire(0,10000);const auto game1=n.acquire(0,20001),game2=n.acquire(0,20001);n.acquire(1,10000);n.acquire(1,20001);
    CHECK(n.node(0).io.created==2&&n.session(0).pdp_release(first)==Status::ok);CHECK(n.session(0).pdp_release(game1)==Status::ok&&n.node(0).io.live==2);
    const Bytes payload{0,1,2,0xff,4};auto ops=n.send_raw(0,shared,test::broadcast_mac,10000,payload);CHECK(ops.size()==2&&n.snapshot(0).pdp.received==0);
    for(const auto op:ops){PdpPendingSend w;CHECK(n.session(0).pdp_pending(op,w)==Status::ok);n.send_datagram(0,op,w.destination==mac(2));}n.deliver();CHECK(n.psp_received.back()==payload&&n.snapshot(1).pdp.received==0);
    ops=n.send_raw(0,shared,test::broadcast_mac,10000,payload);CHECK(ops.size()==2);n.queue_control(0,notification(peer(3)));n.queue_control(1,notification(peer(3)));n.deliver_control();
    CHECK(n.snapshot(0).roster.peers.size()==4&&n.snapshot(0).pdp.pending==2);for(auto op:ops)n.send_datagram(0,op);n.deliver();
    PdpDatagram membership_snapshot;CHECK(n.session(1).pdp_receive(*n.node(1).udp[0],8192,membership_snapshot).status==Status::ok&&membership_snapshot.bytes==payload);
    PdpDatagram received;CHECK(n.session(0).pdp_receive(shared,8192,received).status==Status::would_block);
    ops=n.send_raw(0,shared,mac(1),20001,payload);CHECK(n.deliveries.empty()&&n.session(0).pdp_receive(game2,4,received).status==Status::too_small);
    CHECK(n.session(0).pdp_receive(game2,5,received).status==Status::ok&&received.bytes==payload&&received.source_port==10000&&received.destination_port==20001);
    ops=n.send_raw(1,*n.node(1).udp[1],mac(1),10000,payload);n.send_datagram(1,ops[0]);n.deliver();received.bytes={99};auto small=n.session(0).pdp_receive(shared,4,received);
    CHECK(small.status==Status::too_small&&small.required==5&&received.bytes==Bytes{99});CHECK(n.session(0).pdp_receive(shared,5,received).status==Status::ok&&received.bytes==payload&&received.source==mac(2)&&received.source_port==20001);
    CHECK(n.session(0).pdp_incoming(shared,{ip(4),10000},10000,input(payload),true)==Status::truncated&&n.snapshot(0).pdp.received==0);
    std::vector<TransportOperation> rejected;CHECK(n.session(0).pdp_send_synthetic(shared,mac(99),10000,input(payload),rejected)==Status::not_found);
    ops=n.send_raw(0,shared,mac(2),10000,payload);n.queue_control(0,disconnect(ip(2)));n.deliver_control();PdpPendingSend stale;
    CHECK(n.session(0).pdp_pending(ops[0],stale)==Status::stale_operation);
    CHECK(n.session(0).pdp_send_synthetic(shared,mac(2),10000,input(payload),rejected)==Status::not_found);CHECK(n.snapshot(0).roster.retiring.size()==1);
    CHECK(n.session(0).pdp_release(shared)==Status::ok&&n.session(0).pdp_release(game2)==Status::ok&&n.node(0).io.live==0);
}
void scenario_e(Network& n){n.setup();n.step("E explicit participant-index port plan, independent of roster order");const unsigned a_index=2,b_index=0;
    const auto link=n.connect_stream(0,1,a_index,b_index);CHECK(n.session(1).ptp_close(link.listener)==Status::ok);
    auto state=n.snapshot(0);bool port=false;for(const auto& c:state.connections)if(same_handle(c.handle,link.left_handle)){CHECK(c.local.port==20002&&c.remote.port==20000);port=true;}CHECK(port);
    const auto a=gameplay(2),b=gameplay(0);const Bytes one(a.begin(),a.begin()+10),remaining(a.begin()+10,a.end());n.send_stream(link,false,one);n.send_stream(link,false,remaining);
    n.send_stream(link,true,b);n.flush_stream(link,false);n.flush_stream(link,true);n.deliver();CHECK(n.read_stream(0,link.left_handle)==b);
    CHECK(n.session(1).ptp_eof(link.right_handle)==Status::ok);CHECK(n.read_stream(1,link.right_handle,true,true)==a);CHECK(n.diagnostic_records.size()==4);
    CHECK(n.session(1).finish_gameplay_diagnostic(link.right_handle)==Status::ok);CHECK(n.session(1).ptp_close(link.right_handle)==Status::ok);
    const auto psp_link=n.connect_psp_stream(0,1,0);n.send_stream(psp_link,false,a);n.flush_stream(psp_link,false);n.deliver();CHECK(n.psp_stream_received==a);
    n.psp_stream_send(psp_link,b);n.deliver();CHECK(n.read_stream(0,psp_link.left_handle)==b);
    TransportHandle refused,waiting,listen;TransportOperation rop,wop,aop;
    CHECK(n.session(0).ptp_open(3,mac(4),3,refused)==Status::ok&&n.session(0).ptp_connect(refused,rop)==Status::pending);n.expect(0,rop,true);
    CHECK(n.session(0).ptp_complete_connect(rop,Status::refused,-61)==Status::ok);
    CHECK(n.session(0).ptp_open(3,mac(2),1,waiting)==Status::ok&&n.session(0).ptp_connect(waiting,wop)==Status::pending);n.expect(0,wop,true);
    CHECK(n.session(1).ptp_listen(3,mac(1),3,listen)==Status::ok&&n.session(1).ptp_accept(listen,aop)==Status::pending);n.expect(1,aop,true);
    n.tick(4999);CHECK(n.snapshot(0).ptp.pending==1);n.tick(5000);CHECK(n.snapshot(0).ptp.pending==0&&n.snapshot(1).ptp.pending==0);
    PtpAccepted late;CHECK(n.session(0).ptp_complete_connect(wop,Status::ok)!=Status::ok);CHECK(n.session(1).ptp_complete_accept(aop,Status::ok,{ip(1),20003},late)!=Status::ok);
    n.flush_control(0);n.flush_control(1);CHECK(n.pings==2);
    TransportHandle departing;TransportOperation interrupted;CHECK(n.session(0).ptp_open(3,mac(2),0,departing)==Status::ok&&n.session(0).ptp_connect(departing,interrupted)==Status::pending);n.expect(0,interrupted,true);
    n.queue_control(0,disconnect(ip(2)));n.deliver_control();CHECK(n.snapshot(0).ptp.pending==0&&n.snapshot(0).roster.retiring.size()==1);
    CHECK(n.session(0).ptp_complete_connect(interrupted,Status::ok)!=Status::ok);
}
void scenario_f(Network& n){n.setup();const auto old=n.acquire(0,10000);n.acquire(1,10000);auto link=n.connect_stream(0,1,2,0);
    const auto bytes=gameplay(2);n.send_stream(link,false,bytes);PtpPendingWrite pending;CHECK(n.session(0).ptp_pending(link.left_handle,pending)==Status::ok);
    const Bytes written(pending.bytes.begin(),pending.bytes.begin()+2);n.capture(true,0,1,link.left_port,link.right_port,written);n.queue({true,0,1,link.right_handle,{ip(1),link.left_port},link.right_port,written});
    CHECK(n.session(0).ptp_report(pending.token,{TransportWriteDisposition::progress,2,0})==Status::ok);n.deliver();
    CHECK(n.session(0).ptp_failed(link.left_handle,-32)==Status::ok);n.collect(0);
    CHECK(n.session(1).ptp_eof(link.right_handle)==Status::ok&&n.read_stream(1,link.right_handle,true)==written);
    n.psp_datagram(0,10000,{7,8,9});CHECK(!n.deliveries.empty());const auto old_control=n.node(0).connection;
    n.session(0).invalidate();CHECK(!n.session(0).health().backend_joined&&n.node(0).io.live==0);n.collect(0);
    n.queue_control(0,bssid());CHECK(n.session(0).reset_control(false)==Status::invalid_argument);n.reset_control(0);
    CHECK(n.discarded_control>=7&&n.discarded_data>=3);n.log_in(0);const auto join=n.join_room(0,false);
    CHECK(n.session(0).cancel_control(join)==Status::ok);n.collect(0);n.reset_control(0);
    n.open_control(0);ProOperationToken partial_login;CHECK(n.session(0).login(partial_login)==Status::ok);n.expect(0,partial_login);ProPendingWrite login_write;
    CHECK(n.session(0).pending_control_write(n.node(0).connection,login_write)==Status::ok);CHECK(n.session(0).report_control_write(login_write.token,{ProWriteDisposition::progress,2,0})==Status::ok);
    n.server_bytes(0,Bytes(login_write.bytes.begin(),login_write.bytes.begin()+2));CHECK(n.node(0).server_input.size()==2);
    CHECK(n.session(0).pending_control_write(n.node(0).connection,login_write)==Status::ok);CHECK(n.session(0).report_control_write(login_write.token,{ProWriteDisposition::failure,0,-32})==Status::ok);
    n.collect(0);n.reset_control(0);CHECK(n.node(0).server_input.empty());
    n.log_in(0);n.join_room(0);const auto fresh=n.acquire(0,10000);CHECK(!same_handle(fresh,old));
    CHECK(n.session(0).receive_control(old_control,pro_input(bssid()))==Status::stale_operation);
    CHECK(n.session(0).pdp_incoming(old,{ip(4),10000},10000,input(Bytes{1}))==Status::stale_generation);
    CHECK(n.session(0).ptp_report(pending.token,{TransportWriteDisposition::progress,1,0})==Status::stale_generation);
    auto ops=n.send_raw(0,fresh,mac(4),10000,{0xfa,0xce});n.send_datagram(0,ops[0]);n.deliver();CHECK(n.psp_received.back()==(Bytes{0xfa,0xce}));
    ProOperationToken leave;CHECK(n.session(0).leave(leave)==Status::ok);n.expect(0,leave);CHECK(n.node(0).io.live==0);n.flush_control(0);n.deliver_control();CHECK(n.session(0).health().requires_control_closure);
    n.reset_control(0);n.log_in(0);n.join_room(0);n.acquire(0,10000);CHECK(n.session(0).control_eof(n.node(0).connection)==Status::ok);n.collect(0);CHECK(n.node(0).io.live==0);
}
void scenario_g(Network& n){n.setup();const auto udp=n.acquire(0,10000);n.acquire(1,10000);
    std::vector<TransportOperation> unchanged{{{99,99},99}};CHECK(n.session(0).pdp_send_synthetic(udp,test::broadcast_mac,10000,input(Bytes{1}),unchanged)==Status::capacity_reached&&unchanged[0].id==99&&n.snapshot(0).pdp.pending==0);
    const auto link=n.connect_stream(0,1,2,0);TransportOperation big;Bytes full(8192,0x5a);CHECK(n.session(0).ptp_send_synthetic(link.left_handle,input(full),big)==Status::ok);n.expect(0,big,true);
    TransportOperation rejected;CHECK(n.session(0).ptp_send_synthetic(link.left_handle,input(Bytes{1}),rejected)==Status::capacity_reached);
    CHECK(n.session(0).ptp_cancel(big)==Status::ok);n.collect(0);CHECK(n.session(0).ptp_close(link.left_handle)==Status::ok);
    auto pressure=n.connect_psp_stream(0,0,0);
    for(int round=0;round<2;++round){for(int i=0;i<8;++i){TransportOperation op;CHECK(n.session(0).ptp_send_synthetic(pressure.left_handle,input(Bytes{1}),op)==Status::ok);n.expect(0,op,true);}
        for(int i=0;i<8;++i){PtpPendingWrite w;CHECK(n.session(0).ptp_pending(pressure.left_handle,w)==Status::ok);const Bytes prefix{w.bytes[0]};
            n.capture(true,0,psp,pressure.left_port,pressure.right_port,prefix);n.queue({true,0,psp,{}, {ip(1),pressure.left_port},pressure.right_port,prefix});
            CHECK(n.session(0).ptp_report(w.token,{TransportWriteDisposition::progress,1,0})==Status::ok);}
        CHECK(n.session(0).pump()==Status::ok&&n.session(0).health().events==8);
        n.deliver();
        const auto exact=notification(peer(4));CHECK(n.session(0).receive_control(n.node(0).connection,pro_input(exact))==Status::capacity_reached);
        if(round==1){n.session(0).invalidate();CHECK(n.node(0).io.live==0);}n.collect(0);
        if(round==0){CHECK(n.session(0).receive_control(n.node(0).connection,pro_input(exact))==Status::ok);n.collect(0);CHECK(n.snapshot(0).roster.peers.size()==3);}
    }
    CHECK(n.session(0).health().diagnostic_drops>0);
    // Snapshot and output-collection fault scopes never include harness allocation.
    n.reset_control(0);n.log_in(0);n.join_room(0);n.acquire(0,10000);SessionSnapshot output;output.configuration.local.nickname="unchanged";
    test::fail_allocation_after=0;const auto status=n.session(0).snapshot(output);test::fail_allocation_after=-1;
    CHECK(status==Status::resource_exhausted&&output.configuration.local.nickname=="unchanged");n.collect(0);CHECK(n.snapshot(0).health.backend_joined);
    n.queue_control(0,notification(peer(4)));Bytes retry;for(const auto& d:n.control)append(retry,d.bytes);n.control.clear();
    test::fail_allocation_after=0;const auto accepted=n.session(0).receive_control(n.node(0).connection,pro_input(retry));test::fail_allocation_after=-1;
    CHECK(accepted==Status::resource_exhausted);CHECK(n.session(0).receive_control(n.node(0).connection,pro_input(retry))==Status::ok);n.collect(0);
}
void extra_boundaries(Totals& totals,const Schedule& schedule){
    // Capacity/conflict failures and parser limits are independent, bounded subcases.
    for(int kind=0;kind<3;++kind)run(totals,schedule,"identity-capacity-boundary",3,[kind](Network& n){n.setup();auto bad=peer(9);if(kind==0){bad.mac=mac(4);bad.nickname="conflict";}if(kind==1){bad.mac=mac(4);bad.mac[0]=4;}
        n.queue_control(0,notification(bad));n.deliver_control();CHECK(!n.snapshot(0).health.backend_joined);
        CHECK(n.session(0).health().last_failure==(kind==0?Status::identity_conflict:kind==1?Status::mac_collision:Status::capacity_reached));});
    SessionConfiguration c;c.control.parser.events=1;run(totals,schedule,"parser-feed-boundary",1,[](Network& p){p.log_in(0);ProOperationToken scan_op;CHECK(p.session(0).scan(scan_op)==Status::ok);p.expect(0,scan_op);p.flush_control(0);
        Bytes all;for(const auto& d:p.control)append(all,d.bytes);p.control.clear();CHECK(p.session(0).receive_control(p.node(0).connection,pro_input(all))==Status::capacity_reached);
        CHECK(p.session(0).receive_control(p.node(0).connection,pro_input(all))==Status::capacity_reached);
        for(const auto byte:all)CHECK(p.session(0).receive_control(p.node(0).connection,{&byte,1})==Status::ok);p.collect(0);CHECK(p.snapshot(0).scan_completed);},c);
    run(totals,schedule,"destruction-with-active-resources",2,[](Network& n){n.setup();n.acquire(0,10000);n.acquire(0,20001);n.connect_stream(0,1,2,0);CHECK(n.node(0).io.live==3);
        CHECK(n.node(0).expected==n.node(0).seen);n.close_control(0);n.node(0).session.reset();n.node(0).io.all_closed();});
    for(unsigned timer=0;timer<6;++timer){SessionConfiguration config;if(timer==1)config.control.write_timeout_ms=100;
        run(totals,schedule,"deadline-boundary",timer==4?2:1,[timer](Network& n){
            if(timer==0){n.open_control(0);n.tick(4999);CHECK(!n.session(0).health().requires_control_closure);n.tick(5000);CHECK(n.session(0).health().requires_control_closure);return;}
            if(timer==1){n.open_control(0);ProOperationToken login_op;CHECK(n.session(0).login(login_op)==Status::ok);n.expect(0,login_op);ProPendingWrite w;CHECK(n.session(0).pending_control_write(n.node(0).connection,w)==Status::ok);
                CHECK(n.session(0).report_control_write(w.token,{ProWriteDisposition::progress,2,0})==Status::ok);n.server_bytes(0,Bytes(w.bytes.begin(),w.bytes.begin()+2));n.tick(99);n.tick(100);CHECK(n.session(0).health().last_failure==Status::timeout);return;}
            if(timer==4){n.setup();auto link=n.connect_stream(0,1,2,0);const auto b=gameplay(2);n.send_stream(link,false,b);PtpPendingWrite w;CHECK(n.session(0).ptp_pending(link.left_handle,w)==Status::ok);Bytes prefix(w.bytes.begin(),w.bytes.begin()+2);
                n.capture(true,0,1,link.left_port,link.right_port,prefix);n.queue({true,0,1,link.right_handle,{ip(1),link.left_port},link.right_port,prefix});CHECK(n.session(0).ptp_report(w.token,{TransportWriteDisposition::progress,2,0})==Status::ok);n.deliver();
                CHECK(n.read_stream(1,link.right_handle,false,true)==prefix);n.tick(4999);n.tick(5000);CHECK(n.snapshot(0).ptp.resources==0&&n.session(0).health().backend_joined);
                CHECK(n.session(1).ptp_eof(link.right_handle)==Status::ok&&n.session(1).finish_gameplay_diagnostic(link.right_handle)==Status::truncated);return;}
            n.log_in(0);if(timer==2){ProOperationToken op;CHECK(n.session(0).scan(op)==Status::ok);n.expect(0,op);n.flush_control(0);n.tick(4999);n.tick(5000);CHECK(n.session(0).health().last_failure==Status::timeout);return;}
            const auto op=n.join_room(0,false);n.tick(4999);if(timer==5)CHECK(n.session(0).cancel_control(op)==Status::ok);n.tick(5000);CHECK(!n.snapshot(0).health.backend_joined);
            CHECK(n.session(0).health().last_failure==(timer==5?Status::cancelled:Status::timeout));n.deliver_control();
        },config);
    }
    run(totals,schedule,"allocation-and-publication-retry",2,[](Network& n){n.setup();const auto h=n.acquire(0,10000);const auto data=datagram(record(supported[13],true,mac(4)));
        for(int fault=0;fault<14;++fault){std::vector<TransportOperation> ops{{{99,99},99}};test::fail_allocation_after=fault;const auto status=n.session(0).send_lobby(h,test::broadcast_mac,lobby_input(data),ops);test::fail_allocation_after=-1;
            CHECK(status==Status::ok||status==Status::resource_exhausted);if(status==Status::ok){CHECK(ops.size()==2);for(auto op:ops){n.expect(0,op,false);CHECK(n.session(0).pdp_cancel(op)==Status::ok);}n.collect(0);}else CHECK(ops[0].id==99&&n.snapshot(0).pdp.pending==0);}
        n.session(0).invalidate();n.collect(0);n.reset_control(0);n.log_in(0);n.join_room(0,false);Bytes all;
        for(auto it=n.control.begin();it!=n.control.end();)if(it->target==0){append(all,it->bytes);it=n.control.erase(it);}else ++it;
        CHECK(n.session(0).receive_control(n.node(0).connection,pro_input(all))==Status::ok);test::fail_allocation_after=0;const auto status=n.session(0).pump();test::fail_allocation_after=-1;
        CHECK(status==Status::resource_exhausted);n.collect(0);CHECK(n.snapshot(0).health.backend_joined);n.deliver_control();
    });
}
void suite(){Totals totals,boundaries;for(const auto& schedule:schedules){const auto a=run(totals,schedule,"A",1,scenario_a);run(totals,schedule,"B",3,scenario_b);const auto c=run(totals,schedule,"C",2,scenario_c);
        run(totals,schedule,"D",2,scenario_d);run(totals,schedule,"E",2,scenario_e);run(totals,schedule,"F",2,scenario_f);
        SessionConfiguration limits;limits.events=8;limits.diagnostics=2;limits.pdp.endpoint_records=1;run(totals,schedule,"G",2,scenario_g,limits);
        CHECK(a==run(totals,schedule,"A-repeat",1,scenario_a));CHECK(c==run(totals,schedule,"C-repeat",2,scenario_c));extra_boundaries(boundaries,schedule);
    }CHECK(totals.executions==27&&boundaries.executions==36);std::cout<<"integration: 7 scenario groups, 27 primary/replay + 36 boundary runs = 63, 3 schedules\n";
}
}
int main(){return test::run("integration",suite);}
