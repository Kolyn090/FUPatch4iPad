// Phase 1 harness: the PSP side of the network as PPSSPP emulates it. This is a MODEL of PPSSPP's
// HLE (references/ppsspp, P2P transport, non-postoffice), not original code. Each function cites
// the PPSSPP source it follows; omissions are listed in HARNESS.md.
#pragma once
#include "guest.hpp"
#include "simnet.hpp"
#include <map>
#include <string>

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
    };
    std::map<int, Socket> sockets;           // PSP socket id (1-based) -> state.
    std::map<std::string, std::uint64_t> calls, results;   // Diagnostics: "PtpRecv" and "PtpRecv=8041070c".
private:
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
