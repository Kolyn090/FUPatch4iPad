# Stage 4C.3C.1A — UDP lifetime synchronization

**Final offline acceptance (December 2, 2026):** Stage 4C.3C is accepted offline after
independent review with zero Critical, High, Medium or Low findings. Operator-executed normal,
ASan/UBSan and TSan UDP loopback fixtures all passed after configuring the temporary loopback
alias. Earlier pending-review and environmental-blocker statements below are historical.
**Physical receive-only acceptance remains pending.** No bidirectional UDP activation is implied.


**Status:** Stage 4C.3C.1A synchronization independently accepted; M1 fully resolved; no remaining 1A blockers. Full Stage 4C.3C acceptance remains pending.
Base: recovery checkpoint `21f74f1e72963a392435fb18754756168c449027`; accepted baseline: `c5baa5f`.
This implements the approved bounded barrier/frozen-context design. No physical experiment,
IPA, application UUID change, codec relaxation, wire change or outbound UDP activation occurred.
The [original receive-only record](STAGE4C3C_RECEIVE_ONLY.md) preserves the recovery checkpoint,
historical test results and six independent findings. Stage 4C.3C.1B accounting review and the
final complete acceptance matrix remain pending. **Current follow-up:** [Stage 1B accounting and
diagnostic corrections](STAGE4C3C1B_RECEIVE_ACCOUNTING.md) are implemented, pending independent
1C acceptance. The deferred-work notices and verification limitations below preserve the 1A
checkpoint; the linked record supplies current results and the remaining UDP-loopback limitation.

## Lifetime and packet guarantee

**IMPLEMENTED:** Adapter state owns the native UDP reference count, checked 64-bit boundary
epoch, receive revision and readiness. Only 0→1 and 1→0 advance the boundary epoch. Nested
opens/closes preserve the lifetime and readiness. Final close revokes readiness and flushes
inbound entries in the same Adapter→queue transaction. A close at zero remains zero.

`ReceiveToken` contains native generation/epoch/revision. `ReceiveContext` freezes that token
and the original admitted peer tickets. Core membership generation is separate and checked
before admission. Backend roster changes revoke readiness and flush; identical roster
publication does not. Cancellation, failure, generation replacement and permanent disablement
also revoke eligibility. Native references retain their established semantics across sessions;
a new generation still needs new owner acknowledgement. New lifetime counters refuse wrap.

The owner captures context **before ordinary pumping**. It never resolves an old received MAC
against a newly published roster. Both admission and delivery check generation, epoch,
revision, readiness and original incarnation. Inbound entries carry the token through pop/copy.

Before acknowledging a replacement context the owner pauses ordinary receive pumping, discards
Session/PDP staging, then discards raw socket datagrams until each bound endpoint has a
qualifying EAGAIN/EWOULDBLOCK observation after the current activation request. The existing
`Session::pdp_receive(..., allow_empty_backend=true)` path disposes staging; the fixed transport
ceiling is 32 staged records. No generic PDP metadata or Session API extension was needed.
The bridge helper never translates, admits or transmits discarded packets.

A changed request resets per-context purge/empty observations but **not** the active attempt's
work allowance or deadline. Conditional acknowledgement rejects obsolete proofs. Staging is
never used under the candidate context until purged and acknowledged. The single owner is the
exclusive live upstream producer; introducing another producer would require redesign.

**Guarantee:** locally buffered/in-flight old-context traffic cannot become eligible through a
close/reopen or authorization transition. Previously delivered game-owned buffers cannot be
recalled. An arbitrarily delayed network datagram arriving after the barrier is not identifiable
as old by the unchanged wire protocol; no wire-level lifetime guarantee is claimed.

## Bounded activation and fairness

Approved provisional limits, not measured protocol requirements:

- Eight socket calls **per endpoint per owner step** (ports 10000 and 20001).
- 256 total socket calls per activation attempt; every syscall consumes allowance.
- 1,000 ms monotonic deadline, checked before progress and again before acknowledgement.

Zero-length, malformed, oversized, truncated and stranger packets are consumed/discarded, not
empty observations. EINTR consumes budget without proving emptiness. Hard errors fail closed.
Exhaustion never activates optimistically, including an empty observation on the last allowed
call. A deadline is observed at bounded step boundaries, not a hard real-time OS guarantee.

Control processing, bounded membership-event publication, cancellation and leave processing
precede barrier work. Activation waits while control publication is backlogged. Request churn,
including temporarily closed references during an active attempt, cannot renew its limits.
Failure settles the session; it does not retry indefinitely. Native hooks never wait for the
owner to drain or acknowledge. Pending receive returns zero without touching caller buffers.

