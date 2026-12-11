#include "mhnet/registry.hpp"

#include "mhnet/identity.hpp"

#include <algorithm>
#include <limits>
#include <new>
#include <utility>

namespace mhnet {
namespace {
Status validate_peer(const PeerConfig& peer, NativePeerAlias& alias, bool check_ipv4 = true, bool remote = false) noexcept {
    const auto status = encode_unicast(peer.mac, alias);
    if (status != Status::ok) return status;
    // Syntactic IPv4 unicast range only; no subnet, routing or reachability claim. A MAC-identity
    // (relay) peer's address is an opaque PRO token and is not an address at all.
    if (check_ipv4 && (peer.ipv4[0] == 0 || peer.ipv4[0] >= 224)) return Status::invalid_endpoint;
    if (remote) return peer.nickname.size() <= 128 ? Status::ok : Status::invalid_nickname;
    if (peer.nickname.empty() || peer.nickname.size() > kMaxNicknameBytes) {
        return Status::invalid_nickname;
    }
    for (const char ch : peer.nickname) {
        const auto byte = static_cast<unsigned char>(ch);
        if (byte < 0x20 || byte > 0x7e) return Status::invalid_nickname;
    }
    return Status::ok;
}

bool same_config(const PeerConfig& lhs, const PeerConfig& rhs) noexcept {
    return lhs.mac == rhs.mac && lhs.ipv4 == rhs.ipv4;
}

Status copy_entry(const PeerEntry& entry, MembershipGeneration generation,
                  PeerMembership membership, PeerEntry& out) {
    try {
        auto result = entry;
        result.generation = generation;
        result.membership = membership;
        out = std::move(result);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::resource_exhausted;
    }
}
} // namespace

PeerRegistry::PeerRegistry(PeerEntry local, PeerIdentity identity) : local_(std::move(local)), identity_(identity) {
    active_.reserve(kMaxPeers - 1);
    retiring_.reserve(kMaxRetiringPeers);
}

Status PeerRegistry::create(const PeerConfig& local, std::unique_ptr<PeerRegistry>& out, PeerIdentity identity) {
    NativePeerAlias alias{};
    const auto status = validate_peer(local, alias);
    if (status != Status::ok) return status;
    try {
        auto result = std::unique_ptr<PeerRegistry>(
            new PeerRegistry(PeerEntry{local, alias, 0, PeerMembership::reserved, true}, identity));
        out = std::move(result);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::resource_exhausted;
    }
}

Status PeerRegistry::begin_membership(MembershipGeneration& out) noexcept {
    if (membership_active_) return Status::invalid_state;
    if (generation_ == std::numeric_limits<MembershipGeneration>::max() ||
        routing_revision_ == std::numeric_limits<std::uint64_t>::max()) {
        return Status::generation_exhausted;
    }
    ++generation_; ++routing_revision_;
    membership_active_ = true;
    out = generation_;
    return Status::ok;
}

Status PeerRegistry::check_membership(MembershipGeneration expected) const noexcept {
    if (expected != generation_) return Status::stale_generation;
    return membership_active_ ? Status::ok : Status::invalid_state;
}

Status PeerRegistry::invalidate(MembershipGeneration expected) noexcept {
    if (expected != generation_) return Status::stale_generation;
    if (generation_ == std::numeric_limits<MembershipGeneration>::max() ||
        routing_revision_ == std::numeric_limits<std::uint64_t>::max()) {
        return Status::generation_exhausted;
    }
    ++generation_; ++routing_revision_;
    membership_active_ = false;
    active_.clear();
    retiring_.clear();
    return Status::ok;
}

Status PeerRegistry::leave(MembershipGeneration expected) noexcept {
    const auto status = check_membership(expected);
    return status == Status::ok ? invalidate(expected) : status;
}

Status PeerRegistry::reset(MembershipGeneration expected) noexcept {
    return invalidate(expected);
}

Status PeerRegistry::check_candidate(MembershipGeneration expected, const PeerConfig& peer) const {
    auto status = check_membership(expected);
    if (status != Status::ok) return status;
    NativePeerAlias alias{};
    const bool by_ipv4 = identity_ == PeerIdentity::ipv4;
    status = validate_peer(peer, alias, by_ipv4, true);
    if (status != Status::ok) return status;
    if (peer.mac == local_.peer.mac) return Status::local_identity;

    for (const auto& entry : active_) {
        if (entry.peer.mac == peer.mac) {
            return same_config(entry.peer, peer) ? Status::ok : Status::identity_conflict;
        }
    }
    for (const auto& entry : retiring_) {
        if (entry.peer.mac == peer.mac) return Status::retiring_identity;
    }
    const auto collision = [&peer, by_ipv4](const PeerEntry& entry) {
        if (same_last_five(entry.peer.mac, peer.mac)) return Status::mac_collision;
        if (by_ipv4 && entry.peer.ipv4 == peer.ipv4) return Status::endpoint_conflict;
        return Status::ok;
    };
    status = collision(local_);
    if (status != Status::ok) return status;
    for (const auto* entries : {&active_, &retiring_}) {
        for (const auto& entry : *entries) {
            status = collision(entry);
            if (status != Status::ok) return status;
        }
    }
    return Status::ok;
}
Status PeerRegistry::connect(MembershipGeneration expected, const PeerConfig& peer) {
    auto status = check_candidate(expected, peer); if (status != Status::ok) return status;
    for (auto& entry : active_) if (entry.peer.mac == peer.mac) {
        try { entry.peer.nickname = peer.nickname; }
        catch (const std::bad_alloc&) { return Status::resource_exhausted; }
        return Status::ok; // Metadata never changes routing identity.
    }
    NativePeerAlias alias{}; status = encode_unicast(peer.mac, alias); if (status != Status::ok) return status;
    if (routing_revision_ == std::numeric_limits<std::uint64_t>::max()) return Status::generation_exhausted;
    if (active_.size() >= kMaxPeers - 1) return Status::capacity_reached;
    try {
        PeerEntry result{peer, alias, generation_, PeerMembership::active, false};
        active_.push_back(std::move(result)); ++routing_revision_;
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::resource_exhausted;
    }
}

Status PeerRegistry::remove(MembershipGeneration expected, const MacAddress& mac) noexcept {
    const auto status = check_membership(expected);
    if (status != Status::ok) return status;
    if (!is_valid_unicast(mac)) return Status::invalid_mac;
    if (mac == local_.peer.mac) return Status::local_identity;
    const auto it = std::find_if(active_.begin(), active_.end(),
                                 [&mac](const PeerEntry& entry) { return entry.peer.mac == mac; });
    if (it == active_.end()) return Status::not_found;
    if (retiring_.size() >= kMaxRetiringPeers) return Status::capacity_reached;
    if (routing_revision_ == std::numeric_limits<std::uint64_t>::max()) return Status::generation_exhausted;
    // Both vectors reserve their full limits at creation; moves do not allocate.
    retiring_.push_back(std::move(*it));
    retiring_.back().membership = PeerMembership::retiring;
    active_.erase(it); ++routing_revision_;
    return Status::ok;
}

Status PeerRegistry::release_retiring(MembershipGeneration expected, const MacAddress& mac) noexcept {
    const auto status = check_membership(expected);
    if (status != Status::ok) return status;
    if (!is_valid_unicast(mac)) return Status::invalid_mac;
    if (mac == local_.peer.mac) return Status::local_identity;
    const auto it = std::find_if(retiring_.begin(), retiring_.end(),
                                 [&mac](const PeerEntry& entry) { return entry.peer.mac == mac; });
    if (it == retiring_.end()) return Status::not_found;
    if (routing_revision_ == std::numeric_limits<std::uint64_t>::max()) return Status::generation_exhausted;
    retiring_.erase(it); ++routing_revision_;
    return Status::ok;
}

const PeerEntry* PeerRegistry::find_active(const MacAddress& mac) const noexcept {
    if (local_.peer.mac == mac) return &local_;
    const auto it = std::find_if(active_.begin(), active_.end(),
                                 [&mac](const PeerEntry& entry) { return entry.peer.mac == mac; });
    return it == active_.end() ? nullptr : &*it;
}

Status PeerRegistry::lookup_active(MembershipGeneration expected, const MacAddress& mac,
                                  PeerEntry& out) const {
    const auto status = check_membership(expected);
    if (status != Status::ok) return status;
    if (!is_valid_unicast(mac)) return Status::invalid_mac;
    const auto* entry = find_active(mac);
    return entry == nullptr ? Status::not_found : copy_entry(*entry, generation_, PeerMembership::active, out);
}

Status PeerRegistry::lookup_reference(MembershipGeneration expected, const MacAddress& mac,
                                     PeerEntry& out) const {
    const auto status = lookup_active(expected, mac, out);
    if (status != Status::not_found) return status;
    const auto it = std::find_if(retiring_.begin(), retiring_.end(),
                                 [&mac](const PeerEntry& entry) { return entry.peer.mac == mac; });
    return it == retiring_.end() ? Status::not_found :
        copy_entry(*it, generation_, PeerMembership::retiring, out);
}

Status PeerRegistry::alias_for_unicast(MembershipGeneration expected, const MacAddress& mac,
                                      NativePeerAlias& out) const {
    const auto status = check_membership(expected);
    if (status != Status::ok) return status;
    if (!is_valid_unicast(mac)) return Status::invalid_mac;
    const auto* entry = find_active(mac);
    if (entry == nullptr) return Status::not_found;
    out = entry->alias;
    return Status::ok;
}

Status PeerRegistry::mac_for_unicast(MembershipGeneration expected, const NativePeerAlias& alias,
                                    MacAddress& out) const {
    auto status = check_membership(expected);
    if (status != Status::ok) return status;
    MacAddress mac{};
    status = decode_unicast(alias, mac);
    if (status != Status::ok) return status;
    if (find_active(mac) == nullptr) return Status::not_found;
    out = mac;
    return Status::ok;
}

Status PeerRegistry::snapshot(PeerSnapshot& out) const {
    try {
        PeerSnapshot result{};
        result.generation = generation_; result.routing_revision = routing_revision_;
        result.membership_active = membership_active_;
        auto local = local_;
        local.generation = generation_;
        local.membership = membership_active_ ? PeerMembership::active : PeerMembership::reserved;
        result.peers.reserve(kMaxPeers);
        result.peers.push_back(std::move(local));
        result.peers.insert(result.peers.end(), active_.begin(), active_.end());
        result.retiring = retiring_;
        out = std::move(result);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::resource_exhausted;
    }
}
bool PeerRegistry::copy_active_identities(MembershipGeneration g, std::array<MacAddress, kMaxPeers>& macs,
                                          std::array<Ipv4Address, kMaxPeers>& ips, std::size_t& count) const noexcept {
    if (check_membership(g) != Status::ok) return false;
    count = 1; macs[0] = local_.peer.mac; ips[0] = local_.peer.ipv4;
    for (const auto& e : active_) { macs[count] = e.peer.mac; ips[count] = e.peer.ipv4; ++count; }
    return true;
}

} // namespace mhnet
