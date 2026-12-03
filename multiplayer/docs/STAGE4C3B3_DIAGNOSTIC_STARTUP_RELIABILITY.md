# Stage 4C.3B.3: Diagnostic Startup Reliability

> Superseded policy (presence correction follow-up): native diagnostic logging has no
> file-count refusal and preserves all historical files. Unavailable logging never disables
> valid receive-only/bidirectional lobby UDP or MHNet startup. No manual cleanup is required
> for functionality. The historical behavior below records the previous implementation.


**Status:** implemented, independently reviewed (no Critical, High or Medium findings, no
functional defects; corrections L-1/L-3 applied and L-2 recorded below), committed. No IPA
build, device experiment, codec change or 4C.3C work. Base: `6badc93`. Dylib version `4C.3B-2`.

The problem: reaching the eight-file diagnostic retention limit silently disabled **all**
MHNet hooks (`mhnet_native_initialize` returned before the runtime and installation). The
confirmed mechanism and its inferred attribution to the earlier failed-launch window are in
[STAGE4C3B2_DIAGNOSTIC_RETENTION_AUDIT](STAGE4C3B2_DIAGNOSTIC_RETENTION_AUDIT.md). This stage
removes the coupling.

## 1. Implementation

| Area | Change |
|---|---|
| `mhnet_native.h` | `MHNetNativeDiagnosticsUnavailable = 8` appended (ordinals stable); `MHNetNativeLogUnavailable` stays reserved but is no longer returned; initialize contract documented. The status means: runtime created and hooks installed, log refused, experiments disabled — **MHNet selection itself is unchanged**, decided by configuration validation at the first authenticatePlayer with or without diagnostics (refinement 2) |
| `mhnet_native.mm` initialize | The log open is a **capability, never a gate**: `diagnostics_available = ok \|\| already_open` is recorded on the runtime before any claim; the runtime is created; hooks install through the unchanged transactional path; the breadcrumb — *"hooks installed; diagnostic log refused (reason); experimental lobby modes disabled"* — and the `DiagnosticsUnavailable` return happen **only after** runtime + installation succeeded, and claim only that (refinements 1 and 2). Hard failures (class/selector/signature/install/runtime) return unchanged and still install nothing. `diagnostics_status` records the most recent attempt's `OpenStatus`, so refusals are distinguishable |
| Experimental gate (`Bootstrap::load`) | `dry_run` requested without diagnostics is downgraded through the **existing** disabled path (the same one used for unimplemented modes) with an os_log breadcrumb; the control plane runs unchanged |
| lnprobe gate | `set_enabled(diagnostics_available && marker present)` — the probe's evidence is log-only, so the marker is ignored without diagnostics |
| Constructor | lifecycle observers register on `Installed`, `AlreadyInstalled` **and** `DiagnosticsUnavailable`; only hard integration failures skip them |
| `probe_log.{h,cpp}` | `test_inject_open_failure` and `test_inject_write_failure` (host tests only, `#ifdef MHNET_NATIVE_TESTING`): deterministic `create_failed` at the file-creation step and deterministic mid-session EIO write failure, replacing unreliable chmod-based tests (refinement 4; the write injection sets `errno = EIO` explicitly so the EINTR retry cannot loop). The logger itself is unchanged: same 8-file refusal, ring, caps, no deletion |
| Test seams | `mhnet_native_test_diagnostics_available()` / `..._diagnostics_status()`; `reset_runtime` mirrors `mhnet_probe::is_open()` |

**Refinement 6 (recorded):** `diagnostics_available` is a **startup** capability flag — it says
the log file was opened, not that later writes succeed. Mid-experiment storage failures are
already handled as counted, non-blocking drops (`probe_log emit_line`), and no flag claims
otherwise.

## 2. Failure semantics

| Condition | Result |
|---|---|
| Log opens | `Installed` / `AlreadyInstalled`; full behaviour |
| Log refused (8 files / bad directory / create failed) | `DiagnosticsUnavailable`: hooks installed, control plane fully operational, lobby/capture/lnprobe disabled, two os_log breadcrumbs (load-time + experiment-refusal) |
| Runtime allocation failure | `RuntimeUnavailable`, no hooks (fail closed, os_log breadcrumb added for the no-log case) |
| Class / selector / encoding / install failure | unchanged hard failures, nothing installed; a refused log never masks them |
| Storage failure mid-session | unchanged: counted drops, never blocks, session unaffected |
| Repeated launches past the limit | every launch functional and degraded; recovery is the existing manual clear (never automatic deletion) |

Logging without a writer is safe by construction and now test-covered: `post` no-ops,
`allow` returns false, `count_call` is a bounded atomic, `flush`/`flush_wait` no-op or return
immediately, `shutdown` guards — the background observer's bounded flush is *faster* with no
writer, not slower.

## 3. Tests (host suite, 1,063 checks; the new `test_startup_diagnostics` exercises the production `mhnet_native_initialize` decision path, not only `reset_runtime`)

- **(a) Eight existing logs:** initialize returns `DiagnosticsUnavailable`; hooks really
  installed (fixture IMP swapped, retry `AlreadyInstalled`); runtime exists; MHNet selected
  from a valid config with **no logger**; `dry_run` downgraded to disabled (no queues);
  lnprobe marker **ignored** (`probe->enabled() == false`, refinement 5); a full PRO
  matchmaking session (join → flag 2 → graceful close) runs with the logger closed; 4C.2
  send/receive semantics; invalid lobby values still select pass-through (validation
  independent of diagnostics).
- **(b) Directory failure** (a regular file where `MHNetDiagnostics` should be):
  `DiagnosticsUnavailable`, `diagnostics_status == bad_directory`.
