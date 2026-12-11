#pragma once
// Stage 4C.2.1 portable native adapter core. It owns the game-facing GameCenterSupport state in
// MHNet mode and talks to the MHNet owner (4C.2.2 BackendOwner, native_owner.hpp) only through a bounded,
// non-droppable retirement ledger and generation-tagged results. No sockets, threads, GameKit,
// UDP or gameplay transport here.
//
// Locking: state_mutex_ protects all adapter state. No callback (configuration source, clock)
// and no I/O ever runs while holding it. Receive transactions may take one queue leaf lock
// (state -> queue); queues never call Adapter. init_mutex_ only serializes the single configuration
// load at the first authenticatePlayer.
//
// Owner contract (4C.2.2), see STAGE4C2_1_NATIVE_ADAPTER.md §7:
//  * take_command() yields leave{gen} (owed cleanup) before join{gen}. A join is handed out at
//    most once. A join cancelled before it was taken is withdrawn and never handed out.
//  * For every join it has taken, the owner delivers exactly one terminal result:
//      failed{gen}  the join did not complete and every resource for gen is already released;
//      closed{gen}  every resource for gen (sockets, PRO membership) is confirmed released.
//    Only a terminal result frees the ledger slot ("confirmed retirement").
//  * lost{gen}: a joining or joined session failed but resources are still held. The adapter
//    then owes leave{gen}; the owner must finish with closed{gen}.
//  * joined/roster for a generation that is no longer current are ignored for the game, but the
//    slot stays owed until its terminal result, so no backend resource can leak.
//  * MANDATORY single real backend: at most one resource-owning PRO session; no new connection
//    until the previous generation is confirmed retired (never while closure is uncertain); an
//    extracted join that expired or was cancelled meanwhile is not started; never fabricate a
//    terminal result. The ledger itself may issue join{B} before closed{A} arrives.
#include "mhnet/native_config.hpp"
#include "mhnet/identity.hpp"
#include "mhnet/native_presence.hpp"
#include "mhnet/hunter_diagnostic.hpp"
#include "mhnet/transport_types.hpp"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace mhnet { struct LobbyReceiveEvidence; class PdpBridge; class PdpSocketIo; class PdpDatagramIo; class RelayIo; }
namespace mhnet::native {
// gcMatchingInfo = {gcPersonInfo [16c] x4; unsigned int count} (CONFIRMED type encoding
// ^{gcMatchingInfo=[4{gcPersonInfo=[16c]}]I}; getMatchPlayers: copies 0x44 bytes).
struct PersonInfo { char name[16]; };
struct MatchingInfo { PersonInfo persons[4]; std::uint32_t count; };
static_assert(sizeof(PersonInfo) == 16, "gcPersonInfo layout");
static_assert(sizeof(MatchingInfo) == 68, "gcMatchingInfo layout (getMatchPlayers copies 0x44 bytes)");
static_assert(offsetof(MatchingInfo, count) == 64, "gcMatchingInfo count offset");

enum class BackendMode : std::uint8_t { undecided, pass_through, mhnet };
enum class AttemptState : std::uint8_t { idle, refused, pending, joined_waiting, matched, failed };

// Game-facing values (CONFIRMED in Stages 3B/4C.1C).
inline constexpr int kFlagPending = 0, kFlagSuccess = 2, kFlagFailure = -1, kFlagCancelled = -2;
inline constexpr int kUpdateOk = 0, kUpdateOffline = -1, kUpdateForcedDisconnect = -10000;
inline constexpr int kUpdateConnectionLost = 10000;   // §34: original lost-connectivity code (persistent).
inline constexpr int kProcStart = 1, kProcRestart = 18, kProcCancel = 29;
inline constexpr std::uint64_t kMatchmakingDeadlineMs = 15000;   // 15,000,000 us (states 3/4)

// Unsupported gameplay TCP in MHNet mode: the original "not available" values (Stage 4C.2 plan
// §2). Out-parameters are never touched.
inline constexpr int kTcpOpenUnavailable = -1, kTcpListenUnavailable = -1;
inline constexpr int kTcpConnectUnavailable = -2, kTcpAcceptUnavailable = -2;
inline constexpr int kTcpSendUnavailable = -1, kTcpRecvUnavailable = -1;

enum class CommandKind : std::uint8_t { join, leave };
struct Command {
    CommandKind kind{CommandKind::join};
    std::uint64_t generation{};
    RoomSelection room{};          // join only
};
enum class ResultKind : std::uint8_t { joined, roster, lost, failed, closed };
struct BackendResult {
    ResultKind kind{ResultKind::joined};
    std::uint64_t generation{};
    std::array<MacAddress, kMaxPeers - 1> remotes{};   // Admitted remote members, join order.
    std::size_t remote_count{};
    Status status{Status::ok};                          // lost/failed: reason (diagnostic only)
    MembershipGeneration core_generation{};
    std::uint64_t routing_revision{};
    SimResource lobby_resource{};
    std::array<Ipv4Address, kMaxPeers - 1> remote_ipv4{};
    // I4 relay: members are routed by MAC and their PRO tokens may coincide (one NAT, no
    // relay_only); the frozen-route checks then compare MACs only.
    bool route_by_mac{};
};

class ConfigSource {
public:
    virtual ~ConfigSource() = default;
    virtual ConfigStatus load(NativeConfig& out) = 0;   // May throw; treated as io_error.
};
class Clock {
public:
    virtual ~Clock() = default;
    virtual std::uint64_t now_ms() noexcept = 0;   // Monotonic.
};

// Phase 2 membership projection: the original callers of deletePlayer: (the facade 0x100457120 has
// exactly three, V): QuestNet status 6 (100008018), the hall roster timeout (100228EE0) and the quest
// loop (1002C1E54). Classified from the facade's return address by the hook.
enum class DeleteCaller : std::uint8_t { unknown, quest_status, hall_timeout, quest_loop };
inline constexpr std::size_t kDeleteCallers = 4;
const char* delete_caller_name(DeleteCaller caller) noexcept;
// What MHNet did with a game deletion. The GameKit roster is a projection of PRO membership: a
// listed peer is removed only by PRO (roster result) or after the peer itself announced its hall
// departure (0x6205) in its current incarnation.
enum class DeleteOutcome : std::uint8_t { invalid, not_listed, kept_member, honored_departure };
const char* delete_outcome_name(DeleteOutcome outcome) noexcept;
struct DeleteDecision {
    DeleteCaller caller{DeleteCaller::unknown}; DeleteOutcome outcome{DeleteOutcome::invalid};
    MacAddress mac{}; bool decoded{}; std::uint32_t roster_count{};
    std::uint32_t slot{};   // Roster index the alias held (1..3); 0 when not listed. Logged instead of the MAC.
};

struct AdapterStats {
    std::uint64_t presence_refreshes{};
    std::array<std::uint64_t, kDeleteCallers> deletes_kept{};   // Listed PRO members kept, per caller.
    std::uint64_t deletes_honored{}, deletes_not_listed{};
    std::uint64_t presence_carried{};   // Stage 4D.3C: membership-only roster changes that kept survivor presence.
    std::uint64_t joins_issued{}, leaves_issued{}, joins_withdrawn{}, retirements{}, ledger_full{};
    std::uint64_t results_accepted{}, results_stale{}, results_rejected{}, config_loads{};
    std::uint64_t attempts{}, refusals{}, deadline_failures{}, udp_dropped{}, tcp_unsupported{};
    std::uint64_t roster_reads{}, roster_reads_outside_session{};
    std::uint64_t connection_losses{}, connection_lost_reports{};   // §34.
    std::uint64_t identity_preserved{};   // §33: local alias kept in entry 0 across a session loss.
    std::uint64_t refusals_disabled{};     // Hall entries refused after permanent backend shutdown.
};

enum class SlotState : std::uint8_t { free, queued, taken, retire_requested, leave_sent };

// Stage 4C.3B: identifies a lobby datagram's peer at the moment it was queued. `incarnation`
// changes every time a MAC (re-)enters the backend roster, so a departed and re-admitted peer
// never receives, or is credited with, a datagram queued for its previous incarnation.
struct PeerTicket {
    std::uint64_t generation{};
    std::uint32_t incarnation{};       // 0 for broadcast.
    MacAddress mac{};
    bool broadcast{};
};
struct LedgerEntry { std::uint64_t generation{}; SlotState state{SlotState::free}; RoomSelection room{}; };

class InboundLobbyQueue;
class OutboundLobbyQueue;
enum class OutboundAdmission : std::uint8_t { ok, unmatched, invalid, full, closed, too_large };
class NativeReceiveStats;
struct ReceiveLedgerSnapshot;
struct ReceiveFidelity;
struct FidelityReceipt;
struct FidelityRecord;
struct ReceiveAdmissionSnapshot { std::uint64_t attempts{}, admitted{}, closed_pending{}, stale{}, full{}, invalid{}; };
enum class InboundPush : std::uint8_t;
// Native lifetime identity, deliberately distinct from the core membership generation.
struct ReceiveToken {
    std::uint64_t generation{}, epoch{}, revision{};
};
inline bool same_receive_token(ReceiveToken a, ReceiveToken b) noexcept {
    return a.generation == b.generation && a.epoch == b.epoch && a.revision == b.revision;
}
struct ReceiveContext {
    ReceiveToken token{};
    std::array<PeerTicket, kMaxPeers - 1> peers{};
    std::size_t count{};
};
struct UdpCloseResult { int references{}; std::size_t flushed{}; };

// Bounded admission identity. Broadcast recipients and endpoints are frozen under Adapter lock.
struct OutboundStamp {
    ReceiveToken lifetime{};
    MembershipGeneration core_generation{};
    std::uint64_t routing_revision{};
    SimResource resource{};
    std::array<PeerTicket, kMaxPeers - 1> peers{};
    std::array<Ipv4Address, kMaxPeers - 1> ipv4{};
    std::size_t count{};
};
// Prepared outside Adapter synchronization, committed under it, consumed exactly once by io.
// No public setters/copying: callers cannot mint or alter a committed payload/destination.
class Adapter;
class SendPermit {
public:
    SendPermit() = default;
    SendPermit(const SendPermit&) = delete;
    SendPermit& operator=(const SendPermit&) = delete;
private:
    friend class Adapter;
    friend class mhnet::PdpBridge;
    friend class mhnet::PdpSocketIo;
    friend class mhnet::RelayIo;
    OutboundStamp stamp_{};
    PeerTicket peer_{};
    TransportOperation operation_{};
    TransportEndpoint remote_{};
    SimResource resource_{};
    std::size_t size_{};
    std::array<std::uint8_t, 8192> bytes_{};
    Adapter* issuer_{};
    const mhnet::PdpDatagramIo* socket_owner_{};
    bool prepared_{}, committed_{}, consumed_{};
};


class Adapter {
public:
    // One active attempt plus up to three attempts awaiting confirmed retirement. A hall entry
    // that finds no free slot is refused (first flag -1): cleanup is never dropped.
    static constexpr std::size_t kLedgerCapacity = 4;
    Adapter(ConfigSource& config, Clock& clock) noexcept;
    Adapter(const Adapter&) = delete; Adapter& operator=(const Adapter&) = delete;

