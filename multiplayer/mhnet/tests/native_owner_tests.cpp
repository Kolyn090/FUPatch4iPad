// Stage 4C.2.2: real PRO backend owner. The native Adapter drives the real ControlSocket,
// Session, ProControl and PeerRegistry in LAN mode. Only the OS seams are simulated: a scripted
// PRO server behind ControlSocketSyscalls (no real sockets) and an injected interface list.
// Time is an injected clock, except the OwnerThread cadence in the threaded tests.
#include "mhnet/native_owner.hpp"
#include "mhnet/native_lobby.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace mhnet;
using namespace mhnet::native;
namespace {
const Ipv4Address kLocal{192,168,1,20};
const TransportEndpoint kServer{{192,168,1,10}, 27312};
const Ipv4Address kStranger{192,168,1,99};     // Valid LAN address outside the allowlist.
const MacAddress kStrangerMac{2,0x4d,0x48,0,0,0x77};   // Never a session member.

class FakeClock final : public Clock {
public:
    std::atomic<std::uint64_t> now{1000};
    std::uint64_t now_ms() noexcept override { return now.load(); }
};
class FakeConfig final : public ConfigSource {
public:
    NativeConfig value{};
    FakeConfig() {
        value.lan.local = kLocal; value.lan.server = kServer;
        value.lan.peers[0] = {192,168,1,30}; value.lan.peers[1] = {192,168,1,31}; value.lan.peers[2] = {192,168,1,32};
        value.lan.peer_count = 3;
        value.mac = {0x02,0x4d,0x48,0,0,1}; value.nickname = "Probe";
        value.hall.hall = 24000; CHECK(native_custom_descriptor(24000, value.hall.room));
        const char g[] = "MHP2Q000"; std::copy(g, g + 8, value.hall.group.begin());
    }
    ConfigStatus load(NativeConfig& out) override { out = value; return ConfigStatus::ok; }
};
class Interfaces final : public LocalInterfaceSource {
public:
    LocalInterfaceList value{}; std::size_t calls{};
    std::function<void(std::size_t)> hook;           // Runs inside the listing (call number from 1).
    Interfaces() { value.entries[0] = {{127,0,0,1}, true, true, true}; value.entries[1] = {kLocal, true, true, false}; value.count = 2; }
    Status list(LocalInterfaceList& out) noexcept override { ++calls; if (hook) hook(calls); out = value; return Status::ok; }
    Ipv4Address routed{}; bool has_route{};          // I5: the OS route toward a server (default unknown).
    Status route(const TransportEndpoint&, Ipv4Address& out) noexcept override { if (!has_route) return Status::not_found; out = routed; return Status::ok; }
};
class ScriptedUdp final : public PdpSocketSyscalls {
public:
    int next_fd{200}, bind_error{}, bind_error_after{-1}, close_error{}, recv_error{};
    std::uint16_t recv_error_port{};
    std::map<int, TransportEndpoint> bound;
    std::map<int, std::deque<PdpSocketRead>> reads;
    std::map<int, std::deque<TransportBytes>> payloads;
    std::vector<TransportEndpoint> sent_remote;
    std::vector<int> closed;
    std::vector<int> receive_calls;
    std::function<void(int, PdpSocketRead&)> after_read;
    std::function<void(int)> on_close;
    bool flood{};
    int send_error{}; bool send_short{};
    std::function<void()> on_send;
    std::vector<TransportBytes> sent_bytes;
    PdpSocketCall open() noexcept override { return {next_fd++, 0}; }
    PdpSocketCall configure(int) noexcept override { return {0, 0}; }
    PdpSocketCall bind(int fd, TransportEndpoint endpoint) noexcept override {
        if (bind_error) return {-1, bind_error};
        if (bind_error_after == 0) return {-1, EADDRINUSE};
        if (bind_error_after > 0) --bind_error_after;
        bound[fd] = endpoint; return {0, 0};
    }
    PdpSocketCall local(int fd, TransportEndpoint& endpoint) noexcept override {
        auto it = bound.find(fd); if (it == bound.end()) return {-1, EBADF};
        endpoint = it->second; return {0, 0};
    }
    PdpSocketCall send(int, TransportEndpoint remote, const std::uint8_t* bytes, std::size_t size) noexcept override {
        sent_remote.push_back(remote); sent_bytes.emplace_back(bytes, bytes + size);
        if (on_send) on_send();
        if (send_error) return {-1, send_error};
        return {static_cast<std::int64_t>(size) - (send_short ? 1 : 0), 0};
    }
    PdpSocketRead receive(int fd, std::uint8_t* data, std::size_t capacity) noexcept override {
        receive_calls.push_back(fd);
        PdpSocketRead r;
        if (recv_error && (recv_error_port == 0 || bound.at(fd).port == recv_error_port))
            r = {{-1, recv_error}, {}, false, false};
        else if (flood) r = {{0, 0}, {}, false, false};
        else {
            auto& q = reads[fd];
            if (q.empty()) r = {{-1, EAGAIN}, {}, false, false};
            else {
                r = q.front(); q.pop_front();
                auto& bytes = payloads[fd].front();
                std::copy_n(bytes.begin(), std::min(bytes.size(), capacity), data);
                payloads[fd].pop_front();
            }
        }
        if (after_read) after_read(fd, r); // No Adapter/queue/fixture lock held.
        return r;
    }
    PdpSocketCall close(int fd) noexcept override {
        closed.push_back(fd);
        if (on_close) on_close(fd);
        return close_error ? PdpSocketCall{-1, close_error} : PdpSocketCall{0, 0};
    }
    int fd_for(std::uint16_t port) const {
        for (const auto& entry : bound) if (entry.second.port == port &&
            std::find(closed.begin(), closed.end(), entry.first) == closed.end()) return entry.first;
        return -1;
    }
    void inject(std::uint16_t port, Ipv4Address source, std::uint16_t source_port,
                const TransportBytes& bytes, bool truncated = false) {
        const int fd = fd_for(port); CHECK(fd >= 0);
        reads[fd].push_back({{static_cast<std::int64_t>(bytes.size()), 0}, {source, source_port}, true, truncated});
        payloads[fd].push_back(bytes);
    }
};
// Remote k: MAC 02:4d:48:00:00:k at the allowlisted 192.168.1.(28+k) (k = 2..4).
PeerConfig remote(std::uint8_t k) { return {{2,0x4d,0x48,0,0,k}, {192,168,1,static_cast<std::uint8_t>(28 + k)}, "Peer"}; }
ProBytes connect_wire(const PeerConfig& p) {
    ProBytes b(139,0); b[0]=2; std::copy(p.nickname.begin(),p.nickname.end(),b.begin()+1);
    std::copy(p.mac.begin(),p.mac.end(),b.begin()+129); std::copy(p.ipv4.begin(),p.ipv4.end(),b.begin()+135); return b;
}
ProBytes disconnect_wire(Ipv4Address a) { ProBytes b{3,0,0,0,0}; std::copy(a.begin(),a.end(),b.begin()+1); return b; }
const ProBytes kBssid{6,2,0x4d,0x48,0,0,9};

// Scripted PRO server behind the ControlSocket OS seam. Thread-safe; hooks run outside its lock,
// in the middle of the owner's socket operation (they model another thread acting at that moment).
class FakePro final : public ControlSocketSyscalls {
public:
    struct Conn {
        int fd{}; bool open{true}, uncertain{}, eof{}, logged_in{}, join_received{}, disconnect_received{};
        std::vector<std::uint8_t> sent, inbound; std::size_t parsed{}; std::size_t pings{};
    };
    enum class Event { open, close, close_failed, join_received, disconnect_received, inbound_read };
    mutable std::mutex m;
    std::vector<Conn> conns; std::vector<Event> log;
    int open_error{}, connect_error{EINPROGRESS}, so_error{}, close_error{}, setup_error{}, bind_error{};
    bool connect_ready{true}, writable{true}, auto_join{true}, send_bssid{true};
    std::vector<PeerConfig> members;                 // Records sent back on CONNECT, before the BSSID.
    TransportEndpoint last_bind{};
    std::function<void(Event)> hook;
    int next_fd{20};
    std::size_t live() const { std::lock_guard<std::mutex> l(m); std::size_t n = 0; for (const auto& c : conns) if (c.open) ++n; return n; }
    std::size_t opened() const { std::lock_guard<std::mutex> l(m); return conns.size(); }
    std::size_t count(Event e) const { std::lock_guard<std::mutex> l(m); return static_cast<std::size_t>(std::count(log.begin(), log.end(), e)); }
    Conn last() const { std::lock_guard<std::mutex> l(m); if (conns.empty()) { Conn none; none.fd = -1; none.open = false; return none; } return conns.back(); }
    void push(const ProBytes& b) { std::lock_guard<std::mutex> l(m); auto& c = conns.back(); c.inbound.insert(c.inbound.end(), b.begin(), b.end()); }
    void hangup() { std::lock_guard<std::mutex> l(m); conns.back().eof = true; }
    void set(bool FakePro::*knob, bool value) { std::lock_guard<std::mutex> l(m); this->*knob = value; }
    void set_close_error(int e) { std::lock_guard<std::mutex> l(m); close_error = e; }

