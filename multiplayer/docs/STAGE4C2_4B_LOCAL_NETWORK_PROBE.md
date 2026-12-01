# Stage 4C.2.4B: Local Network Permission Diagnostic

**Status:** implemented and tested on the host. A focused **self-review** by the implementing agent (not an independent audit) found no blocking defect, recorded the non-blocking findings in §7 and corrected the interpretation table. The self-review verdict (PASS WITH NON-BLOCKING FINDINGS) was accepted. Base: `c4889bb`. The diagnostic IPA build that follows this stage is a local artifact under `multiplayer/local/stage4c2_4b/`, not part of the repository; nothing has run on the device.

## 1. Why

On the iPad, the 4C.2.4A build showed that socket creation, descriptor configuration and the explicit bind all succeed. The first `connect()` to the configured PRO server then fails at once with `EHOSTUNREACH` (65).

At the same time:
- iOS never shows the local network alert;
- the app is absent from Settings > Privacy & Security > Local Network;
- a clean reinstall did not change this;
- Safari reaches the Mac, but Safari traffic is exempt from local network privacy (TN3179).

TN3179 offers two supported tools, both used here:
- **The alert trigger:** connecting a UDP socket to a local network address, which raises the alert without sending traffic.
- **The denial signal:** an `NWConnection` that waits with the unsatisfied reason `.localNetworkDenied` while access is not granted. iOS retries it automatically once access is granted.

## 2. Behaviour

**When a probe runs.** All of these must hold:
- **Opt-in:** an empty file `Documents/MHNetConfig/lnprobe` exists, next to `mhnet.json`. It is checked once, when the configuration is accepted (MHNet mode only); delete it to disable.
- **Foreground:** a flag set by `UIApplicationDidBecomeActive` and cleared by `WillResignActive`/`DidEnterBackground`; it starts false. A background attempt is skipped, because TN3179 says background operations never present the alert.
- **Trigger:** an accepted hall entry (`setMatchProc:1` that the adapter accepted as the configured hall).
- **Bounds:** one probe at a time, at most 8 per process.

**What a probe does.** Everything runs on its own serial queue, never on a game or main thread:
1. **UDP trigger:** `connect()` a UDP socket to the configured server. No datagram is sent; the errno is recorded.
2. **`NWConnection`:** plain TCP to the same server, which is the configured and LAN-validated address only. Each state change records the state, path status, unsatisfied reason (needs iOS 14.2, weak-linked; otherwise -1), error domain and error code.
   - **ready:** cancelled immediately, with no byte written; the server sees one connection open and close, without a login.
   - **failed:** cancelled.
   - **waiting:** kept, because the user may grant access while it waits, until a 5-second timeout, then cancelled.
3. **Release:** the connection and its timeout timer are released after the `cancelled` state.
   - If `cancelled` never arrives, the controller stops waiting after a 2-second grace and records `cancel_unconfirmed`. The game's `update` polls it, so this does not depend on the backend's own timer.
   - Permanent shutdown cancels a running probe.

**Respecting the user's decision.** One probe per hall entry, no loop and no matchmaking retry. The existing POSIX transport is unchanged and still runs. The probe runs alongside it and never delays or alters it.

## 3. Log records

Values only. No addresses, identifiers or payloads; host tests scan the log for the test addresses. The dylib version string is now `4C.2.4B-1`.

| Record | Fields |
|---|---|
| `lnprobe.enabled` | `value` (opt-in file present) |
| `lnprobe.skip` | `gen`; text `background`, `busy`, `limit` or `shut_down` (rate-limited) |
| `lnprobe.start` | `probe gen reason_api` |
| `lnprobe.trigger` | `probe errno` (UDP connect; 0 = ok) |
| `lnprobe.state` | `probe state path reason domain code`; text = state name |
| `lnprobe.end` | `probe gen state path reason domain code ms`; text = outcome: `ready`, `waiting_timeout`, `failed`, `unavailable`, `shutdown`, `cancel_unconfirmed`, `timeout_before_state` |

**Value codes:**
- `state` (`nw_connection_state_t`): 1 waiting, 2 preparing, 3 ready, 4 failed, 5 cancelled.
- `path` (`nw_path_status_t`): 1 satisfied, 2 unsatisfied, 3 satisfiable.
- `reason` (`nw_path_unsatisfied_reason_t`): 0 not_available, 1 cellular_denied, 2 wifi_denied, **3 local_network_denied**, 4 vpn_inactive.
- `domain` (`nw_error_domain_t`): 1 posix, 2 dns, 3 tls.

**Interpreting device records** (corrected in the self-review: these are indications, not proofs):

| Observation | Reading |
|---|---|
| `state=1 path=2 reason=3` (waiting, unsatisfied, `local_network_denied`) | Per TN3179, the app has **no local network access at that moment**: denied, or not (yet) granted. It does not by itself say why the alert did not appear |
| `state=3` (ready) | The Network framework path was allowed **when the probe connected**. TN3179 says the checks apply to all APIs, so first compare the timing with the POSIX failure: access may have been granted in between, for example from an alert raised by the trigger. Only a repeated POSIX failure on a later entry while probes keep reaching ready would point to something specific to the BSD path, such as the explicit bind |
| `path=2 reason=0` (`not_available`) | Unsatisfied **without a stated reason**. With a POSIX error (for example 65, 51 or 61), routing, reachability or refusal is the likelier reading, but iOS does not guarantee that a policy block always reports reason 3 |
| `reason=-1` | No reason information: either `reason_api=0` (iOS < 14.2), or no current path could be read (`path=-1`). Not evidence either way |
| `lnprobe.trigger errno=…` | The UDP connect's own result. TN3179 does not document which errno a denial produces, so this is recorded but not interpreted |
| `lnprobe.skip … "background"` | The app was **not active** (inactive or background) when the hall entry happened. This includes the time a system alert is on screen |
| No `lnprobe.*` lines | Not opted in, or MHNet not selected |

