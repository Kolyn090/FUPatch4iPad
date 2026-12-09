#pragma once
#include "mhnet/registry.hpp"
#include <optional>

namespace mhnet {
using TransportBytes = std::vector<std::uint8_t>;
using TransportTime = std::uint64_t;
using SimResource = std::uint64_t; // Backend-owned opaque ID; zero is invalid, never an OS descriptor.
struct TransportInput { const std::uint8_t* data{}; std::size_t size{}; };
struct TransportProfile {
    bool direct_ipv4{true}, relay{}, enet{}, upnp{}, nat_traversal{};
    std::uint32_t local_offset{}, remote_offset{};
};
struct TransportEndpoint { Ipv4Address ipv4{}; std::uint16_t port{}; };
struct TransportHandle { MembershipGeneration generation{}; std::uint64_t incarnation{}; };
struct TransportOperation { TransportHandle handle{}; std::uint64_t id{}; };
struct TransportWriteToken { TransportOperation operation{}; std::size_t offset{}; };
enum class SimResourceKind : std::uint8_t { datagram, stream };
enum class TransportWriteDisposition : std::uint8_t { progress, would_block, failure };
struct TransportWriteResult {
    TransportWriteDisposition disposition{TransportWriteDisposition::progress};
    std::size_t bytes{};
    std::int32_t error{};
};
struct TransportOutcome { TransportOperation operation{}; Status status{Status::ok}; std::int32_t error{}; MacAddress peer{}; };

// Synchronous non-reentrant request seam. Calls never wait; results are simulated.
// create/accept transfer a unique live ID only on OK. bind/listen/request failures
// retain ownership. close cannot fail and releases exactly one live ID.
class SimulatedTransportIo {
public:
    virtual ~SimulatedTransportIo() = default;
    virtual Status create(SimResourceKind kind, SimResource& out) noexcept = 0;
    virtual Status bind(SimResource resource, TransportEndpoint local) noexcept = 0;
    virtual Status listen(SimResource resource) noexcept = 0;
    virtual Status request_connect(SimResource resource, TransportEndpoint remote) noexcept = 0;
    // I4: the connect with the peer's MAC identity, which a relay backend addresses (the IPv4 field
    // is then PRO's opaque token, never a transport address). Direct backends use only `remote`.
    virtual Status request_connect_peer(SimResource resource, TransportEndpoint remote, const MacAddress&) noexcept {
        return request_connect(resource, remote);
    }
    virtual Status request_accept(SimResource listener) noexcept = 0;
    virtual Status accept(SimResource listener, SimResource& out) noexcept = 0;
    virtual void close(SimResource resource) noexcept = 0;
};
bool same_handle(TransportHandle a, TransportHandle b) noexcept;
bool same_operation(TransportOperation a, TransportOperation b) noexcept;
// Direct IPv4 with offset 0 (LAN), or (I4) the TCP relay: relay only, the same offset on both sides.
Status validate_transport_profile(const TransportProfile& profile) noexcept;
Status transport_snapshot(const PeerRegistry& registry, MembershipGeneration generation, PeerSnapshot& out) noexcept;
// Pure resolver also rejects ambiguous snapshots, even though registry admission forbids them.
Status resolve_transport_ipv4(const PeerSnapshot& peers, const Ipv4Address& ipv4, PeerEntry& out) noexcept;
Status reliable_port(std::uint32_t game_index, std::uint16_t& out) noexcept;
bool pdp_port(std::uint32_t port) noexcept;
namespace detail {
class ResourceGuard {
public:
    explicit ResourceGuard(SimulatedTransportIo& io) noexcept : io_(io) {}
    ~ResourceGuard() { if (id != 0) io_.close(id); }
    ResourceGuard(const ResourceGuard&) = delete;
    ResourceGuard& operator=(const ResourceGuard&) = delete;
    SimResource release() noexcept { const auto result = id; id = 0; return result; }
    SimResource id{};
private:
    SimulatedTransportIo& io_;
};
} // namespace detail
} // namespace mhnet