    SocketCall open() noexcept override {
        { std::lock_guard<std::mutex> l(m); if (open_error) return {-1, open_error};
          Conn c; c.fd = next_fd++; conns.push_back(c); log.push_back(Event::open); }
        fire(Event::open); std::lock_guard<std::mutex> l(m); return {conns.back().fd, 0};
    }
    SocketCall nonblocking(int) noexcept override { std::lock_guard<std::mutex> l(m); return setup_error ? SocketCall{-1, setup_error} : SocketCall{0,0}; }
    SocketCall close_on_exec(int) noexcept override { return {0,0}; }
    SocketCall no_sigpipe(int) noexcept override { return {0,0}; }
    SocketCall bind(int, TransportEndpoint e) noexcept override { std::lock_guard<std::mutex> l(m); last_bind = e; return bind_error ? SocketCall{-1, bind_error} : SocketCall{0,0}; }
    TransportEndpoint last_connect{kServer};
    SocketCall connect(int, TransportEndpoint e) noexcept override { std::lock_guard<std::mutex> l(m); last_connect = e; return connect_error ? SocketCall{-1, connect_error} : SocketCall{0,0}; }
    SocketCall poll(int fd, bool read, bool write, SocketReady& out) noexcept override {
        std::lock_guard<std::mutex> l(m); auto* c = find(fd); if (!c) return {-1, EBADF};
        out = {read && (!c->inbound.empty() || c->eof), write && writable && connect_ready, false, false}; return {1,0};
    }
    SocketCall socket_error(int) noexcept override { std::lock_guard<std::mutex> l(m); return {so_error,0}; }
    SocketCall peer(int, TransportEndpoint& out) noexcept override { std::lock_guard<std::mutex> l(m); out = last_connect; return {0,0}; }
    SocketCall local(int, TransportEndpoint& out) noexcept override { std::lock_guard<std::mutex> l(m); out = {last_bind.ipv4 == Ipv4Address{} ? kLocal : last_bind.ipv4, 50000}; return {0,0}; }
    SocketCall send(int fd, const std::uint8_t* data, std::size_t size) noexcept override {
        std::vector<Event> events;
        {
            std::lock_guard<std::mutex> l(m); auto* c = find(fd); if (!c || !c->open) return {-1, EBADF};
            if (!writable) return {-1, EAGAIN};
            c->sent.insert(c->sent.end(), data, data + size);
            parse(*c, events);
        }
        for (auto e : events) fire(e);
        return {static_cast<std::int64_t>(size), 0};
    }
    SocketCall receive(int fd, std::uint8_t* data, std::size_t size) noexcept override {
        std::size_t n = 0;
        {
            std::lock_guard<std::mutex> l(m); auto* c = find(fd); if (!c || !c->open) return {-1, EBADF};
            if (c->inbound.empty()) return c->eof ? SocketCall{0,0} : SocketCall{-1, EAGAIN};
            n = std::min(size, c->inbound.size());
            std::copy(c->inbound.begin(), c->inbound.begin() + static_cast<std::ptrdiff_t>(n), data);
            c->inbound.erase(c->inbound.begin(), c->inbound.begin() + static_cast<std::ptrdiff_t>(n));
            log.push_back(Event::inbound_read);
        }
        fire(Event::inbound_read);
        return {static_cast<std::int64_t>(n), 0};
    }
    SocketCall close(int fd) noexcept override {
        Event e = Event::close; SocketCall r{0,0};
        {
            std::lock_guard<std::mutex> l(m); auto* c = find(fd); if (!c || !c->open) return {-1, EBADF};
            if (close_error) { c->uncertain = true; e = Event::close_failed; r = {-1, close_error}; }  // Unknown: stays counted live.
            else c->open = false;
            log.push_back(e);
        }
        fire(e); return r;
    }
private:
    Conn* find(int fd) { for (auto& c : conns) if (c.fd == fd) return &c; return nullptr; }
    void fire(Event e) { std::function<void(Event)> h; { std::lock_guard<std::mutex> l(m); h = hook; } if (h) h(e); }
    void parse(Conn& c, std::vector<Event>& events) {
        for (;;) {
            if (c.parsed >= c.sent.size()) return;
            const auto op = c.sent[c.parsed]; std::size_t need = op == 1 ? 144 : op == 2 ? 9 : 1;
            if (c.sent.size() - c.parsed < need) return;
            if (op == 1) c.logged_in = true;
            else if (op == 0) ++c.pings;
            else if (op == 3) { c.disconnect_received = true; log.push_back(Event::disconnect_received); events.push_back(Event::disconnect_received); }
            else if (op == 2) {
                c.join_received = true; log.push_back(Event::join_received); events.push_back(Event::join_received);
                if (auto_join) {
                    for (const auto& p : members) { const auto b = connect_wire(p); c.inbound.insert(c.inbound.end(), b.begin(), b.end()); }
                    if (send_bssid) c.inbound.insert(c.inbound.end(), kBssid.begin(), kBssid.end());
                }
            }
            c.parsed += need;
        }
    }
};

// ---- Game-side helpers (sequences OBSERVED in Stage 4C.1C) ----
void enter(Adapter& a, std::uint32_t group = 24000) {
    a.set_player_group(group); a.set_match_online(true); a.set_first_match_making_flg(0); a.set_match_proc(kProcStart);
}
void cancel_wrapper(Adapter& a, bool force = false) {
    a.set_match_proc(kProcCancel); a.set_first_match_making_flg(kFlagCancelled); a.match_cancel(); a.set_force_disconnect_flg(force);
}
std::string alias_of(const MacAddress& mac) { NativePeerAlias a{}; CHECK(encode_unicast(mac, a) == Status::ok); return std::string(a.begin(), a.end()); }
MatchingInfo players(Adapter& a) { MatchingInfo r; std::memset(&r, 0xEE, sizeof(r)); a.get_match_players(&r); return r; }
std::string person(const MatchingInfo& r, int i) { return std::string(r.persons[i].name, 16); }
std::size_t slots(const Adapter& a, SlotState s) {
    const auto l = a.ledger(); return static_cast<std::size_t>(std::count_if(l.begin(), l.end(), [s](const LedgerEntry& e) { return e.state == s; }));
}

// I5: scripted host resolver. Lookups complete only when the test says so; nothing blocks.
class FakeResolver final : public HostResolver {
public:
    struct Lookup { std::string host; bool done{}, cancelled{}, consumed{}; ResolveResult result{}; };
    std::vector<Lookup> lookups;                     // Index = ticket - 1.
    bool refuse{};
    std::uint64_t start(std::string_view host) noexcept override {
        if (refuse) return 0;
        lookups.push_back({std::string(host)}); return lookups.size();
    }
    ResolveResult poll(std::uint64_t t) noexcept override {
        ResolveResult gone{}; gone.state = ResolveState::failed; gone.status = Status::invalid_argument;
        if (t == 0 || t > lookups.size()) return gone;
        auto& l = lookups[t - 1];
        if (l.cancelled || l.consumed) return gone;
        if (!l.done) return {};
        l.consumed = true; return l.result;
    }
    void cancel(std::uint64_t t) noexcept override { if (t && t <= lookups.size()) lookups[t - 1].cancelled = true; }
    void resolve(std::size_t i, Ipv4Address a, std::size_t count = 1) {
        auto& l = lookups.at(i); l.done = true; l.result.state = ResolveState::resolved; l.result.status = Status::ok; l.result.address = a; l.result.ipv4_count = count;
    }
    void fail(std::size_t i, Status st, int error) {
        auto& l = lookups.at(i); l.done = true; l.result.state = ResolveState::failed; l.result.status = st; l.result.error = error;
    }
};

struct Rig {
    FakeClock clock; FakeConfig cfg; FakePro pro; Interfaces ifs; FakeResolver dns;
    std::unique_ptr<Adapter> adapter; std::unique_ptr<BackendOwner> owner;
    explicit Rig(OwnerOptions o = {}, const std::function<void(NativeConfig&)>& tweak = {}) {
        if (tweak) tweak(cfg.value);
        adapter = std::make_unique<Adapter>(cfg, clock); adapter->authenticate_player(); CHECK(adapter->mode() == BackendMode::mhnet);
        OwnerEnvironment e{&pro, &ifs}; e.resolver = &dns;
        CHECK(BackendOwner::create(*adapter, clock, e, o, owner) == Status::ok);
    }
    ~Rig() { pro.hook = nullptr; ifs.hook = nullptr; owner.reset(); }
    void steps(int n) { for (int i = 0; i < n; ++i) owner->step(); }
    // Steps until pred holds; tick_ms of injected time passes per step (lets the departure grace run).
    template <typename P> void until(P pred, int max = 64, std::uint64_t tick_ms = 0) {
        for (int i = 0; i < max && !pred(); ++i) { clock.now += tick_ms; owner->step(); }
        CHECK(pred());
    }
    OwnerPhase phase() const { return owner->view().phase; }
    void join_matched(std::vector<PeerConfig> members = {remote(2)}) {
        pro.members = std::move(members); enter(*adapter);
        until([&] { return phase() == OwnerPhase::joined; });
    }
    void idle() { owner->step(); until([&] { return phase() == OwnerPhase::idle && owner->view().pending_generation == 0; }, 64, 25); }
    // Every taken join answered exactly once with an accepted terminal result.
    void exactly_once(std::uint64_t uncertain = 0) {
        const auto s = owner->stats(); const auto a = adapter->stats();
        CHECK(s.failed_sent + s.closed_sent == s.joins_taken - uncertain);
        CHECK(a.retirements == s.failed_sent + s.closed_sent);
        CHECK(adapter->outstanding() == uncertain);
    }
};

// ============================================================================ tests
void configuration() {
    FakeClock clock; FakeConfig cfg; Adapter a(cfg, clock); a.authenticate_player();
    std::unique_ptr<BackendOwner> o;
    for (auto bad : {[] { OwnerOptions x; x.leave_timeout_ms = 0; return x; }(), [] { OwnerOptions x; x.commands_per_step = 0; return x; }(),
                     [] { OwnerOptions x; x.commands_per_step = 17; return x; }(), [] { OwnerOptions x; x.event_batches_per_step = 9; return x; }(),
                     [] { OwnerOptions x; x.connect_timeout_ms = 0; return x; }(), [] { OwnerOptions x; x.work_per_step = 33; return x; }(),
                     [] { OwnerOptions x; x.control.join_timeout_ms = 0; return x; }()})
        CHECK(BackendOwner::create(a, clock, {}, bad, o) == Status::invalid_argument && !o);
    std::unique_ptr<OwnerThread> t;
    OwnerThreadOptions to; to.busy_interval_ms = 0;
    CHECK(OwnerThread::create(a, clock, {}, {}, to, t) == Status::invalid_argument && !t);
    // Construction touches no socket and takes no command.
    FakePro pro; Interfaces ifs;
    CHECK(BackendOwner::create(a, clock, {&pro, &ifs}, {}, o) == Status::ok && o);
    CHECK(o->view().phase == OwnerPhase::idle && pro.opened() == 0 && !o->step());
}

void success_with_remote_peer() {
    Rig r; r.join_matched({remote(2)});
    CHECK(r.adapter->is_first_match_making() == kFlagSuccess && r.adapter->matching_flg());
    const auto c = r.pro.last();
    CHECK(c.logged_in && c.join_received && r.pro.last_bind.ipv4 == kLocal && r.pro.last_bind.port == 0);
    CHECK(c.sent.size() >= 153 && c.sent[0] == 1 && c.sent[144] == 2);
    CHECK(std::string(c.sent.begin() + 145, c.sent.begin() + 153) == "MHP2Q000");    // 24000 -> MHP2Q000.
    CHECK(std::equal(r.cfg.value.mac.begin(), r.cfg.value.mac.end(), c.sent.begin() + 1));
    const auto p = players(*r.adapter);
    CHECK(p.count == 2 && person(p, 1) == alias_of(remote(2).mac));
    CHECK(r.owner->stats().joined_sent == 1 && r.owner->view().health.backend_joined);
    // Departure: graceful DISCONNECT, single confirmed close, confirmed retirement.
    cancel_wrapper(*r.adapter); r.idle();
    CHECK(r.pro.last().disconnect_received && r.pro.count(FakePro::Event::close) == 1 && r.pro.live() == 0);
    const auto s = r.owner->stats();
    CHECK(s.graceful_leaves == 1 && s.forced_closes == 0 && s.closed_sent == 1 && s.sessions_opened == 1 && s.confirmed_closes == 1);
    CHECK(!r.owner->view().socket_present && r.adapter->is_first_match_making() == kFlagCancelled);
    r.exactly_once();
}

void success_without_remote_peer_and_membership() {
    Rig r; r.join_matched({});
    CHECK(r.adapter->attempt_state() == AttemptState::matched && r.adapter->is_first_match_making() == kFlagSuccess);
    CHECK(players(*r.adapter).count == 1 && r.adapter->matching_flg());   // Stage 4D.3D: solo hall entry.
    r.pro.push(connect_wire(remote(3))); r.steps(2);
    CHECK(r.adapter->attempt_state() == AttemptState::matched && r.adapter->is_first_match_making() == kFlagSuccess);
    r.pro.push(connect_wire(remote(2))); r.pro.push(connect_wire(remote(4))); r.steps(2);
    auto p = players(*r.adapter);                                // Stable registry (join) order.
    CHECK(p.count == 4 && person(p, 1) == alias_of(remote(3).mac) && person(p, 2) == alias_of(remote(2).mac) && person(p, 3) == alias_of(remote(4).mac));
    r.pro.push(disconnect_wire(remote(2).ipv4)); r.steps(2);
    p = players(*r.adapter);
    CHECK(p.count == 3 && person(p, 1) == alias_of(remote(3).mac) && person(p, 2) == alias_of(remote(4).mac));
    // Disconnect of an unknown address: nonfatal (last_failure diagnostic only).
    r.pro.push(disconnect_wire({192,168,1,77})); r.steps(2);
    CHECK(r.phase() == OwnerPhase::joined && r.owner->view().health.backend_joined && players(*r.adapter).count == 3);
    // Everyone leaves: still matched, alone (departure handled by the game).
    r.pro.push(disconnect_wire(remote(3).ipv4)); r.pro.push(disconnect_wire(remote(4).ipv4)); r.steps(2);
    CHECK(players(*r.adapter).count == 1 && r.adapter->matching_flg());
    CHECK(r.owner->stats().roster_sent == 6 && r.owner->stats().deliver_rejected == 0);
    cancel_wrapper(*r.adapter); r.idle(); CHECK(r.pro.live() == 0); r.exactly_once();
}

void unauthorized_peer_rejection() {
    Rig r; r.join_matched({remote(2), PeerConfig{{2,0x4d,0x48,0,0,0x55}, kStranger, "Peer"}});
    CHECK(players(*r.adapter).count == 2 && r.owner->view().health.rejected_peers == 1);
    r.pro.push(connect_wire(PeerConfig{{2,0x4d,0x48,0,0,0x56}, {192,168,1,98}, "Peer"}));
    r.pro.push(disconnect_wire(kStranger)); r.steps(3);           // Never admitted, so nothing to remove.
    CHECK(r.phase() == OwnerPhase::joined && r.owner->view().health.backend_joined && r.owner->view().health.rejected_peers == 2);
    CHECK(players(*r.adapter).count == 2 && r.owner->stats().roster_sent == 0);
    cancel_wrapper(*r.adapter); r.idle();
    CHECK(r.owner->stats().rejected_peers == 2 && r.pro.live() == 0); r.exactly_once();
}

void identity_conflict_is_terminal() {
    Rig r; r.join_matched({remote(2)});
    PeerConfig moved = remote(2); moved.ipv4 = remote(3).ipv4;   // Same MAC re-advertised elsewhere.
    r.pro.push(connect_wire(moved)); r.idle();
    CHECK(r.pro.live() == 0 && r.owner->stats().closed_sent == 1 && r.owner->stats().graceful_leaves == 0);
    CHECK(r.adapter->update() == kUpdateConnectionLost && r.adapter->update() == kUpdateConnectionLost);  // Persistent (§34).
    const auto kept = players(*r.adapter);   // §33: local alias kept, remotes cleared.
    CHECK(kept.count == 1 && person(kept, 0) == alias_of(r.cfg.value.mac) && person(kept, 1) == std::string(16, '\0'));
    r.exactly_once();
}

// §33: PRO server hangup while in a hall keeps only the local alias (no connection implied);
// sockets and remotes are released; a later entry reconnects and discovers remotes normally.
void server_loss_keeps_local_identity() {
    Rig r; const std::string local = alias_of(r.cfg.value.mac), zero(16, '\0');
    r.join_matched({remote(2), remote(3)});
    r.pro.hangup(); r.idle();
    CHECK(r.pro.live() == 0 && !r.owner->view().socket_present && !r.owner->view().health.backend_joined);
    CHECK(r.adapter->update() == kUpdateConnectionLost && r.adapter->update() == kUpdateConnectionLost);
    for (int i = 0; i < 3; ++i) {                                  // Repeated disconnected hall entries.
        const auto p = players(*r.adapter);
        CHECK(p.count == 1 && person(p, 0) == local && person(p, 1) == zero && person(p, 2) == zero);
        CHECK(!r.adapter->matching_flg() && r.adapter->match_online() && r.adapter->outstanding() == 0);   // §34: matchOnline kept.
        r.owner->step();
    }
    CHECK(r.adapter->stats().identity_preserved == 1 && r.pro.opened() == 1);
    r.adapter->match_end(); CHECK(players(*r.adapter).count == 0 && person(players(*r.adapter), 0) == zero);
    r.join_matched({remote(4)});                                   // Reconnection and discovery.
    const auto p = players(*r.adapter);
    CHECK(p.count == 2 && person(p, 0) == local && person(p, 1) == alias_of(remote(4).mac) && r.adapter->matching_flg());
    CHECK(r.pro.opened() == 2);
    cancel_wrapper(*r.adapter); r.idle(); CHECK(players(*r.adapter).count == 0 && r.pro.live() == 0);
    r.exactly_once();
}

// §34: server hangup, then the app is backgrounded: the background cancel completes with -10000.
void server_loss_then_background() {
    Rig r; r.join_matched({remote(2)}); r.pro.hangup(); r.idle();
    CHECK(r.adapter->update() == kUpdateConnectionLost && r.adapter->match_online() && r.pro.live() == 0);
    cancel_wrapper(*r.adapter, true); r.idle();
    CHECK(r.adapter->update() == kUpdateForcedDisconnect && r.adapter->update() == kUpdateOffline && !r.adapter->match_online());
    CHECK(players(*r.adapter).count == 0 && r.adapter->outstanding() == 0);
    r.join_matched({remote(3)}); CHECK(r.adapter->matching_flg() && r.adapter->update() == kUpdateOk);
    cancel_wrapper(*r.adapter); r.idle(); r.exactly_once();
}

void connection_failures() {
    { Rig r; r.pro.connect_error = ECONNREFUSED; enter(*r.adapter); r.steps(1);
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 1 && r.pro.live() == 0);
      CHECK(r.owner->stats().start_failures == 1 && r.owner->stats().failed_sent == 1); r.exactly_once(); }
    { Rig r; r.pro.so_error = EHOSTUNREACH; enter(*r.adapter); r.idle();     // e.g. iOS local-network denial.
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.live() == 0 && r.owner->stats().failed_sent == 1); r.exactly_once(); }
    { Rig r; r.pro.open_error = EMFILE; enter(*r.adapter); r.steps(1);
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0); r.exactly_once(); }
    { Rig r; r.ifs.value.entries[1].up = false; enter(*r.adapter); r.steps(1);   // Interface down: no socket at all.
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0 && r.owner->stats().create_failures == 1); r.exactly_once(); }
    { Rig r; r.pro.auto_join = false; enter(*r.adapter);                        // Server hangs up before BSSID.
      r.until([&] { return r.phase() == OwnerPhase::joining && r.pro.last().join_received; });
      r.pro.hangup(); r.idle();
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.live() == 0 && r.owner->stats().failed_sent == 1); r.exactly_once(); }
    { Rig r; r.join_matched({remote(2)}); r.pro.hangup(); r.idle();            // Server loss after success.
      CHECK(r.adapter->update() == kUpdateConnectionLost && r.owner->stats().closed_sent == 1 && r.pro.live() == 0); r.exactly_once(); }
}

void deadline_expiry() {
    { OwnerOptions o; o.control.join_timeout_ms = 60000; o.control.write_timeout_ms = 60000;
      Rig r(o); r.pro.send_bssid = false; enter(*r.adapter);
      r.until([&] { return r.phase() == OwnerPhase::joining && r.pro.last().join_received; });
      r.clock.now += kMatchmakingDeadlineMs - 1; r.steps(2); CHECK(r.phase() == OwnerPhase::joining);
      r.clock.now += 1; r.idle();                                    // Adapter deadline -> owed leave.
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.adapter->stats().deadline_failures == 1);
      CHECK(r.pro.live() == 0 && r.owner->stats().forced_closes == 1 && r.owner->stats().closed_sent == 1); r.exactly_once(); }
    { Rig r; r.pro.send_bssid = false; enter(*r.adapter);            // PRO join timeout (5 s) first.
      r.until([&] { return r.phase() == OwnerPhase::joining && r.pro.last().join_received; });
      r.clock.now += 5000; r.idle();
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.owner->stats().failed_sent == 1 && r.pro.live() == 0); r.exactly_once(); }
    { Rig r; r.pro.connect_ready = false; enter(*r.adapter); r.steps(2);   // TCP connect timeout (5 s).
      CHECK(r.phase() == OwnerPhase::connecting);
      r.clock.now += 5000; r.idle();
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.live() == 0); r.exactly_once(); }
}

void cancellation_in_every_phase() {
    // Before the owner takes the join: withdrawn by the adapter, never seen, never connected.
    { Rig r; enter(*r.adapter); cancel_wrapper(*r.adapter); r.steps(3);
      CHECK(r.pro.opened() == 0 && r.owner->stats().joins_taken == 0 && r.adapter->outstanding() == 0); }
    // Taken but not yet started (the owner holds it pending behind a slow close).
    // Covered in pending_join_revalidation(); here: each phase of a started session.
    struct Case { const char* name; std::function<void(Rig&)> reach; OwnerPhase phase; bool graceful; };
    const std::vector<Case> cases{
        {"connecting", [](Rig& r) { r.pro.connect_ready = false; enter(*r.adapter); r.steps(2); }, OwnerPhase::connecting, false},
        {"logging_in", [](Rig& r) { enter(*r.adapter); r.steps(2); r.pro.set(&FakePro::writable, false); r.steps(1); }, OwnerPhase::logging_in, false},
        {"joining", [](Rig& r) { r.pro.send_bssid = false; enter(*r.adapter);
                                  r.until([&] { return r.pro.last().join_received; }); }, OwnerPhase::joining, false},
        {"joined", [](Rig& r) { r.join_matched({remote(2)}); }, OwnerPhase::joined, true},
    };
    for (const auto& c : cases) {
        Rig r; c.reach(r); CHECK(r.phase() == c.phase);
        cancel_wrapper(*r.adapter); r.pro.set(&FakePro::writable, true); r.idle();
        CHECK(r.pro.live() == 0 && r.pro.opened() == 1 && r.owner->stats().closed_sent == 1);
        CHECK(r.owner->stats().graceful_leaves == (c.graceful ? 1u : 0u) && r.pro.last().disconnect_received == c.graceful);
        CHECK(r.adapter->is_first_match_making() == kFlagCancelled); r.exactly_once();
    }
    // Cancel while already leaving (repeated cancel + re-entry): one leave, one close.
    { Rig r; r.join_matched({remote(2)}); r.pro.set(&FakePro::writable, false);
      cancel_wrapper(*r.adapter); r.steps(1); CHECK(r.phase() == OwnerPhase::leaving);
      cancel_wrapper(*r.adapter); r.steps(1); CHECK(r.owner->stats().leaves_taken == 1);
      r.pro.set(&FakePro::writable, true); r.idle();
      CHECK(r.pro.count(FakePro::Event::close) == 1 && r.owner->stats().closed_sent == 1); r.exactly_once(); }
}

void departure_grace() {
    Rig r; r.join_matched({remote(2)});
    cancel_wrapper(*r.adapter); r.steps(5);                         // Same instant: grace running.
    CHECK(r.phase() == OwnerPhase::leaving && !r.pro.last().disconnect_received && r.pro.live() == 1);
    r.pro.push(connect_wire(remote(3))); r.clock.now += 499; r.steps(3);   // Processing continues, nothing published.
    CHECK(!r.pro.last().disconnect_received && r.owner->stats().roster_sent == 0 && r.owner->view().health.backend_joined);
    r.clock.now += 1; r.steps(3);
    CHECK(r.pro.last().disconnect_received && r.pro.live() == 0 && r.phase() == OwnerPhase::idle);
    CHECK(r.owner->stats().graceful_leaves == 1 && r.owner->stats().closed_sent == 1); r.exactly_once();
    // No grace for a session that never joined, nor on owner shutdown (bounded).
    { Rig q; q.pro.send_bssid = false; enter(*q.adapter); q.until([&] { return q.pro.last().join_received; });
      cancel_wrapper(*q.adapter); q.steps(1); CHECK(q.pro.live() == 0 && !q.pro.last().disconnect_received); q.exactly_once(); }
    { Rig q; q.join_matched({remote(2)}); cancel_wrapper(*q.adapter); q.steps(1); q.owner->shutdown();
      CHECK(q.pro.live() == 0 && q.owner->stats().forced_closes == 1); q.exactly_once(); }
}

