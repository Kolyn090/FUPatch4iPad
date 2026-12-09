#include "simpostoffice.hpp"
#include <algorithm>
#include <cstdio>

// Behaviour references are to the I0 contract (INTERNET_MULTIPLAYER_INVESTIGATION.md), section
// numbers in brackets. Byte handling is local to this file on purpose (see the header).
namespace og {
namespace {
constexpr std::size_t kInit = 24, kPdpHeader = 14, kBlockHeader = 4;
constexpr std::uint32_t kPdpServerMax = 2 * 10 * 1024;   // [14.3] server removes a session above twice the PDP maximum.
constexpr std::uint32_t kPtpMax = 50 * 1024;               // [14.3] 1..51200 per block.
std::uint16_t le16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
std::uint32_t le32(const std::uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
void put16(std::vector<std::uint8_t>& b, std::uint16_t v) { b.push_back(static_cast<std::uint8_t>(v)); b.push_back(static_cast<std::uint8_t>(v >> 8)); }
void put32(std::vector<std::uint8_t>& b, std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i))); }
void put_mac(std::vector<std::uint8_t>& b, const Mac& m) { b.insert(b.end(), m.begin(), m.end()); b.push_back(0); b.push_back(0); }
Mac mac_at(const std::uint8_t* p) { Mac m{}; std::copy(p, p + 6, m.begin()); return m; }
std::vector<std::uint8_t> notice(const Mac& m, std::uint16_t port) { std::vector<std::uint8_t> b; put_mac(b, m); put16(b, port); return b; }
const char* kind_name(SimPostoffice::Kind k) {
    switch (k) { case SimPostoffice::Kind::pending: return "pending"; case SimPostoffice::Kind::pdp: return "pdp"; case SimPostoffice::Kind::listen: return "listen";
                 case SimPostoffice::Kind::connect: return "connect"; case SimPostoffice::Kind::accept: return "accept"; }
    return "?";
}
} // namespace

SimPostoffice::SimPostoffice(SimNet& net, const ProServer& pro, Addr at, Config c, std::function<void(const std::string&)> note)
    : address(at), net_(net), pro_(pro), c_(c), note_(std::move(note)) { restart(); }

void SimPostoffice::restart() {
    if (listen_ >= 0) return;
    listen_ = net_.tcp_open(address.ip);
    if (net_.tcp_bind(listen_, address.port) || net_.tcp_listen(listen_)) throw std::runtime_error("SimPostoffice: cannot listen");
    snapshot_at_ = 0;
    note_("postoffice listening");
}
void SimPostoffice::crash() {
    for (auto& e : s_) if (e.second.sock >= 0) net_.tcp_close(e.second.sock);
    s_.clear();
    if (listen_ >= 0) net_.tcp_close(listen_);
    listen_ = -1;
    note_("postoffice crashed: every relay socket closed");
}
void SimPostoffice::kill_mac(const Mac& m) { for (auto& e : s_) if (e.second.mac == m && e.second.kind != Kind::pending) kill(e.second, "removed by server"); }

std::size_t SimPostoffice::sessions(Kind k) const { std::size_t n = 0; for (auto& e : s_) if (!e.second.dead && e.second.kind == k) ++n; return n; }
std::size_t SimPostoffice::sessions_of(const Mac& m) const { std::size_t n = 0; for (auto& e : s_) if (!e.second.dead && e.second.kind != Kind::pending && e.second.mac == m) ++n; return n; }
const SimPostoffice::Session* SimPostoffice::find(Kind k, const Mac& m, std::uint16_t port) const {
    for (auto& e : s_) if (!e.second.dead && e.second.kind == k && e.second.mac == m && e.second.port == port) return &e.second;
    return nullptr;
}
std::vector<const SimPostoffice::Session*> SimPostoffice::live(const Mac& m) const {
    std::vector<const Session*> r; for (auto& e : s_) if (!e.second.dead && e.second.kind != Kind::pending && e.second.mac == m) r.push_back(&e.second); return r;
}
SimPostoffice::Session* SimPostoffice::by_id(int id) { auto it = s_.find(id); return it == s_.end() ? nullptr : &it->second; }
std::string SimPostoffice::who(const Session& s) const {
    char b[96]; std::snprintf(b, sizeof b, "%s %s:%u", kind_name(s.kind == Kind::pending ? s.want : s.kind), mac_text(s.mac).c_str(), s.port); return b;
}

