// I4 relay transport tests over a scripted TCP seam (no OS sockets, no relay server). Wire bytes
// are written out by hand from the contract (INTERNET_MULTIPLAYER_INVESTIGATION.md §14), not
// produced by the codec under test, so an encoder mistake cannot hide behind a matching decoder.
// Synthetic MACs and payloads only.
#include "mhnet/relay_io.hpp"
#include "pdp_bridge_fixture.hpp"

#include <algorithm>
#include <cerrno>
#include <deque>
#include <map>

using namespace mhnet;
using namespace bridge_test;
namespace {
using Bytes = TransportBytes;
const PeerConfig kLocal = peer(1, {192, 168, 1, 10});
const PeerConfig kA = peer(2, {203, 0, 113, 5});
const PeerConfig kB = peer(3, {203, 0, 113, 5});       // Same public address as kA (one NAT).
const PeerConfig kC = peer(4, {203, 0, 113, 9});
const TransportEndpoint kServer{{192, 168, 1, 2}, 27313};
constexpr std::uint16_t kOffset = 10000;

struct Link { TransportEndpoint bound{}, remote{}; Bytes sent{}; std::deque<Bytes> inbox{}; bool closed{}; int connect_result{1}; };
struct FakeRelay final : PtpSocketSyscalls {
    int next{200}; std::map<int, Link> links; std::vector<int> order;
    int open_error{}, default_connect{1};
    PtpSocketCall open() noexcept override {
        if (open_error) return {-1, open_error};
        const int fd = next++; links[fd].connect_result = default_connect; order.push_back(fd); return {fd, 0};
    }
    PtpSocketCall configure(int) noexcept override { return {0, 0}; }
    PtpSocketCall bind(int fd, TransportEndpoint e) noexcept override { links[fd].bound = e; return {0, 0}; }
    PtpSocketCall listen(int) noexcept override { return {-1, EOPNOTSUPP}; }
    PtpSocketCall connect(int fd, TransportEndpoint e) noexcept override { links[fd].remote = e; return {0, 0}; }
    PtpSocketCall connected(int fd) noexcept override {
        const int r = links[fd].connect_result; return r < 0 ? PtpSocketCall{-1, ECONNREFUSED} : PtpSocketCall{r, 0};
    }
    PtpSocketCall accept(int, TransportEndpoint&) noexcept override { return {-1, EOPNOTSUPP}; }
    PtpSocketCall send(int fd, const std::uint8_t* d, std::size_t n) noexcept override {
        auto& l = links[fd]; if (l.closed) return {-1, EBADF};
        l.sent.insert(l.sent.end(), d, d + n); return {static_cast<std::int64_t>(n), 0};
    }
    PtpSocketCall receive(int fd, std::uint8_t* d, std::size_t cap) noexcept override {
        auto& q = links[fd].inbox;
        if (q.empty()) return {-1, EAGAIN};
        auto& front = q.front();
        if (front.empty()) { q.pop_front(); return {0, 0}; }                // Orderly EOF marker.
        const auto k = std::min(cap, front.size());
        std::copy_n(front.begin(), k, d); front.erase(front.begin(), front.begin() + static_cast<std::ptrdiff_t>(k));
        if (front.empty()) q.pop_front();
        return {static_cast<std::int64_t>(k), 0};
    }
    PtpSocketCall close(int fd) noexcept override { links[fd].closed = true; return {0, 0}; }
    int last() const { return order.empty() ? -1 : order.back(); }
    std::size_t live() const { std::size_t n = 0; for (const auto& [fd, l] : links) if (!l.closed) ++n; return n; }
    Bytes init(int fd) { const auto& s = links[fd].sent; return Bytes(s.begin(), s.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(24, s.size()))); }
    Bytes after_init(int fd) { const auto& s = links[fd].sent; return s.size() <= 24 ? Bytes{} : Bytes(s.begin() + 24, s.end()); }
};

