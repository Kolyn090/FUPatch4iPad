// Stage 4C.2.3 host-test seams. Only compiled with -DMHNET_NATIVE_TESTING; the production dylib
// has a single process-lifetime runtime and no way to replace it.
#pragma once
#ifndef MHNET_NATIVE_TESTING
#error "mhnet_native_testing.h is for host tests only"
#endif
#include "mhnet/native_owner.hpp"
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
};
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
// Logs the Info.plist flags for `dictionary` (an NSDictionary*), as initialization does.
void mhnet_native_test_log_info(const void* dictionary);
