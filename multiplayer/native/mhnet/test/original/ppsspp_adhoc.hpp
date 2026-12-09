// Phase 1 harness: the PSP side of the network as PPSSPP emulates it. This is a MODEL of PPSSPP's
// HLE (references/ppsspp, P2P transport, non-postoffice), not original code. Each function cites
// the PPSSPP source it follows; omissions are listed in HARNESS.md.
#pragma once
#include "guest.hpp"
#include "simnet.hpp"
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace og {
struct World;
struct Hunter;

// Import stubs of the PSP executable, by library and NID (parsed from EBOOT.ELF's .lib.stub).
std::map<std::uint32_t, std::pair<std::string, std::uint32_t>> psp_import_stubs(const std::string& elf_path);

class PpssppAdhoc {
public:
    PpssppAdhoc(PspGuest& g, World& w, const Hunter& self);
    // Replaces every import stub: the modelled functions below, and a loud failure for the rest.
    void install(const std::map<std::uint32_t, std::pair<std::string, std::uint32_t>>& stubs);
    struct Socket {
        bool ptp{}; int host{-1};           // SimNet socket.
        Mac paddr{}; std::uint16_t lport{}, pport{};
        int state{};                        // ADHOC_PTP_STATE_*: 0 closed, 1 listen, 2 syn_sent, 3 syn_rcvd, 4 established.
        int attempts{}; bool refused{}, connect_failed{};
        std::int32_t buffer{}, retry_interval{}, retry_count{};
        std::uint64_t established_at{}, last_send_at{}, send_after_peer_left_at{}, nobody_since{};
        // Relay mode (RelayTransport, Core/HLE/AdhocTransportRelay.cpp at the reference commit):
        // `relay` is the SimNet connection to the postoffice; `handle` is the client library's handle,
        // which exists only once the 10-byte success record has arrived.
        int relay{-1}; bool handle{}, dead{};
        std::vector<std::uint8_t> rin;                 // Bytes the client library has buffered.
        struct Block { std::uint64_t at{}; std::vector<std::uint8_t> bytes; std::size_t off{}; };
        std::deque<Block> queue; std::size_t queued{};  // fillRelayPtpQueue, with readableAt pacing.
        struct Incoming { int sock{-1}; Mac mac{}; std::uint16_t port{}; bool acked{}; std::vector<std::uint8_t> in; };
        std::deque<Incoming> accepting, backlog; std::size_t backlog_size{1};   // relayBacklogs.
    };
    std::map<int, Socket> sockets;           // PSP socket id (1-based) -> state.
    std::map<std::string, std::uint64_t> calls, results;   // Diagnostics: "PtpRecv" and "PtpRecv=8041070c".
    // RelayTransport::Poll: fills listen backlogs (master only) and receive queues, and lets
    // connects in flight complete. PPSSPP calls it from its own loop, so the harness calls it every
    // frame even while the game's ticks are withheld.
    void poll();
    struct RelayStats { std::uint64_t connect_attempts{}, connects{}, connect_closed{}, notices{}, accepted{}, accept_lost{}, blocks{}, fatal_blocks{},
                        pdp_frames{}, pdp_recreated{}, failures{}; bool disabled{}; } relay_stats;
private:
    bool relay_on() const;
    int relay_open(std::int32_t type, std::uint16_t sport, const Mac& dmac, std::uint16_t dport);
    bool relay_pull(int sock, std::vector<std::uint8_t>& in);   // False once the session is dead.
    void relay_progress(Socket& s);
    void fill_backlog(Socket& l);
    void fill_queue(Socket& s);
    std::size_t readable(const Socket& s) const;
    void relay_failure();
    void relay_success();
    int relay_connect(int id, std::uint32_t flag);
    bool pdp_recover(Socket& s);
    void relay_close(Socket& s);
    std::uint16_t offset_port(std::uint16_t port) const;
    std::uint16_t reverse_port(std::uint16_t port) const;
    std::uint64_t relay_failing_since_{}; bool relay_tracking_{};
    std::uint32_t next_port_{};
    int new_id();
    bool resolve_mac(const Mac& m, Ip& ip) const;
    bool resolve_ip(const Ip& ip, Mac& m) const;
    bool peer_gone(const Socket& s) const;
    int connect(int id, std::uint32_t flag);
    void update_connecting(Socket& s);
    std::uint32_t ret(const char* fn, std::uint32_t v);
    PspGuest& g_;
    World& w_;
    Mac mac_{}; Ip ip_{};
};

} // namespace og