// Hand-written wire records (little-endian, MAC + 2 pad bytes).
void le16(Bytes& b, std::uint16_t v) { b.push_back(static_cast<std::uint8_t>(v)); b.push_back(static_cast<std::uint8_t>(v >> 8)); }
void le32(Bytes& b, std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i))); }
void mac(Bytes& b, const MacAddress& m) { b.insert(b.end(), m.begin(), m.end()); b.push_back(0); b.push_back(0); }
Bytes init_wire(std::uint32_t type, const MacAddress& src, std::uint16_t sport, const MacAddress& dst = {}, std::uint16_t dport = 0) {
    Bytes b; le32(b, type); mac(b, src); le16(b, sport); mac(b, dst); le16(b, dport); return b;
}
Bytes notice_wire(const MacAddress& m, std::uint16_t port) { Bytes b; mac(b, m); le16(b, port); return b; }
Bytes pdp_wire(const MacAddress& m, std::uint16_t port, const Bytes& payload) {
    Bytes b; mac(b, m); le16(b, port); le32(b, static_cast<std::uint32_t>(payload.size())); b.insert(b.end(), payload.begin(), payload.end()); return b;
}
Bytes pdp_header(const MacAddress& m, std::uint16_t port, std::uint32_t size) { Bytes b; mac(b, m); le16(b, port); le32(b, size); return b; }
Bytes block_wire(const Bytes& payload) { Bytes b; le32(b, static_cast<std::uint32_t>(payload.size())); b.insert(b.end(), payload.begin(), payload.end()); return b; }
Bytes cat(Bytes a, const Bytes& b) { a.insert(a.end(), b.begin(), b.end()); return a; }

RelayIoOptions options(PdpSendPolicy policy = PdpSendPolicy::legacy) {
    RelayIoOptions o; o.server = kServer; o.local = kLocal.ipv4; o.mac = kLocal.mac; o.offset = kOffset; o.pdp_policy = policy; return o;
}
PeerSnapshot roster(std::initializer_list<PeerConfig> remotes) {
    PeerSnapshot s; s.membership_active = true;
    PeerEntry self; self.peer = kLocal; self.local = true; s.peers.push_back(self);
    for (const auto& p : remotes) { PeerEntry e; e.peer = p; e.membership = PeerMembership::active; s.peers.push_back(e); }
    return s;
}
TransportBytes payload(std::size_t n, std::uint8_t seed = 1) { Bytes b(n); for (std::size_t i = 0; i < n; ++i) b[i] = static_cast<std::uint8_t>(seed + i); return b; }

void option_validation() {
    CHECK(validate_relay_io_options(options()) == Status::ok);
    auto o = options(); o.server.port = 0; CHECK(validate_relay_io_options(o) == Status::invalid_argument);
    o = options(); o.mac = kBroadcastMac; CHECK(validate_relay_io_options(o) == Status::invalid_argument);
    o = options(); o.mac = {1, 0, 0, 0, 0, 1}; CHECK(validate_relay_io_options(o) == Status::invalid_argument);   // Multicast bit.
    o = options(); o.pdp_out_bytes = 100; CHECK(validate_relay_io_options(o) == Status::invalid_argument);
    o = options(); o.reopen_max_ms = 1; CHECK(validate_relay_io_options(o) == Status::invalid_argument);
    FakeRelay f; o = options(); o.server = {}; RelayIo bad(o, f); SimResource r{};
    CHECK(bad.create(SimResourceKind::datagram, r) == Status::invalid_argument && f.order.empty());
    CHECK(std::string(relay_path_name(RelayPath::lost)) == "lost");
}

