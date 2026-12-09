#pragma once
// I5 address policy for internet server profiles (INTERNET_MULTIPLAYER_INVESTIGATION.md §8, §9,
// §19). Platform-neutral: address classes and structural validation only. The LAN policy
// (lan_policy.hpp) is unchanged and still governs LAN profiles; this one governs relay profiles.
//
// Over the relay, peers are never addressed by IPv4: PRO addresses are opaque tokens and routing is
// by MAC (PeerIdentity::mac), so this policy has no peer allowlist. It constrains only the two
// endpoints this device itself uses: the server (PRO and relay share one resolved address) and the
// local source address both connections bind to.
#include "mhnet/lan_policy.hpp"

namespace mhnet {
// A server address a relay profile may connect to: a unicast IPv4 address that is either private
// (a self-hosted relay on the same network) or public (CGNAT 100.64/10 included). Refused:
// unspecified, loopback, link-local, multicast, broadcast and reserved addresses.
bool internet_server_address(const Ipv4Address& ip) noexcept;
// A local source address for an internet session: private or public (a cellular interface may hold
// either). Refused: the same classes as for the server.
bool internet_local_address(const Ipv4Address& ip) noexcept;

struct InternetPolicy {
    Ipv4Address local{};            // Exact local source; must be an active local interface.
    TransportEndpoint server{};     // The resolved server: PRO at server.port, relay on the same address.
};
// Structural validation: both addresses acceptable, server port nonzero, server distinct from local.
Status validate_internet_policy(const InternetPolicy& policy) noexcept;
} // namespace mhnet