void SimPostoffice::pump(std::uint64_t now) {
    now_ = now;
    if (listen_ < 0) return;
    if (now_ >= snapshot_at_) {                       // [14.4] snapshot of the adhocctl state every 100 ms.
        snapshot_.clear();
        for (const auto& m : pro_.members) snapshot_[m.mac] = m.seen;
        snapshot_at_ = now_ + c_.snapshot_interval_us;
        if (c_.strict) strict_sweep();
    }
    accept_new();
    std::vector<int> ids; for (auto& e : s_) ids.push_back(e.first);
    for (int id : ids) {
        auto* s = by_id(id); if (!s || s->dead) continue;
        bool eof = false;
        // read(): drain the socket; EOF and reset are handled after the bytes already received.
        for (;;) {
            std::uint8_t buf[4096]; const long k = net_.tcp_recv(s->sock, buf, sizeof buf);
            if (k > 0) { s->in.insert(s->in.end(), buf, buf + k); continue; }
            if (k == 0 || k == SimNet::kReset || k == SimNet::kNotConn || k == SimNet::kBadFd) eof = true;
            break;
        }
        if (s->kind == Kind::pending) handle_init(*s);
        s = by_id(id); if (!s || s->dead) continue;
        switch (s->kind) {
        case Kind::pdp: handle_pdp(*s); break;
        case Kind::listen: s->in.clear(); break;      // [14.2] listener input is discarded.
        case Kind::connect: if (!s->notified) try_notify(*s); handle_ptp(*s); break;
        case Kind::accept: handle_ptp(*s); break;
        case Kind::pending: break;
        }
        s = by_id(id);
        if (s && !s->dead && eof) { ++stats.peer_closed; kill(*s, "client closed"); }
    }
    timeouts();
    for (auto& e : s_) if (!e.second.dead || e.second.close_after_flush) flush(e.second);
    reap();
}

void SimPostoffice::accept_new() {
    for (;;) {
        Addr peer{}; const int sock = net_.tcp_accept(listen_, peer);
        if (sock < 0) return;
        std::size_t live = 0; for (auto& e : s_) if (!e.second.dead) ++live;
        if (live >= c_.max_sessions) { ++stats.refused_full; net_.tcp_close(sock); continue; }   // [14.2] closed at accept.
        Session s; s.id = next_id_++; s.sock = sock; s.created_us = now_; s.remote = peer;
        s_[s.id] = std::move(s); ++stats.accepted;
    }
}

// [14.2] 24-byte init: i32 type, src mac + 2 pad, u16 sport, dst mac + 2 pad, u16 dport.
void SimPostoffice::handle_init(Session& s) {
    if (s.want == Kind::pending) {
        if (s.in.size() < kInit) return;               // Partial inits are buffered.
        const auto* p = s.in.data();
        const auto type = static_cast<std::int32_t>(le32(p));
        if (type < 0 || type > 3) { ++stats.bad_type; kill(s, "unknown init type"); return; }   // 4 is ENet-only: not on TCP.
        s.want = type == 0 ? Kind::pdp : type == 1 ? Kind::listen : type == 2 ? Kind::connect : Kind::accept;
        s.mac = mac_at(p + 4); s.port = le16(p + 12); s.dmac = mac_at(p + 14); s.dport = le16(p + 22);
        s.in.erase(s.in.begin(), s.in.begin() + kInit);
        ++stats.inits;
    }
    // [14.4] strict mode gates pending sessions; a failing one is held and re-checked until the init
    // timeout closes it (re-checking each tick is INFERRED from "applies to pending sessions").
    if (c_.strict && !strict_ok(s)) { if (!s.held) { s.held = true; ++stats.held_strict; note_("postoffice holds " + who(s) + " (strict mode)"); } return; }
    activate(s);
}

bool SimPostoffice::strict_ok(const Session& s) const {
    auto it = snapshot_.find(s.mac);
    if (it == snapshot_.end() || it->second != s.remote.ip) return false;      // Logged in, from the same address.
    const auto k = s.kind == Kind::pending ? s.want : s.kind;
    if ((k == Kind::connect || k == Kind::accept) && !snapshot_.count(s.dmac)) return false;   // Peer in the group.
    return true;
}