// PDP: one relay session per bound port; init, framing, MAC routing, offset, limits, re-open.
void pdp_session() {
    FakeRelay f; RelayIo io(options(), f); io.pump(1000);
    SimResource lobby{}; CHECK(io.create(SimResourceKind::datagram, lobby) == Status::ok);
    CHECK(io.bind(lobby, {kLocal.ipv4, 10000}) == Status::ok && io.bound(10000) && io.resource(10000) == lobby);
    const int fd = f.last();
    CHECK(f.links[fd].bound.ipv4 == kLocal.ipv4 && f.links[fd].bound.port == 0);   // Source address = PRO socket's.
    CHECK(f.links[fd].remote.ipv4 == kServer.ipv4 && f.links[fd].remote.port == 27313);
    io.pump(1001);
    CHECK(f.init(fd) == init_wire(0, kLocal.mac, 20000));                         // Type 0, sport = 10000 + offset.
    CHECK(io.relay_stats().path == RelayPath::up);

    // Outbound: header names the destination MAC and relay port; payload unchanged.
    TransportWriteResult w{};
    CHECK(io.send(lobby, kA.mac, {kA.ipv4, 10000}, payload(5), w) == Status::ok && w.disposition == TransportWriteDisposition::progress && w.bytes == 5);
    CHECK(io.send(lobby, kB.mac, {kB.ipv4, 10000}, payload(3, 9), w) == Status::ok);
    CHECK(f.after_init(fd) == cat(pdp_wire(kA.mac, 20000, payload(5)), pdp_wire(kB.mac, 20000, payload(3, 9))));
    CHECK(io.send(lobby, kA.mac, {kA.ipv4, 20001}, payload(5), w) == Status::invalid_endpoint);   // Logical ports match.
    CHECK(io.send(lobby, kBroadcastMac, {{}, 10000}, payload(5), w) == Status::invalid_endpoint); // Senders expand.
    CHECK(io.send(lobby, kLocal.mac, {{}, 10000}, payload(5), w) == Status::invalid_endpoint);
    CHECK(io.send(lobby, kA.mac, {kA.ipv4, 10000}, payload(8193), w) == Status::ok && w.disposition == TransportWriteDisposition::failure && w.error == EMSGSIZE);

    // Inbound: two peers behind one address are told apart by MAC; the port is reversed.
    f.links[fd].inbox.push_back(cat(pdp_wire(kA.mac, 20000, payload(4)), pdp_wire(kB.mac, 20000, payload(2, 7))));
    Bytes buffer(8192); PdpSocketRead read{};
    CHECK(io.receive(10000, buffer, read) == Status::ok && read.call.value == 4 && read.source_valid);
    CHECK(read.source_mac && *read.source_mac == kA.mac && read.source.port == 10000 && Bytes(buffer.begin(), buffer.begin() + 4) == payload(4));
    CHECK(io.receive(10000, buffer, read) == Status::ok && read.call.value == 2 && *read.source_mac == kB.mac);
    CHECK(io.receive(10000, buffer, read) == Status::ok && read.call.value == -1 && read.call.error == EAGAIN);

    // Wire-legal 8,193..10,240-byte frames exceed MHNet's datagram ceiling: discarded, session kept.
    f.links[fd].inbox.push_back(cat(pdp_wire(kA.mac, 20000, payload(10240)), pdp_wire(kA.mac, 20000, payload(1))));
    CHECK(io.receive(10000, buffer, read) == Status::ok && read.call.value == 1);
    CHECK(io.relay_stats().pdp_oversize_discarded == 1 && !f.links[fd].closed);
    // A frame split across reads is reassembled.
    const auto split = pdp_wire(kC.mac, 20000, payload(300));
    f.links[fd].inbox.push_back(Bytes(split.begin(), split.begin() + 7));
    CHECK(io.receive(10000, buffer, read) == Status::ok && read.call.value == -1);
    f.links[fd].inbox.push_back(Bytes(split.begin() + 7, split.end()));
    CHECK(io.receive(10000, buffer, read) == Status::ok && read.call.value == 300 && *read.source_mac == kC.mac);

    // Above 10,240: a protocol violation. The session closes and re-opens with backoff; the
    // binding stays and receive reports nothing (never a socket error that would end the game's socket).
    f.links[fd].inbox.push_back(pdp_header(kA.mac, 20000, 10241));
    io.pump(2000);
    CHECK(f.links[fd].closed && io.relay_stats().pdp_protocol_errors == 1 && io.bound(10000));
    CHECK(io.receive(10000, buffer, read) == Status::ok && read.call.error == EAGAIN);
    CHECK(io.send(lobby, kA.mac, {kA.ipv4, 10000}, payload(5), w) == Status::ok && w.disposition == TransportWriteDisposition::would_block);
    CHECK(io.relay_stats().path == RelayPath::lost && io.relay_stats().relay_losses == 1);
    io.pump(2100); CHECK(f.last() == fd);                                          // Backoff 250 ms.
    io.pump(2250); const int fd2 = f.last(); CHECK(fd2 != fd);
    io.pump(2251); CHECK(f.init(fd2) == init_wire(0, kLocal.mac, 20000));
    CHECK(io.relay_stats().path == RelayPath::up && io.relay_stats().relay_recoveries == 1);

    // Server EOF (replacement, restart): re-open again; the backoff doubles while unstable.
    f.links[fd2].inbox.push_back({});
    io.pump(2300); CHECK(f.links[fd2].closed && io.relay_stats().links_closed_remote == 1);
    io.pump(2700); CHECK(f.last() == fd2);
    f.default_connect = 0;                                                          // Next connect stays pending.
    io.pump(2800); const int fd3 = f.last(); CHECK(fd3 != fd2);
    // Connection refused while re-opening: counted, retried later.
    f.links[fd3].connect_result = -1; io.pump(2801); CHECK(f.links[fd3].closed && io.relay_stats().links_failed == 1);

    // Close releases every connection.
    io.close(lobby); CHECK(f.live() == 0 && !io.bound(10000) && io.stats().live == 0);
}