## State transitions and resources

| Event | Eligibility | Physical ownership |
|---|---|---|
| Initial/native closed | Not ready | Session may own bound sockets after join |
| First open | New epoch, pending barrier | Existing sockets retained |
| Nested open/close above zero | Same epoch/readiness | Unchanged |
| Final close | Epoch advances, readiness revoked, queue flushed | Sockets remain bound |
| Immediate/multiple reopen before owner progress | Latest token pending; old proof rejected | Old staging/kernel queue must pass barrier |
| Roster or native generation change | Revision/generation fence; fresh acknowledgement | Existing session policy retained |
| Cancel/background game wrapper | Immediate eligibility revocation | Existing 500 ms graceful departure, UDP close before PRO DISCONNECT |
| Server loss/forced shutdown | No delivery/activation | Existing forced settlement |
| Permanent shutdown | Irreversible disablement | Stop/join outside lifecycle lock |
| Ambiguous UDP close | No further activation/session | Sticky owner blocked; no close retry |

Both sockets still bind before native joined success. Receive readiness is deliberately separate
from matchmaking success, so an open issued before or after matchmaking follows the same gate.
Same-generation retiring-MAC re-admission still ends the Session fail-closed. Gameplay 20001
remains dropped; receive-only `transmit=false` enforcement remains in front of submission.
Disabled/dry-run paths, diagnostic startup gating, Stage 4B normal pumping and production
patching remain unchanged.

The barrier can discard useful new announcements while establishing safety and can fail under
sustained traffic. Physical handshake/liveness acceptance is not implied.

## Lock order and bounded hooks

- Initialization: Adapter init → Runtime lifecycle → Adapter state → one queue leaf.
- Receive admission/delivery/flush: Adapter state → inbound queue; no reverse acquisition.
- Queue methods contain no Adapter calls, callbacks, sockets or Objective-C operations.
- Outbound queue remains a separate leaf; never nest inbound/outbound queues.
- Owner coordination: join mutex → coordination mutex; owner `step()` runs without either.
- Diagnostic monitor obtains snapshots; no Adapter/queue path calls back into monitoring.
- Wakes, logging, socket work and worker joins occur after releasing Adapter/queue locks;
  worker join remains outside Runtime lifecycle synchronization.

Adapter private `*_locked` helpers avoid recursive locking. Native receive retains Adapter
state through a bounded queue pop and caller copy (maximum 8,192 bytes per payload); a final
close either follows that delivery or prevents it. Stale scanning is bounded by queue capacity.
No new blocking owner wait or game-thread socket operation was introduced.

## Accounting boundary for Stage 4C.3C.1B

Owner counters distinguish `barrier_socket_calls`, `barrier_socket_discarded` and
`barrier_staged_discarded`, plus attempts, activations, restarts and failures. These are
separate from translated `lobby_rx_bridge` outcomes: the existing identity remains
`bridge = enqueued + no_peer + udp_closed + queue_full + rejected`.

Every successful raw barrier read counts one socket discard, including zero-length/malformed
records. EAGAIN/EINTR/error calls consume work but are not datagram discards. A dequeued PDP
record counts one staged discard. Context restarts preserve cumulative counts. No raw packet
bytes or peer identity are added to diagnostics.

`close_udp_transaction()` returns its exact flushed count under Adapter→queue synchronization;
the hook no longer estimates depth deltas. Owner flush operations also use exact return values.
Queue `flushed` remains the all-source authoritative queue disposition count; Adapter
`receive_flushed()` covers Adapter lifecycle, authorization and close flushes. Hook
`closed_flushed` is the final-close subset; owner `lobby_in_flushed` is its explicit-flush subset.
These overlapping views must not be summed as independent terminal dispositions.

`lobby.barrier` logs bounded values including discard counters, readiness and cumulative
Adapter flushes. Owner snapshots publish the exact receive token so a cached ready bit cannot
be mistaken for a newer lifetime's acknowledgement.

**Still pending:** `NativeReceiveStats::snapshot()` remains independent relaxed atomic loads;
no coherent multi-counter statistics acceptance is claimed. Final disposition/snapshot and
closed-receive accounting acceptance belongs to Stage 4C.3C.1B. The bounded Adapter wrapper
returns immediately while its configured channel is closed/unready; final close has already
flushed that channel. Legacy standalone queue fixtures are not a native production bypass.

