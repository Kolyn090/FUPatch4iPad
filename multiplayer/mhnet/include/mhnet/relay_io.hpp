#pragma once
// I4 relay transport backend (POSIX side, beside pdp_socket/ptp_socket). RelayIo carries MHNet's
// PDP and PTP over TCP connections to an aemu_postoffice relay server, written independently
// from the verified wire contract (INTERNET_MULTIPLAYER_INVESTIGATION.md §14) with the I2 codec
// (relay_codec.hpp). No upstream code is copied or linked.
//
// It implements the existing seams, so nothing above it changes:
//   * SimulatedTransportIo for Session/PdpTransport/PtpTransport (both resource kinds);
//   * PdpDatagramIo for PdpBridge (send policy, native permits, gameplay one-shot, barrier);
//   * PtpStreamIo for PtpBridge.
// Routing is by MAC: a datagram or connect names the peer's MAC and PSP port; the relay port is
// the PSP port plus the group's offset (relay::offset_port), and received ports are reversed.
//
// Ownership: RelayIo is a data plane only. It never adds, removes or reorders roster members.
// A relay connection's failure is a transport event: datagram and listen bindings re-open with
// backoff while they are bound; a stream reports its end to PtpTransport like a TCP stream. The
// owner's Phase 2 rules decide what the game sees.
//
// Single-threaded (the owner thread); no callbacks, no blocking calls, bounded buffers.
#include "mhnet/ptp_socket.hpp"
#include "mhnet/relay_codec.hpp"

#include <deque>

namespace mhnet {
struct RelayIoOptions {
    TransportEndpoint server{};        // Relay endpoint: the PRO server's IPv4 and the relay port.
    Ipv4Address local{};               // Source address of every relay connection: the PRO socket's
                                       // (a strict server requires the PRO login's address).
    MacAddress mac{};                  // Own virtual MAC: the relay identity.
    std::uint16_t offset{};            // Group port offset (PSP port + offset on the wire).
    PdpSendPolicy pdp_policy{PdpSendPolicy::legacy};
    std::size_t pdp_out_bytes{65536};  // Per datagram binding: framed bytes awaiting the socket.
    std::size_t pdp_in_frames{32};     // Per datagram binding: complete frames awaiting the bridge.
    std::size_t ptp_out_bytes{65536};  // Per stream: framed bytes awaiting the socket.
    std::size_t ptp_in_bytes{8192};    // Per stream: decoded bytes before reading pauses.
    std::size_t notices{16};           // Per listener: notices awaiting acceptance.
    std::size_t accept_backlog{4};     // Per listener: accepted streams awaiting the game's accept.
    TransportTime connect_timeout_ms{10000};  // TCP connect to the relay.
    TransportTime reopen_min_ms{250}, reopen_max_ms{8000}, reopen_stable_ms{30000};
};
Status validate_relay_io_options(const RelayIoOptions& options) noexcept;

// Relay path as seen from this client (diagnostics; never membership).
enum class RelayPath : std::uint8_t { idle, up, lost };
const char* relay_path_name(RelayPath path) noexcept;

struct RelayIoStats {
    RelayPath path{RelayPath::idle};
    std::uint64_t links_opened{}, links_connected{}, links_failed{}, links_closed_remote{}, links_timed_out{};
    std::uint64_t close_calls{}, confirmed_closes{}, uncertain_closes{};
    std::uint64_t pdp_opens{}, pdp_reopens{}, pdp_frames_out{}, pdp_frames_in{}, pdp_bytes_dropped{};
    std::uint64_t pdp_oversize_discarded{}, pdp_protocol_errors{}, pdp_inbox_full{};
    std::uint64_t listens{}, listen_reopens{}, notices{}, notices_dropped{}, notices_refused{};
    std::uint64_t accepts_opened{}, accepts_bonded{}, accepts_lost{}, accepts_mismatched{};
    std::uint64_t connects{}, connects_bonded{}, connects_refused{}, connects_mismatched{};
    std::uint64_t ptp_blocks_out{}, ptp_bytes_out{}, ptp_bytes_in{}, ptp_empty_blocks_in{}, ptp_protocol_errors{};
    // I6 diagnostics only: bytes accepted by successful TCP send/receive syscalls, including
    // relay init/ack/framing. These are not game delivery or remote-consumption counts.
    std::uint64_t tcp_sent_bytes{}, tcp_received_bytes{};
    std::uint64_t relay_losses{}, relay_recoveries{};
    std::size_t live{}, links{};
    int last_error{};
};

class RelayIo final : public SimulatedTransportIo, public PdpDatagramIo, public PtpStreamIo {
public:
    RelayIo(const RelayIoOptions& options, PtpSocketSyscalls& calls = posix_ptp_socket_syscalls()) noexcept;
    ~RelayIo() override;
    RelayIo(const RelayIo&) = delete;
    RelayIo& operator=(const RelayIo&) = delete;
    Status configuration_status() const noexcept { return validate_relay_io_options(options_); }

    // Owner thread, once per step before the bridges: connection progress, flushing, reading,
    // automatic acceptance and re-opening. `now` is monotonic milliseconds.
    void pump(TransportTime now) noexcept;
    RelayIoStats relay_stats() const noexcept;

