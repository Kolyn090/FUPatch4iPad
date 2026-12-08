// Stage 4C.2.1: portable native adapter core with an injected clock, injected configuration
// and simulated backend results. No sockets, MHNet owner threads or GameKit.
#include "mhnet/native_adapter.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace mhnet;
using namespace mhnet::native;
namespace {
class FakeClock final : public Clock {
public:
    std::atomic<std::uint64_t> now{1000};
    std::uint64_t now_ms() noexcept override { return now.load(); }
};
class FakeConfig final : public ConfigSource {
public:
    ConfigStatus status{ConfigStatus::ok}; NativeConfig value{}; std::atomic<int> loads{0};
    bool throw_on_load{};
    FakeConfig() {
        value.lan.local = {192,168,1,20}; value.lan.server = {{192,168,1,10}, 27312};
        value.lan.peers[0] = {192,168,1,30}; value.lan.peer_count = 1;
        value.mac = {0x02,0x4d,0x48,0,0,1}; value.nickname = "Probe";
        value.hall.hall = 24000; CHECK(native_custom_descriptor(24000, value.hall.room));
        const char g[] = "MHP2Q000"; std::copy(g, g + 8, value.hall.group.begin());
    }
    ConfigStatus load(NativeConfig& out) override {
        ++loads; if (throw_on_load) throw std::runtime_error("load failed");
        if (status == ConfigStatus::ok) out = value; return status;
    }
};
const MacAddress kPeerA{0x02,0x4d,0x48,0,0,2}, kPeerB{0x02,0x4d,0x48,0,0,3}, kPeerC{0x02,0x4d,0x48,0,0,4};
const std::string kZero16(16, '\0');

std::string alias_of(const MacAddress& m) { NativePeerAlias a{}; CHECK(encode_unicast(m, a) == Status::ok); return std::string(a.begin(), a.end()); }
std::string entry(const MatchingInfo& r, int i) { return std::string(r.persons[i].name, 16); }
MatchingInfo roster(Adapter& a) { MatchingInfo r; std::memset(&r, 0xEE, sizeof(r)); a.get_match_players(&r); return r; }
std::vector<Command> drain(Adapter& a) { std::vector<Command> v; Command c; while (a.take_command(c)) v.push_back(c); return v; }
BackendResult result(ResultKind k, std::uint64_t gen, std::initializer_list<MacAddress> remotes = {}) {
    BackendResult r; r.kind = k; r.generation = gen; for (const auto& m : remotes) r.remotes[r.remote_count++] = m; return r;
}
// Game sequence for a hall entry (OBSERVED in 4C.1C): setPlayerGroup, then wrapper 0x100456A58.
void enter(Adapter& a, std::uint32_t group) {
    a.set_player_group(group); a.set_match_online(true); a.set_first_match_making_flg(0); a.set_match_proc(kProcStart);
}
void cancel_wrapper(Adapter& a, bool force) {   // 0x100456BC4
    a.set_match_proc(kProcCancel); a.set_first_match_making_flg(kFlagCancelled); a.match_cancel(); a.set_force_disconnect_flg(force);
}
std::unique_ptr<Adapter> mhnet_adapter(FakeConfig& cfg, FakeClock& clock) {
    auto a = std::make_unique<Adapter>(cfg, clock); a->authenticate_player(); CHECK(a->mode() == BackendMode::mhnet); return a;
}
// Owner obligation: answer every leave with closed (confirmed retirement).
void confirm_leaves(Adapter& a) {
    for (const auto& c : drain(a)) if (c.kind == CommandKind::leave) CHECK(a.deliver(result(ResultKind::closed, c.generation)) == Status::ok);
}
bool all_slots(const Adapter& a, SlotState s) {
    const auto l = a.ledger(); return std::all_of(l.begin(), l.end(), [s](const LedgerEntry& e) { return e.state == s; });
}

void mode_selection() {
    FakeClock clock;
    { FakeConfig cfg; Adapter a(cfg, clock);
      CHECK(a.mode() == BackendMode::undecided && a.forward_to_original());
      a.set_match_proc(kProcStart); CHECK(drain(a).empty());          // Undecided: nothing happens.
      a.authenticate_player(); CHECK(a.mode() == BackendMode::mhnet && !a.forward_to_original());
      CHECK(a.authenticated() && a.is_authenticate_player());
      cfg.status = ConfigStatus::missing; a.authenticate_player();      // Never re-decided.
      CHECK(a.mode() == BackendMode::mhnet && cfg.loads == 1 && a.stats().config_loads == 1); }
    for (auto bad : {ConfigStatus::missing, ConfigStatus::malformed, ConfigStatus::invalid_hall, ConfigStatus::io_error}) {
        FakeConfig cfg; cfg.status = bad; Adapter a(cfg, clock); a.authenticate_player();
        CHECK(a.mode() == BackendMode::pass_through && a.forward_to_original() && a.config_status() == bad);
        CHECK(!a.authenticated());
        cfg.status = ConfigStatus::ok; a.authenticate_player();          // A later valid file cannot switch.
        CHECK(a.mode() == BackendMode::pass_through && cfg.loads == 1);
        enter(a, 24000); CHECK(drain(a).empty() && a.attempt_state() == AttemptState::idle);
    }
    { FakeConfig cfg; cfg.value.mac = {0x01,0,0,0,0,1}; Adapter a(cfg, clock); a.authenticate_player();   // Multicast MAC.
      CHECK(a.mode() == BackendMode::pass_through && a.config_status() == ConfigStatus::invalid_mac); }
    { FakeConfig cfg; cfg.throw_on_load = true; Adapter a(cfg, clock); a.authenticate_player();          // Loader exception.
      CHECK(a.mode() == BackendMode::pass_through && a.config_status() == ConfigStatus::io_error); }
}

// C: deterministic overlapping first calls. The loader blocks inside load(); a second
// authenticatePlayer and a concurrent hook-policy query must wait for the decision, and exactly
// one load happens.
class GatedConfig final : public ConfigSource {
public:
    FakeConfig inner; std::mutex m; std::condition_variable cv; bool entered{}, release{}; std::atomic<int> loads{0};
    ConfigStatus load(NativeConfig& out) override {
        ++loads;
        { std::unique_lock<std::mutex> l(m); entered = true; cv.notify_all(); cv.wait(l, [&] { return release; }); }
        return inner.load(out);
    }
};
void single_flight_initialization() {
    for (int round = 0; round < 20; ++round) {
        FakeClock clock; GatedConfig cfg; Adapter a(cfg, clock);
        std::thread first([&] { a.authenticate_player(); });
        { std::unique_lock<std::mutex> l(cfg.m); cfg.cv.wait(l, [&] { return cfg.entered; }); }
        std::atomic<bool> second_done{false}, policy_done{false}; std::atomic<int> policy_result{-1};
        std::thread second([&] { a.authenticate_player(); second_done = true; });
        std::thread hook([&] { policy_result = a.forward_to_original() ? 1 : 0; policy_done = true; });
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        CHECK(!second_done && !policy_done);                            // Both wait for the decision.
        { std::lock_guard<std::mutex> l(cfg.m); cfg.release = true; } cfg.cv.notify_all();
        first.join(); second.join(); hook.join();
        CHECK(cfg.loads == 1 && a.mode() == BackendMode::mhnet && policy_result == 0);   // Never temporary pass-through.
    }
    // Many concurrent first calls: exactly one load.
    FakeClock clock; FakeConfig cfg; Adapter a(cfg, clock);
    std::vector<std::thread> t; for (int i = 0; i < 16; ++i) t.emplace_back([&] { a.authenticate_player(); (void)a.forward_to_original(); });
    for (auto& x : t) x.join();
    CHECK(cfg.loads == 1 && a.mode() == BackendMode::mhnet);
}

void hall_mapping() {
    FakeClock clock; FakeConfig cfg; auto a = mhnet_adapter(cfg, clock);
    for (std::uint32_t g : {12345u, 48000u, 1000000000u, 1000000001u, 1000000002u, 1000000003u, 24000u | 0x40000000u, 0u}) {
        enter(*a, g);
        CHECK(a->attempt_state() == AttemptState::refused && a->is_first_match_making() == kFlagFailure);
        CHECK(drain(*a).empty() && a->outstanding() == 0);
    }
    enter(*a, 24000);
    auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::join && c[0].generation == a->generation());
    CHECK(c[0].room.family == RoomFamily::q && c[0].room.index == 0 && a->is_first_match_making() == kFlagPending);
    a->set_match_proc(kProcRestart);                                     // Restart path unsupported.
    CHECK(a->attempt_state() == AttemptState::refused && a->is_first_match_making() == kFlagFailure);
    c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave);
}

