#include "mhnet/pro_control.hpp"

#include "mhnet/identity.hpp"
#include "mhnet/room.hpp"

#include <algorithm>
#include <limits>
#include <new>
#include <utility>

namespace mhnet {
namespace {
bool same_token(ProOperationToken a, ProOperationToken b) noexcept {
    return a.connection == b.connection && a.operation == b.operation;
}
bool can_request(ProControlPhase phase) noexcept {
    return phase == ProControlPhase::login_sent || phase == ProControlPhase::server_responsive;
}
} // namespace
ProControl::ProControl(ProControlOptions options) noexcept : options_(options) {
    state_.parser = ProServerParser(options.parser);
}
template <typename Action> Status ProControl::transact(Action action) noexcept {
    try {
        State next = state_;
        const auto status = action(next);
        if (status == Status::ok) state_ = std::move(next);
        return status;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status ProControl::valid_options() const noexcept {
    if (options_.heartbeat_ms == 0 || options_.login_timeout_ms == 0 || options_.write_timeout_ms == 0 ||
        options_.scan_timeout_ms == 0 || options_.join_timeout_ms == 0 ||
        options_.outbound_bytes == 0 || options_.outbound_bytes > 1024 ||
        options_.outbound_records == 0 || options_.outbound_records > 16 ||
        options_.events < 4 || options_.events > 128 || options_.scan_results == 0 || options_.scan_results > 64 ||
        options_.parser.feed_bytes == 0 || options_.parser.feed_bytes > kMaxProFeedBytes ||
        options_.parser.events == 0 || options_.parser.events > kMaxProRecordsPerFeed) return Status::invalid_argument;
    return Status::ok;
}
Status ProControl::check_connection(const State& state, ProConnectionId connection) const noexcept {
    if (connection == 0 || connection != state.connection) return Status::stale_operation;
    if (state.phase == ProControlPhase::disconnected || state.phase == ProControlPhase::failed ||
        state.phase == ProControlPhase::cancelled) return Status::invalid_state;
    return Status::ok;
}
Status ProControl::emit(State& state, ProControlEvent event, bool critical) const {
    // Two slots are reserved for one terminal outcome plus membership invalidation.
    const auto limit = critical ? options_.events : options_.events - 2;
    if (state.events.size() >= limit) return Status::capacity_reached;
    state.events.push_back(std::move(event)); return Status::ok;
}
Status ProControl::enqueue(State& state, WriteKind kind, ProBytes bytes) const {
    std::size_t owned = 0; for (const auto& write : state.writes) owned += write.bytes.size();
    if (owned > options_.outbound_bytes || state.writes.size() >= options_.outbound_records ||
        bytes.size() > options_.outbound_bytes - owned) return Status::capacity_reached;
    if (state.next_write == std::numeric_limits<std::uint64_t>::max()) return Status::generation_exhausted;
    state.writes.push_back({{state.connection, ++state.next_write, 0}, kind, std::move(bytes), state.now});
    return Status::ok;
}
Status ProControl::start(State& state, ProOperationKind kind, MembershipGeneration generation) const noexcept {
    if (state.active) return Status::invalid_state;
    if (state.events.size() >= options_.events - 2) return Status::capacity_reached;
    if (state.next_operation == std::numeric_limits<ProOperationId>::max()) return Status::generation_exhausted;
    state.active = Operation{{state.connection, ++state.next_operation}, kind, state.now, generation, false};
    return Status::ok;
}
Status ProControl::complete(State& state, Status status, std::int32_t transport_error, bool critical) const {
    if (!state.active) return Status::ok;
    const auto op = *state.active;
    const auto result = emit(state, ProOutcome{op.token, op.kind, op.generation, status, transport_error}, critical);
    if (result == Status::ok) state.active.reset();
    return result;
}
Status ProControl::invalidate_membership(State& state, Status reason, bool critical) const {
    if (state.membership_generation == 0) return Status::ok;
    const auto status = emit(state, ProMembershipInvalidated{state.membership_token, state.membership_generation, reason}, critical);
    if (status != Status::ok) return status;
    state.membership_generation = 0; state.membership_token = {}; state.room.reset(); state.bssid.reset();
    return Status::ok;
}
Status ProControl::terminate(State& state, Status status, std::int32_t transport_error, ProControlPhase phase) const {
    auto result = complete(state, status, transport_error, true);
    if (result != Status::ok) return result;
    result = invalidate_membership(state, status, true);
    if (result != Status::ok) return result;
    state.phase = phase; state.failure = status; state.transport_error = transport_error;
    state.reset_required = true; state.writes.clear(); state.provisional.clear(); state.parser.reset();
    return Status::ok;
}
Status ProControl::transport_established(ProConnectionId& out) noexcept {
    ProConnectionId staged{};
    const auto result = transact([&](State& s) {
        const auto valid = valid_options(); if (valid != Status::ok) return valid;
        if (s.phase != ProControlPhase::disconnected || s.reset_required) return Status::invalid_state;
        if (s.events.size() > options_.events - 2) return Status::capacity_reached;
        if (s.connection == std::numeric_limits<ProConnectionId>::max()) return Status::generation_exhausted;
        staged = ++s.connection; s.connected = s.now; s.phase = ProControlPhase::transport_established;
        s.failure = Status::ok; s.transport_error = 0; s.login_written = false; s.responsive = false;
        s.parser.reset(); return Status::ok;
    });
    if (result == Status::ok) out = staged; return result;
}
Status ProControl::login(ProConnectionId connection, const MacAddress& mac, std::string_view nickname,
                         const ProductIdentifier& product, ProOperationToken& out) noexcept {
    ProOperationToken staged{};
    const auto result = transact([&](State& s) {
        auto status = check_connection(s, connection); if (status != Status::ok) return status;
        if (s.phase != ProControlPhase::transport_established) return Status::invalid_state;
        ProBytes bytes; status = encode_pro_login(mac, nickname, product, bytes); if (status != Status::ok) return status;
        status = start(s, ProOperationKind::login); if (status != Status::ok) return status;
        status = enqueue(s, WriteKind::login, std::move(bytes)); if (status != Status::ok) return status;
        staged = s.active->token; s.phase = ProControlPhase::login_queued; return Status::ok;
    });
    if (result == Status::ok) out = staged; return result;
}
Status ProControl::scan(ProConnectionId connection, ProOperationToken& out) noexcept {
    ProOperationToken staged{};
    const auto result = transact([&](State& s) {
        auto status = check_connection(s, connection); if (status != Status::ok) return status;
        if (!can_request(s.phase)) return Status::invalid_state;
        status = start(s, ProOperationKind::scan); if (status != Status::ok) return status;
        ProBytes bytes; status = encode_pro_command(ProCommand::scan, bytes); if (status != Status::ok) return status;
        status = enqueue(s, WriteKind::scan, std::move(bytes)); if (status != Status::ok) return status;
        s.provisional.clear(); staged = s.active->token; s.phase = ProControlPhase::scan_pending; return Status::ok;
    });
    if (result == Status::ok) out = staged; return result;
}
Status ProControl::join(ProConnectionId connection, const RoomSelection& room,
                        MembershipGeneration generation, ProOperationToken& out) noexcept {
    ProOperationToken staged{};
    const auto result = transact([&](State& s) {
        auto status = check_connection(s, connection); if (status != Status::ok) return status;
        if (!can_request(s.phase)) return Status::invalid_state;
        if (generation == 0) return Status::invalid_argument;
        ProBytes bytes; status = encode_pro_connect(room, bytes); if (status != Status::ok) return status;
        status = start(s, ProOperationKind::join, generation); if (status != Status::ok) return status;
        status = enqueue(s, WriteKind::join, std::move(bytes)); if (status != Status::ok) return status;
        staged = s.active->token; s.membership_token = staged; s.membership_generation = generation;
        s.room = room; s.bssid.reset(); s.phase = ProControlPhase::join_pending; return Status::ok;
    });
    if (result == Status::ok) out = staged; return result;
}
Status ProControl::leave(ProConnectionId connection, ProOperationToken& out) noexcept {
    ProOperationToken staged{};
    const auto result = transact([&](State& s) {
        auto status = check_connection(s, connection); if (status != Status::ok) return status;
        if (s.phase != ProControlPhase::backend_joined) return Status::invalid_state;
        status = start(s, ProOperationKind::leave, s.membership_generation); if (status != Status::ok) return status;
        ProBytes bytes; status = encode_pro_command(ProCommand::disconnect, bytes); if (status != Status::ok) return status;
        s.writes.clear(); // Only unsent one-byte heartbeats can be queued while idle/joined.
        status = enqueue(s, WriteKind::leave, std::move(bytes)); if (status != Status::ok) return status;
        status = invalidate_membership(s, Status::ok); if (status != Status::ok) return status;
        staged = s.active->token; s.phase = ProControlPhase::leaving; s.reset_required = true; return Status::ok;
    });
    if (result == Status::ok) out = staged; return result;
}
Status ProControl::cancel(ProOperationToken token) noexcept {
    return transact([&](State& s) {
        if (!s.active || !same_token(s.active->token, token)) return Status::stale_operation;
        return terminate(s, Status::cancelled, 0, ProControlPhase::cancelled);
    });
}
Status ProControl::pending_write(ProConnectionId connection, ProPendingWrite& out) const noexcept {
    const auto status = check_connection(state_, connection); if (status != Status::ok) return status;
    if (state_.writes.empty()) return Status::would_block;
    try {
        const auto& w = state_.writes.front(); ProPendingWrite result{w.token, {}};
        result.bytes.assign(w.bytes.begin() + static_cast<std::ptrdiff_t>(w.token.offset), w.bytes.end());
        out = std::move(result); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status ProControl::report_write(ProWriteToken token, ProWriteResult result) noexcept {
    return transact([&](State& s) {
        const auto status = check_connection(s, token.connection); if (status != Status::ok) return status;
        if (s.writes.empty()) return Status::stale_operation;
        auto& w = s.writes.front();
        if (token.record != w.token.record || token.offset != w.token.offset) return Status::stale_operation;
        if (result.disposition == ProWriteDisposition::failure) {
            if (result.bytes != 0) return Status::invalid_argument;
            return terminate(s, Status::transport_failure, result.transport_error);
        }
        if (result.disposition != ProWriteDisposition::progress && result.disposition != ProWriteDisposition::would_block) return Status::invalid_argument;
        if (result.transport_error != 0 || result.bytes > w.bytes.size() - w.token.offset ||
            (result.disposition == ProWriteDisposition::would_block && result.bytes != 0)) return Status::invalid_argument;
        if (result.bytes == 0) return Status::would_block;
        w.token.offset += result.bytes;
        if (w.token.offset != w.bytes.size()) return Status::ok;
        const auto kind = w.kind; s.writes.erase(s.writes.begin());
        if (kind == WriteKind::ping) { s.last_ping = s.now; return Status::ok; }
        if (kind == WriteKind::login) {
            // I/O has already happened: reserved outcome space must prevent replay of written bytes.
            const auto done = complete(s, Status::ok, 0, true); if (done != Status::ok) return done;
            s.login_written = true; s.last_ping = s.now; s.phase = ProControlPhase::login_sent;
        } else if (kind == WriteKind::leave) {
            const auto done = complete(s, Status::ok, 0, true); if (done != Status::ok) return done;
            s.phase = ProControlPhase::disconnected; s.parser.reset();
        } else if (s.active) s.active->sent = true;
        return Status::ok;
    });
}
Status ProControl::apply(State& s, const ProServerRecord& record) const {
    if (const auto* scan = std::get_if<ProScanResult>(&record)) {
        if (s.phase != ProControlPhase::scan_pending || !s.active || !s.active->sent) return Status::invalid_state;
        for (const auto& old : s.provisional) if (old.wire.group == scan->group && old.wire.bssid == scan->bssid) return Status::ok;
        if (s.provisional.size() >= options_.scan_results) return Status::capacity_reached;
        ProScanObservation observation{*scan, {}}; RoomSelection room{};
        if (parse_room(kInitialProduct, scan->group, room) == Status::ok) observation.supported_room = room;
        s.provisional.push_back(std::move(observation)); return Status::ok;
    }
    if (std::holds_alternative<ProScanComplete>(record)) {
        if (s.phase != ProControlPhase::scan_pending || !s.active || !s.active->sent) return Status::invalid_state;
        const auto status = complete(s, Status::ok); if (status != Status::ok) return status;
        s.visible = std::move(s.provisional); s.provisional.clear(); s.responsive = true; s.phase = ProControlPhase::server_responsive;
        return Status::ok;
    }
    if (const auto* chat = std::get_if<ProChat>(&record)) return emit(s, ProChatEvent{s.connection, *chat});
    if (s.phase != ProControlPhase::backend_joined &&
        !(s.phase == ProControlPhase::join_pending && s.active && s.active->sent)) return Status::invalid_state;
    if (const auto* peer = std::get_if<ProPeerConnect>(&record)) {
        return emit(s, ProMembershipEvent{s.membership_token, s.membership_generation, *peer});
    }
    if (const auto* peer = std::get_if<ProPeerDisconnect>(&record)) {
        return emit(s, ProMembershipEvent{s.membership_token, s.membership_generation, *peer});
    }
    if (const auto* bssid = std::get_if<ProConnectBssid>(&record)) {
        if (s.phase != ProControlPhase::join_pending || !is_valid_unicast(bssid->bssid)) return Status::invalid_state;
        auto status = emit(s, ProMembershipEvent{s.membership_token, s.membership_generation, *bssid});
        if (status != Status::ok) return status;
        status = complete(s, Status::ok); if (status != Status::ok) return status;
        s.bssid = bssid->bssid; s.phase = ProControlPhase::backend_joined; s.responsive = true; return Status::ok;
    }
    return Status::invalid_state;
}
Status ProControl::receive(ProConnectionId connection, ProInput input) noexcept {
    auto status = check_connection(state_, connection); if (status != Status::ok) return status;
    if (!state_.login_written || state_.phase == ProControlPhase::leaving) return Status::invalid_state;
    if (input.size != 0 && input.data == nullptr) return Status::invalid_argument;
    try {
        State next = state_; std::vector<ProServerRecord> records;
        auto parsed = next.parser.feed(input, records); status = parsed.status;
        if (status == Status::ok) for (const auto& record : records) { status = apply(next, record); if (status != Status::ok) break; }
        // Capacity/allocator backpressure accepts no bytes or state: drain then retry this exact input.
        if (status == Status::capacity_reached || status == Status::resource_exhausted) return status;
        if (status != Status::ok) {
            State failed = state_; const auto ended = terminate(failed, status);
            if (ended != Status::ok) return ended;
            state_ = std::move(failed); return status;
        }
        state_ = std::move(next); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status ProControl::receive_eof(ProConnectionId connection) noexcept {
    return transact([&](State& s) {
        const auto status = check_connection(s, connection); if (status != Status::ok) return status;
        const auto finished = s.parser.finish();
        return terminate(s, finished == Status::truncated ? Status::truncated : Status::transport_failure);
    });
}
Status ProControl::transport_failed(ProConnectionId connection, std::int32_t error) noexcept {
    return transact([&](State& s) {
        const auto status = check_connection(s, connection); if (status != Status::ok) return status;
        return terminate(s, Status::transport_failure, error);
    });
}
Status ProControl::advance_time(ProTimeMs now) noexcept {
    return transact([&](State& s) {
        const auto valid = valid_options(); if (valid != Status::ok) return valid;
        if (now < s.now) return Status::invalid_argument;
        s.now = now;
        if (s.phase == ProControlPhase::disconnected || s.phase == ProControlPhase::failed || s.phase == ProControlPhase::cancelled) return Status::ok;
        if ((!s.login_written && now - s.connected >= options_.login_timeout_ms) ||
            (!s.writes.empty() && now - s.writes.front().queued >= options_.write_timeout_ms)) return terminate(s, Status::timeout);
        if (s.active && ((s.active->kind == ProOperationKind::scan && now - s.active->started >= options_.scan_timeout_ms) ||
                         (s.active->kind == ProOperationKind::join && now - s.active->started >= options_.join_timeout_ms))) return terminate(s, Status::timeout);
        if (s.login_written && s.phase != ProControlPhase::leaving && now - s.last_ping >= options_.heartbeat_ms) {
            for (const auto& w : s.writes) if (w.kind == WriteKind::ping) return Status::ok;
            ProBytes bytes; const auto status = encode_pro_command(ProCommand::ping, bytes);
            return status == Status::ok ? enqueue(s, WriteKind::ping, std::move(bytes)) : status;
        }
        return Status::ok;
    });
}
Status ProControl::reset_connection() noexcept {
    return transact([&](State& s) {
        auto status = complete(s, Status::cancelled, 0, true); if (status != Status::ok) return status;
        status = invalidate_membership(s, Status::cancelled, true); if (status != Status::ok) return status;
        s.phase = ProControlPhase::disconnected; s.login_written = false; s.responsive = false; s.reset_required = false;
        s.writes.clear(); s.provisional.clear(); s.visible.clear(); s.parser.reset();
        s.failure = Status::ok; s.transport_error = 0; return Status::ok;
    });
}
Status ProControl::snapshot(ProControlSnapshot& out) const noexcept {
    try {
        ProControlSnapshot result{}; result.phase = state_.phase; result.connection = state_.connection;
        result.now_ms = state_.now; result.login_fully_written = state_.login_written;
        result.server_responsive = state_.responsive; result.requires_connection_reset = state_.reset_required;
        if (state_.active) result.pending = state_.active->token;
        result.membership_generation = state_.membership_generation; result.room = state_.room; result.bssid = state_.bssid;
        result.scan_results = state_.visible; result.queued_records = state_.writes.size();
        for (const auto& w : state_.writes) result.queued_bytes += w.bytes.size() - w.token.offset;
        result.last_failure = state_.failure; result.transport_error = state_.transport_error;
        out = std::move(result); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
void ProControl::drain_events(std::vector<ProControlEvent>& out) noexcept { out = std::move(state_.events); state_.events.clear(); }
} // namespace mhnet
