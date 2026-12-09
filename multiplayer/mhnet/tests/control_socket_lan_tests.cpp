// Stage 4C.2.0: ControlSocket LAN policy with a scripted OS seam and a simulated interface list.
// No real network traffic: every syscall and interface observation is injected.
#include "mhnet/control_socket.hpp"
#include "mhnet/internet_policy.hpp"
#include "fake_transport.hpp"
#include <cerrno>
using namespace mhnet;
using test::peer;
namespace {
Ipv4Address ip(const char* text) { Ipv4Address out{}; CHECK(parse_ipv4(text, out) == Status::ok); return out; }
const TransportEndpoint kServer{{192,168,1,10}, 27312};

class Interfaces final : public LocalInterfaceSource {
public:
    LocalInterfaceList list_value{}; Status result{Status::ok}; std::size_t calls{};
    Interfaces() { add({127,0,0,1}, true, true, true); add({192,168,1,1}, true, true, false); }
    void add(Ipv4Address a, bool up, bool running, bool loopback) { list_value.entries[list_value.count++] = {a, up, running, loopback}; }
    Status list(LocalInterfaceList& out) noexcept override { ++calls; if (result == Status::ok) out = list_value; return result; }
    Ipv4Address routed{}; Status route_result{Status::not_found};
    Status route(const TransportEndpoint&, Ipv4Address& out) noexcept override { if (route_result == Status::ok) out = routed; return route_result; }
};

class Calls final : public ControlSocketSyscalls {
public:
    int connect_error{EINPROGRESS}, so_error{}, bind_error{}, open_error{}, setup_error{}, close_error{};
    std::size_t opened{}, closes{}, live{}, binds{}, connects{};
    TransportEndpoint last_bind{}, last_connect{};
    TransportEndpoint peer_endpoint{kServer}, local_endpoint{{192,168,1,1}, 50000};
    bool writable{true};
    SocketCall open() noexcept override { if (open_error) return {-1,open_error}; ++opened; ++live; return {7,0}; }
    SocketCall nonblocking(int) noexcept override { return setup_error ? SocketCall{-1,setup_error} : SocketCall{0,0}; }
    SocketCall close_on_exec(int) noexcept override { return {0,0}; }
    SocketCall no_sigpipe(int) noexcept override { return {0,0}; }
    SocketCall bind(int, TransportEndpoint e) noexcept override { ++binds; last_bind = e; return bind_error ? SocketCall{-1,bind_error} : SocketCall{0,0}; }
    SocketCall connect(int, TransportEndpoint e) noexcept override { ++connects; last_connect = e; return connect_error ? SocketCall{-1,connect_error} : SocketCall{0,0}; }
    SocketCall poll(int, bool, bool write, SocketReady& out) noexcept override { out = {false, write && writable, false, false}; return {1,0}; }
    SocketCall socket_error(int) noexcept override { return {so_error,0}; }
    SocketCall peer(int, TransportEndpoint& out) noexcept override { out = peer_endpoint; return {0,0}; }
    SocketCall local(int, TransportEndpoint& out) noexcept override { out = local_endpoint; return {0,0}; }
    SocketCall send(int, const std::uint8_t*, std::size_t size) noexcept override { return {static_cast<std::int64_t>(size),0}; }
    SocketCall receive(int, std::uint8_t*, std::size_t) noexcept override { return {-1,EAGAIN}; }
    SocketCall close(int) noexcept override { ++closes; if (live) --live; return close_error ? SocketCall{-1,close_error} : SocketCall{0,0}; }
};

LanPolicy policy() {
    LanPolicy p; p.local = ip("192.168.1.1"); p.server = kServer; p.peers[0] = ip("192.168.1.2"); p.peer_count = 1; return p;
}
SessionConfiguration config() { SessionConfiguration c; c.local = peer(1); c.server = kServer; c.lan = policy(); return c; }
ControlSocketOptions options(Interfaces& i, std::uint16_t port = 0) {
    ControlSocketOptions o; o.source = TransportEndpoint{ip("192.168.1.1"), port}; o.interfaces = &i; o.connect_timeout_ms = 1000; return o;
}
Status create(const SessionConfiguration& c, const ControlSocketOptions& o, Calls& calls, std::unique_ptr<ControlSocket>& out) {
    return ControlSocket::create(c, o, out, calls);
}
// Drives one connection attempt until it is established or terminal.
Status establish(ControlSocket& s, TransportTime now) {
    Status r = Status::pending;
    for (int n = 0; n < 8 && s.view().phase != ControlSocketPhase::connected && s.view().phase != ControlSocketPhase::closed; ++n) r = s.step(s.view().token, now);
    return r;
}

void default_policy_unchanged() {
    Interfaces i; Calls calls; std::unique_ptr<ControlSocket> s;
    // No LAN policy: a LAN server or LAN source is still rejected, as before Stage 4C.2.0.
    SessionConfiguration plain; plain.local = peer(1); plain.server = kServer;
    CHECK(create(plain, {}, calls, s) == Status::invalid_endpoint && !s);
    plain.server = {{127,0,0,1},27312};
    ControlSocketOptions lan_source; lan_source.source = TransportEndpoint{ip("192.168.1.1"), 0};
    CHECK(create(plain, lan_source, calls, s) == Status::invalid_endpoint);
    // Loopback defaults still accepted, and the interface source is never consulted.
    ControlSocketOptions loop; loop.source = TransportEndpoint{{127,0,0,2},0}; loop.interfaces = &i;
    CHECK(create(plain, loop, calls, s) == Status::ok && s);
    CHECK(i.calls == 0 && calls.opened == 0);
}

void lan_creation() {
    Interfaces i; Calls calls; std::unique_ptr<ControlSocket> s;
    CHECK(create(config(), options(i), calls, s) == Status::ok && s);
    CHECK(i.calls == 1 && calls.opened == 0);                          // No socket at creation.
    s.reset();
    // Source required and exact; no substitution.
    { ControlSocketOptions o; o.interfaces = &i; CHECK(create(config(), o, calls, s) == Status::invalid_endpoint); }
    { auto o = options(i); o.source->ipv4 = ip("192.168.1.5"); CHECK(create(config(), o, calls, s) == Status::invalid_endpoint); }
    { auto o = options(i); o.source->ipv4 = {127,0,0,1}; CHECK(create(config(), o, calls, s) == Status::invalid_endpoint); }
    // Server must equal the policy's single server endpoint.
    { auto c = config(); c.server = {ip("192.168.1.11"), 27312}; CHECK(create(c, options(i), calls, s) == Status::invalid_endpoint); }
    { auto c = config(); c.server.port = 27313; CHECK(create(c, options(i), calls, s) == Status::invalid_endpoint); }
    // Disallowed addresses in the policy itself.
    for (const char* bad : {"0.0.0.0", "255.255.255.255", "224.0.0.1", "8.8.8.8", "127.0.0.1", "192.168.1.255", "169.254.0.9"}) {
        auto c = config(); c.lan->server.ipv4 = ip(bad); c.server.ipv4 = c.lan->server.ipv4;
        CHECK(create(c, options(i), calls, s) == Status::invalid_endpoint);
    }
    { auto c = config(); c.lan->peer_count = 0; CHECK(create(c, options(i), calls, s) == Status::ok && s); s.reset(); }   // Discovery.
    { auto c = config(); c.lan->peers[0] = {127,0,0,1}; CHECK(create(c, options(i), calls, s) == Status::invalid_endpoint); }
    // Local identity address must match the policy (Session check).
    { auto c = config(); c.local = peer(2); CHECK(create(c, options(i), calls, s) == Status::invalid_endpoint); }
    // Interface availability.
    { Interfaces none; none.list_value.count = 0; CHECK(create(config(), options(none), calls, s) == Status::not_found); }
    { Interfaces down; down.list_value.entries[1].up = false; CHECK(create(config(), options(down), calls, s) == Status::invalid_state); }
    { Interfaces idle; idle.list_value.entries[1].running = false; CHECK(create(config(), options(idle), calls, s) == Status::invalid_state); }
    { Interfaces lo; lo.list_value.entries[1].loopback = true; CHECK(create(config(), options(lo), calls, s) == Status::invalid_state); }
    { Interfaces err; err.result = Status::transport_failure; CHECK(create(config(), options(err), calls, s) == Status::transport_failure); }
    { Interfaces other; other.list_value.entries[1].ipv4 = ip("192.168.1.9"); CHECK(create(config(), options(other), calls, s) == Status::not_found); }
    CHECK(calls.opened == 0 && calls.live == 0 && !s);
}

void connection() {
    // Valid policy: explicit bind to the configured source, connect to the configured server,
    // peer and effective-source verification as in loopback mode.
    Interfaces i; Calls calls; std::unique_ptr<ControlSocket> s;
    CHECK(create(config(), options(i), calls, s) == Status::ok);
    CHECK(s->start(0) == Status::pending);
    CHECK(calls.binds == 1 && calls.last_bind.ipv4 == ip("192.168.1.1") && calls.last_bind.port == 0);
    CHECK(calls.connects == 1 && calls.last_connect.ipv4 == kServer.ipv4 && calls.last_connect.port == kServer.port);
    establish(*s, 1);
    CHECK(s->view().phase == ControlSocketPhase::connected);
    CHECK(s->view().effective_source && s->view().effective_source->ipv4 == ip("192.168.1.1"));
    CHECK(s->shutdown() == Status::ok && calls.live == 0 && calls.closes == 1);

    // Peer endpoint differs from the configured server: refused and closed.
    { Calls c2; c2.peer_endpoint = {ip("192.168.1.12"), 27312}; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i), c2, t) == Status::ok); CHECK(t->start(0) == Status::pending);
      CHECK(establish(*t, 1) == Status::invalid_endpoint); CHECK(t->view().phase == ControlSocketPhase::closed && c2.live == 0); }
    // Kernel chose another source address: refused, never accepted as a fallback.
    { Calls c3; c3.local_endpoint = {ip("192.168.1.77"), 50001}; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i), c3, t) == Status::ok); CHECK(t->start(0) == Status::pending);
      CHECK(establish(*t, 1) == Status::invalid_endpoint); CHECK(t->view().effective_source->ipv4 == ip("192.168.1.77") && c3.live == 0); }
    // Explicit source port must be honoured exactly.
    { Calls c4; c4.local_endpoint = {ip("192.168.1.1"), 50001}; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i, 40000), c4, t) == Status::ok); CHECK(t->start(0) == Status::pending);
      CHECK(c4.last_bind.port == 40000); CHECK(establish(*t, 1) == Status::invalid_endpoint && c4.live == 0); }
    // Bind failure, refused connect, asynchronous SO_ERROR.
    { Calls c5; c5.bind_error = EADDRNOTAVAIL; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i), c5, t) == Status::ok); CHECK(t->start(0) == Status::transport_failure);
      CHECK(c5.connects == 0 && c5.live == 0 && t->view().phase == ControlSocketPhase::closed); }
    { Calls c6; c6.connect_error = ECONNREFUSED; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i), c6, t) == Status::ok); CHECK(t->start(0) == Status::refused && c6.live == 0); }
    { Calls c7; c7.so_error = EHOSTUNREACH; std::unique_ptr<ControlSocket> t;      // e.g. iOS local-network denial
      CHECK(create(config(), options(i), c7, t) == Status::ok); CHECK(t->start(0) == Status::pending);
      CHECK(establish(*t, 1) == Status::transport_failure && t->view().error == EHOSTUNREACH && c7.live == 0); }
    // Deadline.
    { Calls c8; c8.writable = false; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i), c8, t) == Status::ok); CHECK(t->start(0) == Status::pending);
      CHECK(t->step(t->view().token, 500) == Status::would_block);
      CHECK(t->step(t->view().token, 1000) == Status::timeout && c8.live == 0 && t->view().phase == ControlSocketPhase::closed); }
    // Cancellation while connecting.
    { Calls c9; c9.writable = false; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i), c9, t) == Status::ok); CHECK(t->start(0) == Status::pending);
      CHECK(t->shutdown() == Status::ok && c9.live == 0 && t->view().confirmed_closes == 1); }
}

