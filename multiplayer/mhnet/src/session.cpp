#include "mhnet/registration_diagnostic.hpp"
#include "mhnet/session.hpp"
#include "mhnet/identity.hpp"
#include "mhnet/room.hpp"
#include <algorithm>
#include <limits>
#include <new>
#include <type_traits>
#include <utility>

namespace mhnet {
namespace {
constexpr auto max_counter = std::numeric_limits<std::uint64_t>::max();
bool same(ProOperationToken a, ProOperationToken b) noexcept { return a.connection == b.connection && a.operation == b.operation; }
bool ipv4(const Ipv4Address& ip) noexcept { return ip[0] > 0 && ip[0] < 224; }
bool broadcast(const MacAddress& mac) noexcept { return mac == MacAddress{255,255,255,255,255,255}; }
std::optional<std::uint16_t> key(LobbyInput in, bool datagram) noexcept {
    const std::size_t offset = datagram ? 6 : 2;
    if (!in.data || in.size < offset + 2) return {};
    return static_cast<std::uint16_t>((static_cast<unsigned>(in.data[offset]) << 8U) | in.data[offset + 1]);
}
}
Session::Session(SessionConfiguration c, SimulatedTransportIo& io, std::unique_ptr<PeerRegistry> r)
    : config_(std::move(c)), registry_(std::move(r)), control_(config_.control),
      pdp_(*registry_, io, config_.pdp), ptp_(*registry_, io, config_.ptp), lobby_stream_(*registry_) {}
Session::~Session() { pdp_.reset(); ptp_.reset(); clear_framing(); }
Status Session::create(const SessionConfiguration& c, SimulatedTransportIo& io, std::unique_ptr<Session>& out) noexcept {
    if (c.events < 8 || c.events > 256 || c.diagnostics == 0 || c.diagnostics > 128 || !ipv4(c.server.ipv4) || c.server.port == 0) return Status::invalid_argument;
    if (c.questnet_gameplay && (!c.experimental_hall || !c.ptp.ephemeral_connector_ports)) return Status::invalid_argument;
    if (c.relay != c.pdp.profile.relay || c.relay != c.ptp.profile.relay ||
        c.pdp.profile.local_offset != c.ptp.profile.local_offset) return Status::unsupported_profile;
    // I5: transport-specific address policies. LAN sessions keep the LAN policy; a relay session
    // uses the internet policy (never both, never a relay session under the LAN policy).
    if (c.relay != c.internet.has_value() || (c.lan && c.internet)) return Status::unsupported_profile;
    if (c.internet) {
        const auto net = validate_internet_policy(*c.internet); if (net != Status::ok) return net;
        if (c.internet->server.ipv4 != c.server.ipv4 || c.internet->server.port != c.server.port || c.local.ipv4 != c.internet->local) return Status::invalid_endpoint;
    }
    if (c.lan) {
        const auto lan = validate_lan_policy(*c.lan); if (lan != Status::ok) return lan;
        if (c.lan->server.ipv4 != c.server.ipv4 || c.lan->server.port != c.server.port || c.local.ipv4 != c.lan->local) return Status::invalid_endpoint;
    }
    ProductIdentifier product{}; auto status = validate_product(c.product.data(), c.product.size(), product);
    if (status != Status::ok) return status;
    GroupName group{}; status = format_room(c.room, group); if (status != Status::ok) return status;
    try {
        std::unique_ptr<PeerRegistry> registry;
        status = PeerRegistry::create(c.local, registry, c.relay ? PeerIdentity::mac : PeerIdentity::ipv4); if (status != Status::ok) return status;
        auto session = std::unique_ptr<Session>(new Session(c, io, std::move(registry)));
        status = session->control_.configuration_status(); if (status != Status::ok) return status;
        status = session->pdp_.configuration_status(); if (status != Status::ok) return status;
        status = session->ptp_.configuration_status(); if (status != Status::ok) return status;
        out = std::move(session); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
void Session::trace(SessionLayer layer, Status status, std::int32_t error, std::uint64_t operation,
                     std::uint64_t incarnation, std::uint16_t port, std::size_t bytes, bool outbound,
                     std::optional<std::uint16_t> header_key, MembershipGeneration generation,
                     ProConnectionId connection, std::uint64_t write_record) noexcept {
    if (!control_blocked_ && status != Status::ok && status != Status::would_block && status != Status::pending) { failure_ = status; failure_layer_ = layer; }
    if (diagnostic_sequence_ == max_counter) { diagnostic_exhausted_ = true; return; }
    const SessionDiagnostic d{++diagnostic_sequence_, now_, connection ? connection : connection_, generation ? generation : registry_->generation(), operation, incarnation,
                              layer, status, error, port, bytes, outbound, header_key, pdp_.stats(), ptp_.stats(), write_record};
    if (diagnostic_count_ == config_.diagnostics) {
        diagnostic_start_ = (diagnostic_start_ + 1) % config_.diagnostics;
        if (diagnostic_drops_ != max_counter) ++diagnostic_drops_; else diagnostic_exhausted_ = true;
        --diagnostic_count_;
    }
    diagnostics_[(diagnostic_start_ + diagnostic_count_++) % config_.diagnostics] = d;
}
Status Session::emit(SessionEventData data) noexcept {
    static_assert(std::is_nothrow_move_constructible_v<SessionEvent>);
    if (event_count_ >= config_.events) return Status::capacity_reached;
    if (event_sequence_ == max_counter) { cleanup(Status::generation_exhausted, SessionLayer::lifecycle, true); fatal_counter_ = true; return Status::generation_exhausted; }
    events_[event_count_++] = SessionEvent{++event_sequence_, now_, std::move(data)}; return Status::ok;
}
void Session::clear_framing() noexcept { lobby_stream_.reset(); for (auto& f : framers_) f.reset(); for (auto& g : gameplay_) g.reset(); }
void Session::cleanup(Status reason, SessionLayer layer, bool stop) noexcept {
    const bool first = !control_blocked_ || membership_ != 0 || joined_;
    const auto generation = membership_;
    joined_ = false; bssid_seen_ = false; control_blocked_ = true; // Gate first, before any release.
    if (reason != Status::ok && join_failure_ == Status::ok) { join_failure_ = reason; join_failure_layer_ = layer; }
    if (reason != Status::ok && !fatal_counter_) { failure_ = reason; failure_layer_ = layer; }
    if (generation != 0 && registry_->membership_active()) {
        const auto status = registry_->reset(registry_->generation());
        if (status != Status::ok) { fatal_counter_ = true; failure_ = status; failure_layer_ = SessionLayer::membership; }
    }
    membership_ = 0; pro_peers_.clear(); pro_promotion_pending_=false;
    pdp_.reset(reason); ptp_.reset(reason);
    for (auto& h : pdp_owners_) h.reset(); for (auto& h : ptp_handles_) h.reset(); clear_framing();
    if (stop && connection_ != 0) stop_control_ = true;
    if (first) { invalidation_ = SessionLifecycle{generation, reason, false}; cleanup_complete_ = SessionLifecycle{generation, reason, true}; }
    trace(layer, reason);
}
void Session::invalidate(Status reason, SessionLayer layer) noexcept { cleanup(reason, layer, true); }
void Session::track(SessionLayer layer, TransportOperation operation) noexcept {
    for (const auto& o : operations_) if (o && o->layer == layer && same_operation(o->operation, operation)) return;
    for (auto& o : operations_) if (!o) { o = SessionPendingOperation{layer, operation}; return; }
    // Component ceilings permit at most 32 PDP + 80 PTP pending operations.
    fatal_counter_ = true; cleanup(Status::capacity_reached, SessionLayer::lifecycle, true);
}
void Session::untrack(SessionLayer layer, TransportOperation operation) noexcept {
    for (auto& o : operations_) if (o && o->layer == layer && same_operation(o->operation, operation)) o.reset();
}
SessionHealth Session::health() const noexcept {
    return {joined_, control_blocked_, clock_pending_, fatal_counter_, registry_->generation(), connection_, now_, failure_, failure_layer_,
            event_count_, control_batch_.size() - control_cursor_, pdp_batch_.size() - pdp_cursor_ + pdp_.stats().completions,
            ptp_batch_.size() - ptp_cursor_ + ptp_.stats().completions, diagnostic_drops_, diagnostic_exhausted_, rejected_peers_, released_retiring_,
            pro_peers_.size(), pro_overflow_, pro_limit_, pro_promotions_, pro_opaque_names_, shared_token_departures_};
}
Status Session::promote_pro_peer() {
    // Only after genuine PRO removal; existing admitted identities are never evicted.
    PeerSnapshot snapshot; auto status=registry_->snapshot(snapshot); if (status != Status::ok) return status;
    for (const auto& peer : pro_peers_) {
        if (std::any_of(snapshot.peers.begin(),snapshot.peers.end(),[&](const PeerEntry& e) { return e.peer.mac == peer.mac; })) continue;
        for (const auto& retired : snapshot.retiring) if (retired.peer.mac == peer.mac || same_last_five(retired.peer.mac,peer.mac) || (registry_->identity() == PeerIdentity::ipv4 && retired.peer.ipv4 == peer.ipv4)) {
            status=registry_->release_retiring(membership_,retired.peer.mac); if (status != Status::ok) return status;
        }
        status=registry_->connect(membership_,peer);
        if (status == Status::ok) ++pro_promotions_;
        return status;
    }
    return Status::ok;
}
Status Session::refresh_transports() noexcept {
    auto status = pdp_.synchronize(); if (status != Status::ok && status != Status::missing_membership) return status;
    status = ptp_.synchronize(); if (status != Status::ok && status != Status::missing_membership) return status;
    for (auto& h : ptp_handles_) if (h) {
        PtpConnectionView v; status = ptp_.view(*h, v);
        if (status == Status::resource_exhausted) return status;
        if (status != Status::ok) {
            for (auto& f : framers_) if (f && same_handle(f->key.connection, *h)) f.reset();
            forget_gameplay(*h); h.reset();
        }
    }
    return Status::ok;
}
Status Session::process_control(ProControlEvent& event) noexcept {
    if (auto* m = std::get_if<ProMembershipEvent>(&event)) {
        if (!same(m->token, join_token_) || m->token.connection != connection_ || m->generation != membership_ || control_blocked_) {
            membership_stage_ = 0; trace(SessionLayer::membership, Status::stale_generation, 0, m->token.operation, 0, 0, 0, false, {}, m->generation, m->token.connection); return Status::ok;
        }
        if (std::holds_alternative<ProConnectBssid>(m->record)) { bssid_seen_ = true; trace(SessionLayer::membership, Status::ok); return Status::ok; }
        if (membership_stage_ == 0) {
            PeerSnapshot before; auto status = registry_->snapshot(before); if (status != Status::ok) return status;
            if (const auto* p = std::get_if<ProPeerConnect>(&m->record)) {
                bool known_mac = false;
                for (const auto* list : {&before.peers, &before.retiring}) for (const auto& old : *list) if (old.peer.mac == p->peer.mac) known_mac = true;
                for (const auto& known : pro_peers_) if (known.mac == p->peer.mac) known_mac = true;
                // I4 relay: admission is PRO membership plus MAC (the address is an opaque token).
                const bool by_ipv4 = !config_.relay;
                if (by_ipv4 && config_.lan && !lan_peer_allowed(*config_.lan, p->peer.ipv4) && !known_mac) {
                    // LAN mode: never admit an unlisted, loopback or non-LAN peer. The session
                    // continues; such an address is never in the roster, so a later disconnect for
                    // it resolves to not_found and cannot remove a valid member. A MAC that is
                    // already a member re-advertised elsewhere is not hidden here: the registry
                    // reports identity_conflict and membership fails closed, as before.
                    if (rejected_peers_ != max_counter) ++rejected_peers_;
                    trace(SessionLayer::membership, Status::invalid_endpoint, 0, m->token.operation, 0, 0, 0, false, {}, m->generation, m->token.connection);
                    return Status::ok;
                }
                bool existed = false, active_clash = false;
                for (const auto& old : before.peers)
                    if (!old.local && (old.peer.mac == p->peer.mac || (by_ipv4 && old.peer.ipv4 == p->peer.ipv4) || same_last_five(old.peer.mac, p->peer.mac))) {
                        active_clash = true; if (old.peer.mac == p->peer.mac) existed = true;
                    }
                if (!active_clash) {
                    // Stage 4D.3C: a peer that left (PRO DISCONNECT) and returns, or a new peer on a
                    // departed peer's IP, replaces the obsolete retiring entry. Removal already ran
                    // refresh_transports and advanced routing_revision, so the old incarnation's
                    // queued traffic and transports stay rejected; release advances it again.
                    // Clashes with an ACTIVE identity are not released and fail closed as before.
                    for (const auto& old : before.retiring)
                        if (old.peer.mac == p->peer.mac || (by_ipv4 && old.peer.ipv4 == p->peer.ipv4) || same_last_five(old.peer.mac, p->peer.mac)) {
                            status = registry_->release_retiring(membership_, old.peer.mac);
                            if (status != Status::ok) { cleanup(status, SessionLayer::membership, true); return Status::ok; }
                            if (released_retiring_ != max_counter) ++released_retiring_;
                        }
                }
                // The bounded PRO catalog is separate from the three remote game slots.
                status = registry_->check_candidate(membership_, p->peer);
                if (status != Status::ok) { cleanup(status, SessionLayer::membership, true); return Status::ok; }
                auto known = std::find_if(pro_peers_.begin(), pro_peers_.end(), [&](const PeerConfig& old) { return old.mac == p->peer.mac; });
                for (const auto& old : pro_peers_) {
                    if (old.mac == p->peer.mac) {
                        if (old.ipv4 != p->peer.ipv4) { cleanup(Status::identity_conflict, SessionLayer::membership, true); return Status::ok; }
                    } else if (same_last_five(old.mac,p->peer.mac) || (by_ipv4 && old.ipv4 == p->peer.ipv4)) {
                        cleanup(same_last_five(old.mac,p->peer.mac) ? Status::mac_collision : Status::endpoint_conflict, SessionLayer::membership, true); return Status::ok;
                    }
                }
                if (known == pro_peers_.end()) {
                    if (pro_peers_.size() == kMaxProPeers) { ++pro_limit_; return Status::ok; } // PPSSPP's bounded-ignore policy.
                    pro_peers_.push_back(p->peer); // Before registry mutation: allocation failure is safely retryable.
                } else known->nickname = p->peer.nickname;
                if (p->peer.nickname.empty() || p->peer.nickname.size() > kMaxNicknameBytes || std::any_of(p->peer.nickname.begin(),p->peer.nickname.end(),[](unsigned char c) { return c < 0x20 || c > 0x7e; })) ++pro_opaque_names_;
                status = registry_->connect(membership_, p->peer);
                if (status == Status::capacity_reached) { ++pro_overflow_; trace(SessionLayer::membership,status); return Status::ok; }

                if (status == Status::resource_exhausted) return status;
                if (status != Status::ok) { cleanup(status, SessionLayer::membership, true); return Status::ok; }
                changed_peer_ = p->peer.mac; change_ = SessionPeerChange::connected; publish_member_ = joined_ && !existed;
            } else {
                const auto& disconnected = std::get<ProPeerDisconnect>(m->record); PeerEntry found;
                // PRO only supplies a token on disconnect. Like PPSSPP's prepended friend
                // list, resolve the most recent known match, including waiting peers.
                auto leaving = pro_peers_.end();
                for (auto it=pro_peers_.begin(); it!=pro_peers_.end(); ++it) if (it->ipv4 == disconnected.ipv4) leaving=it;
                if (leaving == pro_peers_.end()) status = Status::not_found;
                else {
                    const auto mac = leaving->mac;
                    if (config_.relay && std::count_if(pro_peers_.begin(),pro_peers_.end(),[&](const PeerConfig& peer) { return peer.ipv4 == disconnected.ipv4; }) > 1) ++shared_token_departures_;
                    status = registry_->lookup_active(membership_, mac, found);
                    if (status != Status::resource_exhausted) pro_peers_.erase(leaving);
                }
                if (status == Status::resource_exhausted) return status;
                if (status == Status::not_found) { trace(SessionLayer::membership, status); return Status::ok; }
                if (status != Status::ok || found.local) { cleanup(status != Status::ok ? status : Status::local_identity, SessionLayer::membership, true); return Status::ok; }
                if (before.retiring.size() >= kMaxRetiringPeers) {
                    // Stage 4D.3C: retired-entry capacity never ends a healthy session; the oldest
                    // retiring entry (transports already refreshed at its removal) is released.
                    status = registry_->release_retiring(membership_, before.retiring.front().peer.mac);
                    if (status != Status::ok) { cleanup(status, SessionLayer::membership, true); return Status::ok; }
                    if (released_retiring_ != max_counter) ++released_retiring_;
                }
                status = registry_->remove(membership_, found.peer.mac);
                if (status != Status::ok) { cleanup(status, SessionLayer::membership, true); return Status::ok; }
                pro_promotion_pending_ = true;
                changed_peer_ = found.peer.mac; change_ = SessionPeerChange::removed; publish_member_ = joined_; clear_framing();
            }
            membership_stage_ = 1;
        }
        if (membership_stage_ == 1 && pro_promotion_pending_) {
            const auto status = promote_pro_peer();
            if (status == Status::resource_exhausted) return status;
            if (status != Status::ok) { cleanup(status, SessionLayer::membership, true); return Status::ok; }
            pro_promotion_pending_ = false;
        }
        if (membership_stage_ == 1) { const auto status = refresh_transports(); if (status != Status::ok) return status; membership_stage_ = 2; }
        if (publish_member_) {
            PeerSnapshot roster; const auto status = registry_->snapshot(roster); if (status != Status::ok) return status;
            const auto emitted = emit(SessionMembershipChange{membership_, change_, changed_peer_, std::move(roster)}); if (emitted != Status::ok) return emitted;
        }
        trace(SessionLayer::membership, Status::ok); membership_stage_ = 0; return Status::ok;
    }
    if (const auto* raw = std::get_if<ProOutcome>(&event)) {
        SessionControlResult result{*raw, raw->status, SessionLayer::control, {}};
        if (raw->kind == ProOperationKind::join) {
            const bool current = same(raw->token, join_token_) && raw->membership_generation == membership_;
            if (raw->status == Status::ok && current && !control_blocked_ && bssid_seen_) {
                PeerSnapshot roster; const auto status = registry_->snapshot(roster); if (status != Status::ok) return status;
                result.joined_roster = std::move(roster); joined_ = true;
            } else {
                const bool override = join_failure_ != Status::ok && (raw->status == Status::ok || join_failure_layer_ != SessionLayer::control);
                result.status = override ? join_failure_ : raw->status != Status::ok ? raw->status : Status::stale_operation;
                result.layer = override ? join_failure_layer_ : SessionLayer::control;
                if (raw->status != Status::ok && !override && failure_layer_ == SessionLayer::control) failure_ = raw->status;
                if (current) cleanup(result.status, result.layer, false);
            }
        }
        if (raw->kind == ProOperationKind::scan && raw->status == Status::ok) scan_completed_ = true;
        if (raw->kind != ProOperationKind::join && raw->status != Status::ok && !control_blocked_) cleanup(raw->status, SessionLayer::control, false);
        trace(result.layer, result.status, raw->transport_error, raw->token.operation, 0, 0, 0, false, {}, raw->membership_generation, raw->token.connection);
        return emit(std::move(result));
    }
    if (const auto* m = std::get_if<ProMembershipInvalidated>(&event)) {
        if (same(m->token, join_token_) && m->generation == membership_) cleanup(m->reason, SessionLayer::control, false);
        else if (same(m->token, join_token_) && control_blocked_ && failure_layer_ == SessionLayer::control && m->reason != Status::ok) {
            failure_ = m->reason;
            if (invalidation_) invalidation_->reason = m->reason;
            if (cleanup_complete_) cleanup_complete_->reason = m->reason;
        }
        return Status::ok;
    }
    return emit(std::move(std::get<ProChatEvent>(event)));
}
Status Session::pump() noexcept {
    try {
        if (event_sequence_ == max_counter) { cleanup(Status::generation_exhausted, SessionLayer::lifecycle, true); fatal_counter_ = true; return Status::generation_exhausted; }
        if (control_loss_) {
            const auto loss = *control_loss_;
            const auto status = loss.eof ? control_.receive_eof(loss.connection) : control_.transport_failed(loss.connection, loss.error);
            if (status == Status::resource_exhausted || status == Status::capacity_reached) return status;
            control_loss_.reset(); stop_control_ = false;
        }
        ProControlSnapshot control_state; const auto observed = control_.snapshot(control_state); if (observed != Status::ok) return observed;
        if (!control_blocked_ && (control_state.phase == ProControlPhase::failed || control_state.phase == ProControlPhase::cancelled))
            cleanup(control_state.last_failure, SessionLayer::control, false);
        if (control_blocked_ && failure_layer_ == SessionLayer::control && control_state.phase == ProControlPhase::failed && control_state.last_failure != Status::ok) {
            failure_ = control_state.last_failure;
            if (join_failure_layer_ == SessionLayer::control) join_failure_ = failure_;
            if (invalidation_) invalidation_->reason = failure_;
            if (cleanup_complete_) cleanup_complete_->reason = failure_;
        }
        for (;;) {
            if (stop_control_) {
                auto status = control_state.pending ? control_.cancel(*control_state.pending) : control_.transport_failed(connection_, 0);
                if (status == Status::stale_operation) status = control_.transport_failed(connection_, 0);
                if (status == Status::resource_exhausted || status == Status::capacity_reached) return status;
                stop_control_ = false; // Already terminal/closed is also safe; never a closure attestation.
            }
            if (control_cursor_ == control_batch_.size()) {
                control_batch_.clear(); control_cursor_ = 0; control_.drain_events(control_batch_);
                if (control_batch_.empty()) break;
            }
            if (event_count_ >= config_.events) return Status::capacity_reached;
            if (event_sequence_ == max_counter) { cleanup(Status::generation_exhausted, SessionLayer::lifecycle, true); fatal_counter_ = true; return Status::generation_exhausted; }
            const auto status = process_control(control_batch_[control_cursor_]); if (status != Status::ok) return status;
            ++control_cursor_;
        }
        if (clock_pending_) {
            if (registry_->membership_active()) {
                auto status = pdp_.advance_time(now_); if (status != Status::ok) return status;
                status = ptp_.advance_time(now_); if (status != Status::ok) return status;
            }
            clock_pending_ = false;
        }
        for (;;) {
          if (pdp_cursor_ == pdp_batch_.size()) { pdp_batch_.clear(); pdp_cursor_ = 0; const auto s = pdp_.drain_outcomes(pdp_batch_); if (s != Status::ok) return s; }
          while (pdp_cursor_ < pdp_batch_.size()) {
            if (event_count_ >= config_.events) return Status::capacity_reached;
            const auto& r = pdp_batch_[pdp_cursor_]; const auto s = emit(r); if (s != Status::ok) return s;
            untrack(SessionLayer::pdp, r.operation); trace(SessionLayer::pdp, r.status, r.error, r.operation.id, r.operation.handle.incarnation, 0, 0, false, {}, r.operation.handle.generation); ++pdp_cursor_;
          }
          if (pdp_.stats().completions == 0) break;
        }
        for (;;) {
          if (ptp_cursor_ == ptp_batch_.size()) { ptp_batch_.clear(); ptp_cursor_ = 0; const auto s = ptp_.drain_outcomes(ptp_batch_); if (s != Status::ok) return s; }
          while (ptp_cursor_ < ptp_batch_.size()) {
            if (event_count_ >= config_.events) return Status::capacity_reached;
            const auto& r = ptp_batch_[ptp_cursor_]; const auto s = emit(r); if (s != Status::ok) return s;
            untrack(SessionLayer::ptp, r.result.operation); trace(SessionLayer::ptp, r.result.status, r.result.error, r.result.operation.id, r.result.operation.handle.incarnation, 0, 0, false, {}, r.result.operation.handle.generation); ++ptp_cursor_;
          }
          if (ptp_.stats().completions == 0) break;
        }
        if (invalidation_) { const auto s = emit(*invalidation_); if (s != Status::ok) return s; invalidation_.reset(); }
        if (cleanup_complete_) { const auto s = emit(*cleanup_complete_); if (s != Status::ok) return s; cleanup_complete_.reset(); }
        return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status Session::before(bool data, bool synthetic) noexcept {
    const auto status = pump(); if (status != Status::ok) return status;
    if (fatal_counter_ || event_sequence_ == max_counter) { cleanup(Status::generation_exhausted, SessionLayer::lifecycle, true); return Status::generation_exhausted; }
    if (event_count_ >= config_.events) return Status::capacity_reached;
    if (data && (!joined_ || control_blocked_)) return Status::invalid_state;
    if (synthetic && !config_.synthetic_transport_io) return Status::unsupported_profile;
    return Status::ok;
}
Status Session::poll_events(std::size_t maximum, std::vector<SessionEvent>& out) noexcept {
    if (maximum == 0 || maximum > 256) return Status::invalid_argument;
    try {
        const auto count = std::min(maximum, event_count_); std::vector<SessionEvent> copy; copy.reserve(count);
        for (std::size_t i = 0; i < count; ++i) copy.push_back(*events_[i]);
        for (std::size_t i = count; i < event_count_; ++i) events_[i - count] = std::move(events_[i]);
        for (std::size_t i = event_count_ - count; i < event_count_; ++i) events_[i].reset();
        event_count_ -= count; out = std::move(copy); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status Session::diagnostics(std::vector<SessionDiagnostic>& out) const noexcept {
    try { std::vector<SessionDiagnostic> copy; copy.reserve(diagnostic_count_);
        for (std::size_t i = 0; i < diagnostic_count_; ++i) copy.push_back(diagnostics_[(diagnostic_start_ + i) % config_.diagnostics]);
        out = std::move(copy); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status Session::snapshot(SessionSnapshot& out) noexcept {
    auto status = pump(); if (status != Status::ok) return status;
    try {
        SessionSnapshot s; s.configuration = config_; s.selected_room = config_.room;
        status = control_.snapshot(s.control); if (status != Status::ok) return status;
        status = registry_->snapshot(s.roster); if (status != Status::ok) return status;
        s.provisional_membership = membership_ != 0 && !joined_;
        if (!joined_) { s.roster.peers.resize(1); s.roster.retiring.clear(); s.roster.membership_active = false; s.roster.peers[0].membership = PeerMembership::reserved; }
        s.health = health(); s.configured = true; s.scan_completed = scan_completed_; s.pdp = pdp_.stats(); s.ptp = ptp_.stats();
        bool lobby = false, game = false;
        for (const auto& o : pdp_owners_) if (o) { if (o->port == 10000) lobby = true; if (o->port == 20001) game = true; }
        s.both_pdp_ports_open = lobby && game;
        for (const auto& h : ptp_handles_) if (h) {
            PtpConnectionView v; status = ptp_.view(*h, v);
            if (status == Status::resource_exhausted) return status;
            if (status == Status::ok) s.connections.push_back(v);
        }
        for (const auto& p : s.roster.peers) if (!p.local) {
            ++s.remote_peers; bool connected = false;
            for (const auto& c : s.connections) if (c.phase == PtpPhase::connected && c.peer && *c.peer == p.peer.mac) connected = true;
            if (connected) ++s.connected_remote_peers;
        }
        s.peer_readiness = !joined_ ? SessionPeerReadiness::not_joined : s.remote_peers == 0 ? SessionPeerReadiness::local_only :
            s.both_pdp_ports_open && s.connected_remote_peers == s.remote_peers ? SessionPeerReadiness::simulated_transports_ready : SessionPeerReadiness::awaiting_transports;
        s.synthetic_streams = lobby_stream_.stream_count();
        for (const auto& o : operations_) if (o) s.transport_operations.push_back(*o);
        for (const auto& f : framers_) if (f) { ++s.diagnostic_streams; s.diagnostic_buffered_bytes += f->framer.buffered_bytes(); }
        out = std::move(s); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status Session::transport_established(ProConnectionId& out) noexcept {
    auto s = before(); if (s != Status::ok) return s;
    if (control_blocked_) return Status::invalid_state;
    s = control_.transport_established(out);
    if (s == Status::ok) { connection_ = out; failure_ = Status::ok; failure_layer_ = SessionLayer::none; scan_completed_ = false; emit(SessionProgress{SessionAction::transport, connection_, {}}); }
    trace(SessionLayer::control, s); return s;
}
Status Session::login(ProOperationToken& out) noexcept {
    auto s = before(); if (s != Status::ok) return s; if (control_blocked_) return Status::invalid_state;
    s = control_.login(connection_, config_.local.mac, config_.local.nickname, config_.product, out);
    if (s == Status::ok) emit(SessionProgress{SessionAction::login, connection_, out}); trace(SessionLayer::control, s, 0, s == Status::ok ? out.operation : 0); return s;
}
Status Session::scan(ProOperationToken& out) noexcept {
    auto s = before(); if (s != Status::ok) return s; if (control_blocked_) return Status::invalid_state;
    s = control_.scan(connection_, out);
    if (s == Status::ok) { scan_completed_ = false; emit(SessionProgress{SessionAction::scan, connection_, out}); } trace(SessionLayer::control, s, 0, s == Status::ok ? out.operation : 0); return s;
}
Status Session::join(ProOperationToken& out) noexcept {
    auto s = before(); if (s != Status::ok) return s;
    if (control_blocked_ || registry_->membership_active()) return Status::invalid_state;
    if (registry_->generation() == max_counter) return Status::generation_exhausted;
    // Reserve the prospective value without mutating registry until allocating PRO admission succeeds.
    const auto prospective = registry_->generation() + 1;
    ProOperationToken token{}; s = control_.join(connection_, config_.room, prospective, token); if (s != Status::ok) return s;
    MembershipGeneration generation{}; s = registry_->begin_membership(generation);
    if (s != Status::ok || generation != prospective) { cleanup(Status::generation_exhausted, SessionLayer::membership, true); fatal_counter_ = true; return Status::generation_exhausted; }
    membership_ = generation; join_token_ = token; join_failure_ = Status::ok; join_failure_layer_ = SessionLayer::none; bssid_seen_ = false; joined_ = false;
    out = token; emit(SessionProgress{SessionAction::join, connection_, token}); trace(SessionLayer::control, Status::ok, 0, token.operation); return Status::ok;
}
Status Session::leave(ProOperationToken& out) noexcept {
    auto s = before(); if (s != Status::ok) return s;
    if (membership_ == 0 || control_blocked_) return Status::invalid_state;
    ProOperationToken token{};
    if (!joined_) { token = join_token_; s = control_.cancel(token); }
    else s = control_.leave(connection_, token);
    if (s == Status::ok) { cleanup(joined_ ? Status::ok : Status::cancelled, SessionLayer::lifecycle, false); out = token; emit(SessionProgress{SessionAction::leave, connection_, token}); }
    return s;
}
Status Session::cancel_control(ProOperationToken token) noexcept {
    auto s = before(); if (s != Status::ok) return s;
    s = control_.cancel(token); if (s == Status::ok) cleanup(Status::cancelled, SessionLayer::lifecycle, false); return s;
}
Status Session::pending_control_write(ProConnectionId connection, ProPendingWrite& out) noexcept {
    auto s = before(); if (s != Status::ok) return s;
    if (control_blocked_) { ProControlSnapshot v; s = control_.snapshot(v); if (s != Status::ok) return s; if (v.phase != ProControlPhase::leaving) return Status::invalid_state; }
    return control_.pending_write(connection, out);
}
Status Session::report_control_write(ProWriteToken token, ProWriteResult result) noexcept {
    auto s = before(); if (s != Status::ok) return s;
    if (control_blocked_) { ProControlSnapshot v; s = control_.snapshot(v); if (s != Status::ok) return s; if (v.phase != ProControlPhase::leaving) return Status::invalid_state; }
    s = control_.report_write(token, result);
    if (s == Status::ok) {
        if (result.disposition == ProWriteDisposition::failure) cleanup(Status::transport_failure, SessionLayer::control, false);
        else emit(SessionProgress{SessionAction::write, connection_, {}});
    }
    trace(SessionLayer::control, s == Status::ok && result.disposition == ProWriteDisposition::failure ? Status::transport_failure : s,
          result.transport_error, 0, 0, config_.server.port, result.bytes, true, {}, 0, token.connection, token.record); return s;
}
Status Session::receive_control(ProConnectionId connection, ProInput input) noexcept {
    auto s = before(); if (s != Status::ok) return s;
    if (control_blocked_) return Status::invalid_state;
    ProControlSnapshot v; s = control_.snapshot(v); if (s != Status::ok) return s;
    if (!v.login_fully_written) return Status::invalid_state;
    s = control_.receive(connection, input);
    if (s != Status::ok && s != Status::resource_exhausted && s != Status::capacity_reached && s != Status::invalid_argument && s != Status::stale_operation)
        cleanup(s, SessionLayer::control, false);
    trace(SessionLayer::control, s, 0, 0, 0, config_.server.port, input.size, false, {}, 0, connection); return s;
}
Status Session::control_eof(ProConnectionId connection) noexcept {
    auto s = before(); if (s != Status::ok) return s;
    s = control_.receive_eof(connection); if (s == Status::ok) cleanup(Status::transport_failure, SessionLayer::control, false); return s;
}
Status Session::control_failed(ProConnectionId connection, std::int32_t error) noexcept {
    auto s = before(); if (s != Status::ok) return s;
    s = control_.transport_failed(connection, error); if (s == Status::ok) cleanup(Status::transport_failure, SessionLayer::control, false);
    trace(SessionLayer::control, s == Status::ok ? Status::transport_failure : s, error, 0, 0, config_.server.port, 0, false, {}, 0, connection); return s;
}
Status Session::defer_control_loss(ProConnectionId connection, bool eof, std::int32_t error) noexcept {
    if (control_loss_) return control_loss_->connection == connection ? Status::ok : Status::stale_operation;
    const auto status = control_.connection_status(connection); if (status != Status::ok) return status;
    control_loss_ = ControlLoss{connection, eof, error};
    cleanup(Status::transport_failure, SessionLayer::control, false);
    stop_control_ = false; // Preserve actual failure/EOF rather than turn it into cancellation.
    return Status::ok;
}
Status Session::reset_control(bool discarded) noexcept {
    if (!discarded) return Status::invalid_argument;
    if (control_loss_) { const auto s = pump(); if (s != Status::ok) return s; }
    cleanup(Status::cancelled, SessionLayer::lifecycle, false);
    const auto s = control_.reset_connection();
    if (s == Status::ok) { control_blocked_ = false; stop_control_ = false; scan_completed_ = false; }
    return s;
}
Status Session::advance_time(TransportTime now) noexcept {
    if (now < now_) return Status::invalid_argument;
    auto s = before(); if (s != Status::ok) return s;
    s = control_.advance_time(now); if (s != Status::ok) return s;
    now_ = now; clock_pending_ = true; return pump();
}
Status Session::pdp_acquire(std::uint32_t port, TransportHandle& out) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    for (auto& slot : pdp_owners_) if (!slot) {
        TransportHandle h; s = pdp_.acquire(membership_, port, h); if (s == Status::ok) { slot = PdpOwner{h, port}; out = h; } return s;
    }
    return Status::capacity_reached;
}
Status Session::pdp_release(TransportHandle h) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    s = pdp_.release(h); if (s == Status::ok) for (auto& o : pdp_owners_) if (o && same_handle(o->handle, h)) o.reset(); return s;
}
Status Session::pdp_send_synthetic(TransportHandle h, const MacAddress& mac, std::uint32_t port, TransportInput input, std::vector<TransportOperation>& out) noexcept {
    auto s = before(true, true); if (s != Status::ok) return s;
    s = pdp_.send(h, mac, port, input, out); if (s == Status::ok) for (const auto op : out) track(SessionLayer::pdp, op);
    trace(SessionLayer::pdp, s, 0, 0, h.incarnation, static_cast<std::uint16_t>(pdp_port(port) ? port : 0), input.size, true); return s;
}
Status Session::pdp_pending(TransportOperation op, PdpPendingSend& out) noexcept { const auto s = before(true); return s == Status::ok ? pdp_.pending_send(op, out) : s; }
Status Session::pdp_report(TransportOperation op, TransportWriteResult r) noexcept {
    auto s = before(true); if (s != Status::ok) return s; s = pdp_.report_send(op, r);
    trace(SessionLayer::pdp, s == Status::ok && r.disposition == TransportWriteDisposition::failure ? Status::transport_failure : s,
          r.error, op.id, op.handle.incarnation, 0, r.bytes, true, {}, op.handle.generation); return s;
}
Status Session::pdp_cancel(TransportOperation op) noexcept { const auto s = before(true); return s == Status::ok ? pdp_.cancel(op) : s; }
Status Session::pdp_failed(TransportHandle h, std::int32_t error) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    std::uint32_t port = 0; for (const auto& o : pdp_owners_) if (o && same_handle(o->handle, h)) port = o->port;
    s = pdp_.transport_failed(h, error); if (s == Status::ok) for (auto& o : pdp_owners_) if (o && o->port == port) o.reset();
    trace(SessionLayer::pdp, s == Status::ok ? Status::transport_failure : s, error, 0, h.incarnation, static_cast<std::uint16_t>(port), 0, false, {}, h.generation); return s;
}
Status Session::pdp_incoming(TransportHandle h, TransportEndpoint source, std::uint32_t port, TransportInput input, bool truncated) noexcept {
    auto s = before(true); if (s != Status::ok) return s; s = pdp_.incoming(h, source, port, input, truncated);
    trace(SessionLayer::pdp, s, 0, 0, h.incarnation, static_cast<std::uint16_t>(pdp_port(port) ? port : 0), input.size, false, {}, h.generation); return s;
}
Status Session::pdp_incoming_from(TransportHandle h, const MacAddress& source, std::uint16_t source_port, std::uint32_t port, TransportInput input) noexcept {
    auto s = before(true); if (s != Status::ok) return s; s = pdp_.incoming_from(h, source, source_port, port, input);
    trace(SessionLayer::pdp, s, 0, 0, h.incarnation, static_cast<std::uint16_t>(pdp_port(port) ? port : 0), input.size, false, {}, h.generation); return s;
}
PdpReceiveResult Session::pdp_receive(TransportHandle h, std::size_t capacity, PdpDatagram& out, bool empty) noexcept {
    const auto s = before(true); return s == Status::ok ? pdp_.receive(h, capacity, out, empty) : PdpReceiveResult{s, 0};
}
Status Session::ptp_open(std::uint32_t local, const MacAddress& peer, std::uint32_t remote, TransportHandle& out) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    for (auto& slot : ptp_handles_) if (!slot) { TransportHandle h; s = ptp_.open(membership_, local, peer, remote, h); if (s == Status::ok) { slot = h; out = h; } return s; }
    return Status::capacity_reached;
}
Status Session::ptp_listen(std::uint32_t local, std::optional<MacAddress> peer, std::uint32_t remote, TransportHandle& out) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    for (auto& slot : ptp_handles_) if (!slot) { TransportHandle h; s = ptp_.listen(membership_, local, peer, remote, h); if (s == Status::ok) { slot = h; out = h; } return s; }
    return Status::capacity_reached;
}
Status Session::ptp_connect(TransportHandle h, TransportOperation& out) noexcept { auto s = before(true); if (s != Status::ok) return s; s = ptp_.connect(h, out); if (s == Status::pending) track(SessionLayer::ptp, out); return s; }
Status Session::ptp_accept(TransportHandle h, TransportOperation& out) noexcept { auto s = before(true); if (s != Status::ok) return s; s = ptp_.accept(h, out); if (s == Status::pending) track(SessionLayer::ptp, out); return s; }
Status Session::ptp_complete_connect(TransportOperation op, Status result, std::int32_t error) noexcept { const auto s = before(true); return s == Status::ok ? ptp_.complete_connect(op, result, error) : s; }
Status Session::ptp_complete_accept(TransportOperation op, Status result, TransportEndpoint peer, PtpAccepted& out, std::int32_t error) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    auto free = std::find_if(ptp_handles_.begin(), ptp_handles_.end(), [](const auto& h) { return !h; });
    if (result == Status::ok && free == ptp_handles_.end()) return Status::capacity_reached;
    PtpAccepted staged; s = ptp_.complete_accept(op, result, peer, staged, error);
    if (s == Status::ok && staged.handle.incarnation != 0) { *free = staged.handle; out = staged; } return s;
}
Status Session::ptp_complete_accept_from(TransportOperation op, Status result, const MacAddress& peer, std::uint16_t remote_port,
                                         PtpAccepted& out, std::int32_t error) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    auto free = std::find_if(ptp_handles_.begin(), ptp_handles_.end(), [](const auto& h) { return !h; });
    if (result == Status::ok && free == ptp_handles_.end()) return Status::capacity_reached;
    PtpAccepted staged; s = ptp_.complete_accept_from(op, result, peer, remote_port, staged, error);
    if (s == Status::ok && staged.handle.incarnation != 0) { *free = staged.handle; out = staged; } return s;
}
Status Session::ptp_send_synthetic(TransportHandle h, TransportInput input, TransportOperation& out) noexcept {
    auto s = before(true, true); if (s != Status::ok) return s;
    s = ptp_.send(h, input, out); if (s == Status::ok) track(SessionLayer::ptp, out);
    trace(SessionLayer::ptp, s, 0, s == Status::ok ? out.id : 0, h.incarnation, 0, input.size, true); return s;
}
Status Session::ptp_pending(TransportHandle h, PtpPendingWrite& out) noexcept { const auto s = before(true); return s == Status::ok ? ptp_.pending_write(h, out) : s; }
Status Session::ptp_report(TransportWriteToken token, TransportWriteResult result) noexcept {
    auto s = before(true); if (s != Status::ok) return s; s = ptp_.report_write(token, result);
    trace(SessionLayer::ptp, s == Status::ok && result.disposition == TransportWriteDisposition::failure ? Status::transport_failure : s,
          result.error, token.operation.id, token.operation.handle.incarnation, 0, result.bytes, true, {}, token.operation.handle.generation); return s;
}
Status Session::ptp_incoming(TransportHandle h, TransportInput input) noexcept { auto s = before(true); if (s != Status::ok) return s; s = ptp_.incoming(h, input); trace(SessionLayer::ptp, s, 0, 0, h.incarnation, 0, input.size, false, {}, h.generation); return s; }
Status Session::ptp_receive(TransportHandle h, std::size_t capacity, TransportBytes& out) noexcept { const auto s = before(true); return s == Status::ok ? ptp_.receive(h, capacity, out) : s; }
Status Session::ptp_eof(TransportHandle h) noexcept { auto s = before(true); if (s != Status::ok) return s; s = ptp_.eof(h); trace(SessionLayer::ptp, s == Status::ok ? Status::disconnected : s, 0, 0, h.incarnation, 0, 0, false, {}, h.generation); return s; }
Status Session::ptp_failed(TransportHandle h, std::int32_t error) noexcept { auto s = before(true); if (s != Status::ok) return s; s = ptp_.transport_failed(h, error); trace(SessionLayer::ptp, s == Status::ok ? Status::transport_failure : s, error, 0, h.incarnation, 0, 0, false, {}, h.generation); return s; }
Status Session::ptp_cancel(TransportOperation op) noexcept { const auto s = before(true); return s == Status::ok ? ptp_.cancel(op) : s; }
Status Session::ptp_close(TransportHandle h) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    s = ptp_.close(h); if (s == Status::ok) {
        for (auto& slot : ptp_handles_) if (slot && same_handle(*slot, h)) slot.reset();
        for (auto& f : framers_) if (f && same_handle(f->key.connection, h)) f.reset();
        forget_gameplay(h);
    } return s;
}
LobbyContext Session::lobby_context(const MacAddress& source, LobbyDirection direction) const noexcept {
    LobbyContext c; c.source = source; c.direction = direction; c.generation = membership_;
    c.allow_local_source = source == config_.local.mac && direction == LobbyDirection::native_to_psp;
    c.experimental_hall = config_.experimental_hall;
    // Catalog entries have already passed PRO identity/collision validation. This view is
    // metadata-only; registry, PDP source lookup and the four-hunter projection are unchanged.
    if(config_.relay && joined_ && registry_->membership_active() && registry_->generation()==membership_) {
        c.room_owner_generation=membership_;
        for(const auto& peer:pro_peers_) {
            if(c.room_owner_count==c.room_owner_identities.size())break;
            c.room_owner_identities[c.room_owner_count++]=peer.mac;
        }
    }
    return c;
}
bool Session::lobby_owner(TransportHandle h) const noexcept {
    for (const auto& o : pdp_owners_) if (o && same_handle(o->handle, h)) return o->port == 10000;
    return false;
}
Status Session::encode_lobby_record(LobbyInput input, LobbyBytes& out) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    s = translate_lobby_record(*registry_, lobby_context(config_.local.mac, LobbyDirection::native_to_psp), input, out).status;
    trace(SessionLayer::codec, s, 0, 0, 0, 10000, input.size, true, key(input, false)); return s;
}
Status Session::send_lobby(TransportHandle h, const MacAddress& outer, LobbyInput input, std::vector<TransportOperation>& out) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    if (!lobby_owner(h)) return Status::invalid_endpoint;
    if (!broadcast(outer)) { PeerEntry peer; s = registry_->lookup_active(membership_, outer, peer); if (s != Status::ok) { trace(SessionLayer::membership, s); return s; } }
    LobbyBytes converted; s = translate_lobby_datagram(*registry_, lobby_context(config_.local.mac, LobbyDirection::native_to_psp), input, converted).status;
    trace(SessionLayer::codec, s, 0, 0, h.incarnation, 10000, input.size, true, key(input, true));
    if (s != Status::ok) return s;
    note_indexed_roster(lobby_context(config_.local.mac, LobbyDirection::native_to_psp), input);
    s = pdp_.send(h, outer, 10000, {converted.data(), converted.size()}, out);
    if (s == Status::ok) for (const auto op : out) track(SessionLayer::pdp, op);
    trace(SessionLayer::pdp, s, 0, 0, h.incarnation, 10000, converted.size(), true); return s;
}
Status Session::send_lobby_frozen(TransportHandle h, const MacAddress& outer, LobbyInput input,
                                   const PdpFrozenRoute& route, std::vector<TransportOperation>& out) noexcept {
    if (!lobby_owner(h)) return Status::invalid_endpoint;
    LobbyBytes converted;
    const auto translated = translate_outbound_lobby(outer, input, converted);
    if (translated != Status::ok) return translated;
    const auto s = pdp_.send(h, outer, 10000, {converted.data(), converted.size()}, out, &route);
    if (s == Status::ok) for (const auto op : out) track(SessionLayer::pdp, op);
    return s;
}
Status Session::translate_outbound_lobby(const MacAddress& outer, LobbyInput input, LobbyBytes& out) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    // Stage 4C.3B.1 (review M1): the same routing preflight as PdpBridge::submit_lobby, applied
    // before the active-peer check and translation, so a datagram the bridge would refuse at
    // preflight is rejected here too and can never be counted as translated. The context is the
    // session's own translation context: the routing checks are source-independent and the
    // experimental gate is the same flag the bridge would receive.
    const LobbyContext context = lobby_context(config_.local.mac, LobbyDirection::native_to_psp);
    LobbyRoute route{};
    s = preflight_outbound_lobby_route(context, outer, input, route);
    if (s != Status::ok) return s;
    if (!broadcast(outer)) { PeerEntry peer; s = registry_->lookup_active(membership_, outer, peer); if (s != Status::ok) { trace(SessionLayer::membership, s); return s; } }
    LobbyBytes converted; s = translate_lobby_datagram(*registry_, context, input, converted).status;
    trace(SessionLayer::codec, s, 0, 0, 0, 10000, input.size, true, key(input, true));
    if (s == Status::ok) { note_indexed_roster(context, input); out = std::move(converted); }
    return s;
}
SessionLobbyReceiveResult Session::receive_lobby(TransportHandle h, PdpDatagram& out, LobbyReceiveEvidence* evidence) noexcept {
    if (evidence) evidence->valid = false;
    auto s = before(true); if (s != Status::ok) return {s, false};
    if (!lobby_owner(h)) return {Status::invalid_endpoint, false};
    PdpDatagram received; const auto read = pdp_.receive(h, 8192, received, true);
    if (read.status != Status::ok) return {read.status, false};
    const auto diag=[&](const char* stage,Status status) {
        registration_note(stage,received.bytes.data(),received.bytes.size(),false,received.generation,
            received.source,0,static_cast<int>(status),0,0,0,0,received.source_port,received.destination_port); };
    LobbyBytes converted; const LobbyInput input{received.bytes.data(), received.bytes.size()};
    s = translate_lobby_datagram(*registry_, lobby_context(received.source, LobbyDirection::psp_to_native), input, converted).status;
    trace(SessionLayer::codec, s, 0, 0, h.incarnation, received.destination_port, input.size, false, key(input, true));
    diag("registration.codec",s);
    if (s != Status::ok) return {s, true}; // Explicitly consumed, including allocation/schema failure.
    // Local recipient check, independent of codec membership (conservative, atomic): accept a datagram
    // whose records are all broadcast, or all addressed to this local identity. Mixed broadcast/unicast,
    // foreign or conflicting recipients are consumed and never delivered (no evidence of mixed datagrams).
    LobbyRoute route{};
    const auto routed = inspect_lobby_route(lobby_context(received.source, LobbyDirection::psp_to_native), input, route).status;
    const bool local_unicast = route.unicast == route.records &&
        std::equal(config_.local.mac.begin(), config_.local.mac.end(), route.destination.begin());
    if (routed != Status::ok || route.records == 0 || route.conflicting_unicast ||
        !(route.broadcast == route.records || local_unicast)) {
        trace(SessionLayer::codec, Status::invalid_endpoint, 0, 0, h.incarnation, received.destination_port, input.size, false);
        diag("registration.recipient_rejected",Status::invalid_endpoint);
        return {Status::invalid_endpoint, true};
    }
    if (evidence && received.bytes.size() <= evidence->capacity && converted.size() <= evidence->capacity &&
        registry_->copy_active_identities(received.generation, evidence->macs, evidence->ipv4, evidence->peers)) {
        evidence->generation = received.generation; evidence->source = received.source;
        evidence->source_port = received.source_port; evidence->destination_port = received.destination_port;
        evidence->experimental_hall = config_.experimental_hall;
        evidence->original_size = received.bytes.size(); evidence->translated_size = converted.size();
        std::copy(received.bytes.begin(), received.bytes.end(), evidence->original.begin());
        std::copy(converted.begin(), converted.end(), evidence->translated.begin()); evidence->valid = true;
    }
    diag("registration.recipient_accepted",Status::ok);
    note_indexed_roster(lobby_context(received.source, LobbyDirection::psp_to_native), input);
    received.bytes = std::move(converted); out = std::move(received); return {Status::ok, true};
}
// Stage 4E.2: the game's own indexed roster fixes the QuestNet participant count (native 100010F0C
// stores it at 10074C9C0+0x22; frame byte 2 and families 1-4 index into it). Only a datagram that
// was just translated successfully is read, so the count matches its validated size.
void Session::note_indexed_roster(const LobbyContext& context, LobbyInput input) noexcept {
    const auto count = indexed_roster_count(context, input);
    if (count >= 2 && count <= kGameplayHunters) { quest_generation_ = membership_; quest_participants_ = count; }
}
std::uint8_t Session::gameplay_participants() const noexcept {
    return quest_participants_ && quest_generation_ == membership_ ? quest_participants_ : kGameplayDefaultHunters;
}
Status Session::synthetic_lobby_feed(const MacAddress& source, LobbyDirection direction, LobbyInput input, LobbyBytes& out) noexcept {
    const auto s = before(true, true); if (s != Status::ok) return s;
    return lobby_stream_.feed(lobby_context(source, direction), input, out).status;
}
Status Session::synthetic_lobby_finish(const MacAddress& source, LobbyDirection direction, LobbyBytes& out) noexcept {
    const auto s = before(true, true); if (s != Status::ok) return s;
    return lobby_stream_.finish(lobby_context(source, direction), out).status;
}
GameplayDiagnosticFramer* Session::diagnostic(TransportHandle h, bool create, Status& status) noexcept {
    PtpConnectionView v; status = ptp_.view(h, v); if (status != Status::ok) return nullptr;
    if (!v.peer || (v.phase != PtpPhase::connected && v.phase != PtpPhase::draining_eof)) { status = Status::invalid_state; return nullptr; }
    for (auto& f : framers_) if (f && same_handle(f->key.connection, h)) return &f->framer;
    if (create) for (auto& f : framers_) if (!f) {
        const GameplayStreamKey k{h, *v.peer}; f = DiagnosticStream{k, GameplayDiagnosticFramer(k)}; return &f->framer;
    }
    status = create ? Status::capacity_reached : Status::not_found; return nullptr;
}
Status Session::diagnose_gameplay(TransportHandle h, TransportInput input, std::vector<TransportBytes>& out) noexcept {
    auto s = before(true, true); if (s != Status::ok) return s;
    auto* f = diagnostic(h, true, s); if (!f) return s;
    for (const auto& stream : framers_) if (stream && same_handle(stream->key.connection, h)) {
        s = f->feed(stream->key, input, out); trace(SessionLayer::diagnostic, s, 0, 0, h.incarnation, 0, input.size); return s;
    } return Status::not_found;
}
Status Session::finish_gameplay_diagnostic(TransportHandle h) noexcept {
    auto s = before(true, true); if (s != Status::ok) return s;
    auto* f = diagnostic(h, false, s); if (!f) return s;
    for (const auto& stream : framers_) if (stream && same_handle(stream->key.connection, h)) return f->finish(stream->key);
    return Status::not_found;
}
// ---------------------------------------------------------------- Stage 4D.2C QuestNet gameplay
Session::GameplayStreams* Session::gameplay_streams(TransportHandle h) noexcept {
    for (auto& g : gameplay_) if (g && same_handle(g->handle, h)) return &*g;
    for (auto& g : gameplay_) if (!g) {
        g.emplace(); g->handle = h;
        const auto participants = gameplay_participants();
        g->out.reset({LobbyDirection::native_to_psp, participants});
        g->in.reset({LobbyDirection::psp_to_native, participants});
        return &*g;
    }
    return nullptr;
}
void Session::forget_gameplay(TransportHandle h) noexcept {
    for (auto& g : gameplay_) if (g && same_handle(g->handle, h)) g.reset();
}
namespace {
void add(GameplayFilterStats& a, const GameplayFilterStats& b) noexcept {
    a.frames += b.frames; a.frames_forwarded += b.frames_forwarded; a.frames_emptied += b.frames_emptied;
    a.frames_malformed += b.frames_malformed; a.records += b.records; a.records_forwarded += b.records_forwarded;
    a.records_translated += b.records_translated; a.records_dropped += b.records_dropped; a.records_oversize += b.records_oversize;
    a.records_unrepresentable += b.records_unrepresentable;
    a.vectors_to_native += b.vectors_to_native; a.vector_departed_to_native += b.vector_departed_to_native;
    a.vector_failed_to_native += b.vector_failed_to_native;
}
GameplayFilterStats delta(const GameplayFilterStats& after, const GameplayFilterStats& before) noexcept {
    GameplayFilterStats d;
    d.frames = after.frames - before.frames; d.frames_forwarded = after.frames_forwarded - before.frames_forwarded;
    d.frames_emptied = after.frames_emptied - before.frames_emptied; d.frames_malformed = after.frames_malformed - before.frames_malformed;
    d.records = after.records - before.records; d.records_forwarded = after.records_forwarded - before.records_forwarded;
    d.records_translated = after.records_translated - before.records_translated; d.records_dropped = after.records_dropped - before.records_dropped;
    d.records_oversize = after.records_oversize - before.records_oversize;
    d.records_unrepresentable = after.records_unrepresentable - before.records_unrepresentable;
    d.vectors_to_native = after.vectors_to_native - before.vectors_to_native;
    d.vector_departed_to_native = after.vector_departed_to_native - before.vector_departed_to_native;
    d.vector_failed_to_native = after.vector_failed_to_native - before.vector_failed_to_native;
    return d;
}
} // namespace
Status Session::ptp_send_gameplay(TransportHandle h, TransportInput input) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    if (!config_.questnet_gameplay) return Status::unsupported_profile;
    if (input.size == 0) return Status::invalid_length;
    if (!input.data) return Status::invalid_argument;
    PtpConnectionView v; s = ptp_.view(h, v); if (s != Status::ok) return s;
    if (v.phase != PtpPhase::connected) return Status::disconnected;
    // Movement grows by 4 bytes per 24 native bytes: reserve the worst case before consuming.
    const auto worst = input.size + input.size / 6 + 16;
    if (v.outbound_bytes > config_.ptp.outbound_bytes || worst > config_.ptp.outbound_bytes - v.outbound_bytes ||
        v.writes >= config_.ptp.writes_per_connection) return Status::capacity_reached;
    auto* g = gameplay_streams(h); if (!g) return Status::capacity_reached;
    TransportBytes wire; const auto before_stats = g->out.stats();
    s = g->out.feed(input, wire);
    add(gameplay_stats_, delta(g->out.stats(), before_stats));
    if (s != Status::ok) { (void)ptp_.transport_failed(h, 0); forget_gameplay(h); return Status::malformed_record; }
    if (wire.empty()) return Status::ok;
    TransportOperation op; s = ptp_.send(h, {wire.data(), wire.size()}, op);
    if (s == Status::ok) track(SessionLayer::ptp, op);
    else { (void)ptp_.transport_failed(h, 0); forget_gameplay(h); } // Input consumed: never leave a gap.
    trace(SessionLayer::ptp, s, 0, s == Status::ok ? op.id : 0, h.incarnation, 0, wire.size(), true, {}, h.generation);
    return s;
}
Status Session::ptp_receive_gameplay(TransportHandle h, std::size_t capacity, TransportBytes& out) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    if (!config_.questnet_gameplay) return Status::unsupported_profile;
    TransportBytes wire; s = ptp_.receive(h, capacity, wire); if (s != Status::ok) return s;
    auto* g = gameplay_streams(h); if (!g) return Status::capacity_reached;
    TransportBytes native; const auto before_stats = g->in.stats();
    s = g->in.feed({wire.data(), wire.size()}, native);
    add(gameplay_stats_, delta(g->in.stats(), before_stats));
    if (s != Status::ok) { (void)ptp_.transport_failed(h, 0); forget_gameplay(h); return Status::malformed_record; }
    out = std::move(native); return Status::ok;
}
Status Session::pdp_send_gameplay(TransportHandle h, const MacAddress& mac, TransportInput input, std::vector<TransportOperation>& out) noexcept {
    auto s = before(true); if (s != Status::ok) return s;
    if (!config_.questnet_gameplay) return Status::unsupported_profile;
    bool gameplay = false; for (const auto& o : pdp_owners_) if (o && same_handle(o->handle, h) && o->port == 20001) gameplay = true;
    if (!gameplay) return Status::invalid_endpoint;
    TransportBytes wire; GameplayFilterStats f;
    s = filter_gameplay_frame({LobbyDirection::native_to_psp, gameplay_participants()}, input, wire, f);
    add(gameplay_stats_, f);
    if (s != Status::ok) return s;
    if (wire.empty()) { out.clear(); return Status::ok; }
    s = pdp_.send(h, mac, 20001, {wire.data(), wire.size()}, out);
    if (s == Status::ok) for (const auto op : out) track(SessionLayer::pdp, op);
    trace(SessionLayer::pdp, s, 0, 0, h.incarnation, 20001, wire.size(), true); return s;
}
PdpReceiveResult Session::pdp_receive_gameplay(TransportHandle h, PdpDatagram& out) noexcept {
    const auto s = before(true); if (s != Status::ok) return {s, 0};
    if (!config_.questnet_gameplay) return {Status::unsupported_profile, 0};
    PdpDatagram d; const auto r = pdp_.receive(h, 8192, d, false);
    if (r.status != Status::ok) return r;
    GameplayFilterStats f; TransportBytes native;
    const auto filtered = filter_gameplay_frame({LobbyDirection::psp_to_native, gameplay_participants()}, {d.bytes.data(), d.bytes.size()}, native, f);
    add(gameplay_stats_, f);
    // Consumed either way; a malformed or fully filtered datagram is returned empty.
    d.bytes = filtered == Status::ok ? std::move(native) : TransportBytes{};
    out = std::move(d); return {filtered == Status::ok || filtered == Status::malformed_record ? Status::ok : filtered, 0};
}
} // namespace mhnet