## Deterministic coverage

Existing scripted syscall seams drive actual BackendOwner→PdpBridge→Session/PDP→codec→Adapter
admission. Tests cover socket-queued closed traffic; a pre-close read admitted after reopening;
actual leftover PDP staging; stale final-EAGAIN acknowledgement; multiple transitions; nested
references; work/deadline exhaustion including post-syscall deadline expiry; EINTR, hard receive
errors and uncertain cleanup; heartbeat/cancellation/shutdown fairness; roster retirement and
same-generation re-admission refusal; server loss and fresh session generations; zero sends.

Portable queue tests additionally check original-incarnation/token rejection at delivery and
both ordered close/receive schedules plus competing threads. Native Objective-C++ tests use
the real hooks and owner with scripted UDP, exact caller buffers, nested references and
competing receive/close calls. They wait for the **current published token**, not an old cached
ready bit. Existing exact byte, alias, port and truncation assertions remain.

## Original 1A verification

**VERIFIED on December 2, 2026:**

| Configuration | Focused CTest result | Checks |
|---|---|---:|
| Normal | 8/8 pass | 27,879 |
| ASan + UBSan | 8/8 pass; no sanitizer findings | 27,879 |
| TSan | 8/8 pass; no sanitizer findings | 27,879 |

Focused suites: `pdp_transport` (758), `session` (2,978), `native_adapter` (1,629),
`native_lobby` (210), `pdp_bridge` (593), `control_socket` (20,171),
`control_socket_lan` (359), `native_owner` (1,181). Scripted TCP accounting: 55 opened,
55 close calls, zero live and zero duplicate closes in each configuration.

Native Objective-C++ host tests pass under **ASan/UBSan and TSan**, each with **1,103 native
integration checks + 51 local-network controller checks**. The pre-existing real-loopback
Network.framework portion is explicitly skipped only when loopback bind is denied with
EPERM/EACCES (observed EPERM here); its original assertions remain when binding is permitted.
Scripted integration tests still execute. These results do not claim real loopback success.

The native fixture now waits for an exact current published receive token, avoiding stale
cached readiness after reopen. Its closed-packet assertion accounts for exactly one discard
across barrier socket, staged or already-in-flight old-context rejection paths; it still
requires zero delivery. No expected protocol bytes or ABI assertions were relaxed.

The iOS arm64 dylib compiles with the existing `-Werror` build script; `file` confirms an arm64
Mach-O dylib. Output remains ignored at `multiplayer/local/stage4c3c1a/libmhnet_native.dylib`.
No compiler warnings or sanitizer findings occurred in the final focused builds/runs.
Builds and test runners used bounded process-group-aware supervision, terminating descendants
on timeout/runner exit; no final runner timed out. No dependency or testing framework was added.

The full acceptance matrix is intentionally reserved for Stage 4C.3C.1B. Documentation local
links/anchors and `git diff --check` pass. No live PRO/UDP or device result is established.
There is no architectural deviation from the approved design; the loopback permission skip
and exact-token fixture synchronization are verification support changes.

## Source map

- [Adapter declaration](../mhnet/include/mhnet/native_adapter.hpp) and
  [implementation](../mhnet/src/native_adapter.cpp): lifetime authority and receive transactions.
- [Queue declaration](../mhnet/include/mhnet/native_lobby.hpp) and
  [implementation](../mhnet/src/native_lobby.cpp): token-bearing entries and leaf operations.
- [Owner declaration](../mhnet/include/mhnet/native_owner.hpp) and
  [implementation](../mhnet/src/native_owner.cpp): context/barrier orchestration and accounting.
- [Bridge declaration](../mhnet/include/mhnet/pdp_socket.hpp) and
  [implementation](../mhnet/src/pdp_socket.cpp): bounded upstream discard helper.
- [Native hooks](../native/mhnet/mhnet_native.mm): exact close result, Adapter receive and diagnostics.
- [Queue/context tests](../mhnet/tests/native_lobby_tests.cpp),
  [owner pipeline tests](../mhnet/tests/native_owner_tests.cpp), and
  [native-hook tests](../native/mhnet/test/native_host_test.mm): deterministic and concurrency coverage.


## Post-activation transport failure (M1)

