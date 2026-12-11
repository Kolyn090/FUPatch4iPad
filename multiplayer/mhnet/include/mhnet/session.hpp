#pragma once
#include "mhnet/lobby_receive_evidence.hpp"
#include "mhnet/pro_control.hpp"
#include "mhnet/pdp_transport.hpp"
#include "mhnet/ptp_transport.hpp"
#include "mhnet/gameplay_filter.hpp"
#include "mhnet/lobby_codec.hpp"
#include "mhnet/gameplay_framer.hpp"
#include "mhnet/lan_policy.hpp"
#include "mhnet/internet_policy.hpp"
#include <optional>

namespace mhnet {
enum class SessionLayer : std::uint8_t { none, configuration, control, membership, pdp, ptp, codec, lifecycle, diagnostic };
enum class SessionPeerReadiness : std::uint8_t { not_joined, local_only, awaiting_transports, simulated_transports_ready };
enum class SessionAction : std::uint8_t { transport, login, scan, join, leave, write, reset };
enum class SessionPeerChange : std::uint8_t { connected, removed };
struct SessionConfiguration {
    PeerConfig local{};
    ProductIdentifier product{kInitialProduct};
    TransportEndpoint server{{}, 27312}; // Numeric IPv4; I5 host names are resolved by the owner first.
    RoomSelection room{kInitialProduct, RoomFamily::q, 0};
    ProControlOptions control{}; PdpOptions pdp{}; PtpOptions ptp{};
    std::size_t events{128}, diagnostics{64}; // Hard ceilings 256 / 128; event minimum 8.
    bool synthetic_transport_io{}; // Explicit fixture I/O, never a title forwarding permission.
    // Stage 4B.5/4B.6 opt-in, default off: experimental minimum Gathering Hall lobby schemas.
    // Never enabled implicitly by joining; grants no gameplay (port 20001) translation.
    bool experimental_hall{};
    // Stage 4D.2C opt-in, default off: QuestNet gameplay on PTP and PDP 20001. Only frames and
    // records accepted by gameplay_filter (verified compatible subset, subtype-10 translation)
    // are carried; everything else is removed. Requires experimental_hall.
    bool questnet_gameplay{};
    // Stage 4C.2.0 opt-in, default absent (loopback-only owners). When present, the server and
    // local identity address must match it and PRO peers outside its allowlist are not admitted.
    std::optional<LanPolicy> lan{};
    // I4 opt-in, default off: the TCP relay transport (aemu_postoffice). Peers are identified and
    // routed by MAC (PeerIdentity::mac); a PRO address is an opaque token, never a transport
    // address, and may be a relay_only synthetic id or a public address several members share.
    // Requires the relay transport profile on both pdp and ptp. Membership stays PRO's alone.
    bool relay{};
    // I5: the address policy of a relay session, required with `relay` and exclusive with `lan`.
    // The server and local identity address must match it. It has no peer allowlist: relay peers
    // are admitted by PRO membership and addressed by MAC.
    std::optional<InternetPolicy> internet{};
};
struct SessionControlResult { ProOutcome original{}; Status status{Status::ok}; SessionLayer layer{SessionLayer::control}; std::optional<PeerSnapshot> joined_roster{}; };
struct SessionMembershipChange { MembershipGeneration generation{}; SessionPeerChange change{}; MacAddress peer{}; PeerSnapshot roster{}; };
struct SessionLifecycle { MembershipGeneration invalidated_generation{}; Status reason{Status::ok}; bool cleanup_complete{}; };
struct SessionProgress { SessionAction action{}; ProConnectionId connection{}; std::optional<ProOperationToken> operation{}; };
using SessionEventData = std::variant<SessionProgress, SessionControlResult, SessionMembershipChange,
                                      ProChatEvent, TransportOutcome, PtpOutcome, SessionLifecycle>;
struct SessionEvent { std::uint64_t sequence{}; TransportTime timestamp{}; SessionEventData data{}; };
struct SessionDiagnostic {
    std::uint64_t sequence{}; TransportTime timestamp{}; ProConnectionId connection{};
    MembershipGeneration generation{}; std::uint64_t operation{}, incarnation{};
    SessionLayer layer{SessionLayer::none}; Status status{Status::ok}; std::int32_t transport_error{};
    std::uint16_t port{}; std::size_t bytes{}; bool outbound{};
    std::optional<std::uint16_t> header_key{};
    PdpStats pdp{}; PtpStats ptp{};
    std::uint64_t write_record{}; // PRO write-record ID, distinct from an operation ID.
};
struct SessionHealth {
    bool backend_joined{}, requires_control_closure{}, clock_pending{}, fatal_counter_exhaustion{};
    MembershipGeneration generation{}; ProConnectionId connection{}; TransportTime now{};
    // last_failure/failure_layer: the most recent non-ok diagnostic outcome, retained for
    // diagnosis. It includes nonfatal outcomes such as an unknown peer disconnect (not_found) or
    // a LAN peer rejection (membership/invalid_endpoint) while the session stays joined. It is
    // NOT a terminal indicator: terminal state is requires_control_closure (and backend_joined
    // for membership); nonfatal LAN refusals are counted in rejected_peers.
    Status last_failure{Status::ok}; SessionLayer failure_layer{SessionLayer::none};
    std::size_t events{}, pending_control_events{}, pending_pdp_results{}, pending_ptp_results{};
    std::uint64_t diagnostic_drops{}; bool diagnostic_counter_exhausted{};
    std::uint64_t rejected_peers{}; // LAN mode: PRO peer records refused by the peer allowlist.
    std::uint64_t released_retiring{}; // Stage 4D.3C: obsolete retiring entries released (rejoin, IP reuse, capacity).
    std::size_t pro_known{};
    std::uint64_t pro_overflow{}, pro_limit{}, pro_promotions{}, pro_opaque_names{};
    std::uint64_t shared_token_departures{}; // I4 relay: PRO departures whose token several members shared.
};
struct SessionPendingOperation { SessionLayer layer{}; TransportOperation operation{}; };
struct SessionSnapshot {
    SessionConfiguration configuration{}; RoomSelection selected_room{};
    ProControlSnapshot control{}; PeerSnapshot roster{};
    SessionHealth health{}; bool configured{}, provisional_membership{}, scan_completed{};
    SessionPeerReadiness peer_readiness{SessionPeerReadiness::not_joined};
    std::size_t remote_peers{}, connected_remote_peers{}; bool both_pdp_ports_open{};
    bool game_synchronization_unavailable{true};
    PdpStats pdp{}; PtpStats ptp{}; std::vector<PtpConnectionView> connections{};
    std::vector<SessionPendingOperation> transport_operations{};
    std::size_t synthetic_streams{}, diagnostic_streams{}, diagnostic_buffered_bytes{};
};
struct SessionLobbyReceiveResult { Status status{Status::ok}; bool consumed{}; };

// Single owner; io outlives Session. No mutable component references escape.
class Session {
public:
    static Status create(const SessionConfiguration& config, SimulatedTransportIo& io, std::unique_ptr<Session>& out) noexcept;
    ~Session();
    Session(const Session&) = delete; Session& operator=(const Session&) = delete;
    Status pump() noexcept;
    Status poll_events(std::size_t maximum, std::vector<SessionEvent>& out) noexcept;
    Status diagnostics(std::vector<SessionDiagnostic>& out) const noexcept;
    SessionHealth health() const noexcept;
    PdpStats pdp_stats() const noexcept { return pdp_.stats(); } // Owner-only, no pumping or I/O.
    Status snapshot(SessionSnapshot& out) noexcept;
    Status transport_established(ProConnectionId& out) noexcept;
    Status login(ProOperationToken& out) noexcept;
    Status scan(ProOperationToken& out) noexcept;
    Status join(ProOperationToken& out) noexcept;
    Status leave(ProOperationToken& out) noexcept;
    Status cancel_control(ProOperationToken token) noexcept;
    Status pending_control_write(ProConnectionId connection, ProPendingWrite& out) noexcept;
    Status report_control_write(ProWriteToken token, ProWriteResult result) noexcept;
    Status receive_control(ProConnectionId connection, ProInput input) noexcept;
    Status control_eof(ProConnectionId connection) noexcept;
    Status control_failed(ProConnectionId connection, std::int32_t error) noexcept;
    // Allocation-free loss admission: gates immediately, retains EOF/errno until pump accepts it.
    // Does not attest closure. Repeated identical admission is idempotent; first loss wins.
    Status defer_control_loss(ProConnectionId connection, bool eof, std::int32_t error = 0) noexcept;
    Status reset_control(bool owner_discarded_old_transport) noexcept;
    Status advance_time(TransportTime now) noexcept;
    // Always available, even under event/allocation pressure. Does not attest transport closure.
    void invalidate(Status reason = Status::cancelled, SessionLayer layer = SessionLayer::lifecycle) noexcept;
    Status pdp_acquire(std::uint32_t port, TransportHandle& out) noexcept;
    Status pdp_release(TransportHandle owner) noexcept;
    Status pdp_send_synthetic(TransportHandle owner, const MacAddress& destination, std::uint32_t port,
                              TransportInput input, std::vector<TransportOperation>& out) noexcept;
    Status pdp_pending(TransportOperation operation, PdpPendingSend& out) noexcept;
    Status pdp_report(TransportOperation operation, TransportWriteResult result) noexcept;
    Status pdp_cancel(TransportOperation operation) noexcept;
    Status pdp_failed(TransportHandle owner, std::int32_t error) noexcept;
    Status pdp_incoming(TransportHandle owner, TransportEndpoint source, std::uint32_t port, TransportInput input, bool truncated = false) noexcept;
    Status pdp_incoming_from(TransportHandle owner, const MacAddress& source, std::uint16_t source_port, std::uint32_t port, TransportInput input) noexcept;
    PdpReceiveResult pdp_receive(TransportHandle owner, std::size_t capacity, PdpDatagram& out, bool allow_empty_backend = false) noexcept;
    Status ptp_open(std::uint32_t local_index, const MacAddress& peer, std::uint32_t remote_index, TransportHandle& out) noexcept;
    Status ptp_listen(std::uint32_t local_index, std::optional<MacAddress> peer, std::uint32_t remote_index, TransportHandle& out) noexcept;
    Status ptp_connect(TransportHandle handle, TransportOperation& out) noexcept;
    Status ptp_accept(TransportHandle handle, TransportOperation& out) noexcept;
    Status ptp_complete_connect(TransportOperation operation, Status result, std::int32_t error = 0) noexcept;
    Status ptp_complete_accept(TransportOperation operation, Status result, TransportEndpoint peer, PtpAccepted& out, std::int32_t error = 0) noexcept;
    Status ptp_complete_accept_from(TransportOperation operation, Status result, const MacAddress& peer, std::uint16_t remote_port,
                                    PtpAccepted& out, std::int32_t error = 0) noexcept;
    Status ptp_send_synthetic(TransportHandle handle, TransportInput input, TransportOperation& out) noexcept;
    Status ptp_pending(TransportHandle handle, PtpPendingWrite& out) noexcept;
    Status ptp_report(TransportWriteToken token, TransportWriteResult result) noexcept;
    Status ptp_incoming(TransportHandle handle, TransportInput input) noexcept;
    Status ptp_receive(TransportHandle handle, std::size_t capacity, TransportBytes& out) noexcept;
    Status ptp_eof(TransportHandle handle) noexcept;
    Status ptp_failed(TransportHandle handle, std::int32_t error) noexcept;
    Status ptp_cancel(TransportOperation operation) noexcept;
    Status ptp_close(TransportHandle handle) noexcept;
    Status encode_lobby_record(LobbyInput input, LobbyBytes& out) noexcept;
    Status send_lobby(TransportHandle owner, const MacAddress& outer_destination, LobbyInput native_datagram,
                      std::vector<TransportOperation>& out) noexcept;
    SessionLobbyReceiveResult receive_lobby(TransportHandle owner, PdpDatagram& out, LobbyReceiveEvidence* evidence = nullptr) noexcept;
    Status send_lobby_frozen(TransportHandle, const MacAddress&, LobbyInput, const PdpFrozenRoute&,
                             std::vector<TransportOperation>&) noexcept;
    bool diagnostic_identities(LobbyReceiveEvidence& e) const noexcept {
        return registry_->copy_active_identities(registry_->generation(), e.macs, e.ipv4, e.peers);
    }
    std::uint64_t routing_revision() const noexcept { return registry_->routing_revision(); }
    // Stage 4C.3B dry run: exactly send_lobby's checks and native->PSP translation (joined session,
    // active unicast destination or broadcast, codec with this session's registry and gate), but no
    // PDP owner, transport or send. `out` is written only on success.
    Status translate_outbound_lobby(const MacAddress& outer_destination, LobbyInput native_datagram, LobbyBytes& out) noexcept;
    Status synthetic_lobby_feed(const MacAddress& source, LobbyDirection direction, LobbyInput input, LobbyBytes& out) noexcept;
    Status synthetic_lobby_finish(const MacAddress& source, LobbyDirection direction, LobbyBytes& out) noexcept;
    // Stage 4D.2C QuestNet gameplay (questnet_gameplay only). Native-form bytes in, PSP-form on the
    // wire; receive returns native form. Stream state is per PTP handle and dies with it. A
    // malformed stream fails the handle (ptp_failed); a malformed datagram is consumed and dropped.
    // ptp_send_gameplay consumes all input or none (capacity_reached).
    Status ptp_send_gameplay(TransportHandle handle, TransportInput native_bytes) noexcept;
    Status ptp_receive_gameplay(TransportHandle handle, std::size_t capacity, TransportBytes& native_out) noexcept;
    Status pdp_send_gameplay(TransportHandle owner, const MacAddress& destination, TransportInput native_frame,
                             std::vector<TransportOperation>& out) noexcept;
    PdpReceiveResult pdp_receive_gameplay(TransportHandle owner, PdpDatagram& native_out) noexcept;
    GameplayFilterStats gameplay_stats() const noexcept { return gameplay_stats_; }
    // Stage 4E.2 diagnostics: the indexed-roster count in force for this generation (0 = none seen).
    std::uint8_t quest_participants() const noexcept { return quest_generation_ == membership_ ? quest_participants_ : 0; }
    Status diagnose_gameplay(TransportHandle handle, TransportInput input, std::vector<TransportBytes>& out) noexcept;
    Status finish_gameplay_diagnostic(TransportHandle handle) noexcept;
private:
    Session(SessionConfiguration config, SimulatedTransportIo& io, std::unique_ptr<PeerRegistry> registry);
    Status before(bool data = false, bool synthetic = false) noexcept;
    Status emit(SessionEventData data) noexcept;
    void trace(SessionLayer layer, Status status, std::int32_t error = 0, std::uint64_t operation = 0,
                std::uint64_t incarnation = 0, std::uint16_t port = 0, std::size_t bytes = 0, bool outbound = false,
                std::optional<std::uint16_t> key = {}, MembershipGeneration generation = 0,
                ProConnectionId connection = 0, std::uint64_t write_record = 0) noexcept;
    Status process_control(ProControlEvent& event) noexcept;
    void cleanup(Status reason, SessionLayer layer, bool stop_control) noexcept;
    Status refresh_transports() noexcept;
    void clear_framing() noexcept;
    LobbyContext lobby_context(const MacAddress& source, LobbyDirection direction) const noexcept;
    bool lobby_owner(TransportHandle owner) const noexcept;
    void track(SessionLayer layer, TransportOperation operation) noexcept;
    void untrack(SessionLayer layer, TransportOperation operation) noexcept;
    GameplayDiagnosticFramer* diagnostic(TransportHandle handle, bool create, Status& status) noexcept;
    Status promote_pro_peer();
    bool pro_promotion_pending_{};
    static constexpr std::size_t kMaxProPeers = LobbyContext::kMaxRoomOwnerIdentities; // PPSSPP MAX_ADHOC_FRIENDS, not game capacity.
    std::vector<PeerConfig> pro_peers_; // Includes admitted and waiting peers, announcement order.
    std::uint64_t pro_overflow_{}, pro_limit_{}, pro_promotions_{}, pro_opaque_names_{};
    SessionConfiguration config_;
    std::unique_ptr<PeerRegistry> registry_; // Declared first: destroyed after reference consumers.
    ProControl control_; PdpTransport pdp_; PtpTransport ptp_; SyntheticLobbyRecordStream lobby_stream_;
    struct PdpOwner { TransportHandle handle{}; std::uint32_t port{}; };
    std::array<std::optional<PdpOwner>, 16> pdp_owners_{};
    std::array<std::optional<TransportHandle>, 16> ptp_handles_{};
    std::array<std::optional<SessionPendingOperation>, 128> operations_{}; // Token bookkeeping, no routing/roster.
    struct DiagnosticStream { GameplayStreamKey key{}; GameplayDiagnosticFramer framer; };
    std::array<std::optional<DiagnosticStream>, 16> framers_{};
    struct GameplayStreams { TransportHandle handle{}; GameplayStreamFilter out{}, in{}; };
    std::array<std::optional<GameplayStreams>, 16> gameplay_{};
    GameplayFilterStats gameplay_stats_{};
    // Stage 4E.2: participant count of the last indexed quest roster (0x6704) translated in either
    // direction for this membership generation. Without one, the Stage 4D two-hunter scope applies.
    MembershipGeneration quest_generation_{}; std::uint8_t quest_participants_{};
    void note_indexed_roster(const LobbyContext& context, LobbyInput datagram) noexcept;
    std::uint8_t gameplay_participants() const noexcept;
    GameplayStreams* gameplay_streams(TransportHandle handle) noexcept;
    void forget_gameplay(TransportHandle handle) noexcept;
    std::vector<ProControlEvent> control_batch_{}; std::size_t control_cursor_{};
    std::vector<TransportOutcome> pdp_batch_{}; std::size_t pdp_cursor_{};
    std::vector<PtpOutcome> ptp_batch_{}; std::size_t ptp_cursor_{};
    std::array<std::optional<SessionEvent>, 256> events_{}; std::size_t event_count_{};
    std::array<SessionDiagnostic, 128> diagnostics_{}; std::size_t diagnostic_start_{}, diagnostic_count_{};
    std::uint64_t event_sequence_{}, diagnostic_sequence_{}, diagnostic_drops_{};
    std::uint64_t rejected_peers_{}, released_retiring_{}, shared_token_departures_{};
    bool diagnostic_exhausted_{}, fatal_counter_{}, joined_{}, bssid_seen_{}, control_blocked_{}, stop_control_{}, clock_pending_{}, scan_completed_{};
    struct ControlLoss { ProConnectionId connection{}; bool eof{}; std::int32_t error{}; };
    std::optional<ControlLoss> control_loss_{};
    ProConnectionId connection_{}; MembershipGeneration membership_{}; ProOperationToken join_token_{};
    Status join_failure_{Status::ok}, failure_{Status::ok}; SessionLayer failure_layer_{SessionLayer::none};
    SessionLayer join_failure_layer_{SessionLayer::none};
    TransportTime now_{};
    std::optional<SessionLifecycle> invalidation_{}, cleanup_complete_{};
    unsigned membership_stage_{}; bool publish_member_{}; MacAddress changed_peer_{}; SessionPeerChange change_{};
};
} // namespace mhnet