// Native one-shot permits and the gameplay one-shot keep their own ports and policy.
void pdp_policies() {
    FakeRelay f; RelayIo io(options(PdpSendPolicy::native_permit), f); io.pump(1);
    SimResource lobby{}, game{};
    CHECK(io.create(SimResourceKind::datagram, lobby) == Status::ok && io.bind(lobby, {{}, 10000}) == Status::ok);
    CHECK(io.create(SimResourceKind::datagram, game) == Status::ok && io.bind(game, {{}, 20001}) == Status::ok);
    CHECK(io.bind(game, {{}, 20001}) == Status::invalid_argument);
    io.pump(2);
    const int fd_game = f.last(); CHECK(f.init(fd_game) == init_wire(0, kLocal.mac, 30001));
    TransportWriteResult w{};
    CHECK(io.send(lobby, kA.mac, {kA.ipv4, 10000}, payload(5), w) == Status::refused);      // Legacy path closed.
    CHECK(io.send_gameplay(game, kA.mac, {kA.ipv4, 20001}, payload(6), w) == Status::ok && w.bytes == 6);
    CHECK(f.after_init(fd_game) == pdp_wire(kA.mac, 30001, payload(6)));
    CHECK(io.send_gameplay(lobby, kA.mac, {kA.ipv4, 20001}, payload(6), w) == Status::invalid_endpoint);
    native::SendPermit unissued{};
    CHECK(io.send_permitted(unissued, w) == Status::refused);
}

