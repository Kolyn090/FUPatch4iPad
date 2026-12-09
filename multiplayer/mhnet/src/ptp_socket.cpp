#include "mhnet/ptp_socket.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace mhnet {
namespace {
PtpSocketCall result(std::int64_t n) noexcept { return {n, n < 0 ? errno : 0}; }
sockaddr_in address(TransportEndpoint e) noexcept {
    sockaddr_in a{};
#ifdef __APPLE__
    a.sin_len = sizeof(a);
#endif
    a.sin_family = AF_INET; a.sin_port = htons(e.port); std::memcpy(&a.sin_addr, e.ipv4.data(), 4); return a;
}
bool would_block(int error) noexcept { return error == EAGAIN || error == EWOULDBLOCK || error == EINTR; }

class PosixPtp final : public PtpSocketSyscalls {
    PtpSocketCall open() noexcept override { return result(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)); }
    PtpSocketCall configure(int fd) noexcept override {
        auto flags = ::fcntl(fd, F_GETFL, 0); if (flags < 0) return result(-1);
        if (::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) return result(-1);
        flags = ::fcntl(fd, F_GETFD, 0); if (flags < 0) return result(-1);
        if (::fcntl(fd, F_SETFD, flags | FD_CLOEXEC) < 0) return result(-1);
        int one = 1;
        if (::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one)) < 0) return result(-1); // As PPSSPP PTP.
#ifdef SO_NOSIGPIPE
        if (::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one)) < 0) return result(-1);
#endif
        return {0, 0};
    }
    PtpSocketCall bind(int fd, TransportEndpoint e) noexcept override {
        const auto a = address(e); return result(::bind(fd, reinterpret_cast<const sockaddr*>(&a), sizeof(a)));
    }
    PtpSocketCall listen(int fd) noexcept override { return result(::listen(fd, 4)); }
    PtpSocketCall connect(int fd, TransportEndpoint e) noexcept override {
        const auto a = address(e);
        const auto r = result(::connect(fd, reinterpret_cast<const sockaddr*>(&a), sizeof(a)));
        return r.value < 0 && (r.error == EINPROGRESS || r.error == EINTR) ? PtpSocketCall{0, 0} : r;
    }
    PtpSocketCall connected(int fd) noexcept override {
        pollfd p{fd, POLLOUT, 0};
        const auto n = ::poll(&p, 1, 0);
        if (n < 0) return errno == EINTR ? PtpSocketCall{0, 0} : result(-1);
        if (n == 0) return {0, 0};
        int error = 0; socklen_t size = sizeof(error);
        if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) < 0) return result(-1);
        if (error != 0) return {-1, error};
        sockaddr_in peer{}; socklen_t ps = sizeof(peer);
        if (::getpeername(fd, reinterpret_cast<sockaddr*>(&peer), &ps) < 0) return result(-1);
        return {1, 0};
    }
    PtpSocketCall accept(int fd, TransportEndpoint& remote) noexcept override {
        sockaddr_in a{}; socklen_t n = sizeof(a);
        const auto r = result(::accept(fd, reinterpret_cast<sockaddr*>(&a), &n));
        if (r.value >= 0) {
            if (n != sizeof(a) || a.sin_family != AF_INET) { ::close(static_cast<int>(r.value)); return {-1, EAFNOSUPPORT}; }
            std::memcpy(remote.ipv4.data(), &a.sin_addr, 4); remote.port = ntohs(a.sin_port);
        }
        return r;
    }
    PtpSocketCall send(int fd, const std::uint8_t* data, std::size_t size) noexcept override {
#ifdef MSG_NOSIGNAL
        return result(::send(fd, data, size, MSG_NOSIGNAL));
#else
        return result(::send(fd, data, size, 0));
#endif
    }
    PtpSocketCall receive(int fd, std::uint8_t* data, std::size_t capacity) noexcept override {
        return result(::recv(fd, data, capacity, 0));
    }
    PtpSocketCall close(int fd) noexcept override { return result(::close(fd)); }
};
} // namespace

PtpSocketSyscalls& posix_ptp_socket_syscalls() noexcept { static PosixPtp calls; return calls; }