void solo_join_success() {
    FakeClock clock; FakeConfig cfg; auto a = mhnet_adapter(cfg, clock);
    CHECK(a->authenticated() && a->is_first_match_making() == kFlagPending && !a->matching_flg());
    CHECK(roster(*a).count == 0 && entry(roster(*a), 0) == kZero16);   // No alias before a session.
    enter(*a, 24000); const auto gen = a->generation(); drain(*a);
    CHECK(a->update() == kUpdateOk && a->is_first_match_making() == kFlagPending && roster(*a).count == 0);
    CHECK(a->deliver(result(ResultKind::roster, gen, {})) == Status::invalid_state && a->is_first_match_making() == kFlagPending);
    CHECK(a->deliver(result(ResultKind::joined, gen)) == Status::ok);    // Stage 4D.3D: solo PRO join succeeds.
    CHECK(a->attempt_state() == AttemptState::matched && a->is_first_match_making() == kFlagSuccess && a->matching_flg());
    auto r = roster(*a); CHECK(r.count == 1 && entry(r, 0) == alias_of(cfg.value.mac) && entry(r, 1) == kZero16);
    for (unsigned i = 0; i < 20; ++i) { clock.now += 1000; CHECK(a->update() == kUpdateOk); }   // Stays past the 15 s deadline.
    CHECK(a->attempt_state() == AttemptState::matched && roster(*a).count == 1);
    CHECK(a->deliver(result(ResultKind::roster, gen, {kPeerA})) == Status::ok);
    CHECK(a->attempt_state() == AttemptState::matched && a->is_first_match_making() == kFlagSuccess && a->matching_flg());
    r = roster(*a); CHECK(r.count == 2 && entry(r, 1) == alias_of(kPeerA));
    CHECK(a->deliver(result(ResultKind::roster, gen, {kPeerA, kPeerB, kPeerC})) == Status::ok);
    r = roster(*a); CHECK(r.count == 4 && entry(r, 2) == alias_of(kPeerB) && entry(r, 3) == alias_of(kPeerC));
    CHECK(a->deliver(result(ResultKind::roster, gen, {})) == Status::ok);
    CHECK(roster(*a).count == 1 && a->is_first_match_making() == kFlagSuccess && a->matching_flg());   // All remotes left.
    CHECK(a->deliver(result(ResultKind::roster, gen, {kPeerA})) == Status::ok);                       // Peer reentry.
    r = roster(*a); CHECK(r.count == 2 && entry(r, 1) == alias_of(kPeerA) && a->generation() == gen);
    { FakeConfig c3; auto f = mhnet_adapter(c3, clock); enter(*f, 24000); drain(*f);                 // Failed PRO join.
      CHECK(f->deliver(result(ResultKind::failed, f->generation())) == Status::ok);
      CHECK(f->is_first_match_making() == kFlagFailure && !f->matching_flg() && f->attempt_state() == AttemptState::failed); }
    { FakeConfig c4; auto t = mhnet_adapter(c4, clock); enter(*t, 24000); drain(*t);                 // No join: deadline still fails.
      clock.now += kMatchmakingDeadlineMs; t->update();
      CHECK(t->is_first_match_making() == kFlagFailure && !t->matching_flg()); }
    { FakeConfig c2; auto b = mhnet_adapter(c2, clock); enter(*b, 24000); drain(*b);
      CHECK(b->deliver(result(ResultKind::joined, b->generation(), {kPeerA})) == Status::ok && b->is_first_match_making() == kFlagSuccess); }
}

void roster_integrity() {
    FakeClock clock; FakeConfig cfg;
    const std::vector<std::vector<MacAddress>> bad = {{kPeerA, kPeerA}, {cfg.value.mac}, {MacAddress{0x01,0,0,0,0,2}},
                                                      {MacAddress{0xff,0xff,0xff,0xff,0xff,0xff}}, {MacAddress{0,0,0,0,0,0}}};
    for (const auto& remotes : bad) {
        auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
        BackendResult r; r.kind = ResultKind::joined; r.generation = a->generation();
        for (const auto& m : remotes) r.remotes[r.remote_count++] = m;
        CHECK(a->deliver(r) == Status::identity_conflict);
        CHECK(a->is_first_match_making() == kFlagFailure && roster(*a).count == 0);
        auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave);   // Cleanup owed.
        CHECK(a->outstanding() == 1 && a->deliver(result(ResultKind::closed, c[0].generation)) == Status::ok && a->outstanding() == 0);
    }
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      BackendResult r = result(ResultKind::joined, a->generation()); r.remote_count = 4;
      CHECK(a->deliver(r) == Status::identity_conflict && roster(*a).count == 0); }
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      CHECK(a->deliver(result(ResultKind::joined, a->generation(), {kPeerA})) == Status::ok);
      CHECK(a->deliver(result(ResultKind::roster, a->generation(), {kPeerB, kPeerB})) == Status::identity_conflict);
      CHECK(a->update() == kUpdateConnectionLost && a->update() == kUpdateConnectionLost);
      auto kept = roster(*a); CHECK(kept.count == 1 && entry(kept, 0) == alias_of(cfg.value.mac) && entry(kept, 1) == kZero16);   // §33.
      CHECK(drain(*a).size() == 1); }
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      CHECK(a->deliver(result(ResultKind::roster, a->generation(), {kPeerA})) == Status::invalid_state);
      CHECK(a->deliver(result(ResultKind::joined, a->generation())) == Status::ok);
      CHECK(a->deliver(result(ResultKind::joined, a->generation())) == Status::invalid_state); }
    // A result for a join the owner never took is rejected.
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000);
      CHECK(a->deliver(result(ResultKind::joined, a->generation(), {kPeerA})) == Status::invalid_state); }
}

