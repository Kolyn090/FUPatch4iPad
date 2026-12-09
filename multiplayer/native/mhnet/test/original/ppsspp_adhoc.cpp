#include "ppsspp_adhoc.hpp"
#include "nodes.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

// References are to multiplayer/references/ppsspp (commit in UPSTREAM.md):
//   A = Core/HLE/sceNetAdhoc.cpp, T = Core/HLE/AdhocTransportP2P.cpp, P = Core/HLE/proAdhoc.cpp.
// Relay mode (I3) follows R = Core/HLE/AdhocTransportRelay.cpp at the same commit (read through the
// web, not imported; cited by function name) and the aemu_postoffice client contract (§14 of
// INTERNET_MULTIPLAYER_INVESTIGATION.md; ext/aemu_postoffice/client/postoffice_client.h). The wire
// bytes are written here by hand; neither SimPostoffice's helpers nor MHNet's I2 codec are used.
namespace og {
namespace {
constexpr std::uint32_t kInvalidSocketId = 0x80410701, kInvalidAddr = 0x80410702, kInvalidPort = 0x80410703,
    kInvalidDatalen = 0x80410705, kWouldBlock = 0x80410709, kPortInUse = 0x8041070a, kNotConnected = 0x8041070B,
    kDisconnected = 0x8041070c, kNotOpened = 0x8040070D, kNotListened = 0x8040070E, kInvalidArg = 0x80410711,
    kConnectionRefused = 0x80410718;
enum { kClosed = 0, kListen = 1, kSynSent = 2, kSynRcvd = 3, kEstablished = 4 };
constexpr int kMss = 1444, kMaxSocket = 255;
constexpr std::uint32_t kNetNoSpace = 0x80410001;   // ERROR_NET_NO_SPACE (NetInetConstants.h).
constexpr std::uint32_t kRelayPtpMax = 50 * 1024, kRelayPdpMax = 10 * 1024;   // postoffice_client.h block limits.
constexpr std::uint64_t kRelayDisableAfterUs = 15'000'000;  // RELAY_FAILURE_DISABLE_THRESHOLD_SEC (AdhocTransport.h).
void le16(std::vector<std::uint8_t>& b, std::uint16_t v) { b.push_back(static_cast<std::uint8_t>(v)); b.push_back(static_cast<std::uint8_t>(v >> 8)); }
void le32(std::vector<std::uint8_t>& b, std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i))); }
void wire_mac(std::vector<std::uint8_t>& b, const Mac& m) { b.insert(b.end(), m.begin(), m.end()); b.push_back(0); b.push_back(0); }
std::uint32_t rd32(const std::uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
const Mac kBroadcast{0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
bool zero(const Mac& m) { return m == Mac{}; }
[[noreturn]] void unsupported(const std::string& what) { throw GuestError("PPSSPP model: " + what + " (blocking adhoc calls are not modelled)"); }
} // namespace

std::map<std::uint32_t, std::pair<std::string, std::uint32_t>> psp_import_stubs(const std::string& elf_path) {
    const auto elf = read_file(elf_path);
    auto u32 = [&](std::size_t o) { std::uint32_t v; std::memcpy(&v, elf.data() + o, 4); return v; };
    auto u16 = [&](std::size_t o) { std::uint16_t v; std::memcpy(&v, elf.data() + o, 2); return v; };
    const auto shoff = u32(0x20); const auto shentsize = u16(0x2e), shnum = u16(0x30), shstrndx = u16(0x32);
    struct Sec { std::uint32_t name, type, addr, off, size; };
    std::vector<Sec> secs;
    for (unsigned i = 0; i < shnum; ++i) { const auto o = shoff + i * shentsize; secs.push_back({u32(o), u32(o + 4), u32(o + 12), u32(o + 16), u32(o + 20)}); }
    auto name = [&](std::uint32_t n) { return std::string(reinterpret_cast<const char*>(elf.data() + secs[shstrndx].off + n)); };
    auto va2off = [&](std::uint32_t va) -> std::size_t {
        for (auto& s : secs) if (s.addr && s.type != 8 && va >= s.addr && va < s.addr + s.size) return s.off + va - s.addr;
        throw GuestError("EBOOT.ELF: unmapped address");
    };
    std::map<std::uint32_t, std::pair<std::string, std::uint32_t>> out;
    for (auto& s : secs) {
        if (name(s.name) != ".lib.stub") continue;
        for (std::size_t o = s.off; o < s.off + s.size;) {
            const auto lib = u32(o); const auto entsize = elf[o + 8]; const auto nfunc = u16(o + 10);
            const auto nids = u32(o + 12), stubs = u32(o + 16);
            const std::string libname(reinterpret_cast<const char*>(elf.data() + va2off(lib)));
            for (unsigned k = 0; k < nfunc; ++k) out[stubs + 8 * k] = {libname, u32(va2off(nids) + 4 * k)};
            o += entsize * 4u;
        }
    }
    if (out.empty()) throw GuestError("EBOOT.ELF has no .lib.stub");
    return out;
}

PpssppAdhoc::PpssppAdhoc(PspGuest& g, World& w, const Hunter& self) : g_(g), w_(w), mac_(self.mac), ip_(self.ip) { next_port_ = 97u * self.mac[5]; }

std::uint32_t PpssppAdhoc::ret(const char* fn, std::uint32_t v) {
    char b[48]; std::snprintf(b, sizeof b, "%s=%x", fn, v);
    if (v >= 0x80000000u) results[b] += 1;
    return v;
}
int PpssppAdhoc::new_id() { for (int i = 1; i <= kMaxSocket; ++i) if (!sockets.count(i)) return i; throw GuestError("PPSSPP model: out of socket ids"); }
// P resolveMAC: the local MAC, else a friend (members stay in the friends list after leaving, with left_at).
bool PpssppAdhoc::resolve_mac(const Mac& m, Ip& ip) const {
    if (m == mac_) { ip = ip_; return true; }
    auto it = w_.pro.known.find(m); if (it == w_.pro.known.end()) return false;
    ip = it->second; return true;
}
bool PpssppAdhoc::resolve_ip(const Ip& ip, Mac& m) const {
    if (ip == ip_) { m = mac_; return true; }
    for (const auto& k : w_.pro.known) if (k.second == ip) { m = k.first; return true; }
    return false;
}
// A ptpPeerGone (lines 859-887): a connection to a peer that left the group fails once its
// unacknowledged data is older than (rexmt_cnt + 1) * rexmt_int at a rexmt_int check.
bool PpssppAdhoc::peer_gone(const Socket& s) const {
    auto it = w_.pro.left_at_us.find(s.paddr);
    const std::uint64_t left = it == w_.pro.left_at_us.end() ? 0 : it->second;
    if (!left) return false;
    std::uint64_t unacked = s.send_after_peer_left_at;
    if (s.last_send_at && s.last_send_at + 10000 >= left && s.last_send_at < left) unacked = s.last_send_at;
    if (!unacked) return false;
    const std::uint64_t interval = static_cast<std::uint64_t>(std::max(1, s.retry_interval));
    const std::uint64_t limit = interval * static_cast<std::uint64_t>(std::max(0, s.retry_count) + 1);
    const std::uint64_t now = w_.now_us;
    if (now - unacked <= limit) return false;
    const std::uint64_t base = std::min(s.established_at, unacked);
    return base + (now - base) / interval * interval > unacked + limit;
}
// A ptpUpdateConnecting + T PtpConnectionUp: a connect in progress completes once the socket is connected.
void PpssppAdhoc::update_connecting(Socket& s) {
    if (relay_on()) { relay_progress(s); if ((s.state == kSynSent || s.state == kSynRcvd) && s.handle) { s.state = kEstablished; s.established_at = w_.now_us; } return; }
    if ((s.state == kSynSent || s.state == kSynRcvd) && w_.net.tcp_established(s.host)) { s.state = kEstablished; s.established_at = w_.now_us; }
}
// A NetAdhocPtp_Connect (lines 4155-4309). A nonblocking connect() to a LAN host reports EINPROGRESS;
// the simulated network decides at once whether a listener answers. A refused connect surfaces at
// the next attempt (ECONNREFUSED) and every later one ("refused before").
int PpssppAdhoc::connect(int id, std::uint32_t flag) {
    if (relay_on()) return relay_connect(id, flag);
    auto& s = sockets.at(id);
    if (s.state == kSynSent && w_.net.tcp_established(s.host)) { s.state = kEstablished; s.established_at = w_.now_us; }
    if (s.state == kEstablished) return 0;
    if (s.refused) return static_cast<int>(kConnectionRefused);
    if (s.state != kClosed && s.state != kSynSent) return static_cast<int>(kNotOpened);
    Ip ip{};
    if (resolve_mac(s.paddr, ip)) {
        if (s.connect_failed) { ++s.attempts; s.state = kClosed; s.refused = true; return static_cast<int>(kConnectionRefused); }
        if (s.attempts == 0 && w_.net.tcp_connect(s.host, {ip, s.pport}) == SimNet::kRefused) s.connect_failed = true;
        s.state = kSynSent; ++s.attempts;
        if (!flag) unsupported("blocking PtpConnect");
        return static_cast<int>(kWouldBlock);
    }
    if (!s.nobody_since) s.nobody_since = w_.now_us;
    const std::uint64_t limit = static_cast<std::uint64_t>(std::max(0, s.retry_interval)) * static_cast<std::uint64_t>(std::max(0, s.retry_count) + 1);
    if (w_.now_us >= s.nobody_since + limit) { ++s.attempts; s.state = kClosed; s.refused = true; return static_cast<int>(kConnectionRefused); }
    if (!flag) unsupported("blocking PtpConnect to an unknown peer");
    return static_cast<int>(kWouldBlock);
}

// ------------------------------------------------------------------ relay mode (RelayTransport)
bool PpssppAdhoc::relay_on() const { return w_.relay.enabled; }
// A offset_port_simple / reverse_port_simple (lines 793-806).
std::uint16_t PpssppAdhoc::offset_port(std::uint16_t port) const {
    if (!port) return 0;
    const auto p = static_cast<std::uint16_t>(port + w_.relay.offset);
    return p ? p : 65535;
}
std::uint16_t PpssppAdhoc::reverse_port(std::uint16_t port) const { return static_cast<std::uint16_t>(port - w_.relay.offset); }
// R handle_relay_connect_failure / _success: failing for RELAY_FAILURE_DISABLE_THRESHOLD_SEC disables
// the relay until ad hoc restarts.
void PpssppAdhoc::relay_failure() {
    ++relay_stats.failures;
    if (!relay_tracking_) { relay_tracking_ = true; relay_failing_since_ = w_.now_us; return; }
    if (!relay_stats.disabled && w_.now_us - relay_failing_since_ >= kRelayDisableAfterUs) { relay_stats.disabled = true; w_.note(mac_text(mac_) + " PPSSPP relay disabled after 15 s of failures"); }
}
void PpssppAdhoc::relay_success() { relay_tracking_ = false; }
// One client-library session: a TCP connection to the postoffice and the 24-byte init record
// (i32 type, src mac + 2 pad, u16 sport, dst mac + 2 pad, u16 dport). The library writes the
// init at once and reports failure only if the server cannot be reached.
int PpssppAdhoc::relay_open(std::int32_t type, std::uint16_t sport, const Mac& dmac, std::uint16_t dport) {
    const int s = w_.net.tcp_open(ip_);
    if (w_.net.tcp_connect(s, w_.relay.server) != 0) { w_.net.tcp_close(s); return -1; }
    std::vector<std::uint8_t> init;
    le32(init, static_cast<std::uint32_t>(type)); wire_mac(init, mac_); le16(init, sport); wire_mac(init, dmac); le16(init, dport);
    w_.net.tcp_send(s, init.data(), init.size());
    return s;
}
bool PpssppAdhoc::relay_pull(int sock, std::vector<std::uint8_t>& in) {
    if (sock < 0) return false;
    for (;;) {
        std::uint8_t buf[4096]; const long k = w_.net.tcp_recv(sock, buf, sizeof buf);
        if (k > 0) { in.insert(in.end(), buf, buf + k); continue; }
        return k == SimNet::kAgain;
    }
}
void PpssppAdhoc::relay_close(Socket& s) {
    if (s.relay >= 0) w_.net.tcp_close(s.relay);
    s.relay = -1;
    for (auto* q : {&s.accepting, &s.backlog}) { for (auto& i : *q) w_.net.tcp_close(i.sock); q->clear(); }   // R closeRelayBacklog.
}
// R connect thread (ptp_connect_v4): the handle exists once the success record (10 bytes, contents
// ignored by the library) has arrived; a close before it is the thread's CONNECTION_REFUSED.
void PpssppAdhoc::relay_progress(Socket& s) {
    if (!s.ptp || s.state == kListen || s.relay < 0) return;
    const bool alive = relay_pull(s.relay, s.rin);
    if (!s.handle) {
        if (s.rin.size() >= 10) { s.handle = true; s.rin.erase(s.rin.begin(), s.rin.begin() + 10); ++relay_stats.connects; return; }
        if (!alive) { w_.net.tcp_close(s.relay); s.relay = -1; s.connect_failed = true; ++relay_stats.connect_closed;
                      w_.note(mac_text(mac_) + " PPSSPP relay connect to " + mac_text(s.paddr) + " closed without a record"); }
        return;
    }
    if (!alive) s.dead = true;
}
// R fillRelayPtpQueue: blocks of 1..51200 bytes; the next one becomes readable 950 us + 0.65 us/byte
// after the previous. A zero-size or oversized block is fatal in the 5605688f library (§14.0).
void PpssppAdhoc::fill_queue(Socket& s) {
    relay_progress(s);
    while (s.handle && s.queued < static_cast<std::size_t>(std::max(s.buffer, 1)) && s.rin.size() >= 4) {
        const auto size = rd32(s.rin.data());
        if (size == 0 || size > kRelayPtpMax) { ++relay_stats.fatal_blocks; s.dead = true; s.rin.clear(); w_.note(mac_text(mac_) + " PPSSPP relay block size " + std::to_string(size) + " is fatal"); return; }
        if (s.rin.size() < 4 + size) return;
        Socket::Block b; b.bytes.assign(s.rin.begin() + 4, s.rin.begin() + 4 + size);
        b.at = s.queue.empty() ? w_.now_us : std::max(w_.now_us, s.queue.back().at + 950 + size * 13 / 20);
        s.rin.erase(s.rin.begin(), s.rin.begin() + 4 + size);
        s.queued += size; s.queue.push_back(std::move(b)); ++relay_stats.blocks;
    }
}
// R relayPtpReadable: the bytes of the blocks already readable, in order.
std::size_t PpssppAdhoc::readable(const Socket& s) const {
    std::size_t n = 0;
    for (const auto& b : s.queue) { if (b.at > w_.now_us) break; n += b.bytes.size() - b.off; }
    return n;
}
// R fillRelayBacklog: up to backlog_size connections are accepted ahead of the game. Each notice
// (10 bytes naming the connector) becomes an accept session (init type 3 from the listen port);
// it joins the backlog when its record arrives. A dead listener is closed and re-created.
void PpssppAdhoc::fill_backlog(Socket& l) {
    if (l.relay < 0) {
        if (relay_stats.disabled) return;
        l.relay = relay_open(1, static_cast<std::uint16_t>(l.lport + w_.relay.offset), Mac{}, 0);   // R: lport + portOffset.
        if (l.relay < 0) { relay_failure(); return; }
        relay_success();
    }
    if (!relay_pull(l.relay, l.rin)) { relay_failure(); w_.net.tcp_close(l.relay); l.relay = -1; l.rin.clear(); return; }
    // ptp_accept blocks until its accept session resolves, so one notice is handled at a time.
    while (l.rin.size() >= 10 && l.accepting.empty() && l.backlog.size() < l.backlog_size) {
        Socket::Incoming i; std::copy_n(l.rin.begin(), 6, i.mac.begin()); i.port = static_cast<std::uint16_t>(l.rin[8] | (l.rin[9] << 8));
        l.rin.erase(l.rin.begin(), l.rin.begin() + 10); ++relay_stats.notices;
        i.sock = relay_open(3, static_cast<std::uint16_t>(l.lport + w_.relay.offset), i.mac, i.port);
        if (i.sock < 0) { relay_failure(); continue; }
        l.accepting.push_back(std::move(i));
    }
    for (auto it = l.accepting.begin(); it != l.accepting.end();) {
        const bool alive = relay_pull(it->sock, it->in);
        if (it->in.size() >= 10) { it->in.erase(it->in.begin(), it->in.begin() + 10); it->acked = true; relay_success(); l.backlog.push_back(std::move(*it)); it = l.accepting.erase(it); continue; }
        if (!alive) { w_.net.tcp_close(it->sock); ++relay_stats.accept_lost; it = l.accepting.erase(it); continue; }
        ++it;
    }
}
void PpssppAdhoc::poll() {
    if (!relay_on()) return;
    for (auto& e : sockets) {
        auto& s = e.second; if (!s.ptp) continue;
        if (s.state == kListen) { if (w_.relay.auto_accept) fill_backlog(s); }
        else fill_queue(s);
    }
}
// A NetAdhocPtp_Connect (4155) with R PtpConnect / ptp_connect_postoffice: while no handle exists every
// call reports EAGAIN (SYN_SENT, WOULD_BLOCK); a finished, refused thread is simply started again on
// the next call (R ptp_connect_postoffice), so relay refusals surface as retries, not as REFUSED.
int PpssppAdhoc::relay_connect(int id, std::uint32_t flag) {
    auto& s = sockets.at(id);
    relay_progress(s);
    if (s.state == kSynSent && s.handle) { s.state = kEstablished; s.established_at = w_.now_us; }
    if (s.state == kEstablished) return 0;
    if (s.refused) return static_cast<int>(kConnectionRefused);
    if (s.state != kClosed && s.state != kSynSent) return static_cast<int>(kNotOpened);
    Ip ip{};
    if (resolve_mac(s.paddr, ip)) {
        if (s.handle) { ++s.attempts; s.state = kEstablished; s.established_at = w_.now_us; return 0; }
        if (s.relay < 0 && !relay_stats.disabled) {
            s.connect_failed = false; ++relay_stats.connect_attempts;
            s.relay = relay_open(2, offset_port(s.lport), s.paddr, offset_port(s.pport));
            if (s.relay < 0) s.connect_failed = true;
        }
        s.state = kSynSent; ++s.attempts;
        if (!flag) unsupported("blocking PtpConnect");
        return static_cast<int>(kWouldBlock);
    }
    if (!s.nobody_since) s.nobody_since = w_.now_us;
    const std::uint64_t limit = static_cast<std::uint64_t>(std::max(0, s.retry_interval)) * static_cast<std::uint64_t>(std::max(0, s.retry_count) + 1);
    if (w_.now_us >= s.nobody_since + limit) { ++s.attempts; s.state = kClosed; s.refused = true; return static_cast<int>(kConnectionRefused); }
    if (!flag) unsupported("blocking PtpConnect to an unknown peer");
    return static_cast<int>(kWouldBlock);
}
// R pdp_postoffice_recover: (re)create the PDP session lazily; init type 0 from offset_port(lport).
bool PpssppAdhoc::pdp_recover(Socket& s) {
    if (relay_stats.disabled) return false;
    if (s.relay >= 0) return true;
    s.relay = relay_open(0, offset_port(s.lport), Mac{}, 0); s.rin.clear();
    if (s.relay < 0) { relay_failure(); return false; }
    relay_success(); return true;
}

void PpssppAdhoc::install(const std::map<std::uint32_t, std::pair<std::string, std::uint32_t>>& stubs) {
    using F = std::function<std::uint32_t(PspGuest&)>;
    std::map<std::pair<std::string, std::uint32_t>, std::pair<const char*, F>> table;
    auto def = [&](const char* lib, std::uint32_t nid, const char* fn, F f) { table[{lib, nid}] = {fn, std::move(f)}; };
    auto arg = [](PspGuest& g, int i) { return static_cast<std::uint32_t>(g.arg(i)); };
    auto rmac = [](PspGuest& g, std::uint32_t a) { Mac m{}; g.read(a, m.data(), 6); return m; };

    // sceKernelGetSystemTimeWide / sceKernelSysClock2USecWide: the harness clock (microseconds).
    def("ThreadManForUser", 0x82BC5777, "GetSystemTimeWide", [this](PspGuest& g) { g.set_result(w_.now_us); return static_cast<std::uint32_t>(w_.now_us); });
    def("ThreadManForUser", 0xE1619D7C, "SysClock2USecWide", [arg](PspGuest& g) {
        const std::uint64_t clock = arg(g, 0) | static_cast<std::uint64_t>(arg(g, 1)) << 32;
        if (arg(g, 2)) g.put<std::uint32_t>(arg(g, 2), static_cast<std::uint32_t>(clock / 1000000));
        if (arg(g, 3)) g.put<std::uint32_t>(arg(g, 3), static_cast<std::uint32_t>(clock % 1000000));
        return 0u; });
    def("sceNet", 0x0BF0A3AE, "GetLocalEtherAddr", [this, arg](PspGuest& g) { g.write(arg(g, 0), mac_.data(), 6); return 0u; });

    // A sceNetAdhocPtpOpen (3910) + T PtpOpen (592): socket, bind, then a nonblocking connect.
    def("sceNetAdhoc", 0x877F6D66, "PtpOpen", [=](PspGuest& g) -> std::uint32_t {
        const auto smac_at = arg(g, 0), dmac_at = arg(g, 2), dport = arg(g, 3); auto sport = arg(g, 1);
        auto bufsize = static_cast<std::int32_t>(arg(g, 4)); const auto rexmt_int = static_cast<std::int32_t>(arg(g, 5)), rexmt_cnt = static_cast<std::int32_t>(arg(g, 6)); const auto flag = arg(g, 7);
        if (!smac_at || !dmac_at || flag) return ret("PtpOpen", kInvalidArg);
        const Mac smac = rmac(g, smac_at), dmac = rmac(g, dmac_at);
        if (zero(smac) || (smac[0] & 1) || zero(dmac)) return ret("PtpOpen", kInvalidAddr);
        if ((dport & 0xffff) == 0 || (dport & 0xffff) == 0xffff) return ret("PtpOpen", kInvalidPort);
        if (bufsize <= 0) bufsize = kMss;
        if (rexmt_int < 0 || rexmt_cnt < 0) return ret("PtpOpen", kInvalidArg);
        const int id = new_id(); Socket s; s.ptp = true;
        if (relay_on() && sport == 0) {
            // R ptp_open_postoffice: a zero source port becomes get_random_unused_ptp_port(). PPSSPP picks
            // at random; the model takes the next unused port of a deterministic per-hunter sequence.
            for (;;) {
                const auto p = static_cast<std::uint16_t>(40000 + (next_port_++ % 20000));
                bool used = false; for (const auto& o : sockets) used = used || (o.second.ptp && o.second.lport == p);
                if (!used) { sport = p; break; }
            }
        }
        if (!relay_on()) {   // R ptp_open_postoffice creates no host socket: the connect makes the session.
            s.host = w_.net.tcp_open(ip_);
            if (w_.net.tcp_bind(s.host, static_cast<std::uint16_t>(sport)) != 0) { w_.net.tcp_close(s.host); return ret("PtpOpen", 0x80410710); }
        }
        s.paddr = dmac; s.lport = static_cast<std::uint16_t>(sport); s.pport = static_cast<std::uint16_t>(dport);
        s.buffer = bufsize; s.retry_interval = rexmt_int; s.retry_count = rexmt_cnt;
        sockets[id] = s;
        (void)connect(id, 1);   // NetAdhocPtp_Connect(i + 1, rexmt_int, 1, false)
        return static_cast<std::uint32_t>(id); });
    def("sceNetAdhoc", 0xFC6FC07B, "PtpConnect", [=](PspGuest& g) -> std::uint32_t {
        const int id = static_cast<int>(arg(g, 0));
        if (!sockets.count(id) || !sockets[id].ptp) return ret("PtpConnect", kInvalidSocketId);
        return ret("PtpConnect", static_cast<std::uint32_t>(connect(id, arg(g, 2)))); });
    // A sceNetAdhocPtpListen (4375) + T PtpListen (804).
    def("sceNetAdhoc", 0xE08BDAC1, "PtpListen", [=](PspGuest& g) -> std::uint32_t {
        const auto smac_at = arg(g, 0), sport = arg(g, 1); auto bufsize = static_cast<std::int32_t>(arg(g, 2));
        if (!smac_at) return ret("PtpListen", kInvalidArg);
        if (bufsize <= 0) bufsize = kMss;
        const int id = new_id(); Socket s; s.ptp = true;
        if (relay_on()) {   // R ptp_listen_postoffice + _recover: init type 1 from lport + portOffset.
            if (relay_stats.disabled) return ret("PtpListen", kNetNoSpace);
            s.relay = relay_open(1, static_cast<std::uint16_t>(sport + w_.relay.offset), Mac{}, 0);
            if (s.relay < 0) relay_failure(); else relay_success();
            s.backlog_size = static_cast<std::size_t>(std::max<std::int32_t>(1, static_cast<std::int32_t>(arg(g, 5))));
        } else {
            s.host = w_.net.tcp_open(ip_);
            if (w_.net.tcp_bind(s.host, static_cast<std::uint16_t>(sport)) != 0) { w_.net.tcp_close(s.host); return ret("PtpListen", kPortInUse); }
            w_.net.tcp_listen(s.host);
        }
        s.state = kListen; s.lport = static_cast<std::uint16_t>(sport); s.buffer = bufsize;
        s.retry_interval = static_cast<std::int32_t>(arg(g, 3)); s.retry_count = static_cast<std::int32_t>(arg(g, 4));
        sockets[id] = s; return static_cast<std::uint32_t>(id); });
    // A sceNetAdhocPtpAccept (4091) + T PtpAccept (738) + A AcceptPtpSocket (3974).
    def("sceNetAdhoc", 0x9DF81198, "PtpAccept", [=](PspGuest& g) -> std::uint32_t {
        const int id = static_cast<int>(arg(g, 0)); const auto mac_at = arg(g, 1), port_at = arg(g, 2), flag = arg(g, 4);
        if (!sockets.count(id) || !sockets[id].ptp) return ret("PtpAccept", kInvalidSocketId);
        auto& l = sockets[id]; if (l.state != kListen) return ret("PtpAccept", kNotListened);
        if (relay_on()) {   // R ptp_accept_postoffice: the backlog is filled here too (1.20.4: only here).
            fill_backlog(l);
            if (l.backlog.empty()) { if (!flag) unsupported("blocking PtpAccept"); return ret("PtpAccept", kWouldBlock); }
            auto in = std::move(l.backlog.front()); l.backlog.pop_front();
            const Socket listener = l;   // `l` may move when the map grows.
            const int nid = new_id(); Socket s; s.ptp = true; s.attempts = 1;
            s.retry_interval = listener.retry_interval; s.retry_count = listener.retry_count; s.buffer = listener.buffer;
            s.lport = listener.lport; s.paddr = in.mac; s.pport = reverse_port(in.port); s.state = kEstablished; s.established_at = w_.now_us;
            s.relay = in.sock; s.handle = true; s.rin = std::move(in.in);
            sockets[nid] = std::move(s); ++relay_stats.accepted;
            if (mac_at) g.write(mac_at, in.mac.data(), 6);
            if (port_at) g.put<std::uint16_t>(port_at, reverse_port(in.port));
            return static_cast<std::uint32_t>(nid);
        }
        Addr peer{}; const int ns = w_.net.tcp_accept(l.host, peer);
        if (ns < 0) { if (!flag) unsupported("blocking PtpAccept"); return ret("PtpAccept", kWouldBlock); }
        Mac m{};
        if (!resolve_ip(peer.ip, m)) { w_.net.tcp_close(ns); return ret("PtpAccept", 0xffffffffu); }
        const int nid = new_id(); Socket s; s.ptp = true; s.host = ns; s.attempts = 1;
        s.retry_interval = l.retry_interval; s.retry_count = l.retry_count; s.buffer = l.buffer;
        s.lport = l.lport; s.paddr = m; s.pport = peer.port; s.state = kEstablished; s.established_at = w_.now_us;
        sockets[nid] = s;
        if (mac_at) g.write(mac_at, m.data(), 6);
        if (port_at) g.put<std::uint16_t>(port_at, peer.port);
        return static_cast<std::uint32_t>(nid); });
    // A sceNetAdhocPtpSend (4450) + T PtpSend (954) + ptpSendToPeer (116). The send-buffer timing
    // model (ptpSendMustWait, ptpUndelivered) is not modelled: every send is accepted when the socket is.
    def("sceNetAdhoc", 0x4DA4C788, "PtpSend", [=](PspGuest& g) -> std::uint32_t {
        const int id = static_cast<int>(arg(g, 0)); const auto data = arg(g, 1), len_at = arg(g, 2), flag = arg(g, 4);
        if (!len_at) return ret("PtpSend", kInvalidArg);
        if (!sockets.count(id) || !sockets[id].ptp) return ret("PtpSend", kInvalidSocketId);
        auto& s = sockets[id];
        if (relay_on() && (s.state == kEstablished || s.state == kSynSent)) {
            // R ptp_send_postoffice: no handle yet -> WOULD_BLOCK; a dead session -> DISCONNECTED; a
            // send is clamped to one block (the game resends the rest).
            auto len = static_cast<std::int32_t>(g.get<std::uint32_t>(len_at));
            if (len == 0) return 0;
            if (len < 0 || !data) return ret("PtpSend", kInvalidDatalen);
            if (relay_stats.disabled) { s.state = kClosed; return ret("PtpSend", kDisconnected); }
            relay_progress(s);
            if (!s.handle) { if (!flag) unsupported("blocking PtpSend"); return ret("PtpSend", kWouldBlock); }
            if (peer_gone(s) || s.dead) { s.state = kClosed; return ret("PtpSend", kDisconnected); }
            len = std::min<std::int32_t>(len, static_cast<std::int32_t>(kRelayPtpMax));
            std::vector<std::uint8_t> b; le32(b, static_cast<std::uint32_t>(len)); b.resize(4 + static_cast<std::size_t>(len)); g.read(data, b.data() + 4, static_cast<std::size_t>(len));
            const long sent = w_.net.tcp_send(s.relay, b.data(), b.size());
            if (sent < 0) { s.dead = true; s.state = kClosed; return ret("PtpSend", kDisconnected); }
            const auto left = w_.pro.left_at_us.count(s.paddr) ? w_.pro.left_at_us.at(s.paddr) : 0;   // ptpNoteSend.
            if (!left) s.send_after_peer_left_at = 0; else if (!s.send_after_peer_left_at) s.send_after_peer_left_at = w_.now_us;
            s.last_send_at = w_.now_us;
            g.put<std::uint32_t>(len_at, static_cast<std::uint32_t>(len));
            return 0;
        }
        if (s.state == kEstablished || s.state == kSynSent) {
            const auto len = static_cast<std::int32_t>(g.get<std::uint32_t>(len_at));
            if (len == 0) return 0;
            if (len < 0 || !data) return ret("PtpSend", kInvalidDatalen);
            long sent = SimNet::kReset;
            if (!peer_gone(s)) { std::vector<std::uint8_t> b(static_cast<std::size_t>(len)); g.read(data, b.data(), b.size()); sent = w_.net.tcp_send(s.host, b.data(), b.size()); }
            if (sent > 0) {
                const auto left = w_.pro.left_at_us.count(s.paddr) ? w_.pro.left_at_us.at(s.paddr) : 0;   // ptpNoteSend (892).
                if (!left) s.send_after_peer_left_at = 0; else if (!s.send_after_peer_left_at) s.send_after_peer_left_at = w_.now_us;
                s.last_send_at = w_.now_us;
                g.put<std::uint32_t>(len_at, static_cast<std::uint32_t>(sent));
                if (s.state == kSynSent) { s.state = kEstablished; s.established_at = w_.now_us; }
                return 0;
            }
            if (sent == SimNet::kAgain || (s.state == kSynSent && sent == SimNet::kNotConn)) { if (!flag) unsupported("blocking PtpSend"); return ret("PtpSend", kWouldBlock); }
            s.state = kClosed; return ret("PtpSend", kDisconnected);
        }
        if (s.state == kClosed && s.attempts > 0) return ret("PtpSend", kDisconnected);
        return ret("PtpSend", kNotConnected); });
    // A sceNetAdhocPtpRecv (4528) + T PtpRecv (1005): 0 bytes (the peer's FIN) or an error closes it.
    def("sceNetAdhoc", 0x8BEA2B3E, "PtpRecv", [=](PspGuest& g) -> std::uint32_t {
        const int id = static_cast<int>(arg(g, 0)); const auto buf = arg(g, 1), len_at = arg(g, 2), flag = arg(g, 4);
        if (!buf || !len_at || static_cast<std::int32_t>(g.get<std::uint32_t>(len_at)) <= 0) return ret("PtpRecv", kInvalidArg);
        if (!sockets.count(id) || !sockets[id].ptp) return ret("PtpRecv", kInvalidSocketId);
        auto& s = sockets[id];
        if (relay_on() && (s.state == kEstablished || s.state == kSynSent)) {
            // R ptp_recv_postoffice: a byte stream over the paced block queue. DISCONNECTED only once
            // the session is dead and every byte received before has been read.
            if (relay_stats.disabled) { s.state = kClosed; return ret("PtpRecv", kDisconnected); }
            if (!s.handle) { relay_progress(s); if (!s.handle) { if (!flag) unsupported("blocking PtpRecv"); return ret("PtpRecv", kWouldBlock); } }
            if (peer_gone(s)) { s.state = kClosed; return ret("PtpRecv", kDisconnected); }
            fill_queue(s);
            const auto avail = readable(s);
            if (!avail) {
                if (s.dead && s.queue.empty()) {
                    s.state = kClosed;
                    char note[96]; std::snprintf(note, sizeof note, "PtpRecv id %d %s -> DISCONNECTED (relay session dead)", id, mac_text(s.paddr).c_str());
                    w_.note(note);
                    return ret("PtpRecv", kDisconnected);
                }
                if (!flag) unsupported("blocking PtpRecv");
                return ret("PtpRecv", kWouldBlock);
            }
            std::size_t want = std::min<std::size_t>(g.get<std::uint32_t>(len_at), avail), copied = 0;
            while (want) {
                auto& b = s.queue.front(); const auto n = std::min(want, b.bytes.size() - b.off);
                g.write(buf + static_cast<std::uint32_t>(copied), b.bytes.data() + b.off, n);
                b.off += n; copied += n; want -= n; s.queued -= n;
                if (b.off == b.bytes.size()) s.queue.pop_front();
            }
            g.put<std::uint32_t>(len_at, static_cast<std::uint32_t>(copied));
            if (s.state == kSynSent) { s.state = kEstablished; s.established_at = w_.now_us; }
            return 0;
        }
        if (s.state == kEstablished || s.state == kSynSent) {
            const auto cap = g.get<std::uint32_t>(len_at);
            std::vector<std::uint8_t> b(cap);
            const long got = peer_gone(s) ? static_cast<long>(SimNet::kReset) : w_.net.tcp_recv(s.host, b.data(), b.size());
            if (got == SimNet::kAgain || (s.state == kSynSent && got == SimNet::kNotConn)) { if (!flag) unsupported("blocking PtpRecv"); return ret("PtpRecv", kWouldBlock); }
            if (got > 0) {
                g.write(buf, b.data(), static_cast<std::size_t>(got)); g.put<std::uint32_t>(len_at, static_cast<std::uint32_t>(got));
                if (s.state == kSynSent) { s.state = kEstablished; s.established_at = w_.now_us; }
                return 0;
            }
            s.state = kClosed;
            char note[96]; std::snprintf(note, sizeof note, "PtpRecv id %d %s -> DISCONNECTED (%s)", id, mac_text(s.paddr).c_str(), got == 0 ? "peer FIN" : "error");
            w_.note(note);
            return ret("PtpRecv", kDisconnected);
        }
        if (s.state == kClosed && s.attempts > 0) return ret("PtpRecv", kDisconnected);
        return ret("PtpRecv", kNotConnected); });
    // A sceNetAdhocGetPtpStat (3706): copies each PTP socket's state; FIN is never detected here.
    def("sceNetAdhoc", 0xB9685118, "GetPtpStat", [=](PspGuest& g) -> std::uint32_t {
        const auto size_at = arg(g, 0), buf = arg(g, 1);
        std::vector<int> ids; for (auto& s : sockets) if (s.second.ptp) ids.push_back(s.first);
        if (size_at && !buf) { g.put<std::uint32_t>(size_at, static_cast<std::uint32_t>(36 * ids.size())); return 0; }
        if (!size_at || !buf) return ret("GetPtpStat", kInvalidArg);
        const auto want = static_cast<std::size_t>(std::max<std::int32_t>(0, static_cast<std::int32_t>(g.get<std::uint32_t>(size_at)))) / 36;
        std::size_t i = 0;
        for (int id : ids) {
            if (i >= want) break;
            auto& s = sockets[id]; update_connecting(s);
            if (relay_on() && s.state != kListen) fill_queue(s);   // R PtpUpdateRecvStat.
            const auto at = buf + static_cast<std::uint32_t>(36 * i);
            g.put<std::uint32_t>(at, 0); g.put<std::int32_t>(at + 4, id);
            g.write(at + 8, mac_.data(), 6); g.write(at + 14, s.paddr.data(), 6);
            g.put<std::uint16_t>(at + 20, s.lport); g.put<std::uint16_t>(at + 22, s.pport);
            g.put<std::uint32_t>(at + 24, 0);
            g.put<std::uint32_t>(at + 28, static_cast<std::uint32_t>(std::min<std::size_t>(relay_on() ? readable(s) : w_.net.tcp_available(s.host), static_cast<std::size_t>(s.buffer))));
            g.put<std::int32_t>(at + 32, s.state);
            if (i > 0) g.put<std::uint32_t>(buf + static_cast<std::uint32_t>(36 * (i - 1)), at);
            ++i;
        }
        g.put<std::uint32_t>(size_at, static_cast<std::uint32_t>(36 * i)); return 0; });
    // A sceNetAdhocPtpClose (4350) + T PtpClose (783): shutdown(SD_RECEIVE) and close.
    def("sceNetAdhoc", 0x157E6225, "PtpClose", [=](PspGuest& g) -> std::uint32_t {
        const int id = static_cast<int>(arg(g, 0));
        if (arg(g, 1)) return ret("PtpClose", kInvalidArg);
        if (!sockets.count(id) || !sockets[id].ptp) return ret("PtpClose", kInvalidSocketId);
        if (relay_on()) relay_close(sockets[id]); else w_.net.tcp_close(sockets[id].host);   // R ptp_close_postoffice.
        sockets.erase(id); return 0; });
    // A NetAdhocPdpCreate (2030), sceNetAdhocPdpSend (2180), sceNetAdhocPdpRecv (2431), PdpDelete (2733).
    def("sceNetAdhoc", 0x6F92741B, "PdpCreate", [=](PspGuest& g) -> std::uint32_t {
        if (!arg(g, 0)) return ret("PdpCreate", kInvalidArg);
        if (relay_on()) {   // R pdp_create_postoffice: the id is returned even if the eager create fails.
            if (relay_stats.disabled) return ret("PdpCreate", kNetNoSpace);
            const int id = new_id(); Socket s; s.lport = static_cast<std::uint16_t>(arg(g, 1)); s.buffer = static_cast<std::int32_t>(arg(g, 2));
            (void)pdp_recover(s);
            sockets[id] = std::move(s); return static_cast<std::uint32_t>(id);
        }
        const int id = new_id(); Socket s; s.host = w_.net.udp_open(ip_);
        if (w_.net.udp_bind(s.host, static_cast<std::uint16_t>(arg(g, 1))) != 0) { w_.net.udp_close(s.host); return ret("PdpCreate", kPortInUse); }
        s.lport = static_cast<std::uint16_t>(arg(g, 1)); s.buffer = static_cast<std::int32_t>(arg(g, 2));
        sockets[id] = s; return static_cast<std::uint32_t>(id); });
    def("sceNetAdhoc", 0xABED3790, "PdpSend", [=](PspGuest& g) -> std::uint32_t {
        const int id = static_cast<int>(arg(g, 0)); const auto mac_at = arg(g, 1), dport = arg(g, 2) & 0xffff, data = arg(g, 3);
        const auto len = static_cast<std::int32_t>(arg(g, 4));
        if (!mac_at || (arg(g, 6) & ~1u)) return ret("PdpSend", kInvalidArg);
        if (!sockets.count(id) || sockets[id].ptp) return ret("PdpSend", kInvalidSocketId);
        const Mac d = rmac(g, mac_at);
        if (zero(d) || ((d[0] & 1) && d != kBroadcast)) return ret("PdpSend", kInvalidAddr);
        if (dport == 0 || dport == 0xffff) return ret("PdpSend", kInvalidPort);
        if (len < 0 || len > 1444 || (!data && len)) return ret("PdpSend", kInvalidDatalen);
        std::vector<std::uint8_t> b(static_cast<std::size_t>(len)); if (len) g.read(data, b.data(), b.size());
        auto& s = sockets[id];
        if (relay_on()) {
            // R pdp_send_postoffice: a 14-byte header (destination mac + pad, offset_port(dport), u32
            // size) and the payload. A dead session is deleted and re-created on the next call. The
            // relay has no broadcast: A expands it to each group member before the transport.
            auto send_one = [&](const Mac& to) {
                if (!pdp_recover(s)) return;
                std::vector<std::uint8_t> f; wire_mac(f, to); le16(f, offset_port(static_cast<std::uint16_t>(dport))); le32(f, static_cast<std::uint32_t>(len));
                f.insert(f.end(), b.begin(), b.end());
                const bool alive = relay_pull(s.relay, s.rin);
                if (!alive || w_.net.tcp_send(s.relay, f.data(), f.size()) < 0) { relay_failure(); w_.net.tcp_close(s.relay); s.relay = -1; ++relay_stats.pdp_recreated; return; }
                ++relay_stats.pdp_frames;
            };
            if (d == kBroadcast) { for (const auto& m : w_.pro.members) if (m.mac != mac_) send_one(m.mac); }
            else if (d != mac_ && w_.pro.known.count(d)) send_one(d);
            return 0;
        }
        if (d == kBroadcast) {   // Sent to every friend in the group.
            for (const auto& m : w_.pro.members) if (m.mac != mac_) w_.net.udp_send(s.host, {m.ip, static_cast<std::uint16_t>(dport)}, b.data(), b.size());
            return 0;
        }
        Ip ip{}; if (d != mac_ && resolve_mac(d, ip)) w_.net.udp_send(s.host, {ip, static_cast<std::uint16_t>(dport)}, b.data(), b.size());
        return 0; });
    def("sceNetAdhoc", 0xDFE53E03, "PdpRecv", [=](PspGuest& g) -> std::uint32_t {
        const int id = static_cast<int>(arg(g, 0)); const auto mac_at = arg(g, 1), port_at = arg(g, 2), buf = arg(g, 3), len_at = arg(g, 4), flag = arg(g, 6);
        if (!buf || !len_at || (flag & ~1u)) return ret("PdpRecv", kInvalidArg);
        if (!sockets.count(id) || sockets[id].ptp) return ret("PdpRecv", kInvalidSocketId);
        if (relay_on()) {
            // R pdp_recv_postoffice / PdpTakeDatagram: header names the source; port reversed; a size
            // above 10240 is fatal for the library; a dead session is deleted and re-created later.
            auto& s = sockets[id];
            auto none = [&] { if (!flag) unsupported("blocking PdpRecv"); return ret("PdpRecv", kWouldBlock); };
            if (!pdp_recover(s)) return none();
            const bool alive = relay_pull(s.relay, s.rin);
            const std::uint32_t size = s.rin.size() >= 14 ? rd32(s.rin.data() + 10) : 0;
            if (size > kRelayPdpMax || (!alive && s.rin.size() < 14 + size)) {
                if (size > kRelayPdpMax) ++relay_stats.fatal_blocks;
                relay_failure(); w_.net.tcp_close(s.relay); s.relay = -1; s.rin.clear(); ++relay_stats.pdp_recreated; return none();
            }
            if (s.rin.size() < 14 || s.rin.size() < 14 + size) return none();
            Mac m{}; std::copy_n(s.rin.begin(), 6, m.begin()); const auto port = reverse_port(static_cast<std::uint16_t>(s.rin[8] | (s.rin[9] << 8)));
            const auto cap = g.get<std::uint32_t>(len_at);
            if (size > cap) return ret("PdpRecv", 0x80400706);
            if (size) g.write(buf, s.rin.data() + 14, size);
            s.rin.erase(s.rin.begin(), s.rin.begin() + 14 + size);
            g.put<std::uint32_t>(len_at, size);
            if (mac_at) g.write(mac_at, m.data(), 6);
            if (port_at) g.put<std::uint16_t>(port_at, port);
            return 0;
        }
        for (;;) {
            auto d = w_.net.udp_recv(sockets[id].host);
            if (!d) { if (!flag) unsupported("blocking PdpRecv"); return ret("PdpRecv", kWouldBlock); }
            Mac m{}; if (!resolve_ip(d->from.ip, m)) continue;   // Only from the group (T PdpTakeDatagram).
            const auto cap = g.get<std::uint32_t>(len_at);
            if (d->bytes.size() > cap) return ret("PdpRecv", 0x80400706);
            g.write(buf, d->bytes.data(), d->bytes.size()); g.put<std::uint32_t>(len_at, static_cast<std::uint32_t>(d->bytes.size()));
            if (mac_at) g.write(mac_at, m.data(), 6);
            if (port_at) g.put<std::uint16_t>(port_at, d->from.port);
            return 0;
        } });
    def("sceNetAdhoc", 0x7F27BB5E, "PdpDelete", [=](PspGuest& g) -> std::uint32_t {
        const int id = static_cast<int>(arg(g, 0));
        if (!sockets.count(id) || sockets[id].ptp) return ret("PdpDelete", kInvalidSocketId);
        if (relay_on()) { if (sockets[id].relay >= 0) w_.net.tcp_close(sockets[id].relay); } else w_.net.udp_close(sockets[id].host);
        sockets.erase(id); return 0; });

    for (const auto& st : stubs) {
        auto it = table.find(st.second);
        char label[96]; std::snprintf(label, sizeof label, "%s:%08x", st.second.first.c_str(), st.second.second);
        if (it == table.end()) {
            const std::string what = label;
            g_.replace(st.first, what, [what](Guest&) { throw GuestError("PSP import not modelled: " + what); });
            continue;
        }
        const char* fn = it->second.first; F f = it->second.second;
        g_.replace(st.first, fn, [this, fn, f](Guest& g) { calls[fn] += 1; auto& p = static_cast<PspGuest&>(g); const auto v = f(p); if (std::strcmp(fn, "GetSystemTimeWide") != 0) g.set_result(v); });
    }
}

} // namespace og
