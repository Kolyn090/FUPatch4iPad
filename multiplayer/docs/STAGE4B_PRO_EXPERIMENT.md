# Stage 4B.2 — validated standalone PRO control client

**Current checkpoint:** [Stage 4B.4.3 offline lobby schema research](STAGE4B_LOBBY_SCHEMAS.md) is complete for the three observed keys (0x6101, 0x6402, 0x6003); no schema was activated. [Stage 4B.4.2 actual receive-only capture](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) is externally VERIFIED: 16 complete current-member PSP lobby datagrams, 1880 bytes, zero rejections, confirmed TCP/UDP closure. Stage 4B.4.1 receive diagnostics passed the user's manual macOS run (15/15 CTest entries, real TCP and UDP loopback included). [Stage 4B.3](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) control-plane discovery and departure remain VERIFIED. No outbound PDP, real PTP, translation delivery, native integration or gameplay is established. Earlier gates/results below describe their historical checkpoints.

**Historical Stage 4B.3.1 checkpoint:** Stage 4B.2 remains COMPLETE. [Stage 4B.3.1](STAGE4B_PEER_EXPERIMENT.md) now implements/offline-tests opt-in expected-peer verification and full updated roster diagnostics. Its live Stage 4B.3.2 procedure still requires separate authorization. Historical experiments, measurements and audit findings below are preserved; no actual shared-peer verification has been performed.

