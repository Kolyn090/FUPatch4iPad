// Stage 4B.6 bridge tests over a scripted syscall seam (no OS sockets). Real sockets are
// exercised separately in pdp_bridge_loopback_tests.cpp.
#include "pdp_bridge_fixture.hpp"
#include <algorithm>

#include <cerrno>
#include <deque>
#include <map>

using namespace mhnet;
using namespace bridge_test;
namespace {
const PeerConfig local = peer(1, {10, 0, 0, 1});
const PeerConfig psp_a = peer(2, {10, 0, 0, 2});
const PeerConfig psp_b = peer(3, {10, 0, 0, 3});

struct Sent { int fd{}; TransportEndpoint remote{}; TransportBytes bytes{}; };
struct Scripted final : PdpSocketSyscalls {
    int next_fd{40};
    std::map<int, TransportEndpoint> bound;
    std::map<int, std::deque<PdpSocketRead>> reads;
    std::map<int, std::deque<TransportBytes>> payloads;
    std::vector<Sent> sent;
    std::vector<int> closed;
    int bind_error{}, send_error{}, send_block{}, close_error{}, recv_error{}, bind_error_after{-1};
    std::size_t receive_calls{};
    Ipv4Address fail_to{};
    bool wrong_local{};
    PdpSocketCall open() noexcept override { return {next_fd++, 0}; }
    PdpSocketCall configure(int) noexcept override { return {0, 0}; }
    PdpSocketCall bind(int fd, TransportEndpoint e) noexcept override {
        if (bind_error) return {-1, bind_error};
        if (bind_error_after == 0) return {-1, EADDRINUSE};
        if (bind_error_after > 0) --bind_error_after;
        bound[fd] = e; return {0, 0};
    }
    PdpSocketCall local(int fd, TransportEndpoint& out) noexcept override {
        out = bound[fd]; if (wrong_local) out.ipv4 = {0, 0, 0, 0}; return {0, 0};
    }
    PdpSocketCall send(int fd, TransportEndpoint remote, const std::uint8_t* data, std::size_t size) noexcept override {
        if (send_block > 0) { --send_block; return {-1, EAGAIN}; }
        if (send_error && remote.ipv4 == fail_to) return {-1, send_error};
        sent.push_back({fd, remote, TransportBytes(data, data + size)});
        return {static_cast<std::int64_t>(size), 0};
    }
    PdpSocketRead receive(int fd, std::uint8_t* data, std::size_t capacity) noexcept override {
        ++receive_calls;
        if (recv_error) return {{-1, recv_error}, {}, false, false};
        auto& q = reads[fd];
        if (q.empty()) return {{-1, EAGAIN}, {}, false, false};
        auto r = q.front(); q.pop_front();
        auto bytes = payloads[fd].front(); payloads[fd].pop_front();
        std::copy_n(bytes.begin(), std::min(bytes.size(), capacity), data);
        return r;
    }
    PdpSocketCall close(int fd) noexcept override { closed.push_back(fd); return close_error ? PdpSocketCall{-1, close_error} : PdpSocketCall{0, 0}; }
    int fd_for(std::uint16_t port) const {
        for (const auto& [fd, e] : bound) if (e.port == port && std::find(closed.begin(), closed.end(), fd) == closed.end()) return fd;
        return -1;
    }
    void inject(std::uint16_t port, Ipv4Address source, std::uint16_t source_port, const TransportBytes& bytes, bool truncated = false) {
        const int fd = fd_for(port); CHECK(fd >= 0);
        reads[fd].push_back({{static_cast<std::int64_t>(bytes.size()), 0}, {source, source_port}, true, truncated});
        payloads[fd].push_back(bytes);
    }
};
struct Rig {
    Scripted calls; PdpSocketIo io{calls}; std::unique_ptr<Session> session; ProConnectionId control{};
    std::unique_ptr<PdpBridge> bridge;
    explicit Rig(bool hall, bool bridge_hall, PdpBridgeOptions options = {}, std::size_t endpoint_records = 16) {
        auto config = configuration(local, hall); config.pdp.endpoint_records = endpoint_records;
        CHECK(Session::create(config, io, session) == Status::ok);
        control = join(*session, {psp_a, psp_b});
        options.experimental_hall = bridge_hall;
        bridge = std::make_unique<PdpBridge>(*session, io, options);
    }
    explicit Rig(bool hall = true) : Rig(hall, hall) {}
    TransportBytes psp_of(const TransportBytes& native) {
        LobbyContext c{}; c.direction = LobbyDirection::native_to_psp; c.generation = session->health().generation;
        c.source = local.mac; c.allow_local_source = true; c.experimental_hall = true;
        LobbyBytes out; CHECK(translate_lobby_datagram(*registry(), c, {native.data(), native.size()}, out).status == Status::ok);
        return out;
    }
    // Test oracle: an independent registry mirroring the joined roster.
    PeerRegistry* registry() {
        if (!oracle) {
            CHECK(PeerRegistry::create(local, oracle) == Status::ok); CHECK(oracle->begin_membership(oracle_generation) == Status::ok);
            CHECK(oracle->connect(oracle_generation, psp_a) == Status::ok); CHECK(oracle->connect(oracle_generation, psp_b) == Status::ok);
        }
        return oracle.get();
    }
    TransportBytes native_of(const TransportBytes& psp, const MacAddress& source) {
        registry();
        LobbyContext c{}; c.direction = LobbyDirection::psp_to_native; c.generation = oracle_generation; c.source = source; c.experimental_hall = true;
        LobbyBytes out; CHECK(translate_lobby_datagram(*oracle, c, {psp.data(), psp.size()}, out).status == Status::ok);
        return out;
    }
    std::unique_ptr<PeerRegistry> oracle; MembershipGeneration oracle_generation{};
};

void ownership_and_gate() {
    { Rig r(false, true); CHECK(r.bridge->open() == Status::invalid_argument && r.io.stats().opened == 0); } // Gate must match Session.
    Rig r(false);
    CHECK(r.bridge->open() == Status::ok && r.bridge->open() == Status::invalid_state);
    CHECK(r.calls.bound.size() == 2);
    const int lobby = r.calls.fd_for(10000), game = r.calls.fd_for(20001);
    CHECK(lobby >= 0 && game >= 0 && lobby != game);
    CHECK(r.calls.bound[lobby].ipv4 == local.ipv4 && r.calls.bound[game].ipv4 == local.ipv4); // Explicit local address, offset 0.
    // Default-disabled: experimental schemas are rejected both ways, with no physical send and no raw fallback.
    PdpBridgeSubmit submit;
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {minidata(false).data(), minidata(false).size()}, submit) == Status::unsupported_schema);
    r.calls.inject(10000, psp_a.ipv4, 10000, minidata(true));
    CHECK(r.bridge->pump() == Status::ok && r.calls.sent.empty());
    NativeLobbyDatagram out;
    CHECK(r.bridge->receive_lobby(out) == Status::unsupported_schema && r.bridge->receive_lobby(out) == Status::would_block);
    CHECK(r.bridge->stats().lobby_rejected == 1);
    CHECK(r.bridge->close() == Status::ok && r.io.stats().live == 0 && r.io.stats().confirmed_closes == 2);
    // Reopen after confirmed closure: fresh descriptors.
    CHECK(r.bridge->open() == Status::ok && r.calls.fd_for(10000) != lobby && r.io.stats().opened == 4);
}
void bind_failures() {
    { Rig r; r.calls.bind_error = EADDRINUSE;
      CHECK(r.bridge->open() == Status::transport_failure && !r.bridge->is_open());
      CHECK(r.io.stats().live == 0 && r.io.stats().opened == r.io.stats().confirmed_closes && r.io.stats().last_error == EADDRINUSE); }
    { Rig r; r.calls.wrong_local = true; // Bound address differs from the requested one: no fallback.
      CHECK(r.bridge->open() == Status::invalid_endpoint && r.io.stats().live == 0); }
}
void inbound() {
    Rig r; CHECK(r.bridge->open() == Status::ok);
    const auto psp = minidata(true);
    r.calls.inject(10000, psp_a.ipv4, 10000, psp);
    r.calls.inject(10000, {10, 0, 0, 9}, 10000, psp);                  // Unknown source.
    r.calls.inject(10000, local.ipv4, 10000, psp);                     // Local identity forged externally.
    r.calls.inject(10000, psp_a.ipv4, 20001, psp);                     // Logical source port mismatch.
    r.calls.inject(10000, psp_a.ipv4, 10000, psp, true);               // OS truncation.
    r.calls.inject(10000, psp_a.ipv4, 10000, TransportBytes(9000, 1)); // Oversized datagram.
    r.calls.inject(20001, psp_a.ipv4, 20001, TransportBytes{6, 3, 0, 1, 0, 1}); // Gameplay: never translated.
    CHECK(r.bridge->pump() == Status::ok);
    const auto stats = r.bridge->stats();
    CHECK(stats.received == 7 && stats.rejected_source == 2 && stats.rejected_endpoint == 1 && stats.rejected_truncated == 2);
    CHECK(stats.gameplay_dropped == 1);
    NativeLobbyDatagram out;
    CHECK(r.bridge->receive_lobby(out) == Status::ok);
    CHECK(out.bytes == r.native_of(psp, psp_a.mac) && out.source == psp_a.mac && out.source_port == 10000 && out.destination_port == 10000);
    NativePeerAlias alias{}; CHECK(encode_unicast(psp_a.mac, alias) == Status::ok && out.source_alias == alias);
    CHECK(out.generation == r.session->health().generation);
    CHECK(r.bridge->receive_lobby(out) == Status::would_block);
    // Unicast to another peer is consumed, not delivered; unsupported variants are never forwarded raw.
    r.calls.inject(10000, psp_a.ipv4, 10000, message(true, 0x6404, 15, psp_b.mac));
    r.calls.inject(10000, psp_a.ipv4, 10000, message(true, 0x6404, 15, local.mac));
    r.calls.inject(10000, psp_a.ipv4, 10000, message(true, 0x6402, 2, kBroadcastMac, 0x2f0)); // Guild card.
    CHECK(r.bridge->pump() == Status::ok);
    CHECK(r.bridge->receive_lobby(out) == Status::invalid_endpoint);
    CHECK(r.bridge->receive_lobby(out) == Status::ok && out.bytes == r.native_of(message(true, 0x6404, 15, local.mac), psp_a.mac));
    // Stage 4D.3E.2C: a PSP Guild Card chunk is now translated (the owner's relay handles it).
    CHECK(r.bridge->receive_lobby(out) == Status::ok && out.bytes == r.native_of(message(true, 0x6402, 2, kBroadcastMac, 0x2f0), psp_a.mac));
    CHECK(r.bridge->receive_lobby(out) == Status::would_block);
}
void receive_consumption_and_full_staging_barrier() {
    {
        Rig r(false); CHECK(r.bridge->open() == Status::ok);
        NativeLobbyDatagram out; out.bytes = {0xAA};
        auto result = r.bridge->receive_lobby_result(out);
        CHECK(result.status == Status::would_block && !result.consumed && out.bytes == TransportBytes{0xAA});
        r.calls.inject(10000, psp_a.ipv4, 10000, minidata(true)); CHECK(r.bridge->pump() == Status::ok);
        result = r.bridge->receive_lobby_result(out);
        CHECK(result.status == Status::unsupported_schema && result.consumed && out.bytes == TransportBytes{0xAA});
        CHECK(r.bridge->stats().lobby_rejected == 1);
        CHECK(r.bridge->close() == Status::ok);
        for (int i = 0; i < 4; ++i) {
            result = r.bridge->receive_lobby_result(out);
            CHECK(result.status == Status::invalid_state && !result.consumed && out.bytes == TransportBytes{0xAA});
        }
        CHECK(r.bridge->stats().lobby_rejected == 1);
    }
    PdpBridgeOptions options; options.transmit = false; options.receive_budget = 32;
    Rig r(true, true, options, 32); CHECK(r.bridge->open() == Status::ok);
    const auto packet = datagram(true, 2, 0x6003, kBroadcastMac, 2, {});
    for (int i = 0; i < 32; ++i) r.calls.inject(10000, psp_a.ipv4, 10000, packet);
    CHECK(r.bridge->pump() == Status::ok);
    SessionSnapshot snapshot; CHECK(r.session->snapshot(snapshot) == Status::ok);
    CHECK(snapshot.pdp.received == 32); // Real full-capacity transport staging, not a standalone epoch model.
    PdpReceiveBarrier barrier; std::size_t remaining = 256;
    CHECK(r.bridge->discard_receive_step(barrier, remaining) == Status::ok);
    CHECK(barrier.staged_discarded == 32 && barrier.socket_discarded == 0 && barrier.socket_calls == 2 && remaining == 254);
    CHECK(r.session->snapshot(snapshot) == Status::ok && snapshot.pdp.received == 0);
    NativeLobbyDatagram out; const auto empty = r.bridge->receive_lobby_result(out);
    CHECK(empty.status == Status::would_block && !empty.consumed && r.calls.sent.empty());
}

