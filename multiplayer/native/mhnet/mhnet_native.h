// Stage 4C.2.3 native MHNet integration dylib: installation API.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MHNetNativeInstalled = 0,
    MHNetNativeAlreadyInstalled = 1,
    MHNetNativeClassUnavailable = 2,
    MHNetNativeSelectorUnavailable = 3,
    MHNetNativeSignatureMismatch = 4,
    MHNetNativeInstallFailed = 5,
    // Deprecated: the log-unavailable gate was removed in Stage 4C.3B.3. The value stays
    // reserved so existing ordinals are stable. mhnet_native_initialize no longer returns it
    // for log-open failures; the one remaining return is the defensive null-documents check
    // at the top of the function (unreachable from the dylib constructor's valid path).
    MHNetNativeLogUnavailable = 6,
    MHNetNativeRuntimeUnavailable = 7,
    // Stage 4C.3B.3: the runtime is created and the hooks are installed, but the diagnostic
    // log was refused at startup (retention limit or I/O failure). Experimental lobby/capture
    // modes (and lnprobe) are disabled; the refusal reason is in the os_log breadcrumb.
    // MHNet selection itself is unchanged: configuration validation at the first
    // authenticatePlayer decides it, with or without diagnostics.
    MHNetNativeDiagnosticsUnavailable = 8,
} MHNetNativeStatus;

// Verifies every selector on `class_name` (own method, exact type encoding from the identified
// binary's metadata) and installs all hooks, or none (rollback on any failure). Idempotent.
MHNetNativeStatus mhnet_native_install(const char* class_name);

// Full initialization: attempts the diagnostic log in <documents>/MHNetDiagnostics (a
// capability since Stage 4C.3B.3, never a gate on the multiplayer control plane), creates the
// process-lifetime runtime (configuration path <documents>/MHNetConfig/mhnet.json, read only
// at the first authenticatePlayer), then installs the hooks. Returns MHNetNativeInstalled or
// MHNetNativeAlreadyInstalled when the log is available, MHNetNativeDiagnosticsUnavailable when
// the log was refused but the runtime and hooks are up, and the hard-failure codes (class,
// selector, signature, install, runtime) when the integration itself failed — those still
// install nothing. Without a log, logging calls are safe no-ops. Called once by the dylib
// constructor.
MHNetNativeStatus mhnet_native_initialize(const char* documents_directory);

// Permanent shutdown (process termination): stops the backend owner; no backend attempt is
// possible afterwards. Must not be called on the owner's worker thread. Idempotent.
void mhnet_native_shutdown(void);

unsigned mhnet_native_selector_count(void);
const char* mhnet_native_selector_name(unsigned index);
const char* mhnet_native_selector_types(unsigned index);
const char* mhnet_native_version(void);

#ifdef __cplusplus
}
#endif
