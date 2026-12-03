# Stage 4C.3B.2: Diagnostic Retention Audit (Read-Only)

> Superseded policy (presence correction follow-up): native diagnostic logging has no
> file-count refusal and preserves all historical files. Unavailable logging never disables
> valid receive-only/bidirectional lobby UDP or MHNet startup. No manual cleanup is required
> for functionality. The historical behavior below records the previous implementation.


**Status:** done (read-only source audit; no code change). Recorded separately from the corpus
analysis so the two investigations cannot be conflated. Base: `0816530`.

## 1. Confirmed mechanism (source code)

- **Limit:** `probe_log.h:25` — `max_files = 8` by default ("Refuse to create more logs than
  this"). `mhnet_native.mm:1054` constructs the default `LogConfig`, so the device limit is 8.
- **Counting:** `probe_log.cpp:181-189` — every entry in `Documents/MHNetDiagnostics` whose
  name begins with `mhnet-native`, regardless of age or extension. All launches of every
  MHNet build share this directory; Sideloadly install-overs preserve `Documents`, so files
  accumulate across installs and builds.
- **Behavior at the limit:** `probe_log.cpp:190` returns `OpenStatus::too_many_files` —
  **total refusal, never deletion, never rotation** (`probe_log.h:36`). No error file, no
  partial operation.
- **Coupling:** `mhnet_native.mm:1052-1059` — a refused log makes `mhnet_native_initialize`
  return `MHNetNativeLogUnavailable` **before** the Runtime, hook installation and observer
  registration. The constructor then returns early (`mhnet_native.mm:1188`). Consequence:
  **the entire MHNet integration is silently absent** — the game runs its original GameKit
  behavior, and the only evidence is a single `os_log` line ("MHNet log unavailable (…); no
  hooks installed"), visible only via Console.
- **Other refusal paths behave identically:** `bad_directory` (mkdir/lstat/opendir failure),
  `create_failed` (file creation failure), `no_memory`.
- **Safety once closed (verified properties):** `post()` no-ops (`probe_log.cpp:231`);
  `allow()` returns false (`:254`); `count_call()` is a bounded atomic (`:275`);
  `flush()`/`flush_wait()` no-op or return immediately (`:284`, `:341-343`); `shutdown()`
  guards on the open flag (`:355`). A closed logger can never block or corrupt a caller.
- **A normally launching game proves the dylib loaded:** a missing or signature-invalid
  embedded dylib aborts the process at load time. "App runs, no new log file" therefore
  indicates refused diagnostics (MHNet disabled), not a failed dylib load; the two are
  further separable by the single `os_log` refusal record.

## 2. Inferred attribution (not per-launch proven)

Which particular failed launches hit the limit **cannot be proven launch-by-launch**: those
launches produce no logs by definition. The attribution rests on the operator's confirmed
observation — newly generated diagnostic logs could not be found immediately before the
connectivity recovery, and deleting all old `MHNetDiagnostics` files was the last action
before recovery. The consistent reading: some launches in the failure window ran with **no
hooks at all** (their hall-search failures were the original GameKit path, not MHNet
`EHOSTUNREACH`), and the deletion restored hook installation for the successful run.

Two consequences follow, both stated as inference:

1. The earlier `EHOSTUNREACH` diagnostics (first 4C.3B attempt; the lnprobe-restored attempt)
   come from launches **before** the limit was reached — those runs had an active MHNet stack
   and their failures are **not** attributable to the retention mechanism.
2. The **UUID-isolation attribution is confounded**: the successful run (pid 34671) followed
   both the UUID IPA change and the diagnostic-file deletion; the deletion alone suffices to
   restore hooks to an install that had silently lost them. The UUID change remains unproven
   as the fix.

## 3. Operator guidance and follow-up

After every install or launch, expect a **new** `mhnet-native-*.log`; its absence means
diagnostics (and with them the entire current MHNet integration) are disabled — check
Console for the refusal line, then clear old logs to recover. The design proposal
(Stage 4C.3B.3, pending approval) removes the coupling so retention exhaustion can no longer
disable multiplayer, while keeping every existing evidence file and refusing experiments that
require diagnostics.
