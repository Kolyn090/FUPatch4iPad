#pragma once
// Stage 4C.2.0 explicit, opt-in LAN policy. Platform-neutral: parsing, address classes and
// allowlists only. Interface enumeration lives in the POSIX owner (control_socket.hpp).
// Without a LanPolicy, MHNet keeps its loopback-only behaviour unchanged.
#include "mhnet/transport_types.hpp"
#include <array>
#include <string_view>

namespace mhnet {
enum class Ipv4Class : std::uint8_t {
    unspecified,   // 0.0.0.0/8
    loopback,      // 127.0.0.0/8
    private_net,   // 10/8, 172.16/12, 192.168/16
    link_local,    // 169.254/16
    multicast,     // 224/4
    broadcast,     // 255.255.255.255
    reserved,      // 240/4 (except broadcast)
    public_net,    // everything else, including CGNAT 100.64/10
};
// Strict dotted quad: exactly four decimal octets 0..255, 1..3 digits each, no leading zeros
// (except "0"), no signs, spaces, hex or shorthand forms. No DNS, ever.
Status parse_ipv4(std::string_view text, Ipv4Address& out) noexcept;
Ipv4Class classify_ipv4(const Ipv4Address& ip) noexcept;
// Endpoint usable in LAN mode: private or link-local, excluding x.x.x.0 and x.x.x.255 (network /
// broadcast of a /24) and the reserved link-local blocks 169.254.0.0/24 and 169.254.255.0/24.
bool lan_unicast_address(const Ipv4Address& ip) noexcept;

inline constexpr std::size_t kMaxLanPeers = 8;
struct LanPolicy {
    Ipv4Address local{};            // Exact local source; must be an active local interface.
    TransportEndpoint server{};     // The only permitted PRO server endpoint.
    std::array<Ipv4Address, kMaxLanPeers> peers{}; // Explicit remote peer allowlist.
    std::size_t peer_count{};
};
// Structural validation: every address LAN-unicast, server port nonzero, 0..8 unique peers
// (0 = peers discovered from PRO membership), no peer equal to the local address, server
// distinct from local.
Status validate_lan_policy(const LanPolicy& policy) noexcept;
// The same for a configuration whose local address may still be automatic (0.0.0.0).
Status validate_lan_template(const LanPolicy& policy) noexcept;
// Peer admission in LAN mode: LAN-unicast, not the local address, and listed when an explicit
// allowlist is configured. Loopback is never admitted.
bool lan_peer_allowed(const LanPolicy& policy, const Ipv4Address& ip) noexcept;
} // namespace mhnet
