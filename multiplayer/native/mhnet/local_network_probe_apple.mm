// Stage 4C.2.4B Network framework backend for the local network permission diagnostic.
// Built with -fno-objc-arc: Network and dispatch objects are released explicitly.
#include "local_network_probe_apple.h"

#import <Foundation/Foundation.h>
#include <Network/Network.h>
#include <arpa/inet.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#if __has_feature(objc_arc)
#error "local_network_probe_apple.mm must be compiled with -fno-objc-arc"
#endif

namespace mhnet_native {

NetworkFrameworkProbeBackend::NetworkFrameworkProbeBackend() noexcept
    : queue_(dispatch_queue_create("mhnet.lnprobe", DISPATCH_QUEUE_SERIAL)) {}

NetworkFrameworkProbeBackend::~NetworkFrameworkProbeBackend() {
    // Only for host tests: the production backend lives for the process lifetime. Cancel every
    // timer and connection on the queue, so no later block can reach this object or a sink.
    if (!queue_) return;
    dispatch_sync(queue_, ^{
        for (auto& s : slots_) {
            if (s.timer) { dispatch_source_cancel(s.timer); dispatch_release(s.timer); s.timer = nullptr; }
            if (s.connection) { nw_connection_set_state_changed_handler(s.connection, nullptr); nw_connection_force_cancel(s.connection); nw_release(s.connection); s.connection = nullptr; }
        }
        slots_.clear();
    });
    dispatch_release(queue_);
}

bool NetworkFrameworkProbeBackend::available() noexcept {
    // The connection API used here is iOS 12 / macOS 10.14, the dylib's minimum.
    if (@available(iOS 12.0, macOS 10.14, *)) return true;
    return false;
}

bool NetworkFrameworkProbeBackend::reason_api() noexcept {
    if (@available(iOS 14.2, macOS 11.0, *)) return true;
    return false;
}

std::size_t NetworkFrameworkProbeBackend::live() const noexcept {
    __block std::size_t n = 0;
    dispatch_sync(queue_, ^{ for (const auto& s : slots_) if (s.connection) ++n; });
    return n;
}

namespace {
// TN3179 trigger: connecting a UDP socket to a local network address lets iOS present the alert
// without sending any datagram. Returns 0 or the errno of the failing call.
int udp_connect_trigger(const mhnet::TransportEndpoint& server) noexcept {
    const int fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return errno;
    sockaddr_in a{};
#ifdef __APPLE__
    a.sin_len = sizeof(a);
#endif
    a.sin_family = AF_INET; a.sin_port = htons(server.port);
    std::memcpy(&a.sin_addr, server.ipv4.data(), 4);
    const int r = ::connect(fd, reinterpret_cast<const sockaddr*>(&a), sizeof(a));
    const int error = r < 0 ? errno : 0;
    ::close(fd);
    return error;
}

NwObservation observe(nw_connection_t connection, nw_connection_state_t state, nw_error_t error) noexcept {
    NwObservation o;
    o.state = static_cast<int>(state);
    if (state != nw_connection_state_cancelled) {
        nw_path_t path = nw_connection_copy_current_path(connection);
        if (path) {
            o.path_status = static_cast<int>(nw_path_get_status(path));
            if (@available(iOS 14.2, macOS 11.0, *)) o.reason = static_cast<int>(nw_path_get_unsatisfied_reason(path));
            nw_release(path);
        }
    }
    if (error) { o.error_domain = static_cast<int>(nw_error_get_error_domain(error)); o.error_code = nw_error_get_error_code(error); }
    return o;
}
}  // namespace

bool NetworkFrameworkProbeBackend::run(std::uint64_t probe, const mhnet::TransportEndpoint& server, std::uint64_t timeout_ms, ProbeSink& sink) noexcept {
    if (!queue_) return false;
    ProbeSink* target = &sink;
    const mhnet::TransportEndpoint endpoint = server;
    dispatch_async(queue_, ^{
        // 1. Permission trigger (no payload).
        target->trigger_result(probe, udp_connect_trigger(endpoint));
        // 2. Bounded NWConnection to the configured server. Plain TCP, default parameters; the
        //    numeric address string never leaves this function.
        char host[16]; char port[6];
        std::snprintf(host, sizeof host, "%u.%u.%u.%u", endpoint.ipv4[0], endpoint.ipv4[1], endpoint.ipv4[2], endpoint.ipv4[3]);
        std::snprintf(port, sizeof port, "%u", static_cast<unsigned>(endpoint.port));
        nw_endpoint_t remote = nw_endpoint_create_host(host, port);
        nw_parameters_t parameters = nw_parameters_create_secure_tcp(NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
        nw_connection_t connection = (remote && parameters) ? nw_connection_create(remote, parameters) : nullptr;
        if (remote) nw_release(remote);
        if (parameters) nw_release(parameters);
        if (!connection) {
            NwObservation o; o.state = 4;              // Treated as failed: nothing was started.
            target->observed(probe, o);
            NwObservation c; c.state = 5;
            target->observed(probe, c);
            return;
        }
        slots_.push_back(Slot{probe, connection});
        nw_connection_set_queue(connection, queue_);
        // The handler must not retain the connection (MRR blocks retain captured objects); the
        // slot owns the single reference, released after the cancelled state.
        __block nw_connection_t unretained = connection;
        nw_connection_set_state_changed_handler(connection, ^(nw_connection_state_t state, nw_error_t error) {
            target->observed(probe, observe(unretained, state, error));
            if (state == nw_connection_state_cancelled) {
                for (auto it = slots_.begin(); it != slots_.end(); ++it) {
                    if (it->probe != probe) continue;
                    if (it->timer) { dispatch_source_cancel(it->timer); dispatch_release(it->timer); }
                    nw_connection_set_state_changed_handler(it->connection, nullptr);
                    nw_release(it->connection);
                    slots_.erase(it);
                    break;
                }
            }
        });
        // Bounded: a one-shot timer owned by the slot; cancelled with it, so it never fires for an
        // ended probe.
        dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, queue_);
        if (timer) {
            dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(timeout_ms) * static_cast<int64_t>(NSEC_PER_MSEC)),
                                      DISPATCH_TIME_FOREVER, 10 * NSEC_PER_MSEC);
            dispatch_source_set_event_handler(timer, ^{
                for (auto& s : slots_) if (s.probe == probe && s.timer) { target->timed_out(probe); break; }
            });
            slots_.back().timer = timer;
            dispatch_resume(timer);
        }
        nw_connection_start(connection);
    });
    return true;
}

void NetworkFrameworkProbeBackend::cancel(std::uint64_t probe) noexcept {
    if (!queue_) return;
    dispatch_async(queue_, ^{
        for (auto& s : slots_) if (s.probe == probe && s.connection && !s.cancel_requested) {
            s.cancel_requested = true;
            nw_connection_cancel(s.connection);   // Delivers `cancelled`; the handler releases it.
        }
    });
}

}  // namespace mhnet_native
