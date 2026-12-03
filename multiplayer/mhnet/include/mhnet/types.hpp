#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mhnet {

using MacAddress = std::array<std::uint8_t, 6>;
using NativePeerAlias = std::array<std::uint8_t, 16>;
using GroupName = std::array<std::uint8_t, 8>;
using ProductIdentifier = std::array<std::uint8_t, 9>;
using Ipv4Address = std::array<std::uint8_t, 4>;
using MembershipGeneration = std::uint64_t;

// Internal symbolic outcomes, not native game or PSP numeric error mappings.
enum class Status : std::uint8_t {
    ok,
    invalid_argument,
    invalid_length,
    invalid_mac,
    invalid_alias,
    unsupported_product,
    invalid_room,
    invalid_endpoint,
    invalid_nickname,
    invalid_state,
    stale_generation,
    local_identity,
    identity_conflict,
    mac_collision,
    endpoint_conflict,
    capacity_reached,
    not_found,
    retiring_identity,
    generation_exhausted,
    resource_exhausted,
    // Appended codec outcomes; existing foundation values retain their ordinals.
    malformed_record,
    unsupported_schema,
    missing_membership,
    truncated,
    too_large,
    // Appended offline PRO control outcomes; no PSP/native numeric mapping.
    unsupported_opcode,
    stale_operation,
    timeout,
    transport_failure,
    cancelled,
    would_block,
    // Appended simulated transport outcomes, not platform numeric statuses.
    pending,
    too_small,
    refused,
    disconnected,
    unsupported_profile,
    empty_datagram,
};

inline constexpr ProductIdentifier kInitialProduct{'U', 'L', 'U', 'S', '1', '0', '3', '9', '1'};
inline constexpr std::size_t kMaxPeers = 4; // Includes the reserved local identity.
inline constexpr std::size_t kMaxRetiringPeers = 3;
inline constexpr std::size_t kMaxNicknameBytes = 127;

enum class RoomFamily : std::uint8_t { q, a };

struct RoomSelection {
    ProductIdentifier product{};
    RoomFamily family{RoomFamily::q};
    std::uint32_t index{}; // Validate before narrowing to a two-digit suffix.
};

struct PeerConfig {
    MacAddress mac{};
    Ipv4Address ipv4{}; // Peer address only; socket ports belong to future transports.
    std::string nickname{};
};

enum class PeerMembership : std::uint8_t { reserved, active, retiring };

struct PeerEntry {
    PeerConfig peer{};
    NativePeerAlias alias{};
    MembershipGeneration generation{};
    PeerMembership membership{PeerMembership::reserved};
    bool local{};
};

struct PeerSnapshot {
    MembershipGeneration generation{};
    bool membership_active{};
    std::vector<PeerEntry> peers{}; // Local first; remaining order is not a game index.
    std::vector<PeerEntry> retiring{};
    std::uint64_t routing_revision{}; // Monotonic across every registry identity mutation.
};

} // namespace mhnet