void interface_recheck_and_generations() {
    // The interface is re-checked at every start; if it disappears no socket is opened and the
    // owner fails closed without trying another address.
    Interfaces i; Calls calls; std::unique_ptr<ControlSocket> s;
    CHECK(create(config(), options(i), calls, s) == Status::ok);
    CHECK(s->start(0) == Status::pending); establish(*s, 1);
    const auto first = s->view().token;
    CHECK(s->shutdown() == Status::ok); CHECK(s->reset() == Status::ok);
    i.list_value.entries[1].running = false;
    CHECK(s->start(10) == Status::invalid_state);
    CHECK(calls.opened == 1 && calls.live == 0 && s->view().phase == ControlSocketPhase::closed);
    CHECK(s->view().status == Status::invalid_state);
    CHECK(s->reset() == Status::ok);
    i.list_value.entries[1].running = true;
    CHECK(s->start(20) == Status::pending); establish(*s, 21);
    CHECK(s->view().phase == ControlSocketPhase::connected && calls.opened == 2);
    // Stale generation: the first incarnation's token is rejected.
    CHECK(s->step(first, 22) == Status::stale_operation);
    CHECK(s->shutdown() == Status::ok);
    CHECK(calls.opened == calls.closes && calls.live == 0 && s->view().confirmed_closes == 2);
}

