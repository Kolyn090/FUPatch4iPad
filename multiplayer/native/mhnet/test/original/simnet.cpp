#include "simnet.hpp"
#include <algorithm>
#include <cstdio>

namespace og {

std::string ip_text(const Ip& ip) { char b[20]; std::snprintf(b, sizeof b, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]); return b; }
std::string mac_text(const Mac& m) { char b[20]; std::snprintf(b, sizeof b, "%02x%02x%02x%02x%02x%02x", m[0], m[1], m[2], m[3], m[4], m[5]); return b; }

int SimNet::tcp_open(const Ip& host) { const int s = next_++; tcp_[s].host = host; tcp_[s].local.ip = host; return s; }
int SimNet::tcp_bind(int s, std::uint16_t port) {
    auto* t = tcp(s); if (!t) return kBadFd;
    if (port) for (const auto& o : tcp_) if (o.first != s && !o.second.closed && o.second.bound && o.second.local.ip == t->host && o.second.local.port == port && o.second.listening) return kInUse;
    t->local = {t->host, port}; t->bound = true; return 0;
}
int SimNet::tcp_listen(int s) { auto* t = tcp(s); if (!t || !t->bound) return kBadFd; t->listening = true; return 0; }
bool SimNet::reachable(const Ip& from, const Ip& to) const {
    auto t = nat_.find(to);
    if (t == nat_.end()) return true;                       // Public destination.
    auto f = nat_.find(from);
    return from == to || (f != nat_.end() && f->second == t->second);   // Same NAT only.
}
bool SimNet::nat_public(const Ip& ip) const { for (const auto& n : nat_) if (n.second == ip) return true; return false; }
int SimNet::tcp_connect(int s, const Addr& to) {
    auto* c = tcp(s); if (!c) return kBadFd;
    ++counters.tcp_connects;
    if (!reachable(c->host, to.ip) || nat_public(to.ip)) { ++counters.nat_blocked; ++counters.tcp_refused; return kRefused; }
    for (auto& o : tcp_) {
        auto& l = o.second;
        if (l.closed || !l.listening || l.host != to.ip || l.local.port != to.port) continue;
        const int ss = next_++;
        auto& srv = tcp_[ss]; auto* cl = tcp(s);   // tcp_ may have rehashed: re-fetch.
        srv.host = to.ip; srv.local = to; srv.bound = srv.established = true; srv.peer = s;
        if (!cl->bound || !cl->local.port) { cl->local = {cl->host, static_cast<std::uint16_t>(40000 + (s % 20000))}; cl->bound = true; }
        cl->established = true; cl->peer = ss; cl->remote = to;
        srv.remote = cl->local;
        if (behind_nat(cl->host) && !(behind_nat(to.ip) && apparent_ip(to.ip) == apparent_ip(cl->host))) {
            auto& next = nat_ports_[apparent_ip(cl->host)]; if (next < 61000) next = 61000;
            srv.remote = {apparent_ip(cl->host), next++}; ++counters.nat_translated;
        }
        tcp_[o.first].backlog.push_back(ss);
        return 0;
    }
    ++counters.tcp_refused; return kRefused;
}
int SimNet::tcp_accept(int s, Addr& peer) {
    auto* l = tcp(s); if (!l || !l->listening) return kBadFd;
    while (!l->backlog.empty()) {
        const int ss = l->backlog.front(); l->backlog.pop_front();
        auto* srv = tcp(ss); if (!srv) continue;
        peer = srv->remote;
        return ss;
    }
    return kAgain;
}
long SimNet::tcp_send(int s, const std::uint8_t* d, std::size_t n) {
    auto* t = tcp(s); if (!t) return kBadFd;
    if (!t->established) return kNotConn;
    if (t->reset) return kReset;
    auto* p = tcp(t->peer);
    if (!p) {   // The peer closed its socket: this write is accepted locally, the peer answers with RST.
        if (t->sent_after_fin) return kPipe;
        t->sent_after_fin = true; t->reset = true; ++counters.tcp_resets; return static_cast<long>(n);
    }
    if (p->limit) {
        if (p->in.size() >= p->limit) return kAgain;
        n = std::min(n, p->limit - p->in.size());
    }
    p->in.insert(p->in.end(), d, d + n); counters.tcp_bytes += n; return static_cast<long>(n);
}
long SimNet::tcp_recv(int s, std::uint8_t* d, std::size_t cap) {
    auto* t = tcp(s); if (!t) return kBadFd;
    if (!t->in.empty()) {
        const auto k = std::min(cap, t->in.size());
        std::copy_n(t->in.begin(), k, d); t->in.erase(t->in.begin(), t->in.begin() + static_cast<std::ptrdiff_t>(k));
        return static_cast<long>(k);
    }
    if (t->reset) return kReset;
    if (t->fin) return 0;
    if (!t->established) return kNotConn;
    return kAgain;
}
std::size_t SimNet::tcp_available(int s) const { auto* t = tcp(s); return t ? t->in.size() : 0; }
bool SimNet::tcp_established(int s) const { auto* t = tcp(s); return t && t->established; }
bool SimNet::tcp_listening(int s) const { auto* t = tcp(s); return t && t->listening; }
std::optional<Addr> SimNet::tcp_peer(int s) const {
    auto* t = tcp(s); if (!t || t->peer < 0) return std::nullopt;
    return t->remote;
}
std::optional<Addr> SimNet::tcp_local(int s) const { auto* t = tcp(s); if (!t) return std::nullopt; return t->local; }
int SimNet::tcp_close(int s) {
    auto* t = tcp(s); if (!t) return kBadFd;
    if (auto* p = tcp(t->peer)) {
        // Closing with unread received data sends RST instead of FIN (RFC 2525 2.17; BSD and Linux).
        if (!t->in.empty()) { p->reset = true; ++counters.tcp_resets; } else { p->fin = true; ++counters.tcp_fins; }
    }
    for (int ss : t->backlog) if (auto* srv = tcp(ss)) { if (auto* cl = tcp(srv->peer)) { cl->reset = true; ++counters.tcp_resets; } srv->closed = true; }
    t->closed = true; return 0;
}

