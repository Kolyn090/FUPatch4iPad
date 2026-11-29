// Stage 4B.6 actual-socket loopback test: the bridge owns real UDP sockets on 127.0.0.2:10000
// and :20001; an isolated fixture plays the remote PSP endpoint on 127.0.0.1. Synthetic bytes
// only; never sent to a game. Exits 77 (skip) when loopback binding is unavailable.
#include "pdp_bridge_fixture.hpp"

#include <cerrno>
#include <cstring>
#include <iostream>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace mhnet;
using namespace bridge_test;
namespace {
struct Skip { int error{}; };
bool restricted(int e) { return e == EPERM || e == EACCES || e == EADDRNOTAVAIL || e == EADDRINUSE; }
sockaddr_in address(Ipv4Address ip, std::uint16_t port) {
    sockaddr_in a{};
#ifdef __APPLE__
    a.sin_len = sizeof(a);
#endif
    a.sin_family = AF_INET; a.sin_port = htons(port); std::memcpy(&a.sin_addr, ip.data(), 4); return a;
}
struct Fixture {
    int fd{-1};
    Fixture(Ipv4Address ip, std::uint16_t port) {
        fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd < 0) throw Skip{errno};
        const auto a = address(ip, port);
        if (::bind(fd, reinterpret_cast<const sockaddr*>(&a), sizeof(a)) != 0) { const int e = errno; ::close(fd); fd = -1; throw Skip{e}; }
    }
    ~Fixture() { if (fd >= 0) CHECK(::close(fd) == 0); }
    void send(Ipv4Address ip, std::uint16_t port, const TransportBytes& b) const {
        const auto a = address(ip, port);
        CHECK(::sendto(fd, b.data(), b.size(), 0, reinterpret_cast<const sockaddr*>(&a), sizeof(a)) == static_cast<ssize_t>(b.size()));
    }
    bool receive(TransportBytes& out, int wait_ms = 500) const {
        pollfd p{fd, POLLIN, 0}; if (::poll(&p, 1, wait_ms) <= 0) return false;
        out.assign(9000, 0); const auto n = ::recv(fd, out.data(), out.size(), 0); if (n < 0) return false;
        out.resize(static_cast<std::size_t>(n)); return true;
    }
};
// done() is evaluated once per iteration and may consume; the loop result is returned.
template<class Done> bool pump_until(PdpBridge& b, Done done) {
    for (int i = 0; i < 100; ++i) { CHECK(b.pump() == Status::ok); if (done()) return true; ::usleep(5000); }
    return false;
}
void run() {
    const PeerConfig local = peer(1, {127, 0, 0, 2});
    const PeerConfig remote = peer(2, {127, 0, 0, 1});
    PdpSocketIo io;
    std::unique_ptr<Session> session; CHECK(Session::create(configuration(local, true), io, session) == Status::ok);
    join(*session, {remote});
    PdpBridgeOptions options; options.experimental_hall = true;
    {
        PdpBridge bridge(*session, io, options);
        const auto opened = bridge.open();
        if (opened != Status::ok && restricted(io.stats().last_error)) throw Skip{io.stats().last_error};
        CHECK(opened == Status::ok && io.stats().live == 2 && io.bound(10000) && io.bound(20001));
        Fixture psp_lobby(remote.ipv4, 10000), psp_game(remote.ipv4, 20001);
        // PSP -> native: real UDP receive, translation, native-facing delivery.
        const auto psp = minidata(true, 2);
        psp_lobby.send(local.ipv4, 10000, psp);
        NativeLobbyDatagram out; Status got = Status::would_block;
        CHECK(pump_until(bridge, [&] { got = bridge.receive_lobby(out); return got != Status::would_block; }));
        CHECK(got == Status::ok && out.source == remote.mac && out.bytes == minidata(false, 2));
        // Gameplay port: independent endpoint, consumed and never translated or delivered.
        psp_game.send(local.ipv4, 20001, TransportBytes{6, 3, 0, 1, 0, 1});
        CHECK(pump_until(bridge, [&] { return bridge.stats().gameplay_dropped == 1; }));
        CHECK(bridge.receive_lobby(out) == Status::would_block);
        // Native -> PSP: translation and real UDP transmission from the owned 10000 socket.
        PdpBridgeSubmit submit; const auto native = message(false, 0x6402, 10, kBroadcastMac);
        CHECK(bridge.submit_lobby(kBroadcastMac, {native.data(), native.size()}, submit) == Status::ok && submit.operations.size() == 1);
        CHECK(bridge.pump() == Status::ok);
        TransportBytes received; CHECK(psp_lobby.receive(received));
        CHECK(received == message(true, 0x6402, 10, kBroadcastMac));
        std::vector<PdpBridgeSend> sends; CHECK(bridge.drain_sends(sends) == Status::ok && sends.size() == 1 && sends[0].status == Status::ok);
        // Unsupported inbound data is consumed without raw delivery.
        psp_lobby.send(local.ipv4, 10000, message(true, 0x6402, 3, kBroadcastMac, 12));
        CHECK(pump_until(bridge, [&] { got = bridge.receive_lobby(out); return got != Status::would_block; }));
        CHECK(got != Status::ok);
        CHECK(bridge.close() == Status::ok);
    }
    const auto stats = io.stats();
    CHECK(stats.live == 0 && stats.opened == 2 && stats.close_calls == 2 && stats.confirmed_closes == 2);
    std::cout << "PDP bridge loopback descriptors: " << stats.opened << " opened / " << stats.confirmed_closes << " confirmed closes\n";
}
} // namespace
int main() {
    try { return test::run("mhnet.pdp_bridge_loopback (actual UDP sockets)", run); }
    catch (const Skip& s) { std::cout << "SKIP: loopback UDP bind unavailable errno=" << s.error << '\n'; return 77; }
}
