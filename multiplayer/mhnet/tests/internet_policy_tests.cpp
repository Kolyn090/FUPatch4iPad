// I5: the internet address policy for relay profiles (classes, validation) and its Session-level
// use: a relay session admits members by PRO membership and MAC, so public addresses and several
// members sharing one public address are admitted; the LAN policy is unchanged. No sockets.
#include "mhnet/internet_policy.hpp"
#include "mhnet/session.hpp"
#include "fake_transport.hpp"
#include "pdp_bridge_fixture.hpp"
using namespace mhnet;
using test::peer;
namespace {
Ipv4Address ip(const char* text) { Ipv4Address out{}; CHECK(parse_ipv4(text, out) == Status::ok); return out; }

void classes() {
    for (const char* good : {"8.8.8.8", "198.51.100.7", "203.0.113.10", "100.64.0.1", "100.127.255.254", "1.1.1.1",
                             "10.0.0.1", "172.16.0.1", "192.168.1.10", "192.168.1.0", "203.0.113.255"}) {
        CHECK(internet_server_address(ip(good))); CHECK(internet_local_address(ip(good)));
    }
    for (const char* bad : {"0.0.0.0", "0.1.2.3", "127.0.0.1", "127.1.2.3", "169.254.1.1", "224.0.0.1", "239.255.255.250",
                            "240.0.0.1", "255.255.255.255"}) {
        CHECK(!internet_server_address(ip(bad))); CHECK(!internet_local_address(ip(bad)));
    }
    // The LAN policy is untouched by I5: public addresses stay outside it.
    CHECK(!lan_unicast_address(ip("198.51.100.7")) && !lan_unicast_address(ip("100.64.0.1")) && lan_unicast_address(ip("192.168.1.10")));
}

void validation() {
    InternetPolicy p{ip("192.168.1.20"), {ip("198.51.100.7"), 27312}};
    CHECK(validate_internet_policy(p) == Status::ok);
    { auto q = p; q.server.port = 0; CHECK(validate_internet_policy(q) == Status::invalid_endpoint); }
    { auto q = p; q.server.ipv4 = ip("127.0.0.1"); CHECK(validate_internet_policy(q) == Status::invalid_endpoint); }
    { auto q = p; q.local = ip("0.0.0.0"); CHECK(validate_internet_policy(q) == Status::invalid_endpoint); }   // Never automatic here.
    { auto q = p; q.local = ip("169.254.3.4"); CHECK(validate_internet_policy(q) == Status::invalid_endpoint); }
    { auto q = p; q.local = q.server.ipv4; CHECK(validate_internet_policy(q) == Status::endpoint_conflict); }
    { auto q = p; q.local = ip("100.70.1.2"); CHECK(validate_internet_policy(q) == Status::ok); }               // Cellular CGNAT.
    { auto q = p; q.server.ipv4 = ip("10.0.0.5"); CHECK(validate_internet_policy(q) == Status::ok); }           // Self-hosted relay.
}

SessionConfiguration relay(const InternetPolicy& p) {
    SessionConfiguration c; c.local = bridge_test::peer(1, p.local); c.server = p.server;
    TransportProfile t; t.direct_ipv4 = false; t.relay = true; t.local_offset = t.remote_offset = 10000;
    c.relay = true; c.pdp.profile = c.ptp.profile = t; c.internet = p; return c;
}

void session_configuration() {
    test::FakeTransport io; std::unique_ptr<Session> s;
    const InternetPolicy p{ip("192.168.1.20"), {ip("198.51.100.7"), 27312}};
    CHECK(Session::create(relay(p), io, s) == Status::ok && s); s.reset();
    { auto c = relay(p); c.local.ipv4 = ip("192.168.1.21"); CHECK(Session::create(c, io, s) == Status::invalid_endpoint && !s); }
    { auto c = relay(p); c.server.port = 27313; CHECK(Session::create(c, io, s) == Status::invalid_endpoint); }
    { auto c = relay(p); c.internet.reset(); CHECK(Session::create(c, io, s) == Status::unsupported_profile); }
    { auto c = relay(p); c.relay = false; c.pdp.profile = c.ptp.profile = TransportProfile{};
      CHECK(Session::create(c, io, s) == Status::unsupported_profile); }                       // Internet policy is relay-only.
    { auto c = relay(p); c.internet->server.ipv4 = c.server.ipv4 = ip("224.0.0.1"); CHECK(Session::create(c, io, s) == Status::invalid_argument || !s); }
    // The LAN policy refuses a public server exactly as before.
    SessionConfiguration lan; lan.local = bridge_test::peer(1, ip("192.168.1.20")); lan.server = p.server;
    lan.lan = LanPolicy{ip("192.168.1.20"), p.server, {}, 0};
    CHECK(Session::create(lan, io, s) == Status::invalid_endpoint);
}

void members_by_mac() {
    // Several members behind one public address (no relay_only ids), plus a public-address member:
    // all are admitted by MAC; departure of a shared address removes exactly one member.
    test::FakeTransport io; std::unique_ptr<Session> s;
    CHECK(Session::create(relay({ip("192.168.1.20"), {ip("198.51.100.7"), 27312}}), io, s) == Status::ok);
    const auto c = bridge_test::join(*s, {bridge_test::peer(2, ip("203.0.113.10")), bridge_test::peer(3, ip("203.0.113.10")),
                                          bridge_test::peer(4, ip("198.51.100.99"))});
    SessionSnapshot snap; CHECK(s->snapshot(snap) == Status::ok && snap.roster.peers.size() == 4);
    const ProBytes gone{3, 203, 0, 113, 10};
    CHECK(s->receive_control(c, {gone.data(), gone.size()}) == Status::ok); bridge_test::collect(*s);
    CHECK(s->snapshot(snap) == Status::ok && snap.roster.peers.size() == 3 && s->health().shared_token_departures == 1);
    CHECK(s->health().backend_joined);
}

void suite() { classes(); validation(); session_configuration(); members_by_mac(); }
} // namespace
int main() { return test::run("internet_policy", suite); }