PtpSocketIo::~PtpSocketIo() { for (auto& s : sockets_) if (s) close(s->id); }
PtpSocketIo::Socket* PtpSocketIo::find(SimResource id) noexcept {
    for (auto& s : sockets_) if (s && s->id == id) return &*s;
    return nullptr;
}
void PtpSocketIo::close_fd(int fd) noexcept {
    ++stats_.close_calls;
    const auto r = calls_.close(fd); // Never retried: an ambiguous close is reported, not repeated.
    if (r.value == 0) ++stats_.confirmed_closes; else { ++stats_.uncertain_closes; stats_.last_error = r.error; }
}
PtpSocketCall PtpSocketIo::configured(PtpSocketCall opened) noexcept {
    if (opened.value < 0) return opened;
    const auto c = calls_.configure(static_cast<int>(opened.value));
    if (c.value < 0) { close_fd(static_cast<int>(opened.value)); return {-1, c.error}; }
    return opened;
}
Status PtpSocketIo::create(SimResourceKind kind, SimResource& out) noexcept {
    if (kind != SimResourceKind::stream) return Status::unsupported_profile;
    auto slot = std::find_if(sockets_.begin(), sockets_.end(), [](const auto& s) { return !s.has_value(); });
    if (slot == sockets_.end()) return Status::capacity_reached;
    if (next_ == ~SimResource{0}) return Status::generation_exhausted;
    const auto opened = configured(calls_.open());
    if (opened.value < 0) { stats_.last_error = opened.error; return Status::transport_failure; }
    ++stats_.opened; ++stats_.live;
    *slot = Socket{next_++, static_cast<int>(opened.value)};
    out = (*slot)->id; return Status::ok;
}
Status PtpSocketIo::bind(SimResource id, TransportEndpoint local) noexcept {
    auto* s = find(id); if (!s || s->bound) return Status::invalid_argument;
    const auto r = calls_.bind(s->fd, local);
    if (r.value < 0) { stats_.last_error = r.error; return Status::transport_failure; }
    s->bound = true; return Status::ok;
}
Status PtpSocketIo::listen(SimResource id) noexcept {
    auto* s = find(id); if (!s || !s->bound || s->listening || s->connecting) return Status::invalid_argument;
    const auto r = calls_.listen(s->fd);
    if (r.value < 0) { stats_.last_error = r.error; return Status::transport_failure; }
    s->listening = true; return Status::ok;
}
Status PtpSocketIo::request_connect(SimResource id, TransportEndpoint remote) noexcept {
    auto* s = find(id); if (!s || s->listening || s->connecting) return Status::invalid_argument;
    const auto r = calls_.connect(s->fd, remote);
    if (r.value < 0) { ++stats_.connect_failures; stats_.last_error = r.error; return Status::transport_failure; }
    s->connecting = true; return Status::ok;
}
Status PtpSocketIo::request_accept(SimResource id) noexcept {
    auto* s = find(id); return s && s->listening ? Status::ok : Status::invalid_argument;
}
Status PtpSocketIo::accept(SimResource listener, SimResource& out) noexcept {
    auto* l = find(listener); if (!l || !l->listening || l->staged < 0) return Status::invalid_state;
    auto slot = std::find_if(sockets_.begin(), sockets_.end(), [](const auto& s) { return !s.has_value(); });
    if (slot == sockets_.end() || next_ == ~SimResource{0}) {
        close_fd(l->staged); l->staged = -1; return Status::capacity_reached;
    }
    *slot = Socket{next_++, l->staged, true}; l->staged = -1;
    ++stats_.accepted; ++stats_.live;
    out = (*slot)->id; return Status::ok;
}
void PtpSocketIo::close(SimResource id) noexcept {
    for (auto& s : sockets_) if (s && s->id == id) {
        const int fd = s->fd, staged = s->staged; s.reset(); --stats_.live;
        if (staged >= 0) close_fd(staged);
        close_fd(fd);
        return;
    }
}
Status PtpSocketIo::poll_connect(SimResource id, int& error) noexcept {
    auto* s = find(id); if (!s || !s->connecting) return Status::invalid_state;
    const auto r = calls_.connected(s->fd);
    if (r.value == 0) return Status::would_block;
    if (r.value < 0) { error = r.error; ++stats_.connect_failures; stats_.last_error = r.error; return Status::transport_failure; }
    s->connecting = false; return Status::ok;
}
Status PtpSocketIo::poll_accept(SimResource id, TransportEndpoint& remote, int& error) noexcept {
    auto* s = find(id); if (!s || !s->listening) return Status::invalid_state;
    if (s->staged >= 0) { remote = s->staged_remote; return Status::ok; }
    TransportEndpoint r{};
    const auto a = configured(calls_.accept(s->fd, r));
    if (a.value < 0) {
        if (would_block(a.error) || a.error == ECONNABORTED) return Status::would_block;
        error = a.error; ++stats_.accept_failures; stats_.last_error = a.error; return Status::transport_failure;
    }
    s->staged = static_cast<int>(a.value); s->staged_remote = r; remote = r; return Status::ok;
}
Status PtpSocketIo::write(SimResource id, const std::uint8_t* data, std::size_t size, TransportWriteResult& out) noexcept {
    auto* s = find(id); if (!s || s->listening || s->connecting) return Status::invalid_state;
    const auto r = calls_.send(s->fd, data, size);
    if (r.value >= 0) { out = {TransportWriteDisposition::progress, static_cast<std::size_t>(r.value), 0}; stats_.send_bytes += static_cast<std::uint64_t>(r.value); }
    else if (would_block(r.error)) out = {TransportWriteDisposition::would_block, 0, 0};
    else { out = {TransportWriteDisposition::failure, 0, r.error}; ++stats_.io_failures; stats_.last_error = r.error; }
    return Status::ok;
}
Status PtpSocketIo::read(SimResource id, std::uint8_t* data, std::size_t capacity, std::size_t& got, bool& eof, int& error) noexcept {
    got = 0; eof = false;
    auto* s = find(id); if (!s || s->listening || s->connecting || capacity == 0) return Status::invalid_state;
    const auto r = calls_.receive(s->fd, data, capacity);
    if (r.value > 0) { got = static_cast<std::size_t>(r.value); stats_.receive_bytes += got; return Status::ok; }
    if (r.value == 0) { eof = true; ++stats_.eofs; return Status::ok; }
    if (would_block(r.error)) return Status::would_block;
    error = r.error; ++stats_.io_failures; stats_.last_error = r.error; return Status::transport_failure;
}