void SimPostoffice::activate(Session& s) {
    if (sessions_of(s.mac) >= c_.max_per_mac) { ++stats.per_mac_refused; kill(s, "per-MAC session limit"); return; }
    for (auto& e : s_) {                               // [14.2] duplicate key: the new session replaces the old.
        auto& o = e.second;
        if (o.dead || o.id == s.id || o.kind != s.want || o.mac != s.mac || o.port != s.port) continue;
        if ((s.want == Kind::connect || s.want == Kind::accept) && (o.dmac != s.dmac || o.dport != s.dport)) continue;
        ++stats.replaced; kill(o, "replaced by a new session with the same key");
    }
    s.kind = s.want; s.held = false;
    note_("postoffice " + who(s) + " from " + ip_text(s.remote.ip) + ":" + std::to_string(s.remote.port));
    switch (s.kind) {
    case Kind::listen: s.in.clear(); break;
    case Kind::connect: try_notify(s); break;
    case Kind::accept: {
        Session* c = nullptr;
        for (auto& e : s_) {
            auto& o = e.second;
            if (!o.dead && o.kind == Kind::connect && o.notified && o.bonded < 0 && o.mac == s.dmac && o.port == s.dport && o.dmac == s.mac && o.dport == s.port) { c = &o; break; }
        }
        if (!c) { ++stats.accept_unmatched; kill(s, "accept matches no pending connect"); return; }   // [14.3] closed at once.
        s.bonded = c->id; c->bonded = s.id; ++stats.bonded;
        queue(*c, notice(s.mac, s.port));               // Success record for the connector names the acceptor.
        queue(s, notice(c->mac, c->port));              // And the acceptor's names the connector.
        note_("postoffice bonded " + who(*c) + " <-> " + who(s));
        handle_ptp(*c);
        break;
    }
    default: break;
    }
}

void SimPostoffice::try_notify(Session& c) {
    if (c.notified) return;
    for (auto& e : s_) {
        auto& l = e.second;
        if (l.dead || l.kind != Kind::listen || l.mac != c.dmac || l.port != c.dport) continue;
        queue(l, notice(c.mac, c.port));                // [14.3] one notice per connect, naming the connector.
        c.notified = true; c.notified_us = now_; ++stats.notices;
        return;
    }
}

// [14.3] PDP: 14-byte header (mac + pad, u16 port, u32 size). Exact (mac, port) lookup; the source
// fields are overwritten from the sender's session; no broadcast fan-out; misses are dropped.
void SimPostoffice::handle_pdp(Session& s) {
    for (;;) {
        if (s.in.size() < kPdpHeader) return;
        const auto size = le32(s.in.data() + 10);
        if (size > kPdpServerMax) { ++stats.pdp_oversize; kill(s, "PDP frame above twice the maximum"); return; }
        if (s.in.size() < kPdpHeader + size) return;
        const Mac dmac = mac_at(s.in.data()); const auto dport = le16(s.in.data() + 8);
        ++stats.pdp_frames;
        Session* d = nullptr;
        for (auto& e : s_) { auto& o = e.second; if (!o.dead && o.kind == Kind::pdp && o.mac == dmac && o.port == dport) { d = &o; break; } }
        if (d && c_.strict && !(snapshot_.count(s.mac) && snapshot_.count(d->mac))) d = nullptr;   // Same group at delivery.
        if (d) {
            std::vector<std::uint8_t> f; put_mac(f, s.mac); put16(f, s.port); put32(f, size);
            f.insert(f.end(), s.in.begin() + kPdpHeader, s.in.begin() + static_cast<std::ptrdiff_t>(kPdpHeader + size));
            ++stats.pdp_routed; queue(*d, std::move(f));
        } else ++stats.pdp_dropped;
        s.in.erase(s.in.begin(), s.in.begin() + static_cast<std::ptrdiff_t>(kPdpHeader + size));
    }
}

// [14.3] PTP data after bonding: u32 size + payload, re-framed to the other half.
void SimPostoffice::handle_ptp(Session& s) {
    Session* p = s.bonded >= 0 ? by_id(s.bonded) : nullptr;
    if (!p || p->dead) return;                          // Not bonded yet: keep buffering.
    for (;;) {
        if (s.in.size() < kBlockHeader) return;
        const auto size = le32(s.in.data());
        if (size > kPtpMax) { ++stats.ptp_oversize; kill(s, "PTP block above the maximum"); return; }
        if (size == 0) {
            ++stats.ptp_zero; s.in.erase(s.in.begin(), s.in.begin() + kBlockHeader);
            if (c_.forward_zero_ptp) queue(*p, {0, 0, 0, 0});
            if (!(p = by_id(s.bonded)) || p->dead) return;
            continue;
        }
        if (s.in.size() < kBlockHeader + size) return;
        std::vector<std::uint8_t> b(s.in.begin(), s.in.begin() + static_cast<std::ptrdiff_t>(kBlockHeader + size));
        s.in.erase(s.in.begin(), s.in.begin() + static_cast<std::ptrdiff_t>(kBlockHeader + size));
        ++stats.ptp_blocks; queue(*p, std::move(b));
        if (!(p = by_id(s.bonded)) || p->dead) return;
    }
}

