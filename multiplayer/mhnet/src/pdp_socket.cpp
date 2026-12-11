#include "mhnet/registration_diagnostic.hpp"
#include "mhnet/pdp_socket.hpp"
#include "mhnet/identity.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <limits>
#include <sys/socket.h>
#include <unistd.h>

namespace mhnet {
namespace {
constexpr std::size_t kMaxPdpDatagram = 8192;     // PdpTransport ceiling.
constexpr std::size_t kReceiveBuffer = 65507;     // Largest IPv4 UDP payload: detects oversize exactly.
PdpSocketCall result(std::int64_t n) noexcept { return {n, n < 0 ? errno : 0}; }
sockaddr_in address(TransportEndpoint e) noexcept {
    sockaddr_in a{};
#ifdef __APPLE__
    a.sin_len = sizeof(a);
#endif
    a.sin_family = AF_INET; a.sin_port = htons(e.port); std::memcpy(&a.sin_addr, e.ipv4.data(), 4); return a;
}
class PosixPdp final : public PdpSocketSyscalls {
    PdpSocketCall open() noexcept override { return result(::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)); }
    PdpSocketCall configure(int fd) noexcept override {
        auto flags = ::fcntl(fd, F_GETFL, 0); if (flags < 0) return result(-1);
        if (::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) return result(-1);
        flags = ::fcntl(fd, F_GETFD, 0); if (flags < 0) return result(-1);
        return result(::fcntl(fd, F_SETFD, flags | FD_CLOEXEC)); // No SO_REUSEADDR/SO_REUSEPORT/SO_BROADCAST.
    }
    PdpSocketCall bind(int fd, TransportEndpoint e) noexcept override {
        const auto a = address(e); return result(::bind(fd, reinterpret_cast<const sockaddr*>(&a), sizeof(a)));
    }
    PdpSocketCall local(int fd, TransportEndpoint& e) noexcept override {
        sockaddr_in a{}; socklen_t n = sizeof(a); const auto r = result(::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &n));
        if (r.value < 0) return r;
        if (n != sizeof(a) || a.sin_family != AF_INET) return {-1, EAFNOSUPPORT};
        std::memcpy(e.ipv4.data(), &a.sin_addr, 4); e.port = ntohs(a.sin_port); return r;
    }
    PdpSocketCall send(int fd, TransportEndpoint remote, const std::uint8_t* data, std::size_t size) noexcept override {
        const auto a = address(remote);
        return result(::sendto(fd, data, size, 0, reinterpret_cast<const sockaddr*>(&a), sizeof(a)));
    }
    PdpSocketRead receive(int fd, std::uint8_t* data, std::size_t capacity) noexcept override {
        sockaddr_in a{}; iovec v{data, capacity}; msghdr m{};
        m.msg_name = &a; m.msg_namelen = sizeof(a); m.msg_iov = &v; m.msg_iovlen = 1;
        PdpSocketRead out; out.call = result(::recvmsg(fd, &m, 0));
        if (out.call.value >= 0) {
            out.source_valid = m.msg_namelen == sizeof(a) && a.sin_family == AF_INET;
            std::memcpy(out.source.ipv4.data(), &a.sin_addr, 4); out.source.port = ntohs(a.sin_port);
            out.truncated = (m.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) != 0;
        }
        return out;
    }
    PdpSocketCall close(int fd) noexcept override { return result(::close(fd)); }
};
bool elapsed_at_least(TransportTime now, TransportTime queued, TransportTime timeout) noexcept {
    return now >= queued && now - queued >= timeout;
}
bool would_block(int error) noexcept { return error == EAGAIN || error == EWOULDBLOCK; }
bool broadcast_mac(const MacAddress& mac) noexcept { return mac == kBroadcastMac; }
} // namespace

PdpSocketSyscalls& posix_pdp_socket_syscalls() noexcept { static PosixPdp calls; return calls; }

