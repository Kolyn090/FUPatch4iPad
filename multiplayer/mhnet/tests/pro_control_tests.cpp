#include "mhnet/pro_control.hpp"
#include "mhnet/registry.hpp"
#include "mhnet/room.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <limits>

using namespace mhnet;
namespace {
constexpr MacAddress local_mac{2, 0x4d, 0x48, 0, 0, 1};
constexpr MacAddress remote_mac{2, 0x4d, 0x48, 0, 0, 2};
constexpr Ipv4Address remote_ip{192, 168, 1, 2};
constexpr RoomSelection room{kInitialProduct, RoomFamily::q, 0};
const PeerConfig local_peer{local_mac, {192, 168, 1, 1}, {}}; // Nickname supplied below.
ProInput input(const ProBytes& bytes) { return {bytes.data(), bytes.size()}; }
ProControlSnapshot snap(ProControl& c) { ProControlSnapshot s; CHECK(c.snapshot(s) == Status::ok); return s; }
std::vector<ProControlEvent> drain(ProControl& c) { std::vector<ProControlEvent> e; c.drain_events(e); return e; }
ProPendingWrite pending(ProControl& c, ProConnectionId id) {
    ProPendingWrite w; CHECK(c.pending_write(id, w) == Status::ok); return w;
}
ProBytes flush_one(ProControl& c, ProConnectionId id) {
    auto w = pending(c, id);
    CHECK(c.report_write(w.token, {ProWriteDisposition::progress, w.bytes.size(), 0}) == Status::ok);
    return w.bytes;
}
ProConnectionId logged(ProControl& c, bool drain_login = true) {
    ProConnectionId id{}; CHECK(c.transport_established(id) == Status::ok && id != 0);
    CHECK(snap(c).phase == ProControlPhase::transport_established && !snap(c).server_responsive);
    ProOperationToken token{}; CHECK(c.login(id, local_mac, "Local", kInitialProduct, token) == Status::ok);
    CHECK(flush_one(c, id).size() == 144);
    CHECK(snap(c).phase == ProControlPhase::login_sent && snap(c).login_fully_written && !snap(c).server_responsive);
    if (drain_login) {
        const auto e = drain(c); CHECK(e.size() == 1);
        CHECK(std::get<ProOutcome>(e[0]).kind == ProOperationKind::login && std::get<ProOutcome>(e[0]).status == Status::ok);
    }
    return id;
}
ProBytes bssid() { return {6, 2, 0x4d, 0x48, 0, 0, 9}; }
ProBytes peer_wire(const PeerConfig& p) {
    ProBytes b(139, 0); b[0] = 2;
    CHECK(p.nickname.size() <= 128);
    std::copy(p.nickname.begin(), p.nickname.end(), b.begin() + 1);
    std::copy(p.mac.begin(), p.mac.end(), b.begin() + 129);
    std::copy(p.ipv4.begin(), p.ipv4.end(), b.begin() + 135); return b;
}
ProBytes scan_wire(std::uint32_t n = 0, std::uint8_t bssid_last = 9) {
    GroupName g{}; CHECK(format_room({kInitialProduct, RoomFamily::q, n}, g) == Status::ok);
    ProBytes b{4}; b.insert(b.end(), g.begin(), g.end());
    b.insert(b.end(), {2, 0x4d, 0x48, 0, 0, bssid_last}); return b;
}
void begin_scan(ProControl& c, ProConnectionId id, ProOperationToken& t) {
    CHECK(c.scan(id, t) == Status::ok); CHECK(flush_one(c, id) == ProBytes{4});
}
void begin_join(ProControl& c, ProConnectionId id, ProOperationToken& t, MembershipGeneration g = 1) {
    CHECK(c.join(id, room, g, t) == Status::ok); CHECK(flush_one(c, id).size() == 9);
}
void joined(ProControl& c, ProConnectionId id, MembershipGeneration g = 1) {
    ProOperationToken t; begin_join(c, id, t, g);
    CHECK(c.receive(id, input(bssid())) == Status::ok);
    CHECK(snap(c).phase == ProControlPhase::backend_joined && snap(c).server_responsive);
    drain(c);
}
void writes_and_login() {
    ProControl c; ProConnectionId id{}; ProOperationToken t{};
    CHECK(c.transport_established(id) == Status::ok);
    CHECK(!snap(c).login_fully_written && !snap(c).pending);
    CHECK(c.scan(id, t) == Status::invalid_state);
    CHECK(c.login(id, local_mac, "", kInitialProduct, t) == Status::invalid_nickname);
    CHECK(snap(c).phase == ProControlPhase::transport_established && !snap(c).pending);
    CHECK(c.login(id, local_mac, "Local", kInitialProduct, t) == Status::ok);
    CHECK(snap(c).phase == ProControlPhase::login_queued && snap(c).queued_bytes == 144);
    CHECK(c.receive(id, input(ProBytes{5})) == Status::invalid_state);
    auto w = pending(c, id); const auto original = w;
    CHECK(c.report_write(w.token, {ProWriteDisposition::would_block, 0, 0}) == Status::would_block);
    CHECK(c.report_write(w.token, {ProWriteDisposition::progress, 0, 0}) == Status::would_block);
    CHECK(c.report_write(w.token, {ProWriteDisposition::progress, 145, 0}) == Status::invalid_argument);
    CHECK(c.report_write(w.token, {ProWriteDisposition::would_block, 1, 0}) == Status::invalid_argument);
    CHECK(c.report_write(w.token, {static_cast<ProWriteDisposition>(99), 0, 0}) == Status::invalid_argument);
    CHECK(c.report_write(w.token, {ProWriteDisposition::progress, 143, 0}) == Status::ok);
    CHECK(snap(c).phase == ProControlPhase::login_queued && snap(c).queued_bytes == 1 && drain(c).empty());
    CHECK(c.report_write(w.token, {ProWriteDisposition::progress, 1, 0}) == Status::stale_operation);
    w = pending(c, id); CHECK(w.token.offset == 143 && w.bytes == ProBytes{'1'});
    CHECK(c.report_write(w.token, {ProWriteDisposition::progress, 1, 7}) == Status::invalid_argument);
    CHECK(c.report_write(w.token, {ProWriteDisposition::progress, 1, 0}) == Status::ok);
    CHECK(snap(c).phase == ProControlPhase::login_sent && !snap(c).server_responsive);
    auto e = drain(c); CHECK(e.size() == 1 && std::get<ProOutcome>(e[0]).token.operation == t.operation);
    CHECK(std::get<ProOutcome>(e[0]).status == Status::ok);
    CHECK(c.report_write(w.token, {ProWriteDisposition::progress, 1, 0}) == Status::stale_operation);
    CHECK(c.pending_write(id, w) == Status::would_block && drain(c).empty());
    ProBytes golden; CHECK(encode_pro_login(local_mac, "Local", kInitialProduct, golden) == Status::ok);
    ProBytes sent(original.bytes.begin(), original.bytes.begin() + 143); sent.insert(sent.end(), w.bytes.begin(), w.bytes.end());
    CHECK(sent == golden); // No duplicate prefix after would-block/replayed completion.
    ProControl cancelled; ProConnectionId cid{}; CHECK(cancelled.transport_established(cid) == Status::ok);
    CHECK(cancelled.login(cid, local_mac, "L", kInitialProduct, t) == Status::ok);
    w = pending(cancelled, cid);
    CHECK(cancelled.report_write(w.token, {ProWriteDisposition::progress, 20, 0}) == Status::ok);
    w = pending(cancelled, cid); CHECK(w.bytes.size() == 124);
    CHECK(cancelled.cancel(t) == Status::ok && snap(cancelled).queued_bytes == 0);
    CHECK(snap(cancelled).requires_connection_reset && !snap(cancelled).login_fully_written);
    CHECK(cancelled.report_write(w.token, {ProWriteDisposition::progress, 124, 0}) == Status::invalid_state);
    CHECK(cancelled.reset_connection() == Status::ok);
    const auto newer = logged(cancelled, false); CHECK(newer != cid);
    CHECK(cancelled.report_write(w.token, {ProWriteDisposition::progress, 124, 0}) == Status::stale_operation);
    e = drain(cancelled); CHECK(e.size() == 2 && std::get<ProOutcome>(e[0]).status == Status::cancelled);
    CHECK(std::get<ProOutcome>(e[1]).status == Status::ok);
}
void scans() {
    ProControl c; auto id = logged(c); ProOperationToken t{};
    begin_scan(c, id, t);
    CHECK(c.receive(id, input(ProBytes{5})) == Status::ok);
    CHECK(snap(c).phase == ProControlPhase::server_responsive && snap(c).scan_results.empty());
    CHECK(drain(c).size() == 1);
    begin_scan(c, id, t);
    auto a = scan_wire(); auto b = scan_wire(0, 10); auto unrelated = scan_wire(1); unrelated[1] = '!';
    ProBytes wire = a; wire.insert(wire.end(), a.begin(), a.end()); wire.insert(wire.end(), b.begin(), b.end());
    wire.insert(wire.end(), unrelated.begin(), unrelated.end());
    CHECK(c.receive(id, input(wire)) == Status::ok);
    CHECK(snap(c).scan_results.empty() && drain(c).empty());
    CHECK(c.receive(id, input(ProBytes{5})) == Status::ok);
    auto s = snap(c); CHECK(s.scan_results.size() == 3);
    CHECK(s.scan_results[0].supported_room && s.scan_results[0].supported_room->index == 0);
    CHECK(s.scan_results[1].wire.bssid[5] == 10 && !s.scan_results[2].supported_room);
    s.scan_results.clear(); CHECK(snap(c).scan_results.size() == 3); drain(c);
    begin_scan(c, id, t); CHECK(c.receive(id, input(a)) == Status::ok);
    CHECK(snap(c).scan_results.size() == 3); // Retain last completed publication during refresh.
    CHECK(c.cancel(t) == Status::ok && snap(c).requires_connection_reset);
    CHECK(c.receive(id, input(ProBytes{5})) == Status::invalid_state);
    CHECK(c.scan(id, t) == Status::invalid_state);
    auto e = drain(c); CHECK(e.size() == 1 && std::get<ProOutcome>(e[0]).status == Status::cancelled);
    CHECK(c.cancel(t) == Status::stale_operation && drain(c).empty());
    CHECK(c.reset_connection() == Status::ok); auto next = logged(c);
    CHECK(next != id && c.receive(id, input(ProBytes{5})) == Status::stale_operation);
    CHECK(c.cancel(t) == Status::stale_operation);
    ProControl early; auto eid = logged(early);
    CHECK(early.scan(eid, t) == Status::ok); // Request not yet written.
    CHECK(early.receive(eid, input(ProBytes{5})) == Status::invalid_state);
    CHECK(snap(early).phase == ProControlPhase::failed && snap(early).requires_connection_reset);
    CHECK(std::get<ProOutcome>(drain(early)[0]).status == Status::invalid_state);
}
void memberships_and_lifetime() {
    ProControl c; auto id = logged(c); ProOperationToken t{};
    CHECK(c.join(id, room, 0, t) == Status::invalid_argument && !snap(c).pending);
    begin_join(c, id, t, 42);
    auto peer = peer_wire({remote_mac, remote_ip, "Remote"});
    ProBytes wire = peer; wire.insert(wire.end(), peer.begin(), peer.end());
    const auto group = bssid(); wire.insert(wire.end(), group.begin(), group.end());
    CHECK(c.receive(id, input(wire)) == Status::ok);
    auto e = drain(c); CHECK(e.size() == 4);
    for (std::size_t i = 0; i < 3; ++i) {
        const auto& m = std::get<ProMembershipEvent>(e[i]);
        CHECK(m.token.connection == id && m.token.operation == t.operation && m.generation == 42);
    }
    CHECK(std::holds_alternative<ProPeerConnect>(std::get<ProMembershipEvent>(e[0]).record));
    CHECK(std::holds_alternative<ProConnectBssid>(std::get<ProMembershipEvent>(e[2]).record));
    CHECK(std::get<ProOutcome>(e[3]).kind == ProOperationKind::join && std::get<ProOutcome>(e[3]).status == Status::ok);
    CHECK(snap(c).membership_generation == 42 && snap(c).bssid && snap(c).bssid->back() == 9);
    CHECK(c.scan(id, t) == Status::invalid_state && c.join(id, room, 43, t) == Status::invalid_state);
    CHECK(c.leave(id, t) == Status::ok);
    CHECK(snap(c).phase == ProControlPhase::leaving && snap(c).membership_generation == 0);
    e = drain(c); CHECK(e.size() == 1 && std::get<ProMembershipInvalidated>(e[0]).generation == 42);
    CHECK(c.receive(id, input(peer)) == Status::invalid_state);
    CHECK(flush_one(c, id) == ProBytes{3});
    CHECK(snap(c).phase == ProControlPhase::disconnected && snap(c).requires_connection_reset);
    e = drain(c); CHECK(e.size() == 1 && std::get<ProOutcome>(e[0]).kind == ProOperationKind::leave);
    CHECK(c.transport_established(id) == Status::invalid_state); // No invented leave ACK.
    CHECK(c.advance_time(50000) == Status::ok && drain(c).empty());
    CHECK(c.reset_connection() == Status::ok); id = logged(c);
    begin_join(c, id, t); auto old_write = ProWriteToken{id, 1, 0};
    CHECK(c.cancel(t) == Status::ok);
    CHECK(c.receive(id, input(group)) == Status::invalid_state && !snap(c).bssid);
    e = drain(c); CHECK(e.size() == 2 && std::get<ProOutcome>(e[0]).status == Status::cancelled);
    CHECK(std::get<ProMembershipInvalidated>(e[1]).reason == Status::cancelled);
    CHECK(c.reset_connection() == Status::ok); auto newer = logged(c);
    CHECK(c.report_write(old_write, {ProWriteDisposition::progress, 1, 0}) == Status::stale_operation);
    CHECK(c.receive(id, input(group)) == Status::stale_operation);
    CHECK(c.receive(newer, input(group)) == Status::invalid_state); // Unsolicited BSSID fails closed.
    CHECK(snap(c).phase == ProControlPhase::failed && !snap(c).bssid);
    ProControl bad; auto bid = logged(bad); begin_join(bad, bid, t);
    CHECK(bad.receive(bid, input(ProBytes{6, 0, 0, 0, 0, 0, 0})) == Status::invalid_state);
    CHECK(snap(bad).membership_generation == 0 && drain(bad).size() == 2);
    ProControl duplicate; auto did = logged(duplicate); joined(duplicate, did);
    CHECK(duplicate.receive(did, input(group)) == Status::invalid_state);
    CHECK(snap(duplicate).phase == ProControlPhase::failed && drain(duplicate).size() == 1);
}
void clock_and_failures() {
    ProControl c; auto id = logged(c);
    for (ProTimeMs now = 2000; now <= 20000; now += 2000) {
        CHECK(c.advance_time(now) == Status::ok);
        CHECK(flush_one(c, id) == ProBytes{0});
        CHECK(!snap(c).server_responsive && snap(c).phase == ProControlPhase::login_sent);
    } // No pong and no inferred heartbeat failure.
    CHECK(c.advance_time(19999) == Status::invalid_argument && snap(c).now_ms == 20000);
    ProOperationToken t; CHECK(c.join(id, room, 1, t) == Status::ok);
    auto w = pending(c, id); CHECK(c.report_write(w.token, {ProWriteDisposition::progress, 4, 0}) == Status::ok);
    CHECK(c.advance_time(22000) == Status::ok && snap(c).queued_records == 2);
    w = pending(c, id); CHECK(w.token.offset == 4 && w.bytes.size() == 5);
    CHECK(flush_one(c, id) == w.bytes && flush_one(c, id) == ProBytes{0}); // Entire CONNECT suffix before PING.
    CHECK(c.advance_time(24999) == Status::ok && snap(c).phase == ProControlPhase::join_pending);
    CHECK(c.advance_time(25000) == Status::ok && snap(c).last_failure == Status::timeout);
    auto e = drain(c); CHECK(e.size() == 2 && std::get<ProOutcome>(e[0]).status == Status::timeout);
    CHECK(c.advance_time(50000) == Status::ok && drain(c).empty());
    CHECK(c.transport_failed(id, 55) == Status::invalid_state);
    for (bool queued : {false, true}) {
        ProControl prelogin; ProConnectionId p{}; CHECK(prelogin.transport_established(p) == Status::ok);
        if (queued) { CHECK(prelogin.login(p, local_mac, "L", kInitialProduct, t) == Status::ok); flush_one(prelogin, p); }
        if (!queued) {
            CHECK(prelogin.advance_time(4999) == Status::ok && snap(prelogin).phase == ProControlPhase::transport_established);
            CHECK(prelogin.advance_time(5000) == Status::ok && snap(prelogin).last_failure == Status::timeout);
            CHECK(drain(prelogin).empty()); // No operation existed.
        } else {
            drain(prelogin); begin_scan(prelogin, p, t);
            CHECK(prelogin.advance_time(4999) == Status::ok && snap(prelogin).phase == ProControlPhase::scan_pending);
            CHECK(prelogin.advance_time(5000) == Status::ok && snap(prelogin).last_failure == Status::timeout);
            CHECK(drain(prelogin).size() == 1);
        }
    }
    ProControlOptions opts; opts.write_timeout_ms = 10; opts.login_timeout_ms = 100;
    ProControl blocked(opts); ProConnectionId b{}; CHECK(blocked.transport_established(b) == Status::ok);
    CHECK(blocked.login(b, local_mac, "L", kInitialProduct, t) == Status::ok);
    w = pending(blocked, b); CHECK(blocked.report_write(w.token, {ProWriteDisposition::progress, 1, 0}) == Status::ok);
    CHECK(blocked.advance_time(9) == Status::ok && snap(blocked).queued_bytes == 143);
    CHECK(blocked.advance_time(10) == Status::ok && snap(blocked).last_failure == Status::timeout);
    CHECK(drain(blocked).size() == 1 && snap(blocked).queued_bytes == 0);
    ProControl lost; auto lid = logged(lost); begin_join(lost, lid, t);
    CHECK(lost.transport_failed(lid, -54) == Status::ok);
    e = drain(lost); CHECK(e.size() == 2 && std::get<ProOutcome>(e[0]).transport_error == -54);
    CHECK(snap(lost).transport_error == -54 && snap(lost).last_failure == Status::transport_failure);
    CHECK(lost.cancel(t) == Status::stale_operation && drain(lost).empty());
    ProControl failed_write; ProConnectionId fid{}; CHECK(failed_write.transport_established(fid) == Status::ok);
    CHECK(failed_write.login(fid, local_mac, "L", kInitialProduct, t) == Status::ok); w = pending(failed_write, fid);
    CHECK(failed_write.report_write(w.token, {ProWriteDisposition::failure, 1, -1}) == Status::invalid_argument);
    CHECK(failed_write.report_write(w.token, {ProWriteDisposition::failure, 0, -32}) == Status::ok);
    e = drain(failed_write); CHECK(e.size() == 1 && std::get<ProOutcome>(e[0]).transport_error == -32);
    for (bool partial : {false, true}) {
        ProControl eof; auto eid = logged(eof); begin_scan(eof, eid, t);
        if (partial) CHECK(eof.receive(eid, input(ProBytes{4, 'M'})) == Status::ok);
        CHECK(eof.receive_eof(eid) == Status::ok);
        CHECK(snap(eof).last_failure == (partial ? Status::truncated : Status::transport_failure));
        CHECK(drain(eof).size() == 1 && eof.receive_eof(eid) == Status::invalid_state);
    }
    ProControl extreme; const auto max = std::numeric_limits<ProTimeMs>::max();
    CHECK(extreme.advance_time(max - 5) == Status::ok); ProConnectionId xid{};
    CHECK(extreme.transport_established(xid) == Status::ok);
    CHECK(extreme.advance_time(max) == Status::ok && snap(extreme).phase == ProControlPhase::transport_established);
    CHECK(extreme.advance_time(0) == Status::invalid_argument);
}
void limits_and_atomicity() {
    ProControl null_input; const auto nid = logged(null_input);
    CHECK(null_input.receive(nid, {nullptr, 1}) == Status::invalid_argument);
    CHECK(snap(null_input).phase == ProControlPhase::login_sent && !snap(null_input).requires_connection_reset);
    ProControlOptions opt; opt.outbound_bytes = 143; ProControl small(opt); ProConnectionId id{}; ProOperationToken t{99, 99};
    CHECK(small.transport_established(id) == Status::ok);
    CHECK(small.login(id, local_mac, "L", kInitialProduct, t) == Status::capacity_reached);
    CHECK(t.connection == 99 && snap(small).queued_bytes == 0 && !snap(small).pending);
    opt = {}; opt.outbound_records = 1; ProControl one(opt); id = logged(one);
    CHECK(one.advance_time(2000) == Status::ok);
    CHECK(one.scan(id, t) == Status::capacity_reached && !snap(one).pending);
    CHECK(flush_one(one, id) == ProBytes{0}); begin_scan(one, id, t);
    CHECK(one.cancel(t) == Status::ok && snap(one).queued_records == 0);
    opt = {}; opt.scan_results = 1; ProControl scans(opt); id = logged(scans); begin_scan(scans, id, t);
    auto a = scan_wire(); CHECK(scans.receive(id, input(a)) == Status::ok);
    CHECK(scans.receive(id, input(a)) == Status::ok); // Exact duplicate does not consume capacity.
    CHECK(scans.receive(id, input(scan_wire(1))) == Status::capacity_reached);
    CHECK(scans.cancel(t) == Status::ok && snap(scans).scan_results.empty());
    CHECK(scans.reset_connection() == Status::ok); drain(scans); id = logged(scans); begin_scan(scans, id, t);
    CHECK(scans.receive(id, input(a)) == Status::ok);
    CHECK(scans.receive(id, input(ProBytes{5})) == Status::ok && snap(scans).scan_results.size() == 1);
    opt = {}; opt.events = 4; ProControl events(opt); id = logged(events, false);
    ProBytes chat(193, 0); chat[0] = 7; chat[1] = 'H';
    CHECK(events.receive(id, input(chat)) == Status::ok); // Two ordinary events fill nonreserved quota.
    CHECK(events.scan(id, t) == Status::capacity_reached && !snap(events).pending);
    CHECK(events.receive(id, input(chat)) == Status::capacity_reached && snap(events).phase == ProControlPhase::login_sent);
    CHECK(drain(events).size() == 2);
    CHECK(events.receive(id, input(chat)) == Status::ok); drain(events);
    begin_join(events, id, t); CHECK(events.receive(id, input(chat)) == Status::ok);
    CHECK(events.receive(id, input(chat)) == Status::ok);
    CHECK(events.cancel(t) == Status::ok); // Terminal outcome + invalidation have reserved capacity.
    CHECK(drain(events).size() == 4 && snap(events).phase == ProControlPhase::cancelled);
    CHECK(events.reset_connection() == Status::ok); id = logged(events);
    begin_scan(events, id, t); ProBytes good_bad = scan_wire(); good_bad.insert(good_bad.end(), {5, 6, 2, 0, 0, 0, 0, 9});
    CHECK(events.receive(id, input(good_bad)) == Status::invalid_state);
    CHECK(snap(events).scan_results.empty() && !snap(events).server_responsive);
    auto e = drain(events); CHECK(e.size() == 1 && std::get<ProOutcome>(e[0]).status == Status::invalid_state);
    // Event-capacity rollback must restore parser fragments too: retry identical completion bytes.
    ProControl retry(opt); auto rid = logged(retry); begin_join(retry, rid, t);
    const auto bs = bssid();
    CHECK(retry.receive(rid, input(chat)) == Status::ok);
    CHECK(retry.receive(rid, {bs.data(), 3}) == Status::ok);
    CHECK(retry.receive(rid, {bs.data() + 3, bs.size() - 3}) == Status::capacity_reached);
    CHECK(snap(retry).phase == ProControlPhase::join_pending && !snap(retry).bssid);
    CHECK(drain(retry).size() == 1);
    CHECK(retry.receive(rid, {bs.data() + 3, bs.size() - 3}) == Status::ok && drain(retry).size() == 2);
    // Reset retains already published events; it does not silently drop outcomes.
    CHECK(retry.reset_connection() == Status::ok); e = drain(retry);
    CHECK(e.size() == 1 && std::holds_alternative<ProMembershipInvalidated>(e[0]));
    ProControl unknown; auto uid = logged(unknown); begin_scan(unknown, uid, t);
    CHECK(unknown.receive(uid, input(ProBytes{5, 0})) == Status::unsupported_opcode);
    CHECK(snap(unknown).phase == ProControlPhase::failed && !snap(unknown).server_responsive);
    e = drain(unknown); CHECK(e.size() == 1 && std::get<ProOutcome>(e[0]).status == Status::unsupported_opcode);
    ProControl reset; auto reset_id = logged(reset); begin_join(reset, reset_id, t);
    CHECK(reset.reset_connection() == Status::ok && snap(reset).phase == ProControlPhase::disconnected);
    e = drain(reset); CHECK(e.size() == 2 && std::get<ProOutcome>(e[0]).status == Status::cancelled);
    CHECK(reset.receive(reset_id, input(bssid())) == Status::invalid_state && !snap(reset).bssid);
    for (const auto field : {0, 1, 2, 3, 4, 5, 6, 7}) {
        opt = {};
        switch (field) {
        case 0: opt.events = 3; break; case 1: opt.outbound_bytes = 1025; break;
        case 2: opt.scan_results = 65; break; case 3: opt.outbound_records = 17; break;
        case 4: opt.heartbeat_ms = 0; break; case 5: opt.parser.events = 65; break;
        case 6: opt.parser.feed_bytes = 0; break; case 7: opt.login_timeout_ms = 0; break;
        }
        ProControl invalid(opt); ProConnectionId unchanged = 99;
        CHECK(invalid.transport_established(unchanged) == Status::invalid_argument && unchanged == 99);
        CHECK(snap(invalid).phase == ProControlPhase::disconnected);
    }
}
// Test-only coordinator policy: a unique active remote IPv4 is required for removal.
Status resolve_disconnect(const PeerSnapshot& snapshot, const Ipv4Address& ip, MacAddress& out) {
    std::size_t count = 0; MacAddress found{};
    for (const auto& peer : snapshot.peers) if (!peer.local && peer.peer.ipv4 == ip) { ++count; found = peer.peer.mac; }
    if (count == 0) return Status::not_found;
    if (count != 1) return Status::endpoint_conflict;
    out = found; return Status::ok;
}
struct Consumer {
    PeerRegistry& registry; ProConnectionId connection; MembershipGeneration generation;
    Status apply(const ProControlEvent& event) {
        if (const auto* m = std::get_if<ProMembershipEvent>(&event)) {
            if (m->token.connection != connection || m->generation != generation) return Status::stale_generation;
            if (const auto* p = std::get_if<ProPeerConnect>(&m->record)) return registry.connect(generation, p->peer);
            if (const auto* p = std::get_if<ProPeerDisconnect>(&m->record)) {
                PeerSnapshot s; const auto status = registry.snapshot(s); if (status != Status::ok) return status;
                MacAddress mac{}; const auto resolved = resolve_disconnect(s, p->ipv4, mac);
                return resolved == Status::ok ? registry.remove(generation, mac) : resolved;
            }
            return Status::ok; // BSSID is metadata; never a participant/leader assignment.
        }
        if (const auto* m = std::get_if<ProMembershipInvalidated>(&event)) {
            if (m->token.connection != connection || m->generation != generation) return Status::stale_generation;
            return registry.leave(generation);
        }
        return Status::ok;
    }
};
void registry_boundary() {
    auto local = local_peer; local.nickname = "Local";
    std::unique_ptr<PeerRegistry> registry; CHECK(PeerRegistry::create(local, registry) == Status::ok);
    MembershipGeneration gen{}; CHECK(registry->begin_membership(gen) == Status::ok);
    ProControl c; auto id = logged(c); ProOperationToken t{}; begin_join(c, id, t, gen);
    Consumer consumer{*registry, id, gen};
    const PeerConfig remote{remote_mac, remote_ip, "Remote"};
    const auto send = [&](const PeerConfig& p) {
        CHECK(c.receive(id, input(peer_wire(p))) == Status::ok); auto e = drain(c); CHECK(e.size() == 1);
        return consumer.apply(e[0]);
    };
    CHECK(send(remote) == Status::ok && send(remote) == Status::ok);
    auto conflict = remote; conflict.nickname = "Changed"; CHECK(send(conflict) == Status::identity_conflict);
    conflict = remote; conflict.mac[0] = 4; CHECK(send(conflict) == Status::mac_collision);
    conflict = remote; conflict.mac[5] = 3; CHECK(send(conflict) == Status::endpoint_conflict);
    CHECK(send(local) == Status::local_identity);
    conflict.ipv4[3] = 3; CHECK(send(conflict) == Status::ok);
    conflict.mac[5] = 4; conflict.ipv4[3] = 4; CHECK(send(conflict) == Status::ok);
    PeerSnapshot before; CHECK(registry->snapshot(before) == Status::ok && before.peers.size() == 4);
    conflict.mac[5] = 5; conflict.ipv4[3] = 5; CHECK(send(conflict) == Status::capacity_reached);
    CHECK(c.receive(id, input(bssid())) == Status::ok); auto e = drain(c); CHECK(e.size() == 2);
    CHECK(consumer.apply(e[0]) == Status::ok);
    PeerSnapshot after; CHECK(registry->snapshot(after) == Status::ok && test::same_snapshot(before, after));
    auto stale = std::get<ProMembershipEvent>(e[0]); ++stale.generation;
    CHECK(consumer.apply(stale) == Status::stale_generation); --stale.generation; ++stale.token.connection;
    CHECK(consumer.apply(stale) == Status::stale_generation);
    CHECK(c.receive(id, input(ProBytes{3, 192, 168, 1, 99})) == Status::ok);
    CHECK(consumer.apply(drain(c)[0]) == Status::not_found);
    CHECK(registry->snapshot(after) == Status::ok && test::same_snapshot(before, after));
    auto ambiguous = before; ambiguous.peers[2].peer.ipv4 = remote_ip; MacAddress unchanged{9, 9, 9, 9, 9, 9};
    CHECK(resolve_disconnect(ambiguous, remote_ip, unchanged) == Status::endpoint_conflict && unchanged[0] == 9);
    CHECK(registry->snapshot(after) == Status::ok && test::same_snapshot(before, after));
    CHECK(c.receive(id, input(ProBytes{3, 192, 168, 1, 2})) == Status::ok);
    CHECK(consumer.apply(drain(c)[0]) == Status::ok);
    CHECK(registry->snapshot(after) == Status::ok && after.peers.size() == 3 && after.retiring.size() == 1);
    CHECK(c.leave(id, t) == Status::ok); CHECK(consumer.apply(drain(c)[0]) == Status::ok);
    CHECK(!registry->membership_active() && registry->generation() != gen);
}
void suite() { writes_and_login(); scans(); memberships_and_lifetime(); clock_and_failures(); limits_and_atomicity(); registry_boundary(); }
} // namespace
int main() { return test::run("pro_control", suite); }