void native_receive_failure_handoff() {
    for (bool uncertain : {false, true}) {
        PdpBridgeOptions options; options.transmit = false;
        Rig r(true, true, options); CHECK(r.bridge->open() == Status::ok);
        r.calls.recv_error = EIO;
        CHECK(r.bridge->pump_receive_only() == Status::transport_failure);
        CHECK(r.calls.receive_calls == 1 && r.calls.closed.empty() && r.io.stats().live == 2);
        CHECK(r.session->health().backend_joined); // Detection has NOT invalidated Session/PDP.
        CHECK(r.bridge->pump_receive_only() == Status::transport_failure && r.calls.receive_calls == 1);
        NativeLobbyDatagram out; const auto result = r.bridge->receive_lobby_result(out);
        CHECK(result.status == Status::invalid_state && !result.consumed && r.calls.closed.empty());
        CHECK(r.bridge->stats().lobby_rejected == 0 && r.calls.sent.empty());
        if (uncertain) r.calls.close_error = EIO;
        CHECK(r.bridge->close() == (uncertain ? Status::transport_failure : Status::ok));
        CHECK(r.calls.closed.size() == 2 && r.calls.closed[0] != r.calls.closed[1] && r.io.stats().live == 0);
        CHECK(r.io.stats().uncertain_closes == (uncertain ? 2U : 0U));
        CHECK(r.bridge->close() == (uncertain ? Status::transport_failure : Status::ok));
        CHECK(r.calls.closed.size() == 2); // Pending failure is applied once, never a close retry.
    }
    // Legacy Stage 4B eager cleanup is unchanged, including when transmit is disabled.
    PdpBridgeOptions options; options.transmit = false;
    Rig legacy(true, true, options); CHECK(legacy.bridge->open() == Status::ok);
    legacy.calls.recv_error = EIO;
    CHECK(legacy.bridge->pump() == Status::invalid_state && !legacy.calls.closed.empty());
    CHECK(legacy.bridge->close() == Status::ok && legacy.calls.closed.size() == 2);
    Rig transmit;
    CHECK(transmit.bridge->open() == Status::ok);
    CHECK(transmit.bridge->pump_receive_only() == Status::unsupported_profile && transmit.calls.receive_calls == 0);
}