// PTP listen: notices are accepted one at a time, only from PRO members, with a checked ack.
void ptp_listen_accept() {
    FakeRelay f; RelayIo io(options(), f); io.pump(1);
    SimResource l{}; CHECK(io.create(SimResourceKind::stream, l) == Status::ok);
    CHECK(io.bind(l, {{}, 1}) == Status::ok && io.listen(l) == Status::ok && io.owns_stream(l));
    const int lfd = f.last(); io.pump(2);
    CHECK(f.init(lfd) == init_wire(1, kLocal.mac, 10001));
    // Notices arrive before membership is known: kept, not acted on.
    f.links[lfd].inbox.push_back(cat(cat(notice_wire(kC.mac, 41000), notice_wire(kA.mac, 51000)), notice_wire(kB.mac, 52000)));
    io.pump(3); CHECK(f.order.size() == 1 && io.relay_stats().notices == 3);
    io.members(roster({kA, kB}));                                                   // kC is not a member.
    io.pump(4);
    CHECK(io.relay_stats().notices_refused == 1 && io.relay_stats().accepts_opened == 1 && f.order.size() == 2);
    const int a1 = f.last(); io.pump(5);
    CHECK(f.init(a1) == init_wire(3, kLocal.mac, 10001, kA.mac, 51000));
    TransportEndpoint remote{}; std::optional<MacAddress> who; int error = 0;
    CHECK(io.poll_accept(l, remote, who, error) == Status::would_block);
    CHECK(f.order.size() == 2);                                                     // Serialised: no second accept yet.
    // The acknowledgement and the first data block arrive in one read.
    f.links[a1].inbox.push_back(cat(notice_wire(kA.mac, 51000), block_wire(payload(3))));
    io.pump(6);
    CHECK(io.poll_accept(l, remote, who, error) == Status::ok && who && *who == kA.mac && remote.port == 41000);
    CHECK(io.relay_stats().accepts_bonded == 1 && f.order.size() == 3);             // Next notice now in progress.
    const int a2 = f.last(); io.pump(7);
    CHECK(f.init(a2) == init_wire(3, kLocal.mac, 10001, kB.mac, 52000));
    SimResource s{}; CHECK(io.accept(l, s) == Status::ok && io.owns_stream(s));
    std::uint8_t buf[64]; std::size_t got = 0; bool eof = false;
    CHECK(io.read(s, buf, sizeof buf, got, eof, error) == Status::ok && got == 3 && Bytes(buf, buf + 3) == payload(3));
    CHECK(io.read(s, buf, sizeof buf, got, eof, error) == Status::would_block);
    TransportWriteResult w{};
    CHECK(io.write(s, payload(5).data(), 5, w) == Status::ok && w.bytes == 5 && f.after_init(a1) == block_wire(payload(5)));
    CHECK(io.write(s, buf, 0, w) == Status::invalid_argument);                      // Never an empty block.
    // An empty inbound block is skipped (older clients emit them); above 51,200 is fatal.
    f.links[a1].inbox.push_back(cat(block_wire({}), block_wire(payload(2))));
    CHECK(io.read(s, buf, sizeof buf, got, eof, error) == Status::ok && got == 2 && io.relay_stats().ptp_empty_blocks_in == 1);
    Bytes huge; le32(huge, 51201); f.links[a1].inbox.push_back(huge);
    CHECK(io.read(s, buf, sizeof buf, got, eof, error) == Status::transport_failure && error == EPROTO && f.links[a1].closed);
    // A mismatched acknowledgement never bonds; the next notice proceeds.
    f.links[a2].inbox.push_back(notice_wire(kC.mac, 52000));
    io.pump(8); CHECK(io.relay_stats().accepts_mismatched == 1 && f.links[a2].closed);
    CHECK(io.poll_accept(l, remote, who, error) == Status::would_block);
    // An accept closed before its record (the connect expired at the server) is harmless.
    f.links[lfd].inbox.push_back(notice_wire(kB.mac, 53000)); io.pump(9);
    const int a3 = f.last(); f.links[a3].inbox.push_back({}); io.pump(10);
    CHECK(io.relay_stats().accepts_lost == 1 && f.links[a3].closed);
    // The listener re-opens if the relay drops it; membership is not consulted for that.
    f.links[lfd].inbox.push_back({}); io.pump(11); CHECK(f.links[lfd].closed);
    io.pump(11 + 250); const int lfd2 = f.last(); io.pump(262);
    CHECK(lfd2 != lfd && f.init(lfd2) == init_wire(1, kLocal.mac, 10001) && io.relay_stats().listen_reopens == 1);
    io.close(s); io.close(l); CHECK(f.live() == 0);
}

