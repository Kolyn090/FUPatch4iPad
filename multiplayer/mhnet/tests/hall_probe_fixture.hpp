#pragma once
// Stage 4B.6.1 SYNTHETIC FIXTURES: independently constructed PSP-format lobby datagrams for the
// scripted peer. Not captured traffic; the reply/presence bytes are invented test data.
#include "mhnet/identity.hpp"
#include "mhnet/pdp_socket.hpp"
#include "test_support.hpp"
#include <algorithm>
#include <cstring>
#include <deque>
#include <functional>
#include <map>

namespace hall_test {
using mhnet::TransportBytes;
inline void be16(TransportBytes& b, std::size_t at, unsigned v) { b[at] = static_cast<std::uint8_t>(v >> 8); b[at + 1] = static_cast<std::uint8_t>(v); }
// PSP record: BE32 prefix + 20-byte header (family, kind, key, body, transaction, status, dest6, repeat, 0, FF FF).
inline TransportBytes psp(unsigned prefix, unsigned key, unsigned body, unsigned txn, unsigned status, const mhnet::MacAddress& dest, unsigned repeat, std::uint8_t family = 2) {
    TransportBytes b(24 + body, 0);
    b[0] = static_cast<std::uint8_t>(prefix >> 24); b[1] = static_cast<std::uint8_t>(prefix >> 16); b[2] = static_cast<std::uint8_t>(prefix >> 8); b[3] = static_cast<std::uint8_t>(prefix);
    b[4] = family; b[5] = 0x10; be16(b, 6, key); be16(b, 8, body); be16(b, 10, txn); be16(b, 12, status);
    std::copy(dest.begin(), dest.end(), b.begin() + 14); b[20] = static_cast<std::uint8_t>(repeat); b[22] = 0xff; b[23] = 0xff; return b;
}
inline void participant(TransportBytes& b, const char* name, std::uint8_t lobby_status) {
    be16(b, 24, 18); for (std::size_t n = 0; name[n]; ++n) b[26 + 2 * n] = static_cast<std::uint8_t>(name[n]);
    be16(b, 44, 0xA0); b[46 + 0x9F] = lobby_status;
}
// Expected on-wire PSP announcement for local MAC 02:4d:48:00:00:01 and name "MHNet".
inline TransportBytes expected_announcement() {
    auto b = psp(1, 0x6201, 182, 1, 0, mhnet::kBroadcastMac, 2); participant(b, "MHNet", 1);
    b[46 + 0x71] = 0x00; b[46 + 0x72] = 0x00; b[46 + 0x73] = 0x01; return b;
}
inline TransportBytes expected_departure() { return psp(0, 0x6205, 0, 2, 0, mhnet::kBroadcastMac, 0); }
// SYNTHETIC 0x6202 reply from the scripted peer (status 0 accepted or 0x8072 hall full).
inline TransportBytes synthetic_reply(const mhnet::MacAddress& to, unsigned status) {
    auto b = psp(0x100, 0x6202, 182, 0x42, status, to, 2); participant(b, "Peer", 2); return b;
}
inline TransportBytes synthetic_minidata() { auto b = psp(0x200, 0x6101, 162, 0x43, 0, mhnet::kBroadcastMac, 5); be16(b, 24, 0xA0); b[26 + 0x9F] = 2; return b; }
inline TransportBytes synthetic_presence() { return psp(0x300, 0x6003, 0, 0x44, 0, mhnet::kBroadcastMac, 2); }
// Stage 4B.6.3A expected PSP datagrams (independent construction) and SYNTHETIC peer messages.
inline unsigned prefix_of(const TransportBytes& b) { return b.size() >= 4 ? (unsigned{b[0]} << 24) | (unsigned{b[1]} << 16) | (unsigned{b[2]} << 8) | b[3] : 0U; }
inline unsigned txn_of(const TransportBytes& b) { return b.size() >= 12 ? static_cast<unsigned>((b[10] << 8) | b[11]) : 0U; }
inline TransportBytes expected_presence(unsigned prefix, unsigned txn) { return psp(prefix, 0x6003, 0, txn, 0, mhnet::kBroadcastMac, 2); }
// Local MAC 02:4d:48:00:00:01: save ID bytes 0..2 = 00 00 01.
inline TransportBytes expected_minidata(unsigned prefix, unsigned txn, const TransportBytes& hunter, std::uint8_t status) {
    auto b = psp(prefix, 0x6101, 162, txn, 0, mhnet::kBroadcastMac, 5); be16(b, 24, 0xA0);
    std::copy(hunter.begin(), hunter.end(), b.begin() + 26); b[26 + 0x73] = 0x01; b[26 + 0x9F] = status; return b;
}
inline TransportBytes expected_state_reply(unsigned txn, const mhnet::MacAddress& peer, const TransportBytes& pose) {
    auto b = psp(0, 0x6404, 50, txn, 0, peer, 0, 1);
    be16(b, 24, 18); const char name[] = "MHNet"; for (std::size_t n = 0; n < 5; ++n) b[26 + 2 * n] = static_cast<std::uint8_t>(name[n]);
    be16(b, 44, 28); b[46] = 15; std::copy(peer.begin(), peer.end(), b.begin() + 50); std::copy(pose.begin(), pose.end(), b.begin() + 58); return b;
}
// Expected PSP 0x6402 type-10 movement (broadcast, prefix 0, repeat 0) for name "MHNet".
inline TransportBytes expected_movement(unsigned txn, float x, float z, std::uint16_t heading, std::uint8_t motion) {
    auto b = psp(0, 0x6402, 50, txn, 0, mhnet::kBroadcastMac, 0, 1);
    be16(b, 24, 18); const char name[] = "MHNet"; for (std::size_t n = 0; n < 5; ++n) b[26 + 2 * n] = static_cast<std::uint8_t>(name[n]);
    be16(b, 44, 28); b[46] = 10; std::fill(b.begin() + 50, b.begin() + 56, 0xff);
    std::memcpy(b.data() + 58, &x, 4); std::memcpy(b.data() + 62, &z, 4); b[66] = static_cast<std::uint8_t>(heading); b[67] = static_cast<std::uint8_t>(heading >> 8);
    b[58 + 0xC] = motion; return b;
}
// SYNTHETIC movement template: from the synthetic pose (100, 200, heading 0x4000 = +X) walking along +X.
struct SyntheticSample { float x, z; std::uint16_t heading; std::uint8_t motion; };
inline std::vector<SyntheticSample> synthetic_path() { return {{178.F, 200.F, 0x4000, 1}, {290.F, 200.F, 0x4000, 1}, {400.F, 200.F, 0x4000, 0}, {401.F, 200.F, 0x4000, 0}}; }
inline TransportBytes encode_path(const std::vector<SyntheticSample>& path, std::uint8_t state = 0) {
    TransportBytes t;
    for (const auto& s : path) {
        std::uint8_t r[12]{}; std::memcpy(r, &s.x, 4); std::memcpy(r + 4, &s.z, 4);
        r[8] = static_cast<std::uint8_t>(s.heading); r[9] = static_cast<std::uint8_t>(s.heading >> 8); r[10] = state; r[11] = s.motion;
        t.insert(t.end(), r, r + 12);
    }
    return t;
}
// SYNTHETIC type-14 state request from the peer (broadcast outer and nested, one residue byte).
inline TransportBytes synthetic_state_request(const mhnet::MacAddress& dest = mhnet::kBroadcastMac) {
    auto b = psp(0, 0x6402, 35, 0x45, 0, dest, 0, 1);
    be16(b, 24, 18); const char name[] = "Peer"; for (std::size_t n = 0; n < 4; ++n) b[26 + 2 * n] = static_cast<std::uint8_t>(name[n]);
    be16(b, 44, 13); b[46] = 14; std::copy(dest.begin(), dest.end(), b.begin() + 50); return b;
}
// SYNTHETIC pose: invented finite coordinates, heading and zero state/motion/area/flag.
inline TransportBytes synthetic_pose() {
    TransportBytes p(14, 0); const float x = 100.0F, z = 200.0F;
    std::memcpy(p.data(), &x, 4); std::memcpy(p.data() + 4, &z, 4); p[8] = 0x00; p[9] = 0x40; return p;
}
inline unsigned key_of(const TransportBytes& b) { return b.size() >= 8 ? static_cast<unsigned>((b[6] << 8) | b[7]) : 0U; }

struct Inbound { mhnet::TransportEndpoint source{}; TransportBytes bytes{}; };
// Scripted remote PSP endpoint behind the PdpSocketIo syscall seam (no OS sockets).
class ScriptedPeer final : public mhnet::PdpSocketSyscalls {
public:
    unsigned opened{}, closes{}, live{}, binds{}, receives{};
    int bind_error{}, send_error{}, close_error{};
    std::map<int, mhnet::TransportEndpoint> bound{};
    std::vector<std::pair<mhnet::TransportEndpoint, TransportBytes>> sent{};
    std::vector<mhnet::TransportTime> sent_at{};
    std::vector<TransportBytes> attempted{}; // Every send syscall, including injected failures.
    std::function<mhnet::TransportTime()> now{};
    std::function<int(const TransportBytes&)> fail_send{};
    std::deque<Inbound> inbound{};
    std::function<void(const TransportBytes&)> on_send{};
    std::function<void()> before_receive{};
    mhnet::PdpSocketCall open() noexcept override { ++opened; ++live; return {static_cast<std::int64_t>(100 + opened), 0}; }
    mhnet::PdpSocketCall configure(int) noexcept override { return {0, 0}; }
    mhnet::PdpSocketCall bind(int fd, mhnet::TransportEndpoint local) noexcept override {
        ++binds; if (bind_error) return {-1, bind_error}; bound[fd] = local; return {0, 0};
    }
    mhnet::PdpSocketCall local(int fd, mhnet::TransportEndpoint& out) noexcept override { out = bound[fd]; return {0, 0}; }
    mhnet::PdpSocketCall send(int, mhnet::TransportEndpoint remote, const std::uint8_t* data, std::size_t size) noexcept override {
        if (send_error) return {-1, send_error};
        TransportBytes bytes(data, data + size);
        attempted.push_back(bytes);
        if (fail_send) { const int e = fail_send(bytes); if (e) return {-1, e}; }
        sent.emplace_back(remote, bytes); sent_at.push_back(now ? now() : 0);
        if (on_send) on_send(bytes);
        return {static_cast<std::int64_t>(size), 0};
    }
    mhnet::PdpSocketRead receive(int fd, std::uint8_t* data, std::size_t capacity) noexcept override {
        ++receives; if (before_receive) before_receive();
        if (bound[fd].port != 10000 || inbound.empty()) return {{-1, EAGAIN}, {}, false, false};
        const auto p = inbound.front(); inbound.pop_front();
        const auto n = std::min(capacity, p.bytes.size()); std::copy_n(p.bytes.data(), n, data);
        return {{static_cast<std::int64_t>(n), 0}, p.source, true, n < p.bytes.size()};
    }
    mhnet::PdpSocketCall close(int) noexcept override { ++closes; if (live) --live; return close_error ? mhnet::PdpSocketCall{-1, close_error} : mhnet::PdpSocketCall{0, 0}; }
    std::size_t count(unsigned key) const { std::size_t n = 0; for (const auto& s : sent) if (key_of(s.second) == key) ++n; return n; }
};
} // namespace hall_test
