#pragma once
// Stage 4C.2.2 real PRO backend owner. Connects the native Adapter (4C.2.1) to the existing
// ControlSocket/Session/PeerRegistry stack in Stage 4C.2.0 LAN mode. No new networking or
// registry code: every byte on the wire and every membership decision comes from those
// components. The explicit lobby mode gates UDP; gameplay transport stays inactive.
//
// Ownership (see STAGE4C2_2_BACKEND_OWNER.md):
//  * BackendOwner is a single-threaded core. Only one thread may call step()/shutdown(); it owns
//    the ControlSocket exclusively. Adapter calls are short and take only the adapter's own lock;
//    no adapter lock is ever held across a socket operation.
//  * At most one resource-owning PRO session (one ControlSocket) exists at a time. A fresh
//    ControlSocket is created for each started generation and destroyed only after its descriptor
//    is confirmed closed; no new connection starts before that (nor ever after an uncertain close).
//  * Every join taken from the adapter is tracked as pending, active or uncertain until exactly
//    one terminal result (failed/closed) is delivered for it; an uncertain closure delivers lost
//    and keeps the generation, the virtual MAC and the owner blocked for the process lifetime.
//  * closed means the LOCAL socket close is confirmed (after DISCONNECT for a joined session).
//    PRO sends no acknowledgment, so server-side membership removal is not independently confirmed.
//  * Process lifetime: an Adapter accepts exactly one owner, ever (Adapter::attach_backend), so a
//    replacement owner cannot bypass an uncertain close or a permanent shutdown. Obligations handed
//    out before attach, and leaves for generations this owner never held, are unaccounted: the
//    owner fails closed (blocked, no terminal result, the ledger slot stays owed).
//  * OwnerThread owns a BackendOwner and one worker thread with bounded start, wakeup and stop.
#include "mhnet/control_socket.hpp"
#include "mhnet/host_resolver.hpp"
#include "mhnet/native_adapter.hpp"
#include "mhnet/pdp_socket.hpp"
#include "mhnet/relay_io.hpp"
#include "mhnet/ptp_socket.hpp"
#include "mhnet/native_lobby.hpp"
#include "mhnet/guild_card.hpp"
#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace mhnet::native {
enum class OwnerPhase : std::uint8_t {
    idle,        // No resources. A pending join may be waiting for revalidation.
    connecting,  // TCP connect/verification in progress (ControlSocket connecting/establishing).
    logging_in,  // LOGIN queued or being written.
    joining,     // CONNECT queued; awaiting BSSID.
    joined,      // Backend joined; membership updates forwarded to the adapter.
    leaving,     // Leave requested: graceful DISCONNECT or forced close in progress.
    blocked,     // A closure is uncertain or an obligation is unaccounted: no new connection, ever.
    shut_down,   // shutdown() completed; step() is inert.
};

// Borrowed OS seams; both must outlive the owner. nullptr selects the POSIX implementation.
// Stage 4C.3B: one dry-run translation of an outbound native lobby datagram (owner thread). The
// byte views are valid only during the call. Values only for logging; bytes for opt-in capture.
struct LobbyTranslation {
    std::uint64_t generation{}, sequence{};
    bool broadcast{};
    std::uint16_t key{};                     // First record key (0 if unknown).
    std::size_t records{};                   // From the codec layout check (0 on failure).
    Status status{Status::ok};               // Codec / Session result.
    const std::uint8_t* native{}; std::size_t native_size{};
    const std::uint8_t* psp{}; std::size_t psp_size{};
};
class LobbyTap {
public:
    virtual ~LobbyTap() = default;
    virtual void outbound(const LobbyTranslation& translation) noexcept = 0;
};

