#pragma once
#include "mhnet/control_socket.hpp"
#include <ostream>
#include <string_view>

namespace mhnet::probe {
struct Options {
    TransportEndpoint server{{127,0,0,1},27312};
    std::optional<Ipv4Address> source_ip{}; // Explicit binding uses source port zero.
    MacAddress mac{2,0x4d,0x48,0,0,1};
    std::string nickname{"MHNetProbe"};
    RoomSelection room{kInitialProduct,RoomFamily::q,0};
    TransportTime timeout_ms{5000}, observe_ms{2500}, cleanup_ms{1000}, reconnect_delay_ms{};
    unsigned cycles{1}; bool execute{}, dry_run{}, help{};
};
// Test seam for scheduling only. Production uses steady_clock and finite poll waits.
class Runtime {
public:
    virtual ~Runtime() = default;
    virtual TransportTime now() noexcept = 0;
    virtual bool cancelled() noexcept = 0;
    virtual int error() const noexcept { return 0; }
    virtual Status wait(ControlSocketView view, unsigned maximum_ms) noexcept = 0;
};
struct CycleResult {
    bool tcp_connected{}, login_sent{}, server_responsive{}, backend_joined{}, left{}, cleanup_complete{};
    std::size_t heartbeats{}, admitted{}, terminal{};
    Status status{Status::ok}; int error{};
};
struct Result {
    int exit_code{2}; unsigned completed_cycles{}; std::array<CycleResult,2> cycles{};
    ControlSocketView final_owner{};
};
const char* status_name(Status status) noexcept;
Status parse(const std::vector<std::string_view>& arguments, Options& out, std::string& error);
Status validate(const Options& options, std::string& error);
void help(std::ostream& out);
Result run(const Options& options, Runtime& runtime, ControlSocketSyscalls& calls, std::ostream& out);
int command_line(const std::vector<std::string_view>& arguments, Runtime& runtime,
                 ControlSocketSyscalls& calls, std::ostream& out);
} // namespace mhnet::probe