void errno_independence_and_ownership() {
    // Failure handling does not depend on any particular (iOS permission-denial) errno: every
    // immediate connect error except ECONNREFUSED is transport_failure, every asynchronous
    // SO_ERROR fails, and each path ends with the single descriptor confirmed closed.
    Interfaces i;
    for (int e : {EPERM, EACCES, ENETUNREACH, EHOSTUNREACH, ETIMEDOUT, EADDRNOTAVAIL, ENETDOWN, ECONNRESET, EINVAL, 12345}) {
        Calls c; c.connect_error = e; std::unique_ptr<ControlSocket> t;
        CHECK(create(config(), options(i), c, t) == Status::ok);
        CHECK(t->start(0) == Status::transport_failure);
        CHECK(t->view().error == e && c.live == 0 && c.closes == 1 && t->view().confirmed_closes == 1);
        CHECK(t->view().phase == ControlSocketPhase::closed && t->reset() == Status::ok);
    }
    for (int e : {EPERM, EACCES, ENETUNREACH, EHOSTUNREACH, ETIMEDOUT, ECONNREFUSED, ECONNRESET, 54321}) {
        Calls c; c.so_error = e; std::unique_ptr<ControlSocket> t;
        CHECK(create(config(), options(i), c, t) == Status::ok); CHECK(t->start(0) == Status::pending);
        const auto r = establish(*t, 1);
        CHECK(r == (e == ECONNREFUSED ? Status::refused : Status::transport_failure));
        CHECK(t->view().error == e && c.live == 0 && t->view().confirmed_closes == 1);
    }
    // Immediate socket creation and configuration failures.
    { Calls c; c.open_error = EMFILE; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i), c, t) == Status::ok); CHECK(t->start(0) == Status::transport_failure);
      CHECK(c.opened == 0 && c.closes == 0 && t->view().phase == ControlSocketPhase::closed && t->reset() == Status::ok); }
    { Calls c; c.setup_error = EBADF; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i), c, t) == Status::ok); CHECK(t->start(0) == Status::transport_failure);
      CHECK(c.opened == 1 && c.closes == 1 && c.live == 0 && c.binds == 0); }
    // An unconfirmed close is reported as closure_uncertain and is never retried or reset.
    { Calls c; c.connect_error = ENETUNREACH; c.close_error = EIO; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i), c, t) == Status::ok); CHECK(t->start(0) == Status::transport_failure);
      CHECK(t->view().phase == ControlSocketPhase::closure_uncertain && t->view().close_calls == 1 && t->view().confirmed_closes == 0);
      CHECK(t->reset() == Status::invalid_state); CHECK(t->shutdown() == Status::transport_failure && c.closes == 1); }
    // Cancellation after establishment and during a pending deadline.
    { Calls c; std::unique_ptr<ControlSocket> t;
      CHECK(create(config(), options(i), c, t) == Status::ok); CHECK(t->start(0) == Status::pending); establish(*t, 1);
      CHECK(t->view().phase == ControlSocketPhase::connected);
      CHECK(t->shutdown() == Status::ok && c.live == 0 && t->view().confirmed_closes == 1 && t->reset() == Status::ok); }
}

