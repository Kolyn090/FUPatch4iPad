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
    MHNetNativeLogUnavailable = 6,
    MHNetNativeRuntimeUnavailable = 7,
} MHNetNativeStatus;

// Verifies every selector on `class_name` (own method, exact type encoding from the identified
// binary's metadata) and installs all hooks, or none (rollback on any failure). Idempotent.
MHNetNativeStatus mhnet_native_install(const char* class_name);

// Full initialization: opens the diagnostic log in <documents>/MHNetDiagnostics, creates the
// process-lifetime runtime (configuration path <documents>/MHNetConfig/mhnet.json, read only at
// the first authenticatePlayer), then installs the hooks. Without a log nothing is installed and
// the game is untouched. Called once by the dylib constructor.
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