void native_roster_contract() {
    FakeClock clock; FakeConfig cfg; auto a = mhnet_adapter(cfg, clock);
    // Outside a session deleteAllPlayerPerson still sets count 1 with a zero entry 0, exactly as
    // the original (0x100455C68) does before any Game Center login.
    a->delete_all_player_person(); auto r = roster(*a); CHECK(r.count == 1 && entry(r, 0) == kZero16);
    a->init_match_making(); CHECK(roster(*a).count == 0);
    enter(*a, 24000); drain(*a);
    CHECK(a->deliver(result(ResultKind::joined, a->generation(), {kPeerA, kPeerB, kPeerC})) == Status::ok);
    const std::string b = alias_of(kPeerB);
    // Phase 2 contract change: the game's deletePlayer: is advisory for a PRO-listed member, for
    // every caller. The original erase/compaction is reached only after the peer announced its
    // departure (native_presence_tests survivor_presence covers it with four hunters).
    for (auto caller : {DeleteCaller::unknown, DeleteCaller::quest_status, DeleteCaller::hall_timeout, DeleteCaller::quest_loop}) {
        const auto d = a->delete_player(b.data(), caller);
        CHECK(d.outcome == DeleteOutcome::kept_member && d.caller == caller && d.decoded && d.mac == kPeerB && d.roster_count == 4 && d.slot == 2);
        r = roster(*a); CHECK(r.count == 4 && entry(r, 1) == alias_of(kPeerA) && entry(r, 2) == b && entry(r, 3) == alias_of(kPeerC));
        CHECK(a->stats().deletes_kept[static_cast<std::size_t>(caller)] == 1);
    }
    const std::string local = alias_of(cfg.value.mac);
    CHECK(a->delete_player(local.data()).outcome == DeleteOutcome::not_listed); CHECK(roster(*a).count == 4 && entry(roster(*a), 0) == local);
    CHECK(a->delete_player(nullptr).outcome == DeleteOutcome::invalid); CHECK(roster(*a).count == 4);
    CHECK(a->stats().deletes_not_listed == 1 && a->stats().deletes_honored == 0);
    a->delete_all_player_person(); r = roster(*a); CHECK(r.count == 1 && entry(r, 1) == alias_of(kPeerA));
    a->get_match_players(nullptr);
    unsigned char buffer[80]; std::memset(buffer, 0xCC, sizeof(buffer));
    a->get_match_players(reinterpret_cast<MatchingInfo*>(buffer));
    for (std::size_t i = sizeof(MatchingInfo); i < sizeof(buffer); ++i) CHECK(buffer[i] == 0xCC);
    a->match_end(); r = roster(*a); CHECK(r.count == 0);
    for (int i = 0; i < 4; ++i) CHECK(entry(r, i) == kZero16);
    CHECK(a->stats().roster_reads_outside_session >= 1);
}

void deadline_boundaries() {
    FakeClock clock; FakeConfig cfg;
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      clock.now = 1000 + kMatchmakingDeadlineMs - 1; CHECK(a->update() == kUpdateOk && a->is_first_match_making() == kFlagPending);
      clock.now = 1000 + kMatchmakingDeadlineMs; CHECK(a->update() == kUpdateOk && a->is_first_match_making() == kFlagFailure);
      auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave);
      CHECK(a->deliver(result(ResultKind::joined, a->generation(), {kPeerA})) == Status::stale_generation);
      CHECK(a->outstanding() == 1);                                     // Late success cannot leak: still owed.
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok && a->outstanding() == 0);
      CHECK(a->stats().deadline_failures == 1); clock.now = 1000; }
    // A join still queued at the deadline is withdrawn: no connection is ever initiated.
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000);
      clock.now = 1000 + kMatchmakingDeadlineMs; a->update();
      CHECK(a->is_first_match_making() == kFlagFailure && drain(*a).empty() && a->outstanding() == 0 && a->stats().joins_withdrawn == 1);
      clock.now = 1000; }
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      CHECK(a->deliver(result(ResultKind::joined, a->generation())) == Status::ok && roster(*a).count == 1);
      clock.now = 1000 + kMatchmakingDeadlineMs; a->update();
      CHECK(a->is_first_match_making() == kFlagSuccess && roster(*a).count == 1 && a->stats().deadline_failures == 0); clock.now = 1000; }   // Stage 4D.3D: solo join is matched.
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      clock.now = 1000 + kMatchmakingDeadlineMs;
      CHECK(a->deliver(result(ResultKind::joined, a->generation(), {kPeerA})) == Status::stale_generation);
      CHECK(a->is_first_match_making() == kFlagFailure && drain(*a).size() == 1); clock.now = 1000; }
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      CHECK(a->deliver(result(ResultKind::joined, a->generation(), {kPeerA})) == Status::ok);
      clock.now = 1000 + 10 * kMatchmakingDeadlineMs; CHECK(a->update() == kUpdateOk && a->is_first_match_making() == kFlagSuccess); clock.now = 1000; }
    { auto a = mhnet_adapter(cfg, clock); clock.now = 50000; enter(*a, 24000); drain(*a);
      clock.now = 40000; a->update(); CHECK(a->is_first_match_making() == kFlagPending); clock.now = 1000; }
}

// E: terminal-result producer contract.
void terminal_results() {
    FakeClock clock; FakeConfig cfg;
    // failed = join failed and resources already released: slot freed, no leave owed.
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      BackendResult f = result(ResultKind::failed, a->generation()); f.status = Status::refused;
      CHECK(a->deliver(f) == Status::ok && a->is_first_match_making() == kFlagFailure && a->attempt_state() == AttemptState::failed);
      CHECK(drain(*a).empty() && a->outstanding() == 0);
      CHECK(a->deliver(result(ResultKind::joined, a->generation(), {kPeerA})) == Status::stale_generation); }
    // lost while joining = failure that still holds resources: leave owed until closed.
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok && a->is_first_match_making() == kFlagFailure);
      auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave && a->outstanding() == 1);
      CHECK(a->deliver(result(ResultKind::closed, c[0].generation)) == Status::ok && a->outstanding() == 0); }
    // lost while matched: persistent 10000 (§34), leave owed, closed retires.
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      CHECK(a->deliver(result(ResultKind::joined, a->generation(), {kPeerA})) == Status::ok);
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok);
      CHECK(a->update() == kUpdateConnectionLost && a->update() == kUpdateConnectionLost && a->match_online());
      CHECK(drain(*a).size() == 1 && a->outstanding() == 1);
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok && a->outstanding() == 0); }
    // closed while matched (owner already released everything): persistent 10000, nothing owed.
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      CHECK(a->deliver(result(ResultKind::joined, a->generation(), {kPeerA})) == Status::ok);
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok);
      CHECK(a->update() == kUpdateConnectionLost && a->update() == kUpdateConnectionLost);
      CHECK(a->match_online() && roster(*a).count == 1 && !a->matching_flg() && drain(*a).empty() && a->outstanding() == 0); }   // §33: alias kept.
    // Generation isolation: terminal results for an old generation retire it without touching
    // the current attempt; joined/roster for it are stale; unknown generations are stale.
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); const auto g1 = a->generation(); drain(*a);
      a->match_end(); enter(*a, 24000); const auto g2 = a->generation(); CHECK(g2 == g1 + 1);
      CHECK(a->deliver(result(ResultKind::joined, g1, {kPeerA})) == Status::stale_generation);
      auto c = drain(*a); CHECK(c.size() == 2 && c[0].kind == CommandKind::leave && c[0].generation == g1 && c[1].kind == CommandKind::join);
      CHECK(a->deliver(result(ResultKind::closed, g1)) == Status::ok);
      CHECK(a->is_first_match_making() == kFlagPending && a->attempt_state() == AttemptState::pending && a->outstanding() == 1);
      CHECK(a->deliver(result(ResultKind::closed, g1)) == Status::stale_generation);       // Already retired.
      CHECK(a->deliver(result(ResultKind::joined, g2 + 7, {kPeerA})) == Status::stale_generation);
      CHECK(a->deliver(result(ResultKind::joined, g2, {kPeerA})) == Status::ok); }
    { FakeConfig miss; miss.status = ConfigStatus::missing; Adapter p(miss, clock); p.authenticate_player();
      CHECK(p.deliver(result(ResultKind::joined, 0, {kPeerA})) == Status::stale_generation); }
}