    // ---- Mode (decided exactly once, at the first authenticatePlayer) ----
    BackendMode mode() const noexcept { return static_cast<BackendMode>(mode_.load()); }
    ConfigStatus config_status() const;
    // Hook policy. Before the first authenticatePlayer: original. While that call is loading
    // the configuration: waits for the decision (never a temporary pass-through).
    bool forward_to_original() const;

    // ---- Game-facing selectors (meaningful in MHNet mode; hooks forward otherwise) ----
    void authenticate_player();
    bool authenticated() const;
    bool is_authenticate_player() const;
    void set_player_group(std::uint32_t group);
    bool apply_idle_settings(const NativeConfig& settings); // No active/pending generation.
    void set_match_online(bool online);
    bool match_online() const;
    void set_match_proc(int proc);
    void set_first_match_making_flg(int flag);
    int is_first_match_making() const;
    int update();
    int match_making(int mode);          // Only reached from the original update: inert.
    void match_additional();             // Only reached from the original update: inert.
    void init_match_making();
    void match_end();
    void match_cancel();
    void disconnect();                   // Only reached from the original state machine: inert.
    void set_force_disconnect_flg(bool value);
    void get_match_players(MatchingInfo* out);
    // A game decision, never a membership change for a listed PRO member (see DeleteOutcome).
    DeleteDecision delete_player(const char* name16, DeleteCaller caller = DeleteCaller::unknown);
    void observe_presence(HunterRecord&) noexcept; // Diagnostic try-lock; never changes state.
    void presence_tick(const PresenceTick& game); // Once per original LobbyNet update, not per arbitrary selector call.
    void delete_all_player_person();
    bool matching_flg() const;
    int udp_open();
    int udp_close();
    std::uint32_t udp_open_count() const;   // Stage 4C.3C: native delivery eligibility gate.
    // 4C.3C.1A: configured once before the owner starts. Borrowed queue outlives Adapter use.
    void configure_receive(InboundLobbyQueue& queue, ReceiveFidelity* fidelity = nullptr);
    void fidelity_tick(std::uint64_t now);
    UdpCloseResult close_udp_transaction();
    bool receive_request(ReceiveContext& out) const;
    bool acknowledge_receive(const ReceiveContext& context, std::uint64_t fidelity_now = 0);
    bool receive_ready(const ReceiveContext& context) const;
    InboundPush admit_receive(const ReceiveContext& context, const PeerTicket& source,
                             std::uint16_t port, bool critical, const std::uint8_t* bytes, std::size_t size,
                             const mhnet::LobbyReceiveEvidence* evidence = nullptr, std::uint64_t now = 0);
    int deliver_receive(InboundLobbyQueue& queue, void* buffer, int max_length,
                        char* sender, unsigned short* port, NativeReceiveStats& stats, FidelityReceipt* receipt = nullptr);
    std::size_t flush_receive();
    std::uint64_t receive_flushed() const;
    ReceiveLedgerSnapshot receive_ledger(const NativeReceiveStats& stats) const;
    void configure_outbound(OutboundLobbyQueue& queue, LobbyUdpMode effective);
    OutboundAdmission admit_outbound(const MacAddress& destination, const std::uint8_t*, std::size_t, std::uint64_t now,
                                     std::uint16_t port = 10000);
    // Stage 4D.2C: separate bounded queue for QuestNet gameplay datagrams (port 20001), so gameplay
    // volume can never displace lobby datagrams. Without it, port 20001 admission is refused.
    void configure_gameplay_outbound(OutboundLobbyQueue& queue) noexcept;
    bool outbound_valid(const OutboundStamp&) const;
    bool commit_send(SendPermit&);
    void settle_send(SendPermit&);
    int send_udp(std::size_t length);    // 4C.2.1: accepted and dropped (no UDP transport).
    int receive_udp() const;             // 4C.2.1: nothing to deliver (0 -> WOULD_BLOCK).
    // Unsupported gameplay TCP (never touch out-parameters).
    int tcp_open(); int tcp_listen(); int tcp_connect(); int tcp_accept();
    int tcp_send(); int tcp_recv(); void tcp_close();

