// Phase 1 harness: simulated IPv4 LAN (TCP streams with FIN/RST, UDP datagrams) and the PRO
// server membership that every endpoint sees. This is a model, not original code: its semantics
// follow POSIX TCP as PPSSPP and MHNet use it (see HARNESS.md, "Simulated network").
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace og {

using Ip = std::array<std::uint8_t, 4>;
using Mac = std::array<std::uint8_t, 6>;
struct Addr { Ip ip{}; std::uint16_t port{}; bool operator<(const Addr& o) const { return std::tie(ip, port) < std::tie(o.ip, o.port); } };
std::string ip_text(const Ip& ip);
std::string mac_text(const Mac& mac);

class SimNet {
public:
    enum : int { kAgain = -11, kRefused = -61, kReset = -54, kPipe = -32, kNotConn = -57, kInUse = -48, kBadFd = -9 };
    // TCP. Socket ids are global. connect() completes at once when something listens (the
    // three-way handshake does not depend on accept()), otherwise it is refused.
    int tcp_open(const Ip& host);
    int tcp_bind(int s, std::uint16_t port);
    int tcp_listen(int s);
    int tcp_connect(int s, const Addr& to);
    int tcp_accept(int s, Addr& peer);
    long tcp_send(int s, const std::uint8_t* d, std::size_t n);
    long tcp_recv(int s, std::uint8_t* d, std::size_t cap);   // 0 = peer's FIN after all data.
    std::size_t tcp_available(int s) const;
    bool tcp_established(int s) const;
    bool tcp_listening(int s) const;
    std::optional<Addr> tcp_peer(int s) const;
    std::optional<Addr> tcp_local(int s) const;
    int tcp_close(int s);
    // UDP.
    int udp_open(const Ip& host);
    int udp_bind(int s, std::uint16_t port);
    long udp_send(int s, const Addr& to, const std::uint8_t* d, std::size_t n);   // Broadcast: 255.255.255.255.
    struct Datagram { Addr from; std::vector<std::uint8_t> bytes; };
    std::optional<Datagram> udp_recv(int s);
    std::optional<Addr> udp_local(int s) const;
    int udp_close(int s);
    // Hosts that are on the LAN (for broadcast).
    void add_host(const Ip& ip) { hosts_.push_back(ip); }
    // I3 internet model. A host behind a NAT reaches public hosts with its source address
    // translated to the NAT's public IPv4 (a fresh public port per TCP connection); nothing outside
    // that NAT can open a connection or send a datagram to it (no port forwarding, no hole
    // punching). Several hosts may share one public address. Hosts without a NAT are public. With
    // no NAT configured, behaviour is exactly the Phase 1/2 LAN model.
    void set_nat(const Ip& host, const Ip& public_ip) { nat_[host] = public_ip; }
    bool behind_nat(const Ip& host) const { return nat_.count(host) != 0; }
    Ip apparent_ip(const Ip& host) const { auto it = nat_.find(host); return it == nat_.end() ? host : it->second; }
    // Genuine path failures. sever_host: the host's network goes away (Wi-Fi loss, NAT reboot):
    // every connection it has is reset at both ends. abort: one connection is reset at both ends.
    void sever_host(const Ip& host);
    void abort(int s);
    // A receiver that stops reading: at most `bytes` may wait unread on socket `s`; a sender then
    // sees EAGAIN (partial writes fill the remaining room). 0 = unlimited (the default).
    void set_receive_limit(int s, std::size_t bytes) { if (auto* t = tcp(s)) t->limit = bytes; }
    struct Counters { std::uint64_t tcp_connects{}, tcp_refused{}, tcp_fins{}, tcp_resets{}, tcp_bytes{}, udp_datagrams{}, udp_dropped{}, nat_blocked{}, nat_translated{}; } counters;
    std::string describe(int s) const;
private:
    struct Tcp {
        Addr local{}; bool bound{}, listening{}, established{}, closed{};
        Addr remote{};                      // The other end as this side sees it (NAT-translated).
        std::size_t limit{};                // Receive buffer limit (0 = unlimited).
        int peer{-1};                       // Connected socket on the other side.
        std::deque<std::uint8_t> in;        // Bytes the peer sent that we have not read.
        bool fin{};                         // The peer closed: recv returns 0 once `in` is empty.
        bool reset{};                       // An RST arrived: recv/send fail with ECONNRESET.
        bool sent_after_fin{};              // We wrote once after the peer's close (its RST follows).
        std::deque<int> backlog;            // Accepted-but-unclaimed connections (listening sockets).
        Ip host{};
    };
    struct Udp { Ip host{}; Addr local{}; bool bound{}, closed{}; std::deque<Datagram> in; };
    std::map<int, Tcp> tcp_;
    std::map<int, Udp> udp_;
    std::vector<Ip> hosts_;
    std::map<Ip, Ip> nat_;                  // Private host -> public address.
    std::map<Ip, std::uint16_t> nat_ports_; // Next public port per NAT address.
    bool reachable(const Ip& from, const Ip& to) const;   // Can `from` open a path to `to`?
    bool nat_public(const Ip& ip) const;                  // A NAT's public address (no forwarding).
    int next_{1000};
    Tcp* tcp(int s) { auto it = tcp_.find(s); return it == tcp_.end() || it->second.closed ? nullptr : &it->second; }
    const Tcp* tcp(int s) const { auto it = tcp_.find(s); return it == tcp_.end() || it->second.closed ? nullptr : &it->second; }
};

// PRO (adhoc server) membership: who is in the hall group, as the server announces it. Every
// endpoint's peer list derives from this (MHNet's PRO client, PPSSPP's adhocctl friends list).
// `ip` is what the server announces in CONNECT records (a real IPv4, or a synthetic id when the
// server runs adhocctl_relay_only). `seen` is the source address the server saw at login (the NAT's
// public address for a NATed client); the relay's strict mode compares relay sources with it.
// A zero `seen` means "same as ip" (the LAN scenarios).
struct ProMember { std::string nickname; Mac mac{}; Ip ip{}; Ip seen{}; };
class ProServer {
public:
    std::vector<ProMember> members;                 // Current group, join order.
    std::map<Mac, Ip> known;                        // Everyone ever in the group (PPSSPP keeps left friends).
    void join(const ProMember& m) { members.push_back(m); if (members.back().seen == Ip{}) members.back().seen = m.ip; known[m.mac] = m.ip; left_at_us.erase(m.mac); ++generation; }
    std::map<Mac, std::uint64_t> left_at_us;        // Departures, for PPSSPP's peerLeftAt.
    const ProMember* by_mac(const Mac& m) const;
    const ProMember* by_ip(const Ip& ip) const;
    void leave(const Mac& m, std::uint64_t now_us);
    std::uint64_t generation{};                     // Bumped on every membership change.
};

} // namespace og