void SimNet::abort(int s) {
    auto* t = tcp(s); if (!t) return;
    if (auto* p = tcp(t->peer)) { p->reset = true; ++counters.tcp_resets; }
    t->reset = true; ++counters.tcp_resets;
}
void SimNet::sever_host(const Ip& host) {
    for (auto& o : tcp_) if (!o.second.closed && o.second.host == host && o.second.established) abort(o.first);
}

int SimNet::udp_open(const Ip& host) { const int s = next_++; udp_[s].host = host; return s; }
int SimNet::udp_bind(int s, std::uint16_t port) {
    auto it = udp_.find(s); if (it == udp_.end() || it->second.closed) return kBadFd;
    for (const auto& o : udp_) if (!o.second.closed && o.second.bound && o.second.host == it->second.host && o.second.local.port == port) return kInUse;
    it->second.local = {it->second.host, port}; it->second.bound = true; return 0;
}
long SimNet::udp_send(int s, const Addr& to, const std::uint8_t* d, std::size_t n) {
    auto it = udp_.find(s); if (it == udp_.end() || it->second.closed) return kBadFd;
    const Addr from = it->second.local;
    const bool broadcast = to.ip == Ip{255, 255, 255, 255};
    bool delivered = false;
    for (auto& o : udp_) {
        auto& u = o.second;
        if (u.closed || !u.bound || u.local.port != to.port) continue;
        if (broadcast ? u.host == from.ip : u.host != to.ip) continue;
        if (!reachable(from.ip, u.host) || (broadcast && (behind_nat(from.ip) || behind_nat(u.host)) && apparent_ip(u.host) != apparent_ip(from.ip))) { ++counters.nat_blocked; continue; }
        Addr seen = from;
        if (behind_nat(from.ip) && apparent_ip(u.host) != apparent_ip(from.ip)) { seen.ip = apparent_ip(from.ip); ++counters.nat_translated; }
        u.in.push_back({seen, std::vector<std::uint8_t>(d, d + n)}); delivered = true;
    }
    if (!delivered && nat_public(to.ip)) ++counters.nat_blocked;   // Unsolicited datagram to a NAT's public address.
    ++counters.udp_datagrams; if (!delivered) ++counters.udp_dropped;
    return static_cast<long>(n);
}
std::optional<SimNet::Datagram> SimNet::udp_recv(int s) {
    auto it = udp_.find(s); if (it == udp_.end() || it->second.closed || it->second.in.empty()) return std::nullopt;
    auto d = std::move(it->second.in.front()); it->second.in.pop_front(); return d;
}
std::optional<Addr> SimNet::udp_local(int s) const { auto it = udp_.find(s); if (it == udp_.end() || it->second.closed) return std::nullopt; return it->second.local; }
int SimNet::udp_close(int s) { auto it = udp_.find(s); if (it == udp_.end() || it->second.closed) return kBadFd; it->second.closed = true; return 0; }

std::string SimNet::describe(int s) const {
    auto it = tcp_.find(s); if (it == tcp_.end()) return "?";
    const auto& t = it->second; char b[160];
    std::snprintf(b, sizeof b, "%s:%u%s%s%s%s%s in=%zu", ip_text(t.local.ip).c_str(), t.local.port, t.closed ? " closed" : "", t.listening ? " listen" : "",
                  t.established ? " est" : "", t.fin ? " fin" : "", t.reset ? " rst" : "", t.in.size());
    return b;
}

const ProMember* ProServer::by_mac(const Mac& m) const { for (auto& p : members) if (p.mac == m) return &p; return nullptr; }
const ProMember* ProServer::by_ip(const Ip& ip) const { for (auto& p : members) if (p.ip == ip) return &p; return nullptr; }
void ProServer::leave(const Mac& m, std::uint64_t now_us) {
    members.erase(std::remove_if(members.begin(), members.end(), [&](const ProMember& p) { return p.mac == m; }), members.end());
    left_at_us[m] = now_us; ++generation;
}

} // namespace og
