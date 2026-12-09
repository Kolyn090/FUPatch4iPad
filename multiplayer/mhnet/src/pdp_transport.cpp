#include "mhnet/pdp_transport.hpp"
#include "mhnet/identity.hpp"
#include <algorithm>
#include <limits>
#include <new>
#include <utility>

namespace mhnet {
namespace {
constexpr auto max_id = std::numeric_limits<std::uint64_t>::max();
const PeerEntry* by_mac(const PeerSnapshot& s, const MacAddress& mac) noexcept {
    for (const auto& p : s.peers) if (p.peer.mac == mac) return &p;
    return nullptr;
}
}
PdpTransport::PdpTransport(const PeerRegistry& r, SimulatedTransportIo& io, PdpOptions o) noexcept
    : registry_(r), io_(io), options_(o) {}
PdpTransport::~PdpTransport() { reset(); }
Status PdpTransport::options_status() const noexcept {
    const auto p = validate_transport_profile(options_.profile); if (p != Status::ok) return p;
    if (options_.endpoint_bytes == 0 || options_.endpoint_bytes > 32768 || options_.endpoint_records == 0 || options_.endpoint_records > 32 ||
        options_.aggregate_bytes == 0 || options_.aggregate_bytes > 65536 || options_.aggregate_records == 0 || options_.aggregate_records > 32 ||
        options_.owners == 0 || options_.owners > 16 || options_.completions == 0 || options_.completions > 64 || options_.write_timeout_ms == 0)
        return Status::invalid_argument;
    return Status::ok;
}
PdpTransport::Endpoint* PdpTransport::endpoint(TransportHandle h) noexcept {
    for (const auto& o : owners_) if (o && same_handle(o->key, h))
        for (auto& e : endpoints_) if (e && e->key.incarnation == o->endpoint) return &*e;
    return nullptr;
}
PdpStats PdpTransport::stats() const noexcept {
    PdpStats s{}; s.completions = outcome_count_;
    s.received_admitted = received_admitted_; s.received_consumed = received_consumed_; s.received_discarded = received_discarded_;
    for (const auto& e : endpoints_) if (e) ++s.endpoints;
    for (const auto& o : owners_) if (o) ++s.owners;
    for (const auto& w : sends_) if (w) { ++s.pending; s.owned_bytes += w->data.bytes.size(); }
    for (const auto& r : received_) if (r) { ++s.received; s.owned_bytes += r->data.bytes.size(); }
    return s;
}
bool PdpTransport::room_for(std::uint64_t id, std::size_t count, std::size_t bytes) const noexcept {
    std::size_t owned = 0, records = 0;
    for (const auto& w : sends_) if (w && w->data.operation.handle.incarnation == id) { ++records; owned += w->data.bytes.size(); }
    for (const auto& r : received_) if (r && r->endpoint == id) { ++records; owned += r->data.bytes.size(); }
    const auto all = stats();
    return count <= options_.endpoint_records - records && bytes <= options_.endpoint_bytes - owned &&
           count <= options_.aggregate_records - (all.pending + all.received) && bytes <= options_.aggregate_bytes - all.owned_bytes;
}
void PdpTransport::finish(std::size_t i, Status status, std::int32_t error) noexcept {
    if (!sends_[i]) return;
    const auto& d = sends_[i]->data;
    outcomes_[outcome_count_++] = {d.operation, status, error, d.destination};
    sends_[i].reset(); // Admission reserved this fixed terminal slot.
}
void PdpTransport::close_endpoint(std::size_t i, Status reason, std::int32_t error) noexcept {
    if (!endpoints_[i]) return;
    const auto old = *endpoints_[i]; endpoints_[i].reset();
    for (auto& o : owners_) if (o && o->endpoint == old.key.incarnation) o.reset();
    for (std::size_t n = 0; n < sends_.size(); ++n)
        if (sends_[n] && sends_[n]->data.operation.handle.incarnation == old.key.incarnation) finish(n, reason, error);
    for (auto& r : received_) if (r && r->endpoint == old.key.incarnation) { r.reset(); ++received_discarded_; }
    io_.close(old.resource);
}
void PdpTransport::reset(Status reason) noexcept { for (std::size_t i = 0; i < endpoints_.size(); ++i) close_endpoint(i, reason); }
Status PdpTransport::synchronize() noexcept {
    const auto valid = options_status(); if (valid != Status::ok) return valid;
    const auto generation = registry_.generation();
    for (std::size_t i = 0; i < endpoints_.size(); ++i)
        if (endpoints_[i] && (!registry_.membership_active() || endpoints_[i]->key.generation != generation)) close_endpoint(i, Status::stale_generation);
    if (!registry_.membership_active()) return Status::missing_membership;
    PeerSnapshot s; const auto status = transport_snapshot(registry_, generation, s); if (status != Status::ok) return status;
    for (std::size_t i = 0; i < sends_.size(); ++i) if (sends_[i]) {
        const auto* peer = by_mac(s, sends_[i]->data.destination);
        if (!peer || peer->peer.ipv4 != sends_[i]->data.remote.ipv4) finish(i, Status::retiring_identity);
    }
    for (auto& r : received_) if (r && !by_mac(s, r->data.source)) { r.reset(); ++received_discarded_; }
    return Status::ok;
}
Status PdpTransport::ready(TransportHandle h, Endpoint*& out) noexcept {
    const auto status = synchronize();
    if (h.generation != registry_.generation() || h.generation == 0) return Status::stale_generation;
    if (status != Status::ok) return status;
    out = endpoint(h); return out ? Status::ok : Status::invalid_endpoint;
}
Status PdpTransport::acquire(MembershipGeneration g, std::uint32_t port, TransportHandle& out) noexcept {
    if (!pdp_port(port)) return Status::invalid_endpoint;
    auto status = synchronize(); if (status != Status::ok) return status;
    PeerSnapshot s; status = transport_snapshot(registry_, g, s); if (status != Status::ok) return status;
    std::size_t owner_slot = owners_.size(), live = 0;
    for (std::size_t i = 0; i < owners_.size(); ++i) { if (owners_[i]) ++live; else if (owner_slot == owners_.size()) owner_slot = i; }
    if (live >= options_.owners) return Status::capacity_reached;
    if (next_id_ >= max_id - 1) return Status::generation_exhausted;
    Endpoint* existing = nullptr; std::size_t free = endpoints_.size();
    for (std::size_t i = 0; i < endpoints_.size(); ++i) {
        if (endpoints_[i] && endpoints_[i]->port == port) existing = &*endpoints_[i];
        if (!endpoints_[i]) free = i;
    }
    if (!existing) {
        if (free == endpoints_.size()) return Status::capacity_reached;
        detail::ResourceGuard resource(io_);
        status = io_.create(SimResourceKind::datagram, resource.id); if (status != Status::ok) return status;
        status = io_.bind(resource.id, {s.peers.front().peer.ipv4, static_cast<std::uint16_t>(port)});
        if (status != Status::ok) return status;
        endpoints_[free] = Endpoint{{g, ++next_id_}, static_cast<std::uint16_t>(port), resource.release()};
        existing = &*endpoints_[free];
    }
    const TransportHandle handle{g, ++next_id_};
    owners_[owner_slot] = Owner{handle, existing->key.incarnation}; out = handle; return Status::ok;
}
Status PdpTransport::release(TransportHandle h) noexcept {
    Endpoint* e{}; const auto status = ready(h, e); if (status != Status::ok) return status;
    const auto id = e->key.incarnation;
    for (auto& o : owners_) if (o && same_handle(o->key, h)) o.reset();
    for (const auto& o : owners_) if (o && o->endpoint == id) return Status::ok;
    for (std::size_t i = 0; i < endpoints_.size(); ++i) if (endpoints_[i] && endpoints_[i]->key.incarnation == id) close_endpoint(i, Status::cancelled);
    return Status::ok;
}
Status PdpTransport::send(TransportHandle h, const MacAddress& mac, std::uint32_t port,
                          TransportInput input, std::vector<TransportOperation>& out, const PdpFrozenRoute* frozen) noexcept {
    if (!pdp_port(port)) return Status::invalid_endpoint;
    if (input.size > 8192) return Status::too_large;
    if (input.size != 0 && !input.data) return Status::invalid_argument;
    Endpoint* e{}; auto status = ready(h, e); if (status != Status::ok) return status;
    try {
        PeerSnapshot s; status = transport_snapshot(registry_, h.generation, s); if (status != Status::ok) return status;
        std::array<const PeerEntry*, 3> targets{}; std::size_t count = 0;
        const auto* single = by_mac(s, mac); const bool local = single && single->local;
        if (mac == MacAddress{255, 255, 255, 255, 255, 255}) {
            for (const auto& p : s.peers) if (!p.local) targets[count++] = &p;
        } else {
            if (!single) { PeerEntry ignored; return registry_.lookup_active(h.generation, mac, ignored); }
            targets[count++] = single;
        }
        if (frozen) {
            if (frozen->generation != h.generation || frozen->revision != s.routing_revision ||
                frozen->resource != e->resource || frozen->count == 0 || frozen->count > targets.size() || local)
                return Status::retiring_identity;
            count = frozen->count;
            for (std::size_t i = 0; i < count; ++i) {
                targets[i] = by_mac(s, frozen->peers[i]);
                if (!targets[i] || targets[i]->local || targets[i]->peer.ipv4 != frozen->ipv4[i]) return Status::retiring_identity;
                if (mac != kBroadcastMac && (count != 1 || frozen->peers[i] != mac)) return Status::invalid_endpoint;
                // Relay (MAC identity): members behind one NAT may share PRO's address token.
                for (std::size_t j = 0; j < i; ++j)
                    if (frozen->peers[i] == frozen->peers[j] || (!options_.profile.relay && frozen->ipv4[i] == frozen->ipv4[j])) return Status::identity_conflict;
            }
        }
        Endpoint* destination = e;
        if (local) {
            destination = nullptr;
            for (auto& candidate : endpoints_) if (candidate && candidate->port == port) destination = &*candidate;
            if (!destination) return Status::invalid_endpoint;
        }
        if (!room_for(destination->key.incarnation, count, input.size * count) ||
            outcome_count_ + stats().pending + count > options_.completions) return Status::capacity_reached;
        if (count > max_id - next_operation_ || (local && next_receive_ == max_id)) return Status::generation_exhausted;
        std::array<std::optional<Send>, 3> staged{};
        std::vector<TransportOperation> tokens; tokens.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            PdpPendingSend d{{e->key, next_operation_ + i + 1}, e->resource, targets[i]->peer.mac,
                             {targets[i]->peer.ipv4, static_cast<std::uint16_t>(port)}, e->port, {}};
            if (input.size != 0) d.bytes.assign(input.data, input.data + input.size);
            tokens.push_back(d.operation); staged[i] = Send{std::move(d), now_};
        }
        if (local) {
            for (auto& r : received_) if (!r) {
                r = Received{destination->key.incarnation, {h.generation, mac, e->port, static_cast<std::uint16_t>(port), std::move(staged[0]->data.bytes), input.size == 0}, ++next_receive_}; ++received_admitted_; break;
            }
            outcomes_[outcome_count_++] = {tokens[0], Status::ok, 0, mac};
        } else {
            std::size_t i = 0;
            for (auto& w : sends_) if (!w && i < count) w = std::move(staged[i++]);
        }
        next_operation_ += count; out = std::move(tokens); return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status PdpTransport::pending_send(TransportOperation op, PdpPendingSend& out) noexcept {
    const auto status = synchronize(); if (op.handle.generation != registry_.generation()) return Status::stale_generation;
    if (status != Status::ok) return status;
    for (const auto& s : sends_) if (s && same_operation(s->data.operation, op)) {
        try { auto copy = s->data; out = std::move(copy); return Status::ok; }
        catch (const std::bad_alloc&) { return Status::resource_exhausted; }
    }
    return Status::stale_operation;
}
Status PdpTransport::report_send(TransportOperation op, TransportWriteResult result) noexcept {
    const auto status = synchronize(); if (op.handle.generation != registry_.generation()) return Status::stale_generation;
    if (status != Status::ok) return status;
    for (std::size_t i = 0; i < sends_.size(); ++i) if (sends_[i] && same_operation(sends_[i]->data.operation, op)) {
        if (result.disposition == TransportWriteDisposition::failure) {
            if (result.bytes != 0) return Status::invalid_argument;
            finish(i, Status::transport_failure, result.error); return Status::ok;
        }
        if (result.disposition == TransportWriteDisposition::would_block && result.bytes == 0 && result.error == 0) return Status::would_block;
        if (result.disposition != TransportWriteDisposition::progress || result.error != 0 || result.bytes != sends_[i]->data.bytes.size()) return Status::invalid_argument;
        finish(i, Status::ok); return Status::ok;
    }
    return Status::stale_operation;
}
Status PdpTransport::incoming(TransportHandle h, TransportEndpoint source, std::uint32_t port, TransportInput input, bool truncated) noexcept {
    if (options_.profile.relay) return Status::unsupported_profile;
    if (truncated) return Status::truncated;
    if (input.size > 8192) return Status::too_large;
    if (input.size != 0 && !input.data) return Status::invalid_argument;
    if (!pdp_port(source.port) || !pdp_port(port)) return Status::invalid_endpoint;
    Endpoint* e{}; auto status = ready(h, e); if (status != Status::ok) return status;
    if (e->port != port) return Status::invalid_endpoint;
    PeerSnapshot s; status = transport_snapshot(registry_, h.generation, s); if (status != Status::ok) return status;
    PeerEntry peer; status = resolve_transport_ipv4(s, source.ipv4, peer); if (status != Status::ok) return status;
    return admit(h, *e, peer, source.port, port, input);
}
Status PdpTransport::incoming_from(TransportHandle h, const MacAddress& source, std::uint16_t source_port, std::uint32_t port, TransportInput input) noexcept {
    if (!options_.profile.relay) return Status::unsupported_profile;
    if (input.size > 8192) return Status::too_large;   // MHNet's datagram ceiling; the relay io discards larger frames.
    if (input.size != 0 && !input.data) return Status::invalid_argument;
    if (!pdp_port(source_port) || !pdp_port(port)) return Status::invalid_endpoint;
    Endpoint* e{}; auto status = ready(h, e); if (status != Status::ok) return status;
    if (e->port != port) return Status::invalid_endpoint;
    PeerSnapshot s; status = transport_snapshot(registry_, h.generation, s); if (status != Status::ok) return status;
    const auto* found = by_mac(s, source);
    if (!found) return Status::not_found;
    return admit(h, *e, *found, source_port, port, input);
}
Status PdpTransport::admit(TransportHandle h, Endpoint& e, const PeerEntry& peer, std::uint16_t source_port, std::uint32_t port, TransportInput input) noexcept {
    if (peer.local) return Status::local_identity; // Self path is explicit local send, not forged external input.
    if (!room_for(e.key.incarnation, 1, input.size)) return Status::capacity_reached;
    if (next_receive_ == max_id) return Status::generation_exhausted;
    try {
        PdpDatagram d{h.generation, peer.peer.mac, source_port, static_cast<std::uint16_t>(port), {}, input.size == 0};
        if (input.size != 0) d.bytes.assign(input.data, input.data + input.size);
        for (auto& r : received_) if (!r) { r = Received{e.key.incarnation, std::move(d), ++next_receive_}; ++received_admitted_; break; }
        return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status PdpTransport::cancel(TransportOperation op) noexcept {
    const auto status = synchronize(); if (op.handle.generation != registry_.generation()) return Status::stale_generation;
    if (status != Status::ok) return status;
    for (std::size_t i = 0; i < sends_.size(); ++i) if (sends_[i] && same_operation(sends_[i]->data.operation, op)) {
        finish(i, Status::cancelled); return Status::ok;
    }
    return Status::stale_operation;
}
Status PdpTransport::transport_failed(TransportHandle h, std::int32_t error) noexcept {
    Endpoint* e{}; const auto status = ready(h, e); if (status != Status::ok) return status;
    for (std::size_t i = 0; i < endpoints_.size(); ++i) if (endpoints_[i] && endpoints_[i]->key.incarnation == e->key.incarnation) {
        close_endpoint(i, Status::transport_failure, error); break;
    }
    return Status::ok;
}
PdpReceiveResult PdpTransport::receive(TransportHandle h, std::size_t capacity, PdpDatagram& out, bool empty) noexcept {
    Endpoint* e{}; const auto status = ready(h, e); if (status != Status::ok) return {status, 0};
    std::optional<Received>* front = nullptr;
    for (auto& r : received_) if (r && r->endpoint == e->key.incarnation && (!front || r->order < (*front)->order)) front = &r;
    if (!front) return {Status::would_block, 0};
    const auto size = (*front)->data.bytes.size();
    if (size == 0 && !empty) return {Status::empty_datagram, 0};
    if (capacity < size) return {Status::too_small, size};
    out = std::move((*front)->data); front->reset(); ++received_consumed_; return {Status::ok, size};
}
Status PdpTransport::advance_time(TransportTime now) noexcept {
    if (now < now_) return Status::invalid_argument;
    const auto status = synchronize(); if (status != Status::ok) return status;
    now_ = now;
    for (std::size_t i = 0; i < sends_.size(); ++i)
        if (sends_[i] && now - sends_[i]->queued >= options_.write_timeout_ms) finish(i, Status::timeout);
    return Status::ok;
}
Status PdpTransport::drain_outcomes(std::vector<TransportOutcome>& out) noexcept {
    try { std::vector<TransportOutcome> copy(outcomes_.begin(), outcomes_.begin() + static_cast<std::ptrdiff_t>(outcome_count_));
        out = std::move(copy); outcome_count_ = 0; return Status::ok;
    } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
} // namespace mhnet
