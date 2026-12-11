#include "mhnet/registration_diagnostic.hpp"
#include "mhnet/native_adapter.hpp"
#include "mhnet/native_receive_fidelity.hpp"
#include "mhnet/native_lobby.hpp"
#include <limits>

#include <algorithm>
#include <cstring>

namespace mhnet::native {
Adapter::Adapter(ConfigSource& config, Clock& clock) noexcept : config_source_(config), clock_(clock) {}

ConfigStatus Adapter::config_status() const { std::lock_guard<std::mutex> l(state_mutex_); return config_status_; }
NativeConfig Adapter::config() const { std::lock_guard<std::mutex> l(state_mutex_); return config_; }
AttemptState Adapter::attempt_state() const { std::lock_guard<std::mutex> l(state_mutex_); return attempt_; }
std::uint64_t Adapter::generation() const { std::lock_guard<std::mutex> l(state_mutex_); return generation_; }
AdapterStats Adapter::stats() const { std::lock_guard<std::mutex> l(state_mutex_); return stats_; }
std::array<LedgerEntry, Adapter::kLedgerCapacity> Adapter::ledger() const { std::lock_guard<std::mutex> l(state_mutex_); return ledger_; }
std::size_t Adapter::outstanding() const {
    std::lock_guard<std::mutex> l(state_mutex_);
    return static_cast<std::size_t>(std::count_if(ledger_.begin(), ledger_.end(), [](const LedgerEntry& e) { return e.state != SlotState::free; }));
}

// ---------------------------------------------------------------- mode (single flight)
void Adapter::authenticate_player() {
    std::lock_guard<std::mutex> init(init_mutex_);        // Serializes the one load; not state_mutex_.
    if (mode() != BackendMode::undecided) return;
    resolving_.store(true);
    NativeConfig loaded{};
    ConfigStatus status = ConfigStatus::io_error;
    try { status = config_source_.load(loaded); } catch (...) { status = ConfigStatus::io_error; }
    NativePeerAlias alias{};
    const bool usable = status == ConfigStatus::ok && encode_unicast(loaded.mac, alias) == Status::ok;
    {
        std::lock_guard<std::mutex> l(state_mutex_);
        ++stats_.config_loads;
        config_status_ = status == ConfigStatus::ok && !usable ? ConfigStatus::invalid_mac : status;
        if (usable) { config_ = loaded; local_alias_ = alias; }
    }
    mode_.store(static_cast<std::uint8_t>(usable ? BackendMode::mhnet : BackendMode::pass_through));
    resolving_.store(false);
}

bool Adapter::forward_to_original() const {
    const auto m = mode();
    if (m != BackendMode::undecided) return m != BackendMode::mhnet;
    if (resolving_.load()) {                               // Wait for the in-flight decision.
        std::lock_guard<std::mutex> init(init_mutex_);
    }
    return mode() != BackendMode::mhnet;
}

bool Adapter::authenticated() const { return mode() == BackendMode::mhnet; }
bool Adapter::is_authenticate_player() const { return authenticated(); }

// ---------------------------------------------------------------- plain game state
bool Adapter::apply_idle_settings(const NativeConfig& settings) {
    std::lock_guard<std::mutex> l(state_mutex_);
    if (mode() != BackendMode::mhnet || active_locked() ||
        std::any_of(ledger_.begin(), ledger_.end(), [](const LedgerEntry& e) { return e.state != SlotState::free; })) return false;
    config_.profile = settings.profile; config_.lan = settings.lan; config_.hall = settings.hall;
    return true;
}
void Adapter::set_player_group(std::uint32_t group) { std::lock_guard<std::mutex> l(state_mutex_); group_ = group; }
void Adapter::set_match_online(bool online) { std::lock_guard<std::mutex> l(state_mutex_); online_ = online; }
bool Adapter::match_online() const { std::lock_guard<std::mutex> l(state_mutex_); return online_; }
void Adapter::set_first_match_making_flg(int flag) { std::lock_guard<std::mutex> l(state_mutex_); first_flag_ = flag; }
int Adapter::is_first_match_making() const { std::lock_guard<std::mutex> l(state_mutex_); return first_flag_; }
bool Adapter::matching_flg() const { std::lock_guard<std::mutex> l(state_mutex_); return attempt_ == AttemptState::matched; }

// ---------------------------------------------------------------- ledger
bool Adapter::active_locked() const {
    return attempt_ == AttemptState::pending || attempt_ == AttemptState::joined_waiting || attempt_ == AttemptState::matched;
}
LedgerEntry* Adapter::slot_locked(std::uint64_t generation) {
    for (auto& e : ledger_) if (e.state != SlotState::free && e.generation == generation) return &e;
    return nullptr;
}
void Adapter::retire_locked(std::uint64_t generation) {
    auto* e = slot_locked(generation);
    if (!e) return;
    if (e->state == SlotState::queued) { *e = LedgerEntry{}; ++stats_.joins_withdrawn; return; }  // Never started.
    if (e->state == SlotState::taken) e->state = SlotState::retire_requested;                       // Leave owed.
}
bool Adapter::take_command(Command& out) {
    const std::uint64_t now = clock_.now_ms();               // Clock read outside the lock.
    std::lock_guard<std::mutex> l(state_mutex_);
    // Enforce the matchmaking deadline before extraction: an expired queued join is withdrawn
    // (never issued); an expired taken join becomes an owed leave, issued below.
    if (mode() == BackendMode::mhnet) check_deadline_locked(now);
    for (auto& e : ledger_) if (e.state == SlotState::retire_requested) {
        e.state = SlotState::leave_sent; out = Command{CommandKind::leave, e.generation, {}}; ++stats_.leaves_issued; return true;
    }
    for (auto& e : ledger_) if (e.state == SlotState::queued) {
        e.state = SlotState::taken; out = Command{CommandKind::join, e.generation, e.room}; ++stats_.joins_issued; return true;
    }
    return false;
}

bool Adapter::resolve_peer(const NativePeerAlias& alias, PeerTicket& out) const {
    MacAddress mac{};
    if (decode_unicast(alias, mac) != Status::ok) return false;
    return resolve_peer(mac, out);
}
bool Adapter::resolve_peer(const MacAddress& mac, PeerTicket& out) const {
    std::lock_guard<std::mutex> l(state_mutex_);
    if (mode() != BackendMode::mhnet || attempt_ != AttemptState::matched) return false;
    for (std::size_t i = 0; i < backend_peer_count_; ++i) if (backend_peers_[i].mac == mac) {
        out = PeerTicket{generation_, backend_peers_[i].incarnation, mac, false}; return true;
    }
    return false;
}
bool Adapter::broadcast_ticket(PeerTicket& out) const {
    std::lock_guard<std::mutex> l(state_mutex_);
    if (mode() != BackendMode::mhnet || attempt_ != AttemptState::matched) return false;
    out = PeerTicket{generation_, 0, kBroadcastMac, true}; return true;
}
bool Adapter::ticket_valid(const PeerTicket& t) const {
    std::lock_guard<std::mutex> l(state_mutex_);
    return ticket_valid_locked(t);
}
bool Adapter::ticket_valid_locked(const PeerTicket& t) const {
    if (mode() != BackendMode::mhnet || attempt_ != AttemptState::matched || t.generation != generation_) return false;
    if (t.broadcast) return true;
    for (std::size_t i = 0; i < backend_peer_count_; ++i)
        if (backend_peers_[i].mac == t.mac) return backend_peers_[i].incarnation == t.incarnation;
    return false;
}
std::uint32_t Adapter::udp_open_count() const {
    std::lock_guard<std::mutex> l(state_mutex_);
    return udp_refs_ > 0 ? static_cast<std::uint32_t>(udp_refs_) : 0;
}

std::uint32_t Adapter::roster_count() const { std::lock_guard<std::mutex> l(state_mutex_); return roster_.count; }

bool Adapter::join_wanted(std::uint64_t generation) {
    const std::uint64_t now = clock_.now_ms();               // Clock read outside the lock.
    std::lock_guard<std::mutex> l(state_mutex_);
    if (mode() != BackendMode::mhnet) return false;
    check_deadline_locked(now);
    const auto* e = slot_locked(generation);
    return e && e->state == SlotState::taken && generation == generation_ && attempt_ == AttemptState::pending;
}

Status Adapter::attach_backend(std::size_t& unretired) {
    std::lock_guard<std::mutex> l(state_mutex_);
    if (backend_ever_attached_) return Status::invalid_state;
    backend_ever_attached_ = backend_attached_ = true;
    unretired = 0;
    for (const auto& e : ledger_) if (e.state != SlotState::free && e.state != SlotState::queued) ++unretired;
    return Status::ok;
}
void Adapter::detach_backend() { std::lock_guard<std::mutex> l(state_mutex_); backend_attached_ = false; }
void Adapter::disable_backend() {
    std::lock_guard<std::mutex> l(state_mutex_);
    backend_disabled_ = true;
    invalidate_receive_locked();
    if (attempt_ == AttemptState::pending || attempt_ == AttemptState::joined_waiting) {
        retire_locked(generation_);                         // Queued: withdrawn; taken: leave stays owed.
        attempt_ = AttemptState::failed; first_flag_ = kFlagFailure; clear_roster_locked();
    }
}
bool Adapter::backend_disabled() const { std::lock_guard<std::mutex> l(state_mutex_); return backend_disabled_; }
bool Adapter::backend_attached() const { std::lock_guard<std::mutex> l(state_mutex_); return backend_attached_; }

void Adapter::clear_roster_locked() {
    invalidate_receive_locked();
    std::memset(&roster_, 0, sizeof(roster_));       // Alias and remotes cleared; count 0.
    session_active_ = false;
    presence_ = {};
    backend_peers_ = {}; backend_peer_count_ = 0;    // Every incarnation ends with the session.
}
void Adapter::end_attempt_locked() {
    if (active_locked()) retire_locked(generation_);
    if (attempt_ != AttemptState::idle) attempt_ = AttemptState::idle;
    connection_lost_ = false;                         // §34: the game's lifecycle ends the error.
    clear_roster_locked();
}
void Adapter::reset_game_state_locked() {
    // CONFIRMED initMatchMaking (0x100452AC8): online 0, proc 0, first flag 0, group 0.
    online_ = false; proc_ = 0; first_flag_ = kFlagPending; group_ = 0; connection_lost_ = false;
}
void Adapter::session_lost_locked() {
    // §34: established session lost. Like the original's lost connectivity (wifiReachability
    // getOffStatus, 0x100454684), matchOnline is kept and update() reports positive 10000 on
    // every call until the game's own reset/matchmaking lifecycle (end_attempt_locked,
    // initMatchMaking). LobbyNet (0x100228AF8) then latches +0x2108 and the original hall/quest
    // handlers show the communication error and leave. -10000 stays reserved for the
    // setForceDisconnectFlg path.
    proc_ = 0; group_ = 0; attempt_ = AttemptState::idle;
    // §33: the game stays IN_HALL/IN_QUEST and every requestEnterLobby copies entry 0 into its
    // local alias (0x1007558CC). The original never loses that identity on a disconnect, so keep
    // the local alias (count 1) and clear remotes and session state. session_active_ stays false:
    // the kept alias implies no PRO connection. The game's explicit resets (end_attempt_locked)
    // still clear it.
    const PersonInfo local = roster_.persons[0];
    clear_roster_locked();
    static const PersonInfo zero{};
    if (std::memcmp(&local, &zero, sizeof local) != 0) { roster_.persons[0] = local; roster_.count = 1; ++stats_.identity_preserved; }
    connection_lost_ = true; ++stats_.connection_losses;
}

// ---------------------------------------------------------------- matchmaking
void Adapter::set_match_proc(int proc) {
    const std::uint64_t now = clock_.now_ms();               // Clock read outside the lock.
    std::lock_guard<std::mutex> l(state_mutex_);
    proc_ = proc;
    if (mode() != BackendMode::mhnet) return;
    if (proc == kProcStart || proc == kProcRestart) {
        end_attempt_locked();                                 // Retire any previous attempt.
        ++generation_; forced_generation_ = 0; cancelled_generation_ = 0;
        if (proc == kProcRestart) { attempt_ = AttemptState::refused; first_flag_ = kFlagFailure; ++stats_.refusals; return; }
        if (backend_disabled_) {                              // Permanent shutdown: nothing queued.
            attempt_ = AttemptState::refused; first_flag_ = kFlagFailure; ++stats_.refusals_disabled; return;
        }
        ++stats_.attempts;
        RoomSelection room{};
        // Only the one explicitly configured custom hall is accepted; rank keys, bit-30
        // alternate values and every other number are refused (first flag -1).
        if (group_ != config_.hall.hall || !native_custom_descriptor(group_, room)) {
            attempt_ = AttemptState::refused; first_flag_ = kFlagFailure; ++stats_.refusals; return;
        }
        auto free = std::find_if(ledger_.begin(), ledger_.end(), [](const LedgerEntry& e) { return e.state == SlotState::free; });
        if (free == ledger_.end()) {                          // Earlier attempts not yet retired.
            attempt_ = AttemptState::refused; first_flag_ = kFlagFailure; ++stats_.ledger_full; return;
        }
        *free = LedgerEntry{generation_, SlotState::queued, config_.hall.room};
        attempt_ = AttemptState::pending; first_flag_ = kFlagPending; started_ms_ = now;
    } else if (proc == kProcCancel) {
        // §34: a cancel after a loss is still the cancel wrapper's force target: the original
        // (matchOnline kept, no match) runs states 29 -> 31 and returns the forced -10000.
        if (active_locked() || connection_lost_) cancelled_generation_ = generation_;
        end_attempt_locked();                                 // Cancel wrapper (game sets flag -2).
    }
}

void Adapter::check_deadline_locked(std::uint64_t now) {
    if (attempt_ != AttemptState::pending && attempt_ != AttemptState::joined_waiting) return;
    if (now < started_ms_ || now - started_ms_ < kMatchmakingDeadlineMs) return;
    retire_locked(generation_);
    attempt_ = AttemptState::failed; first_flag_ = kFlagFailure; ++stats_.deadline_failures;
    clear_roster_locked();
}

int Adapter::update() {
    const std::uint64_t now = clock_.now_ms();
    std::lock_guard<std::mutex> l(state_mutex_);
    check_deadline_locked(now);
    if (forced_generation_ != 0) {
        const bool mine = forced_generation_ == generation_;
        forced_generation_ = 0;
        if (mine) return kUpdateForcedDisconnect;
    }
    if (!online_) return kUpdateOffline;                      // Original: matchOnline gate first.
    if (connection_lost_) { ++stats_.connection_lost_reports; return kUpdateConnectionLost; }
    return kUpdateOk;
}

int Adapter::match_making(int) { return 0; }
void Adapter::match_additional() {}
void Adapter::disconnect() {}

void Adapter::init_match_making() {
    std::lock_guard<std::mutex> l(state_mutex_);
    end_attempt_locked();
    reset_game_state_locked();
    forced_generation_ = 0; cancelled_generation_ = 0;       // The game ended the session itself.
}
void Adapter::match_end() { init_match_making(); }           // matchEnd -> state 29/31 -> initMatchMaking.
void Adapter::match_cancel() {
    std::lock_guard<std::mutex> l(state_mutex_);
    if (active_locked() || connection_lost_) cancelled_generation_ = generation_;
    end_attempt_locked();
}

void Adapter::set_force_disconnect_flg(bool value) {
    std::lock_guard<std::mutex> l(state_mutex_);
    force_flag_ = value;
    if (!value || mode() != BackendMode::mhnet) return;
    // Applies to an active attempt, or to the attempt the cancel wrapper retired just before
    // (0x100456BC4 runs setMatchProc:29 and matchCancel before setForceDisconnectFlg:).
    const bool just_cancelled = cancelled_generation_ != 0 && cancelled_generation_ == generation_;
    if (!active_locked() && !just_cancelled) return;
    end_attempt_locked();
    cancelled_generation_ = 0;
    forced_generation_ = generation_;                         // update(): -10000 once, then -1.
    online_ = false; proc_ = 0; group_ = 0;
}

// ---------------------------------------------------------------- roster
void Adapter::get_match_players(MatchingInfo* out) {
    if (!out) return;
    std::lock_guard<std::mutex> l(state_mutex_);
    ++stats_.roster_reads; if (!session_active_) ++stats_.roster_reads_outside_session;
    std::memcpy(out, &roster_, sizeof(roster_));
}
const char* delete_caller_name(DeleteCaller c) noexcept {
    switch (c) { case DeleteCaller::quest_status: return "quest_status"; case DeleteCaller::hall_timeout: return "hall_timeout";
                 case DeleteCaller::quest_loop: return "quest_loop"; default: return "unknown"; }
}
const char* delete_outcome_name(DeleteOutcome o) noexcept {
    switch (o) { case DeleteOutcome::not_listed: return "not_listed"; case DeleteOutcome::kept_member: return "kept_member";
                 case DeleteOutcome::honored_departure: return "honored_departure"; default: return "invalid"; }
}
// Phase 2: the roster is PRO membership (publish_locked). The game's deletion is quest- or
// hall-level information (QuestNet status 6 adopts the PSP's "PTP gone", the hall timeout fires
// for PSPs that never acknowledge), so it never erases a listed member. Exception: a peer that
// announced its own hall departure (0x6205) in this incarnation; erasing it is the original
// response to a real departure, and PRO removes it shortly anyway.
DeleteDecision Adapter::delete_player(const char* name16, DeleteCaller caller) {
    DeleteDecision d; d.caller = caller;
    if (!name16) return d;
    std::lock_guard<std::mutex> l(state_mutex_);
    NativePeerAlias alias{}; std::memcpy(alias.data(),name16,alias.size());
    d.decoded = decode_unicast(alias, d.mac) == Status::ok;
    bool listed = false;
    if (roster_.count >= 2 && roster_.count <= 4)
        for (std::uint32_t i = 1; i < roster_.count; ++i) if (std::memcmp(roster_.persons[i].name, name16, 16) == 0) { listed = true; d.slot = i; }
    if (!listed) { d.outcome = DeleteOutcome::not_listed; ++stats_.deletes_not_listed; d.roster_count = roster_.count; return d; }
    bool departed = false;
    for (auto& p:presence_) {
        NativePeerAlias peer{};
        if (!p.ticket.incarnation || encode_unicast(p.ticket.mac,peer)!=Status::ok || peer!=alias) continue;
        if (p.departed && ticket_valid_locked(p.ticket)) { departed = true; p.pending=p.credited=false; p.retired=true; }
    }
    if (departed && erase_player_locked(name16)) { d.outcome = DeleteOutcome::honored_departure; ++stats_.deletes_honored; }
    else { d.outcome = DeleteOutcome::kept_member; ++stats_.deletes_kept[static_cast<std::size_t>(caller)]; }
    d.roster_count = roster_.count;
    return d;
}
bool Adapter::erase_player_locked(const char* name16) {
    // CONFIRMED original semantics (0x100455B3C): search remote entries 1..count-1 by 16-byte
    // memcmp, move later entries down, decrement count. Entry 0 is never removed.
    if (roster_.count < 2 || roster_.count > 4) return false;
    for (std::uint32_t i = 1; i < roster_.count; ++i) {
        if (std::memcmp(roster_.persons[i].name, name16, 16) != 0) continue;
        for (std::uint32_t j = i; j + 1 < roster_.count; ++j) roster_.persons[j] = roster_.persons[j + 1];
        std::memset(&roster_.persons[roster_.count - 1], 0, sizeof(PersonInfo));
        --roster_.count; return true;
    }
    return false;
}
void Adapter::delete_all_player_person() {
    std::lock_guard<std::mutex> l(state_mutex_);
    for (auto& p:presence_) { p.pending=p.credited=false; p.retired=true; }
    roster_.count = 1;   // CONFIRMED (0x100455C68): count = 1 unconditionally, entries kept.
}

// ---------------------------------------------------------------- transport stubs
void Adapter::advance_udp_epoch_locked() {
    if (udp_epoch_ == std::numeric_limits<std::uint64_t>::max()) receive_exhausted_ = true;
    else ++udp_epoch_;
    invalidate_receive_locked();
}
void Adapter::invalidate_receive_locked() {
    // No credit crosses an activation barrier/UDP lifetime. Departure tombstones survive
    // until the peer incarnation/session ends; old traffic cannot revive a departed peer.
    for (auto& p:presence_) {p.pending=p.credited=p.sequence_seen=false;p.silent_ticks=kPresenceTimeoutTicks;p.sequence=0;p.transaction=0;}
    if (fidelity_) fidelity_->abandon();
    receive_acknowledged_ = false; presence_carried_ = false;
    if (receive_revision_ == std::numeric_limits<std::uint64_t>::max()) receive_exhausted_ = true;
    else ++receive_revision_;
    if (receive_queue_) receive_flushed_ += receive_queue_->flush();
    if (outbound_queue_ && outbound_mode_ == LobbyUdpMode::bidirectional) outbound_queue_->flush();
}
void Adapter::configure_receive(InboundLobbyQueue& queue, ReceiveFidelity* fidelity) {
    std::lock_guard<std::mutex> l(state_mutex_);
    receive_queue_ = &queue;
    invalidate_receive_locked();
    fidelity_ = fidelity;
}
int Adapter::udp_open() {
    std::lock_guard<std::mutex> l(state_mutex_);
    if (udp_refs_ == std::numeric_limits<int>::max()) { receive_exhausted_ = true; return udp_refs_; }
    if (udp_refs_++ == 0) advance_udp_epoch_locked();
    return udp_refs_;
}
UdpCloseResult Adapter::close_udp_transaction() {
    std::lock_guard<std::mutex> l(state_mutex_);
    const auto before = receive_flushed_;
    if (udp_refs_ > 0 && --udp_refs_ == 0) advance_udp_epoch_locked();
    return {udp_refs_, static_cast<std::size_t>(receive_flushed_ - before)};
}
int Adapter::udp_close() { return close_udp_transaction().references; }
ReceiveToken Adapter::receive_token_locked() const { return {generation_, udp_epoch_, receive_revision_}; }
bool Adapter::receive_eligible_locked() const {
    return receive_queue_ && !receive_exhausted_ && !backend_disabled_ && mode() == BackendMode::mhnet &&
           attempt_ == AttemptState::matched && udp_refs_ > 0;
}
bool Adapter::receive_request(ReceiveContext& out) const {
    std::lock_guard<std::mutex> l(state_mutex_);
    if (!receive_eligible_locked()) return false;
    out = {}; out.token = receive_token_locked(); out.count = backend_peer_count_;
    for (std::size_t i = 0; i < out.count; ++i)
        out.peers[i] = PeerTicket{generation_, backend_peers_[i].incarnation, backend_peers_[i].mac, false};
    return true;
}
bool Adapter::acknowledge_receive(const ReceiveContext& c, std::uint64_t fidelity_now) {
    std::lock_guard<std::mutex> l(state_mutex_);
    if (!receive_eligible_locked() || !same_receive_token(c.token, receive_token_locked())) return false;
    receive_acknowledged_ = true;
    fidelity_activate_locked(c, fidelity_now); return true;
}
void Adapter::fidelity_activate_locked(const ReceiveContext& c, std::uint64_t now) {
    if (!fidelity_ || fidelity_->state.load() != FidelityState::waiting) return;
    if (!receive_eligible_locked() || !receive_acknowledged_ || !same_receive_token(c.token, receive_token_locked())) return;
    if (now > std::numeric_limits<std::uint64_t>::max() - 30000) { fidelity_->state.store(FidelityState::inconclusive); return; }
    fidelity_->deadline_ms = now + 30000; fidelity_->record.activated_ms = now;
    fidelity_->record.context = c.token; fidelity_->state.store(FidelityState::armed, std::memory_order_release);
}
void Adapter::fidelity_tick(std::uint64_t now) {
    std::lock_guard<std::mutex> l(state_mutex_);
    if (fidelity_ && fidelity_->state.load() != FidelityState::waiting && now >= fidelity_->deadline_ms) fidelity_->abandon();
}
bool Adapter::receive_ready(const ReceiveContext& c) const {
    std::lock_guard<std::mutex> l(state_mutex_);
    return receive_eligible_locked() && receive_acknowledged_ && same_receive_token(c.token, receive_token_locked());
}
InboundPush Adapter::admit_receive(const ReceiveContext& c, const PeerTicket& source, std::uint16_t port,
                                 bool critical, const std::uint8_t* bytes, std::size_t size, const LobbyReceiveEvidence* evidence, std::uint64_t now) {
    const auto presence_now=clock_.now_ms(); // Clock stays outside Adapter state/queue locks.
    std::lock_guard<std::mutex> l(state_mutex_);
    ++receive_admission_.attempts;
    if (!receive_eligible_locked() || !receive_acknowledged_) {
        ++receive_admission_.closed_pending; return InboundPush::udp_closed_epoch;
    }
    if (!same_receive_token(c.token, receive_token_locked()) || !ticket_valid_locked(source)) {
        ++receive_admission_.stale; return InboundPush::udp_closed_epoch;
    }
    // Verify the ORIGINAL incarnation in the frozen context, never re-resolve a retained MAC.
    bool found = false;
    for (std::size_t i = 0; i < c.count && i < c.peers.size(); ++i)
        if (c.peers[i].mac == source.mac && c.peers[i].generation == source.generation &&
            c.peers[i].incarnation == source.incarnation && !source.broadcast) found = true;
    if (!found) { ++receive_admission_.stale; return InboundPush::udp_closed_epoch; }
    // The sole production producer holds Adapter state. Register before releasing it: a game
    // receiver cannot pop ahead of registration. No queue fields/identity policy are changed.
    const bool observing = fidelity_ && fidelity_->state.load() == FidelityState::armed && evidence && evidence->valid;
    InboundLobbyStats before{}; if (observing) before = receive_queue_->stats();
    const auto result = receive_queue_->push(source, port, critical, bytes, size, c.token);
    if (fidelity_ && result == InboundPush::evicted_oldest_normal) fidelity_->abandon();
    if (observing && before.depth == 0 && result == InboundPush::ok) {
        const auto max = std::numeric_limits<std::uint64_t>::max();
        // Refuse the next-pop arithmetic at wrap. Any subsequent eviction invalidates this
        // candidate at its FIRST occurrence; any flush invalidates before mutation. No 2^64
        // cycle can restore a proof. Standalone queue test mutations are not production paths.
        if (now >= fidelity_->deadline_ms || before.popped == max || before.evicted_normal == max || before.flushed == max ||
            evidence->source != source.mac || evidence->source_port != port || evidence->translated_size != size) {
            fidelity_->state.store(FidelityState::inconclusive);
        } else {
            auto& f = fidelity_->record; f.input = *evidence; f.ticket = source; f.context = c.token;
            f.selected_ms = now; f.popped = before.popped; f.evicted = before.evicted_normal; f.flushed = before.flushed;
            fidelity_->input_copies.fetch_add(1); fidelity_->state.store(FidelityState::candidate, std::memory_order_release);
        }
    }
    if (port==kLobbyPort && outbound_mode_==LobbyUdpMode::bidirectional)
        presence_receive_locked(source,bytes,size,presence_now,result==InboundPush::ok || result==InboundPush::evicted_oldest_normal);
    if (result == InboundPush::ok || result == InboundPush::evicted_oldest_normal) ++receive_admission_.admitted;
    else if (result == InboundPush::dropped_full_critical) ++receive_admission_.full;
    else ++receive_admission_.invalid;
    return result;
}
std::size_t Adapter::flush_receive() {
    std::lock_guard<std::mutex> l(state_mutex_);
    receive_acknowledged_ = false; presence_carried_ = false;
    if (fidelity_) fidelity_->abandon();
    const auto n = receive_queue_ ? receive_queue_->flush() : 0;
    receive_flushed_ += n; return n;
}
std::uint64_t Adapter::receive_flushed() const { std::lock_guard<std::mutex> l(state_mutex_); return receive_flushed_; }
ReceiveLedgerSnapshot Adapter::receive_ledger(const NativeReceiveStats& stats) const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    ReceiveLedgerSnapshot out;
    out.token = receive_token_locked(); out.references = udp_refs_ > 0 ? static_cast<std::uint32_t>(udp_refs_) : 0;
    out.ready = receive_eligible_locked() && receive_acknowledged_; out.matched = attempt_ == AttemptState::matched;
    out.receive = stats.snapshot(); out.admission = receive_admission_;
    if (receive_queue_) out.queue = receive_queue_->stats();
    out.lifetime_flushed = receive_flushed_;
    return out;
}
int Adapter::deliver_receive(InboundLobbyQueue& queue, void* buffer, int max_length, char* sender,
                             unsigned short* port, NativeReceiveStats& stats, FidelityReceipt* receipt) {
    if (receipt) *receipt = {};
    std::lock_guard<std::mutex> l(state_mutex_);
    std::lock_guard<std::mutex> receive_lock(stats.mutex_);
    if (!buffer || !sender || !port || max_length <= 0) { ++stats.values_.invalid_arguments; return 0; }
    // State -> queue; the queue never calls back. Retain state through the bounded caller copy,
    // so final close either follows this delivery or prevents it completely.
    static thread_local InboundLobbyEntry entry;
    const bool gated = receive_queue_ != nullptr;
    if (gated) {
        if (&queue != receive_queue_) { ++stats.values_.unmatched; return 0; }
        if (udp_refs_ == 0) {
            if (queue.pop(entry)) ++stats.values_.ref_zero_discard;
            else ++stats.values_.empty;
            return 0; // At most one defensive residual entry. Final close still flushes atomically.
        }
        if (!receive_eligible_locked()) { ++stats.values_.unmatched; return 0; }
        if (!receive_acknowledged_) { ++stats.values_.pending; return 0; }
    }
    for (std::size_t i = 0; i < queue.capacity(); ++i) {
        if (!queue.pop(entry)) { ++stats.values_.empty; return 0; }
        if (udp_refs_ == 0) { ++stats.values_.ref_zero_discard; return 0; }
        if (!ticket_valid_locked(entry.source) || (gated && !same_receive_token(entry.context, receive_token_locked()))) {
            if (fidelity_) fidelity_->abandon();
            registration_note("registration.delivery_stale",entry.bytes.data(),entry.size,true,generation_,entry.source.mac,
                entry.source.incarnation,0,0,entry.context.epoch,entry.context.revision);
            ++stats.values_.stale;
            if (entry.source.generation != generation_ || (gated && entry.context.generation != generation_)) ++stats.values_.stale_generation;
            else if (gated && !same_receive_token(entry.context, receive_token_locked())) ++stats.values_.stale_lifetime;
            else ++stats.values_.stale_incarnation;
            continue;
        }
        NativePeerAlias alias{};
        if (encode_unicast(entry.source.mac, alias) != Status::ok) {
            if (fidelity_) fidelity_->abandon();
            ++stats.values_.stale; ++stats.values_.stale_incarnation; continue;
        }
        if (fidelity_ && fidelity_->state.load() == FidelityState::candidate) {
            const auto q = queue.stats(); const auto& f = fidelity_->record;
            if (!receipt || q.popped != f.popped + 1 || q.evicted_normal != f.evicted || q.flushed != f.flushed ||
                !same_receive_token(entry.context, f.context) || entry.source.generation != f.ticket.generation ||
                entry.source.incarnation != f.ticket.incarnation || entry.source.mac != f.ticket.mac || entry.source.broadcast) {
                fidelity_->state.store(FidelityState::inconclusive);
            } else {
                receipt->observation = f.observation; receipt->deadline_ms = fidelity_->deadline_ms;
                fidelity_->record.delivered_ordinal = q.popped;
                fidelity_->record.delivered_evicted = q.evicted_normal; fidelity_->record.delivered_flushed = q.flushed;
                fidelity_->record.delivered_context = entry.context; fidelity_->record.delivered_ticket = entry.source;
                fidelity_->record.entry_port = entry.port;
                fidelity_->state.store(FidelityState::claimed, std::memory_order_release);
            }
        }
        const auto n = std::min(entry.size, static_cast<std::size_t>(max_length));
        if (entry.size > n) ++stats.values_.truncated;
        std::memcpy(buffer, entry.bytes.data(), n); std::memcpy(sender, alias.data(), alias.size()); *port = entry.port;
        registration_note("registration.native_copy",entry.bytes.data(),entry.size,true,generation_,entry.source.mac,
            entry.source.incarnation,n<entry.size?1:0,0,entry.context.epoch,entry.context.revision,0,entry.port,entry.port);
        ++stats.values_.delivered; return static_cast<int>(n);
    }
    return 0;
}
// The PSP has no native type-22 roster-list acknowledgment. Only already validated/admitted
// hall (2) / quest-room (3) / ready (4) minidata supplies compatibility liveness; keepalive and
// movement do not. Status 4 is credited because the native 601-update watchdog keeps counting
// while a member waits ready; status 5 is not, because that watchdog stops at status 5.
void Adapter::presence_receive_locked(const PeerTicket& source,const std::uint8_t* bytes,
                                     std::size_t size,std::uint64_t now,bool admitted) {
    if (source.broadcast || !bytes || size<34 || size>kLobbyEntryBytes) return;
    enum Kind { none, active, inactive, departure }; Kind kind=none;
    const auto sequence=(static_cast<std::uint32_t>(bytes[0])<<24U)|(static_cast<std::uint32_t>(bytes[1])<<16U)|
        (static_cast<std::uint32_t>(bytes[2])<<8U)|bytes[3];
    std::uint16_t transaction=0; bool has_transaction=false, ambiguous=false;
    for (std::size_t off=4;off<size;) {
        if (size-off<30) return;
        const auto* r=bytes+off;
        const auto body=(static_cast<unsigned>(r[4])<<8U)|r[5];
        if (body>size-off-30 || r[28]!=255 || r[29]!=255) return;
        const auto key=(static_cast<unsigned>(r[2])<<8U)|r[3];
        if (key==0x6205) {
            if (r[0]!=2 || r[1]!=0x10 || body!=0) return;
            kind=departure;
        } else if (key==0x6101) {
            if (r[0]!=2 || r[1]!=0x10 || body!=188 || r[26]!=5 || r[8]!=0 || r[9]!=0 ||
                !std::equal(kBroadcastAlias.begin(),kBroadcastAlias.end(),r+10) || r[30]!=0 || r[31]!=186) return;
            const auto next=static_cast<std::uint16_t>((static_cast<unsigned>(r[6])<<8U)|r[7]);
            // Production PSP constructors emit one record. For a coalesced datagram, select
            // its newest minidata transaction; an older trailing record cannot replace it.
            const auto delta=static_cast<std::uint16_t>(next-transaction);
            if(has_transaction && delta==0x8000U) ambiguous=true; // No credit, but departure must still win.
            if(!has_transaction || (delta!=0 && delta<0x8000U)) {
                transaction=next;has_transaction=true;
                const auto status=r[32+0xb9];
                if (kind!=departure) kind=(status>=2 && status<=4)?active:inactive;
            }
        }
        off+=30+body;
    }
    if (kind==none || (!admitted && kind!=departure) || (ambiguous && kind!=departure)) return;
    PresencePeer* p=nullptr;
    for (auto& candidate:presence_) if (candidate.ticket.generation==source.generation &&
        candidate.ticket.incarnation==source.incarnation && candidate.ticket.mac==source.mac) {p=&candidate;break;}
    if (!p) for (auto& candidate:presence_) if (!candidate.ticket.incarnation || !ticket_valid_locked(candidate.ticket)) {
        candidate={};candidate.ticket=source;p=&candidate;break;
    }
    if (!p) return;
    if (kind==departure) {p->departed=true;p->pending=false;return;}
    if (p->departed || p->retired) return;
    // These are independently generated PSP counters, not payload hashes or a required stride.
    // Serial half-range ordering supports natural 16/32-bit wrap and rejects old/equal values.
    // Ineligibility affects liveness ONLY: the queue/delivery result is already fixed.
    if(p->sequence_seen) {
        const auto step=static_cast<std::uint32_t>(sequence-p->sequence);
        const auto tx_step=static_cast<std::uint16_t>(transaction-p->transaction);
        if(step==0 || step>=0x80000000U || tx_step==0 || tx_step>=0x8000U) return;
    }
    p->sequence_seen=true;p->sequence=sequence;p->transaction=transaction;
    p->lifetime=receive_token_locked();
    if (kind==inactive) {p->pending=false;return;}
    p->received_ms=now;p->pending=true;
}
void Adapter::observe_presence(HunterRecord& out) noexcept {
    out.presence_observation=0;out.presence_flags=out.silence=0;
    out.peer_generation=out.incarnation=out.receive_generation=out.receive_epoch=out.receive_revision=0;
    std::unique_lock<std::mutex> lock(state_mutex_,std::try_to_lock);
    if(!lock.owns_lock())return;
    out.presence_observation=2;
    for(const auto& p:presence_){NativePeerAlias alias{};
        if(!p.ticket.incarnation||!ticket_valid_locked(p.ticket)||
           !same_receive_token(p.lifetime,receive_token_locked())||
           encode_unicast(p.ticket.mac,alias)!=Status::ok||alias!=out.identity)continue;
        out.presence_observation=1;out.peer_generation=p.ticket.generation;out.incarnation=p.ticket.incarnation;
        out.receive_generation=p.lifetime.generation;out.receive_epoch=p.lifetime.epoch;out.receive_revision=p.lifetime.revision;
        out.silence=p.silent_ticks;
        out.presence_flags=(p.pending?1U:0U)|(p.credited?2U:0U)|
            (p.departed?8U:0U)|(p.retired?16U:0U)|(receive_eligible_locked()&&receive_acknowledged_?32U:0U);
        return;
    }
}
// Phase 2: presence is diagnostic only (credit and silence per peer, reported by observe_presence).
// The roster follows PRO; a silent peer is removed when PRO removes it, never by an update count.
void Adapter::presence_tick(const PresenceTick& game) {
    const auto now=clock_.now_ms();
    std::lock_guard<std::mutex> l(state_mutex_);
    if (outbound_mode_!=LobbyUdpMode::bidirectional || !receive_eligible_locked() || !(receive_acknowledged_ || presence_carried_)) return;
    if (!game.valid || game.count>game.peers.size()) { for(auto& p:presence_) p.pending=p.credited=false; return; }
    for (auto& p:presence_) {
        NativePeerAlias alias{};
        if (encode_unicast(p.ticket.mac,alias)!=Status::ok ||
            std::find(game.peers.begin(),game.peers.begin()+static_cast<std::ptrdiff_t>(game.count),alias)==game.peers.begin()+static_cast<std::ptrdiff_t>(game.count)) continue;
        if (!p.ticket.incarnation || !ticket_valid_locked(p.ticket) ||
            !same_receive_token(p.lifetime,receive_token_locked()) || p.retired) continue;
        if (p.pending) {
            p.pending=false;
            if (!p.departed && now>=p.received_ms && now-p.received_ms<=kPresenceCreditMaxAgeMs) {
                p.credited=true;p.silent_ticks=0;++stats_.presence_refreshes;continue;
            }
        }
        if (p.silent_ticks<kPresenceTimeoutTicks) ++p.silent_ticks;
    }
}
void Adapter::configure_outbound(OutboundLobbyQueue& queue, LobbyUdpMode effective) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    outbound_queue_ = &queue; outbound_mode_ = effective;
}
void Adapter::configure_gameplay_outbound(OutboundLobbyQueue& queue) noexcept {
    std::lock_guard<std::mutex> lock(state_mutex_); gameplay_queue_ = &queue;
}
OutboundAdmission Adapter::admit_outbound(const MacAddress& destination, const std::uint8_t* bytes,
                                         std::size_t size, std::uint64_t now, std::uint16_t port) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (mode() != BackendMode::mhnet || attempt_ != AttemptState::matched || backend_disabled_) return OutboundAdmission::unmatched;
    auto* queue = port == 10000 ? outbound_queue_ : port == 20001 ? gameplay_queue_ : nullptr;
    if (!queue || !bytes || size == 0) return OutboundAdmission::invalid;
    if (size > kLobbyEntryBytes) return OutboundAdmission::too_large;
    OutboundStamp stamp;
    stamp.lifetime = receive_token_locked(); stamp.core_generation = core_generation_;
    stamp.routing_revision = routing_revision_; stamp.resource = lobby_resource_;
    const bool broadcast = destination == kBroadcastMac;
    PeerTicket outer{generation_, 0, destination, broadcast};
    for (std::size_t i = 0; i < backend_peer_count_; ++i) if (broadcast || backend_peers_[i].mac == destination) {
        const PeerTicket peer{generation_, backend_peers_[i].incarnation, backend_peers_[i].mac, false};
        stamp.peers[stamp.count] = peer; stamp.ipv4[stamp.count++] = remote_ipv4_[i];
        if (!broadcast) outer = peer;
    }
    if (!broadcast && stamp.count != 1) return OutboundAdmission::invalid;
    if (outbound_mode_ == LobbyUdpMode::bidirectional && (!receive_eligible_locked() ||
        !stamp.core_generation || !stamp.routing_revision || !stamp.resource)) return OutboundAdmission::invalid;
    switch (queue->push(outer, bytes, size, now, stamp, port)) {
    case OutboundLobbyQueue::Push::ok: return OutboundAdmission::ok;
    case OutboundLobbyQueue::Push::full: return OutboundAdmission::full;
    case OutboundLobbyQueue::Push::closed: return OutboundAdmission::closed;
    case OutboundLobbyQueue::Push::too_large: return OutboundAdmission::too_large;
    }
    return OutboundAdmission::invalid;
}
bool Adapter::outbound_valid_locked(const OutboundStamp& s) const {
    if (outbound_mode_ != LobbyUdpMode::bidirectional || !receive_eligible_locked() || !receive_acknowledged_ ||
        !same_receive_token(s.lifetime, receive_token_locked()) || !s.core_generation || !s.routing_revision || !s.resource ||
        s.core_generation != core_generation_ || s.routing_revision != routing_revision_ || s.resource != lobby_resource_ ||
        s.count == 0 || s.count > s.peers.size()) return false;
    for (std::size_t i = 0; i < s.count; ++i) {
        if (s.peers[i].broadcast || !ticket_valid_locked(s.peers[i])) return false;
        bool found = false;
        for (std::size_t j = 0; j < backend_peer_count_; ++j)
            if (backend_peers_[j].mac == s.peers[i].mac && remote_ipv4_[j] == s.ipv4[i]) found = true;
        if (!found) return false;
        for (std::size_t j = 0; j < i; ++j) if (s.peers[j].mac == s.peers[i].mac || (!route_by_mac_ && s.ipv4[j] == s.ipv4[i])) return false;
    }
    return true;
}
bool Adapter::outbound_valid(const OutboundStamp& s) const {
    std::lock_guard<std::mutex> lock(state_mutex_); return outbound_valid_locked(s);
}
bool Adapter::commit_send(SendPermit& p) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (in_flight_ || !p.prepared_ || p.committed_ || p.consumed_ || !outbound_valid_locked(p.stamp_) ||
        !ticket_valid_locked(p.peer_) || p.remote_.port != kLobbyPort || p.resource_ != p.stamp_.resource ||
        p.operation_.handle.generation != p.stamp_.core_generation || p.size_ == 0 || p.size_ > kLobbyEntryBytes) return false;
    bool found = false;
    for (std::size_t i = 0; i < p.stamp_.count; ++i)
        if (p.stamp_.peers[i].mac == p.peer_.mac && p.stamp_.peers[i].incarnation == p.peer_.incarnation &&
            p.stamp_.ipv4[i] == p.remote_.ipv4) found = true;
    if (!found) return false;
    p.issuer_ = this; p.committed_ = true; in_flight_ = &p; return true;
}
void Adapter::settle_send(SendPermit& p) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (in_flight_ == &p && p.issuer_ == this) { in_flight_ = nullptr; p.committed_ = false; }
}