struct OwnerEnvironment {
    ControlSocketSyscalls* calls{};
    LocalInterfaceSource* interfaces{};
    // Stage 4C.3B lobby dry run (borrowed; must outlive the owner). Used only when the adapter's
    // configuration selects LobbyUdpMode::dry_run; otherwise ignored (4C.2 behaviour).
    OutboundLobbyQueue* lobby_outbound{};
    InboundLobbyQueue* lobby_inbound{};
    LobbyTap* lobby_tap{};
    // Stage 4C.3C receive-only: the EFFECTIVE lobby mode (decided once by the runtime's
    // configuration acceptance, after the diagnostics gate) and the UDP syscall seam for the
    // data plane. `receive_only` makes the owner create PdpSocketIo, pass it as the
    // ControlSocket data io, open the PdpBridge before publishing the joined result, and
    // produce inbound entries; `udp_calls` nullptr selects the POSIX PDP sockets.
    LobbyUdpMode lobby_mode{LobbyUdpMode::disabled};
    PdpSocketSyscalls* udp_calls{};
    SendFidelity* send_fidelity{};
    ReceiveFidelity* fidelity{};
    // Stage 4D.2C QuestNet gameplay (bidirectional only). All three are required together.
    bool questnet{};
    OutboundLobbyQueue* gameplay_outbound{};
    NativeStreamSlots* streams{};
    PtpSocketSyscalls* tcp_calls{};          // nullptr selects POSIX TCP.
    // I5: host-name resolution for relay profiles (borrowed; must outlive the owner). nullptr
    // selects the POSIX resolver (getaddrinfo on its own workers, never on the owner thread).
    HostResolver* resolver{};
};
struct OwnerOptions {
    std::uint64_t departure_grace_ms{500};   // Joined session: keep processing before DISCONNECT (0..5000).
    std::uint64_t leave_timeout_ms{2000};    // DISCONNECT budget after the grace, then a forced close.
    std::size_t commands_per_step{8};        // 1..16 adapter commands taken per step.
    std::size_t event_batches_per_step{4};   // 1..8 batches of up to 32 Session events per step.
    TransportTime connect_timeout_ms{5000};  // ControlSocket TCP connect/verify deadline.
    std::size_t work_per_step{8};            // ControlSocket bounded actions per step (1..32).
    ProControlOptions control{};             // PRO login/join/write/heartbeat timeouts.
    std::size_t lobby_per_step{16};          // 1..64 outbound lobby datagrams processed per step.
    std::size_t lobby_rx_per_step{8};       // Stage 4C.3C: 1..64 inbound datagrams produced per step.
    std::uint64_t resolve_timeout_ms{10000}; // I5: host-name lookup budget per session (1..60000).
};
// Stage 4C.2.4A diagnostics: the operation that made a join fail before it was started. The
// errno is the one captured by that operation itself (ControlSocket trace entry), never a later
// cleanup errno. Values only: no address, MAC or identifier.
enum class StartOperation : std::uint8_t {
    none,
    configuration,   // Copying the adapter configuration (allocation failure).
    create,          // ControlSocket::create: Session creation, LAN policy or the interface check.
    preflight,       // ControlSocket::start: LAN interface re-check, before any descriptor exists.
    socket_open,     // socket().
    configure,       // Descriptor configuration: non-blocking, close-on-exec, SO_NOSIGPIPE.
    bind,            // Explicit bind to the configured local address.
    connect,         // Initial (non-blocking) connect().
    start_check,     // Any other start() refusal (state, time, generation, clock).
    resolve,         // I5: the server host name lookup (or its address policy), before any socket.
};
const char* start_operation_name(StartOperation operation) noexcept;
struct StartFailure {
    std::uint64_t generation{};
    StartOperation operation{StartOperation::none};
    Status status{Status::ok};
    int error{};                             // errno of the failing operation (0 if none).
};
struct OwnerStats {
    std::uint64_t terminal_records{}, terminal_generation{};
    ControlSocketView terminal_socket{};
    SessionHealth terminal_health{};
    std::uint64_t steps{}, commands{}, joins_taken{}, leaves_taken{}, leaves_unknown{};
    std::uint64_t joins_started{}, joins_not_wanted{}, joins_withdrawn_at_start{}, joins_refused_blocked{}, joins_refused_busy{};
    std::uint64_t create_failures{}, start_failures{}, sessions_opened{}, confirmed_closes{}, uncertain_closes{};
    std::uint64_t graceful_leaves{}, forced_closes{}, leave_timeouts{}, protocol_errors{};
    std::uint64_t joined_sent{}, roster_sent{}, lost_sent{}, failed_sent{}, closed_sent{};
    std::uint64_t deliver_ok{}, deliver_stale{}, deliver_rejected{}, late_results_suppressed{};
    std::uint64_t rejected_peers{};          // Sum of LAN peer refusals over all sessions.
    std::uint64_t profiles_refused{};        // I1: sessions refused for an unsupported server profile.
    std::uint64_t start_failure_records{};   // Failed startup attempts recorded (create + start + configuration).
    // Stage 4C.3B lobby dry run (owner side).
    std::uint64_t lobby_dequeued{}, lobby_translated{}, lobby_rejected{}, lobby_stale_generation{};
    std::uint64_t lobby_stale_peer{}, lobby_not_joined{}, lobby_flushed{};
    std::uint64_t lobby_mode_suppressed{}, lobby_eligibility_suppressed{}, lobby_routing_refused{}, lobby_submitted{}, lobby_expired{};
    // Stage 4E.3: request-correlated 0x6005 (section 36).
    std::uint64_t lobby_identify_requests{}, lobby_identify_answered{}, lobby_identify_suppressed{};
    // Stage 4C.3C receive-only (owner side). Identity: lobby_rx_bridge == lobby_rx_enqueued +
    // lobby_rx_no_peer + lobby_rx_udp_closed + lobby_rx_queue_full + lobby_rx_rejected +
    // lobby_rx_card, where lobby_rx_bridge counts every receive_lobby call that returned a
    // datagram-level outcome (translated or consumed rejection). flush_lobby's inbound flushes count in
    // lobby_in_flushed; the delivery hook counts its own closed-state flushes.
    std::uint64_t lobby_rx_bridge{}, lobby_rx_enqueued{}, lobby_rx_no_peer{}, lobby_rx_udp_closed{};
    std::uint64_t lobby_rx_queue_full{}, lobby_rx_rejected{}, lobby_in_flushed{};
    std::uint64_t udp_opens{}, udp_open_failures{}, udp_graceful_closes{}, udp_forced_closes{};
    std::uint64_t udp_uncertain_closes{};
    // Stage 4D.2C QuestNet gameplay (owner side).
    std::uint64_t gameplay_tx_dequeued{}, gameplay_tx_stale{}, gameplay_tx_expired{}, gameplay_tx_sent{}, gameplay_tx_filtered{}, gameplay_tx_failed{}, gameplay_tx_flushed{};
    std::uint64_t gameplay_rx_enqueued{}, gameplay_rx_no_peer{}, gameplay_rx_closed{}, gameplay_rx_rejected{};
    std::uint64_t quest_participants{};      // Stage 4E.2: Session indexed-roster count (0 = none this generation).
    // Phase 2 decision diagnostics, current PRO session: forwarded peer vectors toward the native game
    // and their entries 5 (departed) and 6 (failed). Read in the gameplay filter; bytes unchanged.
    std::uint64_t vectors_to_native{}, vector_departed_to_native{}, vector_failed_to_native{};
    std::uint64_t stream_opens{}, stream_listens{}, stream_connected{}, stream_accepted{}, stream_broken{}, stream_closed{}, stream_errors{}, stream_remote_closed{};
    // Stage 4E.4: how each connected stream ended, indexed by PtpTermination (first cause wins);
    // stream_end_removed counts connections the transport discarded before the owner saw them
    // (PRO departure, membership end). stream_last_* hold the most recent classified end.
    std::array<std::uint64_t, 12> stream_terminations{};
    std::uint64_t stream_end_removed{}, stream_peer_reset_closed{}, stream_last_termination{}, stream_last_error{};
    // Phase 2 liveness contract: remote-closed ends whose cause was not the peer's own EOF/reset
    // (path error, write timeout, transport discard) while the peer was still a PRO member.
    std::uint64_t stream_member_closed{};
    std::uint64_t local_auto_selected{};   // Sessions whose local address was chosen automatically.
    std::uint64_t stream_out_bytes{}, stream_in_bytes{};
    std::uint64_t barrier_attempts{}, barrier_activated{}, barrier_failures{}, barrier_restarts{};
    std::uint64_t barrier_socket_calls{}, barrier_socket_discarded{}, barrier_staged_discarded{};
    // Stage 4D.3E.2C Guild Card relay (bidirectional only). lobby_rx_card counts received
    // records the relay took (it joins the lobby_rx_bridge identity). card_tx/card_rx count relay
    // outputs submitted to PSP / admitted to the game; card_stale and card_no_peer refused ones.
    std::uint64_t lobby_rx_card{}, card_tx{}, card_rx{}, card_rx_refused{}, card_stale{}, card_no_peer{};
    GuildCardRelayStats guild_card{};
    StartFailure last_start_failure{};       // The most recent one.
    // I4 relay transport: sessions started with a relay profile, and the current (or last) relay
    // backend's counters and path. Diagnostics only; relay state never changes membership.
    std::uint64_t relay_sessions{};
    RelayIoStats relay{};
    // I5 host-name resolution (relay profiles with a host name; one lookup per session start).
    // resolve_refused: the name resolved to an address the internet policy refuses. The last_*
    // values describe the most recent finished lookup. No name or address is recorded.
    std::uint64_t resolve_started{}, resolve_resolved{}, resolve_failed{}, resolve_refused{}, resolve_timeouts{};
    std::uint64_t resolve_cancelled{}, resolve_unavailable{};
    std::uint64_t resolve_last_ms{}, resolve_last_count{};
    int resolve_last_error{};
};
struct ReceiveTransportAccounting {
    std::uint64_t native_generation{};
    std::uint64_t barrier_raw{}, barrier_staged{}, lobby_consumed{};
    PdpSocketStats io{}; PdpBridgeStats bridge{}; PdpStats staging{};
};
struct OwnerView {
    ReceiveTransportAccounting receive_accounting{};
    OwnerPhase phase{OwnerPhase::idle};
    std::uint64_t active_generation{};       // 0 when no session holds resources.
    std::uint64_t pending_generation{};      // 0 when no extracted join is waiting.
    std::uint64_t uncertain_generation{};    // 0 unless a closure is uncertain (never cleared).
    std::size_t inherited_unretired{};       // Handed-out slots present when this owner attached.
    std::uint64_t unknown_generation{};      // Last leave for a generation this owner never held.
    bool socket_present{}, leave_requested{}, joined{};
    bool lobby_dry_run{};                    // The active session translates outbound lobby datagrams.
    bool udp_data_plane{};                   // A PDP data plane exists (receive-only in 4C.3C).
    bool udp_bridge_open{};                  // Stage 4C.3C: the receive bridge is bound in the active generation.
    bool udp_receive_ready{};
    ReceiveToken udp_receive_token{};         // Readiness is meaningful only for this exact published context.
    ControlSocketView socket{};              // Current (or retained uncertain) ControlSocket.
    SessionHealth health{};
};

