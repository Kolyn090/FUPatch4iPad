#pragma once
#include "mhnet/native_send_fidelity.hpp"
// Stage 4B.6 owned real PDP backend (POSIX only, outside the platform-neutral core).
// PdpSocketIo implements the existing transport I/O seam with real nonblocking IPv4 UDP
// sockets; PdpBridge drives the existing Session/PdpTransport data plane through them.
// Membership, routing and translation authority stay in Session/PdpTransport/lobby codec.
#include "mhnet/session.hpp"
#include "mhnet/native_lobby.hpp"

namespace mhnet {
struct PdpSocketCall { std::int64_t value{-1}; int error{}; };
// I4: a relay datagram names its source by MAC (`source_mac`, with `source.port` already the
// sender's PSP port); a UDP datagram names it by address only.
struct PdpSocketRead { PdpSocketCall call{}; TransportEndpoint source{}; bool source_valid{}, truncated{};
                       std::optional<MacAddress> source_mac{}; };

// Syscall seam for deterministic tests. No connect, no broadcast option, no reuse option.
class PdpSocketSyscalls {
public:
    virtual ~PdpSocketSyscalls() = default;
    virtual PdpSocketCall open() noexcept = 0;
    virtual PdpSocketCall configure(int fd) noexcept = 0;               // O_NONBLOCK + FD_CLOEXEC only.
    virtual PdpSocketCall bind(int fd, TransportEndpoint local) noexcept = 0;
    virtual PdpSocketCall local(int fd, TransportEndpoint& out) noexcept = 0;
    virtual PdpSocketCall send(int fd, TransportEndpoint remote, const std::uint8_t* data, std::size_t size) noexcept = 0;
    virtual PdpSocketRead receive(int fd, std::uint8_t* data, std::size_t capacity) noexcept = 0;
    virtual PdpSocketCall close(int fd) noexcept = 0;
};
PdpSocketSyscalls& posix_pdp_socket_syscalls() noexcept;

enum class PdpSendPolicy : std::uint8_t { legacy, blocked, native_permit };
struct PdpSocketStats {
    std::uint64_t opened{}, close_calls{}, confirmed_closes{}, uncertain_closes{};
    std::size_t live{};
    std::uint64_t receive_calls{}, datagrams_received{};
    std::uint64_t send_attempts{}, send_success{}, send_would_block{}, send_interrupted{}, send_destination_error{}, send_short{}, send_terminal{}, send_refused{};
    int last_error{};
};

// I4: what PdpBridge needs from a datagram backend, so the bridge (send policy, native permits,
// gameplay one-shot sends, receive barrier, closure accounting) is shared by the direct UDP
// backend (PdpSocketIo) and the relay backend (RelayIo). Sends name the destination by MAC and
// by its PRO-resolved endpoint; each backend addresses the one it routes by.
class PdpDatagramIo {
public:
    virtual ~PdpDatagramIo() = default;
    virtual Status send(SimResource resource, const MacAddress& destination, TransportEndpoint remote,
                        const TransportBytes& bytes, TransportWriteResult& out) noexcept = 0;
    virtual Status send_permitted(native::SendPermit&, TransportWriteResult&) noexcept = 0;
    virtual Status send_gameplay(SimResource resource, const MacAddress& destination, TransportEndpoint remote,
                                 const TransportBytes& bytes, TransportWriteResult& out) noexcept = 0;
    virtual SimResource resource(std::uint16_t port) const noexcept = 0;
    virtual Status receive(std::uint16_t local_port, TransportBytes& buffer, PdpSocketRead& out) noexcept = 0;
    virtual bool bound(std::uint16_t local_port) const noexcept = 0;
    virtual PdpSocketStats stats() const noexcept = 0;
    native::SendFidelity* send_fidelity{}; // Borrowed owner-only diagnostic, never authorizes a send.
};

// Datagram resources only (PTP/stream, listen, connect and accept are unsupported here).
// bind() requires the exact requested IPv4 address and port to be confirmed by getsockname.
class PdpSocketIo final : public SimulatedTransportIo, public PdpDatagramIo {
public:
    explicit PdpSocketIo(PdpSocketSyscalls& calls = posix_pdp_socket_syscalls(), PdpSendPolicy policy = PdpSendPolicy::legacy) noexcept
        : calls_(calls), send_policy_(policy) {}
    ~PdpSocketIo() override;
    PdpSocketIo(const PdpSocketIo&) = delete;
    PdpSocketIo& operator=(const PdpSocketIo&) = delete;
    Status create(SimResourceKind kind, SimResource& out) noexcept override;
    Status bind(SimResource resource, TransportEndpoint local) noexcept override;
    Status listen(SimResource) noexcept override { return Status::unsupported_profile; }
    Status request_connect(SimResource, TransportEndpoint) noexcept override { return Status::unsupported_profile; }
    Status request_accept(SimResource) noexcept override { return Status::unsupported_profile; }
    Status accept(SimResource, SimResource&) noexcept override { return Status::unsupported_profile; }
    void close(SimResource resource) noexcept override;
    // Bridge access; never exposes descriptors outside the bridge/io pair.
    Status send(SimResource resource, TransportEndpoint remote, const TransportBytes& bytes, TransportWriteResult& out) noexcept;
    Status send(SimResource resource, const MacAddress&, TransportEndpoint remote, const TransportBytes& bytes,
                TransportWriteResult& out) noexcept override { return send(resource, remote, bytes, out); }
    Status send_permitted(native::SendPermit&, TransportWriteResult&) noexcept override;
    // Stage 4D.2C QuestNet gameplay datagrams: one-shot send on the bound 20001 endpoint only,
    // to remote port 20001 (offset 0). Authorization is the owner's (joined, receive-ready session).
    Status send_gameplay(SimResource resource, TransportEndpoint remote, const TransportBytes& bytes, TransportWriteResult& out) noexcept;
    Status send_gameplay(SimResource resource, const MacAddress&, TransportEndpoint remote, const TransportBytes& bytes,
                         TransportWriteResult& out) noexcept override { return send_gameplay(resource, remote, bytes, out); }
    SimResource resource(std::uint16_t port) const noexcept override;
    Status receive(std::uint16_t local_port, TransportBytes& buffer, PdpSocketRead& out) noexcept override;
    bool bound(std::uint16_t local_port) const noexcept override;
    PdpSocketStats stats() const noexcept override;
private:
    struct Socket { SimResource id{}; int fd{-1}; TransportEndpoint local{}; bool bound{}; };
    Socket* find(SimResource id) noexcept;
    Status send_once(Socket&, TransportEndpoint, const std::uint8_t*, std::size_t, TransportWriteResult&) noexcept;
    PdpSocketSyscalls& calls_;
    const PdpSendPolicy send_policy_;
    std::array<std::optional<Socket>, 2> sockets_{};
    SimResource next_{};
    PdpSocketStats stats_{};
};

struct PdpBridgeOptions {
    bool experimental_hall{};          // Must equal the Session configuration; checked at open().
    std::size_t pending_sends{32};     // 1..32 accepted physical send operations awaiting transmission.
    std::size_t completions{64};       // pending_sends..64 retained terminal results (pending + undrained).
    std::size_t receive_budget{8};     // 1..64 datagrams read per endpoint per pump.
    // Stage 4C.3C (review refinement 2): enforced receive-only transport. When false,
    // submit_lobby refuses (unsupported_profile) before any preflight or socket operation, so
    // physical UDP transmission is impossible at the transport layer, not merely unused.
    // The receive-only owner sets this to false; transmission stages set it true.
    bool transmit{true};
    bool native_permits{}; // Separate native submission/one-shot service; legacy pump never sends it.
    // Stage 4D.2C: keep received 20001 datagrams for receive_gameplay instead of dropping them, and
    // permit send_gameplay. Requires the Session's questnet_gameplay.
    bool gameplay{};
};
// Exactly one terminal result per accepted physical send operation. status ok means local UDP
// send completion only, never remote receipt. bookkeeping reports a later Session report failure
// without discarding the actual local send result.
struct PdpBridgeSend {
    TransportOperation operation{}; MacAddress destination{}; TransportEndpoint remote{};
    Status status{Status::ok}; std::int32_t error{}; Status bookkeeping{Status::ok};
};
struct PdpBridgeSubmit {
    std::vector<TransportOperation> operations{}; // One per physical destination after preflight.
};
// Native-facing translated lobby datagram (native lobby format; no GameKit envelope).
struct NativeLobbyDatagram {
    MembershipGeneration generation{}; MacAddress source{}; NativePeerAlias source_alias{};
    std::uint16_t source_port{}, destination_port{};
    TransportBytes bytes{};
};
struct PdpBridgeStats {
    std::uint64_t received{}, rejected_source{}, rejected_endpoint{}, rejected_truncated{}, rejected_other{};
    std::uint64_t received_by_mac{};   // I4: datagrams whose source the relay named by MAC.
    std::uint64_t transport_accepted{}, lobby_translated{};
    std::uint64_t gameplay_dropped{}, lobby_rejected{}, sends_completed{}, sends_failed{}, sends_finalized{};
    std::uint64_t native_parents{}, native_destinations{}, permits_committed{}, native_refused{}, native_expired{}, native_flushed{}, native_stale{};
    std::uint64_t gameplay_received{}, gameplay_filtered{}, gameplay_sent{}, gameplay_send_failed{};
    std::size_t pending{}, completions{}, in_flight{};
};
// closed: no owned endpoints. open: both endpoints bound in the current generation. degraded: an
// endpoint or the membership generation was lost; close() is required. closure_uncertain: a socket
// close was ambiguous; never retried and the bridge refuses to reopen (fail-closed reuse).
enum class PdpBridgeState : std::uint8_t { closed, open, degraded, closure_uncertain };

// Explicit opt-in discard barrier. Normal Stage 4B pump behavior is unchanged. Progress may
// only be reused for one owner's immutable activation request; a changed request resets it.
struct PdpReceiveBarrier {
    bool staging_cleared{};
    std::array<bool, 2> empty{};
    std::uint64_t staged_discarded{}, socket_discarded{}, socket_calls{};
};

// Single-threaded driver; Session and io must outlive it. No background execution or clock.
// Required ordering per tick: Session control processing -> Session::advance_time(now) ->
// PdpBridge::pump() -> receive_lobby()/drain_sends().
class PdpBridge {
public:
    PdpBridge(Session& session, PdpDatagramIo& io, PdpBridgeOptions options = {}) noexcept;
    ~PdpBridge();
    PdpBridge(const PdpBridge&) = delete;
    PdpBridge& operator=(const PdpBridge&) = delete;
    Status open() noexcept;   // Acquires logical ports 10000 (lobby) and 20001 (gameplay) in the joined generation.
    Status close() noexcept;  // Finalizes pending sends, releases owners; ok only if every socket close was confirmed.
    PdpBridgeState state() const noexcept { return state_; }
    bool is_open() const noexcept { return state_ == PdpBridgeState::open; }
    // Native -> PSP: lobby datagram in native format; destination is a peer MAC or broadcast.
    Status submit_lobby(const MacAddress& destination, LobbyInput native_datagram, PdpBridgeSubmit& out) noexcept;
    void observe_sends(native::SendFidelity* f) noexcept { send_fidelity_ = f; io_.send_fidelity = f; }
    Status submit_native_lobby(const native::OutboundLobbyEntry&, PdpBridgeSubmit&) noexcept;
    Status prepare_native_send(native::SendPermit&) noexcept;
    Status finish_native_send(native::SendPermit&, bool authorized) noexcept;
    void cancel_native_sends() noexcept;
    SimResource lobby_resource() const noexcept { return io_.resource(10000); }
    Status cancel(TransportOperation operation) noexcept;
    // Performs pending physical sends, then bounded receives. Returns invalid_state (and finalizes
    // pending sends) once the required endpoints or generation are no longer available.
    Status pump() noexcept;
    // Native receive-only handoff: latch terminal recv errors and return BEFORE Session/PDP
    // invalidation or physical cleanup. Caller must revoke native delivery, then close(). No
    // callbacks; no further reads after a latched error. Legacy pump() keeps eager cleanup.
    Status pump_receive_only() noexcept;
    // PSP -> native: next translated lobby datagram, or would_block. Rejections are consumed.
    Status receive_lobby(NativeLobbyDatagram& out) noexcept;
    // Preserve Session's dequeue boundary: an API/transport failure before consumption is
    // not a rejected datagram. The legacy status-only Stage 4B interface above is unchanged.
    SessionLobbyReceiveResult receive_lobby_result(NativeLobbyDatagram& out, LobbyReceiveEvidence* evidence = nullptr) noexcept;
    // ok = both sockets observed empty; would_block = bounded progress, NOT readiness.
    // Every syscall (including EINTR/EAGAIN) consumes remaining_calls. Never decodes or sends.
    Status discard_receive_step(PdpReceiveBarrier& progress, std::size_t& remaining_calls, const native::ReceiveContext* diagnostic_context = nullptr) noexcept;
    Status drain_sends(std::vector<PdpBridgeSend>& out) noexcept;
    // Stage 4D.2C QuestNet gameplay (options.gameplay). Native-form frame in; Session filters and
    // translates it; each physical destination is sent once (UDP, no retry, like the original's
    // unreliable mode). `sent` counts successful local sends.
    Status send_gameplay(const MacAddress& destination, TransportInput native_frame, std::size_t& sent) noexcept;
    // Next received gameplay datagram in native form; consumed datagrams that filtered to nothing
    // are skipped. would_block when none is queued.
    SessionLobbyReceiveResult receive_gameplay(NativeLobbyDatagram& out) noexcept;
    PdpBridgeStats stats() const noexcept;
private:
    native::SendFidelity* send_fidelity_{};
    struct Pending { TransportOperation operation{}; MacAddress destination{}; TransportEndpoint remote{}; TransportTime queued{}; native::OutboundStamp stamp{}; bool native{}; unsigned registration_mask{}; std::size_t registration_bytes{}; };
    bool healthy() noexcept;
    void degrade(Status reason) noexcept;
    void flush_sends() noexcept;
    Status read_endpoint(TransportHandle handle, std::uint16_t port, bool defer_failure = false) noexcept;
    void finalize(std::size_t slot, Status status, std::int32_t error = 0, Status bookkeeping = Status::ok) noexcept;
    std::size_t pending_count() const noexcept;
    Session& session_; PdpDatagramIo& io_; const PdpBridgeOptions options_;
    TransportHandle lobby_{}, gameplay_{}; PdpBridgeState state_{PdpBridgeState::closed};
    TransportTime timeout_ms_{}; std::uint64_t uncertain_baseline_{};
    std::array<std::optional<Pending>, 32> pending_{};
    std::array<PdpBridgeSend, 64> completed_{}; std::size_t completed_count_{};
    TransportBytes buffer_{};
    struct ReceiveFailure { TransportHandle handle{}; int error{}; };
    std::optional<ReceiveFailure> receive_failure_{};
    PdpBridgeStats stats_{};
};
} // namespace mhnet
