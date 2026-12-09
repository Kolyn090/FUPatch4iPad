#pragma once
// Stage 4D.2C real PTP backend (POSIX only, outside the platform-neutral core).
// PtpSocketIo implements the existing transport I/O seam for stream resources with real
// nonblocking IPv4 TCP sockets, as PPSSPP's legacy direct P2P PTP uses (plain TCP, no preface,
// no framing, offset 0). PtpBridge drives Session/PtpTransport handles through it. DataSocketIo
// presents PdpSocketIo (datagrams) and PtpSocketIo (streams) to one Session as a single seam.
#include "mhnet/pdp_socket.hpp"

namespace mhnet {
struct PtpSocketCall { std::int64_t value{-1}; int error{}; };

// Syscall seam for deterministic tests.
class PtpSocketSyscalls {
public:
    virtual ~PtpSocketSyscalls() = default;
    virtual PtpSocketCall open() noexcept = 0;                                    // AF_INET, SOCK_STREAM
    virtual PtpSocketCall configure(int fd) noexcept = 0;                         // O_NONBLOCK, FD_CLOEXEC, TCP_NODELAY, no SIGPIPE
    virtual PtpSocketCall bind(int fd, TransportEndpoint local) noexcept = 0;
    virtual PtpSocketCall listen(int fd) noexcept = 0;
    virtual PtpSocketCall connect(int fd, TransportEndpoint remote) noexcept = 0; // EINPROGRESS is not a failure
    virtual PtpSocketCall connected(int fd) noexcept = 0;                         // 1 done, 0 in progress, -1 failed (SO_ERROR)
    virtual PtpSocketCall accept(int fd, TransportEndpoint& remote) noexcept = 0; // new fd, already configured by the caller
    virtual PtpSocketCall send(int fd, const std::uint8_t* data, std::size_t size) noexcept = 0;
    virtual PtpSocketCall receive(int fd, std::uint8_t* data, std::size_t capacity) noexcept = 0; // 0 = orderly EOF
    virtual PtpSocketCall close(int fd) noexcept = 0;
};
PtpSocketSyscalls& posix_ptp_socket_syscalls() noexcept;

struct PtpSocketStats {
    std::uint64_t opened{}, accepted{}, close_calls{}, confirmed_closes{}, uncertain_closes{};
    std::uint64_t connect_failures{}, accept_failures{}, send_bytes{}, receive_bytes{}, eofs{}, io_failures{};
    std::size_t live{};
    int last_error{};
};

// I4: what PtpBridge needs from a stream backend, shared by the direct TCP backend (PtpSocketIo)
// and the relay backend (RelayIo). A relay names an accepted connector by MAC (`peer`); a direct
// backend leaves it empty and the Session resolves the peer by address.
class PtpStreamIo {
public:
    virtual ~PtpStreamIo() = default;
    virtual bool owns_stream(SimResource id) const noexcept = 0;
    virtual Status poll_connect(SimResource resource, int& error) noexcept = 0;                 // ok, would_block, transport_failure
    virtual Status poll_accept(SimResource listener, TransportEndpoint& remote, std::optional<MacAddress>& peer,
                               int& error) noexcept = 0;                                         // ok = staged
    virtual Status write(SimResource resource, const std::uint8_t* data, std::size_t size, TransportWriteResult& out) noexcept = 0;
    virtual Status read(SimResource resource, std::uint8_t* data, std::size_t capacity, std::size_t& got, bool& eof, int& error) noexcept = 0;
    // The current roster, offered before each bridge pump (a relay accepts only members' connects).
    virtual void members(const PeerSnapshot&) noexcept {}
};

class PtpSocketIo final : public SimulatedTransportIo, public PtpStreamIo {
public:
    static constexpr SimResource kFirstId = SimResource{1} << 62;   // Disjoint from PdpSocketIo ids.
    explicit PtpSocketIo(PtpSocketSyscalls& calls = posix_ptp_socket_syscalls()) noexcept : calls_(calls) {}
    ~PtpSocketIo() override;
    PtpSocketIo(const PtpSocketIo&) = delete;
    PtpSocketIo& operator=(const PtpSocketIo&) = delete;
    static bool owns(SimResource id) noexcept { return id >= kFirstId; }
    Status create(SimResourceKind kind, SimResource& out) noexcept override;
    Status bind(SimResource resource, TransportEndpoint local) noexcept override;   // port 0 = ephemeral
    Status listen(SimResource resource) noexcept override;
    Status request_connect(SimResource resource, TransportEndpoint remote) noexcept override;
    Status request_accept(SimResource listener) noexcept override;
    Status accept(SimResource listener, SimResource& out) noexcept override;        // Transfers the staged connection.
    void close(SimResource resource) noexcept override;
    // Driver helpers (owner thread only).
    bool owns_stream(SimResource id) const noexcept override { return owns(id); }
    Status poll_connect(SimResource resource, int& error) noexcept override;        // ok, would_block, transport_failure
    Status poll_accept(SimResource listener, TransportEndpoint& remote, int& error) noexcept; // ok = staged
    Status poll_accept(SimResource listener, TransportEndpoint& remote, std::optional<MacAddress>& peer, int& error) noexcept override {
        peer.reset(); return poll_accept(listener, remote, error);
    }
    Status write(SimResource resource, const std::uint8_t* data, std::size_t size, TransportWriteResult& out) noexcept override;
    // ok with got > 0 = data; ok with eof = orderly close; would_block; transport_failure (error set).
    Status read(SimResource resource, std::uint8_t* data, std::size_t capacity, std::size_t& got, bool& eof, int& error) noexcept override;
    PtpSocketStats stats() const noexcept { return stats_; }
private:
    struct Socket { SimResource id{}; int fd{-1}; bool bound{}, listening{}, connecting{}; int staged{-1}; TransportEndpoint staged_remote{}; };
    Socket* find(SimResource id) noexcept;
    void close_fd(int fd) noexcept;
    PtpSocketCall configured(PtpSocketCall opened) noexcept;
    PtpSocketSyscalls& calls_;
    std::array<std::optional<Socket>, 8> sockets_{};
    SimResource next_{kFirstId};
    PtpSocketStats stats_{};
};

// One Session seam over both owned backends. Resource ids are disjoint by construction.
class DataSocketIo final : public SimulatedTransportIo {
public:
    DataSocketIo(PdpSocketIo& pdp, PtpSocketIo& ptp) noexcept : pdp_(pdp), ptp_(ptp) {}
    Status create(SimResourceKind kind, SimResource& out) noexcept override {
        return kind == SimResourceKind::stream ? ptp_.create(kind, out) : pdp_.create(kind, out);
    }
    Status bind(SimResource r, TransportEndpoint e) noexcept override { return PtpSocketIo::owns(r) ? ptp_.bind(r, e) : pdp_.bind(r, e); }
    Status listen(SimResource r) noexcept override { return PtpSocketIo::owns(r) ? ptp_.listen(r) : pdp_.listen(r); }
    Status request_connect(SimResource r, TransportEndpoint e) noexcept override {
        return PtpSocketIo::owns(r) ? ptp_.request_connect(r, e) : pdp_.request_connect(r, e);
    }
    Status request_accept(SimResource r) noexcept override { return PtpSocketIo::owns(r) ? ptp_.request_accept(r) : pdp_.request_accept(r); }
    Status accept(SimResource r, SimResource& out) noexcept override { return PtpSocketIo::owns(r) ? ptp_.accept(r, out) : pdp_.accept(r, out); }
    void close(SimResource r) noexcept override { if (PtpSocketIo::owns(r)) ptp_.close(r); else pdp_.close(r); }
private:
    PdpSocketIo& pdp_; PtpSocketIo& ptp_;
};

struct PtpBridgeStats {
    std::uint64_t pumps{}, connects_completed{}, connects_failed{}, accepts_completed{}, accepts_failed{};
    std::uint64_t bytes_written{}, bytes_read{}, eofs{}, failures{};
};
// Single-threaded driver; Session and io must outlive it. Per pump: complete pending connects and
// accepts from socket readiness, then for each connected handle write queued bytes (partial writes
// keep their offset in PtpTransport) and read available bytes into Session (bounded per handle).
class PtpBridge {
public:
    PtpBridge(Session& session, PtpStreamIo& io) noexcept : session_(session), io_(io) {}
    Status pump(std::size_t reads_per_handle = 4) noexcept;
    PtpBridgeStats stats() const noexcept { return stats_; }
private:
    Session& session_; PtpStreamIo& io_;
    std::array<std::uint8_t, 4096> buffer_{};
    PtpBridgeStats stats_{};
};
} // namespace mhnet
