#include "pdp_bridge_fixture.hpp"
#include "mhnet/native_lobby.hpp"
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <functional>
#include <map>
#include <fstream>
#include <cstdlib>
#include <mutex>
#include <thread>
using namespace mhnet;
using namespace mhnet::native;
using namespace bridge_test;
namespace {
const auto local = peer(1, {10,0,0,1}), a = peer(2, {10,0,0,2}), b = peer(3, {10,0,0,3});
struct Calls final : PdpSocketSyscalls {
    std::map<int, TransportEndpoint> bound;
    int next{40}, error{}, close_error{}; bool short_send{};
    std::vector<TransportBytes> sent; std::vector<TransportEndpoint> targets;
    std::vector<int> fds; std::function<void()> on_send;
    PdpSocketCall open() noexcept override { return {next++,0}; }
    PdpSocketCall configure(int) noexcept override { return {0,0}; }
    PdpSocketCall bind(int fd, TransportEndpoint e) noexcept override { bound[fd]=e; return {0,0}; }
    PdpSocketCall local(int fd, TransportEndpoint& e) noexcept override { e=bound.at(fd); return {0,0}; }
    PdpSocketCall send(int fd, TransportEndpoint e, const std::uint8_t* p, std::size_t n) noexcept override {
        fds.push_back(fd); targets.push_back(e); sent.emplace_back(p,p+n);
        if(on_send) on_send();
        if(error) return {-1,error};
        return {static_cast<std::int64_t>(n)-(short_send?1:0),0};
    }
    PdpSocketRead receive(int, std::uint8_t*, std::size_t) noexcept override { return {{-1,EAGAIN},{},false,false}; }
    PdpSocketCall close(int fd) noexcept override { bound.erase(fd); return close_error ? PdpSocketCall{-1,close_error}:PdpSocketCall{0,0}; }
};
struct Tick final : Clock { std::uint64_t now_ms() noexcept override { return 1000; } };
struct Config final : ConfigSource {
    NativeConfig value;
    Config() { value.mac=local.mac; value.hall.hall=24000; value.lobby_udp=LobbyUdpMode::bidirectional; CHECK(native_custom_descriptor(24000,value.hall.room)); }
    ConfigStatus load(NativeConfig& c) override { c=value; return ConfigStatus::ok; }
};
struct Rig {
    Calls calls; PdpSocketIo io{calls,PdpSendPolicy::native_permit};
    Tick tick; Config cfg; OutboundLobbyQueue out{32}; InboundLobbyQueue in;
    Adapter adapter{cfg,tick}; std::unique_ptr<Session> session; std::unique_ptr<PdpBridge> bridge;
    ProConnectionId control{}; std::uint64_t generation{};
    Rig() {
        CHECK(Session::create(configuration(local,true),io,session)==Status::ok);
        control=join(*session,{a,b}); CHECK(session->advance_time(1000)==Status::ok); PdpBridgeOptions bo; bo.experimental_hall=true; bo.native_permits=true;
        bridge=std::make_unique<PdpBridge>(*session,io,bo); CHECK(bridge->open()==Status::ok);
        adapter.authenticate_player(); adapter.configure_receive(in); adapter.configure_outbound(out,LobbyUdpMode::bidirectional);
        adapter.set_player_group(24000); adapter.set_match_online(true); adapter.set_match_proc(kProcStart);
        Command c; CHECK(adapter.take_command(c)); generation=c.generation; publish(ResultKind::joined);
        adapter.udp_open(); activate();
    }
    void publish(ResultKind kind=ResultKind::roster, std::vector<PeerConfig> remotes={a,b}) {
        BackendResult r; r.kind=kind; r.generation=generation; r.core_generation=session->health().generation;
        r.routing_revision=session->routing_revision(); r.lobby_resource=bridge->lobby_resource();
        for(const auto& p:remotes) { r.remotes[r.remote_count]=p.mac; r.remote_ipv4[r.remote_count++]=p.ipv4; }
        CHECK(adapter.deliver(r)==Status::ok);
    }
    void activate() { ReceiveContext c; CHECK(adapter.receive_request(c)); CHECK(adapter.acknowledge_receive(c)); }
    OutboundLobbyEntry entry(const TransportBytes& bytes, MacAddress dest=kBroadcastMac) {
        CHECK(adapter.admit_outbound(dest,bytes.data(),bytes.size(),1000)==OutboundAdmission::ok);
        OutboundLobbyEntry e; CHECK(out.pop(e)); return e;
    }
    void submit(const TransportBytes& bytes, MacAddress dest=kBroadcastMac) {
        auto e=entry(bytes,dest); PdpBridgeSubmit s; CHECK(bridge->submit_native_lobby(e,s)==Status::ok); CHECK(s.operations.size()==e.stamp.count);
    }
    void send() { SendPermit p; CHECK(bridge->prepare_native_send(p)==Status::ok); const bool committed=adapter.commit_send(p);
        CHECK(committed); CHECK(bridge->finish_native_send(p,committed)==Status::ok); adapter.settle_send(p); }
};
TransportBytes poll(MacAddress dest=kBroadcastMac, std::uint16_t key=0x6003) { return datagram(false,2,key,dest,2,{}); }
void eligibility() {
    const auto good=poll(); CHECK(outbound_lobby_eligible(good.data(),good.size()));
    for(auto key:{0x6003,0x6004}) { const auto d=poll(kBroadcastMac,static_cast<std::uint16_t>(key)); CHECK(outbound_lobby_eligible(d.data(),d.size())); }
    for(auto key:{0x6005,0x6201}) { const auto d=datagram(false,2,static_cast<std::uint16_t>(key),kBroadcastMac,0,TransportBytes(208)); CHECK(d.size()==242 && outbound_lobby_eligible(d.data(),d.size())); }
    const auto md=minidata(false); CHECK(md.size()==222 && outbound_lobby_eligible(md.data(),md.size()));
    const auto mv=message(false,0x6402,10,kBroadcastMac); CHECK(mv.size()==92 && outbound_lobby_eligible(mv.data(),mv.size()));
    for(auto d:{poll(kBroadcastMac,0x6205), datagram(false,2,0x6202,kBroadcastMac,0,TransportBytes(208)), message(false,0x6402,15,kBroadcastMac), message(false,0x6404,10,a.mac)}) {
        CHECK(!outbound_lobby_eligible(d.data(),d.size()));
        auto batch=good; batch.insert(batch.end(),d.begin()+4,d.end()); CHECK(!outbound_lobby_eligible(batch.data(),batch.size()));
    }
    auto batch=good; batch.insert(batch.end(),md.begin()+4,md.end()); CHECK(outbound_lobby_eligible(batch.data(),batch.size()));
    for(std::size_t n=0;n<good.size();++n) CHECK(!outbound_lobby_eligible(good.data(),n));
    CHECK(!outbound_lobby_eligible(nullptr,34)); CHECK(!outbound_lobby_eligible(good.data(),8193));
}
void quest_maintenance() {
    for (const auto key : {0x6001, 0x6002}) {
        const auto id = static_cast<std::uint16_t>(key);
        for (const auto dest : {a.mac, b.mac}) {
            const auto native = poll(dest, id);
            CHECK(outbound_lobby_eligible(native.data(), native.size()));
            Rig r; r.submit(native, dest); r.send();
            CHECK(r.calls.sent.size() == 1);
            CHECK(r.calls.sent[0] == datagram(true, 2, id, dest, 2, {}));
            for (std::size_t n = 0; n < native.size(); ++n)
                CHECK(!outbound_lobby_eligible(native.data(), n));
            for (const auto offset : {4U, 5U, 32U, 33U}) {
                auto bad = native; bad[offset] = 0;
                CHECK(!outbound_lobby_eligible(bad.data(), bad.size()));
            }
            auto body = datagram(false, 2, id, dest, 2, {0});
            CHECK(!outbound_lobby_eligible(body.data(), body.size()));
            auto trailing = native; trailing.push_back(0);
            CHECK(!outbound_lobby_eligible(trailing.data(), trailing.size()));
            auto batch = native; const auto unsupported = message(false, 0x6402, 15, kBroadcastMac);
            batch.insert(batch.end(), unsupported.begin() + 4, unsupported.end());
            CHECK(!outbound_lobby_eligible(batch.data(), batch.size()));
        }
        // Neither a valid heartbeat nor its policy admission may survive UDP retirement.
        Rig r; r.submit(poll(a.mac, id), a.mac); SendPermit permit;
        CHECK(r.bridge->prepare_native_send(permit) == Status::ok);
        r.adapter.udp_close(); CHECK(!r.adapter.commit_send(permit));
        CHECK(r.bridge->finish_native_send(permit, false) == Status::refused && r.calls.sent.empty());
    }
}
void target_pose() {
    auto native = message(false, 0x6402, 9, kBroadcastMac);
    auto expected = message(true, 0x6402, 9, kBroadcastMac);
    native[84] = expected[66] = 0x34; native[85] = expected[67] = 0xab;
    native[86] = 0x7f; // Producer-owned area/residue, unread by9 consumers.
    native[87] = expected[69] = 6; native[88] = expected[70] = 15;
    native[89] = expected[71] = 1; // Real flag must reach the PSP.
    native[90] = 0x55; native[91] = 0x66;
    CHECK(outbound_lobby_eligible(native.data(), native.size()));
    Rig r; r.submit(native); r.send(); r.send();
    CHECK(r.calls.sent.size() == 2 && r.calls.sent[0] == expected && r.calls.sent[1] == expected);
    for (const auto& bad : {message(false, 0x6404, 9, a.mac),
                            message(false, 0x6402, 9, kBroadcastMac, 1),
                            message(false, 0x6402, 20, kBroadcastMac, 1),
                            message(false, 0x6402, 8, kBroadcastMac)})
        CHECK(!outbound_lobby_eligible(bad.data(), bad.size()));
    for (std::size_t n = 0; n < native.size(); ++n)
        CHECK(!outbound_lobby_eligible(native.data(), n));
    auto batch = native; auto bad = message(false, 0x6402, 20, kBroadcastMac, 1);
    batch.insert(batch.end(), bad.begin() + 4, bad.end());
    CHECK(!outbound_lobby_eligible(batch.data(), batch.size()));
    Rig retired; retired.submit(native); SendPermit permit;
    CHECK(retired.bridge->prepare_native_send(permit) == Status::ok);
    retired.adapter.udp_close(); CHECK(!retired.adapter.commit_send(permit));
    CHECK(retired.bridge->finish_native_send(permit, false) == Status::refused && retired.calls.sent.empty());
}
void atomic_admission_and_fifo() {
    Rig r; auto bytes=poll(); auto e=r.entry(bytes); bytes[0]=99;
    CHECK(e.bytes[0]==0 && e.stamp.count==2 && e.stamp.peers[0].mac==a.mac && e.stamp.peers[1].mac==b.mac);
    CHECK(e.stamp.lifetime.epoch!=0 && e.stamp.routing_revision==r.session->routing_revision());
    CHECK(r.adapter.admit_outbound(local.mac,bytes.data(),bytes.size(),0)==OutboundAdmission::invalid);
    CHECK(r.adapter.admit_outbound(MacAddress{},bytes.data(),bytes.size(),0)==OutboundAdmission::invalid);
    PdpBridgeSubmit submitted; CHECK(r.bridge->submit_native_lobby(e,submitted)==Status::ok);
    for(int n=0;n<2;++n) r.send(); CHECK(r.calls.targets.size()==2);
    CHECK(r.calls.targets[0].ipv4==a.ipv4 && r.calls.targets[1].ipv4==b.ipv4);
    CHECK(r.calls.sent[0]==datagram(true,2,0x6003,kBroadcastMac,2,{}));
    CHECK(r.calls.sent[0]==r.calls.sent[1] && r.calls.fds[0]==r.calls.fds[1]);
    CHECK(r.calls.bound.at(r.calls.fds[0]).port==10000 && r.calls.targets[0].port==10000);
    SendPermit p; CHECK(r.bridge->prepare_native_send(p)==Status::would_block);
    auto bs=r.bridge->stats(); CHECK(bs.native_parents==1 && bs.native_destinations==2 && bs.sends_completed==2 && bs.pending==0);
    std::vector<PdpBridgeSend> results; CHECK(r.bridge->drain_sends(results)==Status::ok && results.size()==2);
    r.submit(poll(a.mac),a.mac); r.send(); CHECK(r.calls.targets.back().ipv4==a.ipv4);
    auto st=r.io.stats(); CHECK(st.send_attempts==3 && st.send_success==3);
    // Queue partition at quiescence, including pressure and explicit flush.
    for(int n=0;n<32;++n) CHECK(r.adapter.admit_outbound(kBroadcastMac,bytes.data(),bytes.size(),0)==OutboundAdmission::ok);
    CHECK(r.adapter.admit_outbound(kBroadcastMac,bytes.data(),bytes.size(),0)==OutboundAdmission::full);
    CHECK(r.out.flush()==32); auto qs=r.out.stats(); CHECK(qs.pushed==qs.popped+qs.flushed+qs.depth);
}
void revocation_and_consume_once() {
    { Rig r; r.submit(poll()); SendPermit p; CHECK(r.bridge->prepare_native_send(p)==Status::ok);
      r.adapter.udp_close(); CHECK(!r.adapter.commit_send(p));
      CHECK(r.bridge->finish_native_send(p,false)==Status::refused); CHECK(r.calls.sent.empty()); }
    Rig r; r.submit(poll()); SendPermit p, next;
    CHECK(r.bridge->prepare_native_send(p)==Status::ok && r.adapter.commit_send(p));
    CHECK(r.bridge->prepare_native_send(next)==Status::ok && !r.adapter.commit_send(next));
    // Deterministic rendezvous: game thread revokes while the owner is inside the syscall seam.
    std::mutex mutex; std::condition_variable cv; bool entered=false, revoked=false;
    std::thread game([&] { std::unique_lock<std::mutex> lock(mutex); cv.wait(lock,[&]{return entered;}); lock.unlock();
        r.adapter.udp_close(); lock.lock(); revoked=true; lock.unlock(); cv.notify_one(); });
    r.calls.on_send=[&] { std::unique_lock<std::mutex> lock(mutex); entered=true; cv.notify_one(); cv.wait(lock,[&]{return revoked;}); };
    CHECK(r.bridge->finish_native_send(p,true)==Status::ok); r.adapter.settle_send(p); game.join(); r.calls.on_send=nullptr;
    CHECK(r.calls.sent.size()==1); TransportWriteResult w;
    CHECK(r.io.send_permitted(p,w)==Status::refused);
    CHECK(r.bridge->prepare_native_send(next)==Status::ok); CHECK(!r.adapter.commit_send(next));
    CHECK(r.bridge->finish_native_send(next,false)==Status::refused); CHECK(r.calls.sent.size()==1);
    // close/reopen does not revive the other frozen operation.
    r.adapter.udp_open(); r.activate(); CHECK(!r.adapter.commit_send(next));
    CHECK(r.bridge->stats().pending==0 && r.bridge->stats().permits_committed==1);
}
void gates_errors_and_reuse() {
    for(auto mode:{LobbyUdpMode::disabled,LobbyUdpMode::dry_run,LobbyUdpMode::receive_only}) {
        Rig r; r.adapter.configure_outbound(r.out,mode); auto e=r.entry(poll());
        PdpBridgeSubmit s; CHECK(r.bridge->submit_native_lobby(e,s)==Status::ok);
        SendPermit p; CHECK(r.bridge->prepare_native_send(p)==Status::ok && !r.adapter.commit_send(p));
        CHECK(r.bridge->finish_native_send(p,false)==Status::refused); CHECK(r.calls.sent.empty());
    }
    for(int error:{EAGAIN,EINTR,EHOSTUNREACH,EACCES,EBADF,ENOTSOCK,ENETDOWN}) {
        Rig r; r.calls.error=error; r.submit(poll(a.mac),a.mac); SendPermit p;
        CHECK(r.bridge->prepare_native_send(p)==Status::ok && r.adapter.commit_send(p));
        const auto status=r.bridge->finish_native_send(p,true); r.adapter.settle_send(p);
        CHECK(status==Status::ok || status==Status::transport_failure); CHECK(r.calls.sent.size()==1);
        CHECK(r.bridge->stats().pending==0); CHECK(r.bridge->prepare_native_send(p)!=Status::ok); CHECK(r.calls.sent.size()==1);
        const auto io=r.io.stats(); CHECK(io.send_attempts==1 && io.send_success==0);
        CHECK(io.send_would_block+io.send_interrupted+io.send_destination_error+io.send_short+io.send_terminal==1);
        std::vector<PdpBridgeSend> results; CHECK(r.bridge->drain_sends(results)==Status::ok && results.size()==1 && results[0].status!=Status::ok);
    }
    { Rig r; r.calls.short_send=true; r.submit(poll(a.mac),a.mac); r.send(); CHECK(r.io.stats().send_short==1); }
    { Rig r; r.submit(poll()); r.send(); r.calls.error=EHOSTUNREACH; r.send();
      CHECK(r.bridge->stats().sends_completed==1 && r.bridge->stats().sends_failed==1); CHECK(r.calls.sent.size()==2); }
    { Rig r; r.submit(poll(a.mac),a.mac); SendPermit p; CHECK(r.bridge->prepare_native_send(p)==Status::ok);
      const auto old=r.bridge->lobby_resource(); CHECK(r.bridge->close()==Status::ok); std::vector<PdpBridgeSend> done; CHECK(r.bridge->drain_sends(done)==Status::ok); r.calls.next=40;
      CHECK(r.bridge->open()==Status::ok && r.bridge->lobby_resource()!=old); r.publish(); r.activate();
      CHECK(!r.adapter.commit_send(p)); CHECK(r.calls.sent.empty());
      r.calls.close_error=EINTR; CHECK(r.bridge->close()==Status::transport_failure); CHECK(r.bridge->open()==Status::invalid_state); }
    { Rig r; r.submit(poll()); CHECK(r.session->advance_time(6000)==Status::ok); SendPermit p;
      CHECK(r.bridge->prepare_native_send(p)==Status::would_block); CHECK(r.bridge->stats().native_expired==2); CHECK(r.calls.sent.empty()); }
    { Rig r; auto e=r.entry(poll()); const auto c=peer(4,{10,0,0,4}); const auto wire=connect_wire(c);
      CHECK(r.session->receive_control(r.control,{wire.data(),wire.size()})==Status::ok); collect(*r.session);
      PdpBridgeSubmit submit; CHECK(r.bridge->submit_native_lobby(e,submit)==Status::retiring_identity && r.calls.sent.empty()); }
    for(auto policy:{PdpSendPolicy::blocked,PdpSendPolicy::native_permit}) {
        Calls calls; PdpSocketIo io(calls,policy); SimResource resource; CHECK(io.create(SimResourceKind::datagram,resource)==Status::ok);
        CHECK(io.bind(resource,{local.ipv4,10000})==Status::ok); TransportWriteResult w;
        CHECK(io.send(resource,{a.ipv4,10000},{1,2},w)==Status::refused); SendPermit p;
        CHECK(io.send_permitted(p,w)==Status::refused && calls.sent.empty());
    }
}
// Admission can be newer than the Session clock sampled by the owner.
void admission_clock_expiry() {
    { Rig r; auto e=r.entry(poll(a.mac),a.mac); e.enqueued_ms=1001;
      PdpBridgeSubmit submitted; CHECK(r.bridge->submit_native_lobby(e,submitted)==Status::ok);
      r.send(); CHECK(r.calls.sent.size()==1 && r.bridge->stats().native_expired==0); }
    { Rig r; auto e=r.entry(poll(a.mac),a.mac); e.enqueued_ms=1001;
      PdpBridgeSubmit submitted; CHECK(r.bridge->submit_native_lobby(e,submitted)==Status::ok);
      // The generic transport starts its own deadline at Session time 1000.
      CHECK(r.session->advance_time(6000)==Status::ok); SendPermit p;
      CHECK(r.bridge->prepare_native_send(p)==Status::would_block);
      std::vector<PdpBridgeSend> done; CHECK(r.bridge->drain_sends(done)==Status::ok && done.size()==1);
      CHECK(done[0].status!=Status::timeout && r.bridge->stats().native_expired==0); }
    for (auto now : {6000ULL,6001ULL}) {
      Rig r; auto e=r.entry(poll(a.mac),a.mac); e.enqueued_ms=1001;
      CHECK(r.session->advance_time(1001)==Status::ok);
      PdpBridgeSubmit submitted; CHECK(r.bridge->submit_native_lobby(e,submitted)==Status::ok);
      CHECK(r.session->advance_time(now)==Status::ok); SendPermit p;
      if(now==6000) { CHECK(r.bridge->prepare_native_send(p)==Status::ok); CHECK(r.bridge->stats().native_expired==0); }
      else { CHECK(r.bridge->prepare_native_send(p)==Status::would_block); CHECK(r.bridge->stats().native_expired==1);
        std::vector<PdpBridgeSend> done; CHECK(r.bridge->drain_sends(done)==Status::ok && done.size()==1);
        CHECK(done[0].status==Status::timeout && r.calls.sent.empty()); }
    }
}
void routing_and_bookkeeping() {
    { Rig r; r.submit(poll(a.mac),a.mac);
      // Same IP is retired then re-used by a different MAC. The original operation is final.
      ProBytes removed{3,a.ipv4[0],a.ipv4[1],a.ipv4[2],a.ipv4[3]};
      CHECK(r.session->receive_control(r.control,{removed.data(),removed.size()})==Status::ok); collect(*r.session);
      const auto replacement=peer(4,a.ipv4); const auto wire=connect_wire(replacement);
      CHECK(r.session->receive_control(r.control,{wire.data(),wire.size()})==Status::ok); collect(*r.session);
      SendPermit p; const auto prepared=r.bridge->prepare_native_send(p);
      CHECK(prepared==Status::would_block || prepared==Status::invalid_state);
      CHECK(r.calls.sent.empty() && r.bridge->stats().pending==0);
      std::vector<PdpBridgeSend> done; CHECK(r.bridge->drain_sends(done)==Status::ok && done.size()==1 && done[0].destination==a.mac); }
    { Rig r; r.submit(poll(a.mac),a.mac);
      // Admit a deferred control loss during the syscall seam. It does not close sockets.
      // Subsequent bookkeeping must retain the exact successful physical result even when
      // Session processes that loss and rejects reporting against the old generation.
      r.calls.on_send=[&] { CHECK(r.session->defer_control_loss(r.control,true)==Status::ok); };
      SendPermit p; CHECK(r.bridge->prepare_native_send(p)==Status::ok && r.adapter.commit_send(p));
      CHECK(r.bridge->finish_native_send(p,true)==Status::ok); r.adapter.settle_send(p);
      CHECK(r.io.stats().send_success==1 && r.bridge->stats().sends_completed==1);
      std::vector<PdpBridgeSend> done; CHECK(r.bridge->drain_sends(done)==Status::ok && done.size()==1);
      CHECK(done[0].status==Status::ok && done[0].bookkeeping!=Status::ok); }
    { Rig r; auto outer=r.entry(poll(a.mac)); PdpBridgeSubmit sub;
      // Broadcast outer with unicast inner keeps the inner recipient; both frozen
      // destinations receive identical bytes. No fan-out recipient rewriting.
      CHECK(r.bridge->submit_native_lobby(outer,sub)==Status::ok); r.send(); r.send();
      CHECK(r.calls.sent[0]==r.calls.sent[1]);
      CHECK(std::equal(a.mac.begin(),a.mac.end(),r.calls.sent[0].begin()+14)); }
    { Rig r; auto mixed=poll(); const auto bad=poll(kBroadcastMac,0x6205); mixed.insert(mixed.end(),bad.begin()+4,bad.end());
      auto e=r.entry(mixed); PdpBridgeSubmit sub;
      CHECK(r.bridge->submit_native_lobby(e,sub)==Status::unsupported_schema && r.calls.sent.empty()); }
    { Rig r; r.submit(poll()); r.submit(poll()); r.submit(poll()); r.submit(poll());
      SendPermit p; CHECK(r.bridge->prepare_native_send(p)==Status::ok && r.adapter.commit_send(p));
      CHECK(r.bridge->finish_native_send(p,true)==Status::ok);
      r.submit(poll()); // Fills a reused low slot; the older parent still comes first.
      for(int n=0;n<9;++n) r.send();
      for(std::size_t n=0;n<10;++n) CHECK(r.calls.targets[n].ipv4==(n%2==0?a.ipv4:b.ipv4));
      const auto bs=r.bridge->stats(); CHECK(bs.native_destinations==bs.sends_completed+bs.sends_failed+bs.sends_finalized+bs.pending); }
}
void send_fidelity() {
    SendFidelity f; Rig r; f.clock=&r.tick; r.bridge->observe_sends(&f);
    f.activate(1000); r.submit(poll(a.mac),a.mac); r.send();
    CHECK(f.state.load()==FidelityState::complete); CHECK(compare_send_fidelity(f.record));
    CHECK(std::equal(r.calls.sent[0].begin(),r.calls.sent[0].end(),f.record.actual.begin()));
    const auto saved=f.record; r.submit(poll()); r.send(); CHECK(f.record.fields==saved.fields);
    auto fixture=[](const SendFidelityRecord& value,const std::string& name) {
        std::array<std::uint8_t,kFidelityFileLimit> bytes{}; std::size_t size=0;
        CHECK(encode_send_fidelity(value,bytes.data(),bytes.size(),size)); SendFidelityRecord decoded;
        CHECK(decode_send_fidelity(bytes.data(),size,decoded));
        CHECK(compare_send_fidelity(decoded)==compare_send_fidelity(value));
        if(const auto* dir=std::getenv("MHNET_SEND_FIXTURES")) {
            std::ofstream file(std::string(dir)+"/"+name+".bin",std::ios::binary);
            file.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(size)); CHECK(bool(file));
        }
        bytes[1015]=1; CHECK(!decode_send_fidelity(bytes.data(),size,decoded));
        CHECK(!decode_send_fidelity(bytes.data(),size-1,decoded));
    };
    fixture(saved,"valid");
    auto two=saved; two.fields[RosterCount]=2; two.macs[2]={}; two.ips[2]={}; CHECK(compare_send_fidelity(two)); fixture(two,"valid2");
    auto four=saved; four.fields[RosterCount]=4; four.macs[3]=peer(4,{10,0,0,4}).mac; four.ips[3]={10,0,0,4};
    CHECK(compare_send_fidelity(four)); fixture(four,"valid4"); unsigned n=0;
    for(auto field:{PermitGeneration,PermitEpoch,PermitRevision,PermitCore,PermitRouting,PermitResource,
        ActualResource,OpGeneration,OpId,PeerGeneration,PeerIncarnation,AdmissionPeerIncarnation,
        Committed,Consumed,LocalPort,RemotePort,ResultBits,SavedErrno}) {
        auto bad=saved; ++bad.fields[field]; CHECK(!compare_send_fidelity(bad)); fixture(bad,"bad"+std::to_string(n++));
    }
    for(unsigned kind=0;kind<7;++kind) {
        auto bad=saved;
        if(kind==0) bad.actual[0]^=1;
        if(kind==1) bad.translated[0]^=1;
        if(kind==2) bad.remote[3]^=1;
        if(kind==3) bad.peer[5]^=1;
        if(kind==4) bad.macs[1]=bad.macs[0];
        if(kind==5) bad.ips[1]=bad.ips[0];
        if(kind==6) bad.original[6]^=1;
        CHECK(!compare_send_fidelity(bad)); fixture(bad,"bad"+std::to_string(n++));
    }
    SendFidelity timeout; timeout.activate(1000); timeout.tick(30999); CHECK(timeout.state.load()==FidelityState::armed);
    timeout.tick(31000); CHECK(timeout.state.load()==FidelityState::inconclusive); timeout.activate(31001);
    CHECK(timeout.state.load()==FidelityState::inconclusive);
    SendFidelity abandoned; Rig other; abandoned.clock=&other.tick; other.bridge->observe_sends(&abandoned);
    abandoned.activate(1000); other.submit(poll()); CHECK(other.bridge->close()==Status::ok);
    CHECK(abandoned.state.load()==FidelityState::inconclusive);
}
void initialization_exchange() {
    for(const auto& bytes:{message(false,0x6402,14,kBroadcastMac,1),message(false,0x6404,14,a.mac,1),message(false,0x6404,15,a.mac)}) {
        for(const auto& outer:{a.mac,kBroadcastMac}) {
            Rig r; CHECK(outbound_lobby_eligible(bytes.data(),bytes.size()));
            r.submit(bytes,outer); r.send();
            if(outer==kBroadcastMac) r.send();
            CHECK(r.calls.sent.size()==(outer==kBroadcastMac?2:1));
            CHECK(r.calls.sent[0].size()==(bytes.size()==77?59:74));
            CHECK(r.calls.targets[0].ipv4==a.ipv4 && r.calls.targets[0].port==10000);
            if(outer==kBroadcastMac) CHECK(r.calls.sent[0]==r.calls.sent[1] && r.calls.targets[1].ipv4==b.ipv4);
        }
    }
}
void quest_permits() {
    const auto native = quest_advertisement(false, local.mac);
    const auto expected = quest_advertisement(true, local.mac);
    { Rig r; r.submit(native); r.send(); r.send();
      CHECK(r.calls.sent.size() == 2 && r.calls.sent[0] == expected && r.calls.sent[1] == expected);
      CHECK(r.calls.targets[0].port == 10000 && r.calls.targets[1].port == 10000); }
    { Rig r; r.submit(native); SendPermit permit;
      CHECK(r.bridge->prepare_native_send(permit) == Status::ok);
      r.adapter.udp_close(); CHECK(!r.adapter.commit_send(permit));
      CHECK(r.bridge->finish_native_send(permit, false) == Status::refused && r.calls.sent.empty()); }
    { Rig r; const auto request = quest_join_request(false, a.mac); r.submit(request, a.mac); r.send();
      CHECK(r.calls.sent.size() == 1 && r.calls.sent[0] == quest_join_request(true, a.mac)); }
}
void suite() { target_pose(); quest_maintenance(); quest_permits(); eligibility(); atomic_admission_and_fifo(); revocation_and_consume_once(); gates_errors_and_reuse(); routing_and_bookkeeping(); admission_clock_expiry(); send_fidelity(); initialization_exchange(); }
}
int main() { return test::run("native_send",suite); }