    // SimulatedTransportIo. bind() of a datagram resource opens its relay PDP session; bind() of
    // a stream with port 0 picks an unused source port (as PPSSPP does for PtpOpen with port 0).
    Status create(SimResourceKind kind, SimResource& out) noexcept override;
    Status bind(SimResource resource, TransportEndpoint local) noexcept override;
    Status listen(SimResource resource) noexcept override;
    Status request_connect(SimResource resource, TransportEndpoint remote) noexcept override; // Refused: needs a MAC.
    Status request_connect_peer(SimResource resource, TransportEndpoint remote, const MacAddress& peer) noexcept override;
    Status request_accept(SimResource listener) noexcept override;
    Status accept(SimResource listener, SimResource& out) noexcept override;
    void close(SimResource resource) noexcept override;

    // PdpDatagramIo.
    Status send(SimResource resource, const MacAddress& destination, TransportEndpoint remote,
                const TransportBytes& bytes, TransportWriteResult& out) noexcept override;
    Status send_permitted(native::SendPermit&, TransportWriteResult&) noexcept override;
    Status send_gameplay(SimResource resource, const MacAddress& destination, TransportEndpoint remote,
                         const TransportBytes& bytes, TransportWriteResult& out) noexcept override;
    SimResource resource(std::uint16_t port) const noexcept override;
    Status receive(std::uint16_t local_port, TransportBytes& buffer, PdpSocketRead& out) noexcept override;
    bool bound(std::uint16_t local_port) const noexcept override;
    PdpSocketStats stats() const noexcept override;

    // PtpStreamIo.
    bool owns_stream(SimResource id) const noexcept override;
    Status poll_connect(SimResource resource, int& error) noexcept override;
    Status poll_accept(SimResource listener, TransportEndpoint& remote, std::optional<MacAddress>& peer, int& error) noexcept override;
    Status write(SimResource resource, const std::uint8_t* data, std::size_t size, TransportWriteResult& out) noexcept override;
    Status read(SimResource resource, std::uint8_t* data, std::size_t capacity, std::size_t& got, bool& eof, int& error) noexcept override;
    void members(const PeerSnapshot& roster) noexcept override;

private:
    enum class LinkState : std::uint8_t { none, connecting, open, closed };
    struct Link {                       // One TCP connection to the relay.
        int fd{-1}; LinkState state{LinkState::none}; TransportTime started{};
        std::vector<std::uint8_t> out{};  // Unsent bytes, the init record first.
        bool eof{}; int error{};
    };
    struct Stream {                     // A bonded PTP session (data mode).
        Link link{}; relay::PtpDecoder decoder{}; std::vector<std::uint8_t> in{};
        bool failed{}; int error{};
    };
    struct Accepting { Link link{}; relay::Endpoint from{}; relay::NoticeDecoder ack{}; };
    struct Staged { Stream stream{}; relay::Endpoint from{}; };
    enum class Kind : std::uint8_t { datagram, stream, listener, connector, connected };
    struct Resource {
        SimResource id{}; Kind kind{}; std::uint16_t port{}; bool bound{};
        Link link{};                                  // datagram, listener, connector
        TransportTime retry_at{}, backoff{}, opened_at{}; bool reopening{};
        relay::PdpDecoder pdp{}; std::deque<relay::PdpDecoder::Frame> inbox{};
        relay::NoticeDecoder notice{}; std::deque<relay::Endpoint> notices{};
        std::optional<Accepting> accepting{}; std::deque<Staged> staged{};
        MacAddress peer{}; std::uint16_t peer_port{}; relay::NoticeDecoder ack{};
        bool refused{}; int connect_error{};
        Stream stream{};                              // connected
    };
    Resource* find(SimResource id) noexcept;
    const Resource* find(SimResource id) const noexcept;
    Resource* datagram(std::uint16_t port) noexcept;
    const Resource* datagram(std::uint16_t port) const noexcept;
    bool open_link(Link& link, const relay::Init& init) noexcept;
    void close_link(Link& link) noexcept;
    void advance(Link& link) noexcept;                // connect completion and flushing
    // Reads up to `room` bytes; ok with n > 0, ok with eof, would_block, transport_failure.
    Status pull(Link& link, std::size_t room, std::size_t& got) noexcept;
    void progress(Resource& r) noexcept;
    void progress_datagram(Resource& r) noexcept;
    void progress_listener(Resource& r) noexcept;
    void progress_connector(Resource& r) noexcept;
    void progress_stream(Stream& s) noexcept;
    bool feed_stream(Stream& s, const std::uint8_t* data, std::size_t size) noexcept;
    void schedule_reopen(Resource& r) noexcept;
    relay::Init init_for(const Resource& r) const noexcept;
    bool member(const MacAddress& mac) const noexcept;
    std::uint16_t pick_port() noexcept;
    Status queue_pdp(Resource& r, const MacAddress& destination, std::uint16_t psp_port, const std::uint8_t* data,
                     std::size_t size, TransportWriteResult& out) noexcept;
    void note_path() noexcept;

    const RelayIoOptions options_;
    PtpSocketSyscalls& calls_;
    std::array<std::optional<Resource>, 24> resources_{};
    SimResource next_{1};
    TransportTime now_{};
    std::array<MacAddress, kMaxPeers - 1> members_{}; std::size_t member_count_{}; bool members_known_{};
    std::uint32_t port_seed_{};
    bool ever_up_{};
    std::array<std::uint8_t, 4096> scratch_{};
    RelayIoStats relay_{};
    PdpSocketStats pdp_stats_{};
};
} // namespace mhnet