void late_success_after_cancel() {
    // (a) Server's BSSID is already buffered when the cancel lands: the leave is taken first and
    // the late join success is suppressed (never published), then a graceful leave.
    { Rig r; r.pro.auto_join = false; enter(*r.adapter);
      r.until([&] { return r.pro.last().join_received; });
      r.pro.push(connect_wire(remote(2))); r.pro.push(kBssid);
      cancel_wrapper(*r.adapter); r.idle();
      const auto s = r.owner->stats();
      CHECK(s.joined_sent == 0 && s.late_results_suppressed >= 1 && s.closed_sent == 1 && s.graceful_leaves == 1);
      CHECK(r.adapter->is_first_match_making() == kFlagCancelled && players(*r.adapter).count == 0 && r.pro.live() == 0);
      r.exactly_once(); }
    // (b) The cancel lands on a game thread exactly while the owner is reading the BSSID (after it
    // took its commands): joined is refused as stale, the slot stays owed and is retired by the leave.
    { Rig r; r.pro.auto_join = false; enter(*r.adapter);
      r.until([&] { return r.pro.last().join_received; });
      r.pro.push(connect_wire(remote(2))); r.pro.push(kBssid);
      bool fired = false;
      r.pro.hook = [&](FakePro::Event e) { if (e == FakePro::Event::inbound_read && !fired) { fired = true; cancel_wrapper(*r.adapter); } };
      r.idle(); r.pro.hook = nullptr;
      const auto s = r.owner->stats();
      CHECK(fired && s.joined_sent == 1 && s.deliver_stale == 1 && s.closed_sent == 1);
      CHECK(r.adapter->is_first_match_making() == kFlagCancelled && !r.adapter->matching_flg() && r.pro.live() == 0);
      r.exactly_once(); }
}

void slow_closure_delays_next_connection() {
    for (bool timeout : {false, true}) {
        Rig r; r.join_matched({remote(2)});
        r.pro.set(&FakePro::writable, false);                     // DISCONNECT cannot be written yet.
        cancel_wrapper(*r.adapter); enter(*r.adapter);            // Leave A, join B immediately.
        const auto b = r.adapter->generation();
        r.steps(5);
        CHECK(r.phase() == OwnerPhase::leaving && r.owner->view().pending_generation == b && r.pro.opened() == 1);
        r.clock.now += 1000; r.steps(3); CHECK(r.pro.opened() == 1);   // Grace over, DISCONNECT unsent: still within budget.
        if (timeout) r.clock.now += 1500; else r.pro.set(&FakePro::writable, true);   // 500 ms grace + 2000 ms budget.
        r.until([&] { return r.owner->view().active_generation == b; });
        { std::lock_guard<std::mutex> l(r.pro.m);                    // Close of A strictly before open of B.
          const auto& log = r.pro.log; const auto close = std::find(log.begin(), log.end(), FakePro::Event::close);
          const auto second_open = std::find(std::find(log.begin(), log.end(), FakePro::Event::open) + 1, log.end(), FakePro::Event::open);
          CHECK(close != log.end() && second_open != log.end() && close < second_open); }
        CHECK(r.owner->stats().leave_timeouts == (timeout ? 1u : 0u) && r.pro.last().fd != r.pro.conns.front().fd);
        r.pro.set(&FakePro::writable, true);
        r.until([&] { return r.adapter->matching_flg(); });
        cancel_wrapper(*r.adapter); r.idle(); CHECK(r.pro.live() == 0); r.exactly_once();
    }
}

void pending_join_revalidation() {
    auto slow_a = [](Rig& r) { r.join_matched({remote(2)}); r.pro.set(&FakePro::writable, false); cancel_wrapper(*r.adapter); enter(*r.adapter); r.steps(2); };
    // (1) Pending join cancelled by the game: leave{B} answered closed, B never connects.
    { Rig r; slow_a(r); const auto b = r.adapter->generation(); CHECK(r.owner->view().pending_generation == b);
      cancel_wrapper(*r.adapter); r.steps(1); CHECK(r.owner->view().pending_generation == 0);
      r.pro.set(&FakePro::writable, true); r.idle();
      CHECK(r.pro.opened() == 1 && r.owner->stats().joins_started == 1); r.exactly_once(); }
    // (2) Pending join expires exactly while A's close completes (after commands were taken this
    // step): revalidation refuses it, failed{B}, no connection.
    { Rig r; slow_a(r);
      r.pro.hook = [&](FakePro::Event e) { if (e == FakePro::Event::close) r.clock.now += kMatchmakingDeadlineMs; };
      r.pro.set(&FakePro::writable, true); r.idle(); r.pro.hook = nullptr;
      CHECK(r.pro.opened() == 1 && r.owner->stats().joins_not_wanted == 1 && r.adapter->is_first_match_making() == kFlagFailure);
      r.exactly_once(); }
    // (3) Pending join cancelled by a game thread at that same moment: refused, never connects.
    { Rig r; slow_a(r);
      r.pro.hook = [&](FakePro::Event e) { if (e == FakePro::Event::close) cancel_wrapper(*r.adapter); };
      r.pro.set(&FakePro::writable, true); r.idle(); r.pro.hook = nullptr;
      CHECK(r.pro.opened() == 1 && r.owner->stats().joins_not_wanted == 1); r.exactly_once(); }
    // (4) Still wanted: starts after A's confirmed close, within its own deadline.
    { Rig r; slow_a(r); r.pro.set(&FakePro::writable, true);
      r.until([&] { return r.adapter->matching_flg(); }, 64, 25);
      CHECK(r.pro.opened() == 2 && r.owner->stats().joins_started == 2);
      cancel_wrapper(*r.adapter); r.idle(); r.exactly_once(); }
}

void uncertain_closure_blocks_reconnection() {
    // Graceful leave whose close fails: lost{A}, blocked, never closed{A}.
    { Rig r; r.join_matched({remote(2)}); r.pro.set_close_error(EIO);
      cancel_wrapper(*r.adapter);
      r.until([&] { return r.phase() == OwnerPhase::blocked; }, 64, 25);
      const auto a = r.owner->view().uncertain_generation;
      CHECK(a != 0 && r.owner->stats().lost_sent == 1 && r.owner->stats().uncertain_closes == 1);
      CHECK(r.owner->view().socket.phase == ControlSocketPhase::closure_uncertain);
      r.pro.set_close_error(0);                                     // Even if the OS recovers: still blocked.
      enter(*r.adapter); r.steps(3);
      CHECK(r.pro.opened() == 1 && r.owner->stats().joins_refused_blocked == 1 && r.adapter->is_first_match_making() == kFlagFailure);
      for (int i = 0; i < 20; ++i) { cancel_wrapper(*r.adapter); enter(*r.adapter); r.steps(2); }
      CHECK(r.pro.opened() == 1 && r.adapter->outstanding() == 1 && slots(*r.adapter, SlotState::leave_sent) == 1);
      CHECK(r.adapter->ledger()[0].generation == a || r.adapter->ledger()[1].generation == a || r.adapter->ledger()[2].generation == a || r.adapter->ledger()[3].generation == a);
      CHECK(r.phase() == OwnerPhase::blocked && r.pro.count(FakePro::Event::close_failed) == 1);
      r.exactly_once(1);
      r.owner->shutdown(); CHECK(r.adapter->outstanding() == 1 && r.owner->view().uncertain_generation == a); }
    // Session loss while joined, then the close fails: lost -> -10000; the owed leave is a no-op.
    { Rig r; r.join_matched({remote(2)}); r.pro.set_close_error(EIO); r.pro.hangup();
      r.until([&] { return r.phase() == OwnerPhase::blocked; });
      CHECK(r.adapter->update() == kUpdateConnectionLost && r.owner->stats().lost_sent == 1);
      r.steps(3); CHECK(r.owner->stats().leaves_taken == 1 && r.owner->stats().closed_sent == 0 && r.adapter->outstanding() == 1); }
    // Failed start whose cleanup close fails.
    { Rig r; r.pro.connect_error = ECONNREFUSED; r.pro.set_close_error(EIO); enter(*r.adapter); r.steps(2);
      CHECK(r.phase() == OwnerPhase::blocked && r.owner->stats().lost_sent == 1 && r.adapter->is_first_match_making() == kFlagFailure);
      r.exactly_once(1); }
}

void ledger_saturation() {
    // Churn while A closes slowly: the owner never holds more than A plus one pending join.
    { Rig r; r.join_matched({remote(2)}); r.pro.set(&FakePro::writable, false);
      for (int i = 0; i < 12; ++i) { cancel_wrapper(*r.adapter); enter(*r.adapter); r.steps(1);
          CHECK(r.adapter->outstanding() <= 2 && r.adapter->stats().ledger_full == 0); }
      r.pro.set(&FakePro::writable, true);
      r.until([&] { return r.adapter->matching_flg(); }, 64, 25);
      CHECK(r.pro.opened() == 2); cancel_wrapper(*r.adapter); r.idle(); r.exactly_once(); }
    // With the owner as sole consumer the ledger cannot saturate: an uncertain close holds one
    // slot forever, and every later join is refused without a socket and retired at once.
    { Rig r; r.join_matched({remote(2)}); r.pro.set_close_error(EIO); cancel_wrapper(*r.adapter);
      r.until([&] { return r.phase() == OwnerPhase::blocked; }, 64, 25);
      for (int i = 0; i < 12; ++i) { enter(*r.adapter); r.steps(1); cancel_wrapper(*r.adapter); r.steps(1);
          CHECK(r.adapter->outstanding() == 1 && r.adapter->stats().ledger_full == 0); }
      CHECK(r.pro.opened() == 1); r.exactly_once(1); }
}

void unaccounted_obligations() {
    // Obligations handed out to another consumer before the owner attached: the owner cannot vouch
    // for their retirement. It fails closed: blocked, no terminal result, slots stay owed.
    Rig r; r.owner.reset();                       // Detach the rig's owner: the adapter now refuses any owner.
    FakeClock clock; FakeConfig cfg; Adapter a(cfg, clock); a.authenticate_player();
    std::vector<std::uint64_t> held;
    for (int i = 0; i < 4; ++i) {
        enter(a); Command c;
        while (a.take_command(c) && c.kind == CommandKind::leave) held.push_back(c.generation);   // Leaves in flight.
        CHECK(c.kind == CommandKind::join && c.generation == a.generation());
        BackendResult lost; lost.kind = ResultKind::lost; lost.generation = c.generation; CHECK(a.deliver(lost) == Status::ok);
    }
    CHECK(held.size() == 3 && a.outstanding() == 4);
    enter(a); CHECK(a.is_first_match_making() == kFlagFailure && a.stats().ledger_full == 1);   // Saturated: refused, nothing dropped.
    std::unique_ptr<BackendOwner> o;
    CHECK(BackendOwner::create(a, clock, OwnerEnvironment{&r.pro, &r.ifs}, {}, o) == Status::ok);
    CHECK(o->view().phase == OwnerPhase::blocked && o->view().inherited_unretired == 4);
    o->step();                                    // Takes the one unclaimed leave: unknown, not retired.
    const auto s = o->stats();
    CHECK(s.leaves_unknown == 1 && o->view().unknown_generation != 0 && s.closed_sent == 0 && s.failed_sent == 0);
    CHECK(a.outstanding() == 4 && slots(a, SlotState::leave_sent) == 4);
    // The original consumer confirms its retirements; capacity returns only that way. The owner
    // stays blocked: new entries fail without a socket (and are retired exactly once).
    for (auto g : held) { BackendResult closed; closed.kind = ResultKind::closed; closed.generation = g; CHECK(a.deliver(closed) == Status::ok); }
    CHECK(a.outstanding() == 1);
    enter(a); o->step(); o->step();
    CHECK(r.pro.opened() == 0 && a.is_first_match_making() == kFlagFailure && o->stats().joins_refused_blocked == 1);
    CHECK(o->stats().failed_sent == 1 && a.outstanding() == 1);
}

void process_lifetime_ownership() {
    // One owner per adapter, ever: neither a concurrent nor a replacement owner can attach.
    Rig r; std::unique_ptr<BackendOwner> second;
    CHECK(BackendOwner::create(*r.adapter, r.clock, OwnerEnvironment{&r.pro, &r.ifs}, {}, second) == Status::invalid_state && !second);
    CHECK(r.adapter->backend_attached());
    r.join_matched({remote(2)}); r.pro.set_close_error(EIO); cancel_wrapper(*r.adapter);
    r.until([&] { return r.phase() == OwnerPhase::blocked; }, 64, 25);
    r.owner.reset();                              // Owner destroyed after an uncertain close.
    CHECK(!r.adapter->backend_attached() && r.adapter->outstanding() == 1);
    r.pro.set_close_error(0);
    CHECK(BackendOwner::create(*r.adapter, r.clock, OwnerEnvironment{&r.pro, &r.ifs}, {}, second) == Status::invalid_state && !second);
    std::unique_ptr<OwnerThread> t;
    CHECK(OwnerThread::create(*r.adapter, r.clock, OwnerEnvironment{&r.pro, &r.ifs}, {}, {}, t) == Status::invalid_state && !t);
    enter(*r.adapter); CHECK(r.pro.opened() == 1);   // Nobody can connect again in this process.
    // A clean permanent shutdown is equally final.
    Rig q; q.join_matched({remote(2)}); cancel_wrapper(*q.adapter); q.idle(); q.owner.reset();
    CHECK(q.adapter->outstanding() == 0 &&
          BackendOwner::create(*q.adapter, q.clock, OwnerEnvironment{&q.pro, &q.ifs}, {}, second) == Status::invalid_state);
}

// Stage 4C.2.4A: each startup failure is attributed to its own operation and errno, and to the
// generation that failed, even when the cleanup close fails with a different errno.
void start_failure_diagnostics() {
    struct Case { const char* name; std::function<void(Rig&)> inject; StartOperation op; Status status; int error; std::size_t opened; };
    const std::vector<Case> cases{
        {"socket_open", [](Rig& r) { r.pro.open_error = EMFILE; }, StartOperation::socket_open, Status::transport_failure, EMFILE, 0},
        {"configure", [](Rig& r) { r.pro.setup_error = EINVAL; }, StartOperation::configure, Status::transport_failure, EINVAL, 1},
        {"bind", [](Rig& r) { r.pro.bind_error = EADDRNOTAVAIL; }, StartOperation::bind, Status::transport_failure, EADDRNOTAVAIL, 1},
        {"connect", [](Rig& r) { r.pro.connect_error = EHOSTUNREACH; }, StartOperation::connect, Status::transport_failure, EHOSTUNREACH, 1},
        {"connect_refused", [](Rig& r) { r.pro.connect_error = ECONNREFUSED; }, StartOperation::connect, Status::refused, ECONNREFUSED, 1},
        {"create", [](Rig& r) { r.ifs.value.entries[1].running = false; }, StartOperation::create, Status::invalid_state, 0, 0},
        {"preflight", [](Rig& r) { r.ifs.hook = [&r](std::size_t n) { if (n == 2) r.ifs.value.entries[1].up = false; }; }, StartOperation::preflight, Status::invalid_state, 0, 0},
    };
    for (const auto& c : cases) {
        Rig r; c.inject(r); enter(*r.adapter); const auto g = r.adapter->generation(); r.steps(2);
        const auto s = r.owner->stats(); const auto f = s.last_start_failure;
        CHECK(s.start_failure_records == 1 && f.generation == g && f.operation == c.op && f.status == c.status && f.error == c.error);
        CHECK(s.joins_started == 0 && r.pro.opened() == c.opened && r.pro.live() == 0 && r.adapter->is_first_match_making() == kFlagFailure);
        CHECK(std::string(start_operation_name(f.operation)) == c.name || std::string(c.name) == "connect_refused");
        r.exactly_once();
    }
    // The cleanup close fails too (EIO): the recorded errno is still the connect's own.
    { Rig r; r.pro.connect_error = ENETUNREACH; r.pro.set_close_error(EIO); enter(*r.adapter); const auto g = r.adapter->generation(); r.steps(2);
      const auto f = r.owner->stats().last_start_failure;
      CHECK(f.generation == g && f.operation == StartOperation::connect && f.error == ENETUNREACH && r.phase() == OwnerPhase::blocked);
      CHECK(r.owner->stats().lost_sent == 1); }
    // Two attempts with different failures: each record carries its own generation.
    { Rig r; r.pro.bind_error = EACCES; enter(*r.adapter); const auto g1 = r.adapter->generation(); r.steps(2);
      CHECK(r.owner->stats().last_start_failure.generation == g1 && r.owner->stats().last_start_failure.operation == StartOperation::bind);
      cancel_wrapper(*r.adapter); r.adapter->match_end();
      r.pro.bind_error = 0; r.pro.connect_error = EPERM; enter(*r.adapter); const auto g2 = r.adapter->generation(); r.steps(2);
      const auto s = r.owner->stats();
      CHECK(g2 != g1 && s.start_failure_records == 2 && s.last_start_failure.generation == g2 &&
            s.last_start_failure.operation == StartOperation::connect && s.last_start_failure.error == EPERM);
      // A later successful join leaves the last failure record untouched.
      r.pro.connect_error = EINPROGRESS; r.join_matched({remote(2)});
      CHECK(r.owner->stats().start_failure_records == 2 && r.owner->stats().last_start_failure.generation == g2);
      cancel_wrapper(*r.adapter); r.idle(); r.exactly_once(); }
}

