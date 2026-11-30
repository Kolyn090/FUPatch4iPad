// Stage 4B.6.1 isolated actual-socket test of the complete active hall diagnostic:
// real ControlSocket TCP to an in-process fake PRO listener on 127.0.0.1 (ephemeral port), real
// PdpBridge UDP sockets on 127.0.0.2:10000/20001, and a scripted remote PSP endpoint on
// 127.0.0.1:10000 that answers the announcement with a SYNTHETIC 0x6202 fixture. Never contacts
// PPSSPP, MHFU or a real PRO server. Exits 77 (skip) when loopback binding is unavailable.
#include "pro_probe.hpp"
#include "hall_probe_fixture.hpp"
#include "loopback_control_fixture.hpp"
#include <iostream>
#include <sstream>

using namespace mhnet;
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
class PspEndpoint {
public:
    PspEndpoint() {
        fd_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (fd_ < 0) throw Skip{errno};
        const auto a = address({127, 0, 0, 1}, 10000);
        if (::bind(fd_, reinterpret_cast<const sockaddr*>(&a), sizeof(a)) != 0) { const int e = errno; ::close(fd_); fd_ = -1; throw Skip{e}; }
        const int f = ::fcntl(fd_, F_GETFL, 0); CHECK(f >= 0 && ::fcntl(fd_, F_SETFL, f | O_NONBLOCK) == 0);
    }
    ~PspEndpoint() { if (fd_ >= 0) CHECK(::close(fd_) == 0); }
    int fd() const { return fd_; }
    void step() {
        std::uint8_t buffer[2048];
        for (;;) {
            sockaddr_in from{}; socklen_t size = sizeof(from);
            const auto n = ::recvfrom(fd_, buffer, sizeof(buffer), 0, reinterpret_cast<sockaddr*>(&from), &size);
            if (n < 0) { CHECK(errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR); return; }
            const TransportBytes bytes(buffer, buffer + n); received.push_back(bytes);
            CHECK(ntohs(from.sin_port) == 10000 && std::memcmp(&from.sin_addr, "\x7f\x00\x00\x02", 4) == 0);
            if (hall_test::key_of(bytes) == 0x6201 && !replied) {
                const auto reply = hall_test::synthetic_reply({2, 0x4d, 0x48, 0, 0, 1}, 0); replied = true;
                CHECK(::sendto(fd_, reply.data(), reply.size(), 0, reinterpret_cast<const sockaddr*>(&from), size) == static_cast<ssize_t>(reply.size()));
            }
        }
    }
    std::vector<TransportBytes> received; bool replied{};
private:
    int fd_{-1};
};
// Minimal scripted PRO peer over the real TCP fixture (independent byte construction).
class ProScript {
public:
    explicit ProScript(test::LoopbackControlFixture& f) : f_(f) {}
    void step() {
        const auto& h = f_.history;
        while (cursor_ < h.size()) {
            if (!logged_) { if (h.size() < 144) return; logged_ = true; cursor_ = 144; continue; }
            const auto op = h[cursor_];
            if (op == 4) { f_.queue(test::scan_bytes()); f_.queue({5}); cursor_ += 1; ++scans; }
            else if (op == 2) {
                if (h.size() < cursor_ + 9) return;
                auto peer = test::peer_bytes(); peer[135] = 127; peer[136] = 0; peer[137] = 0; peer[138] = 1;
                f_.queue(peer); f_.queue(test::bssid_bytes()); cursor_ += 9; ++joins;
            } else if (op == 3) { cursor_ += 1; ++leaves; }
            else if (op == 0) cursor_ += 1;
            else { protocol_error = true; cursor_ = h.size(); }
        }
    }
    unsigned scans{}, joins{}, leaves{}; bool protocol_error{};
private:
    test::LoopbackControlFixture& f_; std::size_t cursor_{}; bool logged_{};
};
class Runtime final : public probe::Runtime {
public:
    Runtime(test::LoopbackControlFixture& f, ProScript& pro, PspEndpoint& psp) : f_(f), pro_(pro), psp_(psp), began_(ControlSocket::monotonic_ms()) {}
    TransportTime now() noexcept override { return ControlSocket::monotonic_ms(); }
    bool cancelled() noexcept override { return now() - began_ > 15000; } // Safety bound only.
    Status wait(ControlSocketView view, unsigned maximum_ms) noexcept override {
        f_.tick(); pro_.step(); f_.tick(); psp_.step();
        pollfd p[2]{{view.token.descriptor, static_cast<short>((view.want_read ? POLLIN : 0) | (view.want_write ? POLLOUT : 0)), 0}, {psp_.fd(), POLLIN, 0}};
        ::poll(p, 2, view.needs_step ? 0 : static_cast<int>(std::min(maximum_ms, 5U)));
        return Status::ok;
    }
private:
    test::LoopbackControlFixture& f_; ProScript& pro_; PspEndpoint& psp_; TransportTime began_;
};
void run() {
    test::FixtureCounters counts;
    std::optional<test::LoopbackControlFixture> listener;
    try { listener.emplace(counts); } catch (const test::LoopbackDenied&) { throw Skip{EPERM}; }
    PspEndpoint psp; ProScript pro(*listener); Runtime runtime(*listener, pro, psp);
    probe::Options o; o.execute = true; o.server.port = listener->port(); o.source_ip = Ipv4Address{127, 0, 0, 2};
    o.require_existing_group = true; o.expect_peer_mac = MacAddress{2, 0x4d, 0x48, 0, 0, 2}; o.expect_peer_ip = Ipv4Address{127, 0, 0, 1};
    o.observe_ms = 100; o.timeout_ms = 2000; o.pdp_port_offset = 0;
    o.hall_announce = o.experimental_hall = o.allow_hall_transmission = o.accept_unverified_hunter_fields = true;
    o.product = std::string("ULUS10391"); o.response_ms = 1000; o.overall_ms = 10000;
    std::ostringstream out;
    const auto result = probe::run(o, runtime, posix_control_socket_syscalls(), out);
    for (int n = 0; n < 20; ++n) { listener->tick(); pro.step(); psp.step(); ::usleep(2000); }
    const auto& c = result.cycles[0]; const auto& h = c.hall;
    if (result.exit_code == 77 || (h.sockets.last_error && restricted(h.sockets.last_error) && !h.bridge_opened)) throw Skip{h.sockets.last_error};
    if (result.exit_code != 0) std::cerr << out.str();
    CHECK(result.exit_code == 0 && h.verdict == probe::HallVerdict::accepted_response && h.response_verified);
    CHECK(h.announce_sent == 1 && h.departure_sent == 1 && h.sockets.opened == 2 && h.sockets.confirmed_closes == 2 && h.sockets.live == 0);
    CHECK(psp.received.size() == 2 && psp.received[0] == hall_test::expected_announcement() && psp.received[1] == hall_test::expected_departure());
    CHECK(pro.scans == 1 && pro.joins == 1 && pro.leaves == 1 && !pro.protocol_error && c.cleanup_complete);
    CHECK(result.final_owner.opened == result.final_owner.confirmed_closes);
    std::cout << "hall loopback: announce " << h.announce_sent << " / departure " << h.departure_sent << " datagrams, 0x6202 latency "
              << h.response_latency_ms << " ms, UDP " << h.sockets.opened << " opened / " << h.sockets.confirmed_closes << " confirmed closes\n";
}
} // namespace
int main() {
    try { return test::run("mhnet.hall_probe_loopback (actual TCP/UDP sockets, synthetic peer)", run); }
    catch (const Skip& s) { std::cout << "SKIP: loopback bind unavailable errno=" << s.error << '\n'; return 77; }
}