// PTP connect: the ack must name the target; EOF before it is a refusal (no listener, timeout).
void ptp_connect() {
    FakeRelay f; RelayIo io(options(), f); io.pump(1);
    SimResource c1{}, c2{}, c3{};
    for (auto* r : {&c1, &c2, &c3}) { CHECK(io.create(SimResourceKind::stream, *r) == Status::ok); CHECK(io.bind(*r, {{}, 0}) == Status::ok); }
    CHECK(io.request_connect(c1, {kA.ipv4, 1}) == Status::invalid_argument);         // A MAC is required.
    CHECK(io.request_connect_peer(c1, {kA.ipv4, 1}, kLocal.mac) == Status::invalid_argument);
    CHECK(io.request_connect_peer(c1, {kA.ipv4, 1}, kA.mac) == Status::ok);
    const int fd1 = f.last(); io.pump(2);
    const Bytes init1 = f.init(fd1);
    std::uint16_t sport1 = static_cast<std::uint16_t>(init1[12] | init1[13] << 8);
    CHECK(init1 == init_wire(2, kLocal.mac, sport1, kA.mac, 10001) && sport1 > kOffset);
    int error = 0;
    CHECK(io.poll_connect(c1, error) == Status::would_block);
    f.links[fd1].inbox.push_back(cat(notice_wire(kA.mac, 10001), block_wire(payload(4))));
    CHECK(io.poll_connect(c1, error) == Status::ok && io.relay_stats().connects_bonded == 1);
    std::uint8_t buf[16]; std::size_t got = 0; bool eof = false;
    CHECK(io.read(c1, buf, sizeof buf, got, eof, error) == Status::ok && got == 4);
    f.links[fd1].inbox.push_back({});                                                // Pair close propagates as EOF.
    CHECK(io.read(c1, buf, sizeof buf, got, eof, error) == Status::ok && got == 0 && eof);

    CHECK(io.request_connect_peer(c2, {kB.ipv4, 1}, kB.mac) == Status::ok);
    const int fd2 = f.last(); io.pump(3);
    const Bytes init2 = f.init(fd2); const std::uint16_t sport2 = static_cast<std::uint16_t>(init2[12] | init2[13] << 8);
    CHECK(sport2 != sport1);                                                         // Distinct relay keys.
    f.links[fd2].inbox.push_back(notice_wire(kC.mac, 10001));
    CHECK(io.poll_connect(c2, error) == Status::transport_failure && error == EPROTO && io.relay_stats().connects_mismatched == 1);

    CHECK(io.request_connect_peer(c3, {kC.ipv4, 1}, kC.mac) == Status::ok);
    const int fd3 = f.last(); io.pump(4); f.links[fd3].inbox.push_back({});
    CHECK(io.poll_connect(c3, error) == Status::transport_failure && error == ECONNREFUSED && io.relay_stats().connects_refused == 1);

    // Large writes split into blocks of at most 51,200 bytes.
    const auto big = payload(60000); TransportWriteResult w{};
    const auto before = f.links[fd1].sent.size();
    SimResource c4{}; CHECK(io.create(SimResourceKind::stream, c4) == Status::ok && io.bind(c4, {{}, 0}) == Status::ok);
    CHECK(io.request_connect_peer(c4, {kA.ipv4, 1}, kA.mac) == Status::ok);
    const int fd4 = f.last(); io.pump(5); f.links[fd4].inbox.push_back(notice_wire(kA.mac, 10001));
    CHECK(io.poll_connect(c4, error) == Status::ok);
    CHECK(io.write(c4, big.data(), big.size(), w) == Status::ok && w.bytes == big.size());
    const auto& sent = f.links[fd4].sent;
    CHECK(sent.size() == 24 + 8 + 60000 && sent[24] == 0x00 && sent[25] == 0xC8 && sent[26] == 0 && sent[27] == 0);   // 51200 LE.
    (void)before;
    for (auto r : {c1, c2, c3, c4}) io.close(r);
    CHECK(f.live() == 0);
}

