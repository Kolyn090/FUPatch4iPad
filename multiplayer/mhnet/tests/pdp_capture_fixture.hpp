#pragma once
#include "pdp_capture.hpp"
#include "test_support.hpp"
#include <algorithm>
#include <cerrno>
#include <deque>
#include <functional>
namespace test {
struct CapturePacket { mhnet::TransportBytes data{}; mhnet::TransportEndpoint source{{127,0,0,1},10000}; bool truncated{}, source_valid{true}; };
class CaptureCalls final : public mhnet::probe::PdpCaptureSyscalls {
public:
    unsigned opened{}, closes{}, live{}, duplicates{}, binds{}, receives{}; int bind_error{}, read_error{}, close_error{}, configure_error{};
    std::optional<mhnet::TransportEndpoint> effective{}; mhnet::TransportEndpoint bound{};
    std::deque<CapturePacket> packets; std::function<void()> before_receive{}, on_bind{};
    mhnet::SocketCall open() noexcept override { ++opened; ++live; return {66,0}; }
    mhnet::SocketCall configure(int) noexcept override { return configure_error?mhnet::SocketCall{-1,configure_error}:mhnet::SocketCall{0,0}; }
    mhnet::SocketCall bind(int,mhnet::TransportEndpoint endpoint) noexcept override { ++binds; bound=endpoint; if(on_bind) on_bind(); return bind_error?mhnet::SocketCall{-1,bind_error}:mhnet::SocketCall{0,0}; }
    mhnet::SocketCall local(int,mhnet::TransportEndpoint& out) noexcept override { out=effective.value_or(bound); return {0,0}; }
    mhnet::probe::PdpRead receive(int,std::uint8_t* data,std::size_t capacity) noexcept override {
        ++receives; if(before_receive) before_receive();
        if(read_error) return {{-1,read_error},{},false,false};
        if(packets.empty()) return {{-1,EAGAIN},{},false,false};
        const auto& p=packets.front(); const auto size=std::min(capacity,p.data.size()); std::copy_n(p.data.data(),size,data);
        mhnet::probe::PdpRead out{{static_cast<std::int64_t>(size),0},p.source,p.source_valid,p.truncated||size<p.data.size()}; packets.pop_front(); return out;
    }
    mhnet::SocketCall close(int) noexcept override { ++closes; if(live) --live; else ++duplicates; return close_error?mhnet::SocketCall{-1,close_error}:mhnet::SocketCall{0,0}; }
};
inline mhnet::SessionSnapshot capture_session() {
    mhnet::SessionSnapshot s; s.health.backend_joined=true; s.health.connection=1; s.health.generation=1;
    s.control.connection=1; s.control.phase=mhnet::ProControlPhase::backend_joined; s.control.membership_generation=1;
    s.roster.generation=1; s.roster.membership_active=true;
    mhnet::PeerEntry remote; remote.peer={{2,0x4d,0x48,0,0,2},{127,0,0,1},"Remote"}; remote.membership=mhnet::PeerMembership::active; remote.generation=1;
    s.roster.peers.push_back(remote); return s;
}
inline mhnet::ControlSocketView capture_control() {
    mhnet::ControlSocketView v; v.phase=mhnet::ControlSocketPhase::connected; v.connection=1; v.token.incarnation=1; return v;
}
inline mhnet::TransportBytes capture_payload() {
    // Independent BE32 sequence + 20-byte PSP lobby header, supported empty-body 0x6001.
    return {0,0,0,1, 2,0x10,0x60,1,0,0, 0,0,0,0, 2,0x4d,0x48,0,0,2, 0,0, 0xff,0xff};
}
}