**Lifecycle notes (self-review):**
- **Departure and backgrounding don't cancel.** A running probe is independent of the matchmaking attempt. Hall departure (`matchCancel`/`matchEnd`) and backgrounding do not cancel it; it ends at its own 5-second timeout or on readiness. Only permanent shutdown cancels it. If iOS suspends the app, the probe's timer and the `update` poll resume after it returns to the foreground.
- **A system alert can make the app inactive.** Presenting the local network alert can make the app resign active (expected UIKit behaviour; not verified on the device). This does **not** interrupt a running probe, because the active flag is only checked at start. A hall entry made while the alert is visible is skipped and logged as `"background"`. Whether the game itself reacts to resigning active (for example by pausing) is unverified.

## 4. Files

| File | Content |
|---|---|
| `native/mhnet/local_network_probe.hpp/.cpp` (new) | Portable controller: opt-in, foreground, bounds, state handling, timeout, cancel grace, shutdown; backend and sink seam |
| `native/mhnet/local_network_probe_apple.h/.mm` (new) | Network framework backend: UDP trigger and `NWConnection`. MRR releases; a timer owned by each slot; the destructor cancels everything |
| `native/mhnet/mhnet_native.mm`, `mhnet_native_testing.h` | Runtime integration: opt-in check, foreground flag (UIKit notifications by name, no UIKit linkage), start on accepted hall entry, `update`-driven poll, shutdown, record logging, test seams; version string |
| `native/mhnet/build_ios.sh`, `run_host_tests.sh` | New sources; `-framework Network`; the controller test |
| `native/mhnet/test/local_network_probe_test.cpp` (new) | 51 checks |
| `native/mhnet/test/native_host_test.mm` | Real backend on loopback, plus integration (418 checks in total) |

## 5. Verification (macOS)

**Controller (51 checks):**
- opt-in and silent disabled mode;
- background skip, busy and limit;
- ready lifecycle with immediate cancel;
- denied waiting until the timeout;
- access granted while waiting;
- timeout from `poll` when the backend timer is missing;
- `cancel_unconfirmed` after the grace period;
- late events from an old probe ignored;
- failed and spontaneous cancel;
- unavailable API, `run()` failure and no reason API (iOS < 14.2);
- shutdown;
- a concurrent stress run.

**Real Network framework backend** (loopback, which macOS does not treat as a local network):
- a listener gives `ready`, then cancel and release;
- a closed port gives waiting or failed with POSIX error 61, then cancelled at the timeout and released;
- shutdown while running is cancelled and released;
- destroying the backend drains its queue.

**Integration:**
- the probe starts only when opted in, in the foreground, on an accepted hall entry;
- the POSIX hall entry still succeeds;
- busy and background skips;
- shutdown cancels the probe;
- log content and privacy.

**Results:**
- Host tests: ASan/UBSan, and TSan 3×. A first TSan run found a test-only use-after-free: a fire-and-forget timer outlived a stack-allocated probe. The backend now owns a cancellable timer for each slot.
- iOS compile check: the arm64 dylib builds with the Network framework added as a dependency, `nw_path_get_unsatisfied_reason` weak-imported, minimum iOS 12.0, no exports.
- No MHNet core source changed. The existing 4C.2.3 and 4C.2.4A IPAs and dylibs are unchanged.

## 6. Limitations

- **A late answer can be missed.** If the alert appears and the user answers after the 5-second timeout, the probe records `waiting_timeout`, although iOS would then have retried. The next hall entry runs a new probe.
- **Concurrency with POSIX.** The probe runs alongside the POSIX attempt, not before it, so the POSIX connect may still be refused while the alert is pending.
- **Reason needs iOS 14.2.** Earlier systems report `reason=-1`.
- **The UUID question stays open.** The probe cannot show why the alert is missing if iOS suppresses it, for example because of the shared main-executable UUID. It only reports the denial state. A unique-UUID variant (E2) is still a separate, unapproved step.
- **Foreground state comes from notifications.** If they were never delivered, the flag would stay false and probes would be skipped (`"background"`), which is visible in the log.

## 7. Self-review findings (non-blocking)

| ID | Finding |
|---|---|
| S1 | The interpretation table was overconfident (ready and `reason=0`); corrected in §3 |
| S2 | Hall departure and backgrounding do not cancel a running probe (bounded by its 5-second timeout and only one at a time); only permanent shutdown cancels it |
| S3 | The skip label `background` means "app not active", which includes an on-screen system alert |
| S4 | After `cancel_unconfirmed`, the backend keeps the old connection and timer until iOS delivers `cancelled`. A late timer event for that old probe is ignored by the controller (probe id mismatch). Bounded by the 8-probe limit |
| S5 | The opt-in marker is read once, when the configuration is accepted. Creating or removing it needs an app relaunch |