class BackendOwner {
public:
    static Status create(Adapter& adapter, Clock& clock, const OwnerEnvironment& environment,
                         const OwnerOptions& options, std::unique_ptr<BackendOwner>& out) noexcept;
    ~BackendOwner();
    BackendOwner(const BackendOwner&) = delete; BackendOwner& operator=(const BackendOwner&) = delete;

    // One bounded iteration: take commands, drive the session, revalidate/start a pending join.
    // Returns true while work is in progress (a pending join or a resource-owning session).
    bool step() noexcept;
    // Bounded, idempotent: drops a pending join (failed), force-closes the active session and
    // delivers its truthful terminal result (closed/failed on confirmed close, lost if uncertain).
    void shutdown() noexcept;
    OwnerView view() const noexcept;
    OwnerStats stats() const noexcept { return stats_; }

private:
    struct Pending {
        std::uint64_t generation{}; RoomSelection room{};
        // I5: the server host lookup for this join (relay profile with a host name). No resource
        // is held while it runs; the join stays pending and can be withdrawn at any step.
        std::uint64_t ticket{}; std::uint64_t resolve_started{};
        std::optional<Ipv4Address> resolved{};
    };
    struct Active {
        std::uint64_t generation{};
        bool login_issued{}, login_done{}, join_issued{}, joined{}, leave_requested{}, leave_issued{};
        std::uint64_t leave_started{};
        bool lobby_dry_run{};
        bool lobby_receive{};                // Stage 4C.3C: this session owns the receive-only bridge.
        bool udp_opened{};                   // The PdpBridge bound its endpoints in this generation.
    };
    BackendOwner(Adapter& adapter, Clock& clock, const OwnerEnvironment& environment, const OwnerOptions& options) noexcept;
    std::uint64_t now() noexcept;
    void handle(const Command& command, std::uint64_t now) noexcept;
    void request_leave(std::uint64_t now) noexcept;
    void drive(std::uint64_t now) noexcept;
    void drain_events() noexcept;
    void issue_operations(std::uint64_t now) noexcept;
    void settle() noexcept;
    void start_pending(std::uint64_t now) noexcept;
    bool resolve_pending(std::uint64_t now) noexcept;   // I5: true when the join may start now.
    void fail_resolution(Status status, int error) noexcept;
    void cancel_resolution() noexcept;                  // Abandons the pending join's lookup, if any.
    void force_close() noexcept;
    void protocol_error() noexcept;
    void deliver(ResultKind kind, std::uint64_t generation, const PeerSnapshot* roster = nullptr) noexcept;
    void retire_socket() noexcept;
    void note_start_failure(std::uint64_t generation, StartOperation operation, Status status, int error) noexcept;
    StartFailure classify_start_failure(std::uint64_t generation, Status returned) const noexcept;
    bool blocked() const noexcept { return uncertain_ != 0 || inherited_ != 0 || unknown_ != 0; }

