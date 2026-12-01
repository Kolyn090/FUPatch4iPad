#include "local_network_probe.hpp"

namespace mhnet_native {

const char* probe_outcome_name(ProbeOutcome o) noexcept {
    switch (o) {
    case ProbeOutcome::none: return "none";
    case ProbeOutcome::ready: return "ready";
    case ProbeOutcome::waiting_timeout: return "waiting_timeout";
    case ProbeOutcome::failed: return "failed";
    case ProbeOutcome::unavailable: return "unavailable";
    case ProbeOutcome::shutdown: return "shutdown";
    case ProbeOutcome::cancel_unconfirmed: return "cancel_unconfirmed";
    case ProbeOutcome::timeout_before_state: return "timeout_before_state";
    }
    return "unknown";
}
const char* probe_skip_name(ProbeSkip s) noexcept {
    switch (s) {
    case ProbeSkip::disabled: return "disabled";
    case ProbeSkip::background: return "background";
    case ProbeSkip::busy: return "busy";
    case ProbeSkip::limit: return "limit";
    case ProbeSkip::shut_down: return "shut_down";
    }
    return "unknown";
}
const char* nw_state_name(int s) noexcept {
    switch (s) {
    case 0: return "invalid"; case 1: return "waiting"; case 2: return "preparing";
    case 3: return "ready"; case 4: return "failed"; case 5: return "cancelled";
    default: return "unknown";
    }
}

LocalNetworkProbe::LocalNetworkProbe(ProbeBackend& backend, mhnet::native::Clock& clock, Logger logger, ProbeOptions options) noexcept
    : backend_(backend), clock_(clock), logger_(std::move(logger)), options_(options) {}

void LocalNetworkProbe::set_enabled(bool enabled) noexcept {
    { std::lock_guard<std::mutex> l(mutex_); enabled_ = enabled; }
    ProbeRecord r; r.kind = ProbeRecord::Kind::enabled; r.flag = enabled;
    if (logger_) logger_(r);
}
bool LocalNetworkProbe::enabled() const noexcept { std::lock_guard<std::mutex> l(mutex_); return enabled_; }
bool LocalNetworkProbe::active() const noexcept { std::lock_guard<std::mutex> l(mutex_); return phase_ != Phase::idle; }
unsigned LocalNetworkProbe::probes_started() const noexcept { std::lock_guard<std::mutex> l(mutex_); return started_; }

void LocalNetworkProbe::flush(const Pending& p) noexcept {
    // Outside the lock: the logger and the backend never run under it.
    if (logger_) for (unsigned i = 0; i < p.count; ++i) logger_(p.records[i]);
    if (p.cancel) backend_.cancel(p.cancel_probe);
}

void LocalNetworkProbe::request_cancel_locked(ProbeOutcome outcome, std::uint64_t now, Pending& out) noexcept {
    if (outcome_ == ProbeOutcome::none) outcome_ = outcome;
    phase_ = Phase::cancelling; cancel_ms_ = now;
    out.cancel = true; out.cancel_probe = probe_;
}

void LocalNetworkProbe::finish_locked(ProbeOutcome outcome, std::uint64_t now, Pending& out) noexcept {
    ProbeRecord r; r.kind = ProbeRecord::Kind::end; r.probe = probe_; r.generation = generation_;
    r.outcome = outcome; r.observation = last_; r.elapsed_ms = now >= started_ms_ ? now - started_ms_ : 0;
    push(out, r);
    phase_ = Phase::idle;
}

bool LocalNetworkProbe::begin(std::uint64_t generation, const mhnet::TransportEndpoint& server, bool foreground) noexcept {
    const std::uint64_t now = clock_.now_ms();
    Pending p;
    std::uint64_t probe = 0;
    {
        std::lock_guard<std::mutex> l(mutex_);
        ProbeRecord skip; skip.kind = ProbeRecord::Kind::skip; skip.generation = generation;
        bool skipped = true;
        if (!enabled_) skip.skip = ProbeSkip::disabled;
        else if (shut_down_) skip.skip = ProbeSkip::shut_down;
        else if (!foreground) skip.skip = ProbeSkip::background;      // Background never prompts (TN3179).
        else if (phase_ != Phase::idle) skip.skip = ProbeSkip::busy;
        else if (started_ >= options_.max_probes) skip.skip = ProbeSkip::limit;
        else skipped = false;
        if (skipped) {
            if (skip.skip != ProbeSkip::disabled) push(p, skip);         // Disabled: silent (the opt-in record says so).
        } else {
            ++started_;
            probe = probe_ = ++next_probe_; generation_ = generation; started_ms_ = now;
            outcome_ = ProbeOutcome::none; last_ = NwObservation{};
            ProbeRecord start; start.kind = ProbeRecord::Kind::start; start.probe = probe; start.generation = generation;
            if (!backend_.available()) {
                push(p, start);
                finish_locked(ProbeOutcome::unavailable, now, p);
                probe = 0;
            } else {
                start.flag = backend_.reason_api();
                push(p, start);
                phase_ = Phase::running;
            }
        }
    }
    flush(p);
    if (!probe) return false;
    if (backend_.run(probe, server, options_.timeout_ms, *this)) return true;
    Pending q;
    const std::uint64_t later = clock_.now_ms();                  // Clock read outside the lock.
    {
        std::lock_guard<std::mutex> l(mutex_);
        if (probe_ == probe && phase_ == Phase::running) finish_locked(ProbeOutcome::unavailable, later, q);
    }
    flush(q);
    return false;
}

void LocalNetworkProbe::trigger_result(std::uint64_t probe, int error) noexcept {
    Pending p;
    {
        std::lock_guard<std::mutex> l(mutex_);
        if (probe != probe_ || phase_ == Phase::idle) return;
        ProbeRecord r; r.kind = ProbeRecord::Kind::trigger; r.probe = probe; r.generation = generation_; r.error = error;
        push(p, r);
    }
    flush(p);
}

void LocalNetworkProbe::observed(std::uint64_t probe, const NwObservation& o) noexcept {
    const std::uint64_t now = clock_.now_ms();
    Pending p;
    {
        std::lock_guard<std::mutex> l(mutex_);
        if (probe != probe_ || phase_ == Phase::idle) return;           // Late event of a finished probe.
        last_.state = o.state;
        if (o.path_status >= 0) last_.path_status = o.path_status;
        if (o.reason >= 0) last_.reason = o.reason;
        if (o.error_domain >= 0) { last_.error_domain = o.error_domain; last_.error_code = o.error_code; }
        ProbeRecord r; r.kind = ProbeRecord::Kind::state; r.probe = probe; r.generation = generation_; r.observation = o;
        push(p, r);
        if (o.state == kNwCancelled) {
            finish_locked(outcome_ == ProbeOutcome::none ? ProbeOutcome::failed : outcome_, now, p);
        } else if (phase_ == Phase::running) {
            if (o.state == kNwReady) request_cancel_locked(ProbeOutcome::ready, now, p);     // No byte is written.
            else if (o.state == kNwFailed) request_cancel_locked(ProbeOutcome::failed, now, p);
            // waiting/preparing: keep observing until ready, failed or the timeout.
        }
    }
    flush(p);
}

void LocalNetworkProbe::timed_out(std::uint64_t probe) noexcept {
    const std::uint64_t now = clock_.now_ms();
    Pending p;
    {
        std::lock_guard<std::mutex> l(mutex_);
        if (probe != probe_ || phase_ != Phase::running) return;
        request_cancel_locked(last_.state < 0 ? ProbeOutcome::timeout_before_state : ProbeOutcome::waiting_timeout, now, p);
    }
    flush(p);
}

void LocalNetworkProbe::poll() noexcept {
    const std::uint64_t now = clock_.now_ms();
    Pending p;
    {
        std::lock_guard<std::mutex> l(mutex_);
        if (phase_ == Phase::running && now >= started_ms_ && now - started_ms_ >= options_.timeout_ms) {
            request_cancel_locked(last_.state < 0 ? ProbeOutcome::timeout_before_state : ProbeOutcome::waiting_timeout, now, p);
        } else if (phase_ == Phase::cancelling && now >= cancel_ms_ && now - cancel_ms_ >= options_.cancel_grace_ms) {
            // The backend never confirmed cancellation: stop waiting (no new probe would start
            // otherwise). The backend still owns and releases its connection when it can.
            finish_locked(ProbeOutcome::cancel_unconfirmed, now, p);
        }
    }
    flush(p);
}

void LocalNetworkProbe::shutdown() noexcept {
    const std::uint64_t now = clock_.now_ms();
    Pending p;
    {
        std::lock_guard<std::mutex> l(mutex_);
        shut_down_ = true;
        if (phase_ == Phase::running) request_cancel_locked(ProbeOutcome::shutdown, now, p);
    }
    flush(p);
}

}  // namespace mhnet_native