    // ---- Backend side (MHNet owner, 4C.2.2) ----
    // Enforces the deadline first; then leave (owed cleanup) before join; false if none.
    bool take_command(Command& out);
    Status deliver(const BackendResult& result);
    // Stage 4C.2.2 revalidation immediately before an extracted join is started: true only while
    // that join is still the current, pending, unexpired attempt (deadline applied first). A false
    // answer is final for that generation: it is never wanted again.
    bool join_wanted(std::uint64_t generation);
    // Stage 4C.2.2 process-lifetime backend ownership: at most one backend owner is ever attached
    // to an adapter (the adapter is a process-lifetime object in 4C.2.3). A second attach, also
    // after the first owner detached, is refused (invalid_state), so no replacement owner can
    // bypass an uncertain closure or a permanent shutdown. `unretired` reports slots already
    // handed out (taken/retire_requested/leave_sent) whose retirement nobody can vouch for.
    Status attach_backend(std::size_t& unretired);
    void detach_backend();
    bool backend_attached() const;
    // Stage 4C.2.3 permanent shutdown: every later hall entry (setMatchProc 1/18) is refused at
    // once (first flag -1) and no join is queued or issued. An active attempt fails like a
    // deadline (its taken slot stays owed: retirement is never fabricated). Irreversible.
    void disable_backend();
    bool backend_disabled() const;