void final_authorization() {
    // Interface listing #1 runs inside ControlSocket::create (before the final authorization),
    // #2 inside start() (after it). A cancel or expiry before the boundary prevents the start.
    { Rig r; r.ifs.hook = [&](std::size_t n) { if (n == 1) cancel_wrapper(*r.adapter); };
      enter(*r.adapter); r.steps(2);
      CHECK(r.pro.opened() == 0 && r.owner->stats().joins_withdrawn_at_start == 1 && r.owner->stats().failed_sent == 1);
      CHECK(!r.owner->view().socket_present && r.adapter->is_first_match_making() == kFlagCancelled); r.exactly_once(); }
    { Rig r; r.ifs.hook = [&](std::size_t n) { if (n == 1) r.clock.now += kMatchmakingDeadlineMs; };
      enter(*r.adapter); r.steps(2);
      CHECK(r.pro.opened() == 0 && r.owner->stats().joins_withdrawn_at_start == 1 && r.adapter->is_first_match_making() == kFlagFailure);
      r.exactly_once(); }
    // A cancel after the boundary (inside start's interface check): the join is started and then
    // cleaned up as an ordinary cancel; one socket, one confirmed close, one terminal result.
    { Rig r; r.ifs.hook = [&](std::size_t n) { if (n == 2) cancel_wrapper(*r.adapter); };
      enter(*r.adapter); r.idle();
      CHECK(r.pro.opened() == 1 && r.pro.live() == 0 && r.owner->stats().joins_started == 1 && r.owner->stats().closed_sent == 1);
      r.exactly_once(); }
    // The connect deadline is measured from a fresh time taken at start, not the step's time.
    { Rig r; r.pro.connect_ready = false; r.ifs.hook = [&](std::size_t n) { if (n == 1) r.clock.now += 3000; };
      enter(*r.adapter); r.steps(1);
      CHECK(r.phase() == OwnerPhase::connecting);
      r.clock.now += 4999; r.steps(2); CHECK(r.phase() == OwnerPhase::connecting);   // 7999 ms after the step began.
      r.clock.now += 1; r.idle(); CHECK(r.pro.live() == 0 && r.adapter->is_first_match_making() == kFlagFailure); r.exactly_once(); }
}

void repeated_cycles_and_accounting() {
    Rig r;
    // No adapter lock is ever held across a socket call: game-side calls from inside every
    // syscall would deadlock otherwise.
    std::size_t reentrant = 0;
    r.pro.hook = [&](FakePro::Event) { ++reentrant; (void)r.adapter->update(); (void)players(*r.adapter); (void)r.adapter->matching_flg(); };
    std::vector<int> fds;
    for (int i = 0; i < 40; ++i) {
        r.join_matched({remote(static_cast<std::uint8_t>(2 + i % 3))});
        CHECK(r.adapter->matching_flg() && players(*r.adapter).count == 2);
        fds.push_back(r.pro.last().fd);
        if (i % 4 == 3) { r.pro.hangup(); r.idle(); CHECK(r.adapter->update() == kUpdateConnectionLost); }
        else { cancel_wrapper(*r.adapter); r.idle(); }
        CHECK(r.pro.live() == 0 && !r.owner->view().socket_present);
    }
    r.pro.hook = nullptr;
    const auto s = r.owner->stats();
    CHECK(reentrant > 0 && r.pro.opened() == 40 && r.pro.count(FakePro::Event::close) == 40);
    CHECK(s.joins_started == 40 && s.sessions_opened == 40 && s.confirmed_closes == 40 && s.uncertain_closes == 0);
    CHECK(s.joined_sent == 40 && s.closed_sent == 40 && s.graceful_leaves == 30 && s.protocol_errors == 0);
    CHECK(std::adjacent_find(fds.begin(), fds.end()) == fds.end());
    r.exactly_once();
}

void owner_shutdown() {
    { Rig r; r.join_matched({remote(2)}); r.pro.set(&FakePro::writable, false);
      cancel_wrapper(*r.adapter); enter(*r.adapter); r.steps(2);    // A leaving, B pending.
      CHECK(r.owner->view().pending_generation != 0);
      r.owner->shutdown();
      CHECK(r.phase() == OwnerPhase::shut_down && r.pro.live() == 0 && r.adapter->outstanding() == 0);
      CHECK(slots(*r.adapter, SlotState::taken) == 0 && !r.owner->step());
      r.owner->shutdown(); r.exactly_once();
      enter(*r.adapter); r.steps(3); CHECK(r.pro.opened() == 1 && slots(*r.adapter, SlotState::queued) == 1); }
    { Rig r; r.pro.connect_ready = false; enter(*r.adapter); r.steps(2);   // Connecting: failed.
      r.owner.reset(); CHECK(r.pro.live() == 0 && r.adapter->outstanding() == 0 && r.adapter->is_first_match_making() == kFlagFailure); }
    { Rig r; r.join_matched({remote(2)}); r.owner->shutdown();           // Joined: closed, -10000.
      CHECK(r.pro.live() == 0 && r.adapter->outstanding() == 0 && r.adapter->update() == kUpdateConnectionLost); }
}

// ---------------------------------------------------------------- Stage 4C.3B lobby dry run
// Native lobby datagram (BE32 sequence + one 30-byte native record, no body) for `key`, family,
// kind, addressed to `mac` (unicast alias) or to the broadcast alias.
std::vector<std::uint8_t> native_lobby(std::uint16_t key, std::uint8_t family, std::uint8_t kind, const MacAddress& mac, bool broadcast) {
    std::vector<std::uint8_t> d(4 + 30, 0);
    d[0] = 0x12; d[1] = 0x34; d[2] = 0x56; d[3] = 0x78;
    std::uint8_t* h = d.data() + 4;
    h[0] = family; h[1] = kind; h[2] = static_cast<std::uint8_t>(key >> 8); h[3] = static_cast<std::uint8_t>(key);
    h[6] = 0x92; h[7] = 0x34; h[8] = 0x8a; h[9] = 0xfe;
    NativePeerAlias alias{};
    CHECK((broadcast ? encode_broadcast(kBroadcastMac, alias) : encode_unicast(mac, alias)) == Status::ok);
    std::copy(alias.begin(), alias.end(), h + 10);
    h[26] = 0xe7; h[27] = 0xaa; h[28] = 0xff; h[29] = 0xff;
    return d;
}
// Multi-record variant (Stage 4C.3B.1 review M1): BE32 sequence + one 30-byte record per
// destination alias, in order.
std::vector<std::uint8_t> native_lobby_records(std::uint16_t key, std::uint8_t family, std::uint8_t kind,
                                                const std::vector<NativePeerAlias>& destinations) {
    std::vector<std::uint8_t> d{0x12, 0x34, 0x56, 0x78};
    for (const auto& dest : destinations) {
        std::uint8_t h[30] = {};
        h[0] = family; h[1] = kind; h[2] = static_cast<std::uint8_t>(key >> 8); h[3] = static_cast<std::uint8_t>(key);
        h[6] = 0x92; h[7] = 0x34; h[8] = 0x8a; h[9] = 0xfe;
        std::copy(dest.begin(), dest.end(), h + 10);
        h[26] = 0xe7; h[27] = 0xaa; h[28] = 0xff; h[29] = 0xff;
        d.insert(d.end(), h, h + 30);
    }
    return d;
}
std::vector<std::uint8_t> psp_lobby_poll() {
    std::vector<std::uint8_t> d(24, 0);
    d[0] = 0x12; d[1] = 0x34; d[2] = 0x56; d[3] = 0x78;
    d[4] = 2; d[5] = 0x10; d[6] = 0x60; d[7] = 0x03;
    d[12] = 0x01; d[13] = 0x23;
    d[14] = 0xff; d[15] = 0xff; d[16] = 0xff; d[17] = 0xff; d[18] = 0xff; d[19] = 0xff;
    d[20] = 2; d[22] = 0xff; d[23] = 0xff;
    return d;
}
struct TapRecord { Status status; std::uint16_t key; std::size_t records, native_size, psp_size; bool broadcast; std::vector<std::uint8_t> psp; };
class RecordingTap final : public LobbyTap {
public:
    std::vector<TapRecord> seen;
    void outbound(const LobbyTranslation& t) noexcept override {
        seen.push_back({t.status, t.key, t.records, t.native_size, t.psp_size, t.broadcast,
                        std::vector<std::uint8_t>(t.psp, t.psp + t.psp_size)});
    }
};
struct LobbyRig {
    FakeClock clock; FakeConfig cfg; FakePro pro; Interfaces ifs;
    OutboundLobbyQueue out{8}; InboundLobbyQueue in{8}; RecordingTap tap;
    std::unique_ptr<Adapter> adapter; std::unique_ptr<BackendOwner> owner;
    explicit LobbyRig(LobbyUdpMode mode, bool with_queues = true, OwnerOptions o = {},
                      PdpSocketSyscalls* udp_calls = nullptr) {
        cfg.value.lobby_udp = mode;
        adapter = std::make_unique<Adapter>(cfg, clock); adapter->authenticate_player(); CHECK(adapter->mode() == BackendMode::mhnet);
        OwnerEnvironment e{&pro, &ifs};
        e.lobby_mode = mode;
        e.udp_calls = udp_calls;
        if (with_queues) { e.lobby_outbound = &out; e.lobby_inbound = &in; e.lobby_tap = &tap; }
        CHECK(BackendOwner::create(*adapter, clock, e, o, owner) == Status::ok);
    }
    ~LobbyRig() { owner.reset(); }
    template <typename P> void until(P pred, int max = 64, std::uint64_t tick_ms = 0) {
        for (int i = 0; i < max && !pred(); ++i) { clock.now += tick_ms; owner->step(); }
        CHECK(pred());
    }
    void join(std::vector<PeerConfig> members = {remote(2)}) {
        pro.members = std::move(members); enter(*adapter);
        until([&] { return owner->view().phase == OwnerPhase::joined && adapter->matching_flg(); });
    }
    void idle() { owner->step(); until([&] { return owner->view().phase == OwnerPhase::idle && owner->view().pending_generation == 0; }, 64, 25); }
    OutboundLobbyQueue::Push push(const PeerTicket& t, const std::vector<std::uint8_t>& d) { return out.push(t, d.data(), d.size(), clock.now); }
};

void lobby_dry_run_translation() {
    LobbyRig r(LobbyUdpMode::dry_run);
    CHECK(!r.owner->view().lobby_dry_run && !r.owner->view().udp_data_plane);
    r.join({remote(2), remote(3)});
    const auto v = r.owner->view();
    CHECK(v.lobby_dry_run && !v.udp_data_plane);                          // Dry run: never a PDP data plane.
    PeerTicket t2, bc;
    CHECK(r.adapter->resolve_peer(remote(2).mac, t2) && r.adapter->broadcast_ticket(bc));
    // Supported unicast and broadcast datagrams are translated to the PSP layout (30 -> 20-byte header).
    const auto uni = native_lobby(0x6003, 2, 0x10, remote(2).mac, false);
    const auto all = native_lobby(0x6003, 2, 0x10, kBroadcastMac, true);
    CHECK(r.push(t2, uni) == OutboundLobbyQueue::Push::ok && r.push(bc, all) == OutboundLobbyQueue::Push::ok);
    // Unsupported family (guild card 0x6403), malformed (truncated record), unknown destination in the record.
    CHECK(r.push(t2, native_lobby(0x6403, 1, 0x10, remote(2).mac, false)) == OutboundLobbyQueue::Push::ok);
    CHECK(r.push(t2, std::vector<std::uint8_t>(uni.begin(), uni.begin() + 20)) == OutboundLobbyQueue::Push::ok);
    CHECK(r.push(t2, native_lobby(0x6003, 2, 0x10, kStrangerMac, false)) == OutboundLobbyQueue::Push::ok);
    const auto opened = r.pro.opened();
    r.owner->step(); r.owner->step();
    const auto s = r.owner->stats();
    CHECK(s.lobby_dequeued == 5 && s.lobby_translated == 2 && s.lobby_rejected == 3);
    CHECK(s.lobby_stale_generation == 0 && s.lobby_stale_peer == 0);
    CHECK(r.tap.seen.size() == 5);
    const auto& a = r.tap.seen[0];
    CHECK(a.status == Status::ok && a.key == 0x6003 && a.records == 1 && a.native_size == 34 && a.psp_size == 24 && !a.broadcast);
    const MacAddress mac2 = remote(2).mac;
    CHECK(std::equal(mac2.begin(), mac2.end(), a.psp.begin() + 4 + 10));                      // PSP destination = remote MAC.
    CHECK(a.psp[0] == 0x12 && a.psp[3] == 0x78);                                              // Sequence preserved.
    CHECK(r.tap.seen[1].status == Status::ok && r.tap.seen[1].broadcast);
    CHECK(std::all_of(r.tap.seen[1].psp.begin() + 14, r.tap.seen[1].psp.begin() + 20, [](std::uint8_t b) { return b == 0xff; }));
    for (std::size_t i = 2; i < 5; ++i) CHECK(r.tap.seen[i].status != Status::ok && r.tap.seen[i].psp_size == 0);
    CHECK(r.tap.seen[2].key == 0x6403);
    // Nothing was sent on the PRO connection or opened for it; the session is untouched.
    CHECK(r.pro.opened() == opened && r.owner->view().phase == OwnerPhase::joined && r.adapter->matching_flg());
    CHECK(r.owner->stats().protocol_errors == 0);
    // Departed peer: its queued datagram is stale (re-admission incarnations: native_lobby tests).
    CHECK(r.push(t2, uni) == OutboundLobbyQueue::Push::ok);
    r.pro.push(disconnect_wire(remote(2).ipv4));
    r.owner->step(); r.owner->step();
    CHECK(r.owner->stats().lobby_stale_peer == 1 && r.owner->stats().lobby_translated == 2);
    // Leaving: entries left in the queue are flushed when the session ends, never translated.
    CHECK(r.push(bc, all) == OutboundLobbyQueue::Push::ok);
    const auto translated = r.owner->stats().lobby_translated;
    const auto stale_peer = r.owner->stats().lobby_stale_peer;
    cancel_wrapper(*r.adapter);
    r.idle();
    // Exact (4C.3B.1 L5): the cancel retires the attempt at once, so the entry is popped during
    // the departure grace and fails the ticket check (stale_peer), never translation; the queue
    // then drains by flush. Deterministic under the rig's manual stepping.
    CHECK(r.owner->stats().lobby_translated == translated && r.owner->stats().lobby_stale_peer == stale_peer + 1);
    CHECK(r.out.stats().depth == 0 && r.owner->stats().lobby_dequeued + r.out.stats().flushed == r.out.stats().pushed);
    CHECK(!r.owner->view().lobby_dry_run);
    // Stage 4D.3C: the same MAC returning within one generation (after PRO DISCONNECT) is a new
    // incarnation: the session stays joined, the old ticket stays invalid and the entry queued for
    // it is stale (never translated to the returning peer); a fresh ticket is minted.
    r.join({remote(2), remote(3)});
    PeerTicket r2; CHECK(r.adapter->resolve_peer(remote(2).mac, r2) && r.adapter->broadcast_ticket(bc));
    r.pro.push(disconnect_wire(remote(2).ipv4)); r.owner->step(); r.owner->step();
    CHECK(r.adapter->matching_flg() && !r.adapter->ticket_valid(r2));
    CHECK(r.push(r2, uni) == OutboundLobbyQueue::Push::ok);
    const auto dequeued = r.owner->stats().lobby_dequeued, rejoin_stale = r.owner->stats().lobby_stale_peer;
    r.pro.push(connect_wire(remote(2)));
    PeerTicket fresh{};
    r.until([&] { return r.adapter->resolve_peer(remote(2).mac, fresh) && r.adapter->ticket_valid(fresh); });
    r.owner->step(); r.owner->step();
    CHECK(r.owner->view().phase == OwnerPhase::joined && r.adapter->matching_flg() && r.pro.live() == 1);
    CHECK(!r.adapter->ticket_valid(r2) && r.out.stats().depth == 0);
    CHECK(r.owner->stats().lobby_dequeued == dequeued + 1 && r.owner->stats().lobby_stale_peer == rejoin_stale + 1);
    cancel_wrapper(*r.adapter); r.idle();
    // Next generation: a ticket from the previous one is stale.
    r.join({remote(2)});
    CHECK(r.push(bc, all) == OutboundLobbyQueue::Push::ok);
    const auto stale_before = r.owner->stats().lobby_stale_generation;
    r.owner->step();
    CHECK(r.owner->stats().lobby_stale_generation == stale_before + 1);
    // Owner shutdown flushes the queues.
    CHECK(r.push(bc, all) == OutboundLobbyQueue::Push::ok);
    { std::uint8_t one = 1; CHECK(r.in.push(bc, kLobbyPort, false, &one, 1) == InboundLobbyQueue::Push::ok); }
    r.owner->shutdown();
    CHECK(r.out.stats().depth == 0 && r.in.stats().depth == 0);
}

