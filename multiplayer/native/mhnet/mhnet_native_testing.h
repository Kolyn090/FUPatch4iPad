// Stage 4C.2.3 host-test seams. Only compiled with -DMHNET_NATIVE_TESTING; the production dylib
// has a single process-lifetime runtime and no way to replace it.
#pragma once
#ifndef MHNET_NATIVE_TESTING
#error "mhnet_native_testing.h is for host tests only"
#endif
#include "mhnet/native_owner.hpp"
#include "mhnet/native_lobby.hpp"
#include "mhnet/native_receive_fidelity.hpp"
#include "local_network_probe.hpp"
#include <functional>
#include <string>

struct MHNetNativeTestEnvironment {
    std::string config_path;
    mhnet::ControlSocketSyscalls* calls{};
    mhnet::LocalInterfaceSource* interfaces{};
    mhnet::native::Clock* clock{};                 // nullptr: steady clock
    mhnet::native::OwnerOptions owner{};
    mhnet::native::OwnerThreadOptions thread{};
    bool fail_owner_start{};                       // Simulates an owner thread that cannot start.
    std::function<void()> before_owner_start;      // Runs inside the startup critical section.
    mhnet_native::ProbeBackend* probe_backend{};   // nullptr: the Network framework backend.
    bool foreground{true};                         // Initial app-active state.
    std::uint64_t probe_timeout_ms{};              // 0: default (5000).
    std::function<void(void*, int&, char*, unsigned short*)> fidelity_output_hook;
    std::function<ssize_t(int, const void*, std::size_t)> send_fidelity_write;
    std::function<void()> send_fidelity_before_write;
    std::function<ssize_t(int, const void*, std::size_t)> fidelity_write;
    std::function<void()> fidelity_before_write;
    std::string capture_directory;                 // Stage 4C.3B raw capture directory ("" = none).
    std::function<void()> lobby_tap_hook;          // Runs on the owner thread before each lobby tap record.
    // Stage 4C.3C: the EFFECTIVE lobby mode for the reset runtime (the configuration file still
    // decides in production) and the UDP syscall seam (nullptr: POSIX).
    mhnet::native::LobbyUdpMode lobby_mode{mhnet::native::LobbyUdpMode::disabled};
    mhnet::PdpSocketSyscalls* udp_calls{};
    // Stage 4D.2C: QuestNet gameplay transport (bidirectional only) and its TCP syscall seam.
    bool questnet{};
    mhnet::PtpSocketSyscalls* tcp_calls{};
    // I5: host-name resolution for relay profiles (nullptr: the POSIX resolver).
    mhnet::HostResolver* resolver{};
};
// Stage 4C.3B lobby dry-run state. Capture counters are written by the owner thread: read them
// only after the owner is idle (tests step or stop it first).
struct MHNetNativeLobbyTestView {
    mhnet::native::LobbyUdpMode effective_mode{mhnet::native::LobbyUdpMode::disabled};
    mhnet::native::OutboundLobbyQueue* outbound{};
    mhnet::native::InboundLobbyQueue* inbound{};
    unsigned long long accepted{}, unmatched{}, malformed{}, unsupported_type{}, unsupported_port{};
    unsigned long long bad_destination{}, full{}, closed{}, too_large{};
    unsigned long long capture_records{}, capture_bytes{}, capture_dropped{};
    // Stage 4C.3C receive-only delivery statistics (hook-owned; safe to read when idle).
    unsigned long long rx_delivered{}, rx_truncated{}, rx_empty{}, rx_stale{}, rx_ref_zero{}, rx_closed_flushed{};
    unsigned long long owner_rx_bridge{}, owner_rx_enqueued{}, owner_rx_rejected{}, owner_rx_no_peer{},
                      owner_rx_udp_closed{}, owner_rx_queue_full{}, owner_in_flushed{};
    unsigned long long udp_opens{}, udp_open_failures{}, udp_graceful_closes{}, udp_forced_closes{}, udp_uncertain_closes{};
    bool udp_bridge_open{};
};
MHNetNativeLobbyTestView mhnet_native_test_lobby();
// Stage 4C.3B.1 (review L2/L5): capture storage fault injection for host tests. The injected
// function fully replaces the syscall, so a test that wants real bytes written must call
// ::write itself. Pass an empty std::function to restore the real syscall. `write` may return
// a short count or -1; `ftruncate` returning -1 simulates a truncation that cannot complete.
void mhnet_native_test_inject_capture_write(std::function<ssize_t(int, const void*, std::size_t)> write);
void mhnet_native_test_inject_capture_truncate(std::function<int(int, off_t)> ftruncate);
// Opens the diagnostic log (once per process).
bool mhnet_native_test_open_log(const char* directory);
// Replaces the runtime used by the hooks. The previous runtime is permanently shut down and
// intentionally leaked (its objects may still be referenced). Tests call this between scenarios
// with no game call in flight.
bool mhnet_native_test_reset_runtime(const MHNetNativeTestEnvironment& environment);
mhnet::native::Adapter* mhnet_native_test_adapter();
mhnet::native::OwnerThread* mhnet_native_test_owner();
// Makes the next install attempt fail after `index` hooks were set (exercises the rollback).
void mhnet_native_test_fail_install_at(int index);
// Runs the change-only diagnostic monitor once.
void mhnet_native_test_monitor();
void mhnet_native_test_set_foreground(bool active);
mhnet_native::LocalNetworkProbe* mhnet_native_test_probe();
// Logs the Info.plist flags for `dictionary` (an NSDictionary*), as initialization does.
void mhnet_native_test_log_info(const void* dictionary);
// Stage 4C.3B.3 (approved seams): startup diagnostics capability of the current runtime and
// the mhnet_probe::OpenStatus of the initialize-time attempt (reset-based runtimes mirror
// mhnet_probe::is_open()). See probe_log.h's OpenStatus for the value meanings.
bool mhnet_native_test_diagnostics_available();
int mhnet_native_test_diagnostics_status();
// Legacy Capcom reachability gate through the real wrappers (host: real SystemConfiguration).
// Returns the wrapper's Boolean, or -1 when unavailable; overrides = MHNet bypasses so far.
int mhnet_native_test_reachability(const char* host, std::uint32_t* flags, unsigned* overrides);

mhnet::native::ReceiveFidelity* mhnet_native_test_fidelity();

mhnet::native::SendFidelity* mhnet_native_test_send_fidelity();
