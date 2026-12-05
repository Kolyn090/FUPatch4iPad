// Stage 4D.2C QuestNet transport: real-socket seams scripted in process (no network). Covers the
// TCP backend through Session/PtpTransport, partial reads/writes, the Session gameplay filter on
// both PTP and PDP 20001, accept identity checks, cleanup, and the native Tcp* slot contract.
#include "mhnet/ptp_socket.hpp"
#include "pdp_bridge_fixture.hpp"

#include <deque>
#include <map>
#include <cerrno>

using namespace mhnet;
using namespace bridge_test;
namespace {
using Bytes = TransportBytes;
const PeerConfig kLocal = peer(1, {10, 0, 0, 1});
const PeerConfig kRemote = peer(2, {10, 0, 0, 2});

struct FakeTcp final : PtpSocketSyscalls {
    int next{100};
    std::map<int, TransportEndpoint> bound, connected_to;
    std::map<int, Bytes> sent;
    std::map<int, std::deque<Bytes>> inbox;            // Empty Bytes in the queue = orderly EOF.
    std::map<int, int> fail_receive;
    std::deque<int> connect_results;                    // 0 pending, 1 done, -1 refused
    std::deque<std::pair<int, TransportEndpoint>> pending_accepts;
    std::size_t max_send{1 << 20}; bool send_blocked{};
    std::vector<int> listening, closed;
    PtpSocketCall open() noexcept override { return {next++, 0}; }
    PtpSocketCall configure(int) noexcept override { return {0, 0}; }
    PtpSocketCall bind(int fd, TransportEndpoint e) noexcept override { bound[fd] = e; return {0, 0}; }
    PtpSocketCall listen(int fd) noexcept override { listening.push_back(fd); return {0, 0}; }
    PtpSocketCall connect(int fd, TransportEndpoint e) noexcept override { connected_to[fd] = e; return {0, 0}; }
    PtpSocketCall connected(int) noexcept override {
        if (connect_results.empty()) return {0, 0};
        const int r = connect_results.front(); connect_results.pop_front();
        return r < 0 ? PtpSocketCall{-1, ECONNREFUSED} : PtpSocketCall{r, 0};
    }
    PtpSocketCall accept(int, TransportEndpoint& remote) noexcept override {
        if (pending_accepts.empty()) return {-1, EAGAIN};
        const auto a = pending_accepts.front(); pending_accepts.pop_front();
        remote = a.second; return {a.first, 0};
    }
    PtpSocketCall send(int fd, const std::uint8_t* d, std::size_t n) noexcept override {
        if (send_blocked) return {-1, EAGAIN};
        const auto k = std::min(n, max_send); sent[fd].insert(sent[fd].end(), d, d + k);
        return {static_cast<std::int64_t>(k), 0};
    }
    PtpSocketCall receive(int fd, std::uint8_t* d, std::size_t cap) noexcept override {
        if (fail_receive.count(fd)) return {-1, fail_receive[fd]};
        auto& q = inbox[fd];
        if (q.empty()) return {-1, EAGAIN};
        auto& front = q.front();
        if (front.empty()) { q.pop_front(); return {0, 0}; }
        const auto k = std::min(cap, front.size());
        std::copy_n(front.begin(), k, d); front.erase(front.begin(), front.begin() + static_cast<std::ptrdiff_t>(k));
        if (front.empty()) q.pop_front();
        return {static_cast<std::int64_t>(k), 0};
    }
    PtpSocketCall close(int fd) noexcept override { closed.push_back(fd); return {0, 0}; }
    bool is_closed(int fd) const { return std::find(closed.begin(), closed.end(), fd) != closed.end(); }
};
struct FakeUdp final : PdpSocketSyscalls {
    int next{10}; std::map<int, TransportEndpoint> local_ep; std::vector<std::pair<TransportEndpoint, Bytes>> sent; std::vector<int> closed;
    PdpSocketCall open() noexcept override { return {next++, 0}; }
    PdpSocketCall configure(int) noexcept override { return {0, 0}; }
    PdpSocketCall bind(int fd, TransportEndpoint e) noexcept override { local_ep[fd] = e; return {0, 0}; }
    PdpSocketCall local(int fd, TransportEndpoint& e) noexcept override { e = local_ep[fd]; return {0, 0}; }
    PdpSocketCall send(int, TransportEndpoint r, const std::uint8_t* d, std::size_t n) noexcept override {
        sent.push_back({r, Bytes(d, d + n)}); return {static_cast<std::int64_t>(n), 0};
    }
    PdpSocketRead receive(int, std::uint8_t*, std::size_t) noexcept override { PdpSocketRead r; r.call = {-1, EAGAIN}; return r; }
    PdpSocketCall close(int fd) noexcept override { closed.push_back(fd); return {0, 0}; }
};

Bytes record(unsigned family, unsigned subtype, std::size_t payload, unsigned queue = 0) {
    Bytes r(4 + payload);
    r[0] = static_cast<std::uint8_t>(4 + payload); r[1] = static_cast<std::uint8_t>(queue);
    r[2] = static_cast<std::uint8_t>(subtype); r[3] = static_cast<std::uint8_t>(family);
    for (std::size_t i = 4; i < r.size(); ++i) r[i] = static_cast<std::uint8_t>(0x30 + i);
    return r;
}
Bytes movement(bool psp, unsigned family) {
    Bytes r = record(family, 10, psp ? 0x18 : 0x14, 1);
    if (psp) { r[0x12] = r[0x13] = 0; r[0x18] = 0x11; r[0x19] = 0x22; r[0x1A] = r[0x1B] = 0; } else { r[0x12] = 0x11; r[0x13] = 0x22; }
    return r;
}
Bytes frame(unsigned category, unsigned sender, std::initializer_list<Bytes> records) {
    Bytes f{0, static_cast<std::uint8_t>(category), static_cast<std::uint8_t>(sender), 3, 0, 9};
    for (const auto& r : records) f.insert(f.end(), r.begin(), r.end());
    f[0] = static_cast<std::uint8_t>(f.size()); return f;
}
Bytes cat(std::initializer_list<Bytes> parts) { Bytes out; for (const auto& p : parts) out.insert(out.end(), p.begin(), p.end()); return out; }

struct World {
    FakeTcp tcp; FakeUdp udp; PdpSocketIo pdp{udp}; PtpSocketIo ptp{tcp}; DataSocketIo io{pdp, ptp};
    std::unique_ptr<Session> s; std::unique_ptr<PtpBridge> bridge;
    explicit World(bool questnet = true) {
        auto c = configuration(kLocal, true);
        c.questnet_gameplay = questnet; c.ptp.ephemeral_connector_ports = true;
        CHECK(Session::create(c, io, s) == Status::ok);
        join(*s, {kRemote});
        bridge.reset(new PtpBridge(*s, ptp));
    }
    PtpConnectionView view(TransportHandle h) {
        SessionSnapshot snap; CHECK(s->snapshot(snap) == Status::ok);
        for (const auto& c : snap.connections) if (same_handle(c.handle, h)) return c;
        return {};
    }
};

void configuration_gates() {
    FakeTcp tcp; FakeUdp udp; PdpSocketIo pdp{udp}; PtpSocketIo ptp{tcp}; DataSocketIo io{pdp, ptp};
    auto c = configuration(kLocal, true); c.questnet_gameplay = true;
    std::unique_ptr<Session> s;
    CHECK(Session::create(c, io, s) == Status::invalid_argument);          // Needs the QuestNet port rule.
    c.ptp.ephemeral_connector_ports = true; c.experimental_hall = false;
    CHECK(Session::create(c, io, s) == Status::invalid_argument);          // Needs the hall codec gate.
    World off(false);
    TransportHandle h; CHECK(off.s->ptp_open(0, kRemote.mac, 1, h) == Status::ok);
    const auto f = frame(2, 0, {record(1, 1, 0x2C)});
    CHECK(off.s->ptp_send_gameplay(h, {f.data(), f.size()}) == Status::unsupported_profile);
    Bytes out; CHECK(off.s->ptp_receive_gameplay(h, 64, out) == Status::unsupported_profile);
    CHECK(PtpSocketIo::owns(PtpSocketIo::kFirstId) && !PtpSocketIo::owns(1));
}

void connector_stream() {
    World w;
    TransportHandle h; TransportOperation op;
    CHECK(w.s->ptp_open(0, kRemote.mac, 1, h) == Status::ok);       // Native TcpOpen(peer, 20000 + 1)
    const int fd = 100;
    CHECK(w.tcp.bound[fd].port == 0 && w.tcp.bound[fd].ipv4 == kLocal.ipv4);   // Ephemeral source, like PSP 088A754C.
    CHECK(w.s->ptp_connect(h, op) == Status::pending);
    CHECK(w.tcp.connected_to[fd].port == 20001 && w.tcp.connected_to[fd].ipv4 == kRemote.ipv4);
    w.tcp.connect_results = {0};
    CHECK(w.bridge->pump() == Status::ok && w.view(h).phase == PtpPhase::connecting);
    w.tcp.connect_results = {1};
    CHECK(w.bridge->pump() == Status::ok && w.view(h).phase == PtpPhase::connected);

    // Native -> PSP: mixed records, movement translated, unresolved families removed; partial input.
    const auto native = cat({frame(2, 1, {record(2, 1, 0x2C), record(8, 1, 8), movement(false, 2)}), frame(1, 1, {Bytes{4, 0, 1, 0xFF}})});
    const auto wire = cat({frame(2, 1, {record(2, 1, 0x2C), movement(true, 2)}), frame(1, 1, {Bytes{4, 0, 1, 0xFF}})});
    CHECK(w.s->ptp_send_gameplay(h, {native.data(), 10}) == Status::ok);
    CHECK(w.bridge->pump() == Status::ok && w.tcp.sent[fd].empty());        // Incomplete frame retained.
    CHECK(w.s->ptp_send_gameplay(h, {native.data() + 10, native.size() - 10}) == Status::ok);
    w.tcp.max_send = 7;                                                      // Partial TCP writes keep their offset.
    for (int i = 0; i < 64 && w.tcp.sent[fd].size() < wire.size(); ++i) CHECK(w.bridge->pump() == Status::ok);
    CHECK(w.tcp.sent[fd] == wire);
    w.tcp.send_blocked = true;
    const auto more = frame(2, 1, {record(2, 9, 0x10)});
    CHECK(w.s->ptp_send_gameplay(h, {more.data(), more.size()}) == Status::ok);
    CHECK(w.bridge->pump() == Status::ok && w.tcp.sent[fd] == wire);
    w.tcp.send_blocked = false; w.tcp.max_send = 1 << 20;
    CHECK(w.bridge->pump() == Status::ok && w.tcp.sent[fd] == cat({wire, more}));

    // PSP -> native in arbitrary TCP chunks; loaded-state carrier (subtype 1) unchanged.
    const auto psp_in = cat({frame(2, 1, {record(2, 1, 0x2C)}), frame(3, 1, {movement(true, 2), record(7, 2, 4)})});
    const auto native_out = cat({frame(2, 1, {record(2, 1, 0x2C)}), frame(3, 1, {movement(false, 2)})});
    for (std::size_t at = 0; at < psp_in.size(); at += 5) w.tcp.inbox[fd].push_back(Bytes(psp_in.begin() + static_cast<std::ptrdiff_t>(at), psp_in.begin() + static_cast<std::ptrdiff_t>(std::min(at + 5, psp_in.size()))));
    Bytes got;
    for (int i = 0; i < 32; ++i) {
        CHECK(w.bridge->pump() == Status::ok);
        Bytes part; const auto r = w.s->ptp_receive_gameplay(h, 4096, part);
        CHECK(r == Status::ok || r == Status::would_block);
        got.insert(got.end(), part.begin(), part.end());
    }
    CHECK(got == native_out);
    CHECK(w.s->gameplay_stats().records_translated == 2 && w.s->gameplay_stats().records_dropped == 2);

    // A desynchronised PSP stream fails the handle and closes its socket.
    w.tcp.inbox[fd].push_back(Bytes{3, 2, 0});
    CHECK(w.bridge->pump() == Status::ok);
    Bytes bad; CHECK(w.s->ptp_receive_gameplay(h, 64, bad) == Status::malformed_record);
    CHECK(w.tcp.is_closed(fd) && w.ptp.stats().live == 0);
}

void eof_and_failure_cleanup() {
    World w;
    TransportHandle h; TransportOperation op;
    CHECK(w.s->ptp_open(0, kRemote.mac, 1, h) == Status::ok && w.s->ptp_connect(h, op) == Status::pending);
    w.tcp.connect_results = {1}; CHECK(w.bridge->pump() == Status::ok);
    const auto f = frame(2, 1, {record(2, 3, 0x14)});
    w.tcp.inbox[100] = {f, Bytes{}};                                         // Data, then orderly EOF.
    CHECK(w.bridge->pump() == Status::ok);
    CHECK(w.view(h).phase == PtpPhase::draining_eof && w.view(h).orderly_eof);              // Orderly remote close.
    Bytes out; CHECK(w.s->ptp_receive_gameplay(h, 4096, out) == Status::ok && out == f);   // Queued data first.
    CHECK(w.s->ptp_receive_gameplay(h, 4096, out) == Status::disconnected);
    CHECK(w.tcp.is_closed(100));
    // Refused connect: the handle is invalidated; the game's own retry decides what happens next.
    TransportHandle h2; CHECK(w.s->ptp_open(0, kRemote.mac, 1, h2) == Status::ok && w.s->ptp_connect(h2, op) == Status::pending);
    w.tcp.connect_results = {-1}; CHECK(w.bridge->pump() == Status::ok);
    CHECK(w.view(h2).phase != PtpPhase::connected && w.tcp.is_closed(101));
    // Hard receive error and Session invalidation release every descriptor exactly once.
    TransportHandle h3; CHECK(w.s->ptp_open(0, kRemote.mac, 1, h3) == Status::ok && w.s->ptp_connect(h3, op) == Status::pending);
    w.tcp.connect_results = {1}; CHECK(w.bridge->pump() == Status::ok && w.view(h3).phase == PtpPhase::connected);
    w.tcp.fail_receive[102] = ECONNRESET; CHECK(w.bridge->pump() == Status::ok && w.tcp.is_closed(102));
    CHECK(w.view(h3).phase == PtpPhase::draining_eof && !w.view(h3).orderly_eof);           // Failure, not a close.
    CHECK(w.s->ptp_receive_gameplay(h3, 4096, out) == Status::disconnected);
    TransportHandle h4; CHECK(w.s->ptp_open(0, kRemote.mac, 1, h4) == Status::ok);
    w.s->invalidate();
    CHECK(w.tcp.is_closed(103) && w.ptp.stats().live == 0);
    std::vector<int> sorted = w.tcp.closed; std::sort(sorted.begin(), sorted.end());
    CHECK(std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end());    // No double close.
    CHECK(w.ptp.stats().uncertain_closes == 0);
}

void listener_accept() {
    World w;
    TransportHandle l; TransportOperation op;
    CHECK(w.s->ptp_listen(1, std::nullopt, 0, l) == Status::ok);              // Native TcpListen(20000 + peer index)
    CHECK(w.tcp.bound[100].port == 20001 && w.tcp.listening == std::vector<int>{100});
    CHECK(w.s->ptp_accept(l, op) == Status::pending);
    CHECK(w.bridge->pump() == Status::ok);                                     // Nothing pending.
    // A stranger is closed; the listener survives and keeps accepting.
    w.tcp.pending_accepts.push_back({200, {{10, 0, 0, 9}, 50000}});
    CHECK(w.bridge->pump() == Status::ok && w.tcp.is_closed(200));
    CHECK(w.view(l).phase == PtpPhase::listening && !w.view(l).pending);
    CHECK(w.s->ptp_accept(l, op) == Status::pending);
    // The real peer from an ephemeral source port (PSP connectors open with source port 0).
    w.tcp.pending_accepts.push_back({201, {kRemote.ipv4, 51234}});
    CHECK(w.bridge->pump() == Status::ok);
    SessionSnapshot snap; CHECK(w.s->snapshot(snap) == Status::ok);
    const PtpConnectionView* accepted = nullptr;
    for (const auto& c : snap.connections) if (c.phase == PtpPhase::connected) accepted = &c;
    CHECK(accepted && accepted->peer && *accepted->peer == kRemote.mac && accepted->remote.port == 51234);
    const auto f = frame(2, 0, {record(1, 3, 0x14)});
    CHECK(w.s->ptp_send_gameplay(accepted->handle, {f.data(), f.size()}) == Status::ok);
    CHECK(w.bridge->pump() == Status::ok && w.tcp.sent[201] == f);
    CHECK(w.s->ptp_close(l) == Status::ok && w.tcp.is_closed(100) && !w.tcp.is_closed(201));
}

void gameplay_datagrams() {
    World w;
    TransportHandle g; CHECK(w.s->pdp_acquire(20001, g) == Status::ok);
    TransportHandle lobby; CHECK(w.s->pdp_acquire(10000, lobby) == Status::ok);
    std::vector<TransportOperation> ops;
    const auto native = frame(3, 1, {movement(false, 2), record(8, 4, 12)});
    CHECK(w.s->pdp_send_gameplay(lobby, kRemote.mac, {native.data(), native.size()}, ops) == Status::invalid_endpoint);
    CHECK(w.s->pdp_send_gameplay(g, kRemote.mac, {native.data(), native.size()}, ops) == Status::ok && ops.size() == 1);
    PdpPendingSend send; CHECK(w.s->pdp_pending(ops[0], send) == Status::ok);
    CHECK(send.bytes == frame(3, 1, {movement(true, 2)}) && send.remote.port == 20001 && send.remote.ipv4 == kRemote.ipv4);
    TransportWriteResult r; CHECK(w.pdp.send_gameplay(send.resource, send.remote, send.bytes, r) == Status::ok);
    CHECK(w.udp.sent.size() == 1 && w.udp.sent[0].second == send.bytes);
    CHECK(w.pdp.send_gameplay(send.resource, {kRemote.ipv4, 10000}, send.bytes, r) == Status::invalid_endpoint);
    // Fully filtered datagram: nothing to send.
    const auto monsters = frame(3, 1, {record(8, 1, 6)});
    CHECK(w.s->pdp_send_gameplay(g, kRemote.mac, {monsters.data(), monsters.size()}, ops) == Status::ok && ops.empty());
    // PSP -> native: translated; malformed datagrams are consumed and returned empty.
    const auto psp = frame(3, 1, {movement(true, 2)});
    CHECK(w.s->pdp_incoming(g, {kRemote.ipv4, 20001}, 20001, {psp.data(), psp.size()}) == Status::ok);
    const Bytes broken{9, 3, 1, 0, 0, 1, 4, 0, 1};
    CHECK(w.s->pdp_incoming(g, {kRemote.ipv4, 20001}, 20001, {broken.data(), broken.size()}) == Status::ok);
    PdpDatagram d;
    CHECK(w.s->pdp_receive_gameplay(g, d).status == Status::ok && d.bytes == frame(3, 1, {movement(false, 2)}) && d.source == kRemote.mac);
    CHECK(w.s->pdp_receive_gameplay(g, d).status == Status::ok && d.bytes.empty());
    CHECK(w.s->pdp_receive_gameplay(g, d).status == Status::would_block);
}

void native_slot_contract() {
    using namespace mhnet::native;
    NativeStreamSlots slots;
    NativePeerAlias alias{}; CHECK(encode_unicast(kRemote.mac, alias) == Status::ok);
    const char* peer16 = reinterpret_cast<const char*>(alias.data());
    char sender[16]{}; unsigned short port = 0; std::uint8_t buf[64]{};
    // Unused slots and the matching gate, exactly as the originals.
    CHECK(slots.connect(0, true) == -1 && slots.accept(0, true, sender, &port) == -1);
    CHECK(slots.send(0, true, buf, 4) == -1 && slots.recv(0, true, buf, 4) == -1);
    const int c = slots.open(peer16, 20001, 7);
    CHECK(c == 0 && slots.connect(c, false) == -2 && slots.connect(c, true) == 0);
    CHECK(slots.recv(c, true, buf, 4) == -1 && slots.send(c, true, buf, 4) == -1);  // Not connected yet.
    char empty[16]{}; const int e = slots.open(empty, 20001, 7); CHECK(slots.connect(e, true) == -3); slots.close(e);
    std::array<StreamSlotView, kStreamSlots> v{};
    CHECK(slots.views(v) == 1 && v[0].connect_requested && v[0].port == 20001 && v[0].generation == 7);
    slots.mark_connected(c, v[0].incarnation + 1, alias);                     // Stale incarnation ignored.
    CHECK(slots.connect(c, true) == 0);
    slots.mark_connected(c, v[0].incarnation, alias);
    CHECK(slots.connect(c, true) == 1);
    // Send copies all or nothing; the owner peeks then drops only what it forwarded.
    const std::uint8_t data[5]{1, 2, 3, 4, 5};
    CHECK(slots.send(c, true, data, 5) == 0 && slots.send(c, false, data, 5) == -1);
    std::uint8_t peek[8]{}; CHECK(slots.peek_outbound(c, v[0].incarnation, peek, 3) == 3 && peek[2] == 3);
    slots.drop_outbound(c, v[0].incarnation, 3);
    CHECK(slots.peek_outbound(c, v[0].incarnation, peek, 8) == 2 && peek[0] == 4);
    std::vector<std::uint8_t> big(kStreamRingBytes);
    CHECK(slots.send(c, true, big.data(), static_cast<int>(big.size())) == 1);      // Would overflow: refused whole.
    // Recv is a stream: never drops the unread remainder.
    const std::uint8_t in[6]{9, 8, 7, 6, 5, 4};
    CHECK(slots.put_inbound(c, v[0].incarnation, in, 6));
    CHECK(slots.recv(c, true, buf, 4) == 4 && buf[0] == 9 && slots.recv(c, true, buf, 4) == 2 && buf[1] == 4);
    CHECK(slots.recv(c, true, buf, 4) == 0);
    // Listener: the slot itself becomes the connection; accept reports once.
    const int l = slots.listen(20001, 7);
    CHECK(l == 1 && slots.accept(l, true, sender, &port) == 0 && slots.accept(l, false, sender, &port) == -2);
    CHECK(slots.views(v) == 2);
    const auto linc = v[1].incarnation;
    slots.mark_connected(l, linc, alias);
    CHECK(slots.accept(l, true, sender, &port) == 1 && std::memcmp(sender, alias.data(), 16) == 0 && port == 20001);
    CHECK(slots.accept(l, true, sender, &port) == 0);
    // Broken connection: queued inbound still drains, sends fail, owner writes stop.
    CHECK(slots.put_inbound(l, linc, in, 2));
    slots.mark_broken(l, linc);
    CHECK(slots.send(l, true, data, 1) == 1 && slots.recv(l, true, buf, 8) == 2 && slots.peek_outbound(l, linc, peek, 8) == 0);
    slots.mark_remote_closed(l, linc);                                       // Already broken by failure: stays 1.
    CHECK(slots.send(l, true, data, 1) == 1);
    {   // Orderly remote close (original remote-shutdown semantics): accepted and discarded, never queued.
        const int r = slots.listen(20001, 7); std::array<StreamSlotView, kStreamSlots> rv{}; slots.views(rv);
        std::uint64_t rinc = 0; for (auto& x : rv) if (x.slot == r) rinc = x.incarnation;
        slots.mark_connected(r, rinc, alias); CHECK(slots.put_inbound(r, rinc, in, 2));
        slots.mark_remote_closed(r, rinc);
        CHECK(slots.send(r, true, data, 1) == 0 && slots.send(r, true, data, 1) == 0 && slots.peek_outbound(r, rinc, peek, 8) == 0);
        CHECK(slots.recv(r, true, buf, 8) == 2 && slots.recv(r, true, buf, 8) == 0);          // Buffered data still delivered.
        CHECK(slots.send(r, false, data, 1) == -1 && slots.send(r, true, nullptr, 1) == 1);     // Original argument checks kept.
        slots.views(rv); bool flagged = false; for (auto& x : rv) if (x.slot == r) flagged = x.remote_closed; CHECK(flagged);
        slots.mark_peer_lost(r, rinc); CHECK(slots.send(r, true, data, 1) == 1);               // Peer left the session.
        slots.close(r);
        const int reuse = slots.listen(20001, 8); CHECK(reuse == r);                            // Reuse clears the state.
        slots.views(rv); for (auto& x : rv) if (x.slot == reuse) { CHECK(!x.remote_closed); slots.mark_connected(reuse, x.incarnation, alias); }
        CHECK(slots.send(reuse, true, data, 1) == 0); slots.views(rv);
        for (auto& x : rv) if (x.slot == reuse) CHECK(x.outbound == 1);                         // Queued for a real write.
        CHECK(slots.stats().remote_closed == 1 && slots.stats().remote_closed_discarded_bytes == 2 && slots.stats().remote_closed_peer_lost == 1);
        slots.close(reuse);
    }
    // Close and session reset retire slots; old incarnations can never be revived.
    slots.close(c); CHECK(slots.connect(c, true) == -1);
    CHECK(!slots.put_inbound(c, v[0].incarnation, in, 1));
    const int again = slots.open(peer16, 20001, 8); CHECK(again == 0);
    slots.mark_connected(again, v[0].incarnation, alias); CHECK(slots.connect(again, true) == 0);
    slots.reset(); CHECK(slots.connect(again, true) == -1 && slots.views(v) == 0);
    for (int i = 0; i < 4; ++i) CHECK(slots.listen(20001, 9) == i);
    CHECK(slots.open(peer16, 20001, 9) == -1 && slots.listen(20001, 9) == -1);        // Four slots, as the original.
    const auto st = slots.stats(); CHECK(st.connected == 1 && st.accepted == 3 && st.broken == 2 && st.send_failures >= 2);   // +remote-close and reuse slots.
}

void suite() {
    configuration_gates();
    connector_stream();
    eof_and_failure_cleanup();
    listener_accept();
    gameplay_datagrams();
    native_slot_contract();
}
} // namespace
int main() { return test::run("mhnet.questnet_transport", suite); }