PdpSocketIo::~PdpSocketIo() { for (auto& s : sockets_) if (s) close(s->id); }
PdpSocketIo::Socket* PdpSocketIo::find(SimResource id) noexcept {
    for (auto& s : sockets_) if (s && s->id == id) return &*s;
    return nullptr;
}
Status PdpSocketIo::create(SimResourceKind kind, SimResource& out) noexcept {
    if (kind != SimResourceKind::datagram) return Status::unsupported_profile; // No real PTP in this stage.
    auto slot = std::find_if(sockets_.begin(), sockets_.end(), [](const auto& s) { return !s.has_value(); });
    if (slot == sockets_.end()) return Status::capacity_reached;
    if (next_ == std::numeric_limits<SimResource>::max()) return Status::generation_exhausted;
    const auto opened = calls_.open();
    if (opened.value < 0) { stats_.last_error = opened.error; return Status::transport_failure; }
    const int fd = static_cast<int>(opened.value);
    ++stats_.opened; ++stats_.live;
    const auto configured = calls_.configure(fd);
    *slot = Socket{++next_, fd, {}, false};
    if (configured.value < 0) { stats_.last_error = configured.error; close((*slot)->id); return Status::transport_failure; }
    out = (*slot)->id; return Status::ok;
}
Status PdpSocketIo::bind(SimResource id, TransportEndpoint local) noexcept {
    auto* s = find(id);
    if (!s || s->bound || local.port == 0) return Status::invalid_argument;
    auto r = calls_.bind(s->fd, local);
    if (r.value < 0) { stats_.last_error = r.error; return Status::transport_failure; } // No fallback, no reuse.
    TransportEndpoint actual{};
    r = calls_.local(s->fd, actual);
    if (r.value < 0) { stats_.last_error = r.error; return Status::transport_failure; }
    if (actual.ipv4 != local.ipv4 || actual.port != local.port) { stats_.last_error = EADDRNOTAVAIL; return Status::invalid_endpoint; }
    s->local = actual; s->bound = true; return Status::ok;
}
void PdpSocketIo::close(SimResource id) noexcept {
    for (auto& s : sockets_) if (s && s->id == id) {
        const int fd = s->fd; s.reset(); --stats_.live; ++stats_.close_calls;
        const auto r = calls_.close(fd); // Never retried: an ambiguous close is reported, not repeated.
        if (r.value == 0) ++stats_.confirmed_closes; else { ++stats_.uncertain_closes; stats_.last_error = r.error; }
        return;
    }
}
Status PdpSocketIo::send(SimResource id, TransportEndpoint remote, const TransportBytes& bytes, TransportWriteResult& out) noexcept {
    auto* s = find(id); if (!s || !s->bound) return Status::invalid_endpoint;
    if (remote.port != s->local.port) return Status::invalid_endpoint; // Zero offset: logical == physical on both ends.
    if (send_policy_ != PdpSendPolicy::legacy) { ++stats_.send_refused; return Status::refused; }
    return send_once(*s, remote, bytes.data(), bytes.size(), out);
}
Status PdpSocketIo::send_gameplay(SimResource id, TransportEndpoint remote, const TransportBytes& bytes, TransportWriteResult& out) noexcept {
    auto* s = find(id); if (!s || !s->bound) return Status::invalid_endpoint;
    if (s->local.port != 20001 || remote.port != 20001 || bytes.empty()) { ++stats_.send_refused; return Status::invalid_endpoint; }
    return send_once(*s, remote, bytes.data(), bytes.size(), out);
}
SimResource PdpSocketIo::resource(std::uint16_t port) const noexcept {
    for (const auto& s : sockets_) if (s && s->bound && s->local.port == port) return s->id;
    return 0;
}
Status PdpSocketIo::send_permitted(native::SendPermit& p, TransportWriteResult& out) noexcept {
    // Consume BEFORE crossing the injected/OS boundary. A copied/reused/uncommitted permit
    // cannot send, nor can a legacy entry point bypass the native socket's independent gate.
    if (send_policy_ != PdpSendPolicy::native_permit || !p.committed_ || p.consumed_ || !p.issuer_ || p.socket_owner_ != this) {
        ++stats_.send_refused; return Status::refused;
    }
    p.consumed_ = true;
    auto* s = find(p.resource_);
    if (!s || !s->bound || s->local.port != 10000 || p.remote_.port != 10000 ||
        p.resource_ != p.stamp_.resource || p.size_ == 0 || p.size_ > p.bytes_.size()) {
        ++stats_.send_refused; return Status::invalid_endpoint;
    }
    // Record the exact arguments used below, without changing authorization or disposition.
    auto* f=send_fidelity;
    if(f && f->clock) f->tick(f->clock->now_ms());
    const bool observing=f && f->state.load()==native::FidelityState::candidate &&
        f->record.fields[native::OpId]==p.operation_.id;
    if(observing) {
        auto& r=f->record; auto& v=r.fields;
        v[native::PermitGeneration]=p.stamp_.lifetime.generation; v[native::PermitEpoch]=p.stamp_.lifetime.epoch;
        v[native::PermitRevision]=p.stamp_.lifetime.revision; v[native::PermitCore]=p.stamp_.core_generation;
        v[native::PermitRouting]=p.stamp_.routing_revision; v[native::PermitResource]=p.stamp_.resource;
        v[native::PeerGeneration]=p.peer_.generation; v[native::PeerIncarnation]=p.peer_.incarnation;
        v[native::ActualOpGeneration]=p.operation_.handle.generation; v[native::ActualOpIncarnation]=p.operation_.handle.incarnation; v[native::ActualOpId]=p.operation_.id;
        v[native::Committed]=p.committed_; v[native::Consumed]=p.consumed_;
        v[native::ActualResource]=s->id; v[native::LocalPort]=s->local.port; v[native::RemotePort]=p.remote_.port;
        r.local=s->local.ipv4; r.remote=p.remote_.ipv4; r.peer=p.peer_.mac;
        v[native::ActualSize]=p.size_; std::copy_n(p.bytes_.data(),p.size_,r.actual.data());
    }
    // send_once stores the unnormalized syscall result before any transport bookkeeping.
    return send_once(*s, p.remote_, p.bytes_.data(), p.size_, out);
}
Status PdpSocketIo::send_once(Socket& s, TransportEndpoint remote, const std::uint8_t* bytes,
                              std::size_t size, TransportWriteResult& out) noexcept {
    ++stats_.send_attempts;
    const auto r = calls_.send(s.fd, remote, bytes, size);
    if(send_fidelity && send_fidelity->state.load()==native::FidelityState::candidate &&
       send_fidelity->record.fields[native::ActualSize]!=0) {
        auto& f=*send_fidelity;
        f.record.fields[native::ResultBits]=static_cast<std::uint64_t>(r.value);
        f.record.fields[native::SavedErrno]=static_cast<std::uint64_t>(r.error);
        const auto now=f.clock ? f.clock->now_ms() : 0; f.tick(now);
        if(f.state.load()==native::FidelityState::candidate) {
            f.record.fields[native::Observed]=now;
            f.state.store(native::FidelityState::complete,std::memory_order_release);
        }
    }
    if (r.value < 0) {
        if (would_block(r.error)) ++stats_.send_would_block;
        else if (r.error == EINTR) ++stats_.send_interrupted;
        else if (r.error == EBADF || r.error == ENOTSOCK || r.error == ENETDOWN) ++stats_.send_terminal;
        else ++stats_.send_destination_error;
        out = would_block(r.error) ? TransportWriteResult{TransportWriteDisposition::would_block, 0, 0}
                                   : TransportWriteResult{TransportWriteDisposition::failure, 0, r.error};
        if (!would_block(r.error)) stats_.last_error = r.error;
        return Status::ok;
    }
    if (static_cast<std::uint64_t>(r.value) != size) {
        ++stats_.send_short; out = {TransportWriteDisposition::failure, 0, EMSGSIZE}; return Status::ok;
    }
    ++stats_.send_success;
    out = {TransportWriteDisposition::progress, size, 0}; return Status::ok;
}
Status PdpSocketIo::receive(std::uint16_t port, TransportBytes& buffer, PdpSocketRead& out) noexcept {
    for (auto& s : sockets_) if (s && s->bound && s->local.port == port) {
        ++stats_.receive_calls;
        out = calls_.receive(s->fd, buffer.data(), buffer.size());
        if (out.call.value >= 0) ++stats_.datagrams_received;
        return Status::ok;
    }
    return Status::invalid_endpoint;
}
bool PdpSocketIo::bound(std::uint16_t port) const noexcept {
    for (const auto& s : sockets_) if (s && s->bound && s->local.port == port) return true;
    return false;
}
PdpSocketStats PdpSocketIo::stats() const noexcept { return stats_; }