void SimPostoffice::queue(Session& s, std::vector<std::uint8_t> bytes) {
    s.queued += bytes.size();
    s.out.push_back({now_ + c_.latency_us, std::move(bytes), 0});
    // [14.3] the receiving session is disconnected when its queue exceeds the limit.
    if (s.queued > c_.queue_limit) { ++stats.overflow_disconnects; kill(s, "output queue overflow"); }
}

void SimPostoffice::flush(Session& s) {
    if (s.sock < 0) return;
    std::size_t budget = c_.chunk ? c_.chunk : ~std::size_t{0};
    while (!s.out.empty() && s.out.front().at <= now_ && budget) {
        auto& o = s.out.front();
        const auto n = std::min(budget, o.bytes.size() - o.sent);
        const long k = net_.tcp_send(s.sock, o.bytes.data() + o.sent, n);
        if (k == SimNet::kAgain) break;                       // The client is not reading: the queue grows.
        if (k < 0) { s.out.clear(); s.queued = 0; break; }   // The client is gone; its EOF arrives next pump.
        o.sent += static_cast<std::size_t>(k); budget -= static_cast<std::size_t>(k); s.queued -= static_cast<std::size_t>(k);
        if (o.sent == o.bytes.size()) s.out.pop_front();
    }
    if (s.close_after_flush && s.out.empty()) { net_.tcp_close(s.sock); s.sock = -1; s.close_after_flush = false; }
}

void SimPostoffice::timeouts() {
    for (auto& e : s_) {
        auto& s = e.second; if (s.dead) continue;
        const auto age = now_ - s.created_us;
        if (s.kind == Kind::pending && age >= c_.init_timeout_us) { ++stats.init_timeouts; kill(s, s.held ? "held by strict mode until the init timeout" : "no init within the init timeout"); }
        else if (s.kind == Kind::connect && !s.notified && age >= c_.init_timeout_us) { ++stats.connect_no_listener; kill(s, "no listener within the init timeout"); }
        else if (s.kind == Kind::connect && s.notified && s.bonded < 0 && now_ - s.notified_us >= c_.connect_timeout_us) { ++stats.connect_not_accepted; kill(s, "not accepted within the connect time limit"); }
    }
}

void SimPostoffice::strict_sweep() {
    for (auto& e : s_) {   // [14.4] a client that leaves the snapshot loses its relay sessions.
        auto& s = e.second;
        if (!s.dead && s.kind != Kind::pending && !strict_ok(s)) { ++stats.strict_removed; kill(s, "no longer in the PRO group (strict mode)"); }
    }
}

// Close one session. [14.3] closing either half of a bonded pair closes the other in the same tick;
// data already queued to the other half is written first. No goodbye frame exists.
void SimPostoffice::kill(Session& s, const char* why) {
    if (s.dead) return;
    s.dead = true; s.out.clear(); s.queued = 0; s.close_after_flush = false;
    note_("postoffice closes " + who(s) + ": " + why);
    if (s.sock >= 0) { net_.tcp_close(s.sock); s.sock = -1; }
    if (auto* p = s.bonded >= 0 ? by_id(s.bonded) : nullptr; p && !p->dead) {
        ++stats.pair_closes; p->dead = true; p->bonded = -1; p->in.clear(); p->close_after_flush = true;
        note_("postoffice closes " + who(*p) + ": other half closed");
        if (p->out.empty()) { net_.tcp_close(p->sock); p->sock = -1; p->close_after_flush = false; }
    }
    s.bonded = -1;
}

void SimPostoffice::reap() {
    for (auto it = s_.begin(); it != s_.end();) {
        if (it->second.dead && it->second.sock < 0) it = s_.erase(it); else ++it;
    }
}

} // namespace og