    Adapter& adapter_; Clock& clock_;
    ControlSocketSyscalls& calls_; LocalInterfaceSource* interfaces_; HostResolver& resolver_;
    SendFidelity* send_fidelity_{};
    ReceiveFidelity* fidelity_;
    std::unique_ptr<LobbyReceiveEvidence> fidelity_input_;
    OutboundLobbyQueue* lobby_outbound_; InboundLobbyQueue* lobby_inbound_; LobbyTap* lobby_tap_;
    LobbyUdpMode lobby_mode_; PdpSocketSyscalls* udp_calls_;
    void process_lobby() noexcept;
    void submit_lobby(const OutboundLobbyEntry& entry, bool transmit) noexcept;
    void dispatch_card(const ReceiveContext& context) noexcept;
    void sync_identify_stats() noexcept;
    static bool stream_peer_member(const SessionSnapshot& snap, const NativePeerAlias& peer) noexcept;
    void note_stream_end(const PtpConnectionView& view) noexcept;
    void end_stream(const SessionSnapshot& snap, const StreamSlotView& slot, const PtpConnectionView* view, bool local_fault) noexcept;
    GuildCardRelay card_relay_;
    IdentifyReplyGate identify_gate_;
    std::vector<GuildCardAction> card_actions_;
    void service_sends() noexcept;
    void process_gameplay() noexcept;
    void receive_gameplay(const ReceiveContext& context, std::uint64_t core_generation) noexcept;
    void service_streams() noexcept;
    void close_streams() noexcept;
    void retire_data_plane() noexcept;
    bool questnet_{};
    OutboundLobbyQueue* gameplay_outbound_{}; NativeStreamSlots* streams_{}; PtpSocketSyscalls* tcp_calls_{};
    std::unique_ptr<PtpSocketIo> ptp_io_;
    std::unique_ptr<RelayIo> relay_io_;            // I4: the relay data plane (both kinds) for a relay session.
    bool relay_session_{};                         // The active (or last) session uses the relay profile.
    PdpDatagramIo* datagram_io() const noexcept {
        return relay_io_ ? static_cast<PdpDatagramIo*>(relay_io_.get()) : static_cast<PdpDatagramIo*>(lobby_io_.get());
    }
    std::unique_ptr<DataSocketIo> data_io_;
    std::unique_ptr<PtpBridge> ptp_bridge_;
    struct StreamLink { int slot{-1}; std::uint64_t incarnation{}; TransportHandle handle{}, listener{}; bool connected{}, failed{}; };
    std::array<std::optional<StreamLink>, kStreamSlots> links_{};
    std::unique_ptr<SendPermit> send_permit_;
    ReceiveTransportAccounting receive_accounting() const noexcept;
    ReceiveTransportAccounting retired_receive_accounting_{};
    std::uint64_t session_barrier_raw_base_{}, session_barrier_staged_base_{}, session_lobby_base_{};
    void pump_receive(std::uint64_t now) noexcept;
    void fail_receive_transport() noexcept;
    bool close_udp_bridge(bool graceful) noexcept;
    void flush_lobby() noexcept;
    OwnerOptions options_;
    std::unique_ptr<ControlSocket> socket_;
    std::unique_ptr<PdpSocketIo> lobby_io_;        // Stage 4C.3C data plane (owner-owned).
    std::unique_ptr<PdpBridge> lobby_bridge_;     // Receive-only or native-permit bridge.
    ReceiveContext receive_context_{};
    bool receive_context_present_{}, barrier_active_{};
    std::uint64_t barrier_started_{};
    std::size_t barrier_remaining_{256};
    PdpReceiveBarrier barrier_{};
    std::optional<Pending> pending_;
    std::optional<Active> active_;
    std::uint64_t uncertain_{};             // Generation whose closure is uncertain (sticky).
    std::size_t inherited_{};               // Unretired obligations found at attach (sticky block).
    std::uint64_t unknown_{};               // Unaccounted leave obligation (sticky block).
    std::uint64_t last_now_{};
    bool shut_down_{}, attached_{};
    OwnerStats stats_{};
};