PdpBridge::PdpBridge(Session& session, PdpDatagramIo& io, PdpBridgeOptions options) noexcept
    : session_(session), io_(io), options_(options) {}
PdpBridge::~PdpBridge() { close(); }
std::size_t PdpBridge::pending_count() const noexcept {
    return static_cast<std::size_t>(std::count_if(pending_.begin(), pending_.end(), [](const auto& p) { return p.has_value(); }));
}
void PdpBridge::finalize(std::size_t slot, Status status, std::int32_t error, Status bookkeeping) noexcept {
    if (!pending_[slot]) return;
    const auto p = *pending_[slot]; pending_[slot].reset();
    if(p.registration_mask) {
        const auto observer=registration_observer.load(std::memory_order_relaxed);
        if(observer) for(unsigned bit=0;bit<6;++bit) if(p.registration_mask&(1U<<bit)) {
            const unsigned key=bit<3?0x6003+bit:bit==3?0x6101:bit==4?0x6201:0x6202;
            std::uint64_t inc=0;
            for(std::size_t i=0;i<p.stamp.count;++i)if(p.stamp.peers[i].mac==p.destination)inc=p.stamp.peers[i].incarnation;
            observer({"registration.tx_final",p.stamp.lifetime.generation,inc,p.operation.id,
                p.stamp.lifetime.epoch,p.stamp.lifetime.revision,p.destination,p.destination,key,0,p.registration_bytes,
                static_cast<int>(status),error,10000,p.remote.port});
        }
    }
    if (p.native) {
        if (status == Status::cancelled) ++stats_.native_flushed;
        else if (status == Status::timeout) ++stats_.native_expired;
        else if (status == Status::refused) ++stats_.native_refused;
        else if (status != Status::ok && status != Status::transport_failure && status != Status::would_block) ++stats_.native_stale;
    }
    // Capacity was reserved at submission: pending + completed never exceeds options_.completions.
    completed_[completed_count_++] = {p.operation, p.destination, p.remote, status, error, bookkeeping};
    if (status == Status::ok) ++stats_.sends_completed;
    else if (status == Status::transport_failure) ++stats_.sends_failed;
    else ++stats_.sends_finalized;
}
void PdpBridge::degrade(Status reason) noexcept {
    for (std::size_t i = 0; i < pending_.size(); ++i) if (pending_[i]) finalize(i, reason);
    if (state_ == PdpBridgeState::open) state_ = PdpBridgeState::degraded;
}
bool PdpBridge::healthy() noexcept {
    if (state_ != PdpBridgeState::open) return false;
    if (receive_failure_) { degrade(Status::transport_failure); return false; }
    const auto h = session_.health();
    if (!h.backend_joined || h.requires_control_closure) { degrade(Status::invalid_state); return false; }
    if (h.generation != lobby_.generation) { degrade(Status::stale_generation); return false; }
    if (!io_.bound(10000) || !io_.bound(20001)) { degrade(Status::transport_failure); return false; }
    return true;
}
Status PdpBridge::open() noexcept {
    if (state_ != PdpBridgeState::closed) return Status::invalid_state; // Degraded needs close(); uncertain never reopens.
    if (options_.pending_sends == 0 || options_.pending_sends > pending_.size() ||
        options_.completions < options_.pending_sends || options_.completions > completed_.size() ||
        options_.receive_budget == 0 || options_.receive_budget > 64) return Status::invalid_argument;
    if (completed_count_ != 0) return Status::capacity_reached; // Undrained results from a previous lifetime.
    SessionSnapshot snapshot; auto s = session_.snapshot(snapshot); if (s != Status::ok) return s;
    // The capability is an explicit configuration opt-in on both sides; never inferred from joining.
    if (snapshot.configuration.experimental_hall != options_.experimental_hall) return Status::invalid_argument;
    try { buffer_.assign(kReceiveBuffer, 0); } catch (const std::bad_alloc&) { return Status::resource_exhausted; }
    timeout_ms_ = snapshot.configuration.pdp.write_timeout_ms;
    const auto uncertain = io_.stats().uncertain_closes;
    TransportHandle lobby{}, gameplay{};
    s = session_.pdp_acquire(10000, lobby);
    if (s == Status::ok) {
        s = session_.pdp_acquire(20001, gameplay);
        if (s != Status::ok) session_.pdp_release(lobby);
    }
    if (io_.stats().uncertain_closes != uncertain) { state_ = PdpBridgeState::closure_uncertain; return Status::transport_failure; }
    if (s != Status::ok) return s;
    lobby_ = lobby; gameplay_ = gameplay; uncertain_baseline_ = uncertain; state_ = PdpBridgeState::open; return Status::ok;
}
Status PdpBridge::close() noexcept {
    if (send_fidelity_ && send_fidelity_->state.load()==native::FidelityState::candidate)
        send_fidelity_->state.store(native::FidelityState::inconclusive);
    if (state_ == PdpBridgeState::closed) return Status::ok;
    if (state_ == PdpBridgeState::closure_uncertain) return Status::transport_failure; // Never retried.
    if (receive_failure_) {
        // The native owner has revoked delivery before calling close. Preserve the original
        // endpoint/errno failure report, now safely allowing Session to invalidate and close it.
        const auto failure = *receive_failure_; receive_failure_.reset();
        (void)session_.pdp_failed(failure.handle, failure.error);
    }
    for (std::size_t i = 0; i < pending_.size(); ++i) if (pending_[i]) {
        session_.pdp_cancel(pending_[i]->operation);
        finalize(i, Status::cancelled);
    }
    const auto a = session_.pdp_release(lobby_), b = session_.pdp_release(gameplay_);
    lobby_ = {}; gameplay_ = {};
    const auto stats = io_.stats();
    if (stats.uncertain_closes != uncertain_baseline_) { state_ = PdpBridgeState::closure_uncertain; return Status::transport_failure; }
    if (stats.live != 0) { state_ = PdpBridgeState::degraded; return a != Status::ok ? a : (b != Status::ok ? b : Status::invalid_state); }
    // Logical release may already have happened through invalidation; physical closure is what is attested.
    state_ = PdpBridgeState::closed; return Status::ok;
}
Status PdpBridge::submit_lobby(const MacAddress& destination, LobbyInput input, PdpBridgeSubmit& out) noexcept {
    if (!healthy()) return Status::invalid_state;
    // Stage 4C.3C (review refinement 2): enforced receive-only transport. The gate sits before
    // every preflight, reservation and socket operation, so a receive-only bridge cannot
    // transmit even by accidental or future submission. unsupported_profile mirrors the
    // existing "capability not enabled" status used for the TCP/data-plane opt-outs.
    if (!options_.transmit || options_.native_permits) return Status::unsupported_profile;
    if (input.size != 0 && input.data == nullptr) return Status::invalid_argument;
    if (input.size > kMaxPdpDatagram) return Status::too_large;
    // Routing preflight uses the codec's own validated parser (same allowlist/gate as translation).
    // Stage 4C.3B.1 (review M1): shared with Session::translate_outbound_lobby, so the dry-run
    // translation and this transmission path apply identical routing rules.
    LobbyContext context{}; context.direction = LobbyDirection::native_to_psp; context.experimental_hall = options_.experimental_hall;
    LobbyRoute route{};
    const auto routed = preflight_outbound_lobby_route(context, destination, input, route);
    if (routed != Status::ok) return routed;
    // Reserve a full fan-out of pending slots and terminal-result capacity before admission.
    const std::size_t pending = pending_count(), fanout = kMaxPeers - 1;
    if (options_.pending_sends - pending < fanout || options_.completions - pending - completed_count_ < fanout)
        return Status::capacity_reached;
    std::vector<TransportOperation> operations;
    const auto s = session_.send_lobby(lobby_, destination, input, operations);
    if (s != Status::ok) return s;
    PdpBridgeSubmit submitted;
    try { submitted.operations = operations; }
    catch (const std::bad_alloc&) { for (const auto op : operations) session_.pdp_cancel(op); return Status::resource_exhausted; }
    const auto now = session_.health().now;
    for (const auto op : operations) {
        Pending p{op, {}, {}, now};
        PdpPendingSend meta;
        if (session_.pdp_pending(op, meta) == Status::ok) { p.destination = meta.destination; p.remote = meta.remote; }
        for (std::size_t i = 0; i < options_.pending_sends; ++i) if (!pending_[i]) { pending_[i] = p; break; }
    }
    out = std::move(submitted);
    return Status::ok;
}
Status PdpBridge::submit_native_lobby(const native::OutboundLobbyEntry& entry, PdpBridgeSubmit& out) noexcept {
    if (!options_.transmit || !options_.native_permits) return Status::unsupported_profile;
    if (!healthy()) return Status::invalid_state;
    if (!native::outbound_lobby_eligible(entry.bytes.data(), entry.size)) return Status::unsupported_schema;
    const auto& stamp = entry.stamp;
    if (stamp.count == 0 || stamp.count > kMaxPeers - 1 || stamp.resource != lobby_resource() ||
        stamp.core_generation != lobby_.generation || stamp.routing_revision != session_.routing_revision()) return Status::retiring_identity;
    const auto pending = pending_count();
    if (options_.pending_sends - pending < stamp.count || options_.completions - pending - completed_count_ < stamp.count)
        return Status::capacity_reached;
    PdpFrozenRoute route; route.generation = stamp.core_generation; route.revision = stamp.routing_revision;
    route.resource = stamp.resource; route.count = stamp.count; route.ipv4 = stamp.ipv4;
    for (std::size_t i = 0; i < stamp.count; ++i) route.peers[i] = stamp.peers[i].mac;
    PdpBridgeSubmit submitted;
    const auto status = session_.send_lobby_frozen(lobby_, entry.destination.broadcast ? kBroadcastMac : entry.destination.mac,
        {entry.bytes.data(), entry.size}, route, submitted.operations);
    if (status != Status::ok) return status;
    for (std::size_t n = 0; n < submitted.operations.size(); ++n) {
        Pending p{submitted.operations[n], route.peers[n], {route.ipv4[n], 10000}, entry.enqueued_ms, stamp, true};
        p.registration_mask=registration_mask(entry.bytes.data(),entry.size,true);p.registration_bytes=entry.size;
        registration_note("registration.destination",entry.bytes.data(),entry.size,true,stamp.lifetime.generation,
            route.peers[n],stamp.peers[n].incarnation,0,p.operation.id,stamp.lifetime.epoch,stamp.lifetime.revision);
        for (std::size_t i = 0; i < options_.pending_sends; ++i) if (!pending_[i]) { pending_[i] = p; break; }
    }
    if(send_fidelity_ && send_fidelity_->clock) {
        auto& f=*send_fidelity_; const auto now=f.clock->now_ms(); f.tick(now);
        if(f.state.load()==native::FidelityState::armed && !submitted.operations.empty()) {
            LobbyReceiveEvidence identities;
            if(session_.diagnostic_identities(identities)) {
                auto& r=f.record; auto& v=r.fields;
                v[native::Selected]=now; v[native::Queued]=entry.enqueued_ms; v[native::Sequence]=entry.sequence;
                v[native::Generation]=stamp.lifetime.generation; v[native::Epoch]=stamp.lifetime.epoch; v[native::Revision]=stamp.lifetime.revision;
                v[native::Core]=stamp.core_generation; v[native::Routing]=stamp.routing_revision; v[native::Resource]=stamp.resource;
                v[native::Broadcast]=entry.destination.broadcast; r.outer=entry.destination.mac;
                v[native::AdmissionPeerGeneration]=stamp.peers[0].generation; v[native::AdmissionPeerIncarnation]=stamp.peers[0].incarnation;
                r.admitted_peer=route.peers[0]; r.admitted_remote=route.ipv4[0];
                v[native::RosterCount]=identities.peers; r.macs=identities.macs; r.ips=identities.ipv4;
                v[native::OriginalSize]=entry.size; std::copy_n(entry.bytes.data(),entry.size,r.original.data());
                const auto op=submitted.operations.front(); v[native::OpGeneration]=op.handle.generation;
                v[native::OpIncarnation]=op.handle.incarnation; v[native::OpId]=op.id;
                f.state.store(native::FidelityState::candidate);
            } else f.state.store(native::FidelityState::inconclusive);
        }
    }
    ++stats_.native_parents; stats_.native_destinations += submitted.operations.size();
    out = std::move(submitted); return Status::ok;
}
void PdpBridge::cancel_native_sends() noexcept {
    for (std::size_t i = 0; i < pending_.size(); ++i) if (pending_[i] && pending_[i]->native) {
        (void)session_.pdp_cancel(pending_[i]->operation); finalize(i, Status::cancelled);
    }
}
Status PdpBridge::prepare_native_send(native::SendPermit& permit) noexcept {
    if (permit.committed_) return Status::invalid_state;
    permit.prepared_ = permit.consumed_ = false; permit.issuer_ = nullptr;
    if (!options_.native_permits || !options_.transmit || !healthy()) return Status::invalid_state;
    for (std::size_t n = 0; n < pending_.size(); ++n) {
        // Slot reuse must not reorder destinations or later parent datagrams.
        std::size_t slot = pending_.size();
        for (std::size_t i = 0; i < pending_.size(); ++i) if (pending_[i] && pending_[i]->native &&
            (slot == pending_.size() || pending_[i]->operation.id < pending_[slot]->operation.id)) slot = i;
        if (slot == pending_.size()) return Status::would_block;
        const auto p = *pending_[slot];
        if (elapsed_at_least(session_.health().now, p.queued, timeout_ms_)) {
            (void)session_.pdp_cancel(p.operation); finalize(slot, Status::timeout); continue;
        }
        PdpPendingSend send;
        auto status = session_.pdp_pending(p.operation, send);
        if (status == Status::ok && (p.stamp.routing_revision != session_.routing_revision() ||
            p.stamp.core_generation != session_.health().generation || p.stamp.resource != lobby_resource())) status = Status::retiring_identity;
        if (status != Status::ok) {
            (void)session_.pdp_cancel(p.operation);
            finalize(slot, elapsed_at_least(session_.health().now, p.queued, timeout_ms_) ? Status::timeout : status); continue;
        }
        if (send.resource != p.stamp.resource || send.destination != p.destination || send.remote.ipv4 != p.remote.ipv4 ||
            send.remote.port != 10000 || send.source_port != 10000 || send.bytes.empty() || send.bytes.size() > permit.bytes_.size()) {
            (void)session_.pdp_cancel(p.operation); finalize(slot, Status::refused); continue;
        }
        permit.socket_owner_ = &io_; permit.stamp_ = p.stamp; permit.operation_ = p.operation; permit.remote_ = p.remote; permit.resource_ = send.resource;
        for (std::size_t i = 0; i < p.stamp.count; ++i) if (p.stamp.peers[i].mac == p.destination) permit.peer_ = p.stamp.peers[i];
        if(send_fidelity_ && send_fidelity_->state.load()==native::FidelityState::candidate &&
           send_fidelity_->record.fields[native::OpId]==p.operation.id) {
            auto& r=send_fidelity_->record; r.fields[native::TranslatedSize]=send.bytes.size();
            std::copy(send.bytes.begin(),send.bytes.end(),r.translated.begin());
        }
        permit.size_ = send.bytes.size(); std::copy(send.bytes.begin(), send.bytes.end(), permit.bytes_.begin());
        permit.prepared_ = true; return Status::ok;
    }
    return Status::would_block;
}
Status PdpBridge::finish_native_send(native::SendPermit& p, bool authorized) noexcept {
    for (std::size_t i = 0; i < pending_.size(); ++i) if (pending_[i] && pending_[i]->native && same_operation(pending_[i]->operation, p.operation_)) {
        if (!authorized || !p.committed_ || !p.prepared_) {
            (void)session_.pdp_cancel(p.operation_); finalize(i, Status::refused); p.prepared_ = false; return Status::refused;
        }
        ++stats_.permits_committed; stats_.in_flight = 1;
        TransportWriteResult w;
        const auto sent = io_.send_permitted(p, w);
        registration_note("registration.tx_call",p.bytes_.data(),p.size_,false,p.stamp_.lifetime.generation,
            p.peer_.mac,p.peer_.incarnation,static_cast<int>(w.disposition),p.operation_.id,
            p.stamp_.lifetime.epoch,p.stamp_.lifetime.revision,w.error,10000,p.remote_.port);
        // In-flight physical ownership settles before any Session call can invalidate or
        // release resources. This short Adapter transaction performs no I/O or callbacks.
        p.issuer_->settle_send(p);
        stats_.in_flight = 0; p.prepared_ = false;
        if (sent != Status::ok) {
            (void)session_.pdp_cancel(p.operation_); finalize(i, Status::refused); return sent;
        }
        // Native one-shot policy: EAGAIN and EINTR are terminal, never retried. Retain
        // physical success independently of any later Session bookkeeping failure.
        const bool blocked = w.disposition == TransportWriteDisposition::would_block;
        const auto report = blocked ? TransportWriteResult{TransportWriteDisposition::failure, 0, EAGAIN} : w;
        const auto bookkeeping = session_.pdp_report(p.operation_, report);
        finalize(i, blocked ? Status::would_block : w.disposition == TransportWriteDisposition::progress ? Status::ok : Status::transport_failure,
                 blocked ? EAGAIN : w.error, bookkeeping);
        if (w.disposition == TransportWriteDisposition::failure && (w.error == EBADF || w.error == ENOTSOCK || w.error == ENETDOWN)) {
            // Same deferred-cleanup contract as terminal receive: owner revokes first.
            receive_failure_ = ReceiveFailure{lobby_, w.error}; return Status::transport_failure;
        }
        return Status::ok;
    }
    return Status::stale_operation;
}
Status PdpBridge::cancel(TransportOperation op) noexcept {
    for (std::size_t i = 0; i < pending_.size(); ++i) if (pending_[i] && same_operation(pending_[i]->operation, op)) {
        const auto s = session_.pdp_cancel(op);
        finalize(i, Status::cancelled);
        return s == Status::ok || s == Status::stale_operation ? Status::ok : s;
    }
    return Status::stale_operation;
}
void PdpBridge::flush_sends() noexcept {
    for (std::size_t i = 0; i < pending_.size(); ++i) {
        if (!pending_[i]) continue;
        const auto& p = *pending_[i];
        PdpPendingSend send;
        const auto s = session_.pdp_pending(p.operation, send);
        if (s != Status::ok) {
            // Finalized by PdpTransport (timeout, peer removal) or generation loss; reason derived from
            // the Session clock and the configured write timeout, never from an independent clock.
            Status reason = s;
            if (s == Status::stale_operation)
                reason = elapsed_at_least(session_.health().now, p.queued, timeout_ms_) ? Status::timeout : Status::retiring_identity;
            finalize(i, reason); continue;
        }
        TransportWriteResult w;
        if (io_.send(send.resource, send.destination, send.remote, send.bytes, w) != Status::ok) w = {TransportWriteDisposition::failure, 0, EINVAL};
        if (w.disposition == TransportWriteDisposition::would_block) continue; // Retried until the deadline.
        // The local send result is kept even if Session bookkeeping fails afterwards.
        const auto bookkeeping = session_.pdp_report(p.operation, w);
        finalize(i, w.disposition == TransportWriteDisposition::progress ? Status::ok : Status::transport_failure, w.error, bookkeeping);
    }
}
Status PdpBridge::read_endpoint(TransportHandle handle, std::uint16_t port, bool defer_failure) noexcept {
    for (std::size_t n = 0; n < options_.receive_budget; ++n) {
        PdpSocketRead r;
        const auto received = io_.receive(port, buffer_, r);
        if (received != Status::ok) return received;
        if (r.call.value < 0) {
            if (would_block(r.call.error) || r.call.error == EINTR) return Status::ok;
            if (defer_failure) receive_failure_ = ReceiveFailure{handle, r.call.error};
            else (void)session_.pdp_failed(handle, r.call.error); // Legacy eager endpoint cleanup.
            return Status::transport_failure;
        }
        ++stats_.received;
        const auto size = static_cast<std::size_t>(r.call.value);
        if(port==10000) registration_note("registration.transport_read",buffer_.data(),std::min(size,buffer_.size()),false,
            session_.health().generation,r.source_mac?*r.source_mac:MacAddress{},0,
            !r.source_valid?1:r.source.port!=port?2:r.truncated?3:0,0,0,0,0,r.source.port,port);
        if (!r.source_valid) { ++stats_.rejected_source; continue; }
        if (r.source.port != port) { ++stats_.rejected_endpoint; continue; } // Logical source must match (offset 0).
        if (r.truncated || size > kMaxPdpDatagram) { ++stats_.rejected_truncated; continue; }
        if (r.source_mac) ++stats_.received_by_mac;
        const auto s = r.source_mac ? session_.pdp_incoming_from(handle, *r.source_mac, r.source.port, port, {buffer_.data(), size})
                                    : session_.pdp_incoming(handle, r.source, port, {buffer_.data(), size}, false);
        if(port==10000) registration_note("registration.transport_admit",buffer_.data(),size,false,
            session_.health().generation,r.source_mac?*r.source_mac:MacAddress{},0,static_cast<int>(s),0,0,0,0,r.source.port,port);
        if (s == Status::not_found || s == Status::missing_membership || s == Status::local_identity ||
            s == Status::retiring_identity || s == Status::identity_conflict) { ++stats_.rejected_source; continue; }
        if (s != Status::ok) { ++stats_.rejected_other; continue; }
        ++stats_.transport_accepted;
        if (port == 20001 && options_.gameplay) { ++stats_.gameplay_received; continue; } // Left for receive_gameplay.
        if (port == 20001) { // Gameplay schemas are not established: consumed, never delivered or translated.
            PdpDatagram dropped;
            if (session_.pdp_receive(handle, kMaxPdpDatagram, dropped, true).status == Status::ok) ++stats_.gameplay_dropped;
        }
    }
    return Status::ok;
}
Status PdpBridge::send_gameplay(const MacAddress& destination, TransportInput frame, std::size_t& sent) noexcept {
    sent = 0;
    if (!options_.gameplay || !options_.transmit) return Status::unsupported_profile;
    if (!healthy()) return Status::invalid_state;
    std::vector<TransportOperation> ops;
    auto status = session_.pdp_send_gameplay(gameplay_, destination, frame, ops);
    if (status != Status::ok) { ++stats_.gameplay_send_failed; return status; }
    if (ops.empty()) { ++stats_.gameplay_filtered; return Status::ok; }
    for (const auto op : ops) {
        PdpPendingSend send; TransportWriteResult w{TransportWriteDisposition::failure, 0, EINVAL};
        if (session_.pdp_pending(op, send) == Status::ok) (void)io_.send_gameplay(send.resource, send.destination, send.remote, send.bytes, w);
        // One-shot: EAGAIN/EINTR are reported as failures, never retried (unreliable channel).
        const auto report = w.disposition == TransportWriteDisposition::would_block ? TransportWriteResult{TransportWriteDisposition::failure, 0, EAGAIN} : w;
        (void)session_.pdp_report(op, report);
        if (report.disposition == TransportWriteDisposition::progress) { ++sent; ++stats_.gameplay_sent; } else ++stats_.gameplay_send_failed;
    }
    return Status::ok;
}
SessionLobbyReceiveResult PdpBridge::receive_gameplay(NativeLobbyDatagram& out) noexcept {
    if (!options_.gameplay) return {Status::unsupported_profile, false};
    if (!healthy()) return {Status::invalid_state, false};
    for (std::size_t n = 0; n < 16; ++n) {
        PdpDatagram d;
        const auto r = session_.pdp_receive_gameplay(gameplay_, d);
        if (r.status != Status::ok) return {r.status, false};
        if (d.bytes.empty()) { ++stats_.gameplay_filtered; continue; }
        NativeLobbyDatagram native;
        native.generation = d.generation; native.source = d.source; native.source_port = d.source_port;
        native.destination_port = d.destination_port; native.bytes = std::move(d.bytes);
        if (encode_unicast(native.source, native.source_alias) != Status::ok) { ++stats_.gameplay_filtered; continue; }
        out = std::move(native); return {Status::ok, true};
    }
    return {Status::would_block, false};
}
Status PdpBridge::pump() noexcept {
    if (!healthy()) return Status::invalid_state;
    if (!options_.native_permits) flush_sends();
    (void)read_endpoint(lobby_, 10000);
    (void)read_endpoint(gameplay_, 20001);
    return healthy() ? Status::ok : Status::invalid_state;
}
Status PdpBridge::pump_receive_only() noexcept {
    if (options_.transmit && !options_.native_permits) return Status::unsupported_profile;
    if (receive_failure_) return Status::transport_failure;
    if (!healthy()) return Status::invalid_state;
    // No Session/pdp_failed call on a terminal recv error here: publish detection to the owner
    // before resource invalidation. It revokes Adapter eligibility before invoking close().
    auto s = read_endpoint(lobby_, 10000, true);
    if (s != Status::ok) return s;
    s = read_endpoint(gameplay_, 20001, true);
    if (s != Status::ok) return s;
    return healthy() ? Status::ok : Status::invalid_state;
}
Status PdpBridge::receive_lobby(NativeLobbyDatagram& out) noexcept {
    return receive_lobby_result(out).status;
}
SessionLobbyReceiveResult PdpBridge::receive_lobby_result(NativeLobbyDatagram& out, LobbyReceiveEvidence* evidence) noexcept {
    if (evidence) evidence->valid = false;
    if (!healthy()) return {Status::invalid_state, false};
    PdpDatagram d;
    const auto r = session_.receive_lobby(lobby_, d, evidence);
    if (r.status != Status::ok) { if (r.consumed) ++stats_.lobby_rejected; return r; }
    NativeLobbyDatagram native;
    native.generation = d.generation; native.source = d.source; native.source_port = d.source_port;
    native.destination_port = d.destination_port; native.bytes = std::move(d.bytes);
    if (!broadcast_mac(d.source)) encode_unicast(d.source, native.source_alias);
    out = std::move(native); ++stats_.lobby_translated; return {Status::ok, true};
}
Status PdpBridge::discard_receive_step(PdpReceiveBarrier& p, std::size_t& remaining, const native::ReceiveContext* diagnostic_context) noexcept {
    const auto token=diagnostic_context?diagnostic_context->token:native::ReceiveToken{};
    if (!healthy() || (options_.transmit && !options_.native_permits)) return Status::invalid_state;
    if (!p.staging_cleared) {
        // The transport owns at most 32 staged records total. No physical reads or other
        // producers run during this barrier. A 33rd probe proves the staging queue is empty.
        for (const auto h : {lobby_, gameplay_}) {
            bool empty = false;
            for (std::size_t n = 0; n <= 32; ++n) {
                PdpDatagram d;
                const auto r = session_.pdp_receive(h, kMaxPdpDatagram, d, true);
                if (r.status == Status::would_block) { empty = true; break; }
                if (r.status != Status::ok) return r.status;
                registration_note("registration.barrier_staged",d.bytes.data(),d.bytes.size(),false,
                    token.generation,d.source,0,0,0,token.epoch,token.revision,0,d.source_port,d.destination_port);
                ++p.staged_discarded;
            }
            if (!empty) return Status::capacity_reached;
        }
        p.staging_cleared = true;
    }
    const std::array<std::uint16_t, 2> ports{{10000, 20001}};
    for (std::size_t i = 0; i < ports.size(); ++i) {
        for (std::size_t n = 0; !p.empty[i] && n < 8 && remaining != 0; ++n) {
            PdpSocketRead r;
            --remaining; ++p.socket_calls;
            const auto s = io_.receive(ports[i], buffer_, r);
            if (s != Status::ok) return s;
            if (r.call.value >= 0) {
                if(ports[i]==10000) registration_note("registration.barrier_socket",buffer_.data(),
                    std::min(static_cast<std::size_t>(r.call.value),buffer_.size()),false,token.generation,
                    r.source_mac?*r.source_mac:MacAddress{},0,0,0,token.epoch,token.revision,0,r.source.port,ports[i]);
                ++p.socket_discarded; continue; } // Includes empty/malformed/truncated datagrams.
            if (would_block(r.call.error)) { p.empty[i] = true; break; }
            if (r.call.error == EINTR) continue; // Budget consumed; no emptiness proof.
            session_.pdp_failed(i == 0 ? lobby_ : gameplay_, r.call.error);
            return Status::transport_failure;
        }
    }
    return p.empty[0] && p.empty[1] ? Status::ok : Status::would_block;
}
Status PdpBridge::drain_sends(std::vector<PdpBridgeSend>& out) noexcept {
    try { out.assign(completed_.begin(), completed_.begin() + static_cast<std::ptrdiff_t>(completed_count_)); }
    catch (const std::bad_alloc&) { return Status::resource_exhausted; } // Results retained for a later drain.
    completed_count_ = 0; return Status::ok;
}
PdpBridgeStats PdpBridge::stats() const noexcept {
    auto s = stats_; s.pending = pending_count(); s.completions = completed_count_; return s;
}
} // namespace mhnet
