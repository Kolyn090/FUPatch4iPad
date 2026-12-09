#pragma once
#include "mhnet/session.hpp"

namespace mhnet {
// OS seam: synchronous, serialized, non-reentrant. Implementations capture errno immediately.
// No Session, protocol, registry or resource adoption callbacks belong here.
struct SocketCall { std::int64_t value{-1}; int error{}; };
struct SocketReady { bool readable{}, writable{}, error{}, hangup{}; };
class ControlSocketSyscalls {
public:
    virtual ~ControlSocketSyscalls() = default;
    virtual SocketCall open() noexcept = 0;
    virtual SocketCall nonblocking(int fd) noexcept = 0;
    virtual SocketCall close_on_exec(int fd) noexcept = 0;
    virtual SocketCall no_sigpipe(int fd) noexcept = 0;
    virtual SocketCall bind(int fd, TransportEndpoint local) noexcept = 0;
    virtual SocketCall connect(int fd, TransportEndpoint remote) noexcept = 0;
    virtual SocketCall poll(int fd, bool read, bool write, SocketReady& out) noexcept = 0;
    virtual SocketCall socket_error(int fd) noexcept = 0; // value = SO_ERROR on success
    virtual SocketCall peer(int fd, TransportEndpoint& out) noexcept = 0;
    virtual SocketCall local(int fd, TransportEndpoint& out) noexcept = 0;
    virtual SocketCall send(int fd, const std::uint8_t* data, std::size_t size) noexcept = 0;
    virtual SocketCall receive(int fd, std::uint8_t* data, std::size_t size) noexcept = 0;
    virtual SocketCall close(int fd) noexcept = 0;
};
ControlSocketSyscalls& posix_control_socket_syscalls() noexcept;

// Stage 4C.2.0 OS seam for LAN mode: IPv4 interface addresses with their flags.
struct LocalInterface { Ipv4Address ipv4{}; bool up{}, running{}, loopback{}; };
inline constexpr std::size_t kMaxLocalInterfaces = 32;
struct LocalInterfaceList { std::array<LocalInterface, kMaxLocalInterfaces> entries{}; std::size_t count{}; bool truncated{}; };
class LocalInterfaceSource {
public:
    virtual ~LocalInterfaceSource() = default;
    virtual Status list(LocalInterfaceList& out) noexcept = 0;
    // The source address the OS would use toward `server` (no packet sent). Default: unknown.
    virtual Status route(const TransportEndpoint& server, Ipv4Address& out) noexcept { (void)server; (void)out; return Status::not_found; }
};
LocalInterfaceSource& posix_local_interfaces() noexcept; // getifaddrs(AF_INET)
// ok: `local` is assigned to an up, running, non-loopback interface. not_found: no interface has
// it. invalid_state: present but down, not running or loopback. transport_failure: listing failed,
// or the listing was truncated without an active match (fails closed).
Status require_local_interface(const Ipv4Address& local, LocalInterfaceSource& source) noexcept;
// Automatic local address: the routed source toward the PRO server when it is an active LAN
// interface; otherwise the single active LAN interface sharing the longest prefix with the server.
// not_found: no active LAN interface; endpoint_conflict: an ambiguous tie (never guessed).
Status select_local_interface(const TransportEndpoint& server, LocalInterfaceSource& source, Ipv4Address& out) noexcept;
// I5, internet (relay) profiles: the routed source toward the server when it is an active
// interface holding an internet_local_address; otherwise the single such active interface. No
// prefix matching (meaningless toward a public server). not_found: none; endpoint_conflict: more
// than one and no usable route (never guessed); transport_failure: listing failed or truncated.
Status select_internet_interface(const TransportEndpoint& server, LocalInterfaceSource& source, Ipv4Address& out) noexcept;

enum class ControlSocketPhase : std::uint8_t { idle, connecting, establishing, connected, closed, closure_uncertain };
enum class ControlSocketAction : std::uint8_t { open, configure, bind, connect, verify, read, write, receipt, input, eof, deadline, cancel, close, pump, failure };
struct ControlSocketToken { std::uint64_t incarnation{}; int descriptor{-1}; };
struct ControlSocketOptions {
    TransportTime connect_timeout_ms{5000};
    // Default (SessionConfiguration::lan absent): if supplied, exactly 127.0.0.1 or 127.0.0.2.
    // LAN mode (SessionConfiguration::lan present): required and equal to lan->local. Port zero allowed.
    // I5 internet mode (SessionConfiguration::internet present): required and equal to internet->local.
    std::optional<TransportEndpoint> source{};
    // LAN and internet modes: borrowed interface source (must outlive the owner); nullptr = getifaddrs.
    LocalInterfaceSource* interfaces{};
    std::size_t work_per_step{8}; // 1..32 bounded state-machine actions (one syscall per I/O action).
    std::size_t write_chunk{1024}; // 1..1024; a smaller value deliberately limits each send.
};
struct ControlSocketDiagnostic {
    TransportTime now{}; ControlSocketToken token{}; ControlSocketAction action{};
    Status status{Status::ok}; int error{}; std::size_t bytes{};
};
struct ControlSocketView {
    ControlSocketPhase phase{}; ControlSocketToken token{}; ProConnectionId connection{};
    bool want_read{}, want_write{}, receipt_pending{}, needs_step{}; std::size_t input_bytes{};
    Status status{Status::ok}; int error{};
    // Last getsockname observation for this incarnation, including a rejected mismatch.
    // Retained after close/reset for diagnostics; cleared on the next start.
    std::optional<TransportEndpoint> effective_source{};
    std::uint64_t opened{}, close_calls{}, confirmed_closes{}, sent{}, received{}, receipt_retries{}, input_retries{}, diagnostic_drops{};
};
// Owns Session and a fail-closed data plane. No mutable Session or reset attestation escapes,
// except data_plane_session() for an explicitly supplied data io (Stage 4B.6.1).
// Caller drives one owner on one thread; borrowed syscall seam must outlive this object.
class ControlSocket {
public:
    static Status create(const SessionConfiguration& config, const ControlSocketOptions& options,
                         std::unique_ptr<ControlSocket>& out,
                         ControlSocketSyscalls& calls = posix_control_socket_syscalls()) noexcept;
    // Stage 4B.6.1 explicit data-plane opt-in for one owned PDP driver (PdpBridge). The borrowed
    // data io replaces the fail-closed ClosedDataIo and must outlive the owner and any bridge.
    static Status create(const SessionConfiguration& config, const ControlSocketOptions& options,
                         std::unique_ptr<ControlSocket>& out, ControlSocketSyscalls& calls,
                         SimulatedTransportIo& data_io) noexcept;
    ~ControlSocket();
    ControlSocket(const ControlSocket&) = delete; ControlSocket& operator=(const ControlSocket&) = delete;
    static TransportTime monotonic_ms() noexcept;
    Status start(TransportTime now) noexcept;
    Status step(ControlSocketToken token, TransportTime now) noexcept;
    Status shutdown() noexcept;
    Status reset() noexcept; // Only after confirmed actual close; never closes a reused numeric fd.
    Status login(ProOperationToken& out) noexcept;
    Status scan(ProOperationToken& out) noexcept;
    Status join(ProOperationToken& out) noexcept;
    Status leave(ProOperationToken& out) noexcept;
    Status cancel_control(ProOperationToken token) noexcept;
    ControlSocketView view() const noexcept;
    SessionHealth health() const noexcept { return session_->health(); }
    Status snapshot(SessionSnapshot& out) noexcept { return session_->snapshot(out); }
    Status poll_events(std::size_t max, std::vector<SessionEvent>& out) noexcept {
        session_->pump(); return session_->poll_events(max, out); // Drain even when publication is blocked.
    }
    Status session_diagnostics(std::vector<SessionDiagnostic>& out) const noexcept { return session_->diagnostics(out); }
    Status diagnostics(std::vector<ControlSocketDiagnostic>& out) const noexcept;
    // Only for an owner created with an explicit data io: the Session that owned PDP driver binds
    // to (same lifetime as this owner). nullptr in the default fail-closed mode.
    Session* data_plane_session() noexcept { return external_data_ ? session_.get() : nullptr; }
    bool has_data_plane() const noexcept { return external_data_; }
    // Stage 4C.3B dry run (no data plane needed): Session::translate_outbound_lobby.
    Status translate_outbound_lobby(const MacAddress& destination, LobbyInput native_datagram, LobbyBytes& out) noexcept {
        return session_->translate_outbound_lobby(destination, native_datagram, out);
    }
private:
    class ClosedDataIo final : public SimulatedTransportIo {
        Status create(SimResourceKind, SimResource&) noexcept override { return Status::unsupported_profile; }
        Status bind(SimResource, TransportEndpoint) noexcept override { return Status::unsupported_profile; }
        Status listen(SimResource) noexcept override { return Status::unsupported_profile; }
        Status request_connect(SimResource, TransportEndpoint) noexcept override { return Status::unsupported_profile; }
        Status request_accept(SimResource) noexcept override { return Status::unsupported_profile; }
        Status accept(SimResource, SimResource&) noexcept override { return Status::unsupported_profile; }
        void close(SimResource) noexcept override {}
    } data_io_;
    ControlSocket(SessionConfiguration config, ControlSocketOptions options, ControlSocketSyscalls& calls);
    static Status create_owner(const SessionConfiguration& config, const ControlSocketOptions& options,
                               std::unique_ptr<ControlSocket>& out, ControlSocketSyscalls& calls,
                               SimulatedTransportIo* data_io) noexcept;
    void trace(ControlSocketAction action, Status status, int error = 0, std::size_t bytes = 0) noexcept;
    Status fail(Status reason, int error, bool eof = false) noexcept;
    Status close_owned() noexcept;
    Status lan_preflight() noexcept;
    bool terminal() noexcept;
    Status connected_action() noexcept;
    static bool pressure(Status status) noexcept;
    SessionConfiguration config_; ControlSocketOptions options_; ControlSocketSyscalls& calls_;
    std::unique_ptr<Session> session_; bool external_data_{};
    ControlSocketPhase phase_{ControlSocketPhase::idle}; int fd_{-1}; std::uint64_t incarnation_{};
    ProConnectionId connection_{}; TransportTime now_{}, started_{};
    unsigned verify_stage_{}; // SO_ERROR, getpeername, getsockname, Session establishment.
    bool read_ready_{}, write_ready_{}, hangup_{}, error_ready_{}, eof_{}, login_written_{}, leaving_{}, queued_work_{};
    ProPendingWrite pending_{};
    struct Receipt { ProWriteToken token{}; ProWriteResult result{}; };
    std::optional<Receipt> receipt_{};
    std::array<std::uint8_t,4096> input_{}; std::size_t input_begin_{}, input_end_{}, feed_size_{};
    std::array<ControlSocketDiagnostic,64> diagnostics_{}; std::size_t diag_begin_{}, diag_count_{};
    ControlSocketView totals_{};
};
} // namespace mhnet