**Historical first correction:** the post-pump fix below was insufficient for concurrent
delivery during pump. The current follow-up is [M1 failure ordering correction](#m1-failure-ordering-correction).

Independent synchronization review reported **0 Critical, 0 High, 1 Medium (M1), 1 Low (L1)**.
The architecture was accepted in principle; M1 blocked 1A acceptance. The reviewer reproduced
post-activation EIO closing UDP endpoints while readiness, native matching and TCP remained
live, an already queued packet still delivering, and four further steps manufacturing 32
rejected outcomes without datagrams. This inherited failure path was not caught by the initial
1A verification above; those historical results are retained, not promoted to acceptance.

**First attempted correction:** `BackendOwner::pump_receive` handled the bridge pump result
before requesting any translated records. The current bridge contract returns `ok` for healthy
pumps (including raw EAGAIN/EWOULDBLOCK/EINTR) and `invalid_state` when endpoint/membership
health becomes terminal. Nonterminal pending/would-block/pressure results on an open bridge
are deferred, not treated as hard failures. Terminal failure immediately invokes
`fail_receive_transport`: synchronized Adapter readiness revocation and exact queue flush,
then the existing forced UDP-before-control cleanup and session settlement. No later ordinary
receive iteration runs for that failed session.

The endpoint that encounters EIO can close inside `PdpBridge::pump`; readiness is revoked as
soon as that failure is returned to the owner, before remaining forced cleanup. Native matching
is then ended through existing result semantics, including the established one-shot `update`
−10000 result. No new game-facing status convention is introduced. Ambiguous UDP closure
still emits `lost`, retains its retirement obligation and permanently blocks reconnect; it is
never reported as confirmed retirement or retried.

`PdpBridge::receive_lobby_result` exposes the existing Session `{status, consumed}` boundary.
The legacy Stage 4B `receive_lobby` status-only entry point delegates to it with unchanged
behavior. Only consumed results increment `lobby_rx_bridge` and its disposition categories.
Unconsumed empty/pressure calls defer; terminal unconsumed API failures settle rather than
becoming phantom datagrams. Consumed codec/allocation failures still count as real rejected
records. The existing datagram identity is unchanged. This is not the deferred transactional
statistics correction.

### M1 deterministic regressions

- Actual owner/Session/PDP/codec admission, followed by EIO separately on 10000 and 20001;
  both confirmed and uncertain UDP cleanup, with one previously admitted native packet.
- Readiness revoked and the queue flushed before remaining cleanup; stale native receive
  returns zero with unchanged caller outputs. Native matching ends and −10000 occurs once.
- Both UDP close calls precede TCP close; each UDP descriptor and the control resource retire
  exactly once. An uncertain outcome remains blocked and cannot create another connection.
- Four further owner steps perform no additional reads, closes, terminal results or phantom
  datagram accounting. Receive-only sends remain zero.
- EAGAIN/EWOULDBLOCK/EINTR ordinary polls preserve readiness, native matching, TCP and the
  queued packet, with no rejected datagram increments.
- Asymmetric draining explicitly observes one call on the already-empty descriptor and eight
  per step on the busy descriptor; the unused allowance is not transferred.
- Token invalidation between the two endpoint empty observations rejects the old proof;
  a newly queued packet is discarded by the fresh barrier before activation.
- Qualifying EAGAIN on calls 248 and **exactly 256** proves both endpoints empty but still
  fails closed on exhausted work; 254 raw discards, zero activations.
- Real Session/PDP staging is filled to its 32-record transport ceiling, then all 32 records
  are purged by the bridge barrier with exactly two subsequent empty socket observations.
- Bridge result tests distinguish consumed unsupported records from empty/closed API calls,
  preserving output bytes and rejection counts. Native-host tests exercise both error ports
  and both cleanup outcomes through the actual Objective-C++ hooks and threaded owner.

### First M1 correction verification

**VERIFIED on December 2, 2026:** focused `mhnet.native_owner` (1,349 checks) and
`mhnet.pdp_bridge` (689 checks) pass **2/2, 2,038 checks** in each normal, ASan/UBSan and TSan
configuration. This includes all pre-existing tests in those suites. Native-host ASan/UBSan
and TSan each pass **1,187 native integration checks plus 51 controller checks**. Real
Network.framework loopback remains explicitly skipped at EPERM bind; no real-loopback success
is claimed. The iOS arm64 dylib recompiles with `-Werror` to the same ignored local output.
No compiler warnings or sanitizer findings occurred in final builds/runs.

All runners used bounded process-group-aware supervision; no final runner timed out. The
original 1A matrix above remains historical; unaffected full suites were not repeated.
Documentation links/anchors and `git diff --check` pass. No physical or live PRO/UDP experiment,
IPA, production patcher or GUI change, synchronization redesign, codec/wire change, commit or
push is part of this correction.

Incremental source changes: [owner](../mhnet/src/native_owner.cpp) and its
[declaration](../mhnet/include/mhnet/native_owner.hpp), [bridge](../mhnet/src/pdp_socket.cpp)
and its [declaration](../mhnet/include/mhnet/pdp_socket.hpp). Regressions extend the
[owner tests](../mhnet/tests/native_owner_tests.cpp),
[bridge tests](../mhnet/tests/pdp_bridge_tests.cpp) and
[native-host tests](../native/mhnet/test/native_host_test.mm). Adapter/queue synchronization,
statistics snapshots, closed-receive cardinality and diagnostic change signatures were not
modified by this M1 correction.

## M1 failure ordering correction

**Current implementation, awaiting focused independent re-review.** The first M1 correction
fixed end-of-step settlement and phantom counts but not the interval inside legacy pump:
a separate native receive started after confirmed lobby closure could still copy 34 bytes
with readiness, matching and TCP live. No acceptance is inferred from the earlier passing
matrices. That concurrent reproduction is now covered durably at the failed endpoint itself.

### Mechanism and precise linearization point

The native owner uses the explicit `PdpBridge::pump_receive_only()` entry point. It is restricted
to `transmit=false`. A terminal recv error is **detected and latched**, with its original
TransportHandle and errno, and returned immediately. Neither `Session::pdp_failed`, endpoint
invalidation nor physical cleanup runs at detection. The other endpoint is not read after the
fault. The fixed-size latch prevents further pumping/record consumption until cleanup.

The owner then uses the existing `fail_receive_transport` handoff:

| Order | Operation | Delivery / resources |
|---|---|---|
| 1 | Nonblocking recv detects terminal error; bridge latches handle/errno and returns | No failed-endpoint cleanup or PDP invalidation yet |
| 2 | Adapter `flush_receive()` acquires state, clears readiness and flushes inbound under queue leaf lock | **Failure linearization point**, serialized with admission and the complete native caller copy |
| 3 | State/queue locks are released; owner clears receive-context/barrier presence | No new admission, acknowledgement or delivery for this failed session |
| 4 | Existing forced path calls bridge close, which applies the saved `Session::pdp_failed` once, then releases remaining owners | Failed endpoint cleanup starts only after revocation; original errno is preserved |
| 5 | UDP close attestation precedes control shutdown and terminal Adapter result | Existing one-shot native failure and confirmed/uncertain retirement semantics |

A delivery holding Adapter state before invalidation may finish; the revocation transaction
waits for it without cancelling its copy. A native receive beginning after the transaction
cannot copy, including while failed-endpoint cleanup is paused. Detection and the authoritative
failure linearization are distinct: there is no claim that a kernel error instantaneously
cancels a copy already linearized before the Adapter transaction. Unlike the first correction,
no endpoint cleanup or Session/PDP invalidation precedes that transaction.

Separating detection from cleanup was selected over synchronous failure callbacks. No new
production callback, bridge→owner re-entry or inverse lock acquisition is introduced. No
Adapter/queue lock spans recv, close, Session cleanup or thread waits; socket ownership stays
on the owner thread. Cleanup consumes the fault latch once; ambiguous close remains sticky,
never retried or misreported as confirmed retirement.

Legacy Stage 4B `pump()` retains eager error cleanup and the original endpoint processing
behavior, including with `transmit=false`. The native entry point is explicit; it is not a
silent global transport behavior change. Healthy EAGAIN/EWOULDBLOCK/EINTR remain nonterminal.
The consumed-result interface and datagram accounting from the first correction are unchanged.

### Durable concurrent regression

`receive_post_activation_transport_failure` still covers 10000/20001 × confirmed/uncertain
cleanup, with all earlier assertions retained. Its cleanup observer now checks **every**
descriptor, including the failed descriptor. At that failed endpoint boundary it starts a
separate receiver thread and waits with a bounded test-only condition variable. The receiver
executes the actual native receive core and must return zero with all buffer/alias/port
sentinels unchanged. Readiness must already be revoked and the queue empty. Exactly one queued
entry is invalidated; no later admission, phantom outcome, extra close or terminal result is
allowed. The faulting ordinary pump makes exactly one socket call for a lobby fault and two
for a gameplay fault (healthy lobby empty, then failed gameplay); no post-fault reads occur.

Native Objective-C++ host regressions synchronize at the same failed endpoint, execute the
actual `receiveUDP` hook from a separate thread, and cover both ports and both close outcomes.
The scripted close observer runs outside its fixture mutex as well as outside Adapter/queue
locks. No failed descriptor is skipped. Bounded test-only waits do not add production waits.

Bridge tests additionally prove a detected error leaves both UDP resources live and no closes
until explicit cleanup, preserves the pending failure without more reads, applies cleanup
exactly once, preserves uncertain-close behavior, and leaves legacy eager cleanup unchanged.
The four earlier barrier coverage additions and original ABI/protocol assertions remain.

### Failure-ordering verification

**VERIFIED on December 2, 2026:**

| Configuration | Affected owner + bridge suites | Checks |
|---|---|---:|
| Normal | 2/2 pass | 2,191 |
| ASan/UBSan | 2/2 pass, no findings | 2,191 |
| TSan | 2/2 pass, no findings | 2,191 |

`native_owner` passes 1,385 checks and `pdp_bridge` passes 806 checks in each run. All prior
assertions and the four barrier additions remain. Native-host ASan/UBSan and TSan each pass
**1,219 native integration checks + 51 controller checks**, including separate-thread native
hook delivery at the failed endpoint's cleanup boundary. Real loopback remains explicitly
skipped at EPERM bind; no real-loopback success is claimed.

The iOS arm64 dylib recompiles with `-Werror`, with no compiler warnings. The output remains
ignored at `multiplayer/local/stage4c3c1a/libmhnet_native.dylib`. All runners/builds were bounded
with process-group-aware supervision; no final runner timed out and no sanitizer finding
occurred. Documentation links/anchors and `git diff --check` pass. Unaffected full suites and
the final Stage 4C.3C acceptance matrix were not repeated.

Incremental production changes are confined to the bridge declaration/implementation and the
owner's native pump selection. Existing Adapter/queue synchronization, native ABI, diagnostic
change signature, consumed-result accounting and production patcher code remain unchanged.
Regression updates are confined to the owner, bridge and native-host fixtures/tests; no new
dependency or framework was added. Earlier counts above are historical. Stage 4C.3C.1B,
physical validation and independent acceptance remain pending. No commit, push or IPA creation
is part of this follow-up.

## Deferred L1 and Stage 4C.3C.1B

**L1 — barrier diagnostic change signature remains unmodified.** The `lobby.barrier` signature
currently covers calls/attempts/activations/failures, but not every emitted value, including
readiness, cumulative lifetime flushes, restarts and staged discards. A change confined to
uncovered fields can therefore suppress a needed diagnostic update; post-activation M1
settlement must not be mislabeled as a barrier failure simply to force a log update.

Required 1B regression: hold the four current signature terms unchanged while independently
changing uncovered emitted state (in particular ready→not-ready and final-close lifetime
flushes). Require one bounded, current diagnostic record for each relevant state change and
no duplicate record for an unchanged snapshot. Include a post-activation failure/flush case
and staged-discard-only progress where reachable. Implement the signature correction only in
1B together with its diagnostic regression; do not infer correctness from existing logs.

Transactional statistics snapshots and closed-receive cardinality also remain deferred to 1B.
No full 1A/Stage 4C.3C acceptance or runtime interoperability follows from this correction.


## Final independent acceptance

The user reports that the final focused independent re-review accepted Stage 4C.3C.1A and
confirmed M1 fully resolved. These independently reported checks are separate from the
implementation-agent regression counts preserved above:

| Independent review coverage | Checks |
|---|---:|
| Owner failure ordering and fresh-session recovery | 198 |
| Bridge handoff, consumption and saved-fault checks | 249 |
| Native-host concurrent failure regressions | 119 |

There are **no remaining 1A blockers**. Acceptance covers the upstream UDP epoch gap,
nested-open lifetime semantics, Adapter→queue lock hierarchy and exact flush accounting,
plus terminal failure ordering and settlement. The failure linearization point is the
synchronized Adapter readiness-revocation and inbound-flush transaction, before failed-endpoint
invalidation or physical cleanup. Earlier deliveries may complete; subsequent delivery is
excluded throughout cleanup. The saved fault is applied once after revocation.

Transactional statistics snapshots, closed-receive cardinality and L1 diagnostic freshness
remain deferred to Stage 4C.3C.1B. Real-loopback EPERM remains an outstanding offline
verification limitation. Full Stage 4C.3C acceptance and physical receive-only validation remain
pending. Earlier awaiting-review statements and results describe historical checkpoints and
are superseded by this acceptance record. No regression suites were rerun for this documentation
and local-commit step.
