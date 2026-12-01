// Stage 4C.2.4B: offline tests of the local network diagnostic controller with a scripted backend
// and an injected clock (lifecycle, timeout, cancellation, unavailable API, opt-in, foreground,
// bounds, late events, shutdown, concurrency). No socket or Network framework call.
#include "../local_network_probe.hpp"

#include <atomic>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

using namespace mhnet_native;
using K = ProbeRecord::Kind;

static int g_failures = 0;
static std::atomic<int> g_checks{0};
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_failures; std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

namespace {
class FakeClock final : public mhnet::native::Clock {
public:
    std::atomic<std::uint64_t> now{1000};
    std::uint64_t now_ms() noexcept override { return now.load(); }
};
class FakeBackend final : public ProbeBackend {
public:
    bool is_available{true}, has_reason{true}, run_ok{true};
    std::mutex m;
    std::vector<std::uint64_t> runs, cancels;
    mhnet::TransportEndpoint last_server{};
    std::uint64_t last_timeout{};
    bool available() noexcept override { return is_available; }
    bool reason_api() noexcept override { return has_reason; }
    bool run(std::uint64_t probe, const mhnet::TransportEndpoint& server, std::uint64_t timeout_ms, ProbeSink&) noexcept override {
        std::lock_guard<std::mutex> l(m); runs.push_back(probe); last_server = server; last_timeout = timeout_ms; return run_ok;
    }
    void cancel(std::uint64_t probe) noexcept override { std::lock_guard<std::mutex> l(m); cancels.push_back(probe); }
};
struct Rig {
    FakeClock clock; FakeBackend backend;
    std::mutex m; std::vector<ProbeRecord> records;
    LocalNetworkProbe probe;
    explicit Rig(ProbeOptions o = {}) : probe(backend, clock, [this](const ProbeRecord& r) { std::lock_guard<std::mutex> l(m); records.push_back(r); }, o) {}
    std::size_t count(K kind) { std::lock_guard<std::mutex> l(m); std::size_t n = 0; for (auto& r : records) if (r.kind == kind) ++n; return n; }
    ProbeRecord last(K kind) { std::lock_guard<std::mutex> l(m); for (auto it = records.rbegin(); it != records.rend(); ++it) if (it->kind == kind) return *it; return ProbeRecord{}; }
};
const mhnet::TransportEndpoint kServer{{192,168,1,10}, 27312};
NwObservation obs(int state, int path = -1, int reason = -1, int domain = -1, int code = 0) {
    NwObservation o; o.state = state; o.path_status = path; o.reason = reason; o.error_domain = domain; o.error_code = code; return o;
}

void opt_in_and_foreground() {
    Rig r;
    CHECK(!r.probe.begin(1, kServer, true) && r.backend.runs.empty() && r.count(K::skip) == 0);   // Disabled: silent.
    r.probe.set_enabled(true);
    CHECK(r.count(K::enabled) == 1 && r.last(K::enabled).flag);
    CHECK(!r.probe.begin(2, kServer, false) && r.backend.runs.empty());                         // Background: never prompts.
    CHECK(r.last(K::skip).skip == ProbeSkip::background && r.last(K::skip).generation == 2);
    CHECK(r.probe.begin(3, kServer, true) && r.backend.runs.size() == 1 && r.backend.last_timeout == 5000);
    CHECK(r.backend.last_server.ipv4 == kServer.ipv4 && r.backend.last_server.port == kServer.port);
    const auto s = r.last(K::start); CHECK(s.probe == 1 && s.generation == 3 && s.flag);
    CHECK(!r.probe.begin(4, kServer, true) && r.last(K::skip).skip == ProbeSkip::busy);           // One at a time.
}

void ready_lifecycle() {
    Rig r; r.probe.set_enabled(true);
    CHECK(r.probe.begin(7, kServer, true));
    r.probe.trigger_result(1, 0);
    CHECK(r.last(K::trigger).error == 0 && r.last(K::trigger).generation == 7);
    r.probe.observed(1, obs(kNwPreparing, 1, 0));
    CHECK(r.backend.cancels.empty() && r.probe.active());
    r.clock.now += 40;
    r.probe.observed(1, obs(kNwReady, 1, 0));
    CHECK(r.backend.cancels.size() == 1 && r.backend.cancels[0] == 1 && r.probe.active());     // Cancel at once.
    r.probe.observed(1, obs(kNwCancelled));
    CHECK(!r.probe.active() && r.count(K::end) == 1);
    const auto e = r.last(K::end);
    CHECK(e.outcome == ProbeOutcome::ready && e.probe == 1 && e.generation == 7 && e.elapsed_ms == 40);
    CHECK(e.observation.state == kNwCancelled && e.observation.path_status == 1 && e.observation.reason == 0);
    CHECK(r.count(K::state) == 3);
}

void denied_waiting_timeout() {
    Rig r; r.probe.set_enabled(true);
    CHECK(r.probe.begin(9, kServer, true));
    r.probe.trigger_result(1, 65);                                     // EHOSTUNREACH from the trigger.
    r.probe.observed(1, obs(kNwWaiting, 2, kReasonLocalNetworkDenied, 1, 65));
    CHECK(r.backend.cancels.empty());                                  // Waiting: keep observing (user may grant).
    r.clock.now += 5000;
    r.probe.timed_out(1);
    CHECK(r.backend.cancels.size() == 1);
    r.probe.timed_out(1);                                              // Duplicate timer: ignored.
    CHECK(r.backend.cancels.size() == 1);
    r.probe.observed(1, obs(kNwCancelled));
    const auto e = r.last(K::end);
    CHECK(e.outcome == ProbeOutcome::waiting_timeout && e.observation.reason == kReasonLocalNetworkDenied);
    CHECK(e.observation.path_status == 2 && e.observation.error_domain == 1 && e.observation.error_code == 65 && e.elapsed_ms == 5000);
    CHECK(r.last(K::trigger).error == 65);
}

void granted_while_waiting() {
    // The user allows access while the probe waits: the connection becomes ready.
    Rig r; r.probe.set_enabled(true); r.probe.begin(1, kServer, true);
    r.probe.observed(1, obs(kNwWaiting, 2, kReasonLocalNetworkDenied));
    r.clock.now += 1200;
    r.probe.observed(1, obs(kNwReady, 1, 0));
    r.probe.observed(1, obs(kNwCancelled));
    const auto e = r.last(K::end);
    CHECK(e.outcome == ProbeOutcome::ready && e.observation.path_status == 1 && e.observation.reason == 0);
}

void timeout_via_poll_and_cancel_unconfirmed() {
    Rig r; r.probe.set_enabled(true); r.probe.begin(1, kServer, true);
    r.clock.now += 4999; r.probe.poll(); CHECK(r.backend.cancels.empty());
    r.clock.now += 1; r.probe.poll();                                  // Backend timer never fired.
    CHECK(r.backend.cancels.size() == 1 && r.probe.active());
    r.clock.now += 1999; r.probe.poll(); CHECK(r.probe.active());
    r.clock.now += 1; r.probe.poll();                                  // `cancelled` never delivered.
    CHECK(!r.probe.active() && r.last(K::end).outcome == ProbeOutcome::cancel_unconfirmed);
    r.probe.observed(1, obs(kNwCancelled));                            // Late: ignored.
    CHECK(r.count(K::end) == 1 && r.count(K::state) == 0);
    CHECK(r.probe.begin(2, kServer, true) && r.backend.runs.size() == 2 && r.last(K::start).probe == 2);
    r.probe.observed(1, obs(kNwReady));                                // Old probe id: ignored.
    CHECK(r.backend.cancels.size() == 1 && r.count(K::state) == 0);
    // Timeout with no state ever observed.
    r.clock.now += 5000; r.probe.timed_out(2); r.probe.observed(2, obs(kNwCancelled));
    CHECK(r.last(K::end).outcome == ProbeOutcome::timeout_before_state);
}

void failed_and_spontaneous_cancel() {
    Rig r; r.probe.set_enabled(true); r.probe.begin(1, kServer, true);
    r.probe.observed(1, obs(kNwFailed, 2, 0, 1, 61));
    CHECK(r.backend.cancels.size() == 1);
    r.probe.observed(1, obs(kNwCancelled));
    CHECK(r.last(K::end).outcome == ProbeOutcome::failed && r.last(K::end).observation.error_code == 61);
    r.probe.begin(2, kServer, true);
    r.probe.observed(2, obs(kNwCancelled));                            // Not requested: reported as failed.
    CHECK(r.last(K::end).outcome == ProbeOutcome::failed && !r.probe.active());
}

void unavailable_api() {
    { Rig r; r.backend.is_available = false; r.probe.set_enabled(true);
      CHECK(!r.probe.begin(1, kServer, true) && r.backend.runs.empty() && !r.probe.active());
      CHECK(r.last(K::end).outcome == ProbeOutcome::unavailable && r.count(K::start) == 1); }
    { Rig r; r.backend.run_ok = false; r.probe.set_enabled(true);
      CHECK(!r.probe.begin(1, kServer, true) && r.backend.runs.size() == 1 && !r.probe.active());
      CHECK(r.last(K::end).outcome == ProbeOutcome::unavailable); }
    { Rig r; r.backend.has_reason = false; r.probe.set_enabled(true);                         // iOS < 14.2.
      CHECK(r.probe.begin(1, kServer, true) && !r.last(K::start).flag);
      r.probe.observed(1, obs(kNwWaiting, 2, -1)); r.probe.timed_out(1); r.probe.observed(1, obs(kNwCancelled));
      CHECK(r.last(K::end).observation.reason == -1 && r.last(K::end).outcome == ProbeOutcome::waiting_timeout); }
}

void limit_and_shutdown() {
    ProbeOptions o; o.max_probes = 3;
    Rig r(o); r.probe.set_enabled(true);
    for (std::uint64_t i = 1; i <= 3; ++i) { CHECK(r.probe.begin(i, kServer, true)); r.probe.observed(i, obs(kNwFailed)); r.probe.observed(i, obs(kNwCancelled)); }
    CHECK(!r.probe.begin(4, kServer, true) && r.last(K::skip).skip == ProbeSkip::limit && r.probe.probes_started() == 3);
    Rig s; s.probe.set_enabled(true); s.probe.begin(1, kServer, true);
    s.probe.shutdown();
    CHECK(s.backend.cancels.size() == 1);
    s.probe.observed(1, obs(kNwCancelled));
    CHECK(s.last(K::end).outcome == ProbeOutcome::shutdown && !s.probe.active());
    CHECK(!s.probe.begin(2, kServer, true) && s.last(K::skip).skip == ProbeSkip::shut_down);
    s.probe.shutdown(); CHECK(s.backend.cancels.size() == 1);          // Idempotent.
}

void concurrent_events() {
    // Backend events from another thread while hall entries and polls arrive: no race, every
    // started probe ends exactly once.
    ProbeOptions o; o.max_probes = 100000;
    Rig r(o); r.probe.set_enabled(true);
    std::atomic<bool> stop{false};
    std::thread backend([&] {
        std::uint64_t seen = 0;
        while (!stop.load()) {
            std::uint64_t id = 0;
            { std::lock_guard<std::mutex> l(r.backend.m); if (!r.backend.runs.empty()) id = r.backend.runs.back(); }
            if (id && id != seen) { r.probe.trigger_result(id, 0); r.probe.observed(id, obs(kNwReady, 1, 0)); r.probe.observed(id, obs(kNwCancelled)); seen = id; }
            std::this_thread::yield();
        }
    });
    for (int i = 0; i < 2000; ++i) { r.probe.begin(static_cast<std::uint64_t>(i), kServer, true); r.probe.poll(); r.clock.now += 1; }
    stop = true; backend.join();
    r.clock.now += 10000; r.probe.poll(); r.clock.now += 10000; r.probe.poll();
    CHECK(r.count(K::start) == r.probe.probes_started() && r.probe.probes_started() > 1);
    CHECK(r.count(K::end) == r.count(K::start) && !r.probe.active());
}
}  // namespace

int main() {
    opt_in_and_foreground();
    ready_lifecycle();
    denied_waiting_timeout();
    granted_while_waiting();
    timeout_via_poll_and_cancel_unconfirmed();
    failed_and_spontaneous_cancel();
    unavailable_api();
    limit_and_shutdown();
    concurrent_events();
    if (g_failures) { std::fprintf(stderr, "local_network_probe_test: %d failure(s)\n", g_failures); return 1; }
    std::printf("local_network_probe_test: %d checks passed\n", g_checks.load());
    return 0;
}
