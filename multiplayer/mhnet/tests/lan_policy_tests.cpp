// Stage 4C.2.0: strict IPv4 parsing, LAN address classes, policy validation and Session-level
// peer admission. Platform-neutral; no sockets.
#include "mhnet/lan_policy.hpp"
#include "mhnet/session.hpp"
#include "mhnet/identity.hpp"
#include "fake_transport.hpp"
#include <algorithm>
#include <string>
using namespace mhnet;
using test::peer;
namespace {
Ipv4Address ip(const char* text) { Ipv4Address out{}; CHECK(parse_ipv4(text, out) == Status::ok); return out; }

LanPolicy policy() {
    LanPolicy p; p.local = ip("192.168.1.1"); p.server = {ip("192.168.1.10"), 27312};
    p.peers[0] = ip("192.168.1.2"); p.peers[1] = ip("192.168.1.3"); p.peer_count = 2; return p;
}

void parsing() {
    struct Good { const char* text; Ipv4Address value; };
    for (const Good& g : {Good{"0.0.0.0", {0,0,0,0}}, Good{"192.168.1.10", {192,168,1,10}}, Good{"10.0.0.1", {10,0,0,1}},
                          Good{"255.255.255.255", {255,255,255,255}}, Good{"169.254.10.20", {169,254,10,20}}}) {
        Ipv4Address out{}; CHECK(parse_ipv4(g.text, out) == Status::ok); CHECK(out == g.value);
    }
    const char* bad[] = {"", " ", "1", "1.2.3", "1.2.3.4.5", "256.1.1.1", "1.2.3.256", "01.2.3.4", "1.02.3.4", "1.2.3.004",
                         "1..3.4", ".1.2.3", "1.2.3.", "1.2.3.4 ", " 1.2.3.4", "+1.2.3.4", "-1.2.3.4", "0x7f.0.0.1",
                         "1.2.3.4\n", "a.b.c.d", "1.2.3.4/24", "1.2.3.4:80", "localhost", "1234.1.1.1", "1,2,3,4"};
    for (const char* text : bad) {
        Ipv4Address out{1,2,3,4}; CHECK(parse_ipv4(text, out) == Status::invalid_endpoint); CHECK((out == Ipv4Address{1,2,3,4}));
    }
    Ipv4Address out{}; const std::string embedded("1.2.3.4\0", 8);
    CHECK(parse_ipv4(embedded, out) == Status::invalid_endpoint);
}

void classes() {
    CHECK(classify_ipv4(ip("0.0.0.0")) == Ipv4Class::unspecified);
    CHECK(classify_ipv4(ip("0.1.2.3")) == Ipv4Class::unspecified);
    CHECK(classify_ipv4(ip("127.0.0.1")) == Ipv4Class::loopback);
    CHECK(classify_ipv4(ip("127.255.0.9")) == Ipv4Class::loopback);
    CHECK(classify_ipv4(ip("10.255.0.1")) == Ipv4Class::private_net);
    CHECK(classify_ipv4(ip("172.16.0.1")) == Ipv4Class::private_net);
    CHECK(classify_ipv4(ip("172.31.255.1")) == Ipv4Class::private_net);
    CHECK(classify_ipv4(ip("172.15.0.1")) == Ipv4Class::public_net);
    CHECK(classify_ipv4(ip("172.32.0.1")) == Ipv4Class::public_net);
    CHECK(classify_ipv4(ip("192.168.0.1")) == Ipv4Class::private_net);
    CHECK(classify_ipv4(ip("192.169.0.1")) == Ipv4Class::public_net);
    CHECK(classify_ipv4(ip("169.254.1.1")) == Ipv4Class::link_local);
    CHECK(classify_ipv4(ip("100.64.0.1")) == Ipv4Class::public_net);
    CHECK(classify_ipv4(ip("8.8.8.8")) == Ipv4Class::public_net);
    CHECK(classify_ipv4(ip("224.0.0.1")) == Ipv4Class::multicast);
    CHECK(classify_ipv4(ip("239.255.255.250")) == Ipv4Class::multicast);
    CHECK(classify_ipv4(ip("240.0.0.1")) == Ipv4Class::reserved);
    CHECK(classify_ipv4(ip("255.255.255.255")) == Ipv4Class::broadcast);
    for (const char* good : {"192.168.1.1", "10.1.2.3", "172.20.1.254", "169.254.1.1", "169.254.254.254"}) CHECK(lan_unicast_address(ip(good)));
    for (const char* bad : {"192.168.1.0", "192.168.1.255", "10.0.0.255", "169.254.0.5", "169.254.255.5", "127.0.0.1", "0.0.0.0",
                            "8.8.8.8", "224.0.0.1", "255.255.255.255", "240.1.1.1", "100.64.1.1", "172.32.1.1"}) CHECK(!lan_unicast_address(ip(bad)));
}

void validation() {
    CHECK(validate_lan_policy(policy()) == Status::ok);
    auto p = policy(); p.local = ip("127.0.0.1"); CHECK(validate_lan_policy(p) == Status::invalid_endpoint);
    p = policy(); p.local = ip("8.8.8.8"); CHECK(validate_lan_policy(p) == Status::invalid_endpoint);
    p = policy(); p.server.ipv4 = ip("192.168.1.255"); CHECK(validate_lan_policy(p) == Status::invalid_endpoint);
    p = policy(); p.server.ipv4 = ip("0.0.0.0"); CHECK(validate_lan_policy(p) == Status::invalid_endpoint);
    p = policy(); p.server.ipv4 = ip("224.0.0.9"); CHECK(validate_lan_policy(p) == Status::invalid_endpoint);
    p = policy(); p.server.port = 0; CHECK(validate_lan_policy(p) == Status::invalid_endpoint);
    p = policy(); p.server.ipv4 = p.local; CHECK(validate_lan_policy(p) == Status::endpoint_conflict);
    p = policy(); p.peer_count = 0; CHECK(validate_lan_policy(p) == Status::ok);              // Discovery from PRO membership.
    p = policy(); p.local = {}; CHECK(validate_lan_policy(p) == Status::invalid_endpoint && validate_lan_template(p) == Status::ok);
    p = policy(); p.peer_count = kMaxLanPeers + 1; CHECK(validate_lan_policy(p) == Status::invalid_argument);
    p = policy(); p.peers[1] = p.peers[0]; CHECK(validate_lan_policy(p) == Status::endpoint_conflict);
    p = policy(); p.peers[1] = p.local; CHECK(validate_lan_policy(p) == Status::endpoint_conflict);
    p = policy(); p.peers[1] = ip("127.0.0.1"); CHECK(validate_lan_policy(p) == Status::invalid_endpoint);
    p = policy(); p.peers[1] = ip("1.1.1.1"); CHECK(validate_lan_policy(p) == Status::invalid_endpoint);
    p = policy(); p.peers[0] = p.server.ipv4; CHECK(validate_lan_policy(p) == Status::ok);   // PRO host may also run PPSSPP.
    p = policy();
    CHECK(lan_peer_allowed(p, ip("192.168.1.2")) && lan_peer_allowed(p, ip("192.168.1.3")));
    CHECK(!lan_peer_allowed(p, ip("192.168.1.4")));          // Not listed.
    CHECK(!lan_peer_allowed(p, ip("127.0.0.1")));            // Loopback never admitted.
    CHECK(!lan_peer_allowed(p, ip("0.0.0.0")));
    p.peers[2] = ip("127.0.0.1"); p.peer_count = 3;           // Even if (invalidly) listed.
    CHECK(!lan_peer_allowed(p, ip("127.0.0.1")));
    p.peer_count = kMaxLanPeers + 1; CHECK(!lan_peer_allowed(p, ip("192.168.1.2")));
    // No allow-list: any LAN unicast peer announced by PRO membership, never self or non-LAN.
    p = policy(); p.peer_count = 0;
    CHECK(lan_peer_allowed(p, ip("192.168.1.4")) && lan_peer_allowed(p, ip("10.0.0.7")) && lan_peer_allowed(p, p.server.ipv4));
    CHECK(!lan_peer_allowed(p, p.local) && !lan_peer_allowed(p, ip("127.0.0.1")) && !lan_peer_allowed(p, ip("8.8.8.8")) &&
          !lan_peer_allowed(p, ip("192.168.1.255")));
}

// ---- Session: configuration consistency and peer admission ----
SessionConfiguration lan_configuration() {
    SessionConfiguration c; c.local = peer(1); c.server = {ip("192.168.1.10"), 27312}; c.synthetic_transport_io = true;
    auto p = policy(); c.lan = p; return c;   // peer(1) = 192.168.1.1 (local), peers .2 and .3 listed.
}
std::unique_ptr<Session> make(test::FakeTransport& io, const SessionConfiguration& c) {
    std::unique_ptr<Session> s; CHECK(Session::create(c, io, s) == Status::ok && s); return s;
}
std::vector<SessionEvent> collect(Session& s) {
    std::vector<SessionEvent> all;
    for (int n = 0; n < 100; ++n) {
        const auto status = s.pump(); CHECK(status == Status::ok || status == Status::capacity_reached);
        std::vector<SessionEvent> batch; CHECK(s.poll_events(256, batch) == Status::ok);
        if (status == Status::ok && batch.empty()) return all;
        all.insert(all.end(), batch.begin(), batch.end());
    }
    CHECK(false); return all;
}
ProBytes connect_wire(PeerConfig p) {
    ProBytes b(139,0); b[0]=2; std::copy(p.nickname.begin(),p.nickname.end(),b.begin()+1);
    std::copy(p.mac.begin(),p.mac.end(),b.begin()+129); std::copy(p.ipv4.begin(),p.ipv4.end(),b.begin()+135); return b;
}
ProBytes disconnect_wire(Ipv4Address a) { ProBytes b{3,0,0,0,0}; std::copy(a.begin(),a.end(),b.begin()+1); return b; }
ProBytes flush_control(Session& s, ProConnectionId c) {
    ProPendingWrite w; CHECK(s.pending_control_write(c,w)==Status::ok);
    CHECK(s.report_control_write(w.token,{ProWriteDisposition::progress,w.bytes.size(),0})==Status::ok); return w.bytes;
}
void receive(Session& s, ProConnectionId c, const ProBytes& b) { CHECK(s.receive_control(c,{b.data(),b.size()}) == Status::ok); }
SessionSnapshot snap(Session& s) { SessionSnapshot out; CHECK(s.snapshot(out) == Status::ok); return out; }

void session_configuration() {
    test::FakeTransport io;
    { auto c = lan_configuration(); std::unique_ptr<Session> s; CHECK(Session::create(c, io, s) == Status::ok); }
    { auto c = lan_configuration(); c.server.ipv4 = ip("192.168.1.11"); std::unique_ptr<Session> s; CHECK(Session::create(c, io, s) == Status::invalid_endpoint && !s); }
    { auto c = lan_configuration(); c.server.port = 27313; std::unique_ptr<Session> s; CHECK(Session::create(c, io, s) == Status::invalid_endpoint); }
    { auto c = lan_configuration(); c.local = peer(2); std::unique_ptr<Session> s; CHECK(Session::create(c, io, s) == Status::invalid_endpoint); }
    { auto c = lan_configuration(); c.lan->peers[0] = ip("8.8.8.8"); std::unique_ptr<Session> s; CHECK(Session::create(c, io, s) == Status::invalid_endpoint); }
    { auto c = lan_configuration(); c.lan->peer_count = 0; std::unique_ptr<Session> s; CHECK(Session::create(c, io, s) == Status::ok && s); }   // Discovery.
    // No policy: the Session layer behaves as before (any first-octet-valid peer address).
    SessionConfiguration plain; plain.local = peer(1); plain.server = {{127,0,0,1},27312}; plain.synthetic_transport_io = true;
    std::unique_ptr<Session> s; CHECK(Session::create(plain, io, s) == Status::ok && !plain.lan);
}

void peer_admission() {
    test::FakeTransport io; auto s = make(io, lan_configuration());
    ProConnectionId c; ProOperationToken op;
    CHECK(s->transport_established(c)==Status::ok); CHECK(s->login(op)==Status::ok); flush_control(*s,c); collect(*s);
    CHECK(s->join(op)==Status::ok); flush_control(*s,c); collect(*s);
    PeerConfig unlisted = peer(4);                                       // 192.168.1.4: not allowlisted.
    PeerConfig loop = peer(5); loop.ipv4 = {127,0,0,1};                  // Loopback peer.
    PeerConfig pub = peer(6); pub.ipv4 = {8,8,8,8};                      // Public peer.
    ProBytes all;
    for (const auto& p : {peer(2), unlisted, loop, pub, peer(3)}) { const auto b = connect_wire(p); all.insert(all.end(), b.begin(), b.end()); }
    const ProBytes bssid{6,2,0x4d,0x48,0,0,9}; all.insert(all.end(), bssid.begin(), bssid.end());
    receive(*s, c, all); collect(*s);
    auto h = s->health(); CHECK(h.backend_joined); CHECK(h.rejected_peers == 3);
    // Nonfatal diagnostic contract: last_failure records the refusal, but the session is not
    // terminal. Callers use requires_control_closure / backend_joined for terminal state and
    // rejected_peers for refusals.
    CHECK(h.last_failure == Status::invalid_endpoint && h.failure_layer == SessionLayer::membership);
    CHECK(!h.requires_control_closure && snap(*s).roster.membership_active);
    auto roster = snap(*s).roster;
    CHECK(roster.peers.size() == 3);                                     // local + .2 + .3 only.
    for (const auto& e : roster.peers) {
        CHECK(e.local || e.peer.ipv4 == peer(2).ipv4 || e.peer.ipv4 == peer(3).ipv4);
        CHECK(e.peer.ipv4 != loop.ipv4 && e.peer.ipv4 != pub.ipv4 && e.peer.ipv4 != unlisted.ipv4);
    }
    // Rejected peers' disconnects resolve to not_found and change nothing; allowed removal works.
    receive(*s, c, disconnect_wire(unlisted.ipv4)); collect(*s);
    CHECK(snap(*s).roster.peers.size() == 3 && s->health().backend_joined);
    receive(*s, c, disconnect_wire(peer(2).ipv4)); collect(*s);
    CHECK(snap(*s).roster.peers.size() == 2);
    // Session diagnostics record each refusal as membership/invalid_endpoint.
    std::vector<SessionDiagnostic> d; CHECK(s->diagnostics(d) == Status::ok);
    std::size_t refusals = 0; for (const auto& x : d) if (x.layer == SessionLayer::membership && x.status == Status::invalid_endpoint) ++refusals;
    CHECK(refusals == 3);
    // The joined session remains usable after nonfatal refusals: lobby encoding toward an
    // admitted peer succeeds and a voluntary leave can still be issued.
    {
        TransportBytes rec(30, 0); rec[0]=2; rec[1]=0x10; rec[2]=0x60; rec[3]=0x01;
        NativePeerAlias to{}; CHECK(encode_unicast(peer(3).mac, to) == Status::ok);   // Still admitted.
        std::copy(to.begin(), to.end(), rec.begin() + 10); rec[28] = 255; rec[29] = 255;
        LobbyBytes converted; CHECK(s->encode_lobby_record({rec.data(), rec.size()}, converted) == Status::ok && converted.size() == 20);
        ProOperationToken leaving; CHECK(s->leave(leaving) == Status::ok);
    }
}

// Joined LAN session with the given initial PRO peer records (plus BSSID).
struct Joined { test::FakeTransport io; std::unique_ptr<Session> s; ProConnectionId c{}; };
void join(Joined& j, std::initializer_list<PeerConfig> initial, bool discovery = false) {
    auto cfg = lan_configuration(); if (discovery) cfg.lan->peer_count = 0;
    j.s = make(j.io, cfg); ProOperationToken op;
    CHECK(j.s->transport_established(j.c)==Status::ok); CHECK(j.s->login(op)==Status::ok); flush_control(*j.s,j.c); collect(*j.s);
    CHECK(j.s->join(op)==Status::ok); flush_control(*j.s,j.c); collect(*j.s);
    ProBytes all; for (const auto& p : initial) { const auto b = connect_wire(p); all.insert(all.end(), b.begin(), b.end()); }
    const ProBytes bssid{6,2,0x4d,0x48,0,0,9}; all.insert(all.end(), bssid.begin(), bssid.end());
    receive(*j.s, j.c, all); collect(*j.s); CHECK(j.s->health().backend_joined);
}
std::size_t membership_events(const std::vector<SessionEvent>& events) {
    std::size_t n = 0; for (const auto& e : events) if (std::holds_alternative<SessionMembershipChange>(e.data)) ++n; return n;
}
PeerConfig with_ip(PeerConfig p, Ipv4Address a) { p.ipv4 = a; return p; }

void registry_integrity() {
    // Unauthorized peer followed by a valid admission; rejected peers publish nothing.
    { Joined j; join(j, {peer(2)});
      const auto generation = snap(*j.s).roster.generation;
      receive(*j.s, j.c, connect_wire(peer(4))); CHECK(membership_events(collect(*j.s)) == 0);
      CHECK(j.s->health().rejected_peers == 1 && snap(*j.s).roster.peers.size() == 2);
      CHECK(snap(*j.s).roster.generation == generation);          // Rejection never touches the generation.
      receive(*j.s, j.c, connect_wire(peer(3))); CHECK(membership_events(collect(*j.s)) == 1);
      CHECK(snap(*j.s).roster.peers.size() == 3 && snap(*j.s).remote_peers == 2); }
    // Duplicate notifications: an allowed duplicate adds nothing; a rejected duplicate is counted
    // each time but never enters the roster.
    { Joined j; join(j, {peer(2)});
      receive(*j.s, j.c, connect_wire(peer(2))); CHECK(membership_events(collect(*j.s)) == 0);
      CHECK(snap(*j.s).roster.peers.size() == 2 && j.s->health().backend_joined);
      receive(*j.s, j.c, connect_wire(peer(4))); receive(*j.s, j.c, connect_wire(peer(4))); collect(*j.s);
      CHECK(j.s->health().rejected_peers == 2 && snap(*j.s).roster.peers.size() == 2); }
    // Disconnect for a rejected peer's address cannot remove a valid member: rejected addresses
    // are never allowlisted, so they never equal an admitted member's address.
    { Joined j; join(j, {peer(2), peer(3)});
      PeerConfig rogue = with_ip(peer(5), {192,168,1,9});
      receive(*j.s, j.c, connect_wire(rogue)); collect(*j.s);
      receive(*j.s, j.c, disconnect_wire(rogue.ipv4)); collect(*j.s);
      CHECK(snap(*j.s).roster.peers.size() == 3 && j.s->health().backend_joined); }
    // Existing member MAC re-advertised with an unauthorized IP: not hidden by the LAN filter;
    // the registry reports identity_conflict and membership fails closed (pre-4C.2.0 semantics).
    { Joined j; join(j, {peer(2)});
      receive(*j.s, j.c, connect_wire(with_ip(peer(2), {192,168,1,9}))); collect(*j.s);
      CHECK(j.s->health().rejected_peers == 0);
      CHECK(j.s->health().last_failure == Status::identity_conflict && !snap(*j.s).health.backend_joined); }
    // Existing member MAC re-advertised with another allowed IP: identity_conflict, fail closed.
    { Joined j; join(j, {peer(2)});
      receive(*j.s, j.c, connect_wire(with_ip(peer(2), peer(3).ipv4))); collect(*j.s);
      CHECK(j.s->health().last_failure == Status::identity_conflict && !snap(*j.s).health.backend_joined); }
    // A different MAC claiming an admitted member's (allowed) address: endpoint_conflict, fail closed.
    { Joined j; join(j, {peer(2)});
      PeerConfig spoof = with_ip(peer(6), peer(2).ipv4);
      receive(*j.s, j.c, connect_wire(spoof)); collect(*j.s);
      CHECK(j.s->health().last_failure == Status::endpoint_conflict && !snap(*j.s).health.backend_joined); }
    // Stage 4D.3C: address reuse after removal. The departed member's retiring entry is obsolete:
    // it is released and the new MAC on that address is admitted (no active clash).
    { Joined j; join(j, {peer(2), peer(3)});
      receive(*j.s, j.c, disconnect_wire(peer(2).ipv4)); collect(*j.s);
      const auto after = snap(*j.s).roster;
      CHECK(after.peers.size() == 2 && after.retiring.size() == 1 && after.retiring[0].peer.ipv4 == peer(2).ipv4);
      const auto reuse = with_ip(peer(7), peer(2).ipv4);
      receive(*j.s, j.c, connect_wire(reuse)); collect(*j.s);
      const auto r = snap(*j.s).roster;
      CHECK(j.s->health().backend_joined && j.s->health().released_retiring == 1 && r.peers.size() == 3 && r.retiring.empty());
      CHECK(r.peers[2].peer.mac == reuse.mac && r.peers[1].peer.mac == peer(3).mac); }
    // Same MAC and IP leave and rejoin, repeatedly: admitted every time, the unaffected peer stays.
    { Joined j; join(j, {peer(2), peer(3)});
      for (int cycle = 0; cycle < 5; ++cycle) {
          receive(*j.s, j.c, disconnect_wire(peer(2).ipv4)); collect(*j.s);
          CHECK(snap(*j.s).roster.peers.size() == 2 && snap(*j.s).roster.retiring.size() == 1);
          receive(*j.s, j.c, connect_wire(peer(2))); const auto ev = collect(*j.s);
          std::size_t published = 0;
          for (const auto& e : ev) if (const auto* m = std::get_if<SessionMembershipChange>(&e.data))
              if (m->change == SessionPeerChange::connected && m->peer == peer(2).mac) ++published;
          const auto r = snap(*j.s).roster;
          CHECK(published == 1 && j.s->health().backend_joined && r.peers.size() == 3 && r.retiring.empty());
          bool kept = false; for (const auto& p : r.peers) if (p.peer.mac == peer(3).mac) kept = true; CHECK(kept);
      }
      CHECK(j.s->health().released_retiring == 5 && !j.s->health().requires_control_closure); }
    // A clash with an ACTIVE identity is not a reconnection: still fail closed.
    { Joined j; join(j, {peer(2), peer(3)});
      receive(*j.s, j.c, disconnect_wire(peer(2).ipv4)); collect(*j.s);
      receive(*j.s, j.c, connect_wire(with_ip(peer(2), peer(3).ipv4))); collect(*j.s);     // Retiring MAC on an active IP.
      CHECK(!j.s->health().backend_joined && j.s->health().released_retiring == 0); }
}

// Stage 4D.3C: more than three consecutive departures never exhaust the retiring list; the oldest
// entry is released and the session stays healthy (discovery mode admits any LAN address).
void retiring_capacity() {
    Joined j; join(j, {peer(2), peer(3), peer(4)}, true);
    std::size_t departures = 0;
    for (std::uint8_t k : {2, 3, 4}) { receive(*j.s, j.c, disconnect_wire(peer(k).ipv4)); collect(*j.s); ++departures; }
    CHECK(snap(*j.s).roster.retiring.size() == kMaxRetiringPeers);
    for (std::uint8_t k : {5, 6, 7, 8}) {
        receive(*j.s, j.c, connect_wire(peer(k))); collect(*j.s);
        receive(*j.s, j.c, disconnect_wire(peer(k).ipv4)); collect(*j.s); ++departures;
        const auto r = snap(*j.s).roster;
        CHECK(j.s->health().backend_joined && r.retiring.size() == kMaxRetiringPeers && r.retiring.back().peer.mac == peer(k).mac);
    }
    CHECK(departures == 7 && j.s->health().released_retiring == 4 && !j.s->health().requires_control_closure);
    receive(*j.s, j.c, connect_wire(peer(2))); collect(*j.s);           // Long-evicted peer returns.
    CHECK(j.s->health().backend_joined && snap(*j.s).roster.peers.size() == 2);
}

// Automatic configuration: no allow-list, so PRO membership is the discovery source. LAN peers
// (including ones never configured) are admitted; non-LAN and self addresses still are not.
void discovery_admission() {
    test::FakeTransport io; auto cfg = lan_configuration(); cfg.lan->peer_count = 0; auto s = make(io, cfg);
    ProConnectionId c; ProOperationToken op;
    CHECK(s->transport_established(c)==Status::ok); CHECK(s->login(op)==Status::ok); flush_control(*s,c); collect(*s);
    CHECK(s->join(op)==Status::ok); flush_control(*s,c); collect(*s);
    PeerConfig other = peer(4), self_ip = peer(7); self_ip.ipv4 = peer(1).ipv4;
    PeerConfig loop = peer(5); loop.ipv4 = {127,0,0,1};
    PeerConfig pub = peer(6); pub.ipv4 = {8,8,8,8};
    ProBytes all;
    for (const auto& p : {peer(2), other, loop, pub, self_ip}) { const auto b = connect_wire(p); all.insert(all.end(), b.begin(), b.end()); }
    const ProBytes bssid{6,2,0x4d,0x48,0,0,9}; all.insert(all.end(), bssid.begin(), bssid.end());
    receive(*s, c, all); collect(*s);
    const auto h = s->health(); CHECK(h.backend_joined && h.rejected_peers == 3 && !h.requires_control_closure);
    const auto roster = snap(*s).roster; CHECK(roster.peers.size() == 3);   // local + .2 + .4.
    for (const auto& e : roster.peers) CHECK(e.local || e.peer.ipv4 == peer(2).ipv4 || e.peer.ipv4 == other.ipv4);
    receive(*s, c, disconnect_wire(other.ipv4)); collect(*s);
    CHECK(snap(*s).roster.peers.size() == 2);
}

void suite() { parsing(); classes(); validation(); session_configuration(); peer_admission(); discovery_admission(); retiring_capacity(); registry_integrity(); }
}
int main() { return test::run("lan_policy", suite); }