struct OwnerThreadOptions {
    std::uint64_t busy_interval_ms{10};     // Re-check cadence while a join/session is in progress.
    std::uint64_t idle_interval_ms{100};    // Fallback cadence while idle; wake() is immediate.
};
// Owns one BackendOwner and one worker thread. Thread-safe: wake(), stop(), view(), stats().
// stop() joins the worker (std::thread::join has no timeout). It returns after the current owner
// iteration plus shutdown, which is short as long as the OS seams behave as non-blocking calls
// (zero-timeout poll, nonblocking send/recv, close); it is not an unconditional wall-clock bound.
// stop() must not be called from the worker itself, and the OwnerThread must not be destroyed on
// its worker. The thread is never detached, so it can never outlive what it borrows (adapter,
// clock, seams), which must all outlive the OwnerThread.
class OwnerThread {
public:
    static Status create(Adapter& adapter, Clock& clock, const OwnerEnvironment& environment,
                         const OwnerOptions& options, const OwnerThreadOptions& thread_options,
                         std::unique_ptr<OwnerThread>& out) noexcept;
    ~OwnerThread();
    OwnerThread(const OwnerThread&) = delete; OwnerThread& operator=(const OwnerThread&) = delete;
    Status start() noexcept;   // invalid_state if already started or stopped; resource_exhausted if no thread.
    void wake() noexcept;      // Never blocks on the owner; coalesces.
    Status stop() noexcept;    // Idempotent; invalid_state when called on the worker thread.
    bool running() const noexcept;
    OwnerView view() const noexcept;
    OwnerStats stats() const noexcept;
private:
    explicit OwnerThread(std::unique_ptr<BackendOwner> owner, const OwnerThreadOptions& options) noexcept;
    void run() noexcept;
    void publish() noexcept;
    std::unique_ptr<BackendOwner> owner_;
    OwnerThreadOptions options_;
    mutable std::mutex mutex_;              // Guards the flags and published snapshots only.
    std::condition_variable cv_;
    bool started_{}, stop_requested_{}, woken_{}, finished_{};
    std::thread::id worker_id_{};
    OwnerView view_{}; OwnerStats stats_{};
    std::mutex join_mutex_;                 // Serializes concurrent stop() callers.
    std::thread worker_;
};
} // namespace mhnet::native
