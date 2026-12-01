// Stage 4C.2.4B Network framework backend (Objective-C++ only).
#pragma once
#include "local_network_probe.hpp"
#include <dispatch/dispatch.h>
#include <Network/Network.h>
#include <vector>

namespace mhnet_native {

// Runs each probe on one private serial queue: the UDP-connect trigger, then an NWConnection whose
// state handler reports to the sink. Every slot owns exactly one connection reference, released
// after its `cancelled` state. Queue-confined state: slots_.
class NetworkFrameworkProbeBackend final : public ProbeBackend {
public:
    NetworkFrameworkProbeBackend() noexcept;
    ~NetworkFrameworkProbeBackend() override;
    NetworkFrameworkProbeBackend(const NetworkFrameworkProbeBackend&) = delete;
    NetworkFrameworkProbeBackend& operator=(const NetworkFrameworkProbeBackend&) = delete;
    bool available() noexcept override;
    bool reason_api() noexcept override;
    bool run(std::uint64_t probe, const mhnet::TransportEndpoint& server, std::uint64_t timeout_ms, ProbeSink& sink) noexcept override;
    void cancel(std::uint64_t probe) noexcept override;
    std::size_t live() const noexcept;   // Connections not yet released (tests).
private:
    // One reference each to the connection and to its timeout timer; both are cancelled and
    // released after the connection's `cancelled` state (or in the destructor), so no block can
    // reach the sink or this backend after a probe ended.
    struct Slot { std::uint64_t probe{}; nw_connection_t connection{}; dispatch_source_t timer{}; bool cancel_requested{}; };
    dispatch_queue_t queue_{};
    std::vector<Slot> slots_;
};

}  // namespace mhnet_native
