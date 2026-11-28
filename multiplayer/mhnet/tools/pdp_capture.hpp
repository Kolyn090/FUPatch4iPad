#pragma once
#include "mhnet/control_socket.hpp"
#include <ostream>
namespace mhnet::probe {
struct PdpRead { SocketCall call{}; TransportEndpoint source{}; bool source_valid{}, truncated{}; };
// Receive-only syscall seam: deliberately has no connect, send or sendto operation.
class PdpCaptureSyscalls {
public:
    virtual ~PdpCaptureSyscalls() = default;
    virtual SocketCall open() noexcept = 0;
    virtual SocketCall configure(int fd) noexcept = 0;
    virtual SocketCall bind(int fd,TransportEndpoint local) noexcept = 0;
    virtual SocketCall local(int fd,TransportEndpoint& out) noexcept = 0;
    virtual PdpRead receive(int fd,std::uint8_t* data,std::size_t capacity) noexcept = 0;
    virtual SocketCall close(int fd) noexcept = 0;
};
PdpCaptureSyscalls& posix_pdp_capture_syscalls() noexcept;
struct PdpCaptureOptions {
    std::size_t packets{16}, bytes{65536}; TransportTime duration_ms{2000};
};
struct PdpCaptureView {
    int descriptor{-1}, error{}; std::uint64_t incarnation{}, opened{}, close_calls{}, confirmed_closes{};
    std::size_t packets{}, bytes{}, accepted{}, rejected{}, incomplete{}, oversized{};
    bool finished{}, closure_uncertain{}; Status status{Status::ok};
    TransportEndpoint local{}; MembershipGeneration generation{}; ProConnectionId connection{}; std::uint64_t control_incarnation{};
};
// Single-thread diagnostic owner. Borrowed syscall/out references outlive it.
// Copied roster state is observation context, never a second membership authority.
class PdpCapture {
public:
    PdpCapture(PdpCaptureSyscalls& calls,std::ostream& out,PdpCaptureOptions options) noexcept;
    ~PdpCapture();
    PdpCapture(const PdpCapture&)=delete; PdpCapture& operator=(const PdpCapture&)=delete;
    Status start(TransportEndpoint local,TransportTime now);
    Status step(const SessionSnapshot& state,ControlSocketView owner,TransportTime now);
    Status close(const char* reason);
    PdpCaptureView view() const noexcept { return view_; }
private:
    bool same_roster(const PeerSnapshot& peers) const noexcept;
    PdpCaptureSyscalls& calls_; std::ostream& out_; PdpCaptureOptions options_; PdpCaptureView view_{};
    PeerSnapshot observed_{}; bool boundary_{true}, joined_{}; TransportTime began_{}, previous_{};
    std::array<std::uint8_t,65507> buffer_{};
};
} // namespace mhnet::probe
