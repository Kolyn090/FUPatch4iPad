#include "mhnet/native_receive_fidelity.hpp"
#include "mhnet/native_lobby.hpp"
#include "mhnet/lobby_codec.hpp"
#include "test_support.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
#include <thread>
#include <cstdio>
using namespace mhnet;
using namespace mhnet::native;
namespace {
struct ClockTest : Clock { std::uint64_t now_ms() noexcept override { return 100; } };
struct Config : ConfigSource {
    ConfigStatus load(NativeConfig& c) override {
        c.mac={2,0x4d,0x48,0,0,1}; c.nickname="Local"; c.hall.hall=24000;
        native_custom_descriptor(24000,c.hall.room); c.lan.local={192,168,1,20}; return ConfigStatus::ok;
    }
};
struct Fixture {
    ClockTest clock; Config config; ReceiveFidelity fidelity; Adapter adapter{config,clock};
    InboundLobbyQueue queue{2}; NativeReceiveStats stats; ReceiveContext context; PeerTicket peer;
    LobbyReceiveEvidence input;
    Fixture(bool enabled=true) {
        adapter.authenticate_player(); adapter.configure_receive(queue,enabled?&fidelity:nullptr);
        adapter.set_player_group(24000); adapter.set_match_online(true); adapter.set_match_proc(kProcStart);
        Command command; CHECK(adapter.take_command(command));
        BackendResult r; r.kind=ResultKind::joined; r.generation=command.generation; r.remote_count=1; r.remotes[0]={2,0x4d,0x48,0,0,2};
        CHECK(adapter.deliver(r)==Status::ok); CHECK(adapter.udp_open()==1); CHECK(adapter.receive_request(context));
        CHECK(adapter.acknowledge_receive(context,100)); CHECK(adapter.resolve_peer(r.remotes[0],peer));
        input.valid=true; input.generation=1; input.source=peer.mac; input.source_port=10000; input.destination_port=10000;
        input.peers=2; input.macs[0]=adapter.config().mac; input.macs[1]=peer.mac;
        input.ipv4[0]={192,168,1,20}; input.ipv4[1]={192,168,1,30}; input.original_size=24;
        const std::uint8_t head[]={0x11,0x22,0x33,0x44,2,0x10,0x60,3}; std::copy(std::begin(head),std::end(head),input.original.begin());
        std::fill(input.original.begin()+14,input.original.begin()+20,0xff); input.original[22]=255; input.original[23]=255;
        std::unique_ptr<PeerRegistry> registry; CHECK(PeerRegistry::create({input.macs[0],input.ipv4[0],"Local"},registry)==Status::ok);
        MembershipGeneration g; CHECK(registry->begin_membership(g)==Status::ok); CHECK(registry->connect(g,{peer.mac,input.ipv4[1],"Remote"})==Status::ok);
        LobbyContext c; c.generation=g; c.source=peer.mac; LobbyBytes b;
        CHECK(translate_lobby_datagram(*registry,c,{input.original.data(),input.original_size},b).status==Status::ok);
        input.translated_size=b.size(); std::copy(b.begin(),b.end(),input.translated.begin());
    }
    InboundPush admit(bool evidence=true) { return adapter.admit_receive(context,peer,10000,false,input.translated.data(),input.translated_size,evidence?&input:nullptr,101); }
    int receive(FidelityReceipt& receipt, void* data, int cap, char* sender, unsigned short* port) {
        return adapter.deliver_receive(queue,data,cap,sender,port,stats,&receipt);
    }
};
void normal_and_format() {
    Fixture f; CHECK(f.admit()==InboundPush::ok); CHECK(f.fidelity.state.load()==FidelityState::candidate);
    // Identical later arrival has no authority to replace the candidate.
    CHECK(f.admit()==InboundPush::ok); CHECK(f.fidelity.input_copies==1);
    char data[64]{},sender[16]{}; unsigned short port=0; FidelityReceipt receipt;
    const int n=f.receive(receipt,data,64,sender,&port); CHECK(n==34 && receipt.observation==1);
    f.fidelity.observe(receipt,n,64,data,sender,&port,102); CHECK(f.fidelity.state.load()==FidelityState::complete);
    CHECK(compare_fidelity(f.fidelity.record));
    f.adapter.udp_close(); f.adapter.fidelity_tick(40000); CHECK(f.fidelity.state.load()==FidelityState::complete);
    std::array<std::uint8_t,kFidelityFileLimit+1> bytes{}; std::size_t size; FidelityRecord decoded;
    CHECK(encode_fidelity(f.fidelity.record,bytes.data(),kFidelityFileLimit,size)); CHECK(size==320+24+34+34);
    CHECK(decode_fidelity(bytes.data(),size,decoded)); CHECK(compare_fidelity(decoded));
    for (std::size_t i=0;i<size;++i) CHECK(!decode_fidelity(bytes.data(),i,decoded));
    CHECK(!decode_fidelity(bytes.data(),bytes.size(),decoded));
    for (std::size_t at : {0u,8u,12u,76u,84u,224u,248u,256u}) { bytes[at]^=1; CHECK(!decode_fidelity(bytes.data(),size,decoded)); bytes[at]^=1; }
    auto changed=f.fidelity.record; changed.actual[0]^=1; CHECK(!compare_fidelity(changed));
    changed=f.fidelity.record; changed.actual_sender[15]=1; CHECK(!compare_fidelity(changed));
    changed=f.fidelity.record; changed.actual_port=20001; CHECK(!compare_fidelity(changed));
    changed=f.fidelity.record; changed.delivered_ordinal++; CHECK(!compare_fidelity(changed));
    // A claimed receipt is per call, not the next call's matching payload.
    FidelityReceipt second; CHECK(f.receive(second,data,64,sender,&port)==0); CHECK(!second.observation);
}
void disabled_and_invalid() {
    Fixture f(false); CHECK(f.admit()==InboundPush::ok);
    char data[64]{},sender[16]{}; unsigned short port=0; FidelityReceipt receipt;
    CHECK(f.receive(receipt,data,64,sender,&port)==34); CHECK(!receipt.observation);
    CHECK(f.fidelity.input_copies==0 && f.fidelity.output_copies==0);
    Fixture active; CHECK(active.admit()==InboundPush::ok);
    CHECK(active.receive(receipt,nullptr,64,sender,&port)==0 && !receipt.observation);
    CHECK(active.receive(receipt,data,0,sender,&port)==0 && !receipt.observation);
    CHECK(active.receive(receipt,data,-1,sender,&port)==0 && !receipt.observation);
    CHECK(active.receive(receipt,data,64,nullptr,&port)==0 && !receipt.observation);
    CHECK(active.receive(receipt,data,64,sender,nullptr)==0 && !receipt.observation);
    CHECK(active.queue.stats().depth==1 && active.fidelity.output_copies==0);
    const auto n=active.receive(receipt,data,10,sender,&port); CHECK(n==10);
    active.fidelity.observe(receipt,n,10,data,sender,&port,102);
    CHECK(compare_fidelity(active.fidelity.record,false) && !compare_fidelity(active.fidelity.record));
    CHECK(active.stats.snapshot().truncated==1 && active.stats.snapshot().delivered==1);
}
void invalidation() {
    for(int scenario=0;scenario<5;++scenario) {
        Fixture f; CHECK(f.admit()==InboundPush::ok);
        if(scenario==0) { CHECK(f.admit()==InboundPush::ok); CHECK(f.admit()==InboundPush::evicted_oldest_normal); }
        if(scenario==1) f.adapter.flush_receive();
        if(scenario==2) f.adapter.udp_close();
        if(scenario==3) f.adapter.match_end();
        if(scenario==4) f.adapter.fidelity_tick(30100);
        CHECK(f.fidelity.state.load()==FidelityState::inconclusive);
        (void)f.adapter.acknowledge_receive(f.context,40000); CHECK(f.fidelity.state.load()==FidelityState::inconclusive);
        char data[64]{},sender[16]{}; unsigned short port=0; FidelityReceipt r;
        (void)f.receive(r,data,64,sender,&port); CHECK(!r.observation);
        const auto ledger=f.adapter.receive_ledger(f.stats);
        CHECK(ledger.queue.pushed==ledger.queue.depth+ledger.queue.popped+ledger.queue.evicted_normal+ledger.queue.flushed);
    }
}
void actual_outputs_and_safety() {
    for(int scenario=0;scenario<9;++scenario) {
        Fixture f; CHECK(f.admit()==InboundPush::ok); char data[64]{},sender[16]{}; unsigned short port=0; FidelityReceipt r;
        const auto n=f.receive(r,data,64,sender,&port);
        if(scenario==0) { data[0]=99; sender[0]='z'; port=12345; }
        if(scenario==1) f.adapter.udp_close(); // Completion keeps delivery context, not a fresh resample.
        if(scenario==2) { f.adapter.fidelity_tick(40000); CHECK(f.fidelity.state.load()==FidelityState::claimed); }
        const char* alias=scenario==3?data:sender;
        f.fidelity.observe(r,scenario==4?0:n,scenario==5?-1:64,scenario==6?nullptr:data,alias,scenario==7?nullptr:&port,scenario==8?30100:102);
        if(scenario>=3) { CHECK(f.fidelity.state.load()==FidelityState::inconclusive && f.fidelity.output_copies==0); }
        else {
            CHECK(f.fidelity.state.load()==FidelityState::complete);
            if(scenario==0) CHECK(f.fidelity.record.actual[0]==99 && f.fidelity.record.actual_sender[0]=='z' && f.fidelity.record.actual_port==12345 && !compare_fidelity(f.fidelity.record));
            else CHECK(compare_fidelity(f.fidelity.record));
        }
    }
}
void competing_receivers() {
    for(int i=0;i<50;++i) {
        Fixture f; CHECK(f.admit()==InboundPush::ok); CHECK(f.admit()==InboundPush::ok);
        std::atomic<unsigned> claims{0};
        auto receive=[&] { char data[64],sender[16]; unsigned short port; FidelityReceipt r;
            const auto n=f.receive(r,data,64,sender,&port); if(r.observation) { claims++; f.fidelity.observe(r,n,64,data,sender,&port,102); } };
        std::thread a(receive),b(receive); a.join(); b.join(); CHECK(claims==1 && f.fidelity.output_copies==1);
        CHECK(compare_fidelity(f.fidelity.record)); CHECK(f.stats.snapshot().delivered==2);
    }
}
void boundary_and_publication() {
    Fixture f; CHECK(f.admit()==InboundPush::ok); char data[64]{},sender[16]{}; unsigned short port=0; FidelityReceipt receipt;
    const auto n=f.receive(receipt,data,64,sender,&port);
    // Competing close, timeout, hook publication and an acquiring reader cannot recycle storage.
    std::atomic<bool> start{false}, writer_ok{false};
    std::thread closer([&] { while(!start.load()) std::this_thread::yield(); f.adapter.udp_close(); f.adapter.fidelity_tick(40000); });
    std::thread writer([&] { while(!start.load()) std::this_thread::yield();
        for(unsigned i=0;i<1000000;++i) if(f.fidelity.state.load(std::memory_order_acquire)==FidelityState::complete) { writer_ok=compare_fidelity(f.fidelity.record); return; }
    });
    start=true; f.fidelity.observe(receipt,n,64,data,sender,&port,102); closer.join(); writer.join(); CHECK(writer_ok);
    auto record=f.fidelity.record; record.popped=std::numeric_limits<std::uint64_t>::max(); record.delivered_ordinal=0; CHECK(!compare_fidelity(record));
    record=f.fidelity.record; record.input.original_size=8193;
    std::array<std::uint8_t,kFidelityFileLimit> bytes{}; std::size_t size=123;
    CHECK(!encode_fidelity(record,bytes.data(),bytes.size(),size) && size==0);
    record=f.fidelity.record; CHECK(!encode_fidelity(record,bytes.data(),12,size));
    // A direct standalone fixture pop bypassing production authority cannot be misattributed.
    Fixture bypass; CHECK(bypass.admit()==InboundPush::ok); InboundLobbyEntry entry; CHECK(bypass.queue.pop(entry));
    CHECK(bypass.admit()==InboundPush::ok); CHECK(bypass.receive(receipt,data,64,sender,&port)==34);
    CHECK(!receipt.observation && bypass.fidelity.state.load()==FidelityState::inconclusive);
    // Readback of overlapping port/sender storage is refused without reading it.
    ReceiveFidelity overlap; overlap.state=FidelityState::claimed; overlap.record.observation=1;
    overlap.observe({1,200},1,64,data,sender,reinterpret_cast<const unsigned short*>(sender+1),102);
    CHECK(overlap.state.load()==FidelityState::inconclusive && overlap.output_copies==0);
}
void stale_generation_and_alignment() {
    Fixture stale; CHECK(stale.admit()==InboundPush::ok); InboundLobbyEntry entry;
    CHECK(stale.queue.pop(entry)); ++entry.source.generation;
    CHECK(stale.queue.push(entry.source,entry.port,false,entry.bytes.data(),entry.size,entry.context)==InboundPush::ok);
    char data[64]{},sender[16]{}; unsigned short port=0; FidelityReceipt receipt;
    CHECK(stale.receive(receipt,data,64,sender,&port)==0 && !receipt.observation);
    CHECK(stale.fidelity.state.load()==FidelityState::inconclusive && stale.stats.snapshot().stale==1);
    Fixture replaced; CHECK(replaced.admit()==InboundPush::ok); replaced.adapter.match_end();
    replaced.adapter.set_player_group(24000); replaced.adapter.set_match_online(true);
    replaced.adapter.set_match_proc(kProcStart); Command command;
    CHECK(replaced.adapter.take_command(command) && command.kind==CommandKind::leave);
    BackendResult ended; ended.kind=ResultKind::closed; ended.generation=command.generation;
    CHECK(replaced.adapter.deliver(ended)==Status::ok);
    CHECK(replaced.adapter.take_command(command) && command.kind==CommandKind::join);
    BackendResult joined; joined.kind=ResultKind::joined; joined.generation=command.generation; joined.remote_count=1; joined.remotes[0]=replaced.peer.mac;
    CHECK(replaced.adapter.deliver(joined)==Status::ok); ReceiveContext context;
    CHECK(replaced.adapter.receive_request(context)); CHECK(replaced.adapter.acknowledge_receive(context,200));
    CHECK(replaced.fidelity.state.load()==FidelityState::inconclusive);
    // Deadline addition must not wrap or change ordinary receive activation.
    Fixture overflow(false); ReceiveFidelity capture;
    overflow.adapter.configure_receive(overflow.queue,&capture); CHECK(overflow.adapter.receive_request(context));
    CHECK(overflow.adapter.acknowledge_receive(context,std::numeric_limits<std::uint64_t>::max()));
    CHECK(capture.state.load()==FidelityState::inconclusive && overflow.adapter.receive_ready(context));
    // The observer itself adds no typed unaligned port access. This does not invoke the
    // original Adapter's typed store, whose valid ABI still requires an aligned port pointer.
    ReceiveFidelity unaligned; unaligned.state=FidelityState::claimed;
    alignas(unsigned short) unsigned char raw_port[4]{}; std::memcpy(raw_port+1,&port,2);
    unaligned.observe({1,200},1,64,data,sender,reinterpret_cast<const unsigned short*>(raw_port+1),102);
    CHECK(unaligned.state.load()==FidelityState::complete && unaligned.output_copies==1);
}
const char* fixture_directory=nullptr;
void semantic_metadata() {
    Fixture control; CHECK(control.admit()==InboundPush::ok);
    char data[64]{},sender[16]{}; unsigned short port=0; FidelityReceipt receipt;
    const auto n=control.receive(receipt,data,64,sender,&port);
    control.fidelity.observe(receipt,n,64,data,sender,&port,102);
    const auto valid=control.fidelity.record;
    auto check=[&](const char* name,const FidelityRecord& record,bool expected) {
        std::array<std::uint8_t,kFidelityFileLimit> bytes{}; std::size_t size=0; FidelityRecord decoded;
        CHECK(encode_fidelity(record,bytes.data(),bytes.size(),size));
        CHECK(decode_fidelity(bytes.data(),size,decoded)); // Includes checksum and structural validation.
        CHECK(compare_fidelity(decoded)==expected);
        if(fixture_directory) {
            const auto path=std::string(fixture_directory)+"/"+(expected?"accept-":"reject-")+name+".bin";
            FILE* file=std::fopen(path.c_str(),"wb"); CHECK(file);
            if(file) { CHECK(std::fwrite(bytes.data(),1,size,file)==size); CHECK(std::fclose(file)==0); }
        }
    };
    check("full-two",valid,true);
    auto three=valid; three.input.peers=3; three.input.macs[2]={2,0x4d,0x48,0,0,3}; three.input.ipv4[2]={192,168,1,31};
    check("full-three",three,true);
    auto four=three; four.input.peers=4; four.input.macs[3]={2,0x4d,0x48,0,0,4}; four.input.ipv4[3]={192,168,1,32};
    check("full-four",four,true);
    auto r=three; r.input.macs[2]=r.input.macs[1]; r.input.ipv4[2]=r.input.ipv4[1]; check("duplicate-remote-cardinality",r,false);
    r=three; r.input.macs[2]=r.input.macs[1]; check("same-mac-different-ip",r,false);
    r=three; r.input.ipv4[2]=r.input.ipv4[1]; check("different-mac-same-ip",r,false);
    r=three; r.input.macs[2]=r.input.macs[0]; r.input.ipv4[2]=r.input.ipv4[0]; check("duplicate-local",r,false);
    r=three; r.input.ipv4[2]=r.input.ipv4[0]; check("remote-local-ip",r,false);
    r=three; r.input.macs[2]=r.input.macs[1]; r.input.macs[2][0]=4; check("last-five-mac-collision",r,false);
    r=four; r.input.macs[3]=r.input.macs[2]; r.input.ipv4[3]=r.input.ipv4[2]; check("four-slots-three-identities",r,false);
    r=three; r.input.macs[2]={}; check("invalid-identity",r,false);
    const auto max=std::numeric_limits<std::uint64_t>::max();
    r=valid; r.evicted=r.delivered_evicted=max; check("eviction-maximum",r,false);
    r=valid; r.flushed=r.delivered_flushed=max; check("flush-maximum",r,false);
    r=valid; r.popped=max; r.delivered_ordinal=0; check("pop-maximum",r,false);
    r=valid; r.evicted=r.delivered_evicted=max-1; check("eviction-below-maximum",r,true);
    r=valid; r.flushed=r.delivered_flushed=max-1; check("flush-below-maximum",r,true);
    r=valid; r.popped=max-1; r.delivered_ordinal=max; check("pop-below-maximum",r,true);
}
void suite() { semantic_metadata(); stale_generation_and_alignment(); boundary_and_publication(); normal_and_format(); disabled_and_invalid(); invalidation(); actual_outputs_and_safety(); competing_receivers(); }
}
int main(int argc,char** argv) {
    if(argc==3 && std::string(argv[1])=="--fixtures") fixture_directory=argv[2];
    else if(argc!=1) return 2;
    return test::run("native_receive_fidelity",suite);
}