int Adapter::send_udp(std::size_t) { std::lock_guard<std::mutex> l(state_mutex_); ++stats_.udp_dropped; return 0; }
int Adapter::receive_udp() const { return 0; }
int Adapter::tcp_open() { std::lock_guard<std::mutex> l(state_mutex_); ++stats_.tcp_unsupported; return kTcpOpenUnavailable; }
int Adapter::tcp_listen() { std::lock_guard<std::mutex> l(state_mutex_); ++stats_.tcp_unsupported; return kTcpListenUnavailable; }
int Adapter::tcp_connect() { std::lock_guard<std::mutex> l(state_mutex_); ++stats_.tcp_unsupported; return kTcpConnectUnavailable; }
int Adapter::tcp_accept() { std::lock_guard<std::mutex> l(state_mutex_); ++stats_.tcp_unsupported; return kTcpAcceptUnavailable; }
int Adapter::tcp_send() { std::lock_guard<std::mutex> l(state_mutex_); ++stats_.tcp_unsupported; return kTcpSendUnavailable; }
int Adapter::tcp_recv() { std::lock_guard<std::mutex> l(state_mutex_); ++stats_.tcp_unsupported; return kTcpRecvUnavailable; }
void Adapter::tcp_close() { std::lock_guard<std::mutex> l(state_mutex_); ++stats_.tcp_unsupported; }