// Stage 4C.3B.1 (review M1): the dry-run owner applies PdpBridge::submit_lobby's routing
// preflight, so datagrams with an outer/record destination mismatch, conflicting unicast
// destinations or mixed broadcast/unicast records are counted as rejected, never translated.
// The translated counters therefore cannot include packets the bridge would refuse.
void lobby_routing_preflight() {
    LobbyRig r(LobbyUdpMode::dry_run); r.join({remote(2)});
    PeerTicket t2; CHECK(r.adapter->resolve_peer(remote(2).mac, t2));
    PeerTicket bc; CHECK(r.adapter->broadcast_ticket(bc));
    NativePeerAlias a2{}, a3{}, ab{};
    CHECK(encode_unicast(remote(2).mac, a2) == Status::ok);
    CHECK(encode_unicast(remote(3).mac, a3) == Status::ok);
    CHECK(encode_broadcast(kBroadcastMac, ab) == Status::ok);
    const auto uni = native_lobby(0x6003, 2, 0x10, remote(2).mac, false);
    const auto all = native_lobby(0x6003, 2, 0x10, remote(2).mac, true);
    const auto mismatch = native_lobby_records(0x6003, 2, 0x10, {a3});          // Outer t2, record: remote(3).
    const auto conflict = native_lobby_records(0x6003, 2, 0x10, {a2, a3});      // Two different unicast destinations.
    const auto mixed = native_lobby_records(0x6003, 2, 0x10, {ab, a2});         // Broadcast and unicast records.
    CHECK(r.push(t2, uni) == OutboundLobbyQueue::Push::ok);                      // Valid unicast.
    CHECK(r.push(bc, all) == OutboundLobbyQueue::Push::ok);                     // Valid broadcast.
    CHECK(r.push(t2, mismatch) == OutboundLobbyQueue::Push::ok);
    CHECK(r.push(t2, conflict) == OutboundLobbyQueue::Push::ok);
    CHECK(r.push(bc, mixed) == OutboundLobbyQueue::Push::ok);
    r.owner->step();
    const auto s = r.owner->stats();
    CHECK(s.lobby_dequeued == 5 && s.lobby_translated == 2 && s.lobby_rejected == 3);
    CHECK(s.lobby_stale_generation == 0 && s.lobby_stale_peer == 0);
    CHECK(r.tap.seen.size() == 5);
    CHECK(r.tap.seen[0].status == Status::ok && r.tap.seen[1].status == Status::ok);
    CHECK(r.tap.seen[2].status == Status::invalid_endpoint && r.tap.seen[2].psp_size == 0);
    CHECK(r.tap.seen[3].status == Status::invalid_endpoint && r.tap.seen[3].psp_size == 0);
    CHECK(r.tap.seen[4].status == Status::invalid_endpoint && r.tap.seen[4].psp_size == 0);
    // No PRO side effect and the session is untouched by the rejections.
    CHECK(r.pro.opened() == 1 && r.owner->view().phase == OwnerPhase::joined && r.adapter->matching_flg());
    CHECK(r.owner->stats().protocol_errors == 0);
    cancel_wrapper(*r.adapter); r.idle();
}

void lobby_receive_only() {
    ScriptedUdp udp;
    LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp);
    r.join({remote(2)});
    CHECK(r.owner->view().udp_data_plane && r.owner->view().udp_bridge_open);
    CHECK(udp.fd_for(10000) >= 0 && udp.fd_for(20001) >= 0);
    CHECK(r.owner->stats().udp_opens == 1 && r.owner->stats().udp_open_failures == 0);
    CHECK(r.adapter->udp_open() == 1);
    r.until([&] { return r.owner->view().udp_receive_ready; });

    const auto psp = psp_lobby_poll();
    udp.inject(10000, remote(2).ipv4, 10000, psp);
    r.owner->step();
    CHECK(r.owner->stats().lobby_rx_bridge == 1);
    CHECK(r.owner->stats().lobby_rx_enqueued == 1);
    CHECK(r.in.stats().depth == 1);

    NativeReceiveStats receive{};
    std::uint8_t buffer[64]; char sender[16]; unsigned short port{};
    PeerTicket stale{};
    CHECK(r.adapter->resolve_peer(remote(2).mac, stale));
    CHECK(deliver_native_receive(r.in, *r.adapter, buffer, 64, sender, &port, receive) == 34);
    CHECK(port == 10000 && receive.snapshot().delivered == 1);
    CHECK(udp.sent_remote.empty());

    cancel_wrapper(*r.adapter);
    r.until([&] { return r.owner->view().phase == OwnerPhase::idle; }, 640, 25);
    CHECK(r.owner->stats().udp_graceful_closes == 1);
    CHECK(r.owner->stats().udp_forced_closes == 0);
    CHECK(r.owner->stats().udp_uncertain_closes == 0);
    CHECK(r.owner->stats().lobby_in_flushed >= 0);
}

// Real owner -> bridge -> Session/PDP -> codec -> native queue regressions. No sockets.
void reconciled_transport_domains() {
    ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
    auto verify = [](const ReceiveTransportAccounting& a) {
        return a.io.datagrams_received == a.bridge.received + a.barrier_raw &&
            a.bridge.received == a.bridge.transport_accepted + a.bridge.rejected_source + a.bridge.rejected_endpoint + a.bridge.rejected_truncated + a.bridge.rejected_other &&
            a.bridge.transport_accepted == a.staging.received_admitted &&
            a.staging.received_admitted == a.staging.received_consumed + a.staging.received_discarded + a.staging.received &&
            a.staging.received_consumed == a.bridge.gameplay_dropped + a.barrier_staged + a.lobby_consumed &&
            a.lobby_consumed == a.bridge.lobby_translated + a.bridge.lobby_rejected;
    };
    auto p = psp_lobby_poll(); udp.inject(10000, remote(2).ipv4, 10000, p);
    CHECK(r.adapter->udp_open() == 1); r.until([&] { return r.owner->view().udp_receive_ready; });
    CHECK(verify(r.owner->view().receive_accounting));
    udp.inject(10000, remote(2).ipv4, 10000, p);
    udp.inject(10000, kStranger, 10000, p);
    udp.inject(10000, remote(2).ipv4, 10000, TransportBytes{1,2});
    udp.inject(20001, remote(2).ipv4, 20001, p);
    r.owner->step(); CHECK(verify(r.owner->view().receive_accounting));
    const auto active = r.owner->view().receive_accounting;
    CHECK(active.barrier_raw == 1 && active.bridge.lobby_translated == 1 && active.bridge.lobby_rejected == 1);
    CHECK(active.bridge.rejected_source == 1 && active.bridge.gameplay_dropped == 1);
    cancel_wrapper(*r.adapter); r.idle();
    const auto terminal = r.owner->view().receive_accounting;
    CHECK(verify(terminal) && terminal.staging.received == 0 && terminal.io.live == 0);
    CHECK(terminal.native_generation == active.native_generation);
    // An immediate failure in a later resource-start attempt must not inherit the retired
    // generation or its traffic/barrier totals. No UDP endpoint has opened in this attempt.
    r.pro.connect_error = ECONNREFUSED; enter(*r.adapter);
    const auto failed_generation = r.adapter->generation(); r.idle();
    const auto failed = r.owner->view().receive_accounting;
    CHECK(failed_generation != active.native_generation && failed.native_generation == failed_generation);
    CHECK(verify(failed) && failed.io.datagrams_received == 0 && failed.io.live == 0);
    CHECK(failed.barrier_raw == 0 && failed.barrier_staged == 0 && failed.lobby_consumed == 0);
    CHECK(failed.bridge.received == 0 && failed.staging.received_admitted == 0);
    r.pro.connect_error = EINPROGRESS; r.join(); r.owner->step();
    const auto fresh = r.owner->view().receive_accounting;
    CHECK(verify(fresh) && fresh.native_generation != failed_generation && fresh.io.datagrams_received == 0);
    CHECK(udp.sent_remote.empty());
}

void receive_barrier_buffers_and_churn() {
    ScriptedUdp udp; OwnerOptions opts; opts.lobby_rx_per_step = 1;
    LobbyRig r(LobbyUdpMode::receive_only, true, opts, &udp); r.join();
    const auto packet = psp_lobby_poll();
    udp.inject(10000, remote(2).ipv4, 10000, packet); // Buffered while native refs == 0.
    CHECK(r.adapter->udp_open() == 1);
    r.until([&] { return r.owner->view().udp_receive_ready; });
    CHECK(r.owner->stats().barrier_socket_discarded == 1 && r.in.stats().depth == 0);
    CHECK(r.owner->stats().barrier_socket_calls == 3); // Packet + two genuine empty observations.
    for (int i = 0; i < 3; ++i) udp.inject(10000, remote(2).ipv4, 10000, packet);
    int reads = 0;
    udp.after_read = [&](int, PdpSocketRead& result) {
        if (result.call.value >= 0 && ++reads == 3) {
            CHECK(r.adapter->udp_close() == 0); CHECK(r.adapter->udp_open() == 1);
        }
    };
    r.owner->step(); udp.after_read = {};
    CHECK(r.owner->stats().lobby_rx_enqueued == 0 && r.owner->stats().lobby_rx_udp_closed == 1);
    CHECK(!r.owner->view().udp_receive_ready && r.in.stats().depth == 0);
    const auto staged = r.owner->view().receive_accounting;
    CHECK(staged.staging.received == 2 && staged.staging.received_admitted == 3 &&
          staged.staging.received_consumed == 1 && staged.lobby_consumed == 1);
    r.until([&] { return r.owner->view().udp_receive_ready; });
    CHECK(r.owner->stats().barrier_staged_discarded == 2); // Actual leftover PDP records.
    const auto purged = r.owner->view().receive_accounting;
    CHECK(purged.staging.received == 0 && purged.staging.received_consumed == 3 &&
          purged.barrier_staged == 2 && purged.staging.received_consumed == purged.lobby_consumed + purged.barrier_staged);
    // Several unseen transitions do not allow old readiness or kernel bytes to cross.
    CHECK(r.adapter->udp_close() == 0);
    udp.inject(10000, remote(2).ipv4, 10000, packet);
    for (int i = 0; i < 3; ++i) {
        CHECK(r.adapter->udp_open() == 1); CHECK(r.adapter->udp_close() == 0);
    }
    CHECK(r.adapter->udp_open() == 1);
    r.until([&] { return r.owner->view().udp_receive_ready; });
    CHECK(r.owner->stats().barrier_socket_discarded == 2);
    udp.inject(10000, remote(2).ipv4, 10000, packet); r.owner->step();
    CHECK(r.owner->stats().lobby_rx_enqueued == 1 && r.in.stats().depth == 1);
    CHECK(r.adapter->udp_open() == 2); CHECK(r.adapter->udp_close() == 1);
    CHECK(r.owner->view().udp_receive_ready && r.in.stats().depth == 1);
    CHECK(udp.sent_remote.empty());
    cancel_wrapper(*r.adapter); r.idle();
}

void receive_barrier_ack_and_limits() {
    // Race at the final EAGAIN: the old proof must not acknowledge the newer request.
    {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
        CHECK(r.adapter->udp_open() == 1);
        bool changed = false;
        udp.after_read = [&](int fd, PdpSocketRead& result) {
            if (!changed && fd == udp.fd_for(20001) && result.call.value == -1) {
                changed = true; CHECK(r.adapter->udp_close() == 0); CHECK(r.adapter->udp_open() == 1);
            }
        };
        r.owner->step(); CHECK(changed && !r.owner->view().udp_receive_ready);
        CHECK(r.owner->stats().barrier_activated == 0);
        udp.after_read = {}; r.until([&] { return r.owner->view().udp_receive_ready; });
        CHECK(r.owner->stats().barrier_attempts == 1 && r.owner->stats().barrier_restarts == 1);
        CHECK(r.owner->stats().barrier_socket_calls == 4);
    }
    // Continuous datagrams and request churn cannot extend the work budget.
    {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
        CHECK(r.adapter->udp_open() == 1); udp.flood = true;
        for (int i = 0; i < 16; ++i) {
            const auto before = udp.receive_calls.size(); r.owner->step();
            CHECK(udp.receive_calls.size() - before == 16);
            CHECK(!r.owner->view().udp_receive_ready);
            if (i != 15) { CHECK(r.adapter->udp_close() == 0); CHECK(r.adapter->udp_open() == 1); }
        }
        CHECK(r.owner->stats().barrier_socket_calls == 256);
        CHECK(r.owner->stats().barrier_socket_discarded == 256);
        CHECK(r.owner->stats().barrier_failures == 1 && r.owner->stats().barrier_attempts == 1);
        CHECK(r.pro.live() == 0 && r.owner->view().phase == OwnerPhase::idle && udp.closed.size() == 2);
        CHECK(udp.sent_remote.empty());
    }
    // EINTR never proves emptiness; deadline does not reset on a newer epoch.
    {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
        CHECK(r.adapter->udp_open() == 1); udp.recv_error = EINTR; r.owner->step();
        CHECK(!r.owner->view().udp_receive_ready && r.owner->stats().barrier_socket_calls == 16);
        r.clock.now += 999; CHECK(r.adapter->udp_close() == 0); CHECK(r.adapter->udp_open() == 1);
        r.owner->step(); CHECK(r.owner->stats().barrier_attempts == 1);
        r.clock.now += 1; r.owner->step();
        CHECK(r.owner->stats().barrier_failures == 1 && r.pro.live() == 0);
    }
    // Check deadline again AFTER syscall execution, before acknowledging a successful proof.
    {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
        CHECK(r.adapter->udp_open() == 1);
        udp.after_read = [&](int, PdpSocketRead&) { r.clock.now += 1000; };
        r.owner->step(); CHECK(r.owner->stats().barrier_failures == 1);
        CHECK(r.owner->stats().barrier_activated == 0 && r.pro.live() == 0);
    }
}

void receive_barrier_control_and_shutdown() {
    // Heartbeats and cancellation progress while raw receive continually fails to empty.
    ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
    r.clock.now += 2001; CHECK(r.adapter->udp_open() == 1); udp.flood = true;
    r.owner->step(); r.owner->step();
    CHECK(r.pro.last().pings >= 1 && !r.owner->view().udp_receive_ready);
    cancel_wrapper(*r.adapter); r.owner->step();
    const auto calls = udp.receive_calls.size();
    r.clock.now += 500; r.owner->step(); r.idle();
    CHECK(udp.receive_calls.size() == calls && r.pro.live() == 0);
    CHECK(r.owner->stats().udp_graceful_closes == 1 && udp.sent_remote.empty());
    // Permanent stop also progresses immediately, without completing the barrier.
    ScriptedUdp more; LobbyRig next(LobbyUdpMode::receive_only, true, {}, &more); next.join();
    CHECK(next.adapter->udp_open() == 1); more.flood = true; next.owner->step();
    next.owner->shutdown(); CHECK(next.pro.live() == 0 && more.closed.size() == 2);
    CHECK(next.owner->view().phase == OwnerPhase::shut_down && more.sent_remote.empty());
}

void receive_barrier_errors_and_retirement() {
    // A hard receive error cannot act as an empty observation; cleanup remains sticky if close is uncertain.
    for (bool uncertain : {false, true}) {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
        CHECK(r.adapter->udp_open() == 1); udp.recv_error = EIO; if (uncertain) udp.close_error = EIO;
        r.owner->step(); r.owner->step();
        CHECK(r.owner->stats().barrier_failures == 1 && r.owner->stats().barrier_activated == 0);
        CHECK(!r.owner->view().udp_receive_ready && udp.closed.size() == 2 && r.pro.live() == 0);
        CHECK(r.owner->view().phase == (uncertain ? OwnerPhase::blocked : OwnerPhase::idle));
        CHECK(udp.sent_remote.empty());
    }
    ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
    CHECK(r.adapter->udp_open() == 1); r.until([&] { return r.owner->view().udp_receive_ready; });
    const auto p = psp_lobby_poll(); udp.inject(10000, remote(2).ipv4, 10000, p); r.owner->step();
    CHECK(r.in.stats().depth == 1);
    ReceiveContext prior; CHECK(r.adapter->receive_request(prior));
    ProBytes removed{3}; const auto ip = remote(2).ipv4; removed.insert(removed.end(), ip.begin(), ip.end());
    r.pro.push(removed); r.owner->step();
    CHECK(r.in.stats().depth == 0 && !r.adapter->receive_ready(prior));
    // Stage 4D.3C: the returning MAC is re-admitted with a fresh ticket; the receive context and
    // datagram from its previous incarnation stay invalid and nothing is sent on its behalf.
    r.pro.push(connect_wire(remote(2))); r.owner->step(); r.owner->step();
    CHECK(r.pro.live() == 1 && r.owner->view().phase == OwnerPhase::joined && r.adapter->matching_flg());
    CHECK(!r.adapter->receive_ready(prior) && r.in.stats().depth == 0 && udp.sent_remote.empty());
}

