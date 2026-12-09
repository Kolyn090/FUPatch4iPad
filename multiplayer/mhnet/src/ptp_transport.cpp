#include "mhnet/ptp_transport.hpp"
#include <cerrno>
#include <algorithm>
#include <limits>
#include <new>
#include <utility>

namespace mhnet {
namespace {
constexpr auto max_id = std::numeric_limits<std::uint64_t>::max();
const PeerEntry* member(const PeerSnapshot& s, const MacAddress& mac) noexcept {
    for (const auto& p : s.peers) if (p.peer.mac == mac) return &p;
    return nullptr;
}
bool completion_status(Status s) noexcept {
    return s == Status::ok || s == Status::would_block || s == Status::refused || s == Status::transport_failure;
}
}
PtpTransport::PtpTransport(const PeerRegistry& r, SimulatedTransportIo& io, PtpOptions o) noexcept : registry_(r), io_(io), options_(o) {}
PtpTransport::~PtpTransport() { reset(); }
Status PtpTransport::options_status() const noexcept {
    const auto status = validate_transport_profile(options_.profile); if (status != Status::ok) return status;
    if (options_.resources == 0 || options_.resources > 16 || options_.outbound_bytes == 0 || options_.outbound_bytes > 8192 ||
        options_.receive_bytes == 0 || options_.receive_bytes > 32768 || options_.writes_per_connection == 0 || options_.writes_per_connection > 16 ||
        options_.completions == 0 || options_.completions > 128 || options_.connect_timeout_ms == 0 || options_.accept_timeout_ms == 0 || options_.write_timeout_ms == 0)
        return Status::invalid_argument;
    return Status::ok;
}
PtpStats PtpTransport::stats() const noexcept {
    PtpStats s{}; s.completions = outcome_count_;
    for (const auto& c : connections_) if (c) { ++s.handles; if (c->resource) ++s.resources; if (c->pending) ++s.pending; s.received_bytes += c->received.size(); }
    for (const auto& w : writes_) if (w) { ++s.writes; s.outbound_bytes += w->bytes.size(); }
    return s;
}
bool PtpTransport::has_credit() const noexcept { const auto s = stats(); return outcome_count_ + s.pending + s.writes < options_.completions; }
std::size_t PtpTransport::free_slot() const noexcept {
    if (stats().handles >= options_.resources) return connections_.size();
    for (std::size_t i = 0; i < connections_.size(); ++i) if (!connections_[i]) return i;
    return connections_.size();
}
PtpTransport::Connection* PtpTransport::find(TransportHandle h) noexcept {
    for (auto& c : connections_) if (c && same_handle(c->key, h)) return &*c;
    return nullptr;
}
void PtpTransport::complete(Connection& c, Status status, std::int32_t error, std::optional<PtpAccepted> accepted) noexcept {
    if (!c.pending) return;
    outcomes_[outcome_count_++] = {{c.pending->token, status, error, accepted ? accepted->peer : c.peer.value_or(MacAddress{})}, c.pending->kind, accepted};
    c.pending.reset();
}
void PtpTransport::finish_write(std::size_t i, Status status, std::int32_t error) noexcept {
    if (!writes_[i]) return;
    const auto* c = find(writes_[i]->token.operation.handle);
    outcomes_[outcome_count_++] = {{writes_[i]->token.operation, status, error, c ? c->peer.value_or(MacAddress{}) : MacAddress{}}, PtpOperationKind::send, {}};
    writes_[i].reset();
}
const char* ptp_termination_name(PtpTermination t) noexcept {
    switch (t) {
    case PtpTermination::none: return "none";
    case PtpTermination::orderly_eof: return "orderly_eof";
    case PtpTermination::peer_reset_receive: return "peer_reset_receive";
    case PtpTermination::peer_reset_send: return "peer_reset_send";
    case PtpTermination::receive_error: return "receive_error";
    case PtpTermination::send_error: return "send_error";
    case PtpTermination::stream_fault: return "stream_fault";
    case PtpTermination::write_timeout: return "write_timeout";
    case PtpTermination::connect_failed: return "connect_failed";
    case PtpTermination::local_close: return "local_close";
    case PtpTermination::peer_removed: return "peer_removed";
    case PtpTermination::membership_ended: return "membership_ended";
    }
    return "unknown";
}
bool ptp_peer_terminated(PtpTermination t) noexcept {
    return t == PtpTermination::orderly_eof || t == PtpTermination::peer_reset_receive || t == PtpTermination::peer_reset_send;
}
void PtpTransport::invalidate(Connection& c, Status status, std::int32_t error, bool keep_receive, PtpTermination reason) noexcept {
    const auto resource = c.resource; c.resource = 0;
    if (c.phase != PtpPhase::draining_eof) {
        c.orderly_eof = status == Status::disconnected && keep_receive;
        if (c.termination == PtpTermination::none) { c.termination = reason; c.termination_error = error; }
    }
    c.phase = PtpPhase::draining_eof;
    complete(c, status, error);
    for (std::size_t i = 0; i < writes_.size(); ++i) if (writes_[i] && same_handle(writes_[i]->token.operation.handle, c.key)) finish_write(i, status, error);
    if (!keep_receive) c.received.clear();
    if (resource) io_.close(resource);
}
void PtpTransport::reset(Status reason) noexcept {
    for (auto& c : connections_) if (c) { invalidate(*c, reason, 0, false, PtpTermination::membership_ended); c.reset(); }
}
Status PtpTransport::synchronize() noexcept {
    const auto valid = options_status(); if (valid != Status::ok) return valid;
    const auto gen = registry_.generation();
    for (auto& c : connections_) if (c && (!registry_.membership_active() || c->key.generation != gen)) {
        invalidate(*c, Status::stale_generation, 0, false, PtpTermination::membership_ended); c.reset();
    }
    if (!registry_.membership_active()) return Status::missing_membership;
    PeerSnapshot s; const auto status = transport_snapshot(registry_, gen, s); if (status != Status::ok) return status;
    for (auto& c : connections_) if (c && c->peer) {
        const auto* p = member(s, *c->peer);
        if (!p || p->local || p->peer.ipv4 != c->remote.ipv4) { invalidate(*c, Status::retiring_identity, 0, false, PtpTermination::peer_removed); c.reset(); }
    }
    return Status::ok;
}
Status PtpTransport::ready(TransportHandle h, Connection*& out) noexcept {
    const auto status = synchronize();
    if (h.generation == 0 || h.generation != registry_.generation()) return Status::stale_generation;
    if (status != Status::ok) return status;
    out = find(h); return out ? Status::ok : Status::invalid_endpoint;
}
Status PtpTransport::make(MembershipGeneration gen, std::uint32_t local_index, std::optional<MacAddress> peer,
                          std::uint32_t remote_index, bool listener, TransportHandle& out) noexcept {
    std::uint16_t local_port{}, remote_port{};
    auto status = reliable_port(local_index, local_port); if (status != Status::ok) return status;
    status = reliable_port(remote_index, remote_port); if (status != Status::ok) return status;
    status = synchronize(); if (status != Status::ok) return status;
    PeerSnapshot s; status = transport_snapshot(registry_, gen, s); if (status != Status::ok) return status;
    const PeerEntry* remote = peer ? member(s, *peer) : nullptr;
    if (peer && !remote) { PeerEntry ignored; return registry_.lookup_active(gen, *peer, ignored); }
    if (remote && remote->local) return Status::local_identity;
    if (!listener && !remote) return Status::invalid_argument;
    const auto slot = free_slot(); if (slot == connections_.size()) return Status::capacity_reached;
    if (next_id_ == max_id) return Status::generation_exhausted;
    for (const auto& c : connections_) if (c && c->resource && c->local.port == local_port &&
        ((listener && c->phase == PtpPhase::listening) || (!listener && c->peer == peer && c->remote.port == remote_port && c->phase != PtpPhase::listening))) return Status::endpoint_conflict;
    detail::ResourceGuard resource(io_);
    status = io_.create(SimResourceKind::stream, resource.id); if (status != Status::ok) return status;
    const TransportEndpoint local{s.peers.front().peer.ipv4, static_cast<std::uint16_t>(!listener && options_.ephemeral_connector_ports ? 0 : local_port)};
    status = io_.bind(resource.id, local); if (status != Status::ok) return status;
    if (listener) { status = io_.listen(resource.id); if (status != Status::ok) return status; }
    const TransportHandle key{gen, ++next_id_};
    connections_[slot] = Connection{key, listener ? PtpPhase::listening : PtpPhase::allocated,
                                   resource.release(), local, {remote ? remote->peer.ipv4 : Ipv4Address{}, remote_port}, peer, {}, {}};
    out = key; return Status::ok;
}
Status PtpTransport::open(MembershipGeneration gen, std::uint32_t local_index, const MacAddress& peer, std::uint32_t remote_index, TransportHandle& out) noexcept {
    return make(gen, local_index, peer, remote_index, false, out);
}
Status PtpTransport::listen(MembershipGeneration gen, std::uint32_t local_index, std::optional<MacAddress> peer, std::uint32_t remote_index, TransportHandle& out) noexcept {
    return make(gen, local_index, peer, remote_index, true, out);
}
Status PtpTransport::begin(Connection& c, PtpOperationKind kind, TransportOperation& out) noexcept {
    if (c.pending) { if (c.pending->kind != kind) return Status::invalid_state; out = c.pending->token; return Status::pending; }
    if (!has_credit()) return Status::capacity_reached;
    if (next_operation_ == max_id) return Status::generation_exhausted;
    c.pending = Operation{{c.key, ++next_operation_}, kind, now_};
    out = c.pending->token;
    const auto status = kind == PtpOperationKind::connect ? io_.request_connect_peer(c.resource, c.remote, c.peer.value_or(MacAddress{}))
                                                          : io_.request_accept(c.resource);
    if (status != Status::ok) {
        complete(c, status);
        if (kind == PtpOperationKind::connect) invalidate(c, status, 0, false, PtpTermination::connect_failed);
    }
    return Status::pending; // Admission/notification; inspect outcome on immediate simulated failure.
}
Status PtpTransport::connect(TransportHandle h, TransportOperation& out) noexcept {
    Connection* c{}; const auto status = ready(h, c); if (status != Status::ok) return status;
    if (c->phase != PtpPhase::allocated && c->phase != PtpPhase::connecting) return Status::invalid_state;
    const auto result = begin(*c, PtpOperationKind::connect, out);
    if (result == Status::pending && c->pending) c->phase = PtpPhase::connecting;
    return result;
}
Status PtpTransport::accept(TransportHandle h, TransportOperation& out) noexcept {
    Connection* c{}; const auto status = ready(h, c); if (status != Status::ok) return status;
    if (c->phase != PtpPhase::listening) return Status::invalid_state;
    return begin(*c, PtpOperationKind::accept, out);
}
Status PtpTransport::operation_status(TransportOperation op) const noexcept {
    if (op.handle.generation != registry_.generation() || !registry_.membership_active()) return Status::stale_generation;
    for (const auto& c : connections_) if (c && c->pending && same_operation(c->pending->token, op)) return Status::pending;
    for (const auto& w : writes_) if (w && same_operation(w->token.operation, op)) return Status::pending;
    for (std::size_t i = 0; i < outcome_count_; ++i) if (same_operation(outcomes_[i].result.operation, op)) return outcomes_[i].result.status;
    return Status::stale_operation;
}
Status PtpTransport::complete_connect(TransportOperation op, Status result, std::int32_t error) noexcept {
    if (!completion_status(result) || ((result == Status::ok || result == Status::would_block) && error != 0)) return Status::invalid_argument;
    Connection* c{}; const auto status = ready(op.handle, c); if (status != Status::ok) return status;
    if (!c->pending || c->pending->kind != PtpOperationKind::connect || !same_operation(c->pending->token, op)) return Status::stale_operation;
    if (result == Status::would_block) return result;
    if (result == Status::ok) { c->phase = PtpPhase::connected; complete(*c, result); }
    else invalidate(*c, result, error, false, PtpTermination::connect_failed);
    return Status::ok;
}
Status PtpTransport::complete_accept(TransportOperation op, Status result, TransportEndpoint remote, PtpAccepted& out, std::int32_t error) noexcept {
    if (options_.profile.relay) return Status::unsupported_profile;
    return finish_accept(op, result, std::nullopt, remote, out, error);
}
Status PtpTransport::complete_accept_from(TransportOperation op, Status result, const MacAddress& peer, std::uint16_t remote_port,
                                          PtpAccepted& out, std::int32_t error) noexcept {
    if (!options_.profile.relay) return Status::unsupported_profile;
    return finish_accept(op, result, peer, TransportEndpoint{{}, remote_port}, out, error);
}
Status PtpTransport::finish_accept(TransportOperation op, Status result, std::optional<MacAddress> by_mac, TransportEndpoint remote,
                                   PtpAccepted& out, std::int32_t error) noexcept {
    if (!completion_status(result) || ((result == Status::ok || result == Status::would_block) && error != 0)) return Status::invalid_argument;
    Connection* c{}; auto status = ready(op.handle, c); if (status != Status::ok) return status;
    if (!c->pending || c->pending->kind != PtpOperationKind::accept || !same_operation(c->pending->token, op)) return Status::stale_operation;
    if (result == Status::would_block) return result;
    if (result != Status::ok) { complete(*c, result, error); return Status::ok; }
    PeerSnapshot s; status = transport_snapshot(registry_, op.handle.generation, s); if (status != Status::ok) return status;
    PeerEntry peer; Status resolved = Status::not_found;
    if (!by_mac) resolved = resolve_transport_ipv4(s, remote.ipv4, peer);
    else if (const auto* found = member(s, *by_mac)) {
        try { peer = *found; resolved = Status::ok; } catch (const std::bad_alloc&) { resolved = Status::resource_exhausted; }
        remote.ipv4 = peer.peer.ipv4;   // The member's PRO token, as connectors record it (synchronize compares it).
    }
    if (resolved == Status::resource_exhausted) return resolved; // Retry notification; no resource transferred yet.
    const auto slot = free_slot();
    if (slot == connections_.size()) { complete(*c, Status::capacity_reached); return Status::ok; }
    if (next_id_ == max_id) { complete(*c, Status::generation_exhausted); return Status::ok; }
    detail::ResourceGuard resource(io_);
    status = io_.accept(c->resource, resource.id);
    if (status != Status::ok) { complete(*c, status); return Status::ok; }
    if (resolved != Status::ok || peer.local || (c->peer && *c->peer != peer.peer.mac) || (!options_.ephemeral_connector_ports && c->remote.port != remote.port)) {
        complete(*c, resolved != Status::ok ? resolved : peer.local ? Status::local_identity : Status::endpoint_conflict);
        return Status::ok; // Guard closes rejected accepted resource; listener remains usable.
    }
    const TransportHandle key{op.handle.generation, ++next_id_};
    connections_[slot] = Connection{key, PtpPhase::connected, resource.release(), c->local, remote, peer.peer.mac, {}, {}};
    const PtpAccepted accepted{key, peer.peer.mac, remote.port};
    complete(*c, Status::ok, 0, accepted); out = accepted; return Status::ok;
}
Status PtpTransport::send(TransportHandle h, TransportInput input, TransportOperation& out) noexcept {
    if (input.size == 0) return Status::invalid_length;
    if (input.size > options_.outbound_bytes) return Status::capacity_reached;
    if (!input.data) return Status::invalid_argument;
    Connection* c{}; const auto status = ready(h, c); if (status != Status::ok) return status;
    if (c->phase != PtpPhase::connected) return Status::disconnected;
    std::size_t owned = 0, count = 0, slot = writes_.size();
    for (std::size_t i = 0; i < writes_.size(); ++i) {
        if (!writes_[i]) { if (slot == writes_.size()) slot = i; }
        else if (same_handle(writes_[i]->token.operation.handle, h)) { owned += writes_[i]->bytes.size(); ++count; }
    }
    if (input.size > options_.outbound_bytes - owned || count >= options_.writes_per_connection || slot == writes_.size() || !has_credit()) return Status::capacity_reached;
    if (next_operation_ == max_id) return Status::generation_exhausted;
    try {
        TransportBytes bytes(input.data, input.data + input.size);
        const TransportOperation token{h, ++next_operation_};
        writes_[slot] = Write{{token, 0}, std::move(bytes), now_}; out = token; return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status PtpTransport::pending_write(TransportHandle h, PtpPendingWrite& out) noexcept {
    Connection* c{}; const auto status = ready(h, c); if (status != Status::ok) return status;
    if (c->phase != PtpPhase::connected) return Status::disconnected;
    const Write* front = nullptr;
    for (const auto& w : writes_) if (w && same_handle(w->token.operation.handle, h) && (!front || w->token.operation.id < front->token.operation.id)) front = &*w;
    if (!front) return Status::would_block;
    try { PtpPendingWrite copy{front->token, c->resource, {}};
        copy.bytes.assign(front->bytes.begin() + static_cast<std::ptrdiff_t>(front->token.offset), front->bytes.end());
        out = std::move(copy); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status PtpTransport::report_write(TransportWriteToken token, TransportWriteResult result) noexcept {
    Connection* c{}; const auto status = ready(token.operation.handle, c); if (status != Status::ok) return status;
    if (c->phase != PtpPhase::connected) return Status::disconnected;
    std::size_t slot = writes_.size();
    for (std::size_t i = 0; i < writes_.size(); ++i) if (writes_[i] && same_handle(writes_[i]->token.operation.handle, c->key) &&
        (slot == writes_.size() || writes_[i]->token.operation.id < writes_[slot]->token.operation.id)) slot = i;
    if (slot == writes_.size() || !same_operation(writes_[slot]->token.operation, token.operation) || writes_[slot]->token.offset != token.offset) return Status::stale_operation;
    auto& w = *writes_[slot];
    if (result.disposition == TransportWriteDisposition::failure) {
        if (result.bytes != 0) return Status::invalid_argument;
        // Stage 4E.4: the peer's reset seen by a send (EPIPE/ECONNRESET) keeps the received bytes for
        // draining, like an EOF; any other send error is a local/path failure as before.
        const bool reset = result.error == EPIPE || result.error == ECONNRESET;
        invalidate(*c, Status::transport_failure, result.error, reset,
                   reset ? PtpTermination::peer_reset_send : PtpTermination::send_error);
        return Status::ok;
    }
    if ((result.disposition != TransportWriteDisposition::progress && result.disposition != TransportWriteDisposition::would_block) || result.error != 0 ||
        result.bytes > w.bytes.size() - w.token.offset || (result.disposition == TransportWriteDisposition::would_block && result.bytes != 0)) return Status::invalid_argument;
    if (result.bytes == 0) return Status::would_block;
    w.token.offset += result.bytes;
    if (w.token.offset == w.bytes.size()) finish_write(slot, Status::ok);
    return Status::ok;
}
Status PtpTransport::incoming(TransportHandle h, TransportInput input) noexcept {
    if (input.size > options_.receive_bytes) return Status::capacity_reached;
    if (input.size != 0 && !input.data) return Status::invalid_argument;
    Connection* c{}; const auto status = ready(h, c); if (status != Status::ok) return status;
    if (c->phase != PtpPhase::connected) return Status::disconnected;
    if (input.size > options_.receive_bytes - c->received.size()) return Status::capacity_reached;
    try { if (input.size) c->received.insert(c->received.end(), input.data, input.data + input.size); return Status::ok; }
    catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status PtpTransport::receive(TransportHandle h, std::size_t capacity, TransportBytes& out) noexcept {
    if (capacity == 0) return Status::invalid_length;
    Connection* c{}; const auto status = ready(h, c); if (status != Status::ok) return status;
    if (c->phase != PtpPhase::connected && c->phase != PtpPhase::draining_eof) return Status::invalid_state;
    if (c->received.empty()) return c->phase == PtpPhase::draining_eof ? Status::disconnected : Status::would_block;
    try { const auto count = std::min(capacity, c->received.size());
        TransportBytes bytes(c->received.begin(), c->received.begin() + static_cast<std::ptrdiff_t>(count));
        c->received.erase(c->received.begin(), c->received.begin() + static_cast<std::ptrdiff_t>(count));
        out = std::move(bytes); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status PtpTransport::eof(TransportHandle h) noexcept {
    Connection* c{}; const auto status = ready(h, c); if (status != Status::ok) return status;
    if (c->phase != PtpPhase::connected) return Status::invalid_state;
    invalidate(*c, Status::disconnected, 0, true, PtpTermination::orderly_eof); return Status::ok;
}
Status PtpTransport::transport_failed(TransportHandle h, std::int32_t error) noexcept {
    Connection* c{}; const auto status = ready(h, c); if (status != Status::ok) return status;
    // Stage 4E.4: error 0 is MHNet's own stream fault (malformed frame, capacity); ECONNRESET is the
    // peer's reset and keeps the received bytes for draining; other errors are path failures.
    const bool reset = error == ECONNRESET;
    invalidate(*c, Status::transport_failure, error, reset,
               reset ? PtpTermination::peer_reset_receive : error == 0 ? PtpTermination::stream_fault : PtpTermination::receive_error);
    return Status::ok;
}
Status PtpTransport::cancel(TransportOperation op) noexcept {
    Connection* c{}; const auto status = ready(op.handle, c); if (status != Status::ok) return status;
    if (c->pending && same_operation(c->pending->token, op)) {
        if (c->pending->kind == PtpOperationKind::accept) complete(*c, Status::cancelled);
        else invalidate(*c, Status::cancelled);
        return Status::ok;
    }
    for (const auto& w : writes_) if (w && same_operation(w->token.operation, op)) { invalidate(*c, Status::cancelled); return Status::ok; }
    return Status::stale_operation;
}
Status PtpTransport::close(TransportHandle h) noexcept {
    // Explicit close is usable even after registry invalidation or allocator failure.
    for (auto& c : connections_) if (c && same_handle(c->key, h)) { invalidate(*c, Status::cancelled); c.reset(); return Status::ok; }
    return h.generation != registry_.generation() ? Status::stale_generation : Status::invalid_endpoint;
}
Status PtpTransport::advance_time(TransportTime now) noexcept {
    if (now < now_) return Status::invalid_argument;
    const auto status = synchronize(); if (status != Status::ok) return status;
    now_ = now;
    for (auto& c : connections_) if (c && c->pending) {
        const auto timeout = c->pending->kind == PtpOperationKind::connect ? options_.connect_timeout_ms : options_.accept_timeout_ms;
        if (now - c->pending->started >= timeout) {
            if (c->pending->kind == PtpOperationKind::accept) complete(*c, Status::timeout);
            else invalidate(*c, Status::timeout, 0, false, PtpTermination::connect_failed);
        }
    }
    for (auto& c : connections_) if (c && c->phase == PtpPhase::connected) {
        for (const auto& w : writes_) if (w && same_handle(w->token.operation.handle, c->key) && now - w->queued >= options_.write_timeout_ms) {
            invalidate(*c, Status::timeout, 0, false, PtpTermination::write_timeout); break;
        }
    }
    return Status::ok;
}
Status PtpTransport::view(TransportHandle h, PtpConnectionView& out) noexcept {
    Connection* c{}; const auto status = ready(h, c); if (status != Status::ok) return status;
    PtpConnectionView v{c->key, c->phase, c->resource, c->local, c->remote, c->peer, 0, c->received.size(), 0, {}, c->orderly_eof,
                        c->termination, c->termination_error};
    if (c->pending) v.pending = c->pending->token;
    for (const auto& w : writes_) if (w && same_handle(w->token.operation.handle, h)) { v.outbound_bytes += w->bytes.size() - w->token.offset; ++v.writes; }
    out = v; return Status::ok;
}
Status PtpTransport::drain_outcomes(std::vector<PtpOutcome>& out) noexcept {
    try { std::vector<PtpOutcome> copy(outcomes_.begin(), outcomes_.begin() + static_cast<std::ptrdiff_t>(outcome_count_));
        out = std::move(copy); outcome_count_ = 0; return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
} // namespace mhnet
