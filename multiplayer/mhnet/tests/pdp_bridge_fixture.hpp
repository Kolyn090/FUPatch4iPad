#pragma once
// Stage 4B.6 bridge test support: in-process PRO join (no network) and synthetic lobby
// datagrams. Synthetic values only: no captured payload, real name, save ID or device id.
#include "mhnet/pdp_socket.hpp"
#include "mhnet/identity.hpp"
#include "test_support.hpp"

#include <string>

namespace bridge_test {
using namespace mhnet;
inline PeerConfig peer(std::uint8_t n, Ipv4Address ip) { return {{2, 0x4d, 0x48, 0, 0, n}, ip, "Peer" + std::to_string(n)}; }

inline void collect(Session& s) {
    for (int n = 0; n < 100; ++n) {
        const auto status = s.pump(); CHECK(status == Status::ok || status == Status::capacity_reached);
        std::vector<SessionEvent> batch; CHECK(s.poll_events(256, batch) == Status::ok);
        if (status == Status::ok && batch.empty()) return;
    }
    CHECK(false);
}
inline ProBytes connect_wire(const PeerConfig& p) {
    ProBytes b(139, 0); b[0] = 2;
    std::copy(p.nickname.begin(), p.nickname.end(), b.begin() + 1);
    std::copy(p.mac.begin(), p.mac.end(), b.begin() + 129); std::copy(p.ipv4.begin(), p.ipv4.end(), b.begin() + 135);
    return b;
}
inline ProBytes flush_control(Session& s, ProConnectionId c) {
    ProPendingWrite w; CHECK(s.pending_control_write(c, w) == Status::ok);
    CHECK(s.report_control_write(w.token, {ProWriteDisposition::progress, w.bytes.size(), 0}) == Status::ok);
    return w.bytes;
}
// Drives LOGIN/CONNECT and a synthetic server response entirely in-process.
inline ProConnectionId join(Session& s, const std::vector<PeerConfig>& remotes) {
    ProConnectionId c; ProOperationToken op;
    CHECK(s.transport_established(c) == Status::ok); CHECK(s.login(op) == Status::ok); flush_control(s, c); collect(s);
    CHECK(s.join(op) == Status::ok); flush_control(s, c); collect(s);
    ProBytes all;
    for (const auto& p : remotes) { const auto b = connect_wire(p); all.insert(all.end(), b.begin(), b.end()); }
    const ProBytes bssid{6, 2, 0x4d, 0x48, 0, 0, 9}; all.insert(all.end(), bssid.begin(), bssid.end());
    CHECK(s.receive_control(c, {all.data(), all.size()}) == Status::ok); collect(s);
    CHECK(s.health().backend_joined);
    return c;
}
inline SessionConfiguration configuration(const PeerConfig& local, bool hall) {
    SessionConfiguration c; c.local = local; c.server = {{127, 0, 0, 1}, 27312}; c.experimental_hall = hall; return c;
}

inline void put16(TransportBytes& b, std::size_t at, std::size_t v) {
    b.at(at) = static_cast<std::uint8_t>(v >> 8U); b.at(at + 1) = static_cast<std::uint8_t>(v & 255U);
}
inline TransportBytes identity(bool psp, const MacAddress& mac) {
    if (psp) return TransportBytes(mac.begin(), mac.end());
    NativePeerAlias a{};
    CHECK((mac == kBroadcastMac ? encode_broadcast(mac, a) : encode_unicast(mac, a)) == Status::ok);
    return TransportBytes(a.begin(), a.end());
}
// One-record lobby datagram with a 4-byte sequence prefix.
inline TransportBytes datagram(bool psp, std::uint8_t family, std::uint16_t key, const MacAddress& dest,
                               std::uint8_t repeat, const TransportBytes& body) {
    TransportBytes out{0x00, 0x00, 0x12, 0x34, family, 0x10, 0, 0, 0, 0, 0x01, 0x23, 0, 0};
    put16(out, 6, key); put16(out, 8, body.size());
    const auto id = identity(psp, dest); out.insert(out.end(), id.begin(), id.end());
    out.insert(out.end(), {repeat, 0, 0xff, 0xff});
    out.insert(out.end(), body.begin(), body.end());
    return out;
}
inline TransportBytes minidata_body(bool psp, std::uint8_t status) {
    const std::size_t n = psp ? 0xA0 : 0xBA; TransportBytes b(2 + n, 0); put16(b, 0, n);
    for (std::size_t i = 0; i < 0x79; ++i) b[2 + i] = static_cast<std::uint8_t>(0x40 + i % 0x30);
    b[2 + (psp ? 0x9F : 0xB9)] = status;
    return b;
}
inline TransportBytes minidata(bool psp, std::uint8_t status = 2) {
    return datagram(psp, 2, 0x6101, kBroadcastMac, 5, minidata_body(psp, status));
}
// 0x6402 (types 10/14/other) or 0x6404 (type 15) with a synthetic 16-byte movement slot.
inline TransportBytes message(bool psp, std::uint16_t key, std::uint32_t type, const MacAddress& dest, std::size_t payload = 16) {
    TransportBytes body(20, 0); put16(body, 0, 18); body[2] = 'A'; body[4] = 'B';
    TransportBytes x{static_cast<std::uint8_t>(type), 0, 0, 0};
    const auto id = identity(psp, dest); x.insert(x.end(), id.begin(), id.end());
    if (psp) x.insert(x.end(), {0, 0});
    for (std::size_t i = 0; i < payload; ++i) x.push_back(i < 8 ? (i % 4 == 3 ? 0x45 : 0x10) : 0);
    TransportBytes length(2, 0); put16(length, 0, x.size());
    body.insert(body.end(), length.begin(), length.end()); body.insert(body.end(), x.begin(), x.end());
    return datagram(psp, 1, key, dest, 0, body);
}
// Stage 4D.1 synthetic room workflow (independent of the codec).
inline TransportBytes quest_advertisement(bool psp, const MacAddress& owner, const MacAddress& dest = kBroadcastMac) {
    TransportBytes body{0, static_cast<std::uint8_t>(psp ? 8 : 16)};
    const auto id = identity(psp, owner); body.insert(body.end(), id.begin(), id.end());
    if (psp) body.insert(body.end(), {0, 0});
    body.insert(body.end(), {0, 66}); body.resize(body.size() + 66, 0);
    body.insert(body.end(), {0, 0, 0x27, 0x11, 0, 1, 4, 0x12, 0x34, 1, 2, 3, 4, 5, 6, 7, 8});
    return datagram(psp, 1, dest == kBroadcastMac ? 0x6606 : 0x6602, dest, 0, body);
}
inline TransportBytes quest_join_request(bool psp, const MacAddress& owner) {
    TransportBytes body{0x12, 0x34, 0, 0, 0, 18}; body.resize(24, 0); body[6] = 'A'; body[8] = 'B';
    const auto md = minidata_body(psp, 2); body.insert(body.end(), md.begin(), md.end());
    auto out = datagram(psp, 1, 0x6603, owner, 5, body); out[5] = 1; return out;
}
// Stage 4E.2: indexed quest roster 0x6704: u8 local index, u8 count, count x [u8 index, identity
// (BE16 8 + MAC + 2 / BE16 16 + peer16), descriptor (BE16 18 + 18), minidata]. dest is the recipient.
inline TransportBytes indexed_roster(bool psp, std::uint8_t local, const std::vector<MacAddress>& members, const MacAddress& dest) {
    TransportBytes body{local, static_cast<std::uint8_t>(members.size())};
    for (std::size_t i = 0; i < members.size(); ++i) {
        body.push_back(static_cast<std::uint8_t>(i));
        TransportBytes id(2, 0); put16(id, 0, psp ? 8 : 16);
        const auto alias = identity(psp, members[i]); id.insert(id.end(), alias.begin(), alias.end());
        if (psp) id.insert(id.end(), {0, 0});
        body.insert(body.end(), id.begin(), id.end());
        TransportBytes name(20, 0); put16(name, 0, 18); name[2] = 'A'; name[4] = 'B';
        body.insert(body.end(), name.begin(), name.end());
        const auto md = minidata_body(psp, 5); body.insert(body.end(), md.begin(), md.end());
    }
    return datagram(psp, 1, 0x6704, dest, 0, body);
}
} // namespace bridge_test