void receive_barrier_server_loss_and_generation() {
    // Server loss while activation is pending still settles the actual Session and sockets.
    {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
        CHECK(r.adapter->udp_open() == 1); udp.flood = true; r.owner->step();
        r.pro.hangup(); r.owner->step(); r.owner->step();
        CHECK(r.pro.live() == 0 && udp.closed.size() == 2 && !r.adapter->matching_flg());
        CHECK(!r.owner->view().udp_receive_ready && udp.sent_remote.empty());
    }
    // Retained native references do not carry receive readiness into a new Session generation.
    ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
    CHECK(r.adapter->udp_open() == 1); r.until([&] { return r.owner->view().udp_receive_ready; });
    ReceiveContext old; CHECK(r.adapter->receive_request(old));
    const auto p = psp_lobby_poll(); udp.inject(10000, remote(2).ipv4, 10000, p); r.owner->step();
    CHECK(r.in.stats().depth == 1);
    cancel_wrapper(*r.adapter); r.idle(); CHECK(r.in.stats().depth == 0 && udp.closed.size() == 2);
    r.join(); r.until([&] { return r.owner->view().udp_receive_ready; });
    ReceiveContext fresh; CHECK(r.adapter->receive_request(fresh));
    CHECK(fresh.token.generation != old.token.generation && fresh.token.epoch == old.token.epoch);
    CHECK(!r.adapter->acknowledge_receive(old));
    udp.inject(10000, remote(2).ipv4, 10000, p); r.owner->step();
    CHECK(r.in.stats().depth == 1 && r.owner->stats().lobby_rx_enqueued == 2);
    CHECK(udp.sent_remote.empty());
    cancel_wrapper(*r.adapter); r.idle(); CHECK(udp.closed.size() == 4 && r.adapter->outstanding() == 0);
}

void receive_post_activation_transport_failure() {
    for (std::uint16_t port : {std::uint16_t{10000}, std::uint16_t{20001}}) {
        for (bool uncertain : {false, true}) {
            ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
            CHECK(r.adapter->udp_open() == 1);
            r.until([&] { return r.owner->view().udp_receive_ready; });
            ReceiveContext active; CHECK(r.adapter->receive_request(active));
            const auto packet = psp_lobby_poll(); udp.inject(10000, remote(2).ipv4, 10000, packet); r.owner->step();
            CHECK(r.in.stats().depth == 1 && r.owner->stats().lobby_rx_enqueued == 1);
            // Ordinary empty/would-block and interrupted polls are healthy, not terminal.
            for (int error : {EAGAIN, EWOULDBLOCK, EINTR}) {
                udp.recv_error = error; udp.recv_error_port = port; r.owner->step();
                CHECK(r.owner->view().udp_receive_ready && r.adapter->matching_flg() && r.pro.live() == 1);
                CHECK(r.in.stats().depth == 1 && r.owner->stats().lobby_rx_rejected == 0);
            }
            const int failed_fd = udp.fd_for(port);
            bool revoked_before_cleanup = false, udp_before_tcp = false, failed_boundary_checked = false;
            std::mutex receive_mutex; std::condition_variable receive_cv;
            bool receive_start = false, receive_done = false; std::atomic<bool> receive_timeout{false};
            int copied = -1; unsigned short received_port = 77;
            std::uint8_t received_bytes[40]; std::memset(received_bytes, 0xA5, sizeof received_bytes);
            char received_sender[16]; std::memset(received_sender, 0xA5, sizeof received_sender);
            std::thread native_receiver([&] {
                std::unique_lock<std::mutex> lock(receive_mutex);
                if (!receive_cv.wait_for(lock, std::chrono::seconds(2), [&] { return receive_start; })) {
                    receive_timeout = true; return;
                }
                lock.unlock();
                NativeReceiveStats stats;
                copied = deliver_native_receive(r.in, *r.adapter, received_bytes, 40, received_sender, &received_port, stats);
                lock.lock(); receive_done = true; receive_cv.notify_one();
            });
            udp.on_close = [&](int fd) {
                // EVERY descriptor, including the FAILED one, must observe revocation before
                // physical cleanup. No Adapter/queue lock is held by this scripted boundary.
                CHECK(!r.adapter->receive_ready(active) && r.in.stats().depth == 0);
                NativeReceiveStats stats; std::uint8_t out[40]{}; char sender[16]{}; unsigned short source_port = 77;
                CHECK(deliver_native_receive(r.in, *r.adapter, out, 40, sender, &source_port, stats) == 0);
                CHECK(source_port == 77); revoked_before_cleanup = true;
                if (fd == failed_fd) {
                    CHECK(!failed_boundary_checked); failed_boundary_checked = true;
                    std::unique_lock<std::mutex> lock(receive_mutex);
                    receive_start = true; receive_cv.notify_one();
                    CHECK(receive_cv.wait_for(lock, std::chrono::seconds(2), [&] { return receive_done; }));
                }
            };
            r.pro.hook = [&](FakePro::Event e) {
                if (e == FakePro::Event::close) {
                    CHECK(udp.closed.size() == 2 && udp.closed[0] != udp.closed[1]); udp_before_tcp = true;
                }
            };
            udp.recv_error = EIO; if (uncertain) udp.close_error = EIO;
            const auto before = r.owner->stats(); const auto reads_before_failure = udp.receive_calls.size(); r.owner->step();
            native_receiver.join();
            CHECK(failed_boundary_checked && !receive_timeout.load() && copied == 0);
            CHECK(received_port == 77 && std::all_of(std::begin(received_bytes), std::end(received_bytes), [](std::uint8_t v) { return v == 0xA5; }));
            CHECK(std::all_of(std::begin(received_sender), std::end(received_sender), [](char v) { return static_cast<unsigned char>(v) == 0xA5; }));
            CHECK(udp.receive_calls.size() - reads_before_failure == (port == 10000 ? 1U : 2U));
            CHECK(revoked_before_cleanup && udp_before_tcp && !r.owner->view().udp_receive_ready);
            CHECK(!r.adapter->receive_ready(active) && !r.adapter->matching_flg() && r.adapter->match_online());
            CHECK(r.adapter->update() == kUpdateConnectionLost && r.adapter->update() == kUpdateConnectionLost);
            CHECK(r.in.stats().depth == 0 && r.owner->stats().lobby_in_flushed == before.lobby_in_flushed + 1);
            CHECK(r.pro.live() == 0 && udp.closed.size() == 2 && udp.fd_for(10000) < 0 && udp.fd_for(20001) < 0);
            CHECK(r.owner->view().phase == (uncertain ? OwnerPhase::blocked : OwnerPhase::idle));
            CHECK(r.owner->stats().closed_sent == (uncertain ? 0U : 1U));
            CHECK(r.owner->stats().lost_sent == (uncertain ? 1U : 0U));
            CHECK(r.adapter->outstanding() == (uncertain ? 1U : 0U));
            const auto terminal = r.owner->stats(); const auto reads = udp.receive_calls.size();
            for (int i = 0; i < 4; ++i) r.owner->step();
            const auto after = r.owner->stats();
            CHECK(after.lobby_rx_bridge == before.lobby_rx_bridge && after.lobby_rx_rejected == before.lobby_rx_rejected);
            CHECK(after.closed_sent == terminal.closed_sent && after.lost_sent == terminal.lost_sent);
            CHECK(udp.receive_calls.size() == reads && udp.closed.size() == 2 && r.pro.count(FakePro::Event::close) == 1);
            CHECK(after.lobby_rx_bridge == after.lobby_rx_enqueued + after.lobby_rx_no_peer +
                  after.lobby_rx_udp_closed + after.lobby_rx_queue_full + after.lobby_rx_rejected + after.lobby_rx_card);
            if (uncertain) {
                udp.close_error = 0; enter(*r.adapter);
                for (int i = 0; i < 4; ++i) r.owner->step();
                CHECK(r.pro.opened() == 1 && r.owner->view().phase == OwnerPhase::blocked && udp.closed.size() == 2);
            }
            CHECK(udp.sent_remote.empty());
            udp.on_close = {}; r.pro.hook = {}; // Borrowed fixture callbacks must not outlive locals.
        }
    }
}

void receive_barrier_endpoint_boundaries() {
    // An empty lobby descriptor must not donate its unused budget to a busy gameplay descriptor.
    {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
        CHECK(r.adapter->udp_open() == 1); udp.flood = true;
        const int lobby = udp.fd_for(10000), game = udp.fd_for(20001);
        udp.after_read = [&](int fd, PdpSocketRead& result) { if (fd == lobby) result.call = {-1, EAGAIN}; };
        r.owner->step();
        CHECK(std::count(udp.receive_calls.begin(), udp.receive_calls.end(), lobby) == 1);
        CHECK(std::count(udp.receive_calls.begin(), udp.receive_calls.end(), game) == 8);
        r.owner->step();
        CHECK(std::count(udp.receive_calls.begin(), udp.receive_calls.end(), lobby) == 1);
        CHECK(std::count(udp.receive_calls.begin(), udp.receive_calls.end(), game) == 16);
        CHECK(!r.owner->view().udp_receive_ready);
        udp.flood = false; udp.after_read = {}; r.until([&] { return r.owner->view().udp_receive_ready; });
    }
    // Invalidation BETWEEN endpoint observations, with another packet queued after the first proof.
    {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
        CHECK(r.adapter->udp_open() == 1); const int lobby = udp.fd_for(10000); bool changed = false;
        const auto packet = psp_lobby_poll();
        udp.after_read = [&](int fd, PdpSocketRead& result) {
            if (!changed && fd == lobby && result.call.value == -1) {
                changed = true; CHECK(r.adapter->udp_close() == 0); CHECK(r.adapter->udp_open() == 1);
                udp.inject(10000, remote(2).ipv4, 10000, packet);
            }
        };
        r.owner->step(); CHECK(changed && !r.owner->view().udp_receive_ready && r.owner->stats().barrier_activated == 0);
        CHECK(udp.receive_calls.size() == 2);
        udp.after_read = {}; r.until([&] { return r.owner->view().udp_receive_ready; });
        CHECK(r.owner->stats().barrier_socket_calls == 5 && r.owner->stats().barrier_socket_discarded == 1);
        CHECK(r.owner->stats().lobby_rx_enqueued == 0);
    }
    // Both descriptors finally report empty, but the second EAGAIN uses call EXACTLY 256.
    {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp); r.join();
        CHECK(r.adapter->udp_open() == 1); udp.flood = true;
        udp.after_read = [&](int, PdpSocketRead& result) {
            const auto calls = udp.receive_calls.size();
            if (calls == 248 || calls == 256) result.call = {-1, EAGAIN};
        };
        for (int i = 0; i < 16; ++i) r.owner->step();
        CHECK(udp.receive_calls.size() == 256 && r.owner->stats().barrier_socket_calls == 256);
        CHECK(r.owner->stats().barrier_socket_discarded == 254);
        CHECK(r.owner->stats().barrier_activated == 0 && r.owner->stats().barrier_failures == 1);
        CHECK(!r.owner->view().udp_receive_ready && r.pro.live() == 0 && udp.closed.size() == 2);
        CHECK(udp.sent_remote.empty());
    }
}

void lobby_receive_only_bind_failure() {
    ScriptedUdp udp; udp.bind_error_after = 1;
    LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp);
    enter(*r.adapter);
    r.until([&] { return r.owner->stats().udp_open_failures >= 1 ||
                       r.adapter->is_first_match_making() == kFlagFailure; });
    CHECK(r.owner->stats().udp_open_failures == 1);
    CHECK(r.owner->stats().udp_opens == 0);
    CHECK(r.adapter->is_first_match_making() == kFlagFailure);
    CHECK(!r.owner->view().udp_bridge_open);
    CHECK(udp.sent_remote.empty());
}

void lobby_receive_only_uncertain_close() {
    ScriptedUdp udp; udp.close_error = EIO;
    LobbyRig r(LobbyUdpMode::receive_only, true, {}, &udp);
    r.join({remote(2)});
    cancel_wrapper(*r.adapter);
    for (int i = 0; i < 640 && r.owner->view().phase != OwnerPhase::blocked; ++i) {
        r.clock.now += 25;
        r.owner->step();
    }
    CHECK(r.owner->stats().udp_uncertain_closes >= 1);
    CHECK(r.owner->stats().lost_sent == 1);
    CHECK(r.owner->stats().closed_sent == 0);
    CHECK(r.owner->view().uncertain_generation != 0);
    enter(*r.adapter);
    r.owner->step(); r.owner->step(); r.owner->step();
    CHECK(r.pro.opened() == 1);
    udp.close_error = 0;
    CHECK(r.owner->view().phase == OwnerPhase::blocked);
}

