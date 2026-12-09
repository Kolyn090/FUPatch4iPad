#include "mhnet/transport_types.hpp"
#include <new>
#include <utility>
namespace mhnet {
bool same_handle(TransportHandle a, TransportHandle b) noexcept {
    return a.generation == b.generation && a.incarnation == b.incarnation;
}
bool same_operation(TransportOperation a, TransportOperation b) noexcept {
    return same_handle(a.handle, b.handle) && a.id == b.id;
}
Status validate_transport_profile(const TransportProfile& p) noexcept {
    if (p.enet || p.upnp || p.nat_traversal) return Status::unsupported_profile;
    if (p.relay) return !p.direct_ipv4 && p.local_offset == p.remote_offset && p.local_offset <= 0xFFFF ? Status::ok : Status::unsupported_profile;
    return !p.direct_ipv4 || p.local_offset != 0 || p.remote_offset != 0 ? Status::unsupported_profile : Status::ok;
}
Status transport_snapshot(const PeerRegistry& registry, MembershipGeneration generation, PeerSnapshot& out) noexcept {
    if (generation == 0 || generation != registry.generation()) return Status::stale_generation;
    if (!registry.membership_active()) return Status::missing_membership;
    try { return registry.snapshot(out); } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status resolve_transport_ipv4(const PeerSnapshot& peers, const Ipv4Address& ip, PeerEntry& out) noexcept {
    const PeerEntry* found = nullptr;
    for (const auto& p : peers.peers) if (p.peer.ipv4 == ip) {
        if (found != nullptr) return Status::endpoint_conflict;
        found = &p;
    }
    if (found == nullptr) return Status::not_found;
    try { PeerEntry copy = *found; out = std::move(copy); return Status::ok; }
    catch (const std::bad_alloc&) { return Status::resource_exhausted; }
}
Status reliable_port(std::uint32_t index, std::uint16_t& out) noexcept {
    if (index >= kMaxPeers) return Status::invalid_endpoint;
    out = static_cast<std::uint16_t>(20000U + index); return Status::ok;
}
bool pdp_port(std::uint32_t port) noexcept { return port == 10000 || port == 20001; }
} // namespace mhnet