// A: cleanup is never dropped; saturation is refused at entry, never by losing a leave.
void guaranteed_cleanup() {
    FakeClock clock; FakeConfig cfg;
    enum Reach { queued, pending, joined_alone, matched };
    for (Reach reach : {queued, pending, joined_alone, matched}) {
        auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); const auto gen = a->generation();
        if (reach != queued) CHECK(drain(*a).size() == 1);
        if (reach == joined_alone) CHECK(a->deliver(result(ResultKind::joined, gen)) == Status::ok);
        if (reach == matched) CHECK(a->deliver(result(ResultKind::joined, gen, {kPeerA})) == Status::ok);
        a->match_end();
        if (reach == queued) {                                            // Withdrawn, never started.
            CHECK(drain(*a).empty() && a->outstanding() == 0 && a->stats().joins_withdrawn == 1);
            continue;
        }
        CHECK(a->outstanding() == 1);
        // A late success after cancellation is ignored for the game but keeps the slot owed.
        CHECK(a->deliver(result(ResultKind::joined, gen, {kPeerA})) == Status::stale_generation && a->outstanding() == 1);
        auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave && c[0].generation == gen);
        CHECK(drain(*a).empty() && a->outstanding() == 1);                // Leave handed out once.
        CHECK(a->deliver(result(ResultKind::roster, gen, {kPeerA})) == Status::stale_generation && a->outstanding() == 1);
        CHECK(a->deliver(result(ResultKind::closed, gen)) == Status::ok && a->outstanding() == 0);
    }
    // Saturation with an unresponsive owner, for pending, joined-waiting and matched attempts:
    // every accepted join stays owed; the fifth entry is refused (no join issued); after the
    // owner confirms, capacity returns.
    for (Reach reach : {pending, joined_alone, matched}) {
        auto a = mhnet_adapter(cfg, clock);
        std::vector<std::uint64_t> accepted; std::vector<std::uint64_t> leaves;
        for (std::size_t i = 0; i < Adapter::kLedgerCapacity; ++i) {
            enter(*a, 24000); const auto gen = a->generation(); accepted.push_back(gen);
            CHECK(a->is_first_match_making() == kFlagPending);
            std::size_t joins = 0;
            for (const auto& c : drain(*a)) { if (c.kind == CommandKind::join) { ++joins; CHECK(c.generation == gen); } else leaves.push_back(c.generation); }
            CHECK(joins == 1);
            if (reach == joined_alone) CHECK(a->deliver(result(ResultKind::joined, gen)) == Status::ok);
            if (reach == matched) CHECK(a->deliver(result(ResultKind::joined, gen, {kPeerA})) == Status::ok);
            a->match_end();
        }
        CHECK(a->outstanding() == Adapter::kLedgerCapacity);
        for (const auto& c : drain(*a)) { CHECK(c.kind == CommandKind::leave); leaves.push_back(c.generation); }
        CHECK(leaves == accepted);                                       // Every accepted join gets its leave.
        CHECK(all_slots(*a, SlotState::leave_sent));
        enter(*a, 24000);                                                // Fifth: refused, not dropped.
        CHECK(a->is_first_match_making() == kFlagFailure && a->attempt_state() == AttemptState::refused);
        CHECK(drain(*a).empty() && a->stats().ledger_full == 1 && a->outstanding() == Adapter::kLedgerCapacity);
        for (const auto gen : accepted) CHECK(a->deliver(result(ResultKind::closed, gen)) == Status::ok);
        CHECK(a->outstanding() == 0 && all_slots(*a, SlotState::free) && a->stats().retirements == Adapter::kLedgerCapacity);
        enter(*a, 24000); CHECK(a->is_first_match_making() == kFlagPending && drain(*a).size() == 1);
    }
    // Leaves are handed out before joins (cleanup first).
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a); a->match_end(); enter(*a, 24000);
      auto c = drain(*a); CHECK(c.size() == 2 && c[0].kind == CommandKind::leave && c[1].kind == CommandKind::join); }
}

// B: the forced-disconnect notification belongs to one generation.
void forced_notification_scope() {
    FakeClock clock; FakeConfig cfg;
    auto matched_attempt = [&](Adapter& a) { enter(a, 24000); drain(a); CHECK(a.deliver(result(ResultKind::joined, a.generation(), {kPeerA})) == Status::ok); };
    // Reproduction: A closed, reset without consuming update, B starts, update: no -10000.
    { auto a = mhnet_adapter(cfg, clock); matched_attempt(*a);
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok);
      a->match_end(); enter(*a, 24000); CHECK(a->update() == kUpdateOk); CHECK(a->update() == kUpdateOk); }
    // Without the reset: a new entry also clears it.
    { auto a = mhnet_adapter(cfg, clock); matched_attempt(*a);
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok);
      enter(*a, 24000); CHECK(a->update() == kUpdateOk); }
    // Restart and refusal clear it too.
    { auto a = mhnet_adapter(cfg, clock); matched_attempt(*a);
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok);
      a->set_match_proc(kProcRestart); CHECK(a->update() == kUpdateOk); }   // §34: matchOnline kept, error cleared.
    { auto a = mhnet_adapter(cfg, clock); matched_attempt(*a);
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok);
      a->set_match_online(true); enter(*a, 12345); CHECK(a->update() == kUpdateOk); }
    // §34: a session loss reports positive 10000 on every call until the game resets.
    { auto a = mhnet_adapter(cfg, clock); matched_attempt(*a);
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok);
      CHECK(a->update() == kUpdateConnectionLost && a->update() == kUpdateConnectionLost && a->update() == kUpdateConnectionLost); }
    // Repeated forced events: a second force without a session, or a duplicate terminal result,
    // creates no second notification.
    { auto a = mhnet_adapter(cfg, clock); matched_attempt(*a);
      a->set_force_disconnect_flg(true);
      CHECK(a->update() == kUpdateForcedDisconnect);
      a->set_force_disconnect_flg(true); a->set_force_disconnect_flg(false); a->set_force_disconnect_flg(true);
      CHECK(a->update() == kUpdateOffline); confirm_leaves(*a);
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::stale_generation && a->update() == kUpdateOffline); }
    // A plain cancellation (force NO) is not a forced disconnect.
    { auto a = mhnet_adapter(cfg, clock); matched_attempt(*a); cancel_wrapper(*a, false);
      CHECK(a->update() == kUpdateOk && a->match_online()); a->match_end(); CHECK(a->update() == kUpdateOffline); }
}