void interface_enumeration_limits() {
    Calls c; std::unique_ptr<ControlSocket> t;
    // Truncated listing: an active match still passes; anything else fails closed.
    { Interfaces trunc; trunc.list_value.truncated = true; CHECK(create(config(), options(trunc), c, t) == Status::ok); }
    { Interfaces trunc; trunc.list_value.truncated = true; trunc.list_value.entries[1].ipv4 = ip("192.168.1.9");
      CHECK(create(config(), options(trunc), c, t) == Status::transport_failure); }
    { Interfaces trunc; trunc.list_value.truncated = true; trunc.list_value.entries[1].up = false;
      CHECK(create(config(), options(trunc), c, t) == Status::transport_failure); }
    // A source reporting an impossible count is rejected.
    { Interfaces bad; bad.list_value.count = kMaxLocalInterfaces + 1; CHECK(require_local_interface(ip("192.168.1.1"), bad) == Status::transport_failure); }
    // Duplicate address on a down and an up interface: the active one counts.
    { Interfaces dup; dup.list_value.entries[1].up = false; dup.add(ip("192.168.1.1"), true, true, false);
      CHECK(require_local_interface(ip("192.168.1.1"), dup) == Status::ok); }
    CHECK(c.opened == 0);
}

// Automatic local address: the routed source toward the server when it is an active LAN
// interface, otherwise the unique active LAN interface sharing the longest prefix with it.
void local_selection() {
    Ipv4Address out{};
    { Interfaces i; CHECK(select_local_interface(kServer, i, out) == Status::ok && out == ip("192.168.1.1")); }   // Prefix fallback.
    { Interfaces i; i.add(ip("10.0.0.5"), true, true, false); i.add(ip("192.168.2.7"), true, true, false);
      CHECK(select_local_interface(kServer, i, out) == Status::ok && out == ip("192.168.1.1")); }
    { Interfaces i; i.add(ip("10.0.0.5"), true, true, false); i.routed = ip("10.0.0.5"); i.route_result = Status::ok;
      CHECK(select_local_interface(kServer, i, out) == Status::ok && out == ip("10.0.0.5")); }        // Route wins.
    { Interfaces i; i.routed = ip("192.168.1.77"); i.route_result = Status::ok;                        // Route not an interface.
      CHECK(select_local_interface(kServer, i, out) == Status::ok && out == ip("192.168.1.1")); }
    { Interfaces i; i.routed = {127,0,0,1}; i.route_result = Status::ok;
      CHECK(select_local_interface(kServer, i, out) == Status::ok && out == ip("192.168.1.1")); }
    { Interfaces i; i.routed = kServer.ipv4; i.route_result = Status::ok; i.add(kServer.ipv4, true, true, false);
      CHECK(select_local_interface(kServer, i, out) == Status::ok && out == ip("192.168.1.1")); }      // Never the server itself.
    { Interfaces i; i.list_value.entries[1].ipv4 = ip("192.168.1.2"); i.add(ip("192.168.1.3"), true, true, false);
      out = {}; CHECK(select_local_interface(kServer, i, out) == Status::endpoint_conflict && out == Ipv4Address{}); }   // Tie.
    { Interfaces i; i.list_value.entries[1].running = false; CHECK(select_local_interface(kServer, i, out) == Status::not_found); }
    { Interfaces i; i.list_value.entries[1].ipv4 = ip("8.8.4.4"); CHECK(select_local_interface(kServer, i, out) == Status::not_found); }
    { Interfaces i; i.list_value.count = 1; i.list_value.truncated = true; CHECK(select_local_interface(kServer, i, out) == Status::transport_failure); }
    { Interfaces i; i.result = Status::transport_failure; CHECK(select_local_interface(kServer, i, out) == Status::transport_failure); }
}