**Stage 4B.2 COMPLETE within its documented control-plane scope.** The user reports successful [delayed same-process reconnection](#completed-control-plane-validation) against the owned PPSSPP1.20.4 PRO server: both cycles complete with a tested1000ms wait, valid scan/join responses, heartbeat and confirmed cleanup. Immediate reconnect remains a known limitation;1000ms is the tested policy for this configuration, not a universal protocol requirement. **Stage 4B.3 is CONDITIONALLY READY** for a separately authorized [shared-group peer discovery experiment](#next-experiment-gate).

Prior source-binding failures, single-session successes, immediate reconnect failure, static review and deterministic results remain historical evidence below. Codex performs no implementation or networking during this documentation update. Destination127.0.0.1, source127.0.0.2 and the fail-closed data plane remain unchanged; this completion does not establish native/gameplay interoperability.

## Identified server and remaining prerequisites

**VERIFIED by the user, not independently inspected during this checkpoint:**

| Item | User-provided identification |
|---|---|
| Application/version | PPSSPP **1.20.4**, `/Applications/PPSSPPSDL.app` |
| Server process | `PPSSPPSDL` |
| Observed listener | **IPv4 TCP `*:27312` (LISTEN)** |
| Intended client destination | **127.0.0.1:27312** |
| Product | MHFU USA, **ULUS10391** |

The [pinned server source](../analysis/psp/SERVER.md) binds **INADDR_ANY**, not loopback-only. The reported wildcard listener is consistent with that behavior. A loopback-only client does not isolate the server from other interfaces. Before the separately authorized manual experiment, confirm ownership of the specific process/PID and host, verify that the existing test environment isolates the wildcard listener from unintended clients, and record any applicable firewall/interface restrictions. Do not assume the installed server is loopback-only or silently reconfigure it. No server/emulator was launched, configured or connected to here.

Read-only inspection commands for the operator (not executed in this checkpoint):

```sh
lsof -nP -iTCP:27312 -sTCP:LISTEN
/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' /Applications/PPSSPPSDL.app/Contents/Info.plist
/usr/libexec/PlistBuddy -c 'Print CFBundleVersion' /Applications/PPSSPPSDL.app/Contents/Info.plist
/usr/libexec/PlistBuddy -c 'Print CFBundleExecutable' /Applications/PPSSPPSDL.app/Contents/Info.plist
```

Using the actual PID from `lsof`, inspect `ps -p PID -o pid=,user=,comm=,command=` and `lsof -nP -a -p PID -iTCP:27312 -sTCP:LISTEN`, replacing `PID` with that observed number. Record the executable path, architecture, installed build identifier/revision if available, server settings, listener scope, date and independent server log source. Version1.20.4 alone does not prove that the installed build matches pinned reference revision `454387f4a924164475cdc289d389fe8e4373039f` or its protocol behavior. Missing build metadata must remain UNKNOWN rather than invented.

The expected service is the **legacy packed IPv4 TCP PRO control protocol** described in [packets](../analysis/protocol/PACKETS.md) and [session boundaries](../analysis/protocol/SESSION.md). A listening port is not successful registration. No relay/TLS/version negotiation, DNS, Matching/GameMode, PDP/PTP or game payload exchange is added. Ensure the synthetic MAC is not already in use; start with one controlled client in the intended isolated test environment. Multiple peers with the same observed IPv4 can conflict with the existing direct-IPv4 registry profile; such a rejection must be diagnosed, not bypassed.

## Build and safe commands

Run from the repository root with the installed toolchain and no dependency downloads:

```sh
cmake -S multiplayer/mhnet -B multiplayer/local/build/mhnet
cmake --build multiplayer/local/build/mhnet
multiplayer/local/build/mhnet/mhnet_pro_probe --help
multiplayer/local/build/mhnet/mhnet_pro_probe --dry-run --source-ip 127.0.0.2 --server 127.0.0.1 --port 27312 --mac 02:4D:48:00:00:01 --nickname MHNetProbe --room-family Q --room-index 0 --timeout-ms 5000 --observe-ms 2500 --cleanup-ms 1000 --cycles 2 --reconnect-delay-ms 1000
```

Help and dry-run were executed successfully here. Neither calls `ControlSocket::start()` or opens a socket. With no mode, the executable returns2 and requires either dry-run or explicit `--execute`; the opt-in is not inferred from a valid configuration.

**Validated manual configuration — recorded for reproduction outside the sandbox, not executed by Codex:**

```sh
/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/build/mhnet/mhnet_pro_probe --execute --source-ip 127.0.0.2 --server 127.0.0.1 --port 27312 --mac 02:4D:48:00:00:01 --nickname MHNetProbe --room-family Q --room-index 0 --timeout-ms 5000 --observe-ms 2500 --cleanup-ms 1000 --cycles 2 --reconnect-delay-ms 1000
```

The command requests two fresh cycles with a1000ms configured wait after successful first-cycle cleanup. Use `--cycles 1` for one session (no inter-cycle wait), or omit `--reconnect-delay-ms`/set it to0 to preserve immediate two-cycle behavior. There are no automatic retries or indefinite reconnects. Client nickname/MAC/group are experiment choices, not previously observed server registration. Q/index0 formats as **MHP2Q000**, product is fixed to **ULUS10391**. No actual experiment command was run here.

## Actual command-line interface

| Option | Default / validation |
|---|---|
| `--help`, `--dry-run`, `--execute` | Mutually exclusive modes; only execute admits socket opening |
| `--server` | Destination remains exact text `127.0.0.1` only; no DNS, alternate IPv4 spelling, IPv6 or fallback |
| `--source-ip` | Optional; exact `127.0.0.1` or `127.0.0.2` only; binds source port0 before connect. Omission preserves automatic source selection; no bind fallback |
| `--port` |27312; decimal1..65535 |
| `--mac` |02:4D:48:00:00:01; six colon-separated hexadecimal bytes, valid locally administered unicast |
| `--nickname` |MHNetProbe; printable ASCII1..127 bytes, validated by the existing PRO encoder |
| `--room-family`, `--room-index` |Q/A and0..23; existing room formatter validates product/family/index |
| `--timeout-ms` |5000;100..60000; applied to connect, LOGIN/write, SCAN/join and each probe milestone/admission deadline |
| `--observe-ms` |2500;0..30000;0 skips the observation interval; an interval at least2000ms requires a local PING transmission |
| `--cleanup-ms` |1000;100..5000; separate bounded cleanup grace |
| `--cycles` |1; only1 or2 |
| `--reconnect-delay-ms` |0; unsigned decimal0..30000; positive wait applies only between successful, fully cleaned cycles |

Unknown/duplicate flags, missing values, malformed/overflowing unsigned numbers and unsupported configuration fail before network admission. Raw programmatic options are revalidated by `run()` as well. No product override or synthetic data-plane permission is exposed.

## Ownership, progression and output

The [tool implementation](../mhnet/tools/pro_probe.cpp), [private support interface](../mhnet/tools/pro_probe.hpp) and [executable entry point](../mhnet/tools/pro_probe_main.cpp) reuse the existing source-bind path in [ControlSocket](../mhnet/include/mhnet/control_socket.hpp). The small `mhnet_pro_probe_support` target allows the exact CLI/progression code to run against the syscall seam in tests. It adds no protocol encoder/parser, membership registry, TCP owner or Session replacement. The only socket-owner changes for source binding are its two-address source allowlist, exact requested-source verification and a copied observed local endpoint; protocol serialization, Session and data transport behavior remain unchanged.

The driver uses actual monotonic time in the executable, finite poll readiness waits of at most20ms, no production thread and no artificially advanced protocol clock. Each wait has a deadline and a hard100,000-iteration ceiling. Snapshot/admission pressure retries without bypassing owner input/receipt semantics. The observation wait is bounded by its requested interval plus one operation deadline, allowing a due PING/retained receipt to settle at an interval boundary. Cleanup has at most256 iterations within its own grace; its waits are at most1ms. These are probe bounds, not native game timeout units.

The sequence is verified TCP establishment → local LOGIN write completion → SCAN → valid SCAN_COMPLETE and copied observations → configured room CONNECT → valid BSSID/backend join → bounded heartbeat observation → DISCONNECT → actual descriptor close → terminal drain/reset/cleanup. A completed empty scan is valid; joining does not require a matching scan row. The probe never scans while joined. No LOGIN, PING or leave ACK is invented. Provisional membership is reported as gated; peer details are copied from the active roster only after Session confirms membership.

Output uses monotonic millisecond timestamps and includes effective configuration, separate control outcomes, server responsiveness evidence, scan groups/BSSIDs, active peer MAC/IPv4/name, local heartbeat transmissions during observation (excluding the one-byte DISCONNECT), leave, closure, symbolic status plus separate errno, and cumulative descriptor counts. Untrusted names/groups are escaped before printing. Final per-cycle fields distinguish `tcp_connected`, `login_sent`, `server_responsive`, `backend_joined`, `cleanup_complete` and always `game_synchronization_unavailable=true`. Local send acceptance is never a delivery acknowledgement or successful MHFU multiplayer.

Exit codes: **0** for valid help/dry-run or all required experiment cycles completed and cleaned; **2** for invalid configuration/missing opt-in; **1** for required milestone/cleanup failure; **130** for cancellation/interruption. SIGINT/SIGTERM handlers only store a `sig_atomic_t` flag; Session/closure runs synchronously in the owner thread. Failed or cancelled cycles shut down, retain/drain terminal outcomes and reset only after confirmed actual close. Cleanup verifies one terminal result per admitted command, no pending source events/input/receipts and equal opened/close-call/confirmed-close counts. Closure uncertainty refuses reset and returns nonzero. Unexpected allocation/output exceptions retain RAII emergency shutdown; they cannot produce a successful cleanup attestation.

## Acceptance for the later real experiment

A valid normal run must show exact effective product/MAC/name/group, verified TCP connection, fully sent LOGIN distinct from responsiveness, a valid completed scan (possibly empty), valid BSSID plus backend join, the requested bounded observation, DISCONNECT/local closure and complete terminal/descriptor cleanup. Correlate those observations with independent server logs for LOGIN/product/group/leave. A full LOGIN write alone proves neither registration nor compatibility. An optional second cycle must start fresh and show no prior input/receipt replay.

On failure, preserve the timestamped probe output and server log together, plus build/configuration, endpoint and listener inspection. The failure dump retains bounded owner diagnostics including statuses, errno, actions, byte counts and incarnations. Distinguish refusal, EOF/truncation/protocol failure, timeout, identity conflict and closure uncertainty. A legacy join rejection can close the stream; no join NACK is fabricated. Do not relabel backend membership as Gathering Hall synchronization, GameKit authentication, native ABI correctness, gameplay or PPSSPP interoperability.

## Initial client verification and gate

**VERIFIED here:** normal and ASan+UBSan builds pass **12 suites /450,190 reported checks**: the prior430,193 core/integration checks +19,765 control-owner checks +**232 new probe checks**. The thirteenth registered CTest, real loopback, **skips at EPERM bind** in this environment. Final builds have zero compiler warnings/sanitizer findings. This is not real-loopback sanitizer success or actual PRO registration.

The new [deterministic tests](../mhnet/tests/pro_probe_tests.cpp) cover validation/non-loopback rejection, no-opt-in/help/dry-run with zero socket creation, independent exact LOGIN/SCAN/CONNECT/PING/leave histories, fragmented positive short writes and selected WOULD_BLOCK, empty/two-row scan, peer/BSSID progression, EOF-based join rejection, server EOF/refusal, connect/scan/join deadlines,0/short/full heartbeat intervals, cancellation, cleanup/uncertain close, wait errno, process-status mapping and fresh second cycles. **23 scripted descriptors /23 close calls /zero live or duplicate closes** are accounted for; the intentional uncertain-close test does not claim actual closure confirmation. All admitted control tokens are matched to terminal outcomes on completed cleanup paths. OS signal delivery and every allocator site are not exhaustively tested.

Stage 4B.1's externally observed normal-build947-check loopback pass,15 fixture descriptors opened/closed and20 successful repetitions remain separate historical evidence in the [control I/O report](STAGE4B_CONTROL_IO.md#completed-manual-macos-loopback-validation). They were not repeated successfully in this sandbox or counted as probe/server evidence.

**At the original client-preparation checkpoint, actual PRO execution was still pending.** The user has identified PPSSPP1.20.4 and its wildcard listener. No actual PRO connection, PPSSPP/game launch, proprietary binary loading, data-plane/GUI/production change, dependency installation, branch change, commit or push occurred. No registration success is claimed. Stop before the first actual PRO connection.


## Explicit loopback source binding follow-up

**VERIFIED externally, as reported by the user:** the first actual probe against PPSSPP1.20.4 established TCP, locally wrote LOGIN144 and SCAN1, then received a connection reset with macOS errno54 (`ECONNRESET`). No server response was received and resource cleanup succeeded. These local writes do not prove the server accepted LOGIN or SCAN; registration, scan completion and joining remain unverified.

The user also verified PPSSPP's own established PRO connection from127.0.0.1, manually configured a temporary loopback alias, and successfully verified socket binding to both127.0.0.1 and127.0.0.2. **INFERRED leading hypothesis:** the user-reported reading of PPSSPP1.20.4 server source indicates duplicate-IP rejection during connection admission; the existing127.0.0.1 connection may explain the reset. This is not a confirmed runtime root cause. The older [pinned-source server findings](../analysis/psp/SERVER.md) permit duplicate IPs under a cap; do not conflate that revision with the reported1.20.4 admission behavior. No new server-source import or broad reverse engineering was performed.

`--source-ip 127.0.0.2` now maps directly to existing `ControlSocketOptions::source={127.0.0.2,0}`. No second binding mechanism is introduced. The existing nonblocking socket is configured, explicitly bound with an OS-assigned ephemeral port, then connected to127.0.0.1:27312. Only127.0.0.1/127.0.0.2 are allowed as explicit sources;127.0.0.2 remains forbidden as a destination. The reserved local registry IPv4 follows the requested source; no IPv4 is added to LOGIN or any other wire record, and the data plane remains fail-closed.

After successful SO_ERROR/peer checks, the existing `getsockname` seam must report the exact requested source and a nonzero port before Session establishment. With no source option, no bind is performed and the previous127.0.0.1 verification is preserved. Configuration prints `requested_source=...:0` (or `automatic`) and `effective_source=unavailable` until queried. Connection/failure/final diagnostics print the actual observed address/ephemeral port. `ControlSocketView::effective_source` retains the most recent getsockname observation for that incarnation, including a rejected mismatch, through close/reset for diagnostics; it clears on the next start. It is an observation, not a successful-connection attestation.

Bind failure preserves the actual errno, closes the descriptor once, never calls connect and never tries a fallback source. Address mismatch or local-query failure prevents Session establishment and LOGIN, then closes normally. No alias, interface, server or privileges are changed by the executable; a missing alias must surface as a bind error. The provided command is for manual execution only; Codex did not run it.

**VERIFIED deterministically:** source binding/order, allowlists, no fallback, bind errno/once-only cleanup, effective-address/port verification, query failure, retained observation/reset/new incarnation, explicit/default/dry-run behavior and unchanged exact wire bytes. Normal and ASan+UBSan pass12 suites /**450,665 reported checks**:430,193 original core/integration +**20,171** control-owner +**301** probe checks. Scripted ownership:55 control-owner descriptors/55 close calls and31 probe descriptors/31 close calls, zero live/duplicate closes. Final compiler warnings/sanitizer findings: zero. The real-loopback regression skips at EPERM bind in the sandbox; neither real alias-source operation nor real-loopback sanitizer success is claimed. The socket-free alias dry run succeeds.

The failed default-source experiment, duplicate-IP hypothesis and successful manual alias binds are separate from implementation verification. The next actual127.0.0.2-source PRO attempt remains manual and unexecuted by Codex. Whether it yields valid server responses and resolves the admission failure is UNKNOWN. No PRO wire/lobby translation, real PDP/PTP, native/GUI/server modification, dependency, interface command, commit or push is part of this follow-up.


## Reconnection timing investigation

### Actual external experiments — user-reported evidence

All runs below used the owned PPSSPP1.20.4 PRO server at127.0.0.1:27312, MHNet source127.0.0.2, productULUS10391 and groupMHP2Q000. Codex did not run these experiments.

- Four independent registration sessions succeeded through LOGIN, SCAN_COMPLETE, CONNECT_BSSID, heartbeat, leave and confirmed local closure. This verifies the reported control-service operations; it does not establish MHFU gameplay compatibility.
- In the immediate two-cycle run, cycle1 completed. Local closure was observed at **4415182918ms**, cycle2 connected at **4415182918ms**, and cycle2 wrote LOGIN/SCAN before reset at **4415182921ms**, macOS errno54 (`ECONNRESET`). Both descriptors closed successfully. No further per-operation counts or server removal times are inferred.
- Two separate single-cycle processes separated by a one-second interval subsequently completed successfully. This changes both timing and process lifetime, so it does not isolate the cause to server cleanup or exclude retained client-side state.
- All13 CTest suites passed manually on macOS, including actual loopback validation, as reported for the pre-refinement code. This normal-build report is distinct from the new sandbox regression/sanitizer runs below; no external real-socket sanitizer result was supplied.

### Pinned source review and hypothesis limits

**CONFIRMED in pinned revision454387f4a924164475cdc289d389fe8e4373039f:** the server accepts new connections and calls `login_user_stream` before its existing-user receive pass checks EOF/fatal receive/timeout and calls `logout_user`. New admission can therefore inspect an old registration before that pass has processed its closure. [Admission/receive ordering](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L1880-L1946).

`disconnect_user` removes room membership and clears group pointers, while `logout_user` unlinks the registration node, closes the server stream and frees its user/game accounting. A locally confirmed client close or completed leave does not attest that the remote registration has been removed. [Room departure](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L964-L1057), [registration logout](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L670-L730).

The pinned admission code counts duplicate IPs and permits them below a16-user per-IP cap; it does **not** prove the stricter duplicate-IP behavior reported for the installed1.20.4 server. Its final select wait is at most50ms, not a promised cleanup deadline or a bound for a different installed build/OS schedule. [Admission policy](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L502-L565), [cap](../references/ppsspp/Core/HLE/proAdhocServer.h#L46), [wait](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L2080-L2100).

**INFERRED leading hypothesis:** delayed server-side removal combined with installed-server duplicate-IP admission restrictions may explain the immediate reset. The preserved client object, OS state and separate-process confound prevent a conclusive runtime root cause. Existing deterministic reset/token/byte-history checks do not eliminate every possible live client-state issue. No reproducible networking-core defect has been established and this refinement makes **no further ControlSocket, Session, parser or transport changes**.

### Probe-only delay contract

`--reconnect-delay-ms` defaults to0 and accepts0..30000ms; negative, malformed/overflowing, missing, duplicate or out-of-range arguments fail before sockets. Omission/0 adds no wait. Positive delay runs only when another explicitly requested cycle remains and the previous cycle and full cleanup succeeded. It starts after confirmed local closure, terminal drain and owner reset, with no descriptor open. Single-cycle runs, failed cycles and final cycles do not wait. A failure never triggers an automatic retry.

The executable uses its existing real monotonic clock and cancellation-aware finite poll waits of at most20ms with no registered descriptor. Elapsed subtraction handles deadlines without overflow; backward clocks fail and a100,000-iteration ceiling prevents an unadvancing clock from looping forever. No protocol timers, source buffers or socket operations are driven during this wait. SIGINT/SIGTERM remain flag-only handlers; cancellation stops before the next connection when observed. Probe cleanup also recognizes a previously reset, fully drained idle owner if cancellation arrives immediately before the next socket opens; it does not repeat reset or attest an uncertain close.

Diagnostics report `requested_ms` and `actual_wait_ms` for the deliberate wait, then `actual_inter_cycle_ms`, `local_close_observed_ms` and `connect_attempt_ms` immediately before passing that attempt timestamp to `ControlSocket::start`. The inter-cycle measurement includes successful cleanup/scheduling overhead; it is elapsed time between client-side observations, not remote registration removal or a packet timestamp. Scheduler delays can make the actual interval longer than requested. The same-process two-cycle command above varies timing while retaining the same owner. Its later reported success is recorded below; independent server admission/logout evidence is still needed to establish the precise rejection mechanism. **1000ms is an experiment setting, not a proven universal cleanup threshold.**

### New deterministic verification

Normal and ASan+UBSan pass **12 suites /450,800 reported checks**:430,193 original core/integration +20,171 owner +**436 probe checks**. Final compiler warnings and sanitizer findings: zero. The existing real-loopback CTest remains explicitly skipped here at EPERM bind, not a real-socket sanitizer pass. The proposed two-cycle1000ms dry run succeeds without sockets or waiting.

New tests verify valid/invalid/raw/dry-run configuration, default0, non-round25ms,1000ms and maximum30000ms delays; no live descriptor during any wait; close-before-second-open timing; no delay for single/failed/final cycles; cancellation during waiting and immediately before a new cycle; wait errno, backward and stalled clocks; exact fresh repeated wire histories and independent incarnation after numeric fd42 reuse. The probe suite accounts for **46 scripted descriptors /46 close calls /zero live or duplicate closes**. These injected clocks/results are not actual-server evidence and do not prove that delay fixes the observed reset.

This targeted refinement changes only probe options/driver/tests and documentation. No actual PRO connection, network/interface/server change, wire/lobby change, native/PDP/PTP implementation, dependency installation, commit or push occurred. At that refinement checkpoint the delayed actual run was still pending; its subsequent manual result is recorded below.


## Completed control-plane validation

**VERIFIED externally, as reported by the user; normal manual execution against the actual owned PPSSPP1.20.4 PRO server. Stage 4B.2 is complete within this control-plane scope.** No tests or network operations were executed by Codex for this documentation-only completion update.

| Configuration | Validated value |
|---|---|
| Server / source |127.0.0.1:27312 /127.0.0.2 |
| Product / selected group |ULUS10391 /MHP2Q000 |
| Same-process cycles / configured reconnect delay |2 /1000ms |

| Reported actual result | Cycle1 | Cycle2 |
|---|---|---|
| Completion |Success |Success |
| Effective source port |59247 |59254 |
| SCAN_COMPLETE / CONNECT_BSSID |Both received |Both received |
| Scan observation |MHP2Q023 |MHP2Q023 |
| Heartbeats transmitted |1 |1 |
| Terminal outcomes |4/4 |4/4 |
| Final status / errno |OK /0 |OK /0 |

The **actual wait was1000ms** and the **observed local-closure-to-next-attempt interval was1000ms**. Final cumulative descriptor accounting was **2 opened,2 close calls,2 confirmed closes**. These are exactly the supplied measurements; no additional timing, per-repeat statistics or sanitizer outcomes are inferred. The observed scan groupMHP2Q023 is distinct from the selected/joined groupMHP2Q000; scan discovery alone does not establish shared-group participant discovery.

This verifies delayed same-process reconnection for the identified server/configuration while retaining the client process and owner. It strengthens the server-cleanup timing hypothesis, but **does not conclusively establish the original server-side rejection mechanism** or eliminate every timing-dependent client/OS explanation. Locally confirmed closure still does not acknowledge remote registration removal.

**Known limitation retained:** the immediate two-cycle experiment reset cycle2 with errno54 after LOGIN/SCAN,3ms after same-millisecond local close/reconnect. The default delay remains0; no automatic retry or protocol change was made. The validated local experiment policy is `--cycles 2 --reconnect-delay-ms 1000`. It is not a minimum proven delay, a universal cleanup bound, a server acknowledgement or a requirement of the PRO wire protocol.

The earlier user-reported all13 manual macOS CTests passing (including real loopback) and the last sandbox normal/ASan+UBSan result (**12 suites /450,800 checks**, real loopback **skipped at EPERM**, zero warnings/findings) remain separate evidence sets. Neither the actual PRO run nor manual normal-build loopback success establishes real-socket sanitizer coverage. No implementation or test rerun was part of this final documentation update.

Completion covers verified TCP/local source, LOGIN progression, valid scan completion/observations, BSSID/backend membership, heartbeat, leave, terminal outcomes, descriptor closure and the tested delayed same-process lifecycle. It does **not** establish native MHFU integration, GameKit authentication, full lobby translation, PDP/PTP traffic, shared Gathering Hall presence, quests or gameplay compatibility. Historical findings and counts remain preserved.

## Next experiment gate

**Stage 4B.3 CONDITIONALLY READY — shared-group peer discovery only, subject to separate explicit authorization.** The completed Stage 4B.2 experiment does not establish discovery of an actual expected remote peer.

### Historical Stage 4B.2 probe output and acceptance gap

This subsection records the pre-4B.3.1 audit. The [current opt-in criteria](STAGE4B_PEER_EXPERIMENT.md#probe-options-and-acceptance-rules) supersede its diagnostic limitations; legacy mode still does not require an expected peer.

At that audit, source review confirmed that the initial active roster printed peer MAC, IPv4, nickname and local flag after backend join. SessionMembershipChange output reported subsequent membership changes with only MAC and active/removed state, without a complete updated peer/roster description. That documentation-only audit added no instrumentation; Stage 4B.3.1 subsequently adds the complete diagnostic output.

Legacy join success criteria still require backend membership/BSSID, **not a particular remote peer**. Therefore exit0, BSSID, an active local entry or a completed scan cannot by themselves pass a Stage 4B.3 shared-peer experiment. A late change line alone also does not supply every updated peer detail.

### Required preconditions and manual evidence

- Obtain explicit authorization for the shared-group experiment and identify the owned expected remote peer, its PPSSPP build/configuration, MAC and observed IPv4, product and selected group; retain distinct identities and existing endpoint/data-plane restrictions.
- Obtain independent **PPSSPP-side peer/group observations**, with corresponding server evidence where available, to corroborate the expected remote peer and MHNet membership. Probe output alone is insufficient, especially where late event lines omit updated details.
- **Verify server isolation before execution.** The recorded IPv4 TCP `*:27312` listener is wildcard-bound; client loopback restriction is not evidence that the server is isolated. Confirm the owned test environment and intended participants before any separately authorized run.
- Treat **MHP2Q023 as a candidate only**. Reconfirm its current presence and association with the identified owned peer/product/group before an experiment selects it. The historical scan observation does not prove that the group still exists, is owned or contains the expected peer; the completed Stage 4B.2 run joinedMHP2Q000.
- Define manual success around the **identified expected remote peer** in the same group and corroborated membership/discovery observations. Record whether each observation came from the initial full active roster, a later MAC/state event or independent PPSSPP-side evidence; do not claim missing updated details from the current event output.

Actual shared-peer discovery is unverified. No Stage 4B.3 experiment, networking, implementation/test change, data-plane/native/GUI scope, dependency installation, commit or push occurs in this documentation audit. Historical measurements, test counts and the unresolved immediate-reconnect rejection mechanism remain unchanged.