void outbound() {
    Rig r; CHECK(r.bridge->open() == Status::ok);
    const int lobby = r.calls.fd_for(10000);
    PdpBridgeSubmit submit;
    const auto broadcast = message(false, 0x6402, 10, kBroadcastMac);
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {broadcast.data(), broadcast.size()}, submit) == Status::ok);
    CHECK(submit.operations.size() == 2 && r.calls.sent.empty()); // Preflight only; physical sends happen in pump.
    CHECK(r.bridge->pump() == Status::ok && r.calls.sent.size() == 2);
    for (const auto& s : r.calls.sent) {
        CHECK(s.fd == lobby && s.remote.port == 10000 && s.remote.ipv4 != local.ipv4); // Never echoed locally.
        CHECK(s.bytes == r.psp_of(broadcast));
    }
    std::vector<PdpBridgeSend> results; CHECK(r.bridge->drain_sends(results) == Status::ok && results.size() == 2);
    for (const auto& x : results) CHECK(x.status == Status::ok);
    // Unicast reaches only the selected peer.
    r.calls.sent.clear();
    const auto unicast = message(false, 0x6404, 15, psp_b.mac);
    CHECK(r.bridge->submit_lobby(psp_b.mac, {unicast.data(), unicast.size()}, submit) == Status::ok && submit.operations.size() == 1);
    CHECK(r.bridge->pump() == Status::ok && r.calls.sent.size() == 1 && r.calls.sent[0].remote.ipv4 == psp_b.ipv4);
    // Partial physical broadcast is reported per destination, never as atomic success.
    r.calls.sent.clear(); r.calls.send_error = EHOSTUNREACH; r.calls.fail_to = psp_b.ipv4;
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {broadcast.data(), broadcast.size()}, submit) == Status::ok);
    CHECK(r.bridge->pump() == Status::ok && r.calls.sent.size() == 1);
    CHECK(r.bridge->drain_sends(results) == Status::ok && results.size() == 3);
    std::size_t ok = 0, failed = 0;
    for (const auto& x : results) { if (x.status == Status::ok) ++ok; else if (x.status == Status::transport_failure && x.error == EHOSTUNREACH && x.destination == psp_b.mac) ++failed; }
    CHECK(ok == 2 && failed == 1);
    // Would-block is retried on the next pump with the same complete datagram.
    r.calls.send_error = 0; r.calls.sent.clear(); r.calls.send_block = 1;
    CHECK(r.bridge->submit_lobby(psp_a.mac, {unicast.data(), unicast.size()}, submit) == Status::invalid_endpoint); // Inner dest psp_b.
    const auto to_a = message(false, 0x6404, 15, psp_a.mac);
    CHECK(r.bridge->submit_lobby(psp_a.mac, {to_a.data(), to_a.size()}, submit) == Status::ok);
    CHECK(r.bridge->pump() == Status::ok && r.calls.sent.empty() && r.bridge->stats().pending == 1);
    CHECK(r.bridge->pump() == Status::ok && r.calls.sent.size() == 1 && r.bridge->stats().pending == 0);
    // Translation rejection never falls back to raw sending.
    const auto guild = message(false, 0x6402, 2, kBroadcastMac, 0x2f0 + 8);
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {guild.data(), guild.size()}, submit) == Status::too_large);
    const auto removed = message(false, 0x6404, 15, peer(7, {10, 0, 0, 7}).mac);
    CHECK(r.bridge->submit_lobby(peer(7, {10, 0, 0, 7}).mac, {removed.data(), removed.size()}, submit) != Status::ok);
    CHECK(r.calls.sent.size() == 1);
    // Cancellation before transmission.
    CHECK(r.bridge->submit_lobby(psp_a.mac, {to_a.data(), to_a.size()}, submit) == Status::ok);
    CHECK(r.bridge->cancel(submit.operations[0]) == Status::ok && r.bridge->pump() == Status::ok && r.calls.sent.size() == 1);
}
void bounds_and_lifecycle() {
    { PdpBridgeOptions small; small.pending_sends = 3;
      Rig r(true, true, small); CHECK(r.bridge->open() == Status::ok);
      const auto b = message(false, 0x6402, 10, kBroadcastMac); PdpBridgeSubmit s;
      CHECK(r.bridge->submit_lobby(kBroadcastMac, {b.data(), b.size()}, s) == Status::ok);
      CHECK(r.bridge->submit_lobby(kBroadcastMac, {b.data(), b.size()}, s) == Status::capacity_reached); }
    Rig r; CHECK(r.bridge->open() == Status::ok);
    const auto b = message(false, 0x6402, 10, kBroadcastMac); PdpBridgeSubmit s;
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {b.data(), b.size()}, s) == Status::ok);
    // Peer removal: its queued datagram is finalized, never sent under the changed roster.
    const ProBytes leave{3, 10, 0, 0, 3};
    CHECK(r.session->receive_control(r.control, {leave.data(), leave.size()}) == Status::ok); collect(*r.session);
    r.calls.inject(10000, psp_b.ipv4, 10000, minidata(true)); // Removed peer's late datagram.
    CHECK(r.bridge->pump() == Status::ok && r.calls.sent.size() == 1 && r.calls.sent[0].remote.ipv4 == psp_a.ipv4);
    CHECK(r.bridge->stats().rejected_source == 1);
    // Membership invalidation closes both sockets; nothing is sent or delivered afterwards.
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {b.data(), b.size()}, s) == Status::ok);
    std::vector<PdpBridgeSend> before; CHECK(r.bridge->drain_sends(before) == Status::ok);
    r.session->invalidate(Status::cancelled); collect(*r.session);
    CHECK(r.io.stats().live == 0 && r.io.stats().confirmed_closes == 2);
    r.calls.sent.clear();
    // Not reported as a healthy pump: pending sends get exactly one terminal result each.
    CHECK(r.bridge->pump() == Status::invalid_state && r.calls.sent.empty() && r.bridge->stats().pending == 0);
    CHECK(r.bridge->state() == PdpBridgeState::degraded);
    std::vector<PdpBridgeSend> after; CHECK(r.bridge->drain_sends(after) == Status::ok && after.size() == 1);
    CHECK(after[0].status == Status::invalid_state && after[0].destination == psp_a.mac && after[0].remote.ipv4 == psp_a.ipv4);
    NativeLobbyDatagram out; CHECK(r.bridge->receive_lobby(out) == Status::invalid_state);
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {b.data(), b.size()}, s) == Status::invalid_state);
    CHECK(r.bridge->close() == Status::ok && r.bridge->state() == PdpBridgeState::closed);
    CHECK(r.io.stats().close_calls == 2 && r.io.stats().uncertain_closes == 0);
}