// I5: internet (relay) sessions. A public or private server, the exact bound local address on an
// active interface, verified like LAN; the LAN policy keeps refusing public servers.
SessionConfiguration internet_config(const char* server = "198.51.100.7") {
    SessionConfiguration c; c.local = peer(1); c.server = {ip(server), 27312};
    TransportProfile t; t.direct_ipv4 = false; t.relay = true; t.local_offset = t.remote_offset = 10000;
    c.relay = true; c.pdp.profile = c.ptp.profile = t; c.internet = InternetPolicy{ip("192.168.1.1"), c.server}; return c;
}
void internet_sessions() {
    Interfaces i; std::unique_ptr<ControlSocket> s;
    { Calls calls; calls.peer_endpoint = {ip("198.51.100.7"), 27312};
      CHECK(create(internet_config(), options(i), calls, s) == Status::ok && s && calls.opened == 0);
      CHECK(s->start(0) == Status::pending && calls.last_bind.ipv4 == ip("192.168.1.1") && calls.last_connect.ipv4 == ip("198.51.100.7"));
      establish(*s, 1); CHECK(s->view().phase == ControlSocketPhase::connected);
      CHECK(s->shutdown() == Status::ok && calls.live == 0); s.reset(); }
    { Calls calls; calls.peer_endpoint = {ip("198.51.100.9"), 27312};                     // Peer must equal the resolved server.
      CHECK(create(internet_config(), options(i), calls, s) == Status::ok); CHECK(s->start(0) == Status::pending);
      CHECK(establish(*s, 1) == Status::invalid_endpoint && calls.live == 0); s.reset(); }
    Calls calls;
    CHECK(create(internet_config("10.0.0.9"), options(i), calls, s) == Status::ok); s.reset();   // Private relay.
    { auto o = options(i); o.source->ipv4 = ip("192.168.1.5"); CHECK(create(internet_config(), o, calls, s) == Status::invalid_endpoint); }
    { ControlSocketOptions o; o.interfaces = &i; CHECK(create(internet_config(), o, calls, s) == Status::invalid_endpoint); }
    { auto c = internet_config(); c.server.ipv4 = ip("198.51.100.8"); CHECK(create(c, options(i), calls, s) == Status::invalid_endpoint); }
    for (const char* bad : {"127.0.0.1", "0.0.0.0", "169.254.0.9", "224.0.0.1", "255.255.255.255"}) {
        auto c = internet_config(); c.server.ipv4 = c.internet->server.ipv4 = ip(bad);
        CHECK(create(c, options(i), calls, s) == Status::invalid_endpoint || create(c, options(i), calls, s) == Status::invalid_argument);
    }
    { auto c = internet_config(); c.lan = policy(); CHECK(create(c, options(i), calls, s) != Status::ok); }   // Never both policies.
    { Interfaces down; down.list_value.entries[1].up = false; CHECK(create(internet_config(), options(down), calls, s) == Status::invalid_state); }
    // The interface re-check at start applies as in LAN mode.
    { Interfaces live; CHECK(create(internet_config(), options(live), calls, s) == Status::ok);
      live.list_value.entries[1].running = false; CHECK(s->start(0) == Status::invalid_state && calls.opened == 0); s.reset(); }
    // LAN policy: a public server is refused, exactly as before.
    { auto c = config(); c.lan->server.ipv4 = c.server.ipv4 = ip("198.51.100.7"); CHECK(create(c, options(i), calls, s) == Status::invalid_endpoint); }
    CHECK(calls.live == 0 && !s);
}
void internet_selection() {
    const TransportEndpoint server{ip("198.51.100.7"), 27312}; Ipv4Address out{};
    { Interfaces i; CHECK(select_internet_interface(server, i, out) == Status::ok && out == ip("192.168.1.1")); }     // Sole interface.
    { Interfaces i; i.add(ip("100.72.3.4"), true, true, false);                                                        // Wi-Fi + cellular, no route.
      out = {}; CHECK(select_internet_interface(server, i, out) == Status::endpoint_conflict && out == Ipv4Address{}); }
    { Interfaces i; i.add(ip("100.72.3.4"), true, true, false); i.routed = ip("100.72.3.4"); i.route_result = Status::ok;
      CHECK(select_internet_interface(server, i, out) == Status::ok && out == ip("100.72.3.4")); }                  // Route wins.
    { Interfaces i; i.list_value.entries[1].ipv4 = ip("203.0.113.44"); CHECK(select_internet_interface(server, i, out) == Status::ok && out == ip("203.0.113.44")); }
    { Interfaces i; i.routed = ip("192.168.1.77"); i.route_result = Status::ok;                                        // Route not an interface.
      CHECK(select_internet_interface(server, i, out) == Status::ok && out == ip("192.168.1.1")); }
    { Interfaces i; i.list_value.entries[1].ipv4 = ip("169.254.4.4"); CHECK(select_internet_interface(server, i, out) == Status::not_found); }
    { Interfaces i; i.list_value.entries[1].running = false; CHECK(select_internet_interface(server, i, out) == Status::not_found); }
    { Interfaces i; i.list_value.truncated = true; CHECK(select_internet_interface(server, i, out) == Status::transport_failure); }
    { Interfaces i; i.result = Status::transport_failure; CHECK(select_internet_interface(server, i, out) == Status::transport_failure); }
    { Interfaces i; i.add(ip("192.168.1.1"), true, true, false); CHECK(select_internet_interface(server, i, out) == Status::ok); }   // Duplicate listing.
}

void suite() { internet_selection(); internet_sessions(); local_selection(); default_policy_unchanged(); lan_creation(); connection(); interface_recheck_and_generations();
               errno_independence_and_ownership(); interface_enumeration_limits(); }
}
int main() { return test::run("control_socket_lan (scripted OS seam)", suite); }
