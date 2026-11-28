#pragma once

#include "mhnet/pro_protocol.hpp"

#include <optional>

namespace mhnet {
using ProConnectionId = std::uint64_t;
using ProOperationId = std::uint64_t;
using ProTimeMs = std::uint64_t;
struct ProOperationToken { ProConnectionId connection{}; ProOperationId operation{}; };
enum class ProOperationKind : std::uint8_t { login, scan, join, leave };
enum class ProControlPhase : std::uint8_t {
    disconnected, transport_established, login_queued, login_sent, server_responsive,
    scan_pending, join_pending, backend_joined, leaving, cancelled, failed,
};
struct ProOutcome {
    ProOperationToken token{};
    ProOperationKind kind{ProOperationKind::login};
    MembershipGeneration membership_generation{};
    Status status{Status::ok};
    std::int32_t transport_error{};
};
using ProMembershipRecord = std::variant<ProPeerConnect, ProPeerDisconnect, ProConnectBssid>;
struct ProMembershipEvent {
    ProOperationToken token{};
    MembershipGeneration generation{}; // Supplied by owner, not read from wire.
    ProMembershipRecord record{};
};
struct ProMembershipInvalidated { ProOperationToken token{}; MembershipGeneration generation{}; Status reason{Status::ok}; };
struct ProChatEvent { ProConnectionId connection{}; ProChat record{}; };
using ProControlEvent = std::variant<ProOutcome, ProMembershipEvent, ProMembershipInvalidated, ProChatEvent>;
struct ProScanObservation { ProScanResult wire{}; std::optional<RoomSelection> supported_room{}; };

struct ProControlOptions {
    ProTimeMs heartbeat_ms{2000};
    ProTimeMs login_timeout_ms{5000};
    ProTimeMs write_timeout_ms{5000};
    ProTimeMs scan_timeout_ms{5000};
    ProTimeMs join_timeout_ms{5000};
    std::size_t outbound_bytes{1024};
    std::size_t outbound_records{16};
    std::size_t events{128};
    std::size_t scan_results{64};
    ProParserLimits parser{};
};
struct ProWriteToken { ProConnectionId connection{}; std::uint64_t record{}; std::size_t offset{}; };
struct ProPendingWrite { ProWriteToken token{}; ProBytes bytes{}; }; // Owned unsent suffix.
enum class ProWriteDisposition : std::uint8_t { progress, would_block, failure };
struct ProWriteResult { ProWriteDisposition disposition{ProWriteDisposition::progress}; std::size_t bytes{}; std::int32_t transport_error{}; };
struct ProControlSnapshot {
    ProControlPhase phase{ProControlPhase::disconnected};
    ProConnectionId connection{};
    ProTimeMs now_ms{};
    bool login_fully_written{};
    bool server_responsive{};
    bool requires_connection_reset{};
    std::optional<ProOperationToken> pending{};
    MembershipGeneration membership_generation{};
    std::optional<RoomSelection> room{};
    std::optional<MacAddress> bssid{};
    std::vector<ProScanObservation> scan_results{};
    std::size_t queued_bytes{};
    std::size_t queued_records{};
    Status last_failure{Status::ok};
    std::int32_t transport_error{};
};

// Synchronous protocol state machine: owner advances time and reports I/O. No registry or socket ownership.
class ProControl {
public:
    explicit ProControl(ProControlOptions options = {}) noexcept;
    ProControl(const ProControl&) = delete;
    ProControl& operator=(const ProControl&) = delete;
    Status configuration_status() const noexcept { return valid_options(); }
    Status connection_status(ProConnectionId connection) const noexcept { return check_connection(state_, connection); }
    Status transport_established(ProConnectionId& out) noexcept;
    Status login(ProConnectionId connection, const MacAddress& mac, std::string_view nickname,
                  const ProductIdentifier& product, ProOperationToken& out) noexcept;
    Status scan(ProConnectionId connection, ProOperationToken& out) noexcept;
    Status join(ProConnectionId connection, const RoomSelection& room, MembershipGeneration generation,
                 ProOperationToken& out) noexcept;
    Status leave(ProConnectionId connection, ProOperationToken& out) noexcept;
    Status cancel(ProOperationToken token) noexcept;
    Status pending_write(ProConnectionId connection, ProPendingWrite& out) const noexcept;
    Status report_write(ProWriteToken token, ProWriteResult result) noexcept;
    Status receive(ProConnectionId connection, ProInput input) noexcept;
    Status receive_eof(ProConnectionId connection) noexcept;
    Status transport_failed(ProConnectionId connection, std::int32_t error) noexcept;
    Status advance_time(ProTimeMs now) noexcept;
    // Caller attests old transport is closed and its unread bytes/completions discarded.
    Status reset_connection() noexcept;
    Status snapshot(ProControlSnapshot& out) const noexcept;
    void drain_events(std::vector<ProControlEvent>& out) noexcept;

private:
    enum class WriteKind : std::uint8_t { login, scan, join, leave, ping };
    struct Operation {
        ProOperationToken token{}; ProOperationKind kind{}; ProTimeMs started{};
        MembershipGeneration generation{}; bool sent{};
    };
    struct Write {
        ProWriteToken token{}; WriteKind kind{}; ProBytes bytes{}; ProTimeMs queued{};
    };
    struct State {
        ProControlPhase phase{ProControlPhase::disconnected};
        ProConnectionId connection{}; ProOperationId next_operation{}; std::uint64_t next_write{};
        ProTimeMs now{}, connected{}, last_ping{};
        bool login_written{}, responsive{}, reset_required{};
        std::optional<Operation> active{};
        MembershipGeneration membership_generation{}; ProOperationToken membership_token{};
        std::optional<RoomSelection> room{}; std::optional<MacAddress> bssid{};
        std::vector<Write> writes{};
        std::vector<ProControlEvent> events{};
        std::vector<ProScanObservation> provisional{}, visible{};
        ProServerParser parser{};
        Status failure{Status::ok}; std::int32_t transport_error{};
    };
    template <typename Action> Status transact(Action action) noexcept;
    Status valid_options() const noexcept;
    Status check_connection(const State& state, ProConnectionId connection) const noexcept;
    Status emit(State& state, ProControlEvent event, bool critical = false) const;
    Status enqueue(State& state, WriteKind kind, ProBytes bytes) const;
    Status start(State& state, ProOperationKind kind, MembershipGeneration generation = 0) const noexcept;
    Status complete(State& state, Status status, std::int32_t transport_error = 0, bool critical = false) const;
    Status invalidate_membership(State& state, Status reason, bool critical = false) const;
    Status terminate(State& state, Status status, std::int32_t transport_error = 0,
                      ProControlPhase phase = ProControlPhase::failed) const;
    Status apply(State& state, const ProServerRecord& record) const;
    const ProControlOptions options_;
    State state_{};
};
} // namespace mhnet
