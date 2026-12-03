#pragma once
#include "mhnet/types.hpp"

namespace mhnet {
// Optional owner-thread snapshot. No strings, allocations, retained byte views or socket I/O.
struct LobbyReceiveEvidence {
    static constexpr std::size_t capacity = 8192;
    bool valid{}, experimental_hall{};
    MembershipGeneration generation{};
    MacAddress source{};
    std::uint16_t source_port{}, destination_port{};
    // Active registry identities, local first. IPv4 values are REGISTRY MAPPINGS, not sockaddr captures.
    std::size_t peers{}, original_size{}, translated_size{};
    std::array<MacAddress, kMaxPeers> macs{};
    std::array<Ipv4Address, kMaxPeers> ipv4{};
    std::array<std::uint8_t, capacity> original{}, translated{};
};
}