void quest_maintenance_roles() {
    // Native host sends 6001 / receives 6002; native member reverses those roles.
    for (const auto outgoing : {0x6001, 0x6002}) {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::bidirectional, true, {}, &udp);
        const auto other = remote(2);
        r.join({other}); r.adapter->udp_open();
        r.until([&] { return r.owner->view().udp_receive_ready; });
        auto packet = native_lobby(static_cast<std::uint16_t>(outgoing), 2, 0x10, remote(2).mac, false);
        packet[12] = packet[13] = 0; packet[30] = 2;
        CHECK(r.adapter->admit_outbound(remote(2).mac, packet.data(), packet.size(), r.clock.now) == OutboundAdmission::ok);
        r.until([&] { return udp.sent_remote.size() == 1; });
        CHECK(udp.sent_remote[0].ipv4 == remote(2).ipv4 && udp.sent_remote[0].port == 10000);
        auto expected = packet;
        expected.erase(expected.begin() + 14, expected.begin() + 30);
        expected.insert(expected.begin() + 14, other.mac.begin(), other.mac.end());
        CHECK(udp.sent_bytes[0] == expected);

        auto incoming = psp_lobby_poll(); incoming[7] = outgoing == 0x6001 ? 2 : 1;
        std::copy(r.cfg.value.mac.begin(), r.cfg.value.mac.end(), incoming.begin() + 14);
        udp.inject(10000, remote(2).ipv4, 10000, incoming);
        r.until([&] { return r.in.stats().depth == 1; });
        char data[128], sender[16]; unsigned short port{}; NativeReceiveStats rx;
        CHECK(deliver_native_receive(r.in, *r.adapter, data, 128, sender, &port, rx) == 34 && port == 10000);
        NativePeerAlias alias{}; CHECK(encode_unicast(r.cfg.value.mac, alias) == Status::ok);
        auto expected_in = incoming;
        expected_in.erase(expected_in.begin() + 14, expected_in.begin() + 20);
        expected_in.insert(expected_in.begin() + 14, alias.begin(), alias.end());
        CHECK(std::equal(expected_in.begin(), expected_in.end(), reinterpret_cast<const std::uint8_t*>(data)));

        // A translated record is not evidence of policy admission or socket delivery.
        const auto blocked = native_lobby(0x6205, 2, 0x10, remote(2).mac, false);
        CHECK(r.adapter->admit_outbound(remote(2).mac, blocked.data(), blocked.size(), r.clock.now) == OutboundAdmission::ok);
        r.owner->step();
        const auto stats = r.owner->stats();
        CHECK(stats.lobby_translated == 2 && stats.lobby_rejected == 0);
        CHECK(stats.lobby_eligibility_suppressed == 1 && stats.lobby_submitted == 1);
        const auto accounting = r.owner->view().receive_accounting;
        CHECK(accounting.io.send_success == 1 && udp.sent_remote.size() == 1);
        CHECK(accounting.bridge.lobby_translated == 1 && r.in.stats().depth == 0);
    }
}
void lobby_bidirectional() {
    ScriptedUdp udp; LobbyRig r(LobbyUdpMode::bidirectional, true, {}, &udp); r.join({remote(2), remote(3)});
    r.adapter->udp_open(); r.until([&] { return r.owner->view().udp_receive_ready; });
    const auto packet = native_lobby(0x6003, 2, 0x10, kBroadcastMac, true);
    CHECK(r.adapter->admit_outbound(kBroadcastMac, packet.data(), packet.size(), r.clock.now)==OutboundAdmission::ok);
    r.until([&] { return udp.sent_remote.size()==2; });
    CHECK(udp.sent_remote[0].ipv4==remote(2).ipv4 && udp.sent_remote[1].ipv4==remote(3).ipv4);
    CHECK(udp.sent_remote[0].port==10000 && udp.sent_bytes[0].size()==24 && udp.sent_bytes[0]==udp.sent_bytes[1]);
    CHECK(udp.sent_bytes[0][0]==packet[0] && udp.sent_bytes[0][1]==packet[1]);
    // Accepted receive path stays active in the same bidirectional session.
    udp.inject(10000, remote(2).ipv4, 10000, psp_lobby_poll());
    r.until([&] { return r.in.stats().depth==1; });
    char data[128], sender[16]; unsigned short port{}; NativeReceiveStats rx;
    CHECK(deliver_native_receive(r.in,*r.adapter,data,128,sender,&port,rx)==34 && port==10000);
    // Codec-supported departure is translated, explicitly suppressed by policy.
    const auto departure = native_lobby(0x6205, 2, 0x10, kBroadcastMac, true);
    CHECK(r.adapter->admit_outbound(kBroadcastMac,departure.data(),departure.size(),r.clock.now)==OutboundAdmission::ok);
    r.owner->step(); CHECK(r.owner->stats().lobby_eligibility_suppressed==1 && udp.sent_remote.size()==2);
    // Revocation under the send seam has no Adapter/queue lock held. Committed A
    // completes, remaining B is refused, and a new UDP epoch cannot revive it.
    udp.on_send=[&] { r.adapter->udp_close(); };
    CHECK(r.adapter->admit_outbound(kBroadcastMac,packet.data(),packet.size(),r.clock.now)==OutboundAdmission::ok);
    r.until([&] { return udp.sent_remote.size()==3; });
    udp.on_send=nullptr; r.owner->step();
    CHECK(udp.sent_remote.size()==3);
    auto view=r.owner->view(); CHECK(view.receive_accounting.bridge.pending==0);
    CHECK(view.receive_accounting.io.send_attempts==3 && view.receive_accounting.io.send_success==3);
    CHECK(view.receive_accounting.bridge.native_destinations==4);
    CHECK(view.receive_accounting.bridge.sends_completed+view.receive_accounting.bridge.sends_finalized==4);
    r.adapter->udp_open(); r.until([&] { return r.owner->view().udp_receive_ready; }); r.owner->step(); CHECK(udp.sent_remote.size()==3);
    cancel_wrapper(*r.adapter); r.idle();
    CHECK(r.adapter->outstanding()==0 && r.owner->stats().udp_graceful_closes==1 && r.pro.live()==0);
    CHECK(r.out.stats().pushed==r.out.stats().popped+r.out.stats().flushed+r.out.stats().depth);
}
// Stage 4D.3E.2C: owner wiring of the Guild Card relay (native -> PSP, first three steps, sendUDPALL).
std::vector<std::uint8_t> card_record(bool psp, std::uint32_t type, const MacAddress& dest, const std::vector<std::uint8_t>& payload) {
    std::vector<std::uint8_t> id;
    if (psp) id.assign(dest.begin(), dest.end());
    else { NativePeerAlias a{}; CHECK(encode_unicast(dest, a) == Status::ok); id.assign(a.begin(), a.end()); }
    std::vector<std::uint8_t> x{static_cast<std::uint8_t>(type), 0, 0, 0};
    x.insert(x.end(), id.begin(), id.end()); if (psp) x.insert(x.end(), {0, 0}); x.insert(x.end(), payload.begin(), payload.end());
    std::vector<std::uint8_t> body(20, 0); body[1] = 18; body[2] = 'K'; body[4] = 'L';
    body.push_back(static_cast<std::uint8_t>(x.size() >> 8)); body.push_back(static_cast<std::uint8_t>(x.size()));
    body.insert(body.end(), x.begin(), x.end());
    std::vector<std::uint8_t> out{0x01, 0x02, 0xa0, 0xb0, 1, 0x10, 0x64, 0x04,
        static_cast<std::uint8_t>(body.size() >> 8), static_cast<std::uint8_t>(body.size()), 0x12, 0x34, 0, 0};
    out.insert(out.end(), id.begin(), id.end()); out.insert(out.end(), {0, 0x5a, 0xff, 0xff});
    out.insert(out.end(), body.begin(), body.end());
    return out;
}
std::uint32_t tail_index(const std::vector<std::uint8_t>& d, std::size_t at) {
    return static_cast<std::uint32_t>(d[at] | (d[at + 1] << 8U) | (d[at + 2] << 16U)) | (static_cast<std::uint32_t>(d[at + 3]) << 24U);
}
void lobby_guild_card() {
    ScriptedUdp udp; LobbyRig r(LobbyUdpMode::bidirectional, true, {}, &udp); r.join({remote(2)});
    r.adapter->udp_open(); r.until([&] { return r.owner->view().udp_receive_ready; });
    std::vector<std::uint8_t> card(kNativeCardBytes);                  // Synthetic native card.
    for (std::size_t i = 0; i < card.size(); ++i) card[i] = static_cast<std::uint8_t>(i * 7 + 1);
    std::fill(card.begin() + 0x14C, card.begin() + 0x14C + 31 * 8, 0);  // Representable monsters.
    const auto chunk = [&](unsigned index) {
        std::vector<std::uint8_t> p(kNativeCardChunkPayload, 0);
        p[0] = 0x5a;
        const std::size_t len = index == 5 ? kNativeCardLastChunk : kNativeCardChunk;
        std::copy_n(card.begin() + static_cast<long>(index * kNativeCardChunk), len, p.begin() + 8);
        p[8 + kNativeCardChunk] = 7; p[12 + kNativeCardChunk] = static_cast<std::uint8_t>(index);
        return card_record(false, 0, remote(2).mac, p);
    };
    const auto send = [&](unsigned index) {
        const auto d = chunk(index);
        // The original game sends hall records through sendUDPALL (section 32); the header names the recipient.
        CHECK(r.adapter->admit_outbound(kBroadcastMac, d.data(), d.size(), r.clock.now) == OutboundAdmission::ok);
    };
    char data[1024], sender[16]; unsigned short port{}; NativeReceiveStats rx;
    const auto deliver = [&](std::uint32_t index) {
        r.until([&] { return r.in.stats().depth == 1; });
        CHECK(deliver_native_receive(r.in, *r.adapter, data, 1024, sender, &port, rx) == 88 && port == 10000);
        const std::vector<std::uint8_t> got(data, data + 88);
        CHECK(tail_index(got, 4 + 52) == 1 && tail_index(got, 4 + 72) == 2 && tail_index(got, 84) == index);
    };
    send(0); r.until([&] { return udp.sent_remote.size() == 1; });
    CHECK(udp.sent_bytes[0].size() == 810 && tail_index(udp.sent_bytes[0], 46) == 0 && tail_index(udp.sent_bytes[0], 806) == 0);
    std::vector<std::uint8_t> ack(12, 0); ack[0] = 2; ack[4] = 7;     // PSP intermediate ack 0, result 2.
    udp.inject(10000, remote(2).ipv4, 10000, card_record(true, 1, r.cfg.value.mac, ack));
    deliver(0);                                                      // Forwarded real ack.
    send(1); deliver(1);                                             // The one relay ack.
    CHECK(udp.sent_remote.size() == 1);
    send(2); r.until([&] { return udp.sent_remote.size() == 2; });
    CHECK(udp.sent_bytes[1].size() == 810 && tail_index(udp.sent_bytes[1], 806) == 1);
    auto s = r.owner->stats();
    CHECK(s.card_tx == 2 && s.card_rx == 2 && s.lobby_rx_card == 1 && s.guild_card.relay_acks == 1 && s.guild_card.chunks_in == 3);
    CHECK(s.lobby_rx_bridge == s.lobby_rx_enqueued + s.lobby_rx_no_peer + s.lobby_rx_udp_closed + s.lobby_rx_queue_full + s.lobby_rx_rejected + s.lobby_rx_card);
    cancel_wrapper(*r.adapter); r.idle();                            // Session cleanup drops the transfer.
    s = r.owner->stats(); CHECK(s.guild_card.resets >= 1 && r.adapter->outstanding() == 0);
}
void lobby_bidirectional_failures() {
    for (int error : {EAGAIN,EINTR,EHOSTUNREACH,EBADF}) {
        ScriptedUdp udp; LobbyRig r(LobbyUdpMode::bidirectional,true,{},&udp); r.join();
        r.adapter->udp_open(); r.until([&] { return r.owner->view().udp_receive_ready; });
        const auto p=native_lobby(0x6004,2,0x10,remote(2).mac,false); udp.send_error=error;
        CHECK(r.adapter->admit_outbound(remote(2).mac,p.data(),p.size(),r.clock.now)==OutboundAdmission::ok);
        r.until([&] { return !udp.sent_remote.empty(); });
        for(int n=0;n<3;++n) r.owner->step(); CHECK(udp.sent_remote.size()==1);
        if(error==EBADF) {
            r.until([&] { return r.owner->view().phase==OwnerPhase::idle; });
            CHECK(!r.owner->view().udp_receive_ready && r.owner->stats().udp_forced_closes==1 && r.adapter->outstanding()==0);
        } else { cancel_wrapper(*r.adapter); r.idle(); }
    }
    // Uncertain closure following a terminal send never permits another backend generation.
    ScriptedUdp udp; LobbyRig r(LobbyUdpMode::bidirectional,true,{},&udp); r.join();
    r.adapter->udp_open(); r.until([&] { return r.owner->view().udp_receive_ready; });
    udp.send_error=EBADF; udp.close_error=EINTR;
    const auto p=native_lobby(0x6003,2,0x10,kBroadcastMac,true);
    CHECK(r.adapter->admit_outbound(kBroadcastMac,p.data(),p.size(),r.clock.now)==OutboundAdmission::ok);
    r.until([&] { return r.owner->view().phase==OwnerPhase::blocked; });
    CHECK(r.owner->stats().lost_sent==1 && r.adapter->outstanding()==1 && !r.owner->view().udp_receive_ready);
    enter(*r.adapter); r.owner->step(); CHECK(r.pro.opened()==1 && udp.sent_remote.size()==1);
}

void lobby_disabled_preserves_4c2() {
    // Configuration without the field (disabled): no dry run even with queues wired; anything
    // queued is flushed, never translated; the join behaves as in 4C.2.
    for (auto mode : {LobbyUdpMode::disabled}) {
        LobbyRig r(mode);
        r.join({remote(2)});
        CHECK(!r.owner->view().lobby_dry_run && !r.owner->view().udp_data_plane);
        PeerTicket bc; CHECK(r.adapter->broadcast_ticket(bc));
        CHECK(r.push(bc, native_lobby(0x6003, 2, 0x10, kBroadcastMac, true)) == OutboundLobbyQueue::Push::ok);
        r.owner->step();
        const auto s = r.owner->stats();
        CHECK(s.lobby_dequeued == 0 && s.lobby_translated == 0 && s.lobby_flushed == 1 && r.tap.seen.empty());
        CHECK(r.adapter->is_first_match_making() == kFlagSuccess && s.joined_sent == 1);
        cancel_wrapper(*r.adapter); r.idle();
        CHECK(r.owner->stats().graceful_leaves == 1 && r.pro.live() == 0);
    }
    // dry_run requested but no queue wired (the native layer could not create one): no dry run.
    LobbyRig r(LobbyUdpMode::dry_run, false);
    r.join({remote(2)});
    CHECK(!r.owner->view().lobby_dry_run && r.owner->stats().lobby_dequeued == 0);
    // Option bounds.
    FakeClock clock; FakeConfig cfg; Adapter a(cfg, clock); a.authenticate_player();
    std::unique_ptr<BackendOwner> o;
    for (std::size_t bad : {std::size_t{0}, std::size_t{65}}) { OwnerOptions x; x.lobby_per_step = bad; CHECK(BackendOwner::create(a, clock, {}, x, o) == Status::invalid_argument && !o); }
}

void lobby_per_step_bound() {
    OwnerOptions o; o.lobby_per_step = 2;
    LobbyRig r(LobbyUdpMode::dry_run, true, o);
    r.join({remote(2)});
    PeerTicket bc; CHECK(r.adapter->broadcast_ticket(bc));
    const auto all = native_lobby(0x6003, 2, 0x10, kBroadcastMac, true);
    for (int i = 0; i < 5; ++i) CHECK(r.push(bc, all) == OutboundLobbyQueue::Push::ok);
    r.owner->step();
    CHECK(r.owner->stats().lobby_dequeued == 2 && r.out.stats().depth == 3);
    r.owner->step(); r.owner->step();
    CHECK(r.owner->stats().lobby_translated == 5 && r.out.stats().depth == 0);
}