// ---------------------------------------------------------------- backend results
// Builds the native roster: entry 0 = local alias, then admitted remotes in join order. Rejects
// inconsistent snapshots (too many, invalid, duplicate or local MAC) without changing anything.
bool Adapter::publish_locked(const BackendResult& r) {
    if (r.remote_count > r.remotes.size()) return false;
    MatchingInfo next{};
    std::memcpy(next.persons[0].name, local_alias_.data(), 16);
    for (std::size_t i = 0; i < r.remote_count; ++i) {
        const auto& mac = r.remotes[i];
        if (mac == config_.mac) return false;
        for (std::size_t j = 0; j < i; ++j) if (r.remotes[j] == mac) return false;
        NativePeerAlias alias{};
        if (encode_unicast(mac, alias) != Status::ok) return false;   // Never the broadcast alias.
        std::memcpy(next.persons[i + 1].name, alias.data(), 16);
    }
    next.count = static_cast<std::uint32_t>(1 + r.remote_count);
    // Incarnations: a MAC that stays keeps its number; a new or returning MAC gets a fresh one.
    std::array<BackendPeer, kMaxPeers - 1> peers{};
    for (std::size_t i = 0; i < r.remote_count; ++i) {
        peers[i].mac = r.remotes[i];
        for (std::size_t j = 0; j < backend_peer_count_; ++j)
            if (backend_peers_[j].mac == r.remotes[i]) peers[i].incarnation = backend_peers_[j].incarnation;
        if (!peers[i].incarnation) {
            if (next_incarnation_ == std::numeric_limits<std::uint32_t>::max()) return false;
            peers[i].incarnation = ++next_incarnation_;
        }
    }
    bool changed = r.remote_count != backend_peer_count_ || core_generation_ != r.core_generation ||
        routing_revision_ != r.routing_revision || lobby_resource_ != r.lobby_resource;
    for (std::size_t i = 0; i < r.remote_count; ++i)
        if (peers[i].mac != backend_peers_[i].mac || peers[i].incarnation != backend_peers_[i].incarnation) changed = true;
    if (changed) {
        // Stage 4D.3C: a membership-only change (same core generation and lobby resource, so
        // the same session generation and UDP lifetime) must not cost surviving peers their
        // presence. Survivors are matched by MAC AND incarnation; their credit, silence count,
        // sequence/transaction and tombstones carry over, rebound to the new receive token.
        // The revision bump, queue flush and stale-traffic isolation below are unchanged; a
        // departed peer's state is dropped, and new or returning incarnations start fresh.
        const bool membership_only = core_generation_ == r.core_generation && lobby_resource_ == r.lobby_resource;
        std::array<PresencePeer, kMaxPeers - 1> kept{}; std::size_t kept_count = 0;
        if (membership_only) {
            const auto token = receive_token_locked();
            for (const auto& p : presence_) {
                if (!p.ticket.incarnation || p.ticket.broadcast || p.ticket.generation != generation_) continue;
                for (std::size_t i = 0; i < r.remote_count; ++i) {
                    if (peers[i].mac != p.ticket.mac || peers[i].incarnation != p.ticket.incarnation) continue;
                    auto k = p;
                    if (!same_receive_token(p.lifetime, token)) {   // Credit from an older lifetime: tombstones only.
                        k.pending = k.credited = k.sequence_seen = false;
                        k.silent_ticks = kPresenceTimeoutTicks; k.sequence = 0; k.transaction = 0;
                    }
                    kept[kept_count++] = k; break;
                }
            }
        }
        invalidate_receive_locked();
        presence_ = {};
        if (kept_count) {
            const auto token = receive_token_locked();
            for (std::size_t i = 0; i < kept_count; ++i) { presence_[i] = kept[i]; presence_[i].lifetime = token; }
            presence_carried_ = true; ++stats_.presence_carried;
        }
    }
    core_generation_ = r.core_generation; routing_revision_ = r.routing_revision;
    lobby_resource_ = r.lobby_resource; remote_ipv4_ = r.remote_ipv4; route_by_mac_ = r.route_by_mac;
    backend_peers_ = peers; backend_peer_count_ = r.remote_count;
    roster_ = next; session_active_ = true; return true;
}

