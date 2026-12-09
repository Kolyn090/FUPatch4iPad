#pragma once
#include "mhnet/transport_types.hpp"

namespace mhnet {
struct PdpOptions {
    TransportProfile profile{};
    std::size_t endpoint_bytes{32768}, endpoint_records{16};
    std::size_t aggregate_bytes{65536}, aggregate_records{32};
    std::size_t owners{16}, completions{64};
    TransportTime write_timeout_ms{5000};
};
struct PdpDatagram {
    MembershipGeneration generation{}; MacAddress source{};
    std::uint16_t source_port{}, destination_port{};
    TransportBytes bytes{};
    bool backend_empty{}; // Not automatically a valid game message.
};
struct PdpFrozenRoute {
    MembershipGeneration generation{}; std::uint64_t revision{}; SimResource resource{};
    std::array<MacAddress, kMaxPeers - 1> peers{};
    std::array<Ipv4Address, kMaxPeers - 1> ipv4{}; std::size_t count{};
};
struct PdpPendingSend {
    TransportOperation operation{}; SimResource resource{};
    MacAddress destination{}; TransportEndpoint remote{}; std::uint16_t source_port{};
    TransportBytes bytes{};
};
struct PdpReceiveResult { Status status{Status::ok}; std::size_t required{}; };
struct PdpStats { std::size_t endpoints{}, owners{}, pending{}, received{}, owned_bytes{}, completions{};
    std::uint64_t received_admitted{}, received_consumed{}, received_discarded{}; };

class PdpTransport {
public:
    PdpTransport(const PeerRegistry& registry, SimulatedTransportIo& io, PdpOptions options = {}) noexcept;
    ~PdpTransport();
    PdpTransport(const PdpTransport&) = delete;
    PdpTransport& operator=(const PdpTransport&) = delete;
    Status configuration_status() const noexcept { return options_status(); }
    Status acquire(MembershipGeneration generation, std::uint32_t port, TransportHandle& out) noexcept;
    Status release(TransportHandle owner) noexcept;
    Status send(TransportHandle owner, const MacAddress& destination, std::uint32_t port,
                TransportInput input, std::vector<TransportOperation>& out, const PdpFrozenRoute* frozen = nullptr) noexcept;
    Status pending_send(TransportOperation operation, PdpPendingSend& out) noexcept;
    Status report_send(TransportOperation operation, TransportWriteResult result) noexcept;
    Status cancel(TransportOperation operation) noexcept;
    Status transport_failed(TransportHandle owner, std::int32_t error) noexcept;
    Status incoming(TransportHandle owner, TransportEndpoint source, std::uint32_t destination_port,
                    TransportInput input, bool truncated = false) noexcept;
    // I4 relay profile: the relay names the source by MAC (it overwrites the sender's header), so
    // the source is resolved by MAC among current members. Each entry point refuses the other
    // profile (unsupported_profile): a relay datagram is never resolved by address and vice versa.
    Status incoming_from(TransportHandle owner, const MacAddress& source, std::uint16_t source_port,
                         std::uint32_t destination_port, TransportInput input) noexcept;
    PdpReceiveResult receive(TransportHandle owner, std::size_t capacity, PdpDatagram& out,
                             bool allow_empty_backend = false) noexcept;
    Status synchronize() noexcept; // Registry is sole authority; purge removed peers/old generations.
    Status advance_time(TransportTime now) noexcept;
    void reset(Status reason = Status::cancelled) noexcept;
    Status drain_outcomes(std::vector<TransportOutcome>& out) noexcept;
    PdpStats stats() const noexcept;
private:
    struct Endpoint { TransportHandle key{}; std::uint16_t port{}; SimResource resource{}; };
    struct Owner { TransportHandle key{}; std::uint64_t endpoint{}; };
    struct Send { PdpPendingSend data{}; TransportTime queued{}; };
    struct Received { std::uint64_t endpoint{}; PdpDatagram data{}; std::uint64_t order{}; };
    Status options_status() const noexcept;
    Endpoint* endpoint(TransportHandle owner) noexcept;
    bool room_for(std::uint64_t endpoint, std::size_t records, std::size_t bytes) const noexcept;
    void finish(std::size_t index, Status status, std::int32_t error = 0) noexcept;
    void close_endpoint(std::size_t index, Status reason, std::int32_t error = 0) noexcept;
    Status ready(TransportHandle owner, Endpoint*& out) noexcept;
    Status admit(TransportHandle owner, Endpoint& endpoint, const PeerEntry& peer, std::uint16_t source_port,
                 std::uint32_t port, TransportInput input) noexcept;
    const PeerRegistry& registry_; SimulatedTransportIo& io_; const PdpOptions options_;
    std::array<std::optional<Endpoint>, 2> endpoints_{};
    std::array<std::optional<Owner>, 16> owners_{};
    std::array<std::optional<Send>, 32> sends_{};
    std::array<std::optional<Received>, 32> received_{};
    std::array<TransportOutcome, 64> outcomes_{};
    std::size_t outcome_count_{};
    std::uint64_t next_id_{}, next_operation_{}, next_receive_{};
    std::uint64_t received_admitted_{}, received_consumed_{}, received_discarded_{};
    TransportTime now_{};
};
} // namespace mhnet