// ---------------------------------------------------------------- threaded
class SteadyClock final : public Clock {
public:
    std::uint64_t now_ms() noexcept override {
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }
};
template <typename P> bool wait_for(P pred, int ms = 5000) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < end) { if (pred()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    return pred();
}

void thread_lifecycle() {
    SteadyClock clock; FakeConfig cfg; FakePro pro; Interfaces ifs; pro.members = {remote(2)};
    Adapter a(cfg, clock); a.authenticate_player();
    OwnerThreadOptions to; to.idle_interval_ms = 1000; to.busy_interval_ms = 1;
    { Adapter a0(cfg, clock); a0.authenticate_player();      // One owner per adapter: separate adapters.
      std::unique_ptr<OwnerThread> t; CHECK(OwnerThread::create(a0, clock, {&pro, &ifs}, {}, to, t) == Status::ok);
      CHECK(t->stop() == Status::ok && t->start() == Status::invalid_state && !t->running());   // Never started.
      CHECK(t->view().phase == OwnerPhase::shut_down); }
    std::unique_ptr<OwnerThread> t; CHECK(OwnerThread::create(a, clock, {&pro, &ifs}, {}, to, t) == Status::ok);
    CHECK(t->start() == Status::ok && t->start() == Status::invalid_state && t->running());
    std::this_thread::sleep_for(std::chrono::milliseconds(20));         // Worker now parked on its idle wait.
    const auto begin = std::chrono::steady_clock::now();
    enter(a); t->wake();                                                // Prompt despite the 1 s idle cadence.
    CHECK(wait_for([&] { return a.matching_flg(); }));
    CHECK(std::chrono::steady_clock::now() - begin < std::chrono::milliseconds(900));
    CHECK(t->view().phase == OwnerPhase::joined && t->stats().joined_sent == 1);
    cancel_wrapper(a); t->wake();
    CHECK(wait_for([&] { return t->view().phase == OwnerPhase::idle && a.outstanding() == 0; }));
    enter(a); t->wake(); CHECK(wait_for([&] { return a.matching_flg(); }));
    const auto stop_begin = std::chrono::steady_clock::now();
    CHECK(t->stop() == Status::ok && t->stop() == Status::ok && !t->running());   // Bounded and idempotent.
    CHECK(std::chrono::steady_clock::now() - stop_begin < std::chrono::milliseconds(500));
    CHECK(t->view().phase == OwnerPhase::shut_down && pro.live() == 0 && a.outstanding() == 0);
    CHECK(a.update() == kUpdateConnectionLost);
    // A worker calling stop() on itself is refused instead of deadlocking.
    Adapter a2(cfg, clock); a2.authenticate_player();
    std::unique_ptr<OwnerThread> self; CHECK(OwnerThread::create(a2, clock, {&pro, &ifs}, {}, to, self) == Status::ok);
    std::atomic<int> self_status{-1};
    pro.hook = [&](FakePro::Event e) { if (e == FakePro::Event::open && self_status < 0) self_status = static_cast<int>(self->stop()); };
    CHECK(self->start() == Status::ok); enter(a2); self->wake();
    CHECK(wait_for([&] { return self_status >= 0; }) && self_status == static_cast<int>(Status::invalid_state));
    pro.hook = nullptr; CHECK(self->stop() == Status::ok && pro.live() == 0);
}

void concurrent_operations_and_shutdown() {
    for (int round = 0; round < 3; ++round) {
        SteadyClock clock; FakeConfig cfg; FakePro pro; Interfaces ifs; pro.members = {remote(2), remote(3)};
        Adapter a(cfg, clock); a.authenticate_player();
        OwnerThreadOptions to; to.busy_interval_ms = 1; to.idle_interval_ms = 5;
        std::unique_ptr<OwnerThread> t; CHECK(OwnerThread::create(a, clock, {&pro, &ifs}, {}, to, t) == Status::ok);
        CHECK(t->start() == Status::ok);
        std::atomic<bool> go{true}; std::atomic<std::uint64_t> matched{0};
        std::vector<std::thread> game;
        for (int g = 0; g < 4; ++g) game.emplace_back([&, g] {
            std::uint64_t n = 0;
            while (go.load()) {
                ++n;
                if ((n + static_cast<std::uint64_t>(g)) % 7 == 0) { enter(a); t->wake(); }
                if ((n + static_cast<std::uint64_t>(g)) % 11 == 0) { cancel_wrapper(a, n % 2 == 0); t->wake(); }
                (void)a.update(); (void)players(a); if (a.matching_flg()) ++matched;
                (void)t->view(); (void)t->stats();
                std::this_thread::sleep_for(std::chrono::microseconds(200));   // Churn slow enough for joins to start.
            }
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        // Owner shutdown while game threads keep calling: two concurrent stop() callers.
        std::atomic<int> other_status{-1};
        std::thread other([&] { other_status = static_cast<int>(t->stop()); });     // No CHECK off the main thread.
        CHECK(t->stop() == Status::ok); other.join();
        CHECK(other_status == static_cast<int>(Status::ok));
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        go = false; for (auto& th : game) th.join();
        CHECK(!t->running() && t->view().phase == OwnerPhase::shut_down);
        CHECK(pro.live() == 0 && pro.count(FakePro::Event::close_failed) == 0);
        // Every join the owner ever took has been retired; only never-taken joins can remain.
        CHECK(slots(a, SlotState::taken) == 0 && slots(a, SlotState::retire_requested) == 0 && slots(a, SlotState::leave_sent) == 0);
        const auto s = t->stats();
        CHECK(s.failed_sent + s.closed_sent == s.joins_taken && s.leaves_unknown == 0);
        CHECK(s.sessions_opened == pro.opened() && s.confirmed_closes == pro.opened() && s.protocol_errors == 0);
        CHECK(s.joins_started > 0);
        t.reset();
    }
}

// Automatic network configuration: no local address and no allow-list in the configuration.
// The owner resolves the local address for every session start, and PRO membership admits any
// LAN peer (still never a non-LAN address). A changed interface is picked up by the next join.
void automatic_network_configuration() {
    const auto auto_cfg = [](NativeConfig& c) { c.lan.local = {}; c.lan.peer_count = 0; };
    { Rig r({}, auto_cfg);
      r.join_matched({remote(2), PeerConfig{{2,0x4d,0x48,0,0,0x55}, kStranger, "Peer"}, PeerConfig{{2,0x4d,0x48,0,0,0x56}, {8,8,8,8}, "Peer"}});
      CHECK(r.pro.last_bind.ipv4 == kLocal && r.owner->stats().local_auto_selected == 1);
      CHECK(players(*r.adapter).count == 3 && r.owner->view().health.rejected_peers == 1);   // Stranger admitted; public refused.
      cancel_wrapper(*r.adapter); r.idle();
      // Network change between sessions: the next start binds the new interface.
      r.ifs.value.entries[1].ipv4 = {192,168,1,44};
      r.join_matched({remote(2)});
      CHECK(r.pro.last_bind.ipv4 == (Ipv4Address{192,168,1,44}) && r.owner->stats().local_auto_selected == 2);
      cancel_wrapper(*r.adapter); r.idle(); r.exactly_once(); }
    { Rig r({}, auto_cfg); r.ifs.value.count = 1;                 // Loopback only: no LAN interface.
      enter(*r.adapter); r.steps(4);
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0);
      CHECK(r.owner->stats().create_failures == 1 && r.owner->stats().local_auto_selected == 0); r.exactly_once(); }
    { Rig r; r.join_matched({remote(2)});                         // Explicit local: no automatic selection.
      CHECK(r.pro.last_bind.ipv4 == kLocal && r.owner->stats().local_auto_selected == 0); }
}

// I1: the session copies its server profile at start. Profiles the runtime cannot serve (I5: any
// internet-direct profile, a relay host the internet policy refuses) are refused before any socket
// (no PRO connection, no lookup), and a selection changed after the configuration was loaded never
// reaches a session.
void server_profile_gating() {
    for (const char* host : {"relay.example", "203.0.113.7"}) {          // Direct is never substituted by relay.
        Rig r({}, [host](NativeConfig& c) { c.profile.transport = ServerTransport::direct; c.profile.port_offset = 10000; c.profile.host = host; });
        enter(*r.adapter); r.steps(4);
        CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0 && r.dns.lookups.empty());
        CHECK(r.owner->stats().profiles_refused == 1 && r.owner->stats().create_failures == 1); r.exactly_once();
    }
    for (const char* host : {"127.0.0.1", "169.254.1.1", "224.0.0.9"}) {
        Rig r({}, [host](NativeConfig& c) { c.profile.transport = ServerTransport::relay; c.profile.port_offset = 10000; c.profile.host = host; });
        enter(*r.adapter); r.steps(4);
        CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0 && r.dns.lookups.empty());
        CHECK(r.owner->stats().profiles_refused == 1); r.exactly_once();
    }
    { Rig r({}, [](NativeConfig& c) { c.profile.transport = ServerTransport::direct; c.profile.port_offset = 0; });
      enter(*r.adapter); r.steps(4);
      CHECK(r.pro.opened() == 0 && r.owner->stats().profiles_refused == 1); r.exactly_once(); }
    { Rig r;                                                         // Legacy LAN profile: unchanged path.
      r.join_matched({remote(2)});
      CHECK(r.pro.opened() == 1 && r.owner->stats().profiles_refused == 0 && players(*r.adapter).count == 2);
      // The configuration source now offers a relay profile: the adapter loaded once and every
      // later session still uses the profile captured at load.
      r.cfg.value.profile.transport = ServerTransport::relay; r.cfg.value.profile.port_offset = 10000;
      cancel_wrapper(*r.adapter); r.idle();
      r.join_matched({remote(2)});
      CHECK(r.pro.opened() == 2 && r.owner->stats().profiles_refused == 0 && r.adapter->stats().config_loads == 1);
      cancel_wrapper(*r.adapter); r.idle(); r.exactly_once(); }
    // I4/I5: a relay profile whose host is a private IPv4 literal starts a session under the internet
    // policy. PRO is the profile's host and pro_port; peers come from PRO by MAC, so two members may
    // share a PRO address (one NAT, no relay_only) and both are listed.
    { Rig r({}, [](NativeConfig& c) { c.profile.transport = ServerTransport::relay; c.profile.port_offset = 10000;
                                      c.profile.host = "192.168.1.10"; c.profile.pro_port = 27312; c.lan.peer_count = 1; });
      PeerConfig twin = remote(3); twin.ipv4 = remote(2).ipv4;
      r.join_matched({remote(2), twin});
      CHECK(r.pro.opened() == 1 && r.owner->stats().profiles_refused == 0 && r.owner->stats().relay_sessions == 1);
      CHECK(players(*r.adapter).count == 3);
      cancel_wrapper(*r.adapter); r.idle(); r.exactly_once(); }
    // The same shared address on the LAN profile is not admitted twice.
    { Rig r; PeerConfig twin = remote(3); twin.ipv4 = remote(2).ipv4;
      r.pro.members = {remote(2), twin}; enter(*r.adapter); r.steps(40);
      CHECK(r.owner->stats().relay_sessions == 0 && players(*r.adapter).count <= 2); }
}

// I5: host-name relay profiles. The lookup runs before anything else of the session exists and is
// polled per step; the join stays pending (no descriptor) and every existing withdrawal path still
// works. Exactly the first IPv4 result is used; failures end the join without any fallback.
void relay_host(NativeConfig& c, const char* host = "relay.example") {
    c.profile.transport = ServerTransport::relay; c.profile.port_offset = 10000; c.profile.host = host;
    c.profile.pro_port = 27312; c.profile.relay_port = 27313;
}
const Ipv4Address kRelayA{198,51,100,7}, kRelayB{198,51,100,8};
PeerConfig public_peer(std::uint8_t k, Ipv4Address ip) { PeerConfig p = remote(k); p.ipv4 = ip; return p; }

void host_name_resolution() {
    // Success: one lookup, no socket while it runs, the resolved public address for PRO, members that
    // share one public address both listed; re-entry resolves again and follows an address change.
    { Rig r({}, [](NativeConfig& c) { relay_host(c); });
      r.pro.members = {public_peer(2, {203,0,113,10}), public_peer(3, {203,0,113,10})};
      enter(*r.adapter); r.steps(3);
      CHECK(r.dns.lookups.size() == 1 && r.dns.lookups[0].host == "relay.example" && r.pro.opened() == 0);
      CHECK(r.owner->view().pending_generation != 0 && r.phase() == OwnerPhase::idle && r.owner->stats().resolve_started == 1);
      r.steps(5); CHECK(r.dns.lookups.size() == 1);                 // Polled, never restarted.
      r.dns.resolve(0, kRelayA, 2);
      r.until([&] { return r.phase() == OwnerPhase::joined; });
      CHECK(r.pro.last_connect.ipv4 == kRelayA && r.pro.last_connect.port == 27312 && r.pro.last_bind.ipv4 == kLocal);
      const auto st = r.owner->stats();
      CHECK(st.resolve_resolved == 1 && st.resolve_last_count == 2 && st.relay_sessions == 1 && st.local_auto_selected == 1);
      CHECK(players(*r.adapter).count == 3 && r.adapter->is_first_match_making() == kFlagSuccess);
      cancel_wrapper(*r.adapter); r.idle();
      enter(*r.adapter); r.steps(3);
      CHECK(r.dns.lookups.size() == 2 && r.pro.opened() == 1);       // Per session: no cached address.
      r.dns.resolve(1, kRelayB);
      r.until([&] { return r.phase() == OwnerPhase::joined; });
      CHECK(r.pro.last_connect.ipv4 == kRelayB && r.pro.opened() == 2 && r.owner->stats().resolve_resolved == 2);
      cancel_wrapper(*r.adapter); r.idle(); r.exactly_once(); }
    // Failure: the join fails with the lookup's status; no socket, no retry, no other server.
    { Rig r({}, [](NativeConfig& c) { relay_host(c); });
      enter(*r.adapter); r.steps(2); r.dns.fail(0, Status::not_found, 8); r.steps(10);
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0 && r.dns.lookups.size() == 1);
      const auto st = r.owner->stats();
      CHECK(st.resolve_failed == 1 && st.resolve_last_error == 8 && st.last_start_failure.operation == StartOperation::resolve);
      CHECK(st.last_start_failure.status == Status::not_found && st.create_failures == 1); r.exactly_once(); }
    { Rig r({}, [](NativeConfig& c) { relay_host(c); });             // Temporary resolver failure.
      enter(*r.adapter); r.steps(2); r.dns.fail(0, Status::transport_failure, 2); r.steps(4);
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0 && r.owner->stats().last_start_failure.status == Status::transport_failure);
      r.exactly_once(); }
    // An address the internet policy refuses ends the join: never connected to.
    for (const Ipv4Address bad : {Ipv4Address{127,0,0,1}, Ipv4Address{0,0,0,0}, Ipv4Address{169,254,0,9}, Ipv4Address{239,1,1,1}}) {
        Rig r({}, [](NativeConfig& c) { relay_host(c); });
        enter(*r.adapter); r.steps(2); r.dns.resolve(0, bad); r.steps(4);
        CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0);
        CHECK(r.owner->stats().resolve_refused == 1 && r.owner->stats().last_start_failure.status == Status::invalid_endpoint); r.exactly_once();
    }
    // Timeout: the lookup is abandoned and the join fails.
    { OwnerOptions o; o.resolve_timeout_ms = 1000;
      Rig r(o, [](NativeConfig& c) { relay_host(c); });
      enter(*r.adapter); r.steps(2); r.clock.now += 999; r.steps(1);
      CHECK(r.owner->view().pending_generation != 0);
      r.clock.now += 1; r.steps(2);
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0 && r.dns.lookups[0].cancelled);
      CHECK(r.owner->stats().resolve_timeouts == 1 && r.owner->stats().last_start_failure.status == Status::timeout);
      r.dns.resolve(0, kRelayA); r.steps(4); CHECK(r.pro.opened() == 0); r.exactly_once(); }
    // Cancellation during the lookup: closed, nothing opened; the late result is never used, and the
    // next join starts its own lookup (session generation safeguard).
    { Rig r({}, [](NativeConfig& c) { relay_host(c); });
      r.pro.members = {remote(2)};
      enter(*r.adapter); r.steps(2);
      cancel_wrapper(*r.adapter); r.steps(3);
      CHECK(r.dns.lookups[0].cancelled && r.owner->view().pending_generation == 0 && r.owner->stats().resolve_cancelled == 1);
      r.dns.resolve(0, kRelayA); r.steps(4);
      CHECK(r.pro.opened() == 0 && r.owner->stats().closed_sent == 1);
      enter(*r.adapter); r.steps(2);
      CHECK(r.dns.lookups.size() == 2 && r.pro.opened() == 0);
      r.dns.resolve(1, kRelayB);
      r.until([&] { return r.phase() == OwnerPhase::joined; });
      CHECK(r.pro.last_connect.ipv4 == kRelayB && r.pro.opened() == 1);
      cancel_wrapper(*r.adapter); r.idle(); r.exactly_once(); }
    // Shutdown during the lookup: failed, lookup abandoned.
    { Rig r({}, [](NativeConfig& c) { relay_host(c); });
      enter(*r.adapter); r.steps(2); r.owner->shutdown();
      CHECK(r.dns.lookups[0].cancelled && r.pro.opened() == 0 && r.owner->stats().failed_sent == 1); }
    // No lookup can start (capacity): the join fails at once.
    { Rig r({}, [](NativeConfig& c) { relay_host(c); }); r.dns.refuse = true;
      enter(*r.adapter); r.steps(3);
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0 && r.owner->stats().resolve_unavailable == 1);
      CHECK(r.owner->stats().last_start_failure.status == Status::resource_exhausted); r.exactly_once(); }
}

// I5: public relay literals and the local address for internet sessions (route first, else the
// single active interface; never a guess). The LAN block of mhnet.json does not apply to relay.
void internet_local_address() {
    { Rig r({}, [](NativeConfig& c) { relay_host(c, "198.51.100.7"); c.lan.local = Ipv4Address{192,168,1,21}; });
      r.join_matched({public_peer(2, {203,0,113,10})});
      CHECK(r.dns.lookups.empty() && r.pro.last_connect.ipv4 == kRelayA && r.pro.last_bind.ipv4 == kLocal);   // Explicit LAN local ignored.
      cancel_wrapper(*r.adapter); r.idle(); r.exactly_once(); }
    { Rig r({}, [](NativeConfig& c) { relay_host(c, "198.51.100.7"); });
      r.ifs.value.entries[2] = {{100,72,3,4}, true, true, false}; r.ifs.value.count = 3;       // Wi-Fi and cellular.
      enter(*r.adapter); r.steps(4);
      CHECK(r.adapter->is_first_match_making() == kFlagFailure && r.pro.opened() == 0);
      CHECK(r.owner->stats().last_start_failure.operation == StartOperation::preflight && r.owner->stats().last_start_failure.status == Status::endpoint_conflict);
      r.exactly_once(); }
    { Rig r({}, [](NativeConfig& c) { relay_host(c, "198.51.100.7"); });
      r.ifs.value.entries[2] = {{100,72,3,4}, true, true, false}; r.ifs.value.count = 3;
      r.ifs.routed = {100,72,3,4}; r.ifs.has_route = true;                                   // The OS route decides.
      r.join_matched({remote(2)});
      CHECK(r.pro.last_bind.ipv4 == (Ipv4Address{100,72,3,4}) && r.pro.last_connect.ipv4 == kRelayA);
      cancel_wrapper(*r.adapter); r.idle(); r.exactly_once(); }
    { Rig r({}, [](NativeConfig& c) { relay_host(c, "198.51.100.7"); });
      r.ifs.value.entries[1].running = false;                                                 // No usable interface.
      enter(*r.adapter); r.steps(4);
      CHECK(r.pro.opened() == 0 && r.owner->stats().last_start_failure.status == Status::not_found); r.exactly_once(); }
    // LAN profile: a public server is still refused (LAN policy unchanged), with no lookup.
    { Rig r({}, [](NativeConfig& c) { c.lan.server = {{198,51,100,7}, 27312}; });
      enter(*r.adapter); r.steps(4);
      CHECK(r.pro.opened() == 0 && r.dns.lookups.empty() && r.adapter->is_first_match_making() == kFlagFailure); r.exactly_once(); }
}

void suite() {
    configuration();
    host_name_resolution();
    internet_local_address();
    automatic_network_configuration();
    server_profile_gating();
    success_with_remote_peer();
    success_without_remote_peer_and_membership();
    server_loss_keeps_local_identity();
    server_loss_then_background();
    unauthorized_peer_rejection();
    identity_conflict_is_terminal();
    connection_failures();
    deadline_expiry();
    cancellation_in_every_phase();
    departure_grace();
    late_success_after_cancel();
    slow_closure_delays_next_connection();
    pending_join_revalidation();
    uncertain_closure_blocks_reconnection();
    ledger_saturation();
    unaccounted_obligations();
    process_lifetime_ownership();
    final_authorization();
    start_failure_diagnostics();
    repeated_cycles_and_accounting();
    owner_shutdown();
    lobby_dry_run_translation();
    lobby_routing_preflight();
    lobby_receive_only();
    reconciled_transport_domains();
    receive_barrier_buffers_and_churn();
    receive_barrier_ack_and_limits();
    receive_barrier_control_and_shutdown();
    receive_barrier_errors_and_retirement();
    receive_barrier_server_loss_and_generation();
    receive_post_activation_transport_failure();
    receive_barrier_endpoint_boundaries();
    lobby_receive_only_bind_failure();
    lobby_receive_only_uncertain_close();
    lobby_bidirectional();
    quest_maintenance_roles();
    lobby_bidirectional_failures();
    lobby_guild_card();
    lobby_disabled_preserves_4c2();
    lobby_per_step_bound();
    thread_lifecycle();
    concurrent_operations_and_shutdown();
}
} // namespace

int main() { return test::run("native_owner", suite); }