// Two records in one native or PSP datagram (prefix of the second stripped).
TransportBytes combine(const TransportBytes& first, const TransportBytes& second) {
    auto out = first; out.insert(out.end(), second.begin() + 4, second.end()); return out;
}
TransportBytes poll(bool psp) { return datagram(psp, 2, 0x6003, kBroadcastMac, 2, {}); }
void input_validation_and_routing() {
    Rig r; CHECK(r.bridge->open() == Status::ok);
    PdpBridgeSubmit s;
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {nullptr, 10}, s) == Status::invalid_argument);
    TransportBytes big(8193, 0);
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {big.data(), big.size()}, s) == Status::too_large);
    const auto good = message(false, 0x6404, 15, psp_a.mac);
    CHECK(r.bridge->submit_lobby(psp_a.mac, {good.data(), 9}, s) == Status::truncated);           // Truncated header.
    auto lying = good; put16(lying, 8, 600);                                                       // Invalid declared body length.
    CHECK(r.bridge->submit_lobby(psp_a.mac, {lying.data(), lying.size()}, s) == Status::malformed_record);
    CHECK(r.bridge->submit_lobby(psp_a.mac, {good.data(), good.size() - 1}, s) == Status::truncated); // Body shorter than declared.
    CHECK(r.calls.sent.empty() && r.bridge->stats().pending == 0);
    // Outbound routing: all-broadcast ok; one unicast ok (broadcast request narrows nothing: targeted inner
    // broadcast); mixed broadcast/unicast and conflicting unicast destinations rejected atomically.
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {poll(false).data(), poll(false).size()}, s) == Status::ok);
    const auto two_bcast = combine(poll(false), poll(false));
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {two_bcast.data(), two_bcast.size()}, s) == Status::ok);
    const auto mixed = combine(poll(false), message(false, 0x6404, 15, psp_a.mac));
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {mixed.data(), mixed.size()}, s) == Status::invalid_endpoint);
    const auto conflict = combine(message(false, 0x6404, 15, psp_a.mac), message(false, 0x6404, 15, psp_b.mac));
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {conflict.data(), conflict.size()}, s) == Status::invalid_endpoint);
    CHECK(r.bridge->pump() == Status::ok);
    std::vector<PdpBridgeSend> results; CHECK(r.bridge->drain_sends(results) == Status::ok && results.size() == 4);
    // Inbound recipient contract: all-broadcast and all-local accepted; mixed broadcast/local, foreign, and
    // mixed local/foreign rejected and consumed atomically.
    r.calls.inject(10000, psp_a.ipv4, 10000, combine(poll(true), poll(true)));
    r.calls.inject(10000, psp_a.ipv4, 10000, combine(message(true, 0x6404, 15, local.mac), message(true, 0x6404, 15, local.mac)));
    r.calls.inject(10000, psp_a.ipv4, 10000, combine(poll(true), message(true, 0x6404, 15, local.mac)));
    r.calls.inject(10000, psp_a.ipv4, 10000, message(true, 0x6404, 15, psp_b.mac));
    r.calls.inject(10000, psp_a.ipv4, 10000, combine(message(true, 0x6404, 15, local.mac), message(true, 0x6404, 15, psp_b.mac)));
    CHECK(r.bridge->pump() == Status::ok);
    NativeLobbyDatagram out;
    CHECK(r.bridge->receive_lobby(out) == Status::ok && r.bridge->receive_lobby(out) == Status::ok);
    for (int i = 0; i < 3; ++i) CHECK(r.bridge->receive_lobby(out) == Status::invalid_endpoint);
    CHECK(r.bridge->receive_lobby(out) == Status::would_block && r.bridge->stats().lobby_rejected == 3);
}
void receive_only_transport_gate() {
    PdpBridgeOptions options;
    options.transmit = false;
    Rig r(true, true, options);
    CHECK(r.bridge->open() == Status::ok);
    PdpBridgeSubmit submitted;
    const auto native = message(false, 0x6404, 15, psp_a.mac);
    CHECK(r.bridge->submit_lobby(psp_a.mac, {native.data(), native.size()}, submitted) == Status::unsupported_profile);
    CHECK(submitted.operations.empty());
    CHECK(r.calls.sent.empty());
    CHECK(r.bridge->stats().pending == 0);
    CHECK(r.bridge->close() == Status::ok);
}
void bounded_completions() {
    PdpBridgeOptions o; o.pending_sends = 3; o.completions = 4;
    Rig r(true, true, o); CHECK(r.bridge->open() == Status::ok);
    const auto b = message(false, 0x6402, 10, kBroadcastMac); PdpBridgeSubmit s;
    std::size_t accepted = 0;
    // Sustained submit/pump without draining: backpressure once results cannot be retained.
    for (int i = 0; i < 4; ++i) {
        const auto status = r.bridge->submit_lobby(kBroadcastMac, {b.data(), b.size()}, s);
        if (status == Status::ok) accepted += s.operations.size(); else CHECK(status == Status::capacity_reached);
        CHECK(r.bridge->pump() == Status::ok);
    }
    CHECK(accepted == 2 && r.bridge->stats().completions == 2); // 2 retained + reservation of 3 exceeds capacity 4.
    std::vector<PdpBridgeSend> results; CHECK(r.bridge->drain_sends(results) == Status::ok && results.size() == accepted);
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {b.data(), b.size()}, s) == Status::ok && r.bridge->pump() == Status::ok);
    CHECK(r.bridge->drain_sends(results) == Status::ok && results.size() == 2);
    PdpBridgeOptions invalid; invalid.pending_sends = 8; invalid.completions = 4;
    Rig bad(true, true, invalid); CHECK(bad.bridge->open() == Status::invalid_argument);
}
void closure_and_failures() {
    { Rig r; CHECK(r.bridge->open() == Status::ok);
      r.calls.close_error = EIO;
      CHECK(r.bridge->close() == Status::transport_failure && r.bridge->state() == PdpBridgeState::closure_uncertain);
      CHECK(r.io.stats().uncertain_closes == 2 && r.io.stats().close_calls == 2);
      r.calls.close_error = 0;
      CHECK(r.bridge->open() == Status::invalid_state && r.bridge->close() == Status::transport_failure); // Never retried or reused.
      CHECK(r.io.stats().close_calls == 2); }
    { Rig r; r.calls.bind_error_after = 1; r.calls.close_error = EIO; // Second endpoint fails; teardown close is ambiguous.
      CHECK(r.bridge->open() == Status::transport_failure && r.bridge->state() == PdpBridgeState::closure_uncertain); }
    { Rig r; CHECK(r.bridge->open() == Status::ok);              // Individual socket failure degrades the bridge.
      r.calls.recv_error = EIO;
      CHECK(r.bridge->pump() == Status::invalid_state && r.bridge->state() == PdpBridgeState::degraded);
      r.calls.recv_error = 0;
      CHECK(r.bridge->close() == Status::ok && r.bridge->open() == Status::ok && r.bridge->state() == PdpBridgeState::open); }
    { Rig r; CHECK(r.bridge->open() == Status::ok);              // Close with pending sends: one cancelled result each.
      const auto b = message(false, 0x6402, 10, kBroadcastMac); PdpBridgeSubmit s;
      CHECK(r.bridge->submit_lobby(kBroadcastMac, {b.data(), b.size()}, s) == Status::ok);
      CHECK(r.bridge->close() == Status::ok && r.calls.sent.empty());
      std::vector<PdpBridgeSend> results; CHECK(r.bridge->drain_sends(results) == Status::ok && results.size() == 2);
      for (const auto& x : results) CHECK(x.status == Status::cancelled && x.destination != MacAddress{});
      CHECK(r.bridge->open() == Status::ok); }
}
void deadline_and_generation() {
    Rig r; CHECK(r.bridge->open() == Status::ok);
    r.calls.send_block = 1000000; // Perpetual would-block: never physically transmitted.
    const auto u = message(false, 0x6404, 15, psp_a.mac); PdpBridgeSubmit s;
    CHECK(r.session->advance_time(1000) == Status::ok);
    CHECK(r.bridge->submit_lobby(psp_a.mac, {u.data(), u.size()}, s) == Status::ok);
    CHECK(r.bridge->pump() == Status::ok && r.bridge->stats().pending == 1);
    // Ordering: control processing -> Session::advance_time -> bridge pump -> drain.
    CHECK(r.session->advance_time(1000 + 4999) == Status::ok && r.bridge->pump() == Status::ok && r.bridge->stats().pending == 1);
    CHECK(r.session->advance_time(1000 + 5000) == Status::ok && r.bridge->pump() == Status::ok && r.bridge->stats().pending == 0);
    std::vector<PdpBridgeSend> results; CHECK(r.bridge->drain_sends(results) == Status::ok && results.size() == 1);
    CHECK(results[0].status == Status::timeout && results[0].destination == psp_a.mac && r.calls.sent.empty());
    // Generation change (leave and rejoin): old handles are stale; queued sends finalize; reopen required.
    r.calls.send_block = 0;
    CHECK(r.bridge->submit_lobby(psp_a.mac, {u.data(), u.size()}, s) == Status::ok);
    ProOperationToken op; CHECK(r.session->leave(op) == Status::ok); flush_control(*r.session, r.control); collect(*r.session);
    CHECK(r.bridge->pump() == Status::invalid_state && r.bridge->drain_sends(results) == Status::ok && results.size() == 1);
    CHECK(results[0].status != Status::ok && r.calls.sent.empty());
    CHECK(r.bridge->close() == Status::ok && r.io.stats().live == 0 && r.io.stats().uncertain_closes == 0);
}
void directed_state_request_receive() {
    Rig r; CHECK(r.bridge->open()==Status::ok);
    const auto request=message(true,0x6404,14,local.mac,1);
    auto expected=message(false,0x6404,14,local.mac,1);
    expected.back()=0; // The request slot is unwritten residue, canonicalized by the codec.
    CHECK(request.size()==59 && expected.size()==77);
    r.calls.inject(10000,psp_a.ipv4,10000,request);
    CHECK(r.bridge->pump()==Status::ok); NativeLobbyDatagram received;
    CHECK(r.bridge->receive_lobby(received)==Status::ok && received.bytes==expected);
    CHECK(received.source==psp_a.mac && received.source_port==10000 && received.destination_port==10000);
    const auto foreign=message(true,0x6404,14,psp_b.mac,1);
    r.calls.inject(10000,psp_a.ipv4,10000,foreign); CHECK(r.bridge->pump()==Status::ok);
    CHECK(r.bridge->receive_lobby(received)==Status::invalid_endpoint);
    CHECK(r.calls.sent.empty());
}
void quest_exchange() {
    Rig r; CHECK(r.bridge->open() == Status::ok);
    const auto ad = quest_advertisement(false, local.mac);
    PdpBridgeSubmit submitted;
    CHECK(r.bridge->submit_lobby(kBroadcastMac, {ad.data(), ad.size()}, submitted) == Status::ok);
    CHECK(r.bridge->pump() == Status::ok && r.calls.sent.size() == 2);
    CHECK(r.calls.sent[0].bytes == quest_advertisement(true, local.mac));
    const auto request = quest_join_request(true, local.mac);
    r.calls.inject(10000, psp_a.ipv4, 10000, request);
    CHECK(r.bridge->pump() == Status::ok); NativeLobbyDatagram received;
    CHECK(r.bridge->receive_lobby(received) == Status::ok);
    CHECK(received.bytes == quest_join_request(false, local.mac) && received.source == psp_a.mac);
    // A correctly structured room advertisement cannot redirect another hunter's identity.
    r.calls.inject(10000, psp_a.ipv4, 10000, quest_advertisement(true, psp_b.mac));
    CHECK(r.bridge->pump() == Status::ok);
    CHECK(r.bridge->receive_lobby(received) == Status::malformed_record);
    CHECK(r.bridge->close() == Status::ok && r.io.stats().live == 0);
}
void suite() {
    quest_exchange();
    directed_state_request_receive();
    ownership_and_gate(); bind_failures(); inbound(); receive_consumption_and_full_staging_barrier(); native_receive_failure_handoff(); outbound(); bounds_and_lifecycle();
    input_validation_and_routing(); receive_only_transport_gate(); bounded_completions(); closure_and_failures(); deadline_and_generation();
}
} // namespace
int main() { return test::run("mhnet.pdp_bridge (scripted syscalls; no OS sockets)", suite); }