void cancellation_everywhere() {
    FakeClock clock; FakeConfig cfg;
    enum Reach { pending, joined_alone, matched };
    for (Reach reach : {pending, joined_alone, matched}) {
        for (int how = 0; how < 5; ++how) {
            auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); const auto gen = a->generation(); drain(*a);
            if (reach != pending) CHECK(a->deliver(result(ResultKind::joined, gen, reach == matched ? std::initializer_list<MacAddress>{kPeerA} : std::initializer_list<MacAddress>{})) == Status::ok);
            a->set_first_match_making_flg(reach == matched ? kFlagSuccess : kFlagPending);
            switch (how) {
            case 0: a->match_end(); break;
            case 1: a->init_match_making(); break;
            case 2: cancel_wrapper(*a, false); break;
            case 3: cancel_wrapper(*a, true); break;                    // Background path (force).
            case 4: a->set_force_disconnect_flg(true); break;
            }
            auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave && c[0].generation == gen);
            CHECK(a->attempt_state() == AttemptState::idle && roster(*a).count == 0 && !a->matching_flg());
            CHECK(a->deliver(result(ResultKind::roster, gen, {kPeerA})) == Status::stale_generation);
            if (how == 0 || how == 1) {                                   // CONFIRMED initMatchMaking values.
                CHECK(!a->match_online() && a->is_first_match_making() == kFlagPending && a->update() == kUpdateOffline);
            }
            if (how == 2) { CHECK(a->is_first_match_making() == kFlagCancelled && a->match_online() && a->update() == kUpdateOk); }
            if (how == 3 || how == 4) {                                   // D1: final state after background force.
                CHECK(!a->match_online() && a->update() == kUpdateForcedDisconnect && a->update() == kUpdateOffline);
                a->set_match_proc(0); CHECK(roster(*a).count == 0);
            }
            a->match_cancel(); a->match_end(); CHECK(drain(*a).empty());   // Idempotent.
            CHECK(a->deliver(result(ResultKind::closed, gen)) == Status::ok && a->outstanding() == 0);
        }
    }
    { auto a = mhnet_adapter(cfg, clock); a->match_end(); cancel_wrapper(*a, true); CHECK(drain(*a).empty());
      CHECK(a->update() == kUpdateOffline);                             // No forced value without a session.
      enter(*a, 12345); a->match_cancel(); CHECK(drain(*a).empty()); }
}

void reset_flag_semantics() {
    // D2: initMatchMaking writes first flag 0 (CONFIRMED 0x100452AC8); matchEnd leads there.
    FakeClock clock; FakeConfig cfg; auto a = mhnet_adapter(cfg, clock);
    enter(*a, 12345); CHECK(a->is_first_match_making() == kFlagFailure);
    a->match_end(); CHECK(a->is_first_match_making() == kFlagPending && a->update() == kUpdateOffline);
    enter(*a, 24000); drain(*a); CHECK(a->deliver(result(ResultKind::joined, a->generation(), {kPeerA})) == Status::ok);
    CHECK(a->is_first_match_making() == kFlagSuccess);
    a->init_match_making(); CHECK(a->is_first_match_making() == kFlagPending);
}

void repeated_cycles() {
    FakeClock clock; FakeConfig cfg; auto a = mhnet_adapter(cfg, clock);
    for (int cycle = 0; cycle < 200; ++cycle) {
        enter(*a, 24000); const auto gen = a->generation();
        auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::join && c[0].generation == gen);
        CHECK(a->deliver(result(ResultKind::joined, gen, {kPeerA})) == Status::ok && a->is_first_match_making() == kFlagSuccess);
        a->match_end(); c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave);
        CHECK(a->deliver(result(ResultKind::closed, gen)) == Status::ok);
        CHECK(roster(*a).count == 0 && a->update() == kUpdateOffline && a->outstanding() == 0);
    }
    const auto s = a->stats();
    CHECK(a->generation() == 200 && s.joins_issued == 200 && s.leaves_issued == 200 && s.retirements == 200 && s.ledger_full == 0);
}

void unsupported_transport() {
    FakeClock clock; FakeConfig cfg; auto a = mhnet_adapter(cfg, clock);
    CHECK(a->tcp_open() == -1 && a->tcp_listen() == -1);
    CHECK(a->tcp_connect() == -2 && a->tcp_accept() == -2);
    CHECK(a->tcp_send() == -1 && a->tcp_recv() == -1);
    a->tcp_close(); CHECK(a->stats().tcp_unsupported == 7);
    CHECK(a->udp_open() == 1 && a->udp_open() == 2 && a->udp_close() == 1 && a->udp_close() == 0 && a->udp_close() == 0);
    CHECK(a->send_udp(40) == 0 && a->receive_udp() == 0 && a->stats().udp_dropped == 1);
    CHECK(a->match_making(0) == 0); a->match_additional(); a->disconnect(); CHECK(drain(*a).empty());
}

// D4: the clock is never called under the state lock (a reentrant clock would deadlock).
class ReentrantClock final : public Clock {
public:
    Adapter* adapter{}; std::atomic<std::uint64_t> now{1000}; std::atomic<int> reentries{0};
    std::uint64_t now_ms() noexcept override { if (adapter) { (void)adapter->generation(); ++reentries; } return now.load(); }
};
void clock_outside_lock() {
    FakeConfig cfg; ReentrantClock clock; Adapter a(cfg, clock); clock.adapter = &a; a.authenticate_player();
    enter(a, 24000); a.update(); drain(a);
    CHECK(a.deliver(result(ResultKind::joined, a.generation(), {kPeerA})) == Status::ok);
    CHECK(clock.reentries >= 3);
}

void concurrency() {
    FakeClock clock; FakeConfig cfg; auto a = mhnet_adapter(cfg, clock);
    const std::string local = alias_of(cfg.value.mac);
    std::atomic<bool> stop{false}; std::atomic<int> bad{0};
    std::thread game([&] {
        for (int i = 0; i < 20000 && !stop; ++i) {
            if (i % 50 == 0) enter(*a, 24000);
            a->update(); a->is_first_match_making();
            const auto r = roster(*a); const std::string e0 = entry(r, 0);
            if (r.count > 4 || (e0 != local && e0 != kZero16)) ++bad;
        }
    });
    std::thread main_thread([&] { for (int i = 0; i < 5000 && !stop; ++i) { if (i % 7 == 0) cancel_wrapper(*a, (i % 14) == 0); std::this_thread::yield(); } });
    std::thread background([&] { for (int i = 0; i < 5000 && !stop; ++i) { a->update(); if (i % 11 == 0) a->init_match_making(); } });
    std::thread owner([&] {
        for (int i = 0; i < 20000 && !stop; ++i) {
            Command c;
            while (a->take_command(c)) {
                if (c.kind == CommandKind::join) {
                    a->deliver(result(ResultKind::joined, c.generation));
                    a->deliver(result(ResultKind::roster, c.generation, {kPeerA, kPeerB}));
                    a->deliver(result(ResultKind::roster, c.generation - 1, {kPeerC}));   // Always stale.
                } else {
                    a->deliver(result(ResultKind::closed, c.generation));             // Confirm retirement.
                }
            }
            clock.now += 1;
        }
    });
    game.join(); main_thread.join(); background.join(); stop = true; owner.join();
    CHECK(bad == 0);
    a->match_end();
    // Finish the owner's obligations: every join ever issued gets exactly one terminal result.
    for (int i = 0; i < 4; ++i) {
        Command c;
        while (a->take_command(c)) a->deliver(result(c.kind == CommandKind::leave ? ResultKind::closed : ResultKind::failed, c.generation));
    }
    CHECK(roster(*a).count == 0 && a->outstanding() == 0);
    const auto s = a->stats(); CHECK(s.results_stale > 0 && s.attempts > 0 && s.joins_issued == s.retirements);
}

