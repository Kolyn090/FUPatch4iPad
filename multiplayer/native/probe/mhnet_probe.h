// Stage 4C.1B logging-only probe: installation API (also used by the host fixture tests).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MHNetProbeInstalled = 0,
    MHNetProbeAlreadyInstalled = 1,
    MHNetProbeClassUnavailable = 2,
    MHNetProbeSelectorUnavailable = 3,
    MHNetProbeSignatureMismatch = 4,
    MHNetProbeInstallFailed = 5,
    MHNetProbeLogUnavailable = 6,
} MHNetProbeStatus;

// Verifies every selected selector on `class_name` and installs all hooks, or none.
// Logs the outcome (if the log is open). Idempotent: a second call returns
// MHNetProbeAlreadyInstalled and changes nothing.
MHNetProbeStatus mhnet_probe_install(const char* class_name);

// Number of selected selectors and their names/encodings (for documentation and tests).
unsigned mhnet_probe_selector_count(void);
const char* mhnet_probe_selector_name(unsigned index);
const char* mhnet_probe_selector_types(unsigned index);
const char* mhnet_probe_version(void);

// Full dylib initialization (log open + install + writer); called by the constructor.
MHNetProbeStatus mhnet_probe_initialize(const char* log_directory);

#ifdef __cplusplus
}
#endif