    // ---- Introspection for tests and diagnostics ----
    AttemptState attempt_state() const;
    std::uint64_t generation() const;
    AdapterStats stats() const;
    NativeConfig config() const;
    std::array<LedgerEntry, kLedgerCapacity> ledger() const;
    std::size_t outstanding() const;     // Slots not yet confirmed retired.
    std::uint32_t roster_count() const;  // Diagnostics only: not counted as a game roster read.

    // ---- Stage 4C.3B lobby peer validation (backend roster, not the game's edits) ----
    // A ticket for an admitted remote of the current matched session, from its native alias.
    bool resolve_peer(const NativePeerAlias& alias, PeerTicket& out) const;
    bool resolve_peer(const MacAddress& mac, PeerTicket& out) const;
    // A broadcast ticket for the current matched session.
    bool broadcast_ticket(PeerTicket& out) const;
    // True while the ticket's generation is the current matched session and (unicast) the peer
    // is still admitted with the same incarnation.
    bool ticket_valid(const PeerTicket& ticket) const;

private:
    bool active_locked() const;
    LedgerEntry* slot_locked(std::uint64_t generation);
    void retire_locked(std::uint64_t generation);      // Owe cleanup or withdraw a queued join.
    void end_attempt_locked();
    void reset_game_state_locked();                    // initMatchMaking values.
    void clear_roster_locked();
    bool publish_locked(const BackendResult& r);
    void check_deadline_locked(std::uint64_t now);
    void session_lost_locked();
    bool ticket_valid_locked(const PeerTicket& ticket) const;
    bool receive_eligible_locked() const;
    bool outbound_valid_locked(const OutboundStamp&) const;
    ReceiveToken receive_token_locked() const;
    void invalidate_receive_locked();
    void fidelity_activate_locked(const ReceiveContext&, std::uint64_t now);
    void advance_udp_epoch_locked();
    bool erase_player_locked(const char* name16);
    void presence_receive_locked(const PeerTicket&, const std::uint8_t*, std::size_t, std::uint64_t, bool);
    struct PresencePeer {
        PeerTicket ticket{}; ReceiveToken lifetime{}; std::uint64_t received_ms{};
        std::uint32_t sequence{}; std::uint16_t transaction{}; bool sequence_seen{};
        unsigned silent_ticks{kPresenceTimeoutTicks};
        bool pending{}, credited{}, departed{}, retired{};   // Diagnostics, and the departure tombstone.
    };
    std::array<PresencePeer,kMaxPeers-1> presence_{};
    bool presence_carried_{};   // Stage 4D.3C: survivor credit carried across a membership-only change, until re-acknowledged.