Status Adapter::deliver(const BackendResult& r) {
    const std::uint64_t now = clock_.now_ms();
    std::lock_guard<std::mutex> l(state_mutex_);
    if (mode() != BackendMode::mhnet) { ++stats_.results_stale; return Status::stale_generation; }
    auto* slot = slot_locked(r.generation);
    if (!slot) { ++stats_.results_stale; return Status::stale_generation; }      // Unknown or fully retired.
    if (slot->state == SlotState::queued) { ++stats_.results_rejected; return Status::invalid_state; }  // Never handed out.
    const bool current = r.generation == generation_ && active_locked();
    if (current) check_deadline_locked(now);
    const bool still_current = r.generation == generation_ && active_locked();

    switch (r.kind) {
    case ResultKind::failed:
    case ResultKind::closed:
        // Confirmed retirement: every resource for this generation is released.
        *slot = LedgerEntry{}; ++stats_.retirements; ++stats_.results_accepted;
        if (still_current) {
            if (attempt_ == AttemptState::matched) session_lost_locked();
            else { first_flag_ = kFlagFailure; attempt_ = AttemptState::failed; clear_roster_locked(); }
        }
        return Status::ok;
    case ResultKind::lost:
        if (slot->state == SlotState::taken) slot->state = SlotState::retire_requested;   // Leave owed.
        ++stats_.results_accepted;
        if (still_current) {
            if (attempt_ == AttemptState::matched) session_lost_locked();
            else { first_flag_ = kFlagFailure; attempt_ = AttemptState::failed; clear_roster_locked(); }
        }
        return Status::ok;
    case ResultKind::joined:
    case ResultKind::roster: {
        if (!still_current) { ++stats_.results_stale; return Status::stale_generation; }  // Slot stays owed.
        if (r.kind == ResultKind::roster && attempt_ == AttemptState::pending) { ++stats_.results_rejected; return Status::invalid_state; }
        if (r.kind == ResultKind::joined && attempt_ != AttemptState::pending) { ++stats_.results_rejected; return Status::invalid_state; }
        if (!publish_locked(r)) {
            // Inconsistent membership from the backend: fail closed, cleanup owed.
            ++stats_.results_rejected;
            retire_locked(r.generation);
            if (attempt_ == AttemptState::matched) session_lost_locked();
            else { first_flag_ = kFlagFailure; attempt_ = AttemptState::failed; clear_roster_locked(); }
            return Status::identity_conflict;
        }
        if (attempt_ != AttemptState::matched) {
            // Stage 4D.3D: a PRO join confirms group membership, so it reports success even when
            // the hall is empty (PSP ad hoc semantics; the GameKit two-player minimum does not
            // apply). Only a joined result reaches here from `pending`; roster results add peers.
            if (r.kind == ResultKind::joined || r.remote_count >= 1) { attempt_ = AttemptState::matched; first_flag_ = kFlagSuccess; }
            else attempt_ = AttemptState::joined_waiting;
        }
        ++stats_.results_accepted; return Status::ok;
    }
    }
    return Status::invalid_argument;
}
} // namespace mhnet::native
