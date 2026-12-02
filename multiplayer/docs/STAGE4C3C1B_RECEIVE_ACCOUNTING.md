# Stage 4C.3C.1B — Receive accounting and diagnostic corrections

**Final offline acceptance (December 2, 2026):** Stage 4C.3C is accepted offline after
independent review with zero Critical, High, Medium or Low findings. Operator-executed normal,
ASan/UBSan and TSan UDP loopback fixtures all passed after configuring the temporary loopback
alias. Earlier pending-review and environmental-blocker statements below are historical.
**Physical receive-only acceptance remains pending.** No bidirectional UDP activation is implied.


**Status (December 2, 2026): IMPLEMENTED, pending independent Stage 4C.3C.1C acceptance review.**
Independent 1C review passed the receive pipeline, accounting, synchronization, locking, ABI
and transport lifecycle requirements (Critical/High/Medium: 0; Low: 1). The remaining low
diagnostic freshness correction is recorded below and awaits focused re-review.
Base: accepted synchronization commit `9e6169c3dc8479025646112c817c03519dc4b730`.
The [1A record](STAGE4C3C1A_UDP_LIFETIME_SYNC.md#final-independent-acceptance) preserves independent
acceptance and the [original receive-only record](STAGE4C3C_RECEIVE_ONLY.md) preserves the
recovery checkpoint and historical findings. Full receive-only acceptance and physical
PSP→native reception remain pending. No commit, IPA or physical experiment accompanies 1B.

## Transaction boundaries

`Adapter::receive_ledger(stats)` returns one coherent native-domain snapshot containing the
current generation/epoch/receive revision, UDP reference count, readiness, matching state,
admission dispositions, delivery counters, inbound queue counters/occupancy and authoritative
cumulative lifetime flushes. Adapter state remains locked while counters and queue statistics
are copied. All production receive-only inbound mutations already use this Adapter boundary.

`NativeReceiveStats` now owns a mutex-protected counter block. Delivery holds Adapter state,
then this counter mutex through validation, bounded queue pops and caller copy; related
`truncated`/`delivered` changes cannot appear separately. `snapshot()` alone is only a coherent
**counter-block** snapshot: it does not provide token or queue coherence. Production monitoring
and the native-host accessor use `receive_ledger`, rather than assembling independent reads.

Ledger counters are cumulative for the Runtime/Adapter/queue lifetime, **not reset on each
epoch**. The token describes eligibility at capture, not the epoch that produced every historical
counter. Reconciliation requires the runtime's single delivery-stat object and configured
inbound queue, with all mutations routed through Adapter. Standalone tests that directly
push/pop queues are component fixtures, not examples of a production ledger transaction.

`OwnerView::receive_accounting` is a separate, owner-thread snapshot of the physical, bridge
and Session/PDP domains at a completed owner step. It includes native session generation,
per-session raw/staged barrier discards and consumed lobby outcomes. Socket/bridge/PDP objects
are exclusive to that owner. Before retirement their final counters are retained; a fresh
resource-start attempt resets the bases and generation even if `start()` fails synchronously.
An early refusal before resource-start preparation leaves the last resource attempt's snapshot
intact. Owner cumulative operational counters remain separate from these per-session totals.
`OwnerThread` publishes an immutable OwnerView under its existing coordination mutex.

An independently fetched OwnerView, OwnerStats and native ledger do **not** form a global
transaction. No new global lock, cross-thread snapshot handshake or wire identity is added.

## Lock order and bounded execution

The existing initialization/lifecycle order is unchanged:

```text
Adapter initialization → Runtime lifecycle → Adapter state → receive counters → queue
```

Queue locks remain leaf locks. A ledger read takes Adapter state, copies receive counters
under their mutex, releases that mutex, then copies queue state while still holding Adapter.
A counter-only snapshot never calls Adapter. Outbound queues retain their existing leaf order.
Monitoring uses its existing try-lock; it releases owner publication locks before sampling
Adapter. Owner publication/stop coordination never holds its mutex during Adapter operations
or socket work. Worker joins remain outside lifecycle and Adapter locks.

No new socket I/O, logging callback, Objective-C operation, allocation or worker wait occurs
under the receive transaction. Caller copying and stale scanning remain bounded by the existing
preallocated queue and 8,192-byte entry ceiling. Lock contention is not a hard real-time latency
guarantee. The native selector signatures, return widths, alias and source-port contract remain
unchanged.

## Authoritative accounting identities

These are integer record counts, not byte counts. Counter overflow is outside the bounded test
campaign. Do not sum the separate domains as if each counted a different physical packet.

### Native ledger

At every coherent production `ReceiveLedgerSnapshot`:

```text
admission.attempts = admitted + closed_pending + stale + full + invalid
queue.pushed = queue.depth + queue.evicted_normal + queue.flushed + queue.popped
queue.popped = receive.delivered + receive.stale + receive.ref_zero_discard
receive.stale = stale_generation + stale_lifetime + stale_incarnation
receive.truncated <= receive.delivered
```

- `admitted` includes successful admissions that evict an older normal entry. Eviction is the
  **old entry's** terminal disposition. `full` rejects an arrival when all entries are protected.
- `closed_pending` is admission refused for absent eligibility or owner acknowledgement;
  admission `stale` is an obsolete token/ticket/frozen peer context; `invalid` covers queue
  closure/oversize refusal. These categories partition attempted Adapter admission only.
- Native delivery stale precedence is generation, then lifetime (epoch/revision), then peer
  incarnation/alias validity. One popped stale entry contributes once to the total and one subtype.
- `queue.flushed` is the authoritative queue-operation result. `lifetime_flushed` records all
  Adapter flush transactions; `lobby_rx_closed_flushed` and owner `lobby_in_flushed` are overlapping
  operational attribution subsets, updated outside that ledger transaction. Never add those
  subsets to `queue.flushed` or assume a simultaneous independently sampled attribution total.
- Truncation is an attribute of a successful copied delivery, not a second packet disposition.
  Empty/invalid/pending/unmatched polls own no packet and do not enter the queue equation.

The existing owner outcome identity also holds in its own cumulative snapshot:

```text
lobby_rx_bridge = lobby_rx_enqueued + lobby_rx_no_peer + lobby_rx_udp_closed
                + lobby_rx_queue_full + lobby_rx_rejected
```

`lobby_rx_bridge` counts only **consumed** `receive_lobby_result` outcomes. The closed category
also includes stale frozen context or invalid core eligibility, not merely reference count zero.
The rejected category includes consumed codec failure or oversized translated queue entry.
It is not the physical transport rejection total.

### Owner physical, bridge and PDP staging domains

For one native receive-only session at an owner step boundary:

```text
io.datagrams_received = bridge.received + barrier_raw
bridge.received = bridge.transport_accepted + rejected_source + rejected_endpoint
                + rejected_truncated + rejected_other
bridge.transport_accepted = staging.received_admitted
staging.received_admitted = staging.received_consumed + staging.received_discarded
                          + staging.received
staging.received_consumed = bridge.gameplay_dropped + barrier_staged + lobby_consumed
lobby_consumed = bridge.lobby_translated + bridge.lobby_rejected
```

- `io.receive_calls` counts actual receive syscalls, including EAGAIN/EWOULDBLOCK/EINTR and hard
  errors. `datagrams_received` counts nonnegative returns, including zero-byte datagrams.
  An API error without a syscall is neither a syscall nor a received datagram.
  These are datagrams consumed from the socket, not all network arrivals: unread kernel
  buffers discarded by socket closure, kernel drops and delayed wire traffic have no exact
  packet count here. No wire-level delivery or arrival accounting is claimed.
- Raw activation-barrier discard bypasses bridge validation/translation. It is counted only
  in the raw socket/barrier domain, never as a translated lobby receive.
- Transport rejection partitions consumed bridge reads by source, logical source port,
  truncation/size, then other PDP admission refusal (including capacity/allocation pressure).
- `received_admitted` increments after successful PDP insertion, `received_consumed` on removal
  by a consumer, `received_discarded` on endpoint reset/close or membership purge. Current
  `received` depth explicitly accounts for upstream work still staged across steps.
- Gameplay port 20001 is consumed/dropped without translation. Barrier PDP purge consumes
  staged records without codec processing. Codec rejection increments `lobby_rejected` only
  when the result says `consumed`; an unconsumed API/transport failure contributes no datagram.

The bridge-to-PDP equalities require the native profile's exclusive bridge producer and
consumer paths. Generic Stage 4B synthetic/self-send or direct Session test callers must
account for their additional producers/consumers separately. The standalone PDP conservation
identity includes self-send admissions. Legacy transport status and wire behavior are unchanged.

Inside an executing syscall, bridge handoff or translation there can be an in-flight record
not yet assigned its next disposition. Those intermediate points are **not** published owner
accounting snapshots. Active completed steps include residual PDP depth explicitly. Terminal
quiescent snapshots have no staged or native queued records; confirmed closure also has zero
live UDP descriptors. Uncertain-close blocking is not proof the OS closed the descriptor.
There is no cross-thread identity joining physical totals to native delivery counters from
different sampling instants.

## Closed, pending and active native receive

| State | Result and accounting |
|---|---|
| Null buffer/sender/port or nonpositive capacity | Zero; invalid-argument poll; no pop or caller writes |
| Wrong configured queue | Zero; unmatched poll; no pop |
| Reference count zero | At most one defensive residual entry discarded; otherwise empty poll; no caller writes |
| Positive references, unmatched/disabled/ineligible backend | Zero; unmatched poll; no pop |
| Positive references, activation pending | Zero; pending poll; no pop |
| Active acknowledged context | Bounded stale scan; one valid delivery at most, or zero |
| Empty eligible queue | Zero; empty poll; no caller writes |

Final 1→0 close still revokes readiness and flushes the **entire** queue atomically, returning
the exact flush count. One-entry polling does not weaken this transaction or require production
residual entries. On delivery the hook copies `min(size, maxLength)`, returns that length,
writes the 16-byte sender alias and logical source port, and counts truncation once.

## L1 diagnostics and the eight-field ceiling

The old four-term sum is replaced by exact comparison of all 12 displayed barrier values:
attempts, activations, failures, restarts, calls, raw/staged discards, lifetime flushes,
readiness, generation, epoch and revision. Readiness revocation/flush alone now causes an
update; unchanged state causes no duplicate. Rate limiting, startup gating and bounded logger
storage/file limits remain enabled. Suppressed updates are reconsidered on later monitoring;
buffer/file pressure may still drop posts under the existing logger policy.

The logger's `kMaxKeys` remains **8**:

- `lobby.barrier`: 8 fields. Its five native fields (lifetime flushes, readiness and token)
  come from one coherent ledger; attempts/activations/failures are separately sampled owner metrics.
- `lobby.barrier.io`: 7 fields, including the repeated token for correlation only.
- Existing oversized `lobby.send` and `lobby.receive` posts are split into 8+1 and 8+2 fields
  (`lobby.send.limit`, `lobby.receive.owner`) instead of losing their trailing fields.

**Neither an entire mixed-domain record nor a pair of split posts establishes transactional
coherence across owner and Adapter state.** Repeated token values do not attribute all cumulative
owner metrics to that token. Split records can be dropped independently. No rate limit is
raised; each admitted logical update emits at most two bounded records.

## Deterministic regression coverage

- [Native lobby tests](../mhnet/tests/native_lobby_tests.cpp): controlled counter writer paused
  between truncation and delivery updates while the real counter snapshot blocks; actual Adapter
  ledger identities during admission/normal-entry eviction, truncated delivery, invalid/pending
  polls, exact close flush and concurrent admission/eviction/delivery/final-close flushing.
  Five hundred lifetimes assert conservation at every observed snapshot and exact final totals;
  actual closed/stale/full/invalid admission refusals are also partitioned. Existing concurrent close/copy
  schedules and stale identity/lifetime tests remain. Legacy residual fixtures prove two closed
  calls consume two entries individually, without weakening configured final-close flushing.
- [Owner tests](../mhnet/tests/native_owner_tests.cpp): reconciled raw, stranger, malformed,
  gameplay and translated domains at active and terminal snapshots; real staged backlog before
  and after barrier purge; later synchronous startup failure and fresh generation recovery.
- [Bridge tests](../mhnet/tests/pdp_bridge_tests.cpp): existing consumed malformed/unsupported
  versus unconsumed/saved-fault checks and full 32-record staging purge remain intact.
- [Native-host tests](../native/mhnet/test/native_host_test.mm): final close alone changes
  readiness/flush/token with the old four terms unchanged; the real monitor emits updated 8/7-field
  records and no unchanged duplicate. A fresh normal-limit logger isolates the fixture from
  earlier tests' rate-bucket consumption. This does not disable production limits.
- All accepted 1A/M1 assertions remain: frozen contexts, nested references, asymmetric eight-call
  budgets, token change between empty observations, exact 256th-call rejection, deadline/churn
  limits, pre-cleanup failure linearization on both endpoints, uncertain-close blocking,
  UDP-before-control settlement, exactly-once retirement, no phantom rejection and zero physical
  UDP sends in receive-only paths.

## Changed source map

### Focused 1C diagnostic follow-up

The barrier correction passed independent review. Remaining omissions were `bridge_open`
in the receive group and `data_plane`/`high_water` in the owner group. A terminal owner shutdown
with empty queues could therefore leave earlier live-state diagnostics as the latest records.

`mhnet_native.mm` now compares the exact emitted `Field` arrays for lobby send (9 values,
8+1 records), owner (8 values) and receive (10 values, 8+2 records). The common bounded
comparison caches each value only after the existing rate gate permits an update. This also
removes summed-signature collisions. The bounded audit covered these three change-only groups
and both barrier records (all 12 distinct displayed values already compared). `lobby.out` is
event-driven rather than change-suppressed; capture notices retain their existing event gates.
No record limit, rate bucket, startup gate, socket ownership or ledger boundary changes.
Comparing fields together does not make independently sampled metrics coherent; split posts
remain independently droppable, as documented above.

The native-host regression retains final-close barrier/token checks, then uses actual hooks
and the threaded owner to deliver a translated packet and complete outbound dry-run translation.
With queues empty, owner stop must emit `bridge_open=0` and `data_plane=0` despite unchanged
disposition counters. With that owner stopped, real outbound queue push/pop operations isolate
`high_water` as the sole displayed owner-field change and require an updated emitted record.
Permanent Runtime shutdown follows with empty queues. No production test seam was added.

Focused verification: ASan/UBSan and TSan each pass **1,256 native-host checks + 51 controller
checks**, with no sanitizer findings. These restricted runs skip the host real TCP fixture
at EPERM; the earlier authorized 1B TCP result is historical, not a rerun of the final 1C code.
The iOS arm64 dylib compiles with `-Werror`; dependency/import/export/test-seam audit passes:
the same expected system libraries, no GameKit/UIKit/Lobi imports, no global defined exports
or test seams. All 32 numeric native diagnostic posts remain at eight fields or fewer.
Eight changed Markdown files pass 360 relative-link/anchor and formatting checks;
`git diff --check` passes. Tests/builds use bounded process-group supervision. No unaffected
core matrix or production patcher suite was repeated; the earlier full 1B matrix below is
historical evidence. UDP-loopback prerequisites remain separately deferred. The only additional
files changed for this follow-up are `mhnet_native.mm`, `native_host_test.mm` and this record.

| Files | Responsibility |
|---|---|
| [native_adapter.hpp](../mhnet/include/mhnet/native_adapter.hpp), [native_adapter.cpp](../mhnet/src/native_adapter.cpp) | Admission partition, coherent ledger, receive-state dispositions and bounded closed polling |
| [native_lobby.hpp](../mhnet/include/mhnet/native_lobby.hpp), [native_lobby.cpp](../mhnet/src/native_lobby.cpp) | Locked delivery counters and native ledger value type |
| [native_owner.hpp](../mhnet/include/mhnet/native_owner.hpp), [native_owner.cpp](../mhnet/src/native_owner.cpp) | Per-resource-attempt transport snapshot, session bases and terminal retention |
| [pdp_socket.hpp](../mhnet/include/mhnet/pdp_socket.hpp), [pdp_socket.cpp](../mhnet/src/pdp_socket.cpp) | Physical syscall/datagram and bridge admission/translation counters |
| [pdp_transport.hpp](../mhnet/include/mhnet/pdp_transport.hpp), [pdp_transport.cpp](../mhnet/src/pdp_transport.cpp), [session.hpp](../mhnet/include/mhnet/session.hpp) | PDP admission/consumption/purge totals and owner-only snapshot accessor |
| [mhnet_native.mm](../native/mhnet/mhnet_native.mm) | Ledger monitoring, exact L1 signature, bounded diagnostic splits and test-view sampling |
| [native_lobby_tests.cpp](../mhnet/tests/native_lobby_tests.cpp), [native_owner_tests.cpp](../mhnet/tests/native_owner_tests.cpp), [native_host_test.mm](../native/mhnet/test/native_host_test.mm) | Regressions described above; no existing assertions removed |

Documentation changes are confined to this new canonical record, the [original receive-only](STAGE4C3C_RECEIVE_ONLY.md)
and [1A](STAGE4C3C1A_UDP_LIFETIME_SYNC.md) records, [roadmap](ROADMAP.md),
[implementation plan](IMPLEMENTATION_PLAN.md), [test specification](TEST_SPECIFICATION.md),
[multiplayer index](../README.md) and [project handoff](../../docs/PROJECT_HANDOFF.md).

## Final verification

All builds/tests use bounded, process-group-aware supervision. Interrupted-run artifacts and
logs were recovered first; obsolete intermediate failures were not represented as final results.
No leftover earlier test process was found. Final source changes were rebuilt; unaffected
production patcher results were reused.

| Verification | Result |
|---|---|
| Full core CTest normal, ASan/UBSan, TSan | Each: 21 passed (459,517 checks), 4 real-loopback tests skipped at EPERM; no sanitizer finding |
| Final accounting test additions | After the full runs, strengthened staged-purge and concurrent eviction/flush assertions; targeted normal/ASan/UBSan/TSan each passed 1,413 owner and 252 native-lobby checks. Production source unchanged since the full runs |
| Native Objective-C++ host + controller | Authorized outside-restriction ASan/UBSan and TSan each: 1,253 native checks + 51 controller checks, PASS, real TCP fixture included; no sanitizer finding |
| iOS device arm64 build | PASS, existing `build_ios.sh`, `-Werror` |
| Dylib audit | arm64 only; no global defined exports or test seams; Foundation, Network, CoreFoundation, libc++, libSystem, libobjc dependencies; no GameKit/UIKit/Lobi import |
| Numeric diagnostic posts | 32 inspected in `mhnet_native.mm`; maximum 8 fields; host checks real barrier 8/7-field output |
| Production patcher | 220 tests run, OK with 3 skips: two opt-in IPA E2E tests disabled, missing 1.00.186 fixture |
| Authorized real TCP loopback | Normal 923, ASan/UBSan 920, TSan 923 checks; each 15 fixture descriptors opened/closed |
| Authorized real UDP/hall loopback | NOT verified: bridge/capture skipped at errno 49 (`EADDRNOTAVAIL`); hall fixture failed its success assertion after the same unavailable `127.0.0.2` source bind |
| Documentation | 8 Markdown files, 360 relative links/anchors and formatting PASS; `git diff --check` PASS |

The missing loopback alias is a prerequisite limitation, not a pass or an observed production
receive defect. No interface modification was attempted. Normal restricted host/core runs skip
real loopback at EPERM; permission-granted TCP results are separate evidence. No actual PRO
server/PPSSPP connection, iPad test or cross-platform runtime interoperability is claimed.

Build output remains ignored at `multiplayer/local/stage4c3c1b/libmhnet_native.dylib`; it is not
an IPA or acceptance artifact. Socket imports (`socket`, `bind`, `recvmsg`, `sendto`) are expected;
the send import does not enable the receive-only bridge. Production patcher, manifests, GUI,
codec schemas, wire protocol and accepted 1A lifetime architecture are unchanged. Independent
1C review and unavailable UDP loopback coverage remain outstanding.

## Final offline acceptance and operator verification

The operator reports all nine outstanding fixtures passed directly in macOS Terminal outside
Codex restrictions after configuring `127.0.0.2`. This is operator-provided evidence, not an
agent-executed physical or PPSSPP experiment.

| Fixture | Normal | ASan/UBSan | TSan |
|---|---:|---:|---:|
| PDP bridge loopback | 50 | 49 | 49 |
| PDP capture loopback | 11 | 11 | 11 |
| Hall probe loopback | 7,388 | 6,641 | 7,172 |
| Total | 7,449 | 6,701 | 7,232 |
| Execution time (seconds) | 14.08 | 14.35 | 14.86 |

Additional checks: **21,382**, failed **0**, skipped **0**. No sanitizer findings appeared in
the operator output. Reported UDP descriptor cleanup: **30 opened, 30 closed** across the nine
executions. Prior EPERM/EADDRNOTAVAIL blockers are resolved for these fixtures.

Evidence reconciliation (do not sum repeated or overlapping runs):

- Full core normal/ASan/UBSan/TSan runs each passed 21 runnable suites (459,517 checks), with
  four loopback entries skipped at that time. Final test-only strengthening was verified by
  targeted runs: 1,413 owner and 252 lobby checks in each configuration. These targeted totals
  replace the earlier corresponding test counts; they are not additional unique coverage totals.
- Earlier authorized TCP loopback results remain separate: normal 923, ASan/UBSan 920 and
  TSan 923 checks. The nine newly reported UDP fixtures resolve the other three skipped entries
  in each configuration; they supersede the earlier UDP skips and prerequisite failure.
- Final diagnostic correction host runs passed 1,256 integration + 51 controller checks under
  each sanitizer configuration. These supersede earlier host counts for final-source evidence;
  those final restricted host runs skipped their embedded real TCP fixture.
- Production patcher: 220 tests run, OK with three documented skips (two opt-in IPA E2E tests
  disabled and missing 1.00.186 fixture). These are not the now-resolved UDP blockers.
- Final iOS arm64 `-Werror` compilation and dependency/import/export/test-seam audit passed.
  Diagnostic field-limit, documentation links and whitespace checks passed as recorded above.

All independent source reviews are complete: **Critical 0, High 0, Medium 0, Low 0**. Accepted
source includes the final emitted-field comparisons and durable regressions; no implementation
changed during this acceptance documentation/commit step. No completed tests were repeated.
The accepted parent is `9e6169c3dc8479025646112c817c03519dc4b730`; the original receive-only WIP
is `21f74f1e72963a392435fb18754756168c449027`.

Full Stage 4C.3C **offline acceptance is complete**. Physical iPad receive-only acceptance,
mutual hunter visibility and bidirectional operation remain pending. Generated dylibs, raw
captures, proprietary binaries and private evidence remain excluded from the commit.
