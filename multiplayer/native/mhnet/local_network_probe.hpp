// Stage 4C.2.4B opt-in local network permission diagnostic (TN3179).
//
// On an accepted hall entry, and only when the operator opted in and the app is in the foreground,
// one probe runs on its own queue (never on a game or main thread):
//   1. TN3179's documented trigger: connect() a UDP socket to the configured PRO server. Connecting
//      a UDP socket sends no datagram; it lets iOS present the local network alert.
//   2. A bounded NWConnection (TCP) to the same server. Its state, path status, unsatisfied reason
//      (TN3179: .localNetworkDenied while access is not granted) and error are reported. A ready
//      connection is cancelled at once: no byte is written. A waiting connection is cancelled at
//      the timeout. The connection is released after its cancelled state.
// The probe never touches the POSIX transport, never retries matchmaking and runs at most once per
// hall entry (and at most kMaxProbes per process), so the user's permission decision is respected.
//
// This header is portable C++: the Network framework backend lives in local_network_probe_apple.mm.
#pragma once
#include "mhnet/transport_types.hpp"
#include "mhnet/native_adapter.hpp"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>

namespace mhnet_native {

// Raw Network framework values (nw_connection_state_t, nw_path_status_t,
// nw_path_unsatisfied_reason_t, nw_error_domain_t), carried as integers so this file needs no
// Apple headers. -1 = not observed.
struct NwObservation {
    int state{-1};          // 0 invalid, 1 waiting, 2 preparing, 3 ready, 4 failed, 5 cancelled
    int path_status{-1};    // 0 invalid, 1 satisfied, 2 unsatisfied, 3 satisfiable
    int reason{-1};         // 0 not_available, 1 cellular_denied, 2 wifi_denied, 3 local_network_denied, 4 vpn_inactive
    int error_domain{-1};   // 0 invalid, 1 posix, 2 dns, 3 tls
    int error_code{0};
};
inline constexpr int kNwWaiting = 1, kNwPreparing = 2, kNwReady = 3, kNwFailed = 4, kNwCancelled = 5;
inline constexpr int kReasonLocalNetworkDenied = 3;

enum class ProbeOutcome : std::uint8_t {
    none, ready, waiting_timeout, failed, unavailable, shutdown, cancel_unconfirmed, timeout_before_state,
};
enum class ProbeSkip : std::uint8_t { disabled, background, busy, limit, shut_down };
const char* probe_outcome_name(ProbeOutcome outcome) noexcept;
const char* probe_skip_name(ProbeSkip skip) noexcept;
const char* nw_state_name(int state) noexcept;

// Events delivered by a backend, from its own queue, never synchronously from run()/cancel().
class ProbeSink {
public:
    virtual ~ProbeSink() = default;
    virtual void trigger_result(std::uint64_t probe, int error) noexcept = 0;      // UDP connect errno (0 = ok)
    virtual void observed(std::uint64_t probe, const NwObservation& observation) noexcept = 0;
    virtual void timed_out(std::uint64_t probe) noexcept = 0;
};
class ProbeBackend {
public:
    virtual ~ProbeBackend() = default;
    // False when the Network framework connection API cannot be used on this OS.
    virtual bool available() noexcept = 0;
    // True when nw_path_get_unsatisfied_reason exists (iOS 14.2+); otherwise reason stays -1.
    virtual bool reason_api() noexcept = 0;
    // Starts probe `probe` asynchronously; false if it could not even be scheduled.
    virtual bool run(std::uint64_t probe, const mhnet::TransportEndpoint& server, std::uint64_t timeout_ms, ProbeSink& sink) noexcept = 0;
    // Requests cancellation; the backend then delivers a cancelled observation and releases the
    // connection. Idempotent; unknown probes are ignored.
    virtual void cancel(std::uint64_t probe) noexcept = 0;
};

// One diagnostic record (values only: no address, identifier or payload).
struct ProbeRecord {
    enum class Kind : std::uint8_t { enabled, skip, start, trigger, state, end } kind{Kind::start};
    std::uint64_t probe{}, generation{};
    ProbeSkip skip{ProbeSkip::disabled};
    ProbeOutcome outcome{ProbeOutcome::none};
    NwObservation observation{};
    int error{};                   // trigger errno
    bool flag{};                   // enabled: opt-in; start: reason_api
    std::uint64_t elapsed_ms{};    // end: duration
};

struct ProbeOptions {
    std::uint64_t timeout_ms{5000};        // NWConnection budget before cancellation.
    std::uint64_t cancel_grace_ms{2000};   // After cancel(): wait for `cancelled` at most this long.
    unsigned max_probes{8};                // Per process.
};

class LocalNetworkProbe final : public ProbeSink {
public:
    using Logger = std::function<void(const ProbeRecord&)>;
    LocalNetworkProbe(ProbeBackend& backend, mhnet::native::Clock& clock, Logger logger, ProbeOptions options = {}) noexcept;
    LocalNetworkProbe(const LocalNetworkProbe&) = delete; LocalNetworkProbe& operator=(const LocalNetworkProbe&) = delete;

    void set_enabled(bool enabled) noexcept;          // Operator opt-in, decided once at authentication.
    bool enabled() const noexcept;
    // Accepted hall entry. Returns true if a probe was started.
    bool begin(std::uint64_t generation, const mhnet::TransportEndpoint& server, bool foreground) noexcept;
    // Called periodically (game `update`): enforces the timeout and the cancellation grace even if
    // the backend's own timer or its cancelled event never arrives.
    void poll() noexcept;
    // Permanent shutdown: cancels a running probe; no probe starts afterwards.
    void shutdown() noexcept;

    bool active() const noexcept;
    unsigned probes_started() const noexcept;

    // ProbeSink (backend queue).
    void trigger_result(std::uint64_t probe, int error) noexcept override;
    void observed(std::uint64_t probe, const NwObservation& observation) noexcept override;
    void timed_out(std::uint64_t probe) noexcept override;

private:
    enum class Phase : std::uint8_t { idle, running, cancelling };
    struct Pending { ProbeRecord records[3]; unsigned count{}; bool cancel{}; std::uint64_t cancel_probe{}; };
    void request_cancel_locked(ProbeOutcome outcome, std::uint64_t now, Pending& out) noexcept;
    void finish_locked(ProbeOutcome outcome, std::uint64_t now, Pending& out) noexcept;
    void push(Pending& p, const ProbeRecord& r) noexcept { if (p.count < 3) p.records[p.count++] = r; }
    void flush(const Pending& p) noexcept;

    ProbeBackend& backend_; mhnet::native::Clock& clock_; Logger logger_; ProbeOptions options_;
    mutable std::mutex mutex_;
    bool enabled_{}, shut_down_{};
    Phase phase_{Phase::idle};
    std::uint64_t next_probe_{}, probe_{}, generation_{}, started_ms_{}, cancel_ms_{};
    unsigned started_{};
    ProbeOutcome outcome_{ProbeOutcome::none};
    NwObservation last_{};
};

}  // namespace mhnet_native
