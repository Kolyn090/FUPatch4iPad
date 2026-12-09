#pragma once
// I5 host-name resolution for server profiles (INTERNET_MULTIPLAYER_INVESTIGATION.md §6, §19).
//
// getaddrinfo blocks for as long as the network takes, so it never runs on the game's main thread
// and never on the owner thread either: a lookup runs on its own worker and the owner polls it
// once per step. The owner resolves the profile's host once per session, before any socket, and
// uses exactly the first IPv4 address returned; it never tries another address, server or
// transport. IPv6 results are not requested (deferred; §19.6).
#include "mhnet/types.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace mhnet {
enum class ResolveState : std::uint8_t { pending, resolved, failed };
struct ResolveResult {
    ResolveState state{ResolveState::pending};
    // resolved: ok. failed: not_found (no such name, or no IPv4 address), transport_failure
    // (temporary or other resolver failure), invalid_argument (unknown or already consumed ticket).
    Status status{Status::pending};
    int error{};                     // The resolver's own code (EAI_*), 0 if none. Diagnostic only.
    Ipv4Address address{};           // resolved: the first IPv4 address in resolver order.
    std::size_t ipv4_count{};        // resolved: IPv4 addresses returned (diagnostic only).
};
inline constexpr std::size_t kMaxResolverLookups = 4;   // Running lookups, abandoned ones included.
inline constexpr std::size_t kMaxResolverHost = 253;

// Thread-safe. No call blocks. Results never outlive their ticket.
class HostResolver {
public:
    virtual ~HostResolver() = default;
    // Starts a lookup of a host name. Returns a nonzero ticket, or 0 when no lookup can start
    // (empty or oversize name, kMaxResolverLookups already running, or no worker available).
    virtual std::uint64_t start(std::string_view host) noexcept = 0;
    // pending until the lookup ends. A terminal result is returned once; the ticket is then
    // forgotten, and polling it again reports failed / invalid_argument.
    virtual ResolveResult poll(std::uint64_t ticket) noexcept = 0;
    // Forgets the ticket. A running lookup cannot be interrupted: it finishes on its worker and its
    // result is discarded. Unknown tickets are ignored.
    virtual void cancel(std::uint64_t ticket) noexcept = 0;
};
// getaddrinfo (AF_INET, SOCK_STREAM) on a detached worker per lookup. The shared state is owned
// jointly by the resolver and its workers, so a worker never touches freed memory.
HostResolver& posix_host_resolver() noexcept;
} // namespace mhnet
