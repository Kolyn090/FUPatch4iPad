#pragma once
#include "mhnet/transport_types.hpp"

namespace mhnet {
enum class PtpPhase : std::uint8_t { allocated, connecting, connected, listening, draining_eof };
enum class PtpOperationKind : std::uint8_t { connect, accept, send };
// Stage 4E.4: why a connection left `connected` (first cause wins). Peer-side ends are an orderly
// EOF and a reset reported by the socket (ECONNRESET on receive; EPIPE/ECONNRESET on send). Every
// other cause is local or a failure of the path and is never treated as the peer's own close.
enum class PtpTermination : std::uint8_t {
    none, orderly_eof, peer_reset_receive, peer_reset_send, receive_error, send_error, stream_fault,
    write_timeout, connect_failed, local_close, peer_removed, membership_ended
};
const char* ptp_termination_name(PtpTermination termination) noexcept;
bool ptp_peer_terminated(PtpTermination termination) noexcept;
struct PtpAccepted { TransportHandle handle{}; MacAddress peer{}; std::uint16_t remote_port{}; };
struct PtpOutcome {
    TransportOutcome result{}; PtpOperationKind kind{PtpOperationKind::connect};
    std::optional<PtpAccepted> accepted{};
};
struct PtpOptions {
    TransportProfile profile{};
    std::size_t resources{8}, outbound_bytes{0x2000}, receive_bytes{8192};
    std::size_t writes_per_connection{16}, completions{128};
    TransportTime connect_timeout_ms{5000}, accept_timeout_ms{5000}, write_timeout_ms{5000};
    // Stage 4D.2C QuestNet port rule: connectors bind an ephemeral source port (PSP 088A754C and
    // native 100009248 open with source port 0) and listeners accept any remote source port; the
    // peer is still resolved and checked by IPv4 identity. Default keeps the Stage 4A model.
    bool ephemeral_connector_ports{};
};
struct PtpPendingWrite { TransportWriteToken token{}; SimResource resource{}; TransportBytes bytes{}; };
struct PtpConnectionView {
    TransportHandle handle{}; PtpPhase phase{PtpPhase::allocated}; SimResource resource{};
    TransportEndpoint local{}, remote{}; std::optional<MacAddress> peer{};
    std::size_t outbound_bytes{}, received_bytes{}, writes{};
    std::optional<TransportOperation> pending{};
    bool orderly_eof{};   // draining_eof reached by the peer's orderly shutdown, not a failure.
    PtpTermination termination{PtpTermination::none}; std::int32_t termination_error{};
};
struct PtpStats { std::size_t handles{}, resources{}, pending{}, writes{}, outbound_bytes{}, received_bytes{}, completions{}; };

class PtpTransport {
public:
    PtpTransport(const PeerRegistry& registry, SimulatedTransportIo& io, PtpOptions options = {}) noexcept;
    ~PtpTransport();
    PtpTransport(const PtpTransport&) = delete;
    PtpTransport& operator=(const PtpTransport&) = delete;
    Status configuration_status() const noexcept { return options_status(); }
    // Port indices are explicit caller-assigned game indices, not roster positions.
    Status open(MembershipGeneration generation, std::uint32_t local_port_index, const MacAddress& peer,
                std::uint32_t remote_port_index, TransportHandle& out) noexcept;
    Status listen(MembershipGeneration generation, std::uint32_t local_port_index,
                  std::optional<MacAddress> expected_peer, std::uint32_t remote_port_index,
                  TransportHandle& out) noexcept;
    Status connect(TransportHandle handle, TransportOperation& out) noexcept;
    Status accept(TransportHandle listener, TransportOperation& out) noexcept;
    Status operation_status(TransportOperation operation) const noexcept;
    Status complete_connect(TransportOperation operation, Status result, std::int32_t error = 0) noexcept;
    // On simulated success accept() at the I/O seam transfers a distinct resource.
    // Rejected peer/port closes it; failure retains listener and leaves out unchanged.
    Status complete_accept(TransportOperation operation, Status result, TransportEndpoint remote,
                           PtpAccepted& out, std::int32_t error = 0) noexcept;
    // I4 relay profile: the accept record names the connector's MAC and (PSP) port; the peer is
    // resolved by MAC among current members. Each entry point refuses the other profile.
    Status complete_accept_from(TransportOperation operation, Status result, const MacAddress& peer,
                                std::uint16_t remote_port, PtpAccepted& out, std::int32_t error = 0) noexcept;
    Status send(TransportHandle handle, TransportInput input, TransportOperation& out) noexcept;
    Status pending_write(TransportHandle handle, PtpPendingWrite& out) noexcept;
    Status report_write(TransportWriteToken token, TransportWriteResult result) noexcept;
    Status incoming(TransportHandle handle, TransportInput input) noexcept;
    Status receive(TransportHandle handle, std::size_t capacity, TransportBytes& out) noexcept;
    Status eof(TransportHandle handle) noexcept;
    Status transport_failed(TransportHandle handle, std::int32_t error) noexcept;
    Status cancel(TransportOperation operation) noexcept;
    Status close(TransportHandle handle) noexcept;
    Status synchronize() noexcept;
    Status advance_time(TransportTime now) noexcept;
    void reset(Status reason = Status::cancelled) noexcept;
    Status view(TransportHandle handle, PtpConnectionView& out) noexcept;
    PtpStats stats() const noexcept;
    Status drain_outcomes(std::vector<PtpOutcome>& out) noexcept;
private:
    struct Operation { TransportOperation token{}; PtpOperationKind kind{}; TransportTime started{}; };
    struct Connection {
        TransportHandle key{}; PtpPhase phase{PtpPhase::allocated}; SimResource resource{};
        TransportEndpoint local{}, remote{}; std::optional<MacAddress> peer{};
        std::optional<Operation> pending{}; TransportBytes received{}; bool orderly_eof{};
        PtpTermination termination{PtpTermination::none}; std::int32_t termination_error{};
    };
    struct Write { TransportWriteToken token{}; TransportBytes bytes{}; TransportTime queued{}; };
    Status options_status() const noexcept;
    Connection* find(TransportHandle handle) noexcept;
    Status ready(TransportHandle handle, Connection*& out) noexcept;
    Status make(MembershipGeneration generation, std::uint32_t local_index, std::optional<MacAddress> peer,
                std::uint32_t remote_index, bool listener, TransportHandle& out) noexcept;
    Status begin(Connection& connection, PtpOperationKind kind, TransportOperation& out) noexcept;
    Status finish_accept(TransportOperation operation, Status result, std::optional<MacAddress> by_mac, TransportEndpoint remote,
                         PtpAccepted& out, std::int32_t error) noexcept;
    void complete(Connection& connection, Status status, std::int32_t error = 0,
                  std::optional<PtpAccepted> accepted = {}) noexcept;
    void finish_write(std::size_t index, Status status, std::int32_t error = 0) noexcept;
    void invalidate(Connection& connection, Status status, std::int32_t error = 0, bool keep_receive = false,
                    PtpTermination reason = PtpTermination::local_close) noexcept;
    bool has_credit() const noexcept;
    std::size_t free_slot() const noexcept;
    const PeerRegistry& registry_; SimulatedTransportIo& io_; const PtpOptions options_;
    std::array<std::optional<Connection>, 16> connections_{};
    std::array<std::optional<Write>, 64> writes_{};
    std::array<PtpOutcome, 128> outcomes_{};
    std::size_t outcome_count_{};
    std::uint64_t next_id_{}, next_operation_{};
    TransportTime now_{};
};
} // namespace mhnet