- **(c) File-creation failure, injected deterministically:** `DiagnosticsUnavailable`,
  `diagnostics_status == create_failed`; injection cleared afterwards.
- **(d) Subsequent successful initialization:** after clearing the eight test fixtures and
  reopening the log, a fresh runtime restores the full experiment (queues, `dry_run`
  effective, a datagram translated).
- **(e)** the lnprobe gate is asserted inside (a).
- **(f) No-writer safety:** the whole control-plane scenario of (a), plus the suite's
  concurrent-shutdown test, run in the degraded state.
- **(g) Repeated degraded initialization across simulated launches:** three consecutive
  `mhnet_native_initialize` calls (retention limit, bad directory, injected creation failure)
  each return `DiagnosticsUnavailable` with the runtime and hooks intact.
- **(h) Mid-session write failure, separate from startup refusal (refinement 6):** with
  diagnostics **available** and a full `dry_run` session running, `test_inject_write_failure`
  makes every record write fail: the session proceeds normally (datagrams translated,
  hooks safe), every record is dropped and counted (`dropped_file_limit` grows), nothing
  reaches the file, `is_open()` and the startup capability flag are untouched, and after the
  injection is cleared, evidence collection **resumes** (records reach the file again).
- **Control-plane parity:** the same join → flag 2 → graceful-close flow is verified three
  ways — without diagnostics (a), with diagnostics and a failing writer (h), and with full
  diagnostics throughout the rest of the suite — with identical game-visible results.

Suite ordering: `test_installation`'s negative/rollback paths run first (install state must
be fresh); the real installation now happens **inside** the production initialization path of
`test_startup_diagnostics`, which also asserts the `AlreadyInstalled` retry.

## 4. Runs

- Host ASan+UBSan: **1,063 checks passed**; host TSan: **1,063 checks passed**, no reports.
- ctest normal: **25/25** (native_lobby 134, native_owner 941, native_adapter 1,629,
  session 2,978); ctest ASan+UBSan: **25/25**. The portable core is untouched.
- **4C.1B probe unchanged (refinement 8):** the probe dylib builds clean from the shared
  `probe_log` sources (injections compile away) with its version string `4C.2.0-1` and its
  fail-closed contract untouched; the probe host suites pass (`log_host_test` OK,
  `probe_host_test` OK).
- iOS arm64 compile (`-Werror`, no IPA): clean; version string `4C.3B-2`; dylib SHA-256
  `d7d10ce9bf79cf9fd66015ab97f3c4308e2d65d144f34c921e5adfc2070c7774`; no exported symbols;
  the same six TCP-control-plane/lnprobe socket imports as `4C.3B-1`; **no datagram
  syscalls** — no UDP data plane exists or is introduced.
- **Evidence preservation verified:** the 4C.3B.2 and 4C.2.4E evidence files re-hash to their
  recorded values after the full test matrix.

## 5. Remaining limitations

- In the degraded mode, evidence is os_log-only: an operator must check Console after a
  launch that produces no new `mhnet-native-*.log`, then clear old logs (never deleted
  automatically) to restore full diagnostics.
- The startup flag does not track ongoing write success (refinement 6, above).
- The 4C.1B probe dylib is a separate build whose whole purpose is logging; its fail-closed
  contract is deliberately unchanged. Previously built IPAs are unaffected.
- The retention mechanism's role in specific past failed launches remains **inferred** (the
  confirmed mechanism is in the audit doc); this stage removes the mechanism's ability to
  disable multiplayer either way.
- **L-2 (accepted):** the Runtime-allocation-failure path with diagnostics unavailable
  (`catch (...)` in `mhnet_native_initialize`) was verified by **source inspection**, not
  failure injection — no allocation-failure seam exists. It is four lines, mirrors the prior
  fail-closed behavior, and adds one os_log breadcrumb.
- **Every outstanding pre-live-UDP lifecycle prerequisite (§9.7 items 1–6 of
  [STAGE4C3A](STAGE4C3A_NATIVE_LOBBY_UDP_ARCHITECTURE.md)) remains open and mandatory.**
  No codec, UUID or capture-policy change is part of this stage.

## 6. Independent review disposition

The independent review (baseline `6badc93`, complete diff audited) found **no Critical, High
or Medium issues and no functional defects**, and independently reproduced the full
verification: host ASan+UBSan and TSan **1,063 checks** each, ctest normal and ASan+UBSan
**25/25**, core suites 134/941/1,629/2,978, iOS arm64 compile clean with version `4C.3B-2`
(SHA-256 `d7d10ce9…`, deterministic across builds, no exported symbols, **zero
`test_inject` symbols**, no datagram syscalls), the 4C.1B probe dylib unchanged
(`4.2.0-1`, SHA-256 `235b7e4e…`, fail-closed contract intact, host suites OK), and all
evidence hashes unchanged. Findings and dispositions:

| ID | Finding | Disposition |
|---|---|---|
| L-3 | Stale 1,041-check references (this doc §3, the handoff line) | Corrected to 1,063 |
| L-1 | Header comment did not acknowledge the defensive null-documents `MHNetNativeLogUnavailable` return | Comment corrected (`mhnet_native.h`); unreachable from the constructor's valid path |
| L-2 | Runtime-allocation failure with no diagnostics is inspection-only | Accepted and recorded above; no seam exists |
| I-1 | `MHNetNativeInstalled` no longer observed by host tests (first install occurs under a refused logger) | Accepted; production still returns it |
| I-2 | `diagnostics_available` set once; later initializes update only the status | Accepted; deliberate and documented in code |

**Verdict: PASS — ready to commit** (conditional on L-3, applied). The closeout corrections
are documentation and comments only; they introduce no behavioral changes.