// G: the deadline is enforced at command extraction, even without update().
void deadline_at_extraction() {
    FakeClock clock; FakeConfig cfg;
    { auto a = mhnet_adapter(cfg, clock); clock.now = 1000; enter(*a, 24000);       // Immediately before.
      clock.now = 1000 + kMatchmakingDeadlineMs - 1;
      auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::join && a->is_first_match_making() == kFlagPending && a->outstanding() == 1);
      clock.now = 1000; }
    { auto a = mhnet_adapter(cfg, clock); clock.now = 1000; enter(*a, 24000);       // Exactly at the deadline.
      clock.now = 1000 + kMatchmakingDeadlineMs;
      CHECK(drain(*a).empty() && a->is_first_match_making() == kFlagFailure && a->outstanding() == 0 && a->stats().joins_withdrawn == 1);
      clock.now = 1000; }
    { auto a = mhnet_adapter(cfg, clock); clock.now = 1000; enter(*a, 24000);       // Audit reproduction (16000 ms).
      clock.now = 16000;
      Command c; CHECK(!a->take_command(c));
      CHECK(a->is_first_match_making() == kFlagFailure && a->outstanding() == 0 && a->stats().joins_issued == 0);
      clock.now = 1000; }
    { auto a = mhnet_adapter(cfg, clock); clock.now = 1000; enter(*a, 24000);       // Already taken, expires at extraction.
      CHECK(drain(*a).size() == 1);
      clock.now = 1000 + kMatchmakingDeadlineMs + 5;
      auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave && c[0].generation == a->generation());
      CHECK(a->is_first_match_making() == kFlagFailure && a->outstanding() == 1);  // Cleanup still owed.
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok && a->outstanding() == 0);
      clock.now = 1000; }
    { auto a = mhnet_adapter(cfg, clock); clock.now = 1000;                         // Owed leaves stay available.
      enter(*a, 24000); const auto g1 = a->generation(); drain(*a); a->match_end();  // g1: leave owed.
      enter(*a, 24000); const auto g2 = a->generation();                             // g2: join queued.
      clock.now = 1000 + kMatchmakingDeadlineMs;                                     // g2 expires before extraction.
      auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave && c[0].generation == g1);
      CHECK(a->is_first_match_making() == kFlagFailure && a->outstanding() == 1);
      CHECK(a->deliver(result(ResultKind::closed, g1)) == Status::ok && a->outstanding() == 0);
      CHECK(a->deliver(result(ResultKind::joined, g2, {kPeerA})) == Status::stale_generation);
      clock.now = 1000; }
}

void join_revalidation() {
    // Stage 4C.2.2: the owner asks immediately before starting an extracted join.
    FakeClock clock; FakeConfig cfg;
    { FakeConfig off; off.status = ConfigStatus::missing; Adapter a(off, clock); a.authenticate_player();
      CHECK(!a.join_wanted(0) && !a.join_wanted(1)); }                               // Pass-through: never.
    { auto a = mhnet_adapter(cfg, clock); clock.now = 1000; enter(*a, 24000); const auto g = a->generation();
      CHECK(!a->join_wanted(g));                                                     // Queued, not handed out.
      CHECK(drain(*a).size() == 1 && a->join_wanted(g) && !a->join_wanted(g + 1) && !a->join_wanted(0));
      clock.now = 1000 + kMatchmakingDeadlineMs - 1; CHECK(a->join_wanted(g));
      clock.now = 1000 + kMatchmakingDeadlineMs; CHECK(!a->join_wanted(g));          // Deadline applied first.
      CHECK(a->is_first_match_making() == kFlagFailure && a->stats().deadline_failures == 1);
      clock.now = 1000 + 2 * kMatchmakingDeadlineMs; CHECK(!a->join_wanted(g));      // Final for that generation.
      auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave);
      CHECK(a->deliver(result(ResultKind::closed, g)) == Status::ok && !a->join_wanted(g)); clock.now = 1000; }
    { auto a = mhnet_adapter(cfg, clock); clock.now = 1000; enter(*a, 24000); const auto g = a->generation(); drain(*a);
      cancel_wrapper(*a, false); CHECK(!a->join_wanted(g));                          // Cancelled.
      enter(*a, 24000); const auto g2 = a->generation(); CHECK(!a->join_wanted(g));
      auto c = drain(*a); CHECK(c.size() == 2 && c[0].kind == CommandKind::leave && c[1].generation == g2 && a->join_wanted(g2));
      CHECK(a->deliver(result(ResultKind::joined, g2)) == Status::ok && !a->join_wanted(g2));   // Already joined: not a start.
      a->match_end(); confirm_leaves(*a); CHECK(a->deliver(result(ResultKind::closed, g)) == Status::ok && a->outstanding() == 0); }
}

void backend_attachment() {
    // Stage 4C.2.2 audit B: at most one backend owner per adapter, ever.
    FakeClock clock; FakeConfig cfg;
    { auto a = mhnet_adapter(cfg, clock); std::size_t n = 99;
      CHECK(!a->backend_attached() && a->attach_backend(n) == Status::ok && n == 0 && a->backend_attached());
      CHECK(a->attach_backend(n) == Status::invalid_state);              // Concurrent second owner.
      a->detach_backend(); CHECK(!a->backend_attached());
      CHECK(a->attach_backend(n) == Status::invalid_state); }            // Replacement owner.
    { auto a = mhnet_adapter(cfg, clock); clock.now = 1000;
      enter(*a, 24000); drain(*a);                                       // Taken by another consumer.
      enter(*a, 24000);                                                  // Previous retired (owed), new queued.
      std::size_t n = 0; CHECK(a->attach_backend(n) == Status::ok && n == 1);   // Queued slots are not counted.
      a->match_end(); confirm_leaves(*a); CHECK(a->outstanding() == 0); }
}