Status PtpBridge::pump(std::size_t reads) noexcept {
    ++stats_.pumps;
    SessionSnapshot snapshot;
    auto status = session_.snapshot(snapshot); if (status != Status::ok) return status;
    io_.members(snapshot.roster);
    for (const auto& c : snapshot.connections) {
        if (!c.resource || !io_.owns_stream(c.resource)) continue;
        if (c.pending && c.phase == PtpPhase::connecting) {
            int error = 0; const auto s = io_.poll_connect(c.resource, error);
            if (s == Status::ok) { ++stats_.connects_completed; (void)session_.ptp_complete_connect(*c.pending, Status::ok); }
            else if (s != Status::would_block) { ++stats_.connects_failed; (void)session_.ptp_complete_connect(*c.pending, Status::transport_failure, error); }
            continue;
        }
        if (c.pending && c.phase == PtpPhase::listening) {
            int error = 0; TransportEndpoint remote{}; std::optional<MacAddress> peer;
            const auto s = io_.poll_accept(c.resource, remote, peer, error);
            if (s == Status::ok) {
                PtpAccepted accepted;
                // A rejected peer closes only the staged connection; the listener stays usable.
                const auto done = peer ? session_.ptp_complete_accept_from(*c.pending, Status::ok, *peer, remote.port, accepted)
                                       : session_.ptp_complete_accept(*c.pending, Status::ok, remote, accepted);
                if (done == Status::ok && accepted.handle.incarnation != 0) ++stats_.accepts_completed; else ++stats_.accepts_failed;
            } else if (s != Status::would_block) {
                ++stats_.accepts_failed; PtpAccepted ignored;
                if (snapshot.configuration.relay) (void)session_.ptp_complete_accept_from(*c.pending, Status::transport_failure, {}, 0, ignored, error);
                else (void)session_.ptp_complete_accept(*c.pending, Status::transport_failure, {}, ignored, error);
            }
            continue;
        }
        if (c.phase != PtpPhase::connected) continue;
        // Writes: queued bytes in order; a partial write keeps its offset in PtpTransport.
        bool write_failed = false;
        for (std::size_t n = 0; n < 16; ++n) {
            PtpPendingWrite w;
            if (session_.ptp_pending(c.handle, w) != Status::ok || w.bytes.empty()) break;
            TransportWriteResult r; (void)io_.write(c.resource, w.bytes.data(), w.bytes.size(), r);
            (void)session_.ptp_report(w.token, r);
            if (r.disposition != TransportWriteDisposition::progress) {
                if (r.disposition == TransportWriteDisposition::failure) { ++stats_.failures; write_failed = true; }
                break;
            }
            stats_.bytes_written += r.bytes;
            if (r.bytes < w.bytes.size()) break;
        }
        // Stage 4E.4: a failed write already ended the connection and closed its descriptor. Reading the
        // closed resource would report a second, local failure and discard the bytes the first cause
        // kept for draining (the peer's reset).
        if (write_failed) continue;
        // Reads: bounded, never beyond PtpTransport's receive capacity for this handle.
        PtpConnectionView v = c;
        for (std::size_t n = 0; n < reads; ++n) {
            const auto room = v.received_bytes < 8192 ? std::min<std::size_t>(buffer_.size(), 8192 - v.received_bytes) : 0;
            if (room == 0) break;
            std::size_t got = 0; bool eof = false; int error = 0;
            const auto s = io_.read(c.resource, buffer_.data(), room, got, eof, error);
            if (s == Status::would_block) break;
            if (s != Status::ok) { ++stats_.failures; (void)session_.ptp_failed(c.handle, error); break; }
            if (eof) { ++stats_.eofs; (void)session_.ptp_eof(c.handle); break; }
            if (session_.ptp_incoming(c.handle, {buffer_.data(), got}) != Status::ok) { ++stats_.failures; (void)session_.ptp_failed(c.handle, 0); break; }
            stats_.bytes_read += got; v.received_bytes += got;
        }
    }
    return Status::ok;
}
} // namespace mhnet
