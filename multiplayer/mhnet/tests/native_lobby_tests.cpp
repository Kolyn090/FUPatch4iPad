// Stage 4C.3B: native lobby channel core. Bounded outbound/inbound queues, PeerTicket
// (generation + incarnation) validation against the Adapter, and the native receiveUDP semantics
// on offline fixtures. No sockets, owner threads or GameKit.
#include "mhnet/native_lobby.hpp"
#include "mhnet/identity.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <future>
#include <vector>

namespace mhnet::native {
struct NativeReceiveStatsTestAccess {
    static std::mutex& mutex(NativeReceiveStats& s) { return s.mutex_; }
    static NativeReceiveSnapshot& values(NativeReceiveStats& s) { return s.values_; }
};
}
using namespace mhnet;
using namespace mhnet::native;
namespace {
class FakeClock final : public Clock {
public:
    std::atomic<std::uint64_t> now{1000};
    std::uint64_t now_ms() noexcept override { return now.load(); }
};
class FakeConfig final : public ConfigSource {
public:
    NativeConfig value{};
    FakeConfig() {
        value.lan.local = {192,168,1,20}; value.lan.server = {{192,168,1,10}, 27312};
        value.lan.peers[0] = {192,168,1,30}; value.lan.peer_count = 1;
        value.mac = {0x02,0x4d,0x48,0,0,1}; value.nickname = "Probe";
        value.hall.hall = 24000; CHECK(native_custom_descriptor(24000, value.hall.room));
        const char g[] = "MHP2Q000"; std::copy(g, g + 8, value.hall.group.begin());
    }
    ConfigStatus load(NativeConfig& out) override { out = value; return ConfigStatus::ok; }
};
const MacAddress kLocalMac{0x02,0x4d,0x48,0,0,1};
const MacAddress kPeerA{0x02,0x4d,0x48,0,0,2}, kPeerB{0x02,0x4d,0x48,0,0,3};

NativePeerAlias alias_of(const MacAddress& m) { NativePeerAlias a{}; CHECK(encode_unicast(m, a) == Status::ok); return a; }
BackendResult result(ResultKind k, std::uint64_t gen, std::initializer_list<MacAddress> remotes = {}) {
    BackendResult r; r.kind = k; r.generation = gen; for (const auto& m : remotes) r.remotes[r.remote_count++] = m; return r;
}
void enter(Adapter& a) {
    a.set_player_group(24000); a.set_match_online(true); a.set_first_match_making_flg(0); a.set_match_proc(kProcStart);
}
void cancel_wrapper(Adapter& a) {
    a.set_match_proc(kProcCancel); a.set_first_match_making_flg(kFlagCancelled); a.match_cancel(); a.set_force_disconnect_flg(false);
}
void confirm_leaves(Adapter& a) {
    Command c; while (a.take_command(c)) if (c.kind == CommandKind::leave) CHECK(a.deliver(result(ResultKind::closed, c.generation)) == Status::ok);
}
// A matched adapter (generation returned) with the given admitted remotes.
struct Matched {
    FakeClock clock; FakeConfig cfg; std::unique_ptr<Adapter> a; std::uint64_t gen{};
    explicit Matched(std::initializer_list<MacAddress> remotes = {kPeerA}) {
        a = std::make_unique<Adapter>(cfg, clock); a->authenticate_player(); CHECK(a->mode() == BackendMode::mhnet);
        start(remotes);
    }
    void start(std::initializer_list<MacAddress> remotes) {
        confirm_leaves(*a);
        enter(*a); Command c; CHECK(a->take_command(c) && c.kind == CommandKind::join); gen = c.generation;
        CHECK(a->deliver(result(ResultKind::joined, gen, remotes)) == Status::ok);
    }
    void end() { cancel_wrapper(*a); confirm_leaves(*a); }
};
std::vector<std::uint8_t> bytes(std::size_t n, std::uint8_t seed) {
    std::vector<std::uint8_t> v(n); for (std::size_t i = 0; i < n; ++i) v[i] = static_cast<std::uint8_t>(seed + i); return v;
}

// ============================================================================ outbound queue
void outbound_queue() {
    OutboundLobbyQueue q(3);
    CHECK(q.capacity() == 3);
    PeerTicket t{7, 1, kPeerA, false};
    auto d = bytes(40, 1);
    CHECK(q.push(t, d.data(), d.size(), 100) == OutboundLobbyQueue::Push::ok);
    std::fill(d.begin(), d.end(), 0xEE);                 // Caller's buffer released/reused: the queue owns a copy.
    auto e = std::make_unique<OutboundLobbyEntry>();
    CHECK(q.pop(*e) && e->size == 40 && e->bytes[0] == 1 && e->bytes[39] == 40);
    CHECK(e->destination.generation == 7 && e->destination.incarnation == 1 && e->destination.mac == kPeerA && e->enqueued_ms == 100);
    CHECK(!q.pop(*e));
    // FIFO, strictly increasing sequence, capacity and overflow (no eviction: the producer sees full).
    std::uint64_t last = e->sequence;
    for (std::uint8_t i = 0; i < 3; ++i) { auto x = bytes(8, i); CHECK(q.push(t, x.data(), x.size(), 0) == OutboundLobbyQueue::Push::ok); }
    auto x = bytes(8, 9);
    CHECK(q.push(t, x.data(), x.size(), 0) == OutboundLobbyQueue::Push::full);
    for (std::uint8_t i = 0; i < 3; ++i) { CHECK(q.pop(*e) && e->bytes[0] == i && e->sequence > last); last = e->sequence; }
    // Size limits: oversize and null-with-size are refused; exactly the limit is accepted.
    auto big = bytes(kLobbyEntryBytes + 1, 0);
    CHECK(q.push(t, big.data(), big.size(), 0) == OutboundLobbyQueue::Push::too_large);
    CHECK(q.push(t, nullptr, 4, 0) == OutboundLobbyQueue::Push::too_large);
    CHECK(q.push(t, big.data(), kLobbyEntryBytes, 0) == OutboundLobbyQueue::Push::ok);
    CHECK(q.pop(*e) && e->size == kLobbyEntryBytes && e->bytes[kLobbyEntryBytes - 1] == big[kLobbyEntryBytes - 1]);
    // Flush (generation end) and close (shutdown).
    CHECK(q.push(t, x.data(), 8, 0) == OutboundLobbyQueue::Push::ok && q.push(t, x.data(), 8, 0) == OutboundLobbyQueue::Push::ok);
    CHECK(q.flush() == 2 && !q.pop(*e));
    CHECK(q.push(t, x.data(), 8, 0) == OutboundLobbyQueue::Push::ok);
    q.close();
    CHECK(!q.pop(*e) && q.push(t, x.data(), 8, 0) == OutboundLobbyQueue::Push::closed);
    const auto s = q.stats();
    CHECK(s.pushed == 8 && s.popped == 5 && s.full == 1 && s.too_large == 2 && s.closed == 1 && s.flushed == 3);
    CHECK(s.depth == 0 && s.high_water == 3);
    OutboundLobbyQueue zero(0); CHECK(zero.capacity() == 1);   // Never zero-capacity.
}

// ============================================================================ inbound queue
void inbound_queue_overflow_policy() {
    InboundLobbyQueue q(4);
    const PeerTicket t{3, 2, kPeerA, false};
    auto push = [&](std::uint8_t tag, bool critical) { auto d = bytes(4, tag); return q.push(t, kLobbyPort, critical, d.data(), d.size()); };
    auto e = std::make_unique<InboundLobbyEntry>();
    // [C1 N2 C3 N4] full; a new normal evicts the OLDEST non-critical (N2), keeping order.
    CHECK(push(1, true) == InboundLobbyQueue::Push::ok && push(2, false) == InboundLobbyQueue::Push::ok);
    CHECK(push(3, true) == InboundLobbyQueue::Push::ok && push(4, false) == InboundLobbyQueue::Push::ok);
    CHECK(push(5, false) == InboundLobbyQueue::Push::evicted_oldest_normal);
    // A critical arrival also evicts a normal one (N4), never a critical one.
    CHECK(push(6, true) == InboundLobbyQueue::Push::evicted_oldest_normal);
    // [C1 C3 N5 C6] -> N5 evicted by the next one.
    CHECK(push(7, true) == InboundLobbyQueue::Push::evicted_oldest_normal);
    // [C1 C3 C6 C7]: every entry critical; incoming datagrams (critical or not) are dropped.
    CHECK(push(8, false) == InboundLobbyQueue::Push::dropped_full_critical);
    CHECK(push(9, true) == InboundLobbyQueue::Push::dropped_full_critical);
    std::vector<int> order;
    while (q.pop(*e)) { order.push_back(e->bytes[0]); CHECK(e->critical && e->port == kLobbyPort && e->size == 4); }
    CHECK((order == std::vector<int>{1, 3, 6, 7}));
    const auto s = q.stats();
    CHECK(s.evicted_normal == 3 && s.dropped_critical == 2 && s.pushed == 7 && s.popped == 4 && s.high_water == 4);
    // Wrap-around eviction with a non-zero head.
    CHECK(push(10, false) == InboundLobbyQueue::Push::ok && q.pop(*e));
    for (std::uint8_t i = 11; i < 15; ++i) CHECK(push(i, i % 2 == 0) == InboundLobbyQueue::Push::ok);   // 11N 12C 13N 14C
    CHECK(push(15, false) == InboundLobbyQueue::Push::evicted_oldest_normal);                           // evicts 11
    order.clear(); while (q.pop(*e)) order.push_back(e->bytes[0]);
    CHECK((order == std::vector<int>{12, 13, 14, 15}));
    auto big = bytes(kLobbyEntryBytes + 1, 0);
    CHECK(q.push(t, kLobbyPort, false, big.data(), big.size()) == InboundLobbyQueue::Push::too_large);
    CHECK(push(1, false) == InboundLobbyQueue::Push::ok && q.flush() == 1);
    q.close(); CHECK(push(1, true) == InboundLobbyQueue::Push::closed && !q.pop(*e));
}

// ============================================================================ tickets
void tickets_and_incarnations() {
    Matched m({kPeerA});
    PeerTicket a1, b, bc;
    CHECK(m.a->resolve_peer(alias_of(kPeerA), a1) && a1.generation == m.gen && a1.incarnation != 0 && !a1.broadcast);
    CHECK(!m.a->resolve_peer(alias_of(kPeerB), b));                    // Not admitted.
    CHECK(!m.a->resolve_peer(alias_of(kLocalMac), b));                 // Self is never a destination.
    NativePeerAlias junk{}; std::memcpy(junk.data(), "zz4d48000002", 12);
    CHECK(!m.a->resolve_peer(junk, b));                                 // Not hex.
    NativePeerAlias sentinel{}; std::memcpy(sentinel.data(), "XXXXXXXXXXXX", 12);
    CHECK(!m.a->resolve_peer(sentinel, b));                             // Broadcast sentinel is not a unicast alias.
    CHECK(m.a->broadcast_ticket(bc) && bc.broadcast && bc.incarnation == 0 && bc.generation == m.gen);
    CHECK(m.a->ticket_valid(a1) && m.a->ticket_valid(bc));
    // Roster grows: A keeps its incarnation; B gets a fresh one.
    CHECK(m.a->deliver(result(ResultKind::roster, m.gen, {kPeerA, kPeerB})) == Status::ok);
    PeerTicket a2; CHECK(m.a->resolve_peer(kPeerA, a2) && a2.incarnation == a1.incarnation && m.a->ticket_valid(a1));
    CHECK(m.a->resolve_peer(kPeerB, b) && b.incarnation != a1.incarnation);
    // A departs: its ticket is dead; A re-admitted in the same generation: new incarnation, old ticket still dead.
    CHECK(m.a->deliver(result(ResultKind::roster, m.gen, {kPeerB})) == Status::ok);
    CHECK(!m.a->ticket_valid(a1) && m.a->ticket_valid(b) && !m.a->resolve_peer(kPeerA, a2));
    CHECK(m.a->deliver(result(ResultKind::roster, m.gen, {kPeerB, kPeerA})) == Status::ok);
    PeerTicket a3; CHECK(m.a->resolve_peer(kPeerA, a3) && a3.incarnation != a1.incarnation && !m.a->ticket_valid(a1) && m.a->ticket_valid(a3));
    // Forged tickets: wrong generation or wrong incarnation.
    PeerTicket forged = a3; forged.generation += 1; CHECK(!m.a->ticket_valid(forged));
    forged = a3; forged.incarnation += 100; CHECK(!m.a->ticket_valid(forged));
    // Generation end: every ticket (broadcast included) is stale; the next session issues new ones.
    m.end();
    CHECK(!m.a->ticket_valid(a3) && !m.a->ticket_valid(b) && !m.a->ticket_valid(bc));
    CHECK(!m.a->broadcast_ticket(bc) && !m.a->resolve_peer(kPeerA, a2));
    const auto old_gen = m.gen;
    m.start({kPeerA});
    PeerTicket a4; CHECK(m.gen != old_gen && m.a->resolve_peer(kPeerA, a4) && a4.generation == m.gen && a4.incarnation != a3.incarnation);
    CHECK(!m.a->ticket_valid(a3) && m.a->ticket_valid(a4));
}

void tickets_require_matched_state() {
    FakeClock clock; FakeConfig cfg; Adapter a(cfg, clock);
    PeerTicket t;
    CHECK(!a.broadcast_ticket(t) && !a.resolve_peer(kPeerA, t));      // Undecided.
    a.authenticate_player();
    CHECK(!a.broadcast_ticket(t));                                      // Idle.
    enter(a); Command c; CHECK(a.take_command(c));
    CHECK(!a.broadcast_ticket(t));                                      // Pending.
    CHECK(a.deliver(result(ResultKind::joined, c.generation)) == Status::ok);
    CHECK(a.broadcast_ticket(t) && !a.resolve_peer(kPeerA, t));        // Stage 4D.3D: joined alone is matched; no peer yet.
    CHECK(a.deliver(result(ResultKind::roster, c.generation, {kPeerA})) == Status::ok);
    CHECK(a.broadcast_ticket(t) && a.resolve_peer(kPeerA, t));         // Matched.
}

// ============================================================================ native receive
void native_receive_semantics() {
    Matched m({kPeerA, kPeerB});
    InboundLobbyQueue q(8);
    CHECK(m.a->udp_open() == 1);
    NativeReceiveStats st;
    std::uint8_t buffer[64]; char sender[20]; unsigned short port = 0;
    // Empty queue: 0 (WOULD_BLOCK), nothing written.
    std::memset(buffer, 0xCC, sizeof buffer); std::memset(sender, 0xCC, sizeof sender);
    CHECK(deliver_native_receive(q, *m.a, buffer, 64, sender, &port, st) == 0 && st.snapshot().empty == 1);
    CHECK(buffer[0] == 0xCC && static_cast<unsigned char>(sender[0]) == 0xCC && port == 0);
    PeerTicket ta, tb; CHECK(m.a->resolve_peer(kPeerA, ta) && m.a->resolve_peer(kPeerB, tb));
    auto d = bytes(40, 1);
    CHECK(q.push(ta, kLobbyPort, false, d.data(), d.size()) == InboundLobbyQueue::Push::ok);
    // Invalid arguments: 0 and the entry is NOT consumed (defensive; the original would crash).
    CHECK(deliver_native_receive(q, *m.a, nullptr, 64, sender, &port, st) == 0);
    CHECK(deliver_native_receive(q, *m.a, buffer, 64, nullptr, &port, st) == 0);
    CHECK(deliver_native_receive(q, *m.a, buffer, 64, sender, nullptr, st) == 0);
    CHECK(deliver_native_receive(q, *m.a, buffer, 0, sender, &port, st) == 0);
    CHECK(deliver_native_receive(q, *m.a, buffer, -5, sender, &port, st) == 0);
    CHECK(st.snapshot().invalid_arguments == 5 && q.stats().depth == 1);
    // Exact delivery: n bytes, 16-byte sender alias (12 hex + 4 NUL), logical port; bytes after
    // the 16th are untouched.
    CHECK(deliver_native_receive(q, *m.a, buffer, 64, sender, &port, st) == 40);
    CHECK(std::memcmp(buffer, d.data(), 40) == 0 && buffer[40] == 0xCC && port == kLobbyPort);
    const auto aa = alias_of(kPeerA);
    CHECK(std::memcmp(sender, aa.data(), 16) == 0 && sender[12] == 0 && sender[15] == 0);
    CHECK(static_cast<unsigned char>(sender[16]) == 0xCC);
    // Truncation: min(size, maxLength) copied, remainder silently discarded, entry consumed.
    auto big = bytes(100, 7);
    CHECK(q.push(tb, 20001, false, big.data(), big.size()) == InboundLobbyQueue::Push::ok);
    std::memset(buffer, 0xCC, sizeof buffer);
    CHECK(deliver_native_receive(q, *m.a, buffer, 10, sender, &port, st) == 10);
    CHECK(std::memcmp(buffer, big.data(), 10) == 0 && buffer[10] == 0xCC && port == 20001 && st.snapshot().truncated == 1);
    CHECK(std::memcmp(sender, alias_of(kPeerB).data(), 16) == 0);
    CHECK(deliver_native_receive(q, *m.a, buffer, 64, sender, &port, st) == 0);      // Remainder not re-delivered.
    // Stale entries (departed peer, then old generation) are discarded before a valid one.
    CHECK(q.push(ta, kLobbyPort, false, d.data(), 4) == InboundLobbyQueue::Push::ok);
    CHECK(q.push(tb, kLobbyPort, false, big.data(), 6) == InboundLobbyQueue::Push::ok);
    CHECK(m.a->deliver(result(ResultKind::roster, m.gen, {kPeerB})) == Status::ok);  // A departs.
    CHECK(deliver_native_receive(q, *m.a, buffer, 64, sender, &port, st) == 6 && st.snapshot().stale == 1);
    CHECK(std::memcmp(sender, alias_of(kPeerB).data(), 16) == 0);
    CHECK(q.push(tb, kLobbyPort, false, big.data(), 6) == InboundLobbyQueue::Push::ok);
    m.end();
    CHECK(deliver_native_receive(q, *m.a, buffer, 64, sender, &port, st) == 0 && st.snapshot().stale == 2 && q.stats().depth == 0);
    CHECK(st.snapshot().delivered == 3);
}

void udp_epoch_close_reopen() {
    Matched m({kPeerA});
    InboundLobbyQueue q(8); m.a->configure_receive(q);
    CHECK(m.a->udp_open() == 1);
    ReceiveContext c; CHECK(m.a->receive_request(c)); CHECK(m.a->acknowledge_receive(c));
    const auto initial = c;
    CHECK(m.a->udp_open() == 2);
    ReceiveContext nested; CHECK(m.a->receive_request(nested));
    CHECK(same_receive_token(c.token, nested.token) && m.a->receive_ready(c));
    CHECK(m.a->udp_close() == 1 && m.a->receive_ready(c));
    auto d = bytes(40, 1);
    CHECK(m.a->admit_receive(c, c.peers[0], kLobbyPort, false, d.data(), d.size()) == InboundLobbyQueue::Push::ok);
    const auto closed = m.a->close_udp_transaction();
    CHECK(closed.references == 0 && closed.flushed == 1 && q.stats().depth == 0);
    CHECK(m.a->udp_open() == 1);
    CHECK(m.a->receive_request(c));
    CHECK(c.token.epoch == initial.token.epoch + 2);
    CHECK(!m.a->acknowledge_receive(initial));
    CHECK(m.a->admit_receive(initial, initial.peers[0], kLobbyPort, false, d.data(), d.size()) == InboundLobbyQueue::Push::udp_closed_epoch);
    CHECK(m.a->acknowledge_receive(c));
    CHECK(m.a->admit_receive(c, c.peers[0], kLobbyPort, false, d.data(), d.size()) == InboundLobbyQueue::Push::ok);
    CHECK(q.stats().depth == 1);
}

void receive_context_identity_and_generation() {
    Matched m({kPeerA, kPeerB}); InboundLobbyQueue q(8); m.a->configure_receive(q);
    CHECK(m.a->udp_open() == 1);
    ReceiveContext old; CHECK(m.a->receive_request(old) && m.a->acknowledge_receive(old));
    auto d = bytes(40, 7);
    CHECK(m.a->admit_receive(old, old.peers[0], kLobbyPort, false, d.data(), d.size()) == InboundPush::ok);
    CHECK(m.a->deliver(result(ResultKind::roster, m.gen, {kPeerB})) == Status::ok);
    CHECK(q.stats().depth == 0 && m.a->receive_flushed() == 1);
    CHECK(!m.a->receive_ready(old));
    CHECK(m.a->deliver(result(ResultKind::roster, m.gen, {kPeerA, kPeerB})) == Status::ok);
    ReceiveContext current; CHECK(m.a->receive_request(current));
    CHECK(current.peers[0].incarnation != old.peers[0].incarnation);
    CHECK(!m.a->acknowledge_receive(old) && m.a->acknowledge_receive(current));
    CHECK(m.a->admit_receive(current, old.peers[0], kLobbyPort, false, d.data(), d.size()) == InboundPush::udp_closed_epoch);
    // Defensive stale-delivery checks exercise raw queue entries independently of admission.
    CHECK(q.push(old.peers[0], kLobbyPort, false, d.data(), d.size(), current.token) == InboundPush::ok);
    CHECK(q.push(current.peers[0], kLobbyPort, false, d.data(), d.size(), old.token) == InboundPush::ok);
    NativeReceiveStats stats; std::uint8_t buffer[64]{}; char sender[16]{}; unsigned short port{};
    CHECK(deliver_native_receive(q, *m.a, buffer, 64, sender, &port, stats) == 0 && stats.snapshot().stale == 2);
    m.end(); m.start({kPeerA});
    ReceiveContext next; CHECK(m.a->receive_request(next));
    CHECK(next.token.generation != current.token.generation && next.token.epoch == current.token.epoch);
    CHECK(!m.a->acknowledge_receive(current) && m.a->acknowledge_receive(next));
    CHECK(m.a->admit_receive(current, current.peers[0], kLobbyPort, false, d.data(), d.size()) == InboundPush::udp_closed_epoch);
    CHECK(m.a->admit_receive(next, next.peers[0], kLobbyPort, false, d.data(), d.size()) == InboundPush::ok);
    m.a->disable_backend();
    CHECK(!m.a->receive_ready(next) && q.stats().depth == 0);
}

void receive_close_transactions() {
    // The two ordered schedules plus competing callers cover copy/close serialization. All
    // checks execute after joining: the existing CHECK counter is deliberately single-threaded.
    Matched m({kPeerA}); InboundLobbyQueue q(8); m.a->configure_receive(q);
    auto d = bytes(8192, 9); NativeReceiveStats stats;
    for (int schedule = 0; schedule < 3; ++schedule) {
        CHECK(m.a->udp_open() == 1);
        ReceiveContext c; CHECK(m.a->receive_request(c) && m.a->acknowledge_receive(c));
        CHECK(m.a->admit_receive(c, c.peers[0], kLobbyPort, false, d.data(), d.size()) == InboundPush::ok);
        std::uint8_t buffer[8192]; std::memset(buffer, 0xCC, sizeof buffer);
        char sender[16]; std::memset(sender, 0xCC, sizeof sender); unsigned short port = 77;
        int n = -1; UdpCloseResult closed;
        auto receive = [&] { n = m.a->deliver_receive(q, buffer, sizeof buffer, sender, &port, stats); };
        if (schedule == 0) { receive(); closed = m.a->close_udp_transaction(); }
        if (schedule == 1) { closed = m.a->close_udp_transaction(); receive(); }
        if (schedule == 2) {
            std::atomic<int> ready{0}; std::atomic<bool> go{false};
            std::thread receiver([&] { ++ready; while (!go.load()) std::this_thread::yield(); receive(); });
            std::thread closer([&] { ++ready; while (!go.load()) std::this_thread::yield(); closed = m.a->close_udp_transaction(); });
            while (ready.load() != 2) std::this_thread::yield(); go = true;
            receiver.join(); closer.join();
        }
        CHECK(closed.references == 0 && q.stats().depth == 0);
        CHECK((n == 8192 && closed.flushed == 0 && port == kLobbyPort && std::memcmp(buffer, d.data(), d.size()) == 0) ||
              (n == 0 && closed.flushed == 1 && port == 77 && buffer[0] == 0xCC && static_cast<unsigned char>(sender[0]) == 0xCC));
    }
    const auto qstats = q.stats(); CHECK(qstats.pushed == qstats.popped + qstats.flushed);
}

void receive_stats_concurrency() {
    Matched m({kPeerA});
    InboundLobbyQueue q(8);
    CHECK(m.a->udp_open() == 1);
    NativeReceiveStats st;
    std::atomic<bool> stop{false};
    std::vector<std::thread> writers;
    for (int i = 0; i < 4; ++i) writers.emplace_back([&] {
        std::uint8_t buffer[4]; char sender[16]; unsigned short port{};
        for (int n = 0; n < 2000; ++n)
            (void)m.a->deliver_receive(q, buffer, 4, sender, &port, st);
    });
    while (!stop.load()) {
        const auto s = st.snapshot();
        (void)s.delivered; (void)s.truncated; (void)s.empty;
        if (st.snapshot().empty + st.snapshot().invalid_arguments > 7000) break;
    }
    stop.store(true);
    for (auto& th : writers) th.join();
    const auto s = st.snapshot();
    CHECK(s.empty > 0);
}

// ============================================================================ concurrency
void concurrent_producers_consumer_and_close() {
    for (int round = 0; round < 4; ++round) {
        OutboundLobbyQueue q(16);
        std::atomic<bool> stop{false};
        std::atomic<unsigned long long> ok{0}, refused{0}, popped{0}, bad{0};
        const PeerTicket t{1, 1, kPeerA, false};
        std::vector<std::thread> producers;
        for (int p = 0; p < 3; ++p) producers.emplace_back([&, p] {
            std::vector<std::uint8_t> d(64, static_cast<std::uint8_t>(p));
            for (int i = 0; i < 4000; ++i) {
                d[1] = static_cast<std::uint8_t>(i);
                const auto r = q.push(t, d.data(), d.size(), 0);
                if (r == OutboundLobbyQueue::Push::ok) ++ok; else ++refused;
            }
        });
        std::thread consumer([&] {
            auto e = std::make_unique<OutboundLobbyEntry>();
            while (!stop) {
                if (q.pop(*e)) { ++popped; if (e->size != 64 || e->bytes[0] > 2 || e->bytes[2] != e->bytes[0]) ++bad; }
                else std::this_thread::yield();
            }
            while (q.pop(*e)) ++popped;
        });
        std::thread closer([&] { std::this_thread::sleep_for(std::chrono::milliseconds(2 + round)); q.close(); });
        for (auto& th : producers) th.join();
        closer.join(); stop = true; consumer.join();
        const auto s = q.stats();
        CHECK(bad == 0 && ok + refused == 12000);
        CHECK(s.pushed == ok && s.popped == popped && s.pushed == s.popped + s.flushed && s.depth == 0);
    }
    // Inbound: concurrent producer with eviction vs consumer through deliver_native_receive.
    Matched m({kPeerA});
    InboundLobbyQueue q(8);
    CHECK(m.a->udp_open() == 1);
    PeerTicket ta; CHECK(m.a->resolve_peer(kPeerA, ta));
    std::atomic<bool> done{false};
    std::atomic<unsigned long long> delivered{0};
    std::thread producer([&] {
        std::vector<std::uint8_t> d(32, 5);
        for (int i = 0; i < 20000; ++i) (void)q.push(ta, kLobbyPort, (i % 7) == 0, d.data(), d.size());
        done = true;
    });
    std::thread consumer([&] {
        NativeReceiveStats st; std::uint8_t buffer[64]; char sender[16]; unsigned short port;
        while (!done || q.stats().depth) {
            const int n = deliver_native_receive(q, *m.a, buffer, 64, sender, &port, st);
            if (n) { if (n != 32 || buffer[0] != 5) return; ++delivered; } else std::this_thread::yield();
        }
    });
    producer.join(); consumer.join();
    const auto s = q.stats();
    CHECK(s.popped == delivered && s.pushed == s.popped + s.evicted_normal + s.depth);
}

void controlled_counter_transaction() {
    NativeReceiveStats stats;
    std::unique_lock<std::mutex> writer(NativeReceiveStatsTestAccess::mutex(stats));
    NativeReceiveStatsTestAccess::values(stats).truncated = 1; // Pause between the two related updates.
    std::promise<void> started; auto begun = started.get_future();
    auto reader = std::async(std::launch::async, [&] { started.set_value(); return stats.snapshot(); });
    begun.wait();
    CHECK(reader.wait_for(std::chrono::milliseconds(20)) == std::future_status::timeout);
    NativeReceiveStatsTestAccess::values(stats).delivered = 1;
    writer.unlock();
    const auto snapshot = reader.get(); CHECK(snapshot.truncated == 1 && snapshot.delivered == 1);
}

void coherent_receive_ledger() {
    Matched m({kPeerA}); InboundLobbyQueue q(2); m.a->configure_receive(q);
    NativeReceiveStats stats; char sender[16]; unsigned short port{}; std::uint8_t buffer[8];
    CHECK(m.a->udp_open() == 1);
    CHECK(deliver_native_receive(q, *m.a, buffer, 8, sender, &port, stats) == 0);
    CHECK(m.a->receive_ledger(stats).receive.pending == 1);
    ReceiveContext c; CHECK(m.a->receive_request(c) && m.a->acknowledge_receive(c));
    auto data = bytes(40, 1);
    for (int i = 0; i < 3; ++i)
        CHECK(m.a->admit_receive(c, c.peers[0], kLobbyPort, false, data.data(), data.size()) ==
              (i == 2 ? InboundPush::evicted_oldest_normal : InboundPush::ok));
    auto check = [](const ReceiveLedgerSnapshot& l) {
        return l.queue.pushed == l.queue.depth + l.queue.evicted_normal + l.queue.flushed + l.queue.popped &&
            l.queue.popped == l.receive.delivered + l.receive.stale + l.receive.ref_zero_discard &&
            l.receive.truncated <= l.receive.delivered &&
            l.admission.attempts == l.admission.admitted + l.admission.closed_pending + l.admission.stale + l.admission.full + l.admission.invalid &&
            l.receive.stale == l.receive.stale_generation + l.receive.stale_incarnation + l.receive.stale_lifetime;
    };
    CHECK(check(m.a->receive_ledger(stats)));
    CHECK(deliver_native_receive(q, *m.a, buffer, 8, sender, &port, stats) == 8);
    auto l = m.a->receive_ledger(stats); CHECK(check(l) && l.receive.truncated == 1 && l.receive.delivered == 1 && l.queue.depth == 1);
    CHECK(deliver_native_receive(q, *m.a, nullptr, 8, sender, &port, stats) == 0);
    CHECK(m.a->receive_ledger(stats).queue.depth == 1);
    const auto close = m.a->close_udp_transaction(); CHECK(close.flushed == 1 && close.references == 0);
    CHECK(check(m.a->receive_ledger(stats)) && m.a->receive_ledger(stats).queue.depth == 0);
    std::atomic<bool> done{false}; std::atomic<bool> bad{false};
    std::thread producer([&] {
        for (int i = 0; i < 500; ++i) {
            m.a->udp_open(); ReceiveContext current;
            if (m.a->receive_request(current) && m.a->acknowledge_receive(current)) {
                for (int n = 0; n < 3; ++n) {
                    const auto admitted = m.a->admit_receive(current, current.peers[0], kLobbyPort, false, data.data(), data.size());
                    if (admitted != (n == 2 ? InboundPush::evicted_oldest_normal : InboundPush::ok)) bad = true;
                }
            }
            (void)m.a->deliver_receive(q, buffer, 8, sender, &port, stats);
            if (m.a->close_udp_transaction().flushed != 1) bad = true;
        }
        done = true;
    });
    do { if (!check(m.a->receive_ledger(stats))) bad = true; } while (!done.load());
    producer.join(); CHECK(!bad && check(m.a->receive_ledger(stats)));
    const auto complete = m.a->receive_ledger(stats);
    CHECK(complete.queue.evicted_normal == 501 && complete.receive.delivered == 501 && complete.lifetime_flushed == 501);
    // Partition actual Adapter refusal paths, not only successful queue operations.
    CHECK(m.a->admit_receive(c, c.peers[0], kLobbyPort, false, data.data(), data.size()) == InboundPush::udp_closed_epoch);
    CHECK(m.a->udp_open() == 1); ReceiveContext current;
    CHECK(m.a->receive_request(current) && m.a->acknowledge_receive(current));
    CHECK(m.a->admit_receive(c, c.peers[0], kLobbyPort, false, data.data(), data.size()) == InboundPush::udp_closed_epoch);
    auto oversized = bytes(kLobbyEntryBytes + 1, 0);
    CHECK(m.a->admit_receive(current, current.peers[0], kLobbyPort, false, oversized.data(), oversized.size()) == InboundPush::too_large);
    for (int i = 0; i < 2; ++i)
        CHECK(m.a->admit_receive(current, current.peers[0], kLobbyPort, true, data.data(), data.size()) == InboundPush::ok);
    CHECK(m.a->admit_receive(current, current.peers[0], kLobbyPort, true, data.data(), data.size()) == InboundPush::dropped_full_critical);
    const auto refused = m.a->receive_ledger(stats);
    CHECK(check(refused) && refused.admission.closed_pending == 1 && refused.admission.stale == 1 &&
          refused.admission.full == 1 && refused.admission.invalid == 1);
    CHECK(m.a->close_udp_transaction().flushed == 2 && check(m.a->receive_ledger(stats)));
    // Standalone legacy residual queue: at most one entry per closed poll. The configured
    // final-close flush above remains mandatory and was not weakened to create these entries.
    Matched legacy({kPeerA}); InboundLobbyQueue residual(2); PeerTicket ticket; CHECK(legacy.a->resolve_peer(kPeerA, ticket));
    CHECK(residual.push(ticket, kLobbyPort, false, data.data(), data.size()) == InboundPush::ok);
    CHECK(residual.push(ticket, kLobbyPort, false, data.data(), data.size()) == InboundPush::ok);
    NativeReceiveStats residual_stats;
    CHECK(deliver_native_receive(residual, *legacy.a, buffer, 8, sender, &port, residual_stats) == 0 && residual.stats().depth == 1);
    CHECK(deliver_native_receive(residual, *legacy.a, buffer, 8, sender, &port, residual_stats) == 0 && residual.stats().depth == 0);
    CHECK(residual_stats.snapshot().ref_zero_discard == 2);
}


// ---------------------------------------------------------------- Stage 4E.3 identification gate
// Native-form datagram: BE32 prefix + records (30-byte header + body). 0x6004 header-only,
// 0x6005/0x6201 with the 208-byte D+B body. Destination alias at header +10.
std::vector<std::uint8_t> id_record(unsigned key, const MacAddress* to, std::size_t body) {
    std::vector<std::uint8_t> r(30 + body, 0);
    r[0] = 2; r[1] = 0x10; r[2] = static_cast<std::uint8_t>(key >> 8); r[3] = static_cast<std::uint8_t>(key);
    r[4] = static_cast<std::uint8_t>(body >> 8); r[5] = static_cast<std::uint8_t>(body); r[28] = r[29] = 255;
    NativePeerAlias a{};
    if (to) CHECK(encode_unicast(*to, a) == Status::ok); else CHECK(encode_broadcast(kBroadcastMac, a) == Status::ok);
    std::copy(a.begin(), a.end(), r.begin() + 10);
    return r;
}
std::vector<std::uint8_t> id_datagram(std::initializer_list<std::vector<std::uint8_t>> records) {
    std::vector<std::uint8_t> d{0, 0, 0, 1};
    for (const auto& r : records) d.insert(d.end(), r.begin(), r.end());
    return d;
}
std::vector<std::uint8_t> identify(const MacAddress& to) { return id_datagram({id_record(0x6005, &to, 208)}); }
std::vector<std::uint8_t> request(const MacAddress* to) { return id_datagram({id_record(0x6004, to, 0)}); }
std::vector<std::uint8_t> join() { return id_datagram({id_record(0x6201, nullptr, 208)}); }

struct GateHall {
    IdentifyReplyGate gate;
    std::uint64_t generation{7};
    std::vector<PeerTicket> peers;
    PeerTicket add(std::uint8_t last, std::uint32_t incarnation) {
        PeerTicket t; t.generation = generation; t.incarnation = incarnation; t.mac = {0x02,0x4d,0x48,0,0,last};
        peers.push_back(t); return t;
    }
    void drop(const MacAddress& mac) {
        peers.erase(std::remove_if(peers.begin(), peers.end(), [&](const PeerTicket& p) { return p.mac == mac; }), peers.end());
    }
    bool send(const std::vector<std::uint8_t>& d) {
        const bool ok = gate.outbound(generation, peers.data(), peers.size(), d.data(), d.size());
        if (ok) gate.transmitted(generation, d.data(), d.size());
        return ok;
    }
    void receive(const PeerTicket& from, const std::vector<std::uint8_t>& d) { gate.inbound(from, d.data(), d.size()); }
    // The native joiner's entry round (logs 4E.2): one 0x6005 per listed player, then 0x6201.
    std::size_t entry_round() {
        std::size_t sent = 0;
        for (const auto& p : peers) sent += send(identify(p.mac));
        CHECK(send(join()));
        return sent;
    }
};

void identify_gate_entry_by_hall_size() {
    for (std::uint8_t members = 1; members <= 3; ++members) {      // Two-, three- and four-hunter halls.
        GateHall h;
        for (std::uint8_t i = 0; i < members; ++i) h.add(static_cast<std::uint8_t>(0x10 + i), 1);
        CHECK(!h.gate.joined());
        CHECK(h.entry_round() == 0);                                  // Unsolicited announcements withheld.
        CHECK(h.gate.joined() && h.gate.stats().suppressed == members && h.gate.stats().answered == 0);
        CHECK(h.entry_round() == members);                            // Native resend after 0x6201: unchanged.
    }
}

void identify_gate_solicited_replies() {
    GateHall h; const auto a = h.add(0x10, 1), b = h.add(0x11, 1), c = h.add(0x12, 1);
    // Unicast and broadcast 0x6004 (a PSP answers the 6003 sender; a native joiner broadcasts).
    const auto local = MacAddress{0x02,0x4d,0x48,0,0,1};
    h.receive(a, request(&local)); h.receive(b, request(nullptr));
    CHECK(h.gate.stats().requests == 2);
    CHECK(h.send(identify(a.mac)) && h.send(identify(b.mac)));       // Legitimate replies pass before 0x6201.
    CHECK(!h.send(identify(a.mac)));                                  // One reply per request.
    CHECK(!h.send(identify(c.mac)));                                  // Never asked.
    CHECK(h.gate.stats().answered == 2 && h.gate.stats().suppressed == 2);
    // Two requests owe two replies; a datagram is decided as a whole and consumes nothing when refused.
    h.receive(a, id_datagram({id_record(0x6004, nullptr, 0), id_record(0x6004, nullptr, 0)}));
    CHECK(!h.send(id_datagram({id_record(0x6005, &a.mac, 208), id_record(0x6005, &c.mac, 208)})));
    CHECK(h.send(id_datagram({id_record(0x6005, &a.mac, 208), id_record(0x6005, &a.mac, 208)})));
    CHECK(!h.send(identify(a.mac)));
    // Records that are not identification replies are never held.
    CHECK(h.send(id_datagram({id_record(0x6003, nullptr, 0)})));
    CHECK(h.send(id_datagram({id_record(0x6101, nullptr, 188)})));
    // Only exact 0x6004 records owe a reply; a 0x6004 from a broadcast ticket is not a request.
    h.receive(a, id_datagram({id_record(0x6004, nullptr, 4)}));
    PeerTicket bcast; bcast.broadcast = true; bcast.generation = h.generation; h.receive(bcast, request(nullptr));
    CHECK(!h.send(identify(a.mac)));
    // After the local 0x6201, replies still consume their requests and announcements pass.
    h.receive(c, request(nullptr));
    CHECK(h.send(join()) && h.gate.joined());
    const auto answered = h.gate.stats().answered;
    CHECK(h.send(identify(c.mac)) && h.gate.stats().answered == answered + 1);
    CHECK(h.send(identify(a.mac)) && h.gate.stats().answered == answered + 1);
}

void identify_gate_departure_rejoin_generation() {
    GateHall h; const auto a = h.add(0x10, 1); h.add(0x11, 1);
    h.receive(a, request(nullptr));
    h.drop(a.mac);                                                    // Departure drops the owed reply.
    const auto a2 = h.add(0x10, 2);                                   // Same MAC re-admitted.
    CHECK(!h.send(identify(a2.mac)));
    h.receive(a, request(nullptr));                                   // A late request from the old incarnation...
    CHECK(!h.send(identify(a2.mac)));                                 // ...owes nothing to the new one.
    h.receive(a2, request(nullptr));
    h.receive(a, request(nullptr));                                   // A stale incarnation displaces, never adds.
    h.receive(a2, request(nullptr));
    CHECK(h.send(identify(a2.mac)) && !h.send(identify(a2.mac)));
    // A new session generation forgets requests and the local 0x6201.
    CHECK(h.send(join()) && h.gate.joined());
    h.receive(a2, request(nullptr));
    h.generation = 8; for (auto& p : h.peers) p.generation = 8;
    CHECK(!h.send(identify(a2.mac)) && !h.gate.joined());
    // Joining orders: the native hunter enters last (announces to everyone), first (nobody is
    // listed yet; later arrivals are announced after its 0x6201), or between.
    GateHall last; for (std::uint8_t i = 0; i < 3; ++i) last.add(static_cast<std::uint8_t>(0x20 + i), 1);
    CHECK(last.entry_round() == 0);
    GateHall first; CHECK(first.entry_round() == 0);
    for (std::uint8_t i = 0; i < 3; ++i) { const auto p = first.add(static_cast<std::uint8_t>(0x30 + i), 1); CHECK(first.send(identify(p.mac))); }
    GateHall middle; middle.add(0x40, 1);
    CHECK(middle.entry_round() == 0);
    for (std::uint8_t i = 1; i < 3; ++i) { const auto p = middle.add(static_cast<std::uint8_t>(0x40 + i), 1); CHECK(middle.send(identify(p.mac))); }
    // Malformed walks are left to the codec and outbound policy.
    std::vector<std::uint8_t> bad{0, 0, 0, 1, 2, 0x10, 0x60, 0x05};
    CHECK(last.gate.outbound(last.generation, last.peers.data(), last.peers.size(), bad.data(), bad.size()));
}

void suite() {
    controlled_counter_transaction();
    coherent_receive_ledger();
    outbound_queue();
    inbound_queue_overflow_policy();
    tickets_and_incarnations();
    tickets_require_matched_state();
    native_receive_semantics();
    udp_epoch_close_reopen();
    receive_context_identity_and_generation();
    receive_close_transactions();
    receive_stats_concurrency();
    concurrent_producers_consumer_and_close();
    identify_gate_entry_by_hall_size();
    identify_gate_solicited_replies();
    identify_gate_departure_rejoin_generation();
}
} // namespace

int main() { return test::run("native_lobby", suite); }