void permanent_disable() {
    // Stage 4C.2.3 audit B: after permanent shutdown no hall entry is queued or issued.
    FakeClock clock; FakeConfig cfg;
    { auto a = mhnet_adapter(cfg, clock); clock.now = 1000;
      enter(*a, 24000); const auto g1 = a->generation(); CHECK(drain(*a).size() == 1);     // Taken.
      a->disable_backend();
      CHECK(a->backend_disabled() && a->is_first_match_making() == kFlagFailure && a->attempt_state() == AttemptState::failed);
      auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave && c[0].generation == g1);   // Still owed.
      CHECK(a->outstanding() == 1);
      for (int i = 0; i < 3; ++i) {
          enter(*a, 24000); CHECK(a->is_first_match_making() == kFlagFailure && a->attempt_state() == AttemptState::refused);
          a->set_match_proc(kProcRestart); CHECK(a->is_first_match_making() == kFlagFailure);
      }
      CHECK(drain(*a).empty() && a->outstanding() == 1 && a->stats().refusals_disabled == 3 && a->generation() == g1 + 6);
      CHECK(a->deliver(result(ResultKind::closed, g1)) == Status::ok && a->outstanding() == 0);
      a->disable_backend(); CHECK(a->backend_disabled() && drain(*a).empty());                // Repeated: no effect.
      CHECK(a->update() == kUpdateOk || a->update() == kUpdateOffline); }
    { auto a = mhnet_adapter(cfg, clock); clock.now = 1000;
      enter(*a, 24000); a->disable_backend();                                                 // Queued: withdrawn.
      CHECK(drain(*a).empty() && a->outstanding() == 0 && a->stats().joins_withdrawn == 1); }
    { FakeConfig off; off.status = ConfigStatus::missing; Adapter a(off, clock); a.authenticate_player();
      a.disable_backend(); a.set_match_proc(kProcStart); CHECK(drain(a).empty() && a.stats().refusals_disabled == 0); }
}

// §33: unexpected PRO session loss keeps the local alias in roster entry 0 (count 1), so the
// game's requestEnterLobby (0x10022A668 -> 0x10000F560) never copies a zero local alias into
// 0x1007558CC. Remotes, session state and transport resources clear normally; the game's own
// resets still clear entry 0.
struct GameHall {   // Model of the original copy and Felyne predicate (0x10022DD34); not MHNet code.
    std::string local_alias = kZero16;
    struct Record { std::string identity = kZero16, partner = kZero16; std::uint16_t item{}; };
    std::vector<Record> records;
    void request_enter_lobby(Adapter& a) {
        local_alias = entry(roster(a), 0);                      // Entry 0 -> 0x1007558CC.
        records.assign(1, Record{});                            // Table bzero; own record.
        records[0].identity = local_alias;
    }
    bool felyne_offer_from(std::size_t i) const { return records[i].partner == local_alias && records[i].item == 0; }
};
void disconnect_identity() {
    FakeClock clock; FakeConfig cfg; const std::string local = alias_of(cfg.value.mac);
    auto matched = [&](Adapter& a, std::initializer_list<MacAddress> peers) {
        enter(a, 24000); drain(a); CHECK(a.deliver(result(ResultKind::joined, a.generation(), peers)) == Status::ok);
        CHECK(a.matching_flg() && a.is_first_match_making() == kFlagSuccess);
    };
    auto kept_only = [&](Adapter& a) {
        auto r = roster(a); CHECK(r.count == 1 && entry(r, 0) == local);
        for (int i = 1; i < 4; ++i) CHECK(entry(r, i) == kZero16);
        CHECK(!a.matching_flg() && a.match_online() && a.attempt_state() == AttemptState::idle);   // §34.
    };
    // Unexpected server loss while in the hall (lost, then the owner's confirmed close).
    { auto a = mhnet_adapter(cfg, clock); matched(*a, {kPeerA, kPeerB});
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok);
      kept_only(*a); CHECK(a->stats().identity_preserved == 1);
      CHECK(a->update() == kUpdateConnectionLost && a->update() == kUpdateConnectionLost);
      auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::leave);   // Transport released normally.
      CHECK(a->deliver(result(ResultKind::closed, c[0].generation)) == Status::ok && a->outstanding() == 0);
      kept_only(*a); CHECK(a->stats().identity_preserved == 1);
      CHECK(a->deliver(result(ResultKind::roster, c[0].generation, {kPeerA})) == Status::stale_generation);
      kept_only(*a);
      CHECK(a->delete_player(alias_of(kPeerA).c_str(), DeleteCaller::quest_status).outcome == DeleteOutcome::not_listed); kept_only(*a);           // No remote to delete.
      a->delete_all_player_person(); kept_only(*a); }
    // Unexpected loss during a quest (the session is the same; the game stays IN_QUEST).
    { auto a = mhnet_adapter(cfg, clock); matched(*a, {kPeerA});
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok);  // Owner already released.
      kept_only(*a); CHECK(a->update() == kUpdateConnectionLost && drain(*a).empty() && a->outstanding() == 0); }
    // Empty-hall session (§28) lost: identity kept the same way.
    { auto a = mhnet_adapter(cfg, clock); matched(*a, {});
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok); kept_only(*a); confirm_leaves(*a); }
    // Returning to the hall and repeated disconnected hall entry: every copy sees the local alias,
    // and the own record is never a Felyne offer to itself.
    { auto a = mhnet_adapter(cfg, clock); matched(*a, {kPeerA});
      GameHall hall; hall.request_enter_lobby(*a); CHECK(hall.local_alias == local && !hall.felyne_offer_from(0));
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok); confirm_leaves(*a);
      CHECK(a->update() == kUpdateConnectionLost);
      for (int i = 0; i < 5; ++i) {
          hall.request_enter_lobby(*a);
          CHECK(hall.local_alias == local && hall.records[0].identity == local && !hall.felyne_offer_from(0));
          CHECK(a->update() == kUpdateConnectionLost && !a->matching_flg() && drain(*a).empty());
      }
      CHECK(a->stats().identity_preserved == 1 && a->stats().roster_reads_outside_session >= 5); }
    // Regression model: without preservation (zero entry 0) the original predicate fires on self.
    { GameHall hall; hall.records.assign(1, GameHall::Record{}); CHECK(hall.felyne_offer_from(0)); }
    // Reconnection and discovery of remote hunters after a loss.
    { auto a = mhnet_adapter(cfg, clock); matched(*a, {kPeerA});
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok); confirm_leaves(*a);
      CHECK(a->update() == kUpdateConnectionLost);
      a->match_end(); CHECK(roster(*a).count == 0 && entry(roster(*a), 0) == kZero16);   // Game's own reset.
      enter(*a, 24000); const auto gen = a->generation();
      auto c = drain(*a); CHECK(c.size() == 1 && c[0].kind == CommandKind::join && c[0].generation == gen);
      CHECK(roster(*a).count == 0 && a->update() == kUpdateOk);                     // Pending: no identity yet.
      CHECK(a->deliver(result(ResultKind::joined, gen, {kPeerB})) == Status::ok);
      CHECK(a->deliver(result(ResultKind::roster, gen, {kPeerB, kPeerC})) == Status::ok);
      auto r = roster(*a); CHECK(r.count == 3 && entry(r, 0) == local && entry(r, 1) == alias_of(kPeerB) && entry(r, 2) == alias_of(kPeerC));
      CHECK(a->matching_flg() && a->update() == kUpdateOk); }
    // A new entry without the game's reset also starts from a clean roster.
    { auto a = mhnet_adapter(cfg, clock); matched(*a, {kPeerA});
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok);
      enter(*a, 24000); CHECK(roster(*a).count == 0 && a->update() == kUpdateOk); drain(*a); }
    // Explicit reset and sign-out paths still clear entry 0, before and after a loss.
    for (int how = 0; how < 5; ++how) {
        auto a = mhnet_adapter(cfg, clock); matched(*a, {kPeerA});
        CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok); confirm_leaves(*a); kept_only(*a);
        switch (how) {
        case 0: a->match_end(); break;
        case 1: a->init_match_making(); break;
        case 2: cancel_wrapper(*a, false); break;
        case 3: cancel_wrapper(*a, true); break;
        case 4: a->set_match_proc(kProcRestart); break;
        }
        auto r = roster(*a); CHECK(r.count == 0); for (int i = 0; i < 4; ++i) CHECK(entry(r, i) == kZero16);
        CHECK(drain(*a).empty() && a->outstanding() == 0);
    }
    // Failures before a session never invent an identity.
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok && roster(*a).count == 0);
      CHECK(a->stats().identity_preserved == 0); confirm_leaves(*a); }
}