    ConfigSource& config_source_; Clock& clock_;
    // Single-flight initialization.
    mutable std::mutex init_mutex_;
    std::atomic<std::uint8_t> mode_{static_cast<std::uint8_t>(BackendMode::undecided)};
    std::atomic<bool> resolving_{false};
    mutable std::mutex state_mutex_;
    ConfigStatus config_status_{ConfigStatus::missing};
    NativeConfig config_{};
    NativePeerAlias local_alias_{};
    // Game-visible state (mirrors the original ivars' value semantics).
    bool online_{}, force_flag_{};
    bool connection_lost_{};              // §34: established session lost; 10000 until the game's reset.
    int proc_{}, first_flag_{};
    std::uint32_t group_{};
    MatchingInfo roster_{};
    int udp_refs_{};
    ReceiveAdmissionSnapshot receive_admission_{};
    InboundLobbyQueue* receive_queue_{};
    OutboundLobbyQueue* outbound_queue_{};
    OutboundLobbyQueue* gameplay_queue_{};
    LobbyUdpMode outbound_mode_{LobbyUdpMode::disabled};
    MembershipGeneration core_generation_{};
    std::uint64_t routing_revision_{};
    SimResource lobby_resource_{};
    std::array<Ipv4Address, kMaxPeers - 1> remote_ipv4_{};
    bool route_by_mac_{};
    SendPermit* in_flight_{};
    ReceiveFidelity* fidelity_{}; // Borrowed process-lifetime diagnostic; state mutations use state_mutex_.
    std::uint64_t udp_epoch_{}, receive_revision_{}, receive_flushed_{};
    bool receive_acknowledged_{}, receive_exhausted_{};
    std::uint64_t forced_generation_{};   // One-shot -10000 owed to exactly this generation.
    std::uint64_t cancelled_generation_{}; // Retired by the cancel wrapper (proc 29).
    // Attempt.
    AttemptState attempt_{AttemptState::idle};
    std::uint64_t generation_{};
    std::uint64_t started_ms_{};
    bool session_active_{};               // From join success until reset: alias in entry 0.
    struct BackendPeer { MacAddress mac{}; std::uint32_t incarnation{}; };
    std::array<BackendPeer, kMaxPeers - 1> backend_peers_{};   // Admitted remotes (last published).
    std::size_t backend_peer_count_{};
    std::uint32_t next_incarnation_{};
    std::array<LedgerEntry, kLedgerCapacity> ledger_{};
    bool backend_attached_{}, backend_ever_attached_{}, backend_disabled_{};
    mutable AdapterStats stats_{};
};
} // namespace mhnet::native
