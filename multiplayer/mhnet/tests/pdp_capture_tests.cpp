#include "pdp_capture_fixture.hpp"
#include "mhnet/lobby_codec.hpp"
#include <sstream>
using namespace mhnet;
namespace {
void layout() {
    auto p=test::capture_payload();
    auto r=inspect_lobby_datagram_layout(LobbyDirection::psp_to_native,{p.data(),p.size()});
    CHECK(r.status==Status::ok && r.records==1 && r.offset==p.size());
    TransportBytes native(34,0); native[4]=2; native[5]=0x10; native[6]=0x60; native[7]=1; native[32]=native[33]=255;
    CHECK(inspect_lobby_datagram_layout(LobbyDirection::native_to_psp,{native.data(),native.size()}).status==Status::ok);
    CHECK(inspect_lobby_datagram_layout(static_cast<LobbyDirection>(255),{p.data(),p.size()}).status==Status::invalid_argument);
    auto body=p; body[4]=1; body[6]=0x65; body[7]=7; body[9]=10; body.resize(34,0);
    CHECK(inspect_lobby_datagram_layout(LobbyDirection::psp_to_native,{body.data(),body.size()}).status==Status::ok); // Layout only, not identity validation.
    CHECK(inspect_lobby_datagram_layout(LobbyDirection::psp_to_native,{body.data(),body.size()-1}).status==Status::truncated);
    auto two=p; two.insert(two.end(),p.begin()+4,p.end());
    CHECK(inspect_lobby_datagram_layout(LobbyDirection::psp_to_native,{two.data(),two.size()}).records==2);
    CHECK(inspect_lobby_datagram_layout(LobbyDirection::psp_to_native,{p.data(),p.size()-1}).status==Status::truncated);
    p[7]=0xfe; CHECK(inspect_lobby_datagram_layout(LobbyDirection::psp_to_native,{p.data(),p.size()}).status==Status::unsupported_schema);
    p=test::capture_payload(); p[8]=4;
    CHECK(inspect_lobby_datagram_layout(LobbyDirection::psp_to_native,{p.data(),p.size()}).status==Status::too_large);
    p=test::capture_payload(); p.back()=0;
    CHECK(inspect_lobby_datagram_layout(LobbyDirection::psp_to_native,{p.data(),p.size()}).status==Status::malformed_record);
    CHECK(inspect_lobby_datagram_layout(LobbyDirection::psp_to_native,{nullptr,24}).status==Status::invalid_argument);
}
void receive_and_boundaries() {
    test::CaptureCalls io; std::ostringstream out; probe::PdpCapture owner(io,out,{8,1024,500}); auto s=test::capture_session(); auto c=test::capture_control();
    CHECK(owner.start({{127,0,0,2},10000},1000)==Status::ok && io.binds==1);
    io.packets.push_back({test::capture_payload()}); auto provisional=s; provisional.health.backend_joined=false;
    CHECK(owner.step(provisional,c,1010)==Status::ok && owner.view().accepted==0 && owner.view().packets==1);
    io.packets.push_back({test::capture_payload()});
    CHECK(owner.step(s,c,1020)==Status::ok && owner.view().accepted==0); // Queued across join is conservatively rejected.
    io.packets.push_back({test::capture_payload()}); io.packets.push_back({{1,2,3}});
    CHECK(owner.step(s,c,1030)==Status::ok && owner.view().accepted==2 && owner.view().packets==4);
    CHECK(out.str().find("raw_hex=0000000102106001")!=std::string::npos && out.str().find("inspection=ok")!=std::string::npos);
    CHECK(out.str().find("inspection=truncated")!=std::string::npos && out.str().find("datagram_length=3")!=std::string::npos);
    CHECK(out.str().find("source=127.0.0.1:10000 logical_source=10000")!=std::string::npos);
    CHECK(owner.close("test")==Status::ok && io.opened==1 && io.closes==1 && !io.live && !io.duplicates);
}
void rejection_and_limits() {
    for(unsigned mode=0;mode<9;++mode) {
        test::CaptureCalls io; std::ostringstream out; probe::PdpCaptureOptions options{4,65536,500}; if(mode==5) options.bytes=2; if(mode==6) options.packets=1;
        probe::PdpCapture owner(io,out,options); auto s=test::capture_session(); auto c=test::capture_control();
        CHECK(owner.start({{127,0,0,2},10000},1000)==Status::ok);
        CHECK(owner.step(s,c,1000)==Status::ok); // Establish empty boundary.
        test::CapturePacket packet{test::capture_payload()};
        if(mode==0) packet.source.ipv4[3]=3;
        if(mode==1) { auto old=s.roster.peers[0]; old.membership=PeerMembership::retiring; s.roster.retiring.push_back(old); s.roster.peers.clear(); owner.step(s,c,1001); }
        if(mode==2) packet.truncated=true;
        if(mode==3) packet.data.resize(8193,0x41);
        if(mode==4) packet.source_valid=false;
        if(mode==7) { s.roster.peers[0].generation=2; owner.step(s,c,1001); }
        if(mode==8) { s.roster.peers[0].local=true; owner.step(s,c,1001); }
        io.packets.push_back(packet); CHECK(owner.step(s,c,1010)==Status::ok);
        CHECK(owner.view().accepted==(mode==6?1U:0U));
        if(mode==1) CHECK(out.str().find("resolution=retiring_identity")!=std::string::npos);
        if(mode==2) CHECK(out.str().find("datagram_length=unknown")!=std::string::npos && owner.view().incomplete==1);
        if(mode==3) CHECK(owner.view().oversized==1 && out.str().find("raw_complete=1")!=std::string::npos);
        if(mode==5) CHECK(owner.view().bytes==2 && owner.view().incomplete==1 && owner.view().finished);
        if(mode==6) CHECK(owner.view().packets==1 && owner.view().finished);
        CHECK(owner.close("test")==Status::ok && io.closes==1 && !io.live && !io.duplicates);
    }
}
void invalidation_and_errors() {
    for(unsigned mode=0;mode<9;++mode) {
        test::CaptureCalls io; std::ostringstream out; probe::PdpCapture owner(io,out,{4,1000,100}); auto s=test::capture_session(); auto c=test::capture_control();
        if(mode==0) io.bind_error=EADDRINUSE;
        if(mode==1) io.configure_error=EACCES;
        if(mode==2) io.effective=TransportEndpoint{{0,0,0,0},10000};
        const auto start=owner.start({{127,0,0,2},10000},1000);
        if(mode<3) { CHECK(start==Status::transport_failure && io.closes==1 && !io.live); continue; }
        CHECK(start==Status::ok && owner.step(s,c,1000)==Status::ok);
        if(mode==3) { c.phase=ControlSocketPhase::closed; CHECK(owner.step(s,c,1010)==Status::stale_generation); }
        if(mode==4) { ++s.health.generation; CHECK(owner.step(s,c,1010)==Status::stale_generation); }
        if(mode==5) { ++c.token.incarnation; CHECK(owner.step(s,c,1010)==Status::stale_generation); }
        if(mode==6) { io.read_error=EIO; CHECK(owner.step(s,c,1010)==Status::transport_failure && owner.view().error==EIO); }
        if(mode==7) CHECK(owner.step(s,c,1100)==Status::ok && owner.view().finished);
        if(mode==8) { io.close_error=EINTR; CHECK(owner.close("uncertain")==Status::transport_failure && owner.view().closure_uncertain); }
        owner.close("again"); CHECK(io.opened==1 && io.closes==1 && !io.live && !io.duplicates);
    }
    test::CaptureCalls io; std::ostringstream out; probe::PdpCapture owner(io,out,{});
    CHECK(owner.start({{127,0,0,1},10000},0)==Status::invalid_argument && io.opened==0);
}
void suite() { layout(); receive_and_boundaries(); rejection_and_limits(); invalidation_and_errors(); }
}
int main() { return test::run("pdp_capture (scripted; receive-only)",suite); }
