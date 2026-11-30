#pragma once
#include "mhnet/control_socket.hpp"
#include "mhnet/pdp_socket.hpp"
#include "pdp_capture.hpp"
#include <ostream>
#include <string_view>

namespace mhnet::probe {
struct Options {
    TransportEndpoint server{{127,0,0,1},27312};
    bool require_existing_group{};
    std::optional<MacAddress> expect_peer_mac{};
    std::optional<Ipv4Address> expect_peer_ip{};
    bool pdp_receive{}; std::optional<unsigned> pdp_port_offset{};
    PdpCaptureOptions pdp_capture{};
    std::optional<Ipv4Address> source_ip{}; // Explicit binding uses source port zero.
    MacAddress mac{2,0x4d,0x48,0,0,1};
    std::string nickname{"MHNetProbe"};
    RoomSelection room{kInitialProduct,RoomFamily::q,0};
    TransportTime timeout_ms{5000}, observe_ms{2500}, cleanup_ms{1000}, reconnect_delay_ms{};
    unsigned cycles{1}; bool execute{}, dry_run{}, help{};
    // Stage 4B.6.1 bounded active hall diagnostic. Every gate is an explicit operator opt-in; the
    // other modes never construct a bridge or transmit UDP.
    bool hall_announce{}, experimental_hall{}, allow_hall_transmission{}, accept_unverified_hunter_fields{};
    std::optional<std::string> product{}; std::string hall_name{"MHNet"};
    std::optional<std::string> hunter_template{}; // Local gitignored 113-byte file (minidata 0x00..0x70).
    // Stage 4B.6.3A visibility mode: separate explicit authorization on top of --hall-announce.
    bool hall_visibility{}, allow_status2{};
    std::optional<std::string> pose_template{};   // Local gitignored 14-byte type-15 pose (0x0..0xD).
    TransportTime visibility_ms{10000};
    // Stage 4B.6.4A movement mode: separate type-10 authorization on top of --hall-visibility.
    bool hall_movement{}, allow_movement{};
    std::optional<std::string> movement_template{}; // Local gitignored 2..6 x 12-byte observed walk.
    unsigned announce_copies{2}; TransportTime response_ms{3000}, overall_ms{30000};
    std::size_t hall_max_datagrams{128};
};
// Test seam for scheduling only. Production uses steady_clock and finite poll waits.
class Runtime {
public:
    virtual ~Runtime() = default;
    virtual TransportTime now() noexcept = 0;
    virtual bool cancelled() noexcept = 0;
    virtual int error() const noexcept { return 0; }
    virtual Status wait(ControlSocketView view, unsigned maximum_ms) noexcept = 0;
};
enum class HallVerdict : std::uint8_t {
    not_run, accepted_response, hall_full, no_response, aborted_before_transmission,
    send_failed, peer_lost, session_invalidated, cancelled, failed, membership_changed
};
// When the one-expected-peer restriction broke, relative to the first local announcement send.
enum class HallMembershipChange : std::uint8_t { none, before_announcement, after_announcement };
const char* membership_change_name(HallMembershipChange change) noexcept;
const char* verdict_name(HallVerdict verdict) noexcept;
// Local transmission (sent counters) is reported separately from remote acceptance (response_verified).
struct HallReport {
    bool requested{}, construction_verified{}, round_trip{}, bridge_opened{}, transmit_gate_passed{};
    bool hunter_template{}; std::size_t template_nonzero{}; unsigned template_empty_armor_slots{};
    HallMembershipChange membership_change{HallMembershipChange::none}; std::string membership_reason{};
    unsigned restriction_checks{}, cancelled_pending{};
    // Stage 4B.6.3A visibility (protocol events only; rendered visibility needs operator confirmation).
    bool visibility_requested{}, observation_completed{}, initialization_evidence{}, grace_completed{};
    unsigned presence_sent{}, status2_submitted{}, status2_sent{}, state_replies_sent{}, status1_sent{}, other_failed{};
    unsigned presence_failed{}, status2_failed{}, state_reply_failed{}, status1_failed{}; // Per-kind physical-send failures.
    std::size_t late_hall_full_replies{};      // Hall-full 0x6202 from the expected peer after an accepted response.
    const char* visibility_outcome{"not_run"}; // complete | partial | failed (protocol transmissions only).
    std::size_t state_requests_valid{}, state_requests_early{}, state_requests_late{}, state_requests_invalid{}, state_requests_unanswered{};
    TransportTime observation_ms{}, grace_ms{}; Status visibility_status{Status::ok}, grace_status{Status::ok};
    std::uint32_t final_prefix{}; std::uint16_t final_transaction{};
    // Stage 4B.6.4A movement (protocol events only; visual movement needs operator confirmation).
    bool movement_requested{}, movement_started{}, movement_completed{};
    // walk_sent = trajectory samples sent (walking and standing samples of the template);
    // stationary_sent = repeated final standing updates after the trajectory.
    std::size_t path_samples{}; unsigned walk_sent{}, stationary_sent{}, type10_failed{}, replies_after_movement{};
    unsigned walking_motion_sent{}, trajectory_standing_sent{};
    TransportTime movement_started_ms{}; // Relative to the status-2 local send.
    const char* movement_status{"not_run"};   // completed | not_started_no_state_exchange | not_started_window | incomplete_window | send_failed | stopped
    const char* reply_pose{"spawn_template"}; // Pose source of the latest type-15 reply: spawn_template | latest_transmitted_target.
    std::size_t native_bytes{}, psp_bytes{}, departure_native_bytes{}, departure_psp_bytes{};
    unsigned announce_submitted{}, announce_sent{}, announce_failed{};
    unsigned departure_submitted{}, departure_sent{}, departure_failed{}, refused{};
    std::uint64_t first_operation{};
    std::size_t received{}, unrelated{}, pre_announcement{}, wrong_sender{}, wrong_recipient{}, stale{};
    std::size_t replies{}, hall_full_replies{}, malformed{}, translation_rejected{};
    bool response_verified{}; TransportTime response_latency_ms{}; std::uint8_t remote_lobby_status{};
    HallVerdict verdict{HallVerdict::not_run}; Status primary{Status::ok};
    bool departure_attempted{}; Status departure_status{Status::ok}, bookkeeping{Status::ok};
    PdpSocketStats sockets{}; PdpBridgeStats bridge{}; PdpBridgeState bridge_state{PdpBridgeState::closed};
    Status bridge_close{Status::ok};
};
struct CycleResult {
    bool tcp_connected{}, login_sent{}, server_responsive{}, backend_joined{}, left{}, cleanup_complete{};
    bool peer_verification_requested{}, expected_peer_observed{}, expected_peer_active{}, expected_peer_removed{}, shared_membership_verified{};
    bool departure_attempted{}; Status verification_status{Status::ok}, departure_status{Status::ok};
    PdpCaptureView pdp{}; HallReport hall{};
    std::size_t heartbeats{}, admitted{}, terminal{};
    Status status{Status::ok}; int error{};
};
struct Result {
    int exit_code{2}; unsigned completed_cycles{}; std::array<CycleResult,2> cycles{};
    ControlSocketView final_owner{};
};
struct PeerEpoch { ProConnectionId connection{}; MembershipGeneration generation{}; std::uint64_t incarnation{}; };
// Read-only predicate over existing copied Session/owner state; owns no membership or routing state.
bool expected_peer_active(const Options& options, const SessionSnapshot& state, ControlSocketView owner, PeerEpoch epoch) noexcept;
const char* status_name(Status status) noexcept;
Status parse(const std::vector<std::string_view>& arguments, Options& out, std::string& error);
Status validate(const Options& options, std::string& error);
void help(std::ostream& out);
Result run(const Options& options, Runtime& runtime, ControlSocketSyscalls& calls, std::ostream& out,
           PdpCaptureSyscalls* pdp_calls = nullptr, PdpSocketSyscalls* bridge_calls = nullptr);
int command_line(const std::vector<std::string_view>& arguments, Runtime& runtime,
                 ControlSocketSyscalls& calls, std::ostream& out);
} // namespace mhnet::probe
