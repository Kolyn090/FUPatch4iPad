#pragma once

#include "mhnet/types.hpp"

#include <memory>

namespace mhnet {

// Single-owner synchronous state; no sockets, callbacks, locks or worker threads.
class PeerRegistry {
public:
    static Status create(const PeerConfig& local, std::unique_ptr<PeerRegistry>& out);
    PeerRegistry(const PeerRegistry&) = delete;
    PeerRegistry& operator=(const PeerRegistry&) = delete;

    MembershipGeneration generation() const noexcept { return generation_; }
    std::uint64_t routing_revision() const noexcept { return routing_revision_; }
    bool membership_active() const noexcept { return membership_active_; }

    Status begin_membership(MembershipGeneration& out) noexcept;
    Status leave(MembershipGeneration expected) noexcept;
    Status reset(MembershipGeneration expected) noexcept;
    Status connect(MembershipGeneration expected, const PeerConfig& peer);
    Status remove(MembershipGeneration expected, const MacAddress& mac) noexcept;
    // Caller confirms all uses of this retiring identity are finished. No I/O occurs.
    Status release_retiring(MembershipGeneration expected, const MacAddress& mac) noexcept;

    Status lookup_active(MembershipGeneration expected, const MacAddress& mac, PeerEntry& out) const;
    Status lookup_reference(MembershipGeneration expected, const MacAddress& mac, PeerEntry& out) const;
    Status alias_for_unicast(MembershipGeneration expected, const MacAddress& mac,
                             NativePeerAlias& out) const;
    Status mac_for_unicast(MembershipGeneration expected, const NativePeerAlias& alias,
                           MacAddress& out) const;
    Status snapshot(PeerSnapshot& out) const;
    // Bounded diagnostic identity-only copy; no nickname allocation or registry mutation.
    bool copy_active_identities(MembershipGeneration, std::array<MacAddress, kMaxPeers>&,
                                std::array<Ipv4Address, kMaxPeers>&, std::size_t&) const noexcept;

private:
    explicit PeerRegistry(PeerEntry local);
    Status check_membership(MembershipGeneration expected) const noexcept;
    Status invalidate(MembershipGeneration expected) noexcept;
    const PeerEntry* find_active(const MacAddress& mac) const noexcept;

    const PeerEntry local_; // Identity/configuration never changes within an instance.
    MembershipGeneration generation_{};
    std::uint64_t routing_revision_{};
    bool membership_active_{};
    std::vector<PeerEntry> active_{}; // Remote entries only, maximum three.
    std::vector<PeerEntry> retiring_{};
};

} // namespace mhnet
