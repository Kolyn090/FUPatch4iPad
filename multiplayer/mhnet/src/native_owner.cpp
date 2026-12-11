#include "mhnet/registration_diagnostic.hpp"
#include "mhnet/native_owner.hpp"
#include "mhnet/server_profile.hpp"
#include "mhnet/native_receive_fidelity.hpp"
#include <chrono>
#include <new>
#include <variant>
#include <vector>

namespace mhnet::native {
namespace {
bool receives(LobbyUdpMode mode) noexcept { return mode == LobbyUdpMode::receive_only || mode == LobbyUdpMode::bidirectional; }
bool pressure(Status s) noexcept { return s == Status::resource_exhausted || s == Status::capacity_reached; }
bool open_phase(ControlSocketPhase p) noexcept {
    return p == ControlSocketPhase::connecting || p == ControlSocketPhase::establishing || p == ControlSocketPhase::connected;
}
bool same_room(const RoomSelection& a, const RoomSelection& b) noexcept {
    return a.product == b.product && a.family == b.family && a.index == b.index;
}
} // namespace

const char* start_operation_name(StartOperation o) noexcept {
    switch (o) {
    case StartOperation::none: return "none";
    case StartOperation::configuration: return "configuration";
    case StartOperation::create: return "create";
    case StartOperation::preflight: return "preflight";
    case StartOperation::socket_open: return "socket_open";
    case StartOperation::configure: return "configure";
    case StartOperation::bind: return "bind";
    case StartOperation::connect: return "connect";
    case StartOperation::start_check: return "start_check";
    case StartOperation::resolve: return "resolve";
    }
    return "unknown";
}

// ============================================================================ BackendOwner
BackendOwner::BackendOwner(Adapter& adapter, Clock& clock, const OwnerEnvironment& e, const OwnerOptions& o) noexcept
    : adapter_(adapter), clock_(clock), calls_(e.calls ? *e.calls : posix_control_socket_syscalls()),
      interfaces_(e.interfaces), resolver_(e.resolver ? *e.resolver : posix_host_resolver()), send_fidelity_(e.lobby_mode == LobbyUdpMode::bidirectional ? e.send_fidelity : nullptr), fidelity_(e.fidelity), lobby_outbound_(e.lobby_outbound), lobby_inbound_(e.lobby_inbound),
      lobby_tap_(e.lobby_tap), lobby_mode_(e.lobby_mode), udp_calls_(e.udp_calls), questnet_(e.questnet),
      gameplay_outbound_(e.gameplay_outbound), streams_(e.streams), tcp_calls_(e.tcp_calls), options_(o) {}

Status BackendOwner::create(Adapter& adapter, Clock& clock, const OwnerEnvironment& environment,
                            const OwnerOptions& o, std::unique_ptr<BackendOwner>& out) noexcept {
    if (!o.lobby_per_step || o.lobby_per_step > 64 || !o.lobby_rx_per_step || o.lobby_rx_per_step > 64 || !o.leave_timeout_ms || o.leave_timeout_ms > 60000 || o.departure_grace_ms > 5000 || !o.commands_per_step || o.commands_per_step > 16 || !o.event_batches_per_step ||
        o.event_batches_per_step > 8 || !o.connect_timeout_ms || !o.work_per_step || o.work_per_step > 32 ||
        !o.resolve_timeout_ms || o.resolve_timeout_ms > 60000) return Status::invalid_argument;
    if (ProControl(o.control).configuration_status() != Status::ok) return Status::invalid_argument;
    if (receives(environment.lobby_mode) && !environment.lobby_inbound) return Status::invalid_argument;
    if (environment.lobby_mode == LobbyUdpMode::bidirectional && (!environment.lobby_outbound || environment.fidelity)) return Status::invalid_argument;
    if (environment.questnet && (environment.lobby_mode != LobbyUdpMode::bidirectional || !environment.gameplay_outbound || !environment.streams))
        return Status::invalid_argument;
    std::unique_ptr<BackendOwner> owner;
    try { owner.reset(new BackendOwner(adapter, clock, environment, o)); }
    catch (const std::bad_alloc&) { return Status::resource_exhausted; }
    if (environment.lobby_mode == LobbyUdpMode::bidirectional) {
        owner->send_permit_.reset(new (std::nothrow) SendPermit());
        if (!owner->send_permit_) return Status::resource_exhausted;
    }
    // One owner per process-lifetime adapter, ever: a replacement can never bypass an uncertain
    // closure. Obligations already handed out when it attaches are unaccounted: fail closed.
    std::size_t unretired = 0;
    if (adapter.attach_backend(unretired) != Status::ok) return Status::invalid_state;
    owner->attached_ = true; owner->inherited_ = unretired;
    if (environment.lobby_outbound) adapter.configure_outbound(*environment.lobby_outbound, environment.lobby_mode);
    if (environment.questnet) adapter.configure_gameplay_outbound(*environment.gameplay_outbound);
    if (receives(environment.lobby_mode)) {
        // Diagnostic allocation failure disables only evidence, never the receive-only owner.
        if (owner->fidelity_) {
            owner->fidelity_input_.reset(new (std::nothrow) LobbyReceiveEvidence());
            if (!owner->fidelity_input_) { owner->fidelity_->state.store(FidelityState::inconclusive); owner->fidelity_ = nullptr; }
        }
        adapter.configure_receive(*environment.lobby_inbound, owner->fidelity_);
    }
    out = std::move(owner); return Status::ok;
}

BackendOwner::~BackendOwner() { shutdown(); if (attached_) adapter_.detach_backend(); }

std::uint64_t BackendOwner::now() noexcept {
    // Monotonic for every ControlSocket call even if an injected clock misbehaves.
    const auto t = clock_.now_ms(); if (t > last_now_) last_now_ = t; return last_now_;
}

bool BackendOwner::step() noexcept {
    if (shut_down_) return false;
    ++stats_.steps;
    const auto t = now();
    if (fidelity_) adapter_.fidelity_tick(t);
    if (send_fidelity_) send_fidelity_->tick(t);
    // 1. Commands: the adapter yields owed leaves before joins and applies its deadline first.
    for (std::size_t n = 0; n < options_.commands_per_step; ++n) {
        Command c; if (!adapter_.take_command(c)) break;
        ++stats_.commands; handle(c, t);
    }
    // 2. The resource-owning session, if any.
    if (active_) drive(t);
    // 3. A waiting join starts only once nothing holds resources (and never after an uncertain close).
    if (pending_ && !active_) start_pending(t);
    // 4. Stage 4C.3B: without a joined dry-run session, queued lobby datagrams cannot be processed.
    if (!active_ || !active_->lobby_dry_run || !active_->joined) flush_lobby();
    return pending_.has_value() || active_.has_value();
}

void BackendOwner::handle(const Command& c, std::uint64_t t) noexcept {
    if (c.kind == CommandKind::join) {
        ++stats_.joins_taken;
        if (blocked()) { ++stats_.joins_refused_blocked; deliver(ResultKind::failed, c.generation); return; }
        if (pending_) {
            // Unreachable with the adapter's ordering (a newer join always follows the leave for the
            // older one); kept bounded: at most one pending join, never a dropped obligation.
            if (!adapter_.join_wanted(pending_->generation)) {
                const auto old = pending_->generation; cancel_resolution(); pending_.reset();
                ++stats_.joins_not_wanted; deliver(ResultKind::failed, old);
            } else { ++stats_.joins_refused_busy; deliver(ResultKind::failed, c.generation); return; }
        }
        pending_ = Pending{c.generation, c.room};
        return;
    }
    ++stats_.leaves_taken;
    if (pending_ && pending_->generation == c.generation) {
        cancel_resolution();                                                  // I5: a lookup holds no resource.
        pending_.reset(); deliver(ResultKind::closed, c.generation);        // Never started: nothing held.
        return;
    }
    if (active_ && active_->generation == c.generation) { request_leave(t); return; }
    if (uncertain_ && uncertain_ == c.generation) return;                    // Closure unconfirmed: never closed.
    // Not in this owner's records. That does not establish confirmed retirement (another consumer
    // may hold it): fail closed. No terminal result, the slot stays owed, the owner is blocked.
    ++stats_.leaves_unknown; unknown_ = c.generation;
}

void BackendOwner::request_leave(std::uint64_t t) noexcept {
    if (active_->leave_requested) return;
    active_->leave_requested = true; active_->leave_started = t;
}

void BackendOwner::drive(std::uint64_t t) noexcept {
    if (open_phase(socket_->view().phase)) (void)socket_->step(socket_->view().token, t);  // Failures surface as phase.
    // I4: relay connection progress (connects, flushing, reading, automatic acceptance, re-opening)
    // before any bridge reads or writes this step.
    if (relay_io_) { relay_io_->pump(t); stats_.relay = relay_io_->relay_stats(); }
    if (active_) drain_events();
    if (active_) issue_operations(t);
    // Stage 4C.3C: pump the receive-only bridge every step while it is open, including through
    // the departure grace (the game's own 0x6205 flows out through the dry-run path meanwhile).
    if (active_ && active_->lobby_receive && active_->udp_opened && !active_->leave_issued) pump_receive(t);
    // Control and accepted receive/failure service precede bounded outbound work.
    if (active_ && active_->lobby_dry_run && active_->joined && !active_->leave_issued) process_lobby();
    if (active_ && lobby_mode_ == LobbyUdpMode::bidirectional) service_sends();
    if (active_ && questnet_ && active_->joined && !active_->leave_issued) { process_gameplay(); service_streams(); }
    settle();
}

// Stage 4C.3C: bounded inbound production. Every receive_lobby outcome is classified exactly
// once (owner identity: lobby_rx_bridge == enqueued + no_peer + udp_closed + queue_full +
// rejected). Source identity comes from the context frozen BEFORE physical receive; admission
// and delivery revalidate its original incarnation and full native lifetime token.
void BackendOwner::pump_receive(std::uint64_t t) noexcept {
    if (!lobby_bridge_ || !lobby_inbound_ || active_->leave_requested) return;
    // Cancellation/control progress always ran first. This attempt's time/work limits survive
    // request churn, even if a close is briefly observed between two opens.
    if (barrier_active_ && (t - barrier_started_ >= 1000 || barrier_remaining_ == 0)) {
        ++stats_.barrier_failures; stats_.lobby_in_flushed += adapter_.flush_receive(); force_close(); return;
    }
    ReceiveContext requested;
    if (!adapter_.receive_request(requested)) return;
    const auto h = socket_->health();
    if (!h.backend_joined || h.requires_control_closure) return;
    if (!receive_context_present_ || !same_receive_token(receive_context_.token, requested.token)) {
        if (barrier_active_) ++stats_.barrier_restarts;
        receive_context_ = requested; receive_context_present_ = true; barrier_ = {};
        card_relay_.retain(requested.peers.data(), requested.count);   // Departure, reentry, reuse.
    }
    if (!adapter_.receive_ready(receive_context_)) {
        if (!barrier_active_) {
            barrier_active_ = true; barrier_started_ = t; barrier_remaining_ = 256; ++stats_.barrier_attempts;
        }
        // Control publication has priority; do not spend receive work while it is backlogged.
        if (h.events != 0 || h.pending_control_events != 0) return;
        const auto before = barrier_;
        const auto s = lobby_bridge_->discard_receive_step(barrier_, barrier_remaining_, &receive_context_);
        stats_.barrier_socket_calls += barrier_.socket_calls - before.socket_calls;
        stats_.barrier_socket_discarded += barrier_.socket_discarded - before.socket_discarded;
        stats_.barrier_staged_discarded += barrier_.staged_discarded - before.staged_discarded;
        const auto after = socket_->health();
        if (now() - barrier_started_ >= 1000 || barrier_remaining_ == 0) {
            ++stats_.barrier_failures; stats_.lobby_in_flushed += adapter_.flush_receive(); force_close(); return;
        }
        if (s == Status::ok && after.events == 0 && after.pending_control_events == 0 &&
            after.backend_joined && !after.requires_control_closure &&
            adapter_.acknowledge_receive(receive_context_, fidelity_ ? now() : 0)) {
            if (send_fidelity_) send_fidelity_->activate(now());
            barrier_active_ = false; ++stats_.barrier_activated;
            return; // Ordinary reads start on a later bounded step, with this frozen context.
        }
        if ((s != Status::ok && s != Status::would_block && !pressure(s)) || barrier_remaining_ == 0) {
            ++stats_.barrier_failures; stats_.lobby_in_flushed += adapter_.flush_receive(); force_close();
        }
        return;
    }
    // Capture BEFORE physical reads. No re-resolution against a newer Adapter roster later.
    if (h.events != 0 || h.pending_control_events != 0) return;
    const ReceiveContext context = receive_context_;
    const auto core_generation = h.generation;
    const auto pumped = lobby_bridge_->pump_receive_only();
    // Terminal recv errors are detected/latching only: no endpoint invalidation or cleanup
    // has run. Revoke native delivery at the Adapter transaction before closing either socket.
    // Ordinary EAGAIN/EWOULDBLOCK/EINTR still return ok; unconsumed failures are not datagrams.
    if (pumped != Status::ok) {
        if (lobby_bridge_->is_open() &&
            (pumped == Status::would_block || pumped == Status::pending || pressure(pumped))) return;
        fail_receive_transport(); return;
    }
    for (std::size_t n = 0; n < options_.lobby_rx_per_step; ++n) {
        NativeLobbyDatagram d{};
        auto* evidence = fidelity_ && fidelity_->state.load(std::memory_order_acquire) == FidelityState::armed ? fidelity_input_.get() : nullptr;
        const auto received = lobby_bridge_->receive_lobby_result(d, evidence);
        const auto s = received.status;
        if (!received.consumed) {
            // Empty/backpressured API calls own no datagram. A consumed codec failure
            // (even allocation failure) below does own one and must still be counted.
            if (lobby_bridge_->is_open() &&
                (s == Status::would_block || s == Status::pending || pressure(s))) break;
            fail_receive_transport(); return;
        }
        ++stats_.lobby_rx_bridge;
        if (s != Status::ok) { ++stats_.lobby_rx_rejected; continue; }
        const auto diag=[&](const char* stage,int status=0,std::uint64_t inc=0) {
            registration_note(stage,d.bytes.data(),d.bytes.size(),true,context.token.generation,d.source,inc,status,
                0,context.token.epoch,context.token.revision,0,d.source_port,d.destination_port); };
        const auto health = socket_->health();
        if (d.generation != core_generation || health.generation != core_generation || health.events ||
            health.pending_control_events || !health.backend_joined || health.requires_control_closure) {
            diag("registration.receive_closed"); ++stats_.lobby_rx_udp_closed; continue;
        }
        const PeerTicket* ticket = nullptr;
        for (std::size_t i = 0; i < context.count; ++i)
            if (context.peers[i].mac == d.source) ticket = &context.peers[i];
        if (!ticket) { diag("registration.no_peer"); ++stats_.lobby_rx_no_peer; continue; }
        if (lobby_mode_ == LobbyUdpMode::bidirectional && d.source_port == kLobbyPort) {
            card_actions_.clear();
            const auto card = card_relay_.inbound(*ticket, d.bytes.data(), d.bytes.size(), now(), card_actions_);
            if (card != GuildCardDisposition::not_card) {
                ++stats_.lobby_rx_card; dispatch_card(context); stats_.guild_card = card_relay_.stats(); continue;
            }
        }
        const auto pushed = adapter_.admit_receive(context, *ticket, d.source_port,
            native_lobby_critical(d.bytes.data(), d.bytes.size()), d.bytes.data(), d.bytes.size(), evidence, evidence ? now() : 0);
        diag("registration.queue",static_cast<int>(pushed),ticket->incarnation);
        if (pushed == InboundLobbyQueue::Push::too_large) { ++stats_.lobby_rx_rejected; continue; }
        if (pushed == InboundLobbyQueue::Push::dropped_full_critical) { ++stats_.lobby_rx_queue_full; continue; }
        if (pushed == InboundLobbyQueue::Push::udp_closed_epoch || pushed == InboundLobbyQueue::Push::closed) {
            ++stats_.lobby_rx_udp_closed; continue;
        }
        ++stats_.lobby_rx_enqueued;
        // Stage 4E.3: a 0x6004 the game will answer owes its sender one 0x6005.
        if (lobby_mode_ == LobbyUdpMode::bidirectional && d.source_port == kLobbyPort) {
            identify_gate_.inbound(*ticket, d.bytes.data(), d.bytes.size()); sync_identify_stats();
        }
    }
    if (questnet_) receive_gameplay(context, core_generation);
}

void BackendOwner::fail_receive_transport() noexcept {
    // Revoke/copy exclusion and exact flush precede remaining socket cleanup. The existing
    // forced path closes UDP before control and retains any uncertain retirement obligation.
    stats_.lobby_in_flushed += adapter_.flush_receive();
    receive_context_present_ = barrier_active_ = false;
    force_close();
}

// Closes the receive-only bridge. Returns false when the UDP closure is uncertain; the caller
// must then block the owner exactly like an uncertain control close. Graceful (departure): the
// bridge stayed open through the 500 ms grace and closes before PRO DISCONNECT. Forced (failure,
// deadline, shutdown, server loss): immediate. Never runs on a game thread.
bool BackendOwner::close_udp_bridge(bool graceful) noexcept {
    if (!lobby_bridge_) return true;
    if (lobby_bridge_->state() == PdpBridgeState::closed) return true;
    if (lobby_bridge_->state() == PdpBridgeState::closure_uncertain) {
        ++stats_.udp_uncertain_closes;
        return false;
    }
    const Status s = lobby_bridge_->close();
    if (s == Status::ok) {
        if (graceful) ++stats_.udp_graceful_closes; else ++stats_.udp_forced_closes;
        if (lobby_inbound_) stats_.lobby_in_flushed += adapter_.flush_receive();
        return true;
    }
    if (lobby_inbound_) stats_.lobby_in_flushed += adapter_.flush_receive();
    ++stats_.udp_uncertain_closes;               // Never retried, never reopened.
    return false;
}

// Stage 4C.3B dry run: translate queued native lobby datagrams with this session's registry and
// codec gate. Dry-run/receive-only suppress transmission. Bidirectional adds the independent
// eligibility policy and submits frozen routes; service_sends owns final authorization.
void BackendOwner::process_lobby() noexcept {
    if (!lobby_outbound_) return;
    const bool transmit = lobby_mode_ == LobbyUdpMode::bidirectional;
    if (transmit && (active_->leave_requested || !adapter_.receive_ready(receive_context_))) {
        stats_.lobby_flushed += lobby_outbound_->flush();
        if (lobby_bridge_) lobby_bridge_->cancel_native_sends();
        return;
    }
    static thread_local OutboundLobbyEntry entry;          // 8 KiB: off the owner's stack.
    if (transmit) card_relay_.expire(now());
    for (std::size_t n = 0; n < options_.lobby_per_step && active_; ++n) {
        if (!lobby_outbound_->pop(entry)) break;
        ++stats_.lobby_dequeued;
        const auto diag=[&](const char* stage,int status=0) { registration_note(stage,entry.bytes.data(),entry.size,true,
            entry.destination.generation,entry.destination.mac,entry.destination.incarnation,status,entry.sequence,
            entry.stamp.lifetime.epoch,entry.stamp.lifetime.revision); };
        diag("registration.dequeued");
        if (entry.destination.generation != active_->generation) { diag("registration.stale_generation"); ++stats_.lobby_stale_generation; continue; }
        if (!adapter_.ticket_valid(entry.destination) || (transmit && !adapter_.outbound_valid(entry.stamp))) { diag("registration.stale_peer"); ++stats_.lobby_stale_peer; continue; }
        if (transmit && now() - entry.enqueued_ms >= 5000) { diag("registration.expired"); ++stats_.lobby_expired; continue; }
        if (transmit) {
            card_actions_.clear();
            const auto card = card_relay_.outbound({entry.destination, entry.stamp}, receive_context_.peers.data(),
                                                   receive_context_.count, entry.bytes.data(), entry.size, now(), card_actions_);
            if (card != GuildCardDisposition::not_card) { dispatch_card(receive_context_); continue; }
        }
        submit_lobby(entry, transmit);
    }
    stats_.guild_card = card_relay_.stats();
}

// Translates, taps and (bidirectional) submits one native-form lobby datagram.
void BackendOwner::submit_lobby(const OutboundLobbyEntry& entry, bool transmit) noexcept {
    const LobbyInput input{entry.bytes.data(), entry.size};
    LobbyBytes psp;
    const Status s = socket_->translate_outbound_lobby(entry.destination.broadcast ? kBroadcastMac : entry.destination.mac, input, psp);
    if (s == Status::ok) ++stats_.lobby_translated; else ++stats_.lobby_rejected;
    if (lobby_tap_) {
        LobbyTranslation t;
        t.generation = entry.destination.generation; t.sequence = entry.sequence; t.broadcast = entry.destination.broadcast;
        t.key = native_lobby_key(entry.bytes.data(), entry.size);
        t.records = inspect_lobby_datagram_layout(LobbyDirection::native_to_psp, input).records;
        t.status = s; t.native = entry.bytes.data(); t.native_size = entry.size;
        if (s == Status::ok) { t.psp = psp.data(); t.psp_size = psp.size(); }
        lobby_tap_->outbound(t);
    }
    const auto diag=[&](const char* stage,int status=0) { registration_note(stage,entry.bytes.data(),entry.size,true,
        entry.destination.generation,entry.destination.mac,entry.destination.incarnation,status,entry.sequence); };
    diag("registration.translation",static_cast<int>(s));
    if (s != Status::ok) return;
    if (!transmit) { diag("registration.mode_suppressed"); ++stats_.lobby_mode_suppressed; return; }
    if (!outbound_lobby_eligible(entry.bytes.data(), entry.size)) { diag("registration.ineligible"); ++stats_.lobby_eligibility_suppressed; return; }
    // Stage 4E.3 (section 36): before the local 0x6201, a 0x6005 goes out only as a reply to its
    // addressee's 0x6004; the game's unsolicited announcement would make a PSP count the joiner twice.
    const bool permitted = identify_gate_.outbound(entry.destination.generation, receive_context_.peers.data(),
                                                   receive_context_.count, entry.bytes.data(), entry.size);
    sync_identify_stats();
    diag(permitted?"registration.eligible":"registration.identify_suppressed");
    if (!permitted) return;
    PdpBridgeSubmit submitted;
    if (!lobby_bridge_ || lobby_bridge_->submit_native_lobby(entry, submitted) != Status::ok) { diag("registration.routing_refused"); ++stats_.lobby_routing_refused; }
    else { diag("registration.submitted"); ++stats_.lobby_submitted; identify_gate_.transmitted(entry.destination.generation, entry.bytes.data(), entry.size); }
}

void BackendOwner::sync_identify_stats() noexcept {
    const auto g = identify_gate_.stats();
    stats_.lobby_identify_requests = g.requests; stats_.lobby_identify_answered = g.answered;
    stats_.lobby_identify_suppressed = g.suppressed;
}

// Relay outputs: to_remote along the stored route, revalidated like a queued entry; to_local into
// the game's receive queue as critical lobby records from the remote hunter's ticket.
void BackendOwner::dispatch_card(const ReceiveContext& context) noexcept {
    static thread_local OutboundLobbyEntry out;          // 8 KiB: off the owner's stack.
    for (const auto& a : card_actions_) {
        if (a.bytes.size() > out.bytes.size()) { ++stats_.card_stale; continue; }
        if (a.kind == GuildCardAction::Kind::to_remote) {
            const auto& d = a.route.destination;
            if (!active_ || d.generation != active_->generation || !adapter_.ticket_valid(d) ||
                !adapter_.outbound_valid(a.route.stamp)) { ++stats_.card_stale; continue; }
            out.destination = d; out.port = kLobbyPort; out.stamp = a.route.stamp;
            out.sequence = 0; out.enqueued_ms = now(); out.size = a.bytes.size();
            std::copy(a.bytes.begin(), a.bytes.end(), out.bytes.begin());
            ++stats_.card_tx;
            submit_lobby(out, true);
            continue;
        }
        const PeerTicket* ticket = nullptr;
        for (std::size_t i = 0; i < context.count; ++i)
            if (context.peers[i].mac == a.peer) ticket = &context.peers[i];
        if (!ticket) { ++stats_.card_no_peer; continue; }
        const auto pushed = adapter_.admit_receive(context, *ticket, kLobbyPort, true, a.bytes.data(), a.bytes.size());
        if (pushed == InboundPush::ok || pushed == InboundPush::evicted_oldest_normal) ++stats_.card_rx;
        else ++stats_.card_rx_refused;
    }
}

void BackendOwner::service_sends() noexcept {
    if (!lobby_bridge_ || !send_permit_ || !active_ || !active_->joined || active_->leave_requested ||
        !adapter_.receive_ready(receive_context_)) {
        if (lobby_bridge_) lobby_bridge_->cancel_native_sends();
        return;
    }
    // One permit is reused only after settlement. No Adapter/queue lock spans prepare,
    // Session, syscall, bookkeeping, callbacks or close. Every pending destination is one-shot.
    for (std::size_t n = 0; n < 8; ++n) {
        const auto h = socket_->health();
        if (!h.backend_joined || h.requires_control_closure || h.events || h.pending_control_events) break;
        const auto prepared = lobby_bridge_->prepare_native_send(*send_permit_);
        if (prepared != Status::ok) break;
        const auto checked = socket_->health();
        if (checked.events || checked.pending_control_events) break; // Defer uncommitted work; do not discard a destination.
        const bool authorized = checked.backend_joined && !checked.requires_control_closure && adapter_.commit_send(*send_permit_);
        const auto sent = lobby_bridge_->finish_native_send(*send_permit_, authorized);
        adapter_.settle_send(*send_permit_);
        if (sent == Status::transport_failure) { fail_receive_transport(); break; }
    }
    std::vector<PdpBridgeSend> completed;
    (void)lobby_bridge_->drain_sends(completed); // A failed allocation retains results/backpressure.
}

void BackendOwner::flush_lobby() noexcept {
    if (lobby_outbound_) stats_.lobby_flushed += lobby_outbound_->flush();
    if (gameplay_outbound_) stats_.gameplay_tx_flushed += gameplay_outbound_->flush();
    if (lobby_inbound_) stats_.lobby_in_flushed += receives(lobby_mode_)
        ? adapter_.flush_receive() : lobby_inbound_->flush();
    receive_context_present_ = barrier_active_ = false; barrier_ = {};
    card_relay_.reset(); card_actions_.clear(); stats_.guild_card = card_relay_.stats();
}

void BackendOwner::drain_events() noexcept {
    for (std::size_t b = 0; b < options_.event_batches_per_step && active_; ++b) {
        std::vector<SessionEvent> events;
        if (socket_->poll_events(32, events) != Status::ok || events.empty()) return;
        for (const auto& e : events) {
            if (!active_) return;
            auto& a = *active_;
            if (const auto* r = std::get_if<SessionControlResult>(&e.data)) {
                if (r->original.kind == ProOperationKind::login && r->status == Status::ok) a.login_done = true;
                else if (r->original.kind == ProOperationKind::join && r->status == Status::ok && r->joined_roster) {
                    a.joined = true;
                    if (a.leave_requested) ++stats_.late_results_suppressed;    // Late success after cancel.
                    else if (a.lobby_receive && !a.udp_opened) {
                        // Stage 4C.3C (review refinement 1): the joined result — the game-visible
                        // matchmaking success — is NOT published until the receive-only binds
                        // succeed. PdpBridge::open binds the exact local endpoints (10000 and
                        // 20001) in this joined generation. On failure the session is force-closed
                        // before anything was published: the settled close delivers the terminal
                        // result for the still-pending attempt (first flag -1), the PRO join is
                        // torn down, and no transient successful hall entry can exist.
                        const Status bo = lobby_bridge_ ? lobby_bridge_->open() : Status::invalid_state;
                        if (bo != Status::ok) {
                            ++stats_.udp_open_failures;
                            force_close();
                            return;
                        }
                        a.udp_opened = true; ++stats_.udp_opens;
                        deliver(ResultKind::joined, a.generation, &*r->joined_roster);
                    }
                    else deliver(ResultKind::joined, a.generation, &*r->joined_roster);
                }
                // Failed login/join: the Session blocks control; ControlSocket closes on its next step.
            } else if (const auto* m = std::get_if<SessionMembershipChange>(&e.data)) {
                const auto h = socket_->health();
                if (!a.joined || a.leave_requested || !h.backend_joined || h.requires_control_closure ||
                    m->generation != h.generation || m->roster.generation != m->generation || !m->roster.membership_active) {
                    ++stats_.late_results_suppressed; continue;
                }
                deliver(ResultKind::roster, a.generation, &m->roster);
            }
        }
    }
}

void BackendOwner::issue_operations(std::uint64_t t) noexcept {
    auto& a = *active_;
    const auto v = socket_->view();
    if (!open_phase(v.phase)) return;
    if (a.leave_requested) {
        if (!a.leave_issued) {
            const auto h = socket_->health();
            if (v.phase == ControlSocketPhase::connected && a.joined && h.backend_joined && !h.requires_control_closure) {
                // Departure grace (§7 of the 4C.2.1 contract): control, time and membership keep
                // running so the departure is observed before PRO DISCONNECT. Nothing is published.
                if (t - a.leave_started < options_.departure_grace_ms) return;
                // Stage 4C.3C (§9.5 ordering): the UDP bridge closes at the END of the grace and
                // BEFORE PRO DISCONNECT, so the game's own departure is still observed. An
                // uncertain UDP close blocks the owner like an uncertain control close: the leave
                // is not issued and no new session can start.
                if (a.lobby_receive && a.udp_opened) {
                if (!close_udp_bridge(true)) {
                    uncertain_ = a.generation;
                    force_close();
                    return;
                }
                }
                ProOperationToken token{}; const auto s = socket_->leave(token);
                if (s == Status::ok) { a.leave_issued = true; ++stats_.graceful_leaves; }
                else if (s != Status::would_block && !pressure(s)) { force_close(); return; }   // Retry receipt/pressure later.
            } else { force_close(); return; }                     // Not joined: nothing to announce.
        }
        if (open_phase(socket_->view().phase) && t - a.leave_started >= options_.departure_grace_ms + options_.leave_timeout_ms) {
            ++stats_.leave_timeouts; force_close();
        }
        return;
    }
    if (v.phase != ControlSocketPhase::connected) return;
    ProOperationToken token{};
    if (!a.login_issued) {
        const auto s = socket_->login(token);
        if (s == Status::ok) a.login_issued = true; else if (!pressure(s)) protocol_error();
        return;
    }
    if (a.login_done && !a.join_issued) {
        const auto s = socket_->join(token);
        if (s == Status::ok) a.join_issued = true; else if (!pressure(s)) protocol_error();
    }
}

void BackendOwner::force_close() noexcept {
    // Stage 4C.3C (§9.5 forced ordering): UDP first, immediately and without grace, then the
    // control socket. An uncertain UDP close blocks the owner like an uncertain control close;
    // the control close still proceeds so no control resource leaks, and the uncertain marker
    // forbids every later session regardless of the control outcome.
    if (lobby_bridge_ && active_ && active_->lobby_receive) {
        if (active_->udp_opened &&
            (lobby_bridge_->state() == PdpBridgeState::open ||
             lobby_bridge_->state() == PdpBridgeState::degraded)) {
            if (!close_udp_bridge(false)) uncertain_ = active_->generation;
        } else if (lobby_bridge_->state() == PdpBridgeState::closure_uncertain) {
            uncertain_ = active_->generation;
        }
    }
    ++stats_.forced_closes; (void)socket_->shutdown();       // Invalidates the Session, single close.
}

void BackendOwner::protocol_error() noexcept { ++stats_.protocol_errors; if (active_ && socket_) force_close(); }

void BackendOwner::note_start_failure(std::uint64_t generation, StartOperation operation, Status status, int error) noexcept {
    ++stats_.start_failure_records;
    stats_.last_start_failure = StartFailure{generation, operation, status, error};
}

// Reads the failing operation from the ControlSocket's own trace before the socket is retired.
// Each trace entry stores the errno captured right after that syscall, so a later close failure
// (which also updates the view's error) cannot overwrite it. A LAN preflight refusal is traced as
// `bind` without a descriptor; a real bind always has one.
StartFailure BackendOwner::classify_start_failure(std::uint64_t generation, Status returned) const noexcept {
    std::vector<ControlSocketDiagnostic> trace;
    if (socket_ && socket_->diagnostics(trace) == Status::ok) {
        for (auto it = trace.rbegin(); it != trace.rend(); ++it) {
            if (it->status == Status::ok || it->status == Status::pending) continue;
            StartOperation op = StartOperation::none;
            switch (it->action) {
            case ControlSocketAction::open: op = StartOperation::socket_open; break;
            case ControlSocketAction::configure: op = StartOperation::configure; break;
            case ControlSocketAction::bind: op = it->token.descriptor < 0 ? StartOperation::preflight : StartOperation::bind; break;
            case ControlSocketAction::connect: op = StartOperation::connect; break;
            default: continue;                     // failure/close entries come after the cause.
            }
            return StartFailure{generation, op, it->status, it->error};
        }
    }
    return StartFailure{generation, StartOperation::start_check, returned, socket_ ? socket_->view().error : 0};
}

void BackendOwner::retire_socket() noexcept {
    const auto v = socket_->view();
    ++stats_.terminal_records; if (active_) stats_.terminal_generation = active_->generation;
    stats_.terminal_socket = v; stats_.terminal_health = socket_->health();
    stats_.sessions_opened += v.opened; stats_.confirmed_closes += v.confirmed_closes;
    stats_.rejected_peers += socket_->health().rejected_peers;
}

void BackendOwner::settle() noexcept {
    if (!active_) return;
    const auto phase = socket_->view().phase;
    if (phase == ControlSocketPhase::closed) {
        // Confirmed LOCAL close only (DISCONNECT already written for a joined session). This does not
        // independently confirm server-side membership removal, which PRO never acknowledges. A fresh ControlSocket is used
        // for the next generation, so nothing from this one can leak into it.
        retired_receive_accounting_ = receive_accounting();
        const auto a = *active_;
        stats_.terminal_generation = a.generation;
        active_.reset();
        // Stage 4C.3C: the bridge may still be open (paths that close the control socket without
        // force_close, e.g. a server-side reset observed as closed). Close it now, before the
        // socket is destroyed; an uncertain outcome blocks the owner for the process lifetime.
        bool udp_uncertain = false;
        if (lobby_bridge_ && a.lobby_receive && a.udp_opened) {
            if (!close_udp_bridge(false)) {
                uncertain_ = a.generation;
                udp_uncertain = true;
            }
        }
        flush_lobby(); close_streams();
        retired_receive_accounting_ = receive_accounting(); lobby_bridge_.reset();
        retire_socket(); socket_.reset(); retire_data_plane();
        if (udp_uncertain || uncertain_ == a.generation)
            deliver(ResultKind::lost, a.generation);
        else
            deliver(a.joined || a.leave_requested ? ResultKind::closed : ResultKind::failed, a.generation);
    } else if (phase == ControlSocketPhase::closure_uncertain) {
        retired_receive_accounting_ = receive_accounting();
        const auto g = active_->generation; active_.reset();
        if (lobby_bridge_) {
            if (lobby_bridge_->state() == PdpBridgeState::closure_uncertain)
                uncertain_ = g;
            else if (!close_udp_bridge(false))
                uncertain_ = g;
        }
        flush_lobby(); close_streams();
        // The socket (and the Session holding transport resources) is retained, so the data-plane
        // io it borrows is retained with it; nothing is closed twice.
        retired_receive_accounting_ = receive_accounting(); lobby_bridge_.reset();
        retire_socket(); ++stats_.uncertain_closes; uncertain_ = g;   // Socket retained, never reset.
        deliver(ResultKind::lost, g);
    }
}

// ---------------------------------------------------------------- I5 host-name resolution
// A relay profile whose host is a name is resolved before anything else of the session exists.
// The lookup runs on the resolver's worker; this thread only polls. The join stays pending (no
// descriptor, no Session), so a leave, a newer join, a deadline or shutdown withdraws it exactly as
// before and the lookup is abandoned. Exactly one address is used: the first IPv4 result, checked
// against the internet policy. Failure ends the join; nothing else is tried.
void BackendOwner::cancel_resolution() noexcept {
    if (!pending_ || !pending_->ticket) return;
    resolver_.cancel(pending_->ticket); pending_->ticket = 0; ++stats_.resolve_cancelled;
}
void BackendOwner::fail_resolution(Status status, int error) noexcept {
    const auto g = pending_->generation; cancel_resolution(); pending_.reset();
    ++stats_.create_failures; note_start_failure(g, StartOperation::resolve, status, error);
    deliver(ResultKind::failed, g);
}
bool BackendOwner::resolve_pending(std::uint64_t t) noexcept {
    Pending& p = *pending_;
    if (p.resolved) return true;
    // Refusals belong to start_pending, which reports them as before (and abandons any lookup).
    if (blocked() || !adapter_.join_wanted(p.generation)) return true;
    std::string host;
    try {
        const NativeConfig c = adapter_.config();
        if (c.profile.transport != ServerTransport::relay || !session_supported(c.profile)) return true;
        Ipv4Address literal{};
        if (parse_ipv4(c.profile.host, literal) == Status::ok) return true;   // No lookup for a literal.
        host = c.profile.host;
    } catch (const std::bad_alloc&) { return true; }
    if (!p.ticket) {
        p.ticket = resolver_.start(host);
        if (!p.ticket) { ++stats_.resolve_unavailable; fail_resolution(Status::resource_exhausted, 0); return false; }
        p.resolve_started = t; ++stats_.resolve_started; return false;
    }
    const ResolveResult r = resolver_.poll(p.ticket);
    if (r.state == ResolveState::pending) {
        if (t - p.resolve_started >= options_.resolve_timeout_ms) {
            ++stats_.resolve_timeouts; stats_.resolve_last_ms = t - p.resolve_started; stats_.resolve_last_count = 0; stats_.resolve_last_error = 0;
            fail_resolution(Status::timeout, 0);
        }
        return false;
    }
    p.ticket = 0;
    stats_.resolve_last_ms = t - p.resolve_started; stats_.resolve_last_count = r.ipv4_count; stats_.resolve_last_error = r.error;
    if (r.state != ResolveState::resolved) { ++stats_.resolve_failed; fail_resolution(r.status == Status::ok ? Status::transport_failure : r.status, r.error); return false; }
    if (!internet_server_address(r.address)) { ++stats_.resolve_refused; fail_resolution(Status::invalid_endpoint, 0); return false; }
    ++stats_.resolve_resolved; p.resolved = r.address;
    return true;
}

void BackendOwner::start_pending(std::uint64_t t) noexcept {
    if (!resolve_pending(t)) return;                  // I5: still resolving, or ended (delivered).
    cancel_resolution();                              // A refusal below must not leave a lookup behind.
    const auto p = *pending_; pending_.reset();
    if (blocked()) { ++stats_.joins_refused_blocked; deliver(ResultKind::failed, p.generation); return; }
    // Early check: avoids preparing a socket for a join that is already cancelled or expired.
    if (!adapter_.join_wanted(p.generation)) { ++stats_.joins_not_wanted; deliver(ResultKind::failed, p.generation); return; }
    NativeConfig c; SessionConfiguration sc; bool relay = false;
    try {
        c = adapter_.config();
        // I1: this copy is the session's configuration, including its server profile; nothing
        // re-reads the selection while the session lives. LAN and relay profiles start (I5: relay
        // hosts may be names or public addresses); the direct internet transport is refused here,
        // before any socket.
        if (!session_supported(c.profile)) {
            ++stats_.profiles_refused; ++stats_.create_failures;
            note_start_failure(p.generation, StartOperation::configuration, Status::unsupported_profile, 0);
            deliver(ResultKind::failed, p.generation); return;
        }
        if (lobby_mode_ == LobbyUdpMode::bidirectional && c.lobby_udp != LobbyUdpMode::bidirectional) {
            ++stats_.create_failures; deliver(ResultKind::failed, p.generation); return;
        }
        if (!same_room(p.room, c.hall.room)) { ++stats_.protocol_errors; deliver(ResultKind::failed, p.generation); return; }
        relay = c.profile.transport == ServerTransport::relay;
        if (relay) {
            // I4/I5: the PRO and relay servers share the profile's host: an IPv4 literal, or the
            // address resolved for this session. The internet policy governs both endpoints; the
            // LAN block of mhnet.json (explicit local address, peer allowlist) belongs to the LAN
            // profile and is not used. Peers come from PRO membership and are addressed by MAC.
            Ipv4Address host{};
            if (parse_ipv4(c.profile.host, host) != Status::ok) {
                if (!p.resolved) {
                    ++stats_.profiles_refused; ++stats_.create_failures;
                    note_start_failure(p.generation, StartOperation::configuration, Status::unsupported_profile, 0);
                    deliver(ResultKind::failed, p.generation); return;
                }
                host = *p.resolved;
            }
            const TransportEndpoint server{host, c.profile.pro_port};
            Ipv4Address chosen{};
            const Status r = select_internet_interface(server, interfaces_ ? *interfaces_ : posix_local_interfaces(), chosen);
            if (r != Status::ok) {
                ++stats_.create_failures; note_start_failure(p.generation, StartOperation::preflight, r, 0);
                deliver(ResultKind::failed, p.generation); return;
            }
            ++stats_.local_auto_selected;
            sc.internet = InternetPolicy{chosen, server};
            c.lan = LanPolicy{}; c.lan.local = chosen; c.lan.server = server;   // Endpoints only (never validated as LAN).
        } else if (c.lan.local == Ipv4Address{}) {
            // Automatic local address, resolved for every session: follows network changes.
            Ipv4Address chosen{};
            const Status r = select_local_interface(c.lan.server, interfaces_ ? *interfaces_ : posix_local_interfaces(), chosen);
            if (r != Status::ok) {
                ++stats_.create_failures; note_start_failure(p.generation, StartOperation::preflight, r, 0);
                deliver(ResultKind::failed, p.generation); return;
            }
            c.lan.local = chosen; ++stats_.local_auto_selected;
        }
        sc.local = PeerConfig{c.mac, c.lan.local, c.nickname}; sc.server = c.lan.server;
        sc.room = c.hall.room; sc.control = options_.control;
        if (!relay) sc.lan = c.lan;                     // LAN profiles: the LAN policy, unchanged.
        if (relay) { sc.relay = true; sc.pdp.profile = sc.ptp.profile = transport_profile(c.profile); }
        // Stage 4C.3B: the hall codec gate is needed to translate real hall traffic in the dry
        // run. Stage 4C.3C: receive-only shares it (both directions translate through it).
        sc.experimental_hall = (c.lobby_udp == LobbyUdpMode::dry_run || receives(c.lobby_udp)) &&
                               (lobby_outbound_ != nullptr || receives(lobby_mode_));
        // Stage 4D.2C: QuestNet gameplay only when the runtime enabled it and the config still does.
        if (questnet_ && c.questnet && sc.experimental_hall) {
            sc.questnet_gameplay = true;
            sc.ptp.ephemeral_connector_ports = true;
            // Transport deadlines sit beyond the games' own 15.0 connect deadline and 10.0 retry,
            // so the original timers decide; MHNet never retries a connection by itself.
            sc.ptp.connect_timeout_ms = 20000; sc.ptp.accept_timeout_ms = 60000; sc.ptp.write_timeout_ms = 10000;
        }
    } catch (const std::bad_alloc&) {
        ++stats_.create_failures; note_start_failure(p.generation, StartOperation::configuration, Status::resource_exhausted, 0);
        deliver(ResultKind::failed, p.generation); return;
    }
    ControlSocketOptions so;
    so.source = TransportEndpoint{c.lan.local, 0}; so.interfaces = interfaces_;
    so.connect_timeout_ms = options_.connect_timeout_ms; so.work_per_step = options_.work_per_step;
    std::unique_ptr<ControlSocket> created;
    // Accounting belongs to this resource-start attempt, including synchronous failures.
    // Never label a fresh/failed attempt with the previous retired session's totals.
    retired_receive_accounting_ = {};
    retired_receive_accounting_.native_generation = p.generation;
    session_barrier_raw_base_ = stats_.barrier_socket_discarded;
    session_barrier_staged_base_ = stats_.barrier_staged_discarded;
    session_lobby_base_ = stats_.lobby_rx_bridge;
    // Stage 4C.3C: in receive-only mode the owner owns the PDP data plane and passes it to the
    // ControlSocket as the explicit data io (replacing the fail-closed ClosedDataIo). The io
    // and bridge live for this generation only and are retired with the session.
    relay_session_ = relay;
    if (relay) ++stats_.relay_sessions;
    if (receives(lobby_mode_) && relay) {
        // I4: one relay backend carries both PDP endpoints and every PTP stream; it takes the place
        // of PdpSocketIo/PtpSocketIo under the same bridges and send policy.
        RelayIoOptions ro;
        ro.server = {c.lan.server.ipv4, c.profile.relay_port}; ro.local = c.lan.local; ro.mac = c.mac;
        ro.offset = c.profile.port_offset;
        ro.pdp_policy = lobby_mode_ == LobbyUdpMode::bidirectional ? PdpSendPolicy::native_permit : PdpSendPolicy::blocked;
        try { relay_io_.reset(new RelayIo(ro, tcp_calls_ ? *tcp_calls_ : posix_ptp_socket_syscalls())); }
        catch (const std::bad_alloc&) {
            retire_data_plane();
            ++stats_.create_failures; note_start_failure(p.generation, StartOperation::configuration, Status::resource_exhausted, 0);
            deliver(ResultKind::failed, p.generation); return;
        }
        if (relay_io_->configuration_status() != Status::ok) {
            retire_data_plane();
            ++stats_.create_failures; note_start_failure(p.generation, StartOperation::configuration, Status::invalid_argument, 0);
            deliver(ResultKind::failed, p.generation); return;
        }
    } else if (receives(lobby_mode_)) {
        try {
            lobby_io_.reset(new PdpSocketIo(udp_calls_ ? *udp_calls_ : posix_pdp_socket_syscalls(),
                lobby_mode_ == LobbyUdpMode::bidirectional ? PdpSendPolicy::native_permit : PdpSendPolicy::blocked));
            if (sc.questnet_gameplay) {
                ptp_io_.reset(new PtpSocketIo(tcp_calls_ ? *tcp_calls_ : posix_ptp_socket_syscalls()));
                data_io_.reset(new DataSocketIo(*lobby_io_, *ptp_io_));
            }
        } catch (const std::bad_alloc&) {
            retire_data_plane();
            ++stats_.create_failures; note_start_failure(p.generation, StartOperation::configuration, Status::resource_exhausted, 0);
            deliver(ResultKind::failed, p.generation); return;
        }
    }
    SimulatedTransportIo* data_io = relay_io_ ? static_cast<SimulatedTransportIo*>(relay_io_.get())
                                  : data_io_ ? static_cast<SimulatedTransportIo*>(data_io_.get()) : lobby_io_.get();
    const Status made = data_io ? ControlSocket::create(sc, so, created, calls_, *data_io) : ControlSocket::create(sc, so, created, calls_);
    if (made != Status::ok) {
        retire_data_plane();
        ++stats_.create_failures; note_start_failure(p.generation, StartOperation::create, made, 0);
        deliver(ResultKind::failed, p.generation); return;
    }
    // Final authorization boundary. Configuration copying and ControlSocket::create (including its
    // LAN interface check) are done; the next call that can acquire a resource is start(). The
    // query and start() are separate calls, not an atomic operation: a cancel or expiry that the
    // adapter applies before join_wanted() returns prevents the start; one applied after it is an
    // ordinary cancel of a started join (its leave arrives on the next step and is cleaned up).
    if (!adapter_.join_wanted(p.generation)) {
        ++stats_.joins_withdrawn_at_start; deliver(ResultKind::failed, p.generation); return;   // No descriptor exists yet.
    }
    socket_ = std::move(created);
    // Receive-only blocks submission and socket sends. Bidirectional uses only native permits.
    // Both open after PRO join, before publishing native joined success.
    if (receives(lobby_mode_) && datagram_io()) {
        try {
            PdpBridgeOptions bo;
            bo.experimental_hall = sc.experimental_hall;   // Must equal the Session configuration.
            bo.transmit = lobby_mode_ == LobbyUdpMode::bidirectional;
            bo.native_permits = bo.transmit;
            bo.gameplay = sc.questnet_gameplay;
            lobby_bridge_.reset(new PdpBridge(*socket_->data_plane_session(), *datagram_io(), bo));
            if (ptp_io_) ptp_bridge_.reset(new PtpBridge(*socket_->data_plane_session(), *ptp_io_));
            else if (relay_io_ && sc.questnet_gameplay) ptp_bridge_.reset(new PtpBridge(*socket_->data_plane_session(), *relay_io_));
            if (send_fidelity_) lobby_bridge_->observe_sends(send_fidelity_);
        } catch (const std::bad_alloc&) {
            ++stats_.create_failures; note_start_failure(p.generation, StartOperation::configuration, Status::resource_exhausted, 0);
            lobby_bridge_.reset(); ptp_bridge_.reset(); socket_.reset(); retire_data_plane();
            deliver(ResultKind::failed, p.generation); return;
        }
    }
    const auto s = socket_->start(now());                      // Fresh monotonic time for the connect deadline.
    if (s == Status::pending || s == Status::ok) {
        active_ = Active{p.generation}; active_->lobby_dry_run = sc.experimental_hall;
        active_->lobby_receive = receives(lobby_mode_); ++stats_.joins_started; return;
    }
    ++stats_.start_failures;
    { const StartFailure f = classify_start_failure(p.generation, s); note_start_failure(f.generation, f.operation, f.status, f.error); }
    if (socket_->view().phase == ControlSocketPhase::closure_uncertain) {
        retire_socket(); ++stats_.uncertain_closes; uncertain_ = p.generation;
        retired_receive_accounting_ = receive_accounting(); lobby_bridge_.reset(); ptp_bridge_.reset();
        deliver(ResultKind::lost, p.generation); return;   // Socket retained: its data io stays alive.
    }
    retired_receive_accounting_ = receive_accounting();
    retire_socket(); socket_.reset();                          // Descriptor (if any) confirmed closed.
    lobby_bridge_.reset(); retire_data_plane();
    deliver(ResultKind::failed, p.generation);
}

// ---------------------------------------------------------------- Stage 4D.2C QuestNet gameplay
// Data-plane objects are destroyed only after the Session that borrows them (socket_) is gone.
void BackendOwner::retire_data_plane() noexcept {
    ptp_bridge_.reset();
    if (socket_) return;
    if (relay_io_) stats_.relay = relay_io_->relay_stats();
    data_io_.reset(); ptp_io_.reset(); lobby_io_.reset(); relay_io_.reset();
}
void BackendOwner::close_streams() noexcept {
    // Session cleanup closes the Session's PTP handles; here only the native view is retired.
    for (auto& l : links_) l.reset();
    if (streams_) streams_->reset();
}
// Native gameplay datagrams (port 20001) -> Session gameplay filter -> one-shot UDP. Lifetime checks
// mirror the lobby path (generation, peer ticket, outbound stamp, receive-ready context).
void BackendOwner::process_gameplay() noexcept {
    if (!gameplay_outbound_) return;
    if (Session* session = socket_ ? socket_->data_plane_session() : nullptr) {
        stats_.quest_participants = session->quest_participants();
        const auto g = session->gameplay_stats();
        stats_.vectors_to_native = g.vectors_to_native; stats_.vector_departed_to_native = g.vector_departed_to_native;
        stats_.vector_failed_to_native = g.vector_failed_to_native;
    }
    if (!lobby_bridge_ || active_->leave_requested || !adapter_.receive_ready(receive_context_)) {
        stats_.gameplay_tx_flushed += gameplay_outbound_->flush(); return;
    }
    static thread_local OutboundLobbyEntry entry;
    for (std::size_t n = 0; n < options_.lobby_per_step && active_; ++n) {
        if (!gameplay_outbound_->pop(entry)) return;
        ++stats_.gameplay_tx_dequeued;
        if (entry.port != 20001 || entry.destination.generation != active_->generation ||
            !adapter_.ticket_valid(entry.destination) || !adapter_.outbound_valid(entry.stamp)) { ++stats_.gameplay_tx_stale; continue; }
        if (now() - entry.enqueued_ms >= 1000) { ++stats_.gameplay_tx_expired; continue; }
        std::size_t sent = 0;
        const auto s = lobby_bridge_->send_gameplay(entry.destination.broadcast ? kBroadcastMac : entry.destination.mac,
                                                     {entry.bytes.data(), entry.size}, sent);
        if (s != Status::ok) ++stats_.gameplay_tx_failed;
        else if (sent == 0) ++stats_.gameplay_tx_filtered;
        else stats_.gameplay_tx_sent += sent;
    }
}
void BackendOwner::receive_gameplay(const ReceiveContext& context, std::uint64_t core_generation) noexcept {
    for (std::size_t n = 0; n < options_.lobby_rx_per_step && lobby_bridge_; ++n) {
        NativeLobbyDatagram d{};
        const auto r = lobby_bridge_->receive_gameplay(d);
        if (!r.consumed) return;
        const auto health = socket_->health();
        if (d.generation != core_generation || health.generation != core_generation || !health.backend_joined || health.requires_control_closure) {
            ++stats_.gameplay_rx_closed; continue;
        }
        const PeerTicket* ticket = nullptr;
        for (std::size_t i = 0; i < context.count; ++i) if (context.peers[i].mac == d.source) ticket = &context.peers[i];
        if (!ticket) { ++stats_.gameplay_rx_no_peer; continue; }
        const auto pushed = adapter_.admit_receive(context, *ticket, 20001, false, d.bytes.data(), d.bytes.size(), nullptr, 0);
        if (pushed == InboundLobbyQueue::Push::ok || pushed == InboundLobbyQueue::Push::evicted_oldest_normal) ++stats_.gameplay_rx_enqueued;
        else if (pushed == InboundLobbyQueue::Push::udp_closed_epoch || pushed == InboundLobbyQueue::Push::closed) ++stats_.gameplay_rx_closed;
        else ++stats_.gameplay_rx_rejected;
    }
}
// Native Tcp* slots <-> Session PTP handles. Connect/listen start only on the game's own request;
// failures leave the game's slot pending so its original 10.0 retry / 15.0 deadline decide.
bool BackendOwner::stream_peer_member(const SessionSnapshot& snap, const NativePeerAlias& peer) noexcept {
    if (!snap.roster.membership_active) return false;
    for (const auto& p : snap.roster.peers) if (!p.local && p.alias == peer) return true;
    return false;
}
void BackendOwner::note_stream_end(const PtpConnectionView& view) noexcept {
    const auto index = static_cast<std::size_t>(view.termination);
    if (index < stats_.stream_terminations.size()) ++stats_.stream_terminations[index];
    stats_.stream_last_termination = index; stats_.stream_last_error = static_cast<std::uint64_t>(static_cast<std::uint32_t>(view.termination_error));
}
// Phase 2 stream liveness contract (ARCHITECTURE_REVIEW step 4). A connected stream that ends
// while its peer is a current PRO member is reported to the game as remote-closed: TcpSend
// returns 0 and discards, TcpRecv drains what arrived first. The original native never saw a
// send failure for a member (GameKit reported loss only by disconnecting the player). Failure
// (TcpSend 1) is reported only for a local fault (stream filter or MHNet resource failure), after
// PRO loss (mark_peer_lost in service_streams) or at session end (slots reset). The termination
// class is a diagnostic only.
void BackendOwner::end_stream(const SessionSnapshot& snap, const StreamSlotView& v, const PtpConnectionView* cv, bool local_fault) noexcept {
    const auto reason = cv ? cv->termination : PtpTermination::none;
    if (reason == PtpTermination::stream_fault || reason == PtpTermination::local_close || reason == PtpTermination::membership_ended) local_fault = true;
    ++stats_.stream_broken;
    if (!local_fault && stream_peer_member(snap, v.peer)) {
        streams_->mark_remote_closed(v.slot, v.incarnation); ++stats_.stream_remote_closed;
        if (reason == PtpTermination::peer_reset_receive || reason == PtpTermination::peer_reset_send) ++stats_.stream_peer_reset_closed;
        else if (reason != PtpTermination::orderly_eof) ++stats_.stream_member_closed;
    } else streams_->mark_broken(v.slot, v.incarnation);
    if (cv && reason != PtpTermination::none) note_stream_end(*cv);
}
void BackendOwner::service_streams() noexcept {
    if (!streams_ || !ptp_bridge_ || !socket_) return;
    Session* session = socket_->data_plane_session();
    if (!session || active_->leave_requested || !adapter_.receive_ready(receive_context_)) return;
    (void)ptp_bridge_->pump();
    std::array<StreamSlotView, kStreamSlots> views{};
    const auto count = streams_->views(views);
    SessionSnapshot snap;
    if (session->snapshot(snap) != Status::ok) return;
    const auto find_view = [&](TransportHandle h) -> const PtpConnectionView* {
        for (const auto& c : snap.connections) if (same_handle(c.handle, h)) return &c;
        return nullptr;
    };
    // Retire links whose native slot was closed or reused.
    for (auto& l : links_) if (l) {
        bool alive = false;
        for (std::size_t i = 0; i < count; ++i) if (views[i].slot == l->slot && views[i].incarnation == l->incarnation) alive = true;
        if (alive) continue;
        if (l->handle.incarnation) (void)session->ptp_close(l->handle);
        if (l->listener.incarnation) (void)session->ptp_close(l->listener);
        ++stats_.stream_closed; l.reset();
    }
    for (std::size_t i = 0; i < count; ++i) {
        const auto& v = views[i];
        if (v.generation != active_->generation || v.slot < 0) continue;
        auto& link = links_[static_cast<std::size_t>(v.slot)];
        if (link && link->incarnation != v.incarnation) link.reset();
        if (!link) {
            if (v.port < 20000 || v.port > 20003) { link = StreamLink{v.slot, v.incarnation, {}, {}, false, true}; ++stats_.stream_errors; continue; }
            const auto index = static_cast<std::uint32_t>(v.port - 20000);
            if (v.state == StreamSlotState::connector && v.connect_requested) {
                MacAddress mac{}; TransportHandle h{}; TransportOperation op{};
                const bool ok = decode_unicast(v.peer, mac) == Status::ok && session->ptp_open(0, mac, index, h) == Status::ok;
                link = StreamLink{v.slot, v.incarnation, ok ? h : TransportHandle{}, {}, false, !ok};
                if (ok) { (void)session->ptp_connect(h, op); ++stats_.stream_opens; } else ++stats_.stream_errors;
            } else if (v.state == StreamSlotState::listener) {
                TransportHandle h{}; TransportOperation op{};
                const bool ok = session->ptp_listen(index, std::nullopt, 0, h) == Status::ok;
                link = StreamLink{v.slot, v.incarnation, {}, ok ? h : TransportHandle{}, false, !ok};
                if (ok) { (void)session->ptp_accept(h, op); ++stats_.stream_listens; } else ++stats_.stream_errors;
            }
            continue;
        }
        if (link->failed) {
            // A remote-closed slot stays send-tolerant only while its peer is a current member.
            if (v.remote_closed) {
                if (!stream_peer_member(snap, v.peer)) streams_->mark_peer_lost(v.slot, v.incarnation);
            }
            continue;
        }
        if (!link->connected && link->listener.incarnation) {
            const auto* lv = find_view(link->listener);
            if (!lv) { link->failed = true; continue; }
            const PtpConnectionView* accepted = nullptr;
            for (const auto& c : snap.connections) if (c.phase == PtpPhase::connected && c.local.port == lv->local.port && c.peer) {
                bool linked = false;
                for (const auto& o : links_) if (o && same_handle(o->handle, c.handle)) linked = true;
                if (!linked) { accepted = &c; break; }
            }
            if (accepted) {
                NativePeerAlias alias{};
                if (encode_unicast(*accepted->peer, alias) != Status::ok) { link->failed = true; continue; }
                link->handle = accepted->handle; link->connected = true;
                (void)session->ptp_close(link->listener); link->listener = {};   // The slot itself is the connection.
                streams_->mark_connected(v.slot, v.incarnation, alias); ++stats_.stream_accepted;
            } else if (!lv->pending) {
                TransportOperation op{}; (void)session->ptp_accept(link->listener, op);   // Accept deadline renewed.
            }
            continue;
        }
        const auto* cv = find_view(link->handle);
        // Stage 4D.2F: after the peer's EOF the transport still holds bytes received before it
        // (draining_eof). Those must reach the native receive path before the slot breaks: the
        // PSP sends its final frame and closes in the same instant. Broken only once drained.
        const bool draining = cv && cv->phase == PtpPhase::draining_eof;
        if (!cv || (draining && !link->connected)) {
            if (link->connected) { end_stream(snap, v, nullptr, false); if (!cv) ++stats_.stream_end_removed; }
            else if (cv) (void)session->ptp_close(link->handle);
            link->failed = true; continue;
        }
        if (!link->connected) {
            if (cv->phase == PtpPhase::connected && cv->peer) {
                NativePeerAlias alias{}; (void)encode_unicast(*cv->peer, alias);
                link->connected = true; streams_->mark_connected(v.slot, v.incarnation, alias); ++stats_.stream_connected;
            }
            continue;
        }
        // Native -> PSP: whole frames are filtered/translated by the Session stream filter.
        std::array<std::uint8_t, 2048> out{};
        const auto n = draining ? 0 : streams_->peek_outbound(v.slot, v.incarnation, out.data(), out.size());
        if (n) {   // No new writes while draining.
            const auto s = session->ptp_send_gameplay(link->handle, {out.data(), n});
            if (s == Status::ok) { streams_->drop_outbound(v.slot, v.incarnation, n); stats_.stream_out_bytes += n; }
            else if (s != Status::capacity_reached) { end_stream(snap, v, cv, s != Status::disconnected); link->failed = true; continue; }
        }
        // PSP -> native: filtered output never exceeds the bytes read, so it always fits.
        if (v.inbound_space >= 512) {
            TransportBytes native;
            const auto s = session->ptp_receive_gameplay(link->handle, std::min<std::size_t>(v.inbound_space, 4096), native);
            if (s == Status::ok) {
                if (!native.empty() && streams_->put_inbound(v.slot, v.incarnation, native.data(), native.size())) stats_.stream_in_bytes += native.size();
            } else if (s == Status::disconnected && !draining) {
                // EOF arrived after this pass's snapshot: classify it on the next pass.
            } else if (s != Status::would_block) {
                // Drained end (any termination class) or a receive-side local fault: one contract.
                end_stream(snap, v, s == Status::disconnected ? cv : nullptr, s != Status::disconnected); link->failed = true;
            }
        }
    }
}

void BackendOwner::deliver(ResultKind kind, std::uint64_t generation, const PeerSnapshot* roster) noexcept {
    BackendResult r; r.kind = kind; r.generation = generation;
    if (roster) {
        r.core_generation = roster->generation; r.routing_revision = roster->routing_revision;
        r.lobby_resource = lobby_bridge_ ? lobby_bridge_->lobby_resource() : 0;
        // Admitted remote members in registry (join) order; the local identity and retiring
        // entries are never forwarded.
        for (const auto& e : roster->peers) {
            if (e.local || e.membership != PeerMembership::active) continue;
            if (r.remote_count == r.remotes.size()) { protocol_error(); return; }
            r.remote_ipv4[r.remote_count] = e.peer.ipv4; r.remotes[r.remote_count++] = e.peer.mac;
        }
        r.route_by_mac = relay_session_;
    }
    switch (kind) {
    case ResultKind::joined: ++stats_.joined_sent; break;
    case ResultKind::roster: ++stats_.roster_sent; break;
    case ResultKind::lost: ++stats_.lost_sent; break;
    case ResultKind::failed: ++stats_.failed_sent; break;
    case ResultKind::closed: ++stats_.closed_sent; break;
    }
    const auto s = adapter_.deliver(r);
    if (s == Status::ok) ++stats_.deliver_ok;
    else if (s == Status::stale_generation) ++stats_.deliver_stale;
    else ++stats_.deliver_rejected;     // e.g. identity_conflict: the adapter then owes a leave.
}

void BackendOwner::shutdown() noexcept {
    if (shut_down_) return;
    if (pending_) { const auto g = pending_->generation; cancel_resolution(); pending_.reset(); deliver(ResultKind::failed, g); }
    if (active_) {
        if (open_phase(socket_->view().phase)) force_close();
        settle();
    }
    flush_lobby(); close_streams();
    shut_down_ = true;
}

ReceiveTransportAccounting BackendOwner::receive_accounting() const noexcept {
    if (!datagram_io() || !lobby_bridge_ || !socket_ || !socket_->data_plane_session()) return retired_receive_accounting_;
    return {active_ ? active_->generation : retired_receive_accounting_.native_generation,
            stats_.barrier_socket_discarded - session_barrier_raw_base_,
            stats_.barrier_staged_discarded - session_barrier_staged_base_,
            stats_.lobby_rx_bridge - session_lobby_base_,
            datagram_io()->stats(), lobby_bridge_->stats(), socket_->data_plane_session()->pdp_stats()};
}
OwnerView BackendOwner::view() const noexcept {
    OwnerView v; v.receive_accounting = receive_accounting();
    v.phase = shut_down_ ? OwnerPhase::shut_down : blocked() ? OwnerPhase::blocked : !active_ ? OwnerPhase::idle :
              active_->leave_requested ? OwnerPhase::leaving : active_->joined ? OwnerPhase::joined :
              active_->join_issued ? OwnerPhase::joining : active_->login_issued ? OwnerPhase::logging_in : OwnerPhase::connecting;
    v.active_generation = active_ ? active_->generation : 0;
    v.pending_generation = pending_ ? pending_->generation : 0;
    v.uncertain_generation = uncertain_; v.inherited_unretired = inherited_; v.unknown_generation = unknown_;
    v.leave_requested = active_ && active_->leave_requested; v.joined = active_ && active_->joined;
    if (socket_) { v.socket_present = true; v.socket = socket_->view(); v.health = socket_->health(); v.udp_data_plane = socket_->has_data_plane(); }
    v.lobby_dry_run = active_ && active_->lobby_dry_run;
    v.udp_receive_ready = receive_context_present_ && adapter_.receive_ready(receive_context_);
    v.udp_receive_token = receive_context_.token;
    v.udp_bridge_open = active_ && active_->lobby_receive && active_->udp_opened;
    return v;
}

// ============================================================================ OwnerThread
OwnerThread::OwnerThread(std::unique_ptr<BackendOwner> owner, const OwnerThreadOptions& options) noexcept
    : owner_(std::move(owner)), options_(options) {}

Status OwnerThread::create(Adapter& adapter, Clock& clock, const OwnerEnvironment& environment, const OwnerOptions& options,
                           const OwnerThreadOptions& thread_options, std::unique_ptr<OwnerThread>& out) noexcept {
    if (!thread_options.busy_interval_ms || !thread_options.idle_interval_ms ||
        thread_options.busy_interval_ms > 1000 || thread_options.idle_interval_ms > 1000) return Status::invalid_argument;
    std::unique_ptr<BackendOwner> owner;
    const auto s = BackendOwner::create(adapter, clock, environment, options, owner); if (s != Status::ok) return s;
    try { out.reset(new OwnerThread(std::move(owner), thread_options)); }
    catch (const std::bad_alloc&) { return Status::resource_exhausted; }
    out->publish(); return Status::ok;
}

OwnerThread::~OwnerThread() { (void)stop(); }

Status OwnerThread::start() noexcept {
    std::lock_guard<std::mutex> j(join_mutex_);
    std::lock_guard<std::mutex> l(mutex_);
    if (started_ || stop_requested_) return Status::invalid_state;
    try { worker_ = std::thread(&OwnerThread::run, this); }     // Worker blocks on mutex_ until we return.
    catch (...) { return Status::resource_exhausted; }
    worker_id_ = worker_.get_id(); started_ = true; return Status::ok;
}

void OwnerThread::wake() noexcept {
    { std::lock_guard<std::mutex> l(mutex_); woken_ = true; }
    cv_.notify_one();
}

bool OwnerThread::running() const noexcept { std::lock_guard<std::mutex> l(mutex_); return started_ && !finished_; }

void OwnerThread::run() noexcept {
    for (;;) {
        { std::lock_guard<std::mutex> l(mutex_); if (stop_requested_) break; }
        const bool busy = owner_->step();          // Bounded; no lock of ours is held.
        publish();
        std::unique_lock<std::mutex> l(mutex_);
        if (stop_requested_) break;
        cv_.wait_for(l, std::chrono::milliseconds(busy ? options_.busy_interval_ms : options_.idle_interval_ms),
                     [this] { return stop_requested_ || woken_; });
        woken_ = false;
        if (stop_requested_) break;
    }
    owner_->shutdown();                            // On the owning thread: the socket never changes threads.
    publish();
    std::lock_guard<std::mutex> l(mutex_); finished_ = true;
}

void OwnerThread::publish() noexcept {
    const auto v = owner_->view(); const auto s = owner_->stats();
    std::lock_guard<std::mutex> l(mutex_); view_ = v; stats_ = s;
}

Status OwnerThread::stop() noexcept {
    {
        std::lock_guard<std::mutex> l(mutex_);
        // worker_id_ is written once under mutex_; worker_ itself is only touched under join_mutex_.
        if (started_ && worker_id_ == std::this_thread::get_id()) return Status::invalid_state;
    }
    std::lock_guard<std::mutex> j(join_mutex_);
    bool started = false;
    { std::lock_guard<std::mutex> l(mutex_); stop_requested_ = true; started = started_; }
    cv_.notify_all();
    if (started) { if (worker_.joinable()) worker_.join(); }
    else { owner_->shutdown(); publish(); std::lock_guard<std::mutex> l(mutex_); finished_ = true; }
    return Status::ok;
}

OwnerView OwnerThread::view() const noexcept { std::lock_guard<std::mutex> l(mutex_); return view_; }
OwnerStats OwnerThread::stats() const noexcept { std::lock_guard<std::mutex> l(mutex_); return stats_; }
} // namespace mhnet::native