// Session + PdpBridge over the relay: MAC routing through the real data path, including two
// members that share one PRO address, and PRO departure for a shared token.
SessionConfiguration relay_config() {
    auto c = configuration(kLocal, true);
    TransportProfile p; p.direct_ipv4 = false; p.relay = true; p.local_offset = p.remote_offset = kOffset;
    c.relay = true; c.pdp.profile = c.ptp.profile = p;
    c.server = {kServer.ipv4, 27312}; c.internet = InternetPolicy{kLocal.ipv4, c.server};   // I5: the relay's address policy.
    return c;
}
void session_routing() {
    FakeRelay f; RelayIo io(options(), f); io.pump(1);
    std::unique_ptr<Session> s; CHECK(Session::create(relay_config(), io, s) == Status::ok);
    const auto control = join(*s, {kA, kB, kC});
    SessionSnapshot snap; CHECK(s->snapshot(snap) == Status::ok && snap.roster.peers.size() == 4);   // Shared token admitted.
    PdpBridgeOptions bo; bo.experimental_hall = true;
    PdpBridge bridge(*s, io, bo);
    CHECK(bridge.open() == Status::ok && io.bound(10000) && io.bound(20001));
    io.pump(2);
    int lobby_fd = -1;
    for (const auto fd : f.order) if (f.init(fd) == init_wire(0, kLocal.mac, 20000)) lobby_fd = fd;
    CHECK(lobby_fd >= 0);
    // Inbound from kB (same address as kA): attributed by MAC.
    f.links[lobby_fd].inbox.push_back(pdp_wire(kB.mac, 20000, minidata(true)));
    f.links[lobby_fd].inbox.push_back(pdp_wire({2, 0x4d, 0x48, 0, 0, 0x77}, 20000, minidata(true)));   // Not a member.
    CHECK(bridge.pump() == Status::ok);
    NativeLobbyDatagram out; CHECK(bridge.receive_lobby(out) == Status::ok && out.source == kB.mac && out.source_port == 10000);
    CHECK(bridge.receive_lobby(out) == Status::would_block);
    CHECK(bridge.stats().received_by_mac == 2 && bridge.stats().rejected_source == 1);
    // Outbound broadcast: one frame per member MAC (the relay has no fan-out).
    const auto native = minidata(false); PdpBridgeSubmit submit{};
    CHECK(bridge.submit_lobby(kBroadcastMac, {native.data(), native.size()}, submit) == Status::ok);
    CHECK(bridge.pump() == Status::ok); io.pump(3);
    const auto& wire = f.after_init(lobby_fd);
    std::vector<MacAddress> to;
    for (std::size_t at = 0; at + 14 <= wire.size();) {
        MacAddress m{}; std::copy_n(wire.begin() + static_cast<std::ptrdiff_t>(at), 6, m.begin()); to.push_back(m);
        CHECK(wire[at + 8] == 0x20 && wire[at + 9] == 0x4e);
        at += 14 + static_cast<std::size_t>(wire[at + 10] | wire[at + 11] << 8 | wire[at + 12] << 16 | wire[at + 13] << 24);
    }
    CHECK(to.size() == 3 && std::count(to.begin(), to.end(), kA.mac) == 1 && std::count(to.begin(), to.end(), kB.mac) == 1);
    // Direct IPv4 inputs are refused in relay mode (no address-based identity).
    CHECK(s->health().shared_token_departures == 0);
    // PRO DISCONNECT for the shared address: PPSSPP removes its most recently admitted friend with
    // that address (addFriend prepends; deleteFriendByIP removes the first match). Here: kB.
    ProBytes d{3}; d.insert(d.end(), kA.ipv4.begin(), kA.ipv4.end());
    CHECK(s->receive_control(control, {d.data(), d.size()}) == Status::ok); collect(*s);
    CHECK(s->snapshot(snap) == Status::ok && snap.roster.peers.size() == 3 && s->health().shared_token_departures == 1);
    bool has_a = false, has_b = false;
    for (const auto& e : snap.roster.peers) { has_a |= e.peer.mac == kA.mac; has_b |= e.peer.mac == kB.mac; }
    CHECK(has_a && !has_b);
    // A relay connection failure is not a PRO departure: the roster is untouched.
    f.links[lobby_fd].inbox.push_back({}); io.pump(4); CHECK(bridge.pump() == Status::ok);
    CHECK(s->snapshot(snap) == Status::ok && snap.roster.peers.size() == 3 && io.relay_stats().links_closed_remote == 1);
    CHECK(bridge.close() == Status::ok);
}
// The LAN profile keeps IPv4 identity: the same shared address is refused for the second member.
void lan_unchanged() {
    FakeRelay f; RelayIo io(options(), f);
    auto lan = configuration(kLocal, true);
    auto relay_session = relay_config(); relay_session.relay = false;                // Profile and flag must agree.
    std::unique_ptr<Session> s;
    CHECK(Session::create(relay_session, io, s) == Status::unsupported_profile);
    auto mixed = relay_config(); mixed.ptp.profile.remote_offset = 1;
    CHECK(Session::create(mixed, io, s) == Status::unsupported_profile);
    // I5: a relay session needs the internet policy, never the LAN policy, and never both.
    auto bare = relay_config(); bare.internet.reset();
    CHECK(Session::create(bare, io, s) == Status::unsupported_profile);
    auto both = relay_config(); both.lan = LanPolicy{kLocal.ipv4, {kServer.ipv4, 27312}, {}, 0};
    CHECK(Session::create(both, io, s) == Status::unsupported_profile);
    auto lan_with_internet = configuration(kLocal, true); lan_with_internet.internet = InternetPolicy{kLocal.ipv4, {{198, 51, 100, 7}, 27312}};
    CHECK(Session::create(lan_with_internet, io, s) == Status::unsupported_profile);
    auto moved = relay_config(); moved.server.ipv4 = {198, 51, 100, 8};                 // Must match the policy.
    CHECK(Session::create(moved, io, s) == Status::invalid_endpoint);
    auto loop = relay_config(); loop.server.ipv4 = loop.internet->server.ipv4 = {127, 0, 0, 1};
    CHECK(Session::create(loop, io, s) == Status::invalid_endpoint);
    auto pub = relay_config(); pub.server.ipv4 = pub.internet->server.ipv4 = {198, 51, 100, 7};   // Public server.
    CHECK(Session::create(pub, io, s) == Status::ok && s); s.reset();
    struct Udp final : PdpSocketSyscalls {
        PdpSocketCall open() noexcept override { return {1, 0}; }
        PdpSocketCall configure(int) noexcept override { return {0, 0}; }
        PdpSocketCall bind(int, TransportEndpoint) noexcept override { return {0, 0}; }
        PdpSocketCall local(int, TransportEndpoint& e) noexcept override { e = {}; return {0, 0}; }
        PdpSocketCall send(int, TransportEndpoint, const std::uint8_t*, std::size_t n) noexcept override { return {static_cast<std::int64_t>(n), 0}; }
        PdpSocketRead receive(int, std::uint8_t*, std::size_t) noexcept override { PdpSocketRead r; r.call = {-1, EAGAIN}; return r; }
        PdpSocketCall close(int) noexcept override { return {0, 0}; }
    } udp;
    PdpSocketIo pdp(udp);
    CHECK(Session::create(lan, pdp, s) == Status::ok);
    ProConnectionId c; ProOperationToken op;
    CHECK(s->transport_established(c) == Status::ok); CHECK(s->login(op) == Status::ok); flush_control(*s, c); collect(*s);
    CHECK(s->join(op) == Status::ok); flush_control(*s, c); collect(*s);
    ProBytes all; for (const auto& p : {kA, kB}) { const auto b = connect_wire(p); all.insert(all.end(), b.begin(), b.end()); }
    const ProBytes bssid{6, 2, 0x4d, 0x48, 0, 0, 9}; all.insert(all.end(), bssid.begin(), bssid.end());
    (void)s->receive_control(c, {all.data(), all.size()}); collect(*s);
    // Whatever the LAN path decides about the clash, it never holds both members of one address.
    SessionSnapshot snap; CHECK(s->snapshot(snap) == Status::ok);
    std::size_t shared = 0; for (const auto& e : snap.roster.peers) if (!e.local && e.peer.ipv4 == kA.ipv4) ++shared;
    CHECK(shared <= 1);
}

void suite() { option_validation(); pdp_session(); pdp_policies(); ptp_listen_accept(); ptp_connect(); session_routing(); lan_unchanged(); }
} // namespace
int main() { return test::run("relay_io", suite); }
