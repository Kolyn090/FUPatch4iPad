# Stage 4B.1 — bounded TCP control owner

**Current checkpoint:** [Stage 4B.4.3 offline lobby schema research](STAGE4B_LOBBY_SCHEMAS.md) is complete for the three observed keys (0x6101, 0x6402, 0x6003); no schema was activated. [Stage 4B.4.2 actual receive-only capture](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) is externally VERIFIED: 16 complete current-member PSP lobby datagrams, 1880 bytes, zero rejections, confirmed TCP/UDP closure. Stage 4B.4.1 receive diagnostics passed the user's manual macOS run (15/15 CTest entries, real TCP and UDP loopback included). [Stage 4B.3](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) control-plane discovery and departure remain VERIFIED. No outbound PDP, real PTP, translation delivery, native integration or gameplay is established. Earlier gates/results below describe their historical checkpoints.

## Historical Stage 4B.3.1 superseding project status

**Stage 4B.2 is COMPLETE within its restricted PRO control-plane scope**, including the externally verified delayed same-process reconnection using the tested1000ms policy. See the [completed Stage 4B.2 validation](STAGE4B_PRO_EXPERIMENT.md#completed-control-plane-validation) for exact experimental evidence and limits. **Stage 4B.3 is CONDITIONALLY READY** only for a separately authorized shared-group peer discovery experiment under the [current prerequisites](STAGE4B_PRO_EXPERIMENT.md#next-experiment-gate).

This document preserves historical Stage 4B.1 evidence, original authorization gates and time-specific Stage 4B.2 readiness statements below. Statements there that registration was unverified or Stage 4B.2 was conditional describe those checkpoints; they do not override the later completed control-plane validation. Historical authorization gates are preserved as history and do not authorize Stage 4B.3. Native integration, actual shared-peer discovery, real PDP/PTP, Gathering Hall and gameplay remain unverified.

Stage 4B.3.1 subsequently completed [offline expected-peer diagnostics](STAGE4B_PEER_EXPERIMENT.md) without changing this owner. The live Stage 4B.3.2 shared-peer gate is still pending separate authorization and evidence.

## Historical Stage 4B.1 completion status and authorization gate


**Stage 4B.1 COMPLETE; Stage 4B.2 CONDITIONALLY READY.** The user reports successful normal-build macOS validation outside the sandbox: the scripted and real-loopback suites pass, and all20 repeated loopback executions pass. [Completed manual validation](#completed-manual-macos-loopback-validation) records the exact evidence and distinguishes it from sandbox sanitizer runs that skipped real loopback. The [failure follow-up](#loopback-failure-follow-up) and initial checkpoint results remain historical records. No real PRO registration, PPSSPP interoperability, native authentication or game synchronization is established. Stage 4B.2 requires explicit authorization and identification of an owned local PRO server.

The initial offline baseline is committed at `9d7ec89` on `experimental/ppsspp-multiplayer`: clean tree, ten passing suites, **430,193 checks**. Historical Stage 4A results and research remain intact.

## Ownership and public interface

[control_socket.hpp](../mhnet/include/mhnet/control_socket.hpp) exposes `ControlSocket`, `ControlSocketOptions`, copied `ControlSocketView`/diagnostics and a non-reentrant `ControlSocketSyscalls` test seam. [control_socket.cpp](../mhnet/src/control_socket.cpp) implements the real POSIX seam. The separate `mhnet_control_socket` static target links the platform-neutral `mhnet` core; it is built on macOS and Linux. Only the installed macOS toolchain was used here; Linux is untested.

| Operation | Contract |
|---|---|
| `create(config, options, out, calls)` | Validates endpoint/profile/bounds before socket creation; owns Session and a private fail-closed `SimulatedTransportIo`; borrowed syscall seam must outlive owner |
| `start(now)` | Starts one new incarnation, opens/configures one descriptor, initiates connect; no automatic LOGIN or record replay |
| `step(token, now)` | Zero-timeout readiness observation plus bounded serialized actions; rejects old descriptor/incarnation associations and backward time |
| `login/scan/join/leave/cancel_control` | Existing Session operations; admission requires a connected owner; leave cannot replace a physically progressed, unsettled heartbeat receipt |
| `view/health/snapshot` | Copied owner, health and Session state; backend joining always remains distinct from game readiness |
| `poll_events(max, out)` | Pumps publication then drains even if pumping encountered pressure; source events remain retained; no callbacks |
| `diagnostics/session_diagnostics` | Separate copied, bounded owner/core diagnostics; owner ring holds64 entries, dropping oldest with a count; symbolic status and errno are separate |
| `shutdown()` | Allocation-free gating/disposal and one actual close attempt; safe to repeat; destruction uses this path |
| `reset()` | Requires a confirmed closed descriptor, pumps retained terminal events, then calls `Session::reset_control(true)`; starts no replacement connection |
| `monotonic_ms()` | `steady_clock` milliseconds; deterministic tests may supply monotonic timestamps directly |

No mutable Session reference, actual fd adoption or caller-supplied closure attestation escapes the owner. The real control fd is never a simulated PDP/PTP resource. The private data plane rejects create/bind/listen/connect/accept as `unsupported_profile`, and `synthetic_transport_io=true` is rejected at owner creation. There is no gameplay forwarding API.

## Endpoints, platform APIs and progression

Destination must be exactly numeric **127.0.0.1** with nonzero port. The Stage 4B.2 [explicit-source follow-up](STAGE4B_PRO_EXPERIMENT.md#explicit-loopback-source-binding-follow-up) permits optional source binding to exactly127.0.0.1 or127.0.0.2; source port0 requests an ephemeral port. The destination remains exactly127.0.0.1. No DNS, IPv6, wildcard bind, non-loopback address or fallback is accepted. The fixture binds127.0.0.1:0 and obtains its assigned port with `getsockname`. Port27312 remains only a configuration default. Configured registry identity IPv4 is not evidence of control-observed peer reachability; this control-only owner enables no data transport.

Installed macOS SDK `sys/socket.h` defines `SO_ERROR` as get-and-clear socket error and `SO_NOSIGPIPE` as suppressing SIGPIPE on EPIPE. The implementation uses AF_INET/SOCK_STREAM/IPPROTO_TCP, flag-preserving `fcntl` calls for O_NONBLOCK and FD_CLOEXEC, optional `bind`, `connect`, zero-timeout `poll`, `getsockopt(SO_ERROR)`, `getpeername`, `getsockname`, `send`, `recv` and `close`. macOS uses per-socket SO_NOSIGPIPE; the compiled Linux path instead uses MSG_NOSIGNAL. No global signal handler is installed. These API choices were checked against installed headers and compiled. Successful normal-build kernel loopback behavior is now manually VERIFIED outside the sandbox; real-loopback sanitizer execution remains unverified.

```mermaid
stateDiagram-v2
    [*] --> idle
    idle --> connecting: start / EINPROGRESS
    idle --> establishing: immediate connect success
    connecting --> establishing: readiness
    establishing --> connecting: peer still ENOTCONN
    establishing --> connected: SO_ERROR zero / exact peer / loopback source / Session accepted
    connecting --> closed: refusal / deadline / cancellation
    establishing --> closed: failure / deadline / cancellation
    connected --> closed: leave completed / cancel / EOF / terminal failure
    closed --> idle: actual close confirmed / explicit reset
    connected --> closure_uncertain: close error
    connecting --> closure_uncertain: close error
    establishing --> closure_uncertain: close error
```

Writable readiness alone never calls `transport_established`. Verification spans bounded actions: SO_ERROR must be zero, peer must match configured address/port, actual local address must match the explicitly requested127.0.0.1/127.0.0.2 source (or127.0.0.1 when omitted), with a nonzero port and any explicitly requested source port, then Session must accept establishment. Session allocation/event pressure can delay that final handoff. ECONNREFUSED maps to `refused`, not timeout; errno remains separately observable. EINTR consumes bounded work/retries later. EAGAIN/EWOULDBLOCK and zero writes mean no progress.

## Bounded scheduling and clocks

One serialized owner; no production thread, callback or indefinite wait. `work_per_step` is1..32, default8. A step performs at most one poll, one Session time advance (including bounded core pumping) and that many state-machine actions; each I/O action performs at most one send/recv/verification call. Socket setup performs a fixed finite sequence; flag configuration uses read/modify/write fcntl calls. There is no internal retry loop around close. Core loops retain their existing bounded capacities.

`view()` reports the current token, read/write interests, `needs_step`, retained receipt/input counts and cumulative accounting. Stage 4B.2 also exposes the last observed getsockname endpoint as `effective_source`, retained through close/reset and cleared on the next start; a reported endpoint alone does not attest successful verification. Call step after commands, while immediate work remains, when readiness arrives, and at scheduled clock/deadline wakeups. Drain events when capacity is reported; repeated calls without relieving pressure are not progress. Idle connected sockets have no POLLOUT interest. No new read is requested while staged input or a full central event queue blocks admission. The test runner may use finite poll waits and watchdogs, without sleeps.

The default pre-establishment timeout is5,000ms, measured independently from `start`; both connecting and establishing are covered. Deadline addition overflow at start is rejected and elapsed comparisons use subtraction. Session's existing login/write/scan/join timeouts and heartbeat policy remain unchanged, driven by the same monotonic time after establishment. Tests cover connect/login/write/scan/join deadlines and heartbeat scheduling. Native20/60 inactivity values are not used. Local LOGIN completion is not an ACK; responsiveness requires a valid response, and there is no PING pong or leave ACK.

## Write receipts and read acceptance

The owner prepares Session's current unsent suffix. `write_chunk` is1..1024 (default1024); smaller test values explicitly limit send size. Positive returned counts, never requested sizes, become a single retained `{original ProWriteToken, exact ProWriteResult}`. No next send occurs until Session accepts that receipt. A resource/capacity refusal retains it; accepted receipts are never retried because later publication blocks. Zero/EINTR/EAGAIN do not advance a prefix. Record and suffix ordering come from the existing ProControl implementation. Invalidation drops staged receipts and suffixes; replacement lifetimes require a new caller-requested LOGIN.

One fixed4,096-byte input buffer is retained; no extra read overwrites unaccepted input. Feeds respect configured byte limits (initial4096), parser record limit (initial64), and the existing at-most192-byte incomplete tail. The owner contains no second PRO parser.

| `receive_control` result | Owner action |
|---|---|
| `ok` | Advance exact accepted byte count once; later pump/publication pressure cannot cause refeeding |
| `resource_exhausted` | Retain the exact unaccepted feed and retry after pressure relief |
| `capacity_reached` | Retain unaccepted bytes; bounded subsequent steps halve the candidate feed down to one byte if necessary; drain central events as needed |
| Terminal protocol/semantic error | Invalidate/close, discard that lifetime; no boundary guessing or resynchronization |

A read does not imply a record. EOF is observable before LOGIN; at most one early input buffer is held until LOGIN completion, while the LOGIN write remains able to progress. Fragmented/coalesced responses and more than64 records are handled through the existing parser's transactional acceptance. EOF is staged separately, after all buffered bytes are accepted; incomplete parser input becomes `truncated`. Read failures retain errno; connected POLLERR is verified through SO_ERROR as a bounded action. Unknown opcodes terminate the lifetime. Input and receipt retries never transfer to a replacement connection.

## Necessary narrow core handoff

**Reproduced integration limitation:** `Session::control_failed/control_eof` call `before()`, so a full central queue or allocation failure can reject loss admission. The existing emergency `invalidate()` gates promptly but intentionally cancels an active Pro operation when pumping later; using it alone would replace a physical failure with cancellation and lose the original errno.

The new allocation-free `Session::defer_control_loss(connection, eof, error)` stores one loss, gates immediately and preserves first loss for that connection. An allocation-free ProControl `connection_status()` query rejects stale/terminal identities. Pump retries the original EOF/failure transaction before generic cancellation; pending reset cannot discard it. This neither owns nor attests socket closure and weakens no session gate. All existing signatures/ten suites remain intact; no parser, protocol encoding or status values changed.

New regressions fill all eight central slots while LOGIN is active, reproduce the rejected `control_failed(EPIPE)`, admit loss with allocation disabled, reject a different connection, preserve first errno, and eventually publish the original transport-failure outcome. Owner tests also inject allocation failure immediately after a failed send and EOF observation, verifying deferred original failure/truncation instead of cancellation.

## Closure and accounting

On terminal loss/cancel: stop admission, terminate/defer loss or invalidate Session, remove readiness, mark fd invalid, make **one** close call, discard staged input/receipts/suffixes. Successful close permits later explicit reset; reset pumps retained terminal events before attesting disposal. Joined leave first sends and accepts its one-byte DISCONNECT completion, then closes without waiting for an ACK. Join cancellation closes without a leave exchange. No automatic reconnect or replay exists.

Any close error, including EINTR, latches `closure_uncertain`: the numeric fd is never closed again, and reset is refused. This conservative policy does not claim the OS resource definitely remains open or definitely closed. It prevents closing an unrelated reused descriptor. There is no forced-recovery API in this checkpoint.

The scripted seam reuses numeric fd42 under independent incarnation tokens. Tests cover active destruction, repeated shutdown, cancellation, leave, EOF/error, reset/new LOGIN+SCAN, stale tokens, disposal of old input and receipts, and exactly one close call per admitted fake descriptor. Actual fixture listener/accepted sockets have separate RAII ownership and counters; the client tracks opened, close-call and confirmed-close counts separately. A skipped permission probe still verifies cleanup of its opened listener.

## Initial fixture and verification results

[loopback_control_fixture.hpp](../mhnet/tests/loopback_control_fixture.hpp) constructs expected records independently, without MHNet encoders/decoders. It bounds histories/output to16KiB, binds only127.0.0.1 on an OS-assigned ephemeral port, uses nonblocking accept/read/write, supports chunked/delayed reads/responses, clean EOF and requested SO_LINGER reset, and closes accepted/listener descriptors separately. The loopback suite has finite per-scenario watchdogs and a20s CTest limit; its successful path repeats three complete wire exchanges and includes clean/partial EOF, unknown opcode, reset-requested failure and refusal scenarios. At this initial sandbox checkpoint those scenarios were compiled but **not executed past listener binding**; the later successful external normal-build run is recorded below.

| Verification | Result / evidence boundary |
|---|---|
| Ten existing suites | **430,193 checks pass**, assertions unchanged |
| New syscall-seam suite | **18,383 checks pass**; **43** fake descriptors opened / one close call each / zero live or duplicate closes |
| Independent byte comparisons | Scripted observed writes equal LOGIN144, SCAN1, CONNECT9, PING1, DISCONNECT1; inputs independently author SCAN15/COMPLETE1/CONNECT139/BSSID7/DISCONNECT5 |
| Partial/error paths | Injected EINTR/EAGAIN/zero/positive short writes/EPIPE, setup/bind/connect failures, SO_ERROR refusal, peer mismatch/not-connected, event/allocation pressure and fd reuse; these are **not kernel observations** |
| Read pressure |4096-byte feed of273 duplicate SCAN rows plus COMPLETE (274 records), byte-at-a-time input, exact unaccepted allocation retry, ten accepted CHAT records published through an eight-event queue without duplication, partial EOF and unknown opcode |
| Completion pressure | Physical seam write followed by resource refusal or a full Session queue; original receipt retained, exact outgoing history has no repeated prefix; discard-on-invalidation verified |
| Normal CTest | **11 passed, one skipped** (12 registered); executed total **448,576 checks** |
| ASan + UBSan | **11 passed, one skipped**, same executed checks; zero findings and zero compiler warnings |
| Actual loopback kernel evidence | Listener socket creation succeeds; `bind(127.0.0.1:0)` fails with **EPERM**. Skip returns77 only for EPERM/EACCES at socket creation/bind; probe counters: **one opened, one closed, zero live** |
| Actual connected socket evidence at the initial sandbox checkpoint | **BLOCKED**: no established TCP connection, accepted descriptor, server-received byte, natural short write/EAGAIN, real EOF/refusal or reconnect was verified |

The earlier minimal loopback probe was also denied. No escalation, public substitute, external connectivity check or non-loopback networking occurred. Only127.0.0.1 was attempted; port0 was used for fixture binding. No actual PRO server, PPSSPP/native game, proprietary binary, production patch/GUI or dependency was touched. Generated builds remain ignored/untracked.

## Stage 4B.2 gate and explicit answers

1. **Can a real nonblocking connection be maintained?** VERIFIED for the bounded normal-build macOS loopback fixture through the user-reported successful run and20 repeated executions; broader deployments are untested.
2. **Are actual outbound PRO bytes independently verified?** VERIFIED by the successful normal-build loopback suite's exact independent fixture comparisons. This is a scripted fixture, not actual PRO server registration.
3. **Can temporary completion pressure avoid duplicate transmission?** VERIFIED deterministically, including selected allocation/event pressure and receipt invalidation. The external suite's success does not establish naturally occurring kernel short-write/EAGAIN coverage.
4. **Can close/reset/reconnect be safe?** The tested normal-build loopback lifecycle/cleanup suite passes externally; descriptor reuse, retained-input/receipt disposal and ambiguous-close refusal also retain deterministic coverage. Real-loopback ASan/UBSan execution remains unverified.
5. **Is Stage 4B.2 ready for an owned local PRO server?** **CONDITIONALLY READY**, subject to explicit authorization and identification of an owned local PRO server. Record its revision/build/configuration and explicit numeric endpoint before the authorized experiment. The owner still rejects non-127.0.0.1 destinations; any endpoint expansion requires separate scope. No server is identified or contacted by this documentation update.

Stage 4B.1 is complete. No real registration or runtime interoperability is claimed. Real PDP/PTP, native ABI/hooks, GameKit/Lobi/GUI, unsupported title schemas and gameplay remain deferred; no Stage 4B.2 work has begun.

## Loopback failure follow-up

**Historical user-reported failure:** outside the Codex sandbox, macOS permits127.0.0.1 binding and the project builds. The original scripted suite passes18,383 checks with43 descriptors/close calls and zero live/duplicate closes. The real suite fails after2.30s at the original `control_socket_tests.cpp:365` exact history comparison. These reports do not establish complete loopback validation; the original run did not print actual bytes.

At that checkpoint `fixture.history` is the concatenation of actual bytes received by the fixture's accepted socket. It is independent of what the owner queued, physically sent or reported to Session. `expected` is independently authored LOGIN144 + SCAN1 + CONNECT9 + PING1 = **155 bytes**; server responses are not part of either client-outbound history.

**Established fixture timing bug:** the original driver uses real monotonic timestamps through LOGIN/scan/join, then freezes every heartbeat step at `connection_start + 2000`. `ProControl::report_write()` sets `last_ping = now` only after accepting the final LOGIN receipt; `advance_time()` queues PING only when `now - last_ping >= heartbeat_ms`. A positive LOGIN delay therefore makes the frozen target too early. Repeating1,000 steps at that same timestamp cannot make PING due. This static contract and the new deterministic regression establish a test scheduling defect, not an owner write/accounting defect.

The regression reproduces the complete154-byte pre-heartbeat history using connection time1000ms and LOGIN completion1125ms. At the old3000ms target only1875ms has elapsed: **expected155, actual154, first differing offset154 (actual ended)**, zero pending outbound bytes, no retained receipt and no close. The correct first deadline is3125ms. Advancing a full interval from the current protocol clock yields exactly one PING,155 matching bytes and no retransmission. These are injected timestamps and scripted observations, not measured macOS timings. This is a supported explanation for the reported failure; without the failed real run's byte dump it is not confirmed as its sole cause.

**Fixture-only correction:** the exact-wire scenario now keeps one explicitly injected protocol clock while using an independent real3s watchdog/finite readiness waits. It advances that clock by the configured heartbeat interval from current Session time, then uses the same time for PING receipt acceptance and leave. No expected bytes, heartbeat interval, production owner/core code or sleeps changed. All exact history assertions remain. Wait predicates stop on sufficient observed bytes and the following unchanged equality check rejects extras as well as mismatches.

A second contract issue was identified statically: a confirmed local close is not remote `recv` completion. Leave verification now continues bounded fixture draining after owner closure until the expected byte count is available, then compares the entire exact history. This removes a separate possible drain race; it is not claimed as the cause of the original PING failure. PING observation also waits for retained receipt settlement before leave.

Failure-only diagnostics now print expected/actual counts and full hexadecimal histories, first differing offset (including a missing/extra suffix), owner phase/incarnation/readiness/errors/sent counts/closure and receipt/input state, Session queued bytes/records/pending operation, fixture descriptors/response queue/last read-write results/EOF/accounting, wall and protocol clocks, observed LOGIN completion and first heartbeat deadline, plus bounded owner/Session diagnostic histories. The diagnostic renderer is regression-checked in memory; successful tests emit no failure dump.

**Pre-manual-rerun follow-up validation:** ten original suites remain unchanged at430,193 checks; the scripted suite now passes **19,765 checks**, including the delayed-LOGIN regression and diagnostics checks (**449,958 executed checks total**). Scripted ownership accounts for **44 opened /44 close calls /zero live or duplicate closes**. Normal and ASan+UBSan runs pass11 suites with zero compiler warnings/findings; the real-loopback entry is still explicitly skipped here at EPERM bind, with one listener opened/closed and zero live. At that checkpoint corrected real-kernel success was not yet observed. The later external normal-build results below supersede that validation status; all earlier results remain historical evidence.

This follow-up changes only [control_socket_tests.cpp](../mhnet/tests/control_socket_tests.cpp), [loopback_control_fixture.hpp](../mhnet/tests/loopback_control_fixture.hpp) and this document. No non-loopback networking, Stage 4B.2 implementation, dependency installation, commit or push occurred.

The manual rerun used the normal-build control tests outside the Codex sandbox; commands from the repository root:

```sh
cmake --build multiplayer/local/build/mhnet
ctest --test-dir multiplayer/local/build/mhnet -R control_socket -V
```

The required actual normal-build PASS (not SKIP) and repeat validation have now been reported, as recorded below. Failure diagnostics remain available for future regressions. Real-loopback sanitizer validation was not reported and remains a limitation; it must not be inferred from normal-build success.


## Completed manual macOS loopback validation

**VERIFIED — manually observed outside the Codex sandbox, as reported by the user. Stage 4B.1 is complete.** These are existing external observations; no tests or networking were executed during this documentation-only update.

| Evidence source | Observed result | Boundary |
|---|---|---|
| Manual macOS normal build — `mhnet.control_socket` | **19,765 checks passed**; scripted descriptors **44 opened,44 closed, zero live or duplicate closes** | Deterministic syscall-seam verification |
| Manual macOS normal build — `mhnet.control_socket_loopback` | **947 checks passed**; real fixture descriptors **15 opened,15 closed**; initial execution **0.05s** | Actual127.0.0.1 TCP fixture verification; reported initial duration only |
| Manual normal-build repetition — `--repeat until-fail:20` | **All20 loopback executions passed** | No per-repeat assertion counts or timing measurements were supplied |
| Prior sandbox ASan+UBSan run | **11 suites /449,958 checks passed**, zero compiler warnings/findings; real-loopback entry **skipped** at EPERM bind | Original ten suites430,193 + scripted suite19,765; not real-loopback sanitizer coverage |

Both manually run control suites passed. No non-loopback networking occurred. The 20 successful repetitions are not a broader performance or compatibility claim, and the 947 checks belong to the reported initial loopback run; readiness-loop assertion counts can vary with scheduling.

The original macOS failure was **consistent with the independently reproduced fixture timing defect**, but its historical exact byte discrepancy was not captured. The synthetic155-versus154-byte reproduction above must not be presented as an observed byte dump from that failed macOS run. The fixture-only timing/drain corrections and diagnostic regression coverage remain intact.

**Stage 4B.2 is CONDITIONALLY READY**, requiring explicit authorization and identification of an owned local PRO server. Normal-build loopback validation is complete; sandbox sanitizer skips remain separately documented. No actual PRO registration, PPSSPP/native multiplayer compatibility, real PDP/PTP, non-loopback connectivity or live-server availability is verified. This update changes documentation only, with no implementation, networking, Stage 4B.2 work, commit or push.