// §34: an unexpected session loss keeps matchOnline and reports positive 10000 on every update
// until the game's own lifecycle clears it, as the original does for lost connectivity
// (0x100454684). -10000 stays reserved for setForceDisconnectFlg (background, 0x100351DD8).
struct LobbyNetModel {   // Original consumer 0x100228AF8: only positive results act.
    bool error = false;  // LobbyNet +0x2108 (communication error, latched until lobby close).
    void poll(Adapter& a) { const int v = a.update(); if (v > 0 && v != 10001) error = true; else if (v == 10001) error = false; }
};
int background_loop(Adapter& a, int limit) {   // Original 0x100351DD8: poll until -10000.
    for (int i = 0; i < limit; ++i) if (a.update() == kUpdateForcedDisconnect) return i;
    return -1;
}
void connection_loss_reporting() {
    FakeClock clock; FakeConfig cfg; const std::string local = alias_of(cfg.value.mac);
    auto matched = [&](Adapter& a) { enter(a, 24000); drain(a); CHECK(a.deliver(result(ResultKind::joined, a.generation(), {kPeerA})) == Status::ok); };
    // Loss inside the hall (lost) and during a quest (closed): persistent positive 10000,
    // matchOnline kept, no connection, §33 identity kept, transport released normally.
    for (ResultKind kind : {ResultKind::lost, ResultKind::closed}) {
        auto a = mhnet_adapter(cfg, clock); matched(*a);
        CHECK(a->deliver(result(kind, a->generation())) == Status::ok);
        for (int i = 0; i < 50; ++i) CHECK(a->update() == kUpdateConnectionLost);
        CHECK(a->match_online() && !a->matching_flg() && a->attempt_state() == AttemptState::idle);
        auto r = roster(*a); CHECK(r.count == 1 && entry(r, 0) == local && entry(r, 1) == kZero16);
        confirm_leaves(*a); CHECK(a->outstanding() == 0 && a->update() == kUpdateConnectionLost);
        CHECK(a->stats().connection_losses == 1 && a->stats().connection_lost_reports == 51);
        LobbyNetModel lobby; lobby.poll(*a); CHECK(lobby.error);   // Original handler engages.
    }
    // The previous behaviour (-10000 then -1) never reaches the original LobbyNet handler.
    { FakeConfig c2; auto a = mhnet_adapter(c2, clock); matched(*a); a->set_force_disconnect_flg(true);
      LobbyNetModel lobby; lobby.poll(*a); lobby.poll(*a); CHECK(!lobby.error); }
    // Original exit: net state 2 calls matchEnd and polls matchOnline to 0 (0x100218118);
    // initMatchMaking likewise. Afterwards -1, no stale error, no -10000.
    for (int how = 0; how < 2; ++how) {
        auto a = mhnet_adapter(cfg, clock); matched(*a);
        CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok && a->update() == kUpdateConnectionLost);
        if (how == 0) a->match_end(); else a->init_match_making();
        CHECK(!a->match_online() && a->update() == kUpdateOffline && a->update() == kUpdateOffline && roster(*a).count == 0);
        a->set_force_disconnect_flg(true); CHECK(a->update() == kUpdateOffline);   // Original: matchOnline 0 gate.
    }
    // A plain cancel (force NO) clears the error without a forced result.
    { auto a = mhnet_adapter(cfg, clock); matched(*a);
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok);
      cancel_wrapper(*a, false); CHECK(a->update() == kUpdateOk && a->update() == kUpdateOk && roster(*a).count == 0); }
    // Backgrounding after a loss: the cancel wrapper with force YES completes the original
    // background loop with -10000 once (states 29 -> 31 with matchOnline kept), then -1.
    { auto a = mhnet_adapter(cfg, clock); matched(*a);
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok && a->update() == kUpdateConnectionLost);
      cancel_wrapper(*a, true);
      CHECK(background_loop(*a, 10) == 0 && a->update() == kUpdateOffline && !a->match_online());
      confirm_leaves(*a); CHECK(a->outstanding() == 0 && roster(*a).count == 0); }
    // Background force without any loss is unchanged: -10000 once, never 10000.
    { auto a = mhnet_adapter(cfg, clock); matched(*a); cancel_wrapper(*a, true);
      CHECK(a->update() == kUpdateForcedDisconnect && a->update() == kUpdateOffline && a->stats().connection_losses == 0); confirm_leaves(*a); }
    // Reconnection and normal hall entry after a loss.
    { auto a = mhnet_adapter(cfg, clock); matched(*a);
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok); confirm_leaves(*a);
      a->match_end(); enter(*a, 24000); const auto gen = a->generation();
      CHECK(a->update() == kUpdateOk && drain(*a).size() == 1);
      CHECK(a->deliver(result(ResultKind::joined, gen, {kPeerB})) == Status::ok);
      auto r = roster(*a); CHECK(r.count == 2 && entry(r, 0) == local && entry(r, 1) == alias_of(kPeerB));
      CHECK(a->matching_flg() && a->update() == kUpdateOk); }
    // A new entry without matchEnd also clears the error.
    { auto a = mhnet_adapter(cfg, clock); matched(*a);
      CHECK(a->deliver(result(ResultKind::closed, a->generation())) == Status::ok);
      enter(*a, 24000); CHECK(a->update() == kUpdateOk); drain(*a); }
    // A failed join (no established session) is not a connection loss.
    { auto a = mhnet_adapter(cfg, clock); enter(*a, 24000); drain(*a);
      CHECK(a->deliver(result(ResultKind::lost, a->generation())) == Status::ok);
      CHECK(a->update() == kUpdateOk && a->stats().connection_losses == 0); confirm_leaves(*a); }
}

void suite() {
    mode_selection(); single_flight_initialization(); hall_mapping(); solo_join_success(); roster_integrity();
    native_roster_contract(); deadline_boundaries(); terminal_results(); guaranteed_cleanup(); forced_notification_scope();
    cancellation_everywhere(); reset_flag_semantics(); repeated_cycles(); unsupported_transport(); clock_outside_lock(); deadline_at_extraction(); join_revalidation(); backend_attachment(); permanent_disable(); disconnect_identity(); connection_loss_reporting(); concurrency();
}
}
int main() { return test::run("native_adapter", suite); }
