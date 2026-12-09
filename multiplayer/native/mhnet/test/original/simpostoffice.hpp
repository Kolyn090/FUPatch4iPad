// I3 harness: SimPostoffice, a MODEL of the aemu_postoffice relay server (TCP mode) on SimNet.
// It follows the verified I0 contract (INTERNET_MULTIPLAYER_INVESTIGATION.md §14.2-14.7, from the
// reference server `server_cpp` at 5605688f, read in full during I0). No upstream code is copied,
// and it deliberately does not use MHNet's I2 codec: it parses and composes bytes itself, so that
// the I4 relay client can later be checked against an implementation that does not share its code.
//
// What it models: init records and their timeout, PDP routing with source overwrite and no
// broadcast fan-out, PTP listen / connect / accept with the notice and both acknowledgements,
// the init and connect time limits, re-framed PTP blocks, pair-close propagation, duplicate-key
// replacement, the per-MAC and total session limits, the per-session output queue limit
// (receiver disconnected), and strict mode against the PRO group (source IP must equal the PRO
// login's source address, refreshed every 100 ms). Test controls: output latency, output
// fragmentation, crash/restart, and killing one MAC's sessions.
//
// It reads PRO membership but never changes it: relay state cannot alter the roster.
#pragma once
#include "simnet.hpp"
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace og {

class SimPostoffice {
public:
    struct Config {
        bool strict{true};                         // server_cpp/config.json strict_mode (default true).
        std::uint64_t init_timeout_us{5'000'000};  // session_init_time_limit_ms (default 5000).
        std::uint64_t connect_timeout_us{5'000'000}; // connect_time_limit_ms (default 5000).
        std::size_t queue_limit{512'000};          // data_queue_size_limit_byte.
        std::size_t max_sessions{4000};            // max_num_sessions (pending + established).
        std::size_t max_per_mac{20};               // max_num_sessions_per_mac.
        std::uint64_t snapshot_interval_us{100'000}; // adhocctl snapshot refresh.
        bool forward_zero_ptp{true};               // UNVERIFIED (§14.11): both behaviours testable.
        // Test controls (not server settings).
        std::uint64_t latency_us{0};               // Delay before queued output may be written.
        std::size_t chunk{0};                      // At most this many bytes written per session per pump (0 = all).
    };
    struct Stats {
        std::uint64_t accepted{}, refused_full{}, inits{}, bad_type{}, init_timeouts{}, held_strict{}, replaced{},
            per_mac_refused{}, pdp_frames{}, pdp_routed{}, pdp_dropped{}, pdp_oversize{}, notices{}, bonded{},
            accept_unmatched{}, connect_no_listener{}, connect_not_accepted{}, ptp_blocks{}, ptp_zero{}, ptp_oversize{},
            pair_closes{}, overflow_disconnects{}, strict_removed{}, peer_closed{};
    };
    enum class Kind { pending, pdp, listen, connect, accept };
    struct Session {
        int id{}, sock{-1};
        Kind kind{Kind::pending}, want{Kind::pending};   // `want`: the kind its init asked for.
        std::uint64_t created_us{}, notified_us{};
        Addr remote{};                              // Source as the server sees it (after NAT).
        Mac mac{}; std::uint16_t port{};            // Declared source.
        Mac dmac{}; std::uint16_t dport{};          // Connect/accept destination.
        bool held{}, notified{}, dead{}, close_after_flush{};
        int bonded{-1};                             // The other half of a PTP pair.
        std::vector<std::uint8_t> in;               // Unparsed input.
        struct Out { std::uint64_t at{}; std::vector<std::uint8_t> bytes; std::size_t sent{}; };
        std::deque<Out> out; std::size_t queued{};
    };

    SimPostoffice(SimNet& net, const ProServer& pro, Addr at, Config c, std::function<void(const std::string&)> note);
    void pump(std::uint64_t now_us);               // One server tick.
    void crash();                                  // Process gone: every socket closes, listener too.
    void restart();                                // Listening again (no sessions).
    void kill_mac(const Mac& m);                   // Server-side removal of one client's sessions.
    bool listening() const { return listen_ >= 0; }
    std::size_t sessions(Kind k) const;
    std::size_t sessions_of(const Mac& m) const;
    const Session* find(Kind k, const Mac& m, std::uint16_t port) const;
    std::vector<const Session*> live(const Mac& m) const;   // Established sessions declaring this MAC.
    Config& config() { return c_; }
    Stats stats;
    const Addr address;
private:
    void accept_new();
    void read(Session& s);
    void handle_init(Session& s);
    void activate(Session& s);
    void handle_pdp(Session& s);
    void handle_ptp(Session& s);
    void try_notify(Session& c);
    void queue(Session& s, std::vector<std::uint8_t> bytes);
    void flush(Session& s);
    void timeouts();
    void strict_sweep();
    bool strict_ok(const Session& s) const;
    void kill(Session& s, const char* why);
    void reap();
    Session* by_id(int id);
    std::string who(const Session& s) const;
    SimNet& net_;
    const ProServer& pro_;
    Config c_;
    std::function<void(const std::string&)> note_;
    std::map<int, Session> s_;
    int listen_{-1}, next_id_{1};
    std::uint64_t now_{}, snapshot_at_{};
    std::map<Mac, Ip> snapshot_;                   // Logged-in MAC -> login source address (PRO group).
};

} // namespace og
