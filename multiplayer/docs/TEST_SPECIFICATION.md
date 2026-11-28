# Stage 3D specification for Stage 4A and later tests

The Stage 3D specification below records **PROPOSED future work at that research checkpoint**; implemented offline coverage is recorded in later checkpoint sections. Stage 3D validated research bytes/documentation only; it did not implement a codec or execute a network experiment. The standalone prototype must not modify, launch or load code from the native game. Synthetic fixtures contain no proprietary asset. Reuse the repository's ordinary test approach and standard socket/clock seams; no elaborate framework or dependency is required by this plan.

## Deterministic offline acceptance

| Area / fixture | Required acceptance result |
|---|---|
| Header conversion | Both directions for every enabled family/kind/key; exact offsets from [codec](../analysis/protocol/LOBBY_TRANSLATION.md#fixed-header), destination conversion, opaque byte, sentinel, transaction/status/repeat unchanged |
| Empty bodies | All 14 HEADER_ONLY rows accept exactly 0 body bytes; adding one byte rejects. Kind2 rows retain transaction and header status, no fabricated body |
| Identity bodies | Rows 22/24/27 validate exact PSP 10/20/11 versus native 18/36/19 bytes; PSP identity prefix8, native 16; row 24 preserves two-identity order; row 27 count unchanged/bounded |
| PSP auxiliary identity bytes | Both zero and nonzero tail2 input decode to same MAC in proved identity-only schemas. Reverse emits canonical00 00. Assert semantic round trip, and bytewise round trip only for canonical input |
| Golden vectors | Both [hex vectors](../analysis/protocol/LOBBY_TRANSLATION.md#synthetic-hexadecimal-fixtures) parse to documented source/target sizes. Row28 vector is structural-only: ordinary supported codec rejects it as UNKNOWN |
| Alias round trip | All 256 byte values in unconstrained MAC positions and every allowed unicast first-byte value; exact 12 lowercase hex+four zero bytes; valid source MAC round trip. Never silently normalize arbitrary GameKit text |
| Reserved/colliding identities | All-zero, multicast, broadcast-as-unicast, malformed padding/case/length reject. Two MACs differing only in first byte collide under PPSSPP last-five key and cannot both become active |
| Broadcast and targeted-inner record | FF6↔twelve-X+zero4 exact; outer broadcast with inner unicast remains targeted in header; unknown unicast destination produces explicit error |
| Lengths | Recalculate outer body and embedded identity counts, checked arithmetic, exact source consumption, target cap enforced before queue admission. Test0/1/exact/limit/limit+1 and huge claimed lengths without huge allocation |
| Malformed input | Short prefix/header/body, identity prefix6/7/9 or15/17, forbidden sentinel, invalid count, trailing garbage and unsupported family/kind/key reject transactionally; no output or registry mutation |
| Unknown messages | All 18 UNKNOWN and3 SPECIAL_HANDLING rows reject in initial profile, including descriptor/minidata-bearing6402/6404. A row with a reached receiver is not implicitly supported |
| Sequence | Preserve prefix bytes after header/body resizing. Zero records are independently accepted by codec; repeated nonzero inputs yield the same encoded output. Receiver model accepts newer values with arbitrary positive gaps, rejects equal/older. Test near uint32 wrap and explicit generation reset without inventing wrap-safe original behavior |
| Combined records | Two or more supported records in one test datagram preserve order; valid+malformed/unsupported member yields no partial output; boundary/count/cap checks include aggregate target expansion |
| Fragmented record harness | Every split position of header/body plus byte-at-a-time, two combined records and trailing incomplete suffix; output only after complete record, EOF suffix rejects, source/generation accumulators never mix. UDP truncation rejects rather than carry into next datagram |
| Room syntax | Round-trip all 48 explicit names in Q/A families, indices 0..23; exact eight bytes, no NUL on wire; reject negative/24/noncanonical suffix/unknown family/product. This proves syntax, not original display numbering or mode meaning |
| Room separation | Native HR keys 1e9..+3 map to local suffix16..19 only in the retained descriptor model; codes 1/25 collide modulo24 while GameKit groups differ. Assert no backend join is derived implicitly from that modulo |
| Registry traces | Duplicate identical CONNECT idempotent; conflicting MAC/last-five/IP rejects; local entry immutable; removal blocks sends but supports bounded retiring references; rejoin new generation suppresses stale events/data |
| PDP | One complete datagram per delivery, logical source/destination port, broadcast membership snapshot, unknown IPv4 reject, no self echo. TOO_SMALL reports required size and retains core datagram; native truncation/drop compatibility model tested separately |
| PDP ownership | Refcount bindings, final close once, no send-after-close; fan-out partial OS failure reports per-peer outcome without claiming rollback/delivery |
| PTP connect/accept | Poll pending without duplicate resources; refusal/timeout/cancel explicit. Accepted core handle differs from listener; native shim model consumes listener resource but returns same virtual slot |
| PTP writes | Script shortwrite/WOULD_BLOCK/shortwrite/complete and verify exactly one ordered copy on fake wire. Full admission or reject; no byte prefix accepted on NO_SPACE; reconnect never resends old-generation suffix |
| PTP reads | Split and combined six-byte-framed records, optional vectors, incomplete tails, malformed total<6/>capacity, bounded accumulators, EOF with partial record. Raw recv boundaries never become record boundaries |
| PTP cleanup | Close listener/accepted independently in core; native slot reuse invalidates old completion; duplicate close harmless internally and public stale handle rejected; no residual bytes/callback after destroy |
| Control parser | Source-confirmed LOGIN144, client JOIN9, server SCAN15, CONNECT139, BSSID7 plus other pinned opcode sizes. Test every TCP split/coalescing, EOF midrecord, unknown opcode and maximum buffers; no host struct padding |
| Lifecycle | TCP/login-write establishes LOGIN_SENT only; SCAN_COMPLETE establishes responsive; BSSID establishes joined. Empty scan is valid. Late BSSID after cancel/leave cannot repopulate membership. No invented login/leave ACK |
| Clock/error/event behavior | Injected time for heartbeat/deadlines; separate game inactivity config20/60 code units from socket clocks. No callbacks under locks/reentrant mutation; exactly one terminal outcome; errors retain layer and original code |
| Native ABI model | No game loaded: mocked calls verify int32 lengths/status, ushort ports, peer16 writes/canaries, pending/error output side effects and four-slot cap. Unknown higher-level lifecycle mapping remains explicitly unavailable |
| Bounded gameplay allowlist | [Four anonymous inner control records](../analysis/protocol/GAMEPLAY_COMPATIBILITY.md#confirmed-anonymous-session-control-records) preserve exact bytes/lengths under coherent supplied participant state. Other quest/movement payloads are not declared compatible |

Pass criteria: every enabled schema has positive/negative tests in both directions; rejected input cannot publish partial bytes/state, resources return to zero on teardown, deterministic fake traces reproduce exact bytes/events, no hidden network access or native binary load. Report supported rows and unresolved gates rather than a single misleading multiplayer-success boolean.

## Progressive interoperability milestones

| Milestone | Prerequisites | Success evidence / limit |
|---:|---|---|
| 1. Standalone codec and identity | Approve Stage 4A implementation; synthetic fixtures and explicit profile | Deterministic tests above pass for 17 lobby rows, identity/room formatting and bounded gameplay controls; no claim of full lobby support |
| 2. Standalone transport/lifecycle | Milestone1; fake socket/clock/event seams | Partial-I/O, error, handle, generation, cleanup and control parser tests pass without a live server/game |
| 3. PRO registration | Separate authorization for local networking; pinned local server/config, distinct IPs/MACs | Complete login write plus valid scan completion; keep LOGIN_SENT separate from acceptance. Save versions/config/trace hashes |
| 4. PPSSPP peer discovery | Pinned PPSSPP direct backend, known product/group and controlled peer | BSSID and peer CONNECT/leave events agree on both ends; actual peer registry matches; no native game involved |
| 5. Controlled application exchange | Above; isolated PSP test endpoint, supported fixture schemas and coherent identities | Independent receive log/nonce response proves exact translated bytes, not just successful send; test UDP and TCP separately. This is not real MHFU Gathering Hall presence |
| 6. Native runtime integration | Safe explicitly identified crash-workaround build; validated ABI/lifecycle/thread/capacity/descriptor/participant contracts and authorized runtime work | No UIKit crash, no remaining synthetic aliases routed into GameKit, correct caller states/bytes/errors and cleanup; transport readiness alone is insufficient |
| 7. Shared Gathering Hall | Required descriptor/minidata/roster schemas resolved beyond initial 17 rows; participant/authority assignments agree | Both actual games display the same participants, exchange supported state and handle join/leave/rejoin without divergence; independently observe both ends |
| 8. Quest synchronization/gameplay | Bounded actual post/accept/init/departure/movement schemas and simulation/authority evidence | Both actual games synchronize selected quest operations/movement and departure; record failures and scope. No broader title/version/network compatibility inferred |

None of milestones3..8 is executed or authorized by this document. Live tests must use private controlled services, record executable/source/config identities and distinguish transport refusal, membership, schema, participant-index, authentication and game-state failures. Stop at a failed gate and collect the smallest trace that resolves it; do not send unknown messages simply to see whether a game crashes.

## Minimum runtime evidence still needed

Use the [room experiment](../analysis/protocol/ROOM_MAPPING.md#minimum-remaining-runtime-experiment) and [participant scenarios](../analysis/protocol/PARTICIPANT_ORDERING.md#proposed-prototype-policy). Add one paired descriptor/minidata capture for each blocking operation and one actual native lifecycle trace with thread IDs, caller states, status/length values and operation generations. Observe sequence reset and member removal across reconnect. Exact HR labels, original Q/A mode names and displayed numbering can be measured without reconstructing unrelated UI code. Actual gameplay captures remain necessary before a generic unchanged-forwarding policy is allowed.

## Stage 4A.5 implemented offline session coverage

The [actual session contract](../mhnet/README.md#stage-4a5-offline-session-coordinator) is tested in `session_tests.cpp` with existing fake I/O and one-shot allocation injection; no new framework or proprietary fixture is used. Preflight matched **28,982 checks across eight unchanged suites** at `07ae9ea`; no discrepancy was suppressed.

| Area | Verified synthetic acceptance |
|---|---|
| Initialization | Valid copied config; invalid MAC/IP/nickname/product/room/server/profile/component budgets reject before publication or endpoint creation; initialization allocation failure leaves output unchanged |
| Control/readiness | Fragmented LOGIN; full write distinct from responsiveness; empty/populated scans; pre-BSSID peers hidden and data-gated; matching BSSID/outcome confirms only backend joining; local-only is not remote readiness |
| Membership | Duplicate idempotency; full/last-five/IP conflicts and population cap fail closed; unknown disconnect ignored; removal synchronizes both transports before copied roster publication; retiring references remain blocked without synthetic permits |
| Transport/lifecycle | PDP fan-out, PTP connect/accept/stream/EOF, pending operations during removal, cancellation, queued-control leave, timeouts, idle endpoint failures, explicit reset attestation, reused identities/generations, stale handles/completions and zero residual resources |
| Codec/diagnostics | Supported empty/identity records, both datagram directions and external source metadata; independent outer broadcast/inner target; malformed/unknown/retiring references reject without outbound admission; inbound consumed/discarded failure is explicit; synthetic framing is gated and cleared |
| Results/backpressure | Ordered copied events, lossy diagnostics with drop count, non-lossy terminal outcomes, full event queue followed by immediate cleanup, exact retry with no duplicate publication; old-generation result metadata and distinct PRO write-record IDs |
| Allocation/time | Countdown faults during initialization, join admission, provisional processing, removal synchronization/publication and event polling; monotonic tick/deadline boundaries with no sleeps |

**VERIFIED:** normal and installed ASan+UBSan builds pass **9/9 suites / 31,921 checks**: existing28,982 + session2,939. Zero compiler warnings and sanitizer findings. Fake histories verify each created/accepted resource closes once and no live resource remains after reset/destruction. The three added `configuration_status()` accessors are exercised through invalid session budget tests; previous implementations and assertions remain unchanged.

Limits/policies are proposed MHNet implementation choices, not original-game or runtime interoperability evidence. Complete allocator-site coverage, uint64 counter exhaustion and other platforms are reviewed/documented limitations. Milestones3..8 are still unexecuted; no sockets, server/game processes or native code were used. Stage 4A.6's larger combined offline integration harness remains deferred.

## Stage 4A.6 implemented integration coverage

The [actual harness contract](../mhnet/README.md#stage-4a6-integration-harness) uses public Session methods and independently authored expected wire fields/literals. It includes LOGIN144, CONNECT9, SCAN1, CONNECT139, DISCONNECT5, SCAN15/COMPLETE1/BSSID7, both lobby goldens, all17 row grammars both ways,21 rejections and diagnostic control fixtures. Core encoders/decoders are not used to construct their own expected output. Pending PDP data and only reported PTP prefixes are delivered virtually, including native↔native and native↔synthetic-PSP communication.

| Group | Integration acceptance verified |
|---|---|
| A/B | Fragmented login, no ACK/pong, completed empty/duplicate/unrelated scans, Q/A syntax, two/three/four peers, provisional gating, reverse arrival, copied join outcomes, collision/ambiguous-admission/cap rejection |
| C | All17 actual outbound/inbound paths, row22 exact34/52 and rejected row28 exact27/37, identity order/count, inner-target/outer-broadcast independence, combined records, sequence preservation, auxiliary canonicalization, consumed failures |
| D/E | Both shared PDP ports/refcounts, atomic fan-out/snapshot/target failure, source metadata/short capacity/truncation/retiring routes; explicit PTP indices, independent accept/listener, ordered prefixes, partial/coalesced reads, EOF, refusal/timeouts/removal |
| F | Partial control/data failure, genuine old stream discard before reset, join cancel, delayed BSSID, fresh identities/lifetimes/endpoints, stale tokens, new communication, no leave ACK, EOF cleanup |
| G and boundaries | Event/diagnostic pressure, retained terminals, exact unconsumed input retry and parser-limit splitting, broadcast/stream caps, allocation failure at composed admission/snapshot/input/publication, saturated cleanup, deadline/cancel edges and active-resource destruction |

The three fixed schedules (`coalesced`, `bytewise`, `staggered_reverse`) run A..G with A/C transcript replays, plus36 bounded boundary executions:63 total. Errors identify scenario/schedule/step. Resource histories and terminal-token sets require exactly-one closure/outcome and zero pending data deliveries or obsolete framing after cleanup. Saturating a harness bound fails explicitly, rather than weakening a core bound or dropping terminal history.

**VERIFIED:** baseline31,921 /9 suites matched; final normal and ASan+UBSan pass **430,193 checks /10 suites**, including398,272 new integration checks. Existing nine suites/assertions are unchanged. Zero compiler warnings/final sanitizer findings. ASan identified a new-harness reference used after queue erasure; retaining the target value fixed it. No production-core fix was necessary. Fault injection is selected, not exhaustive; fixture semantics, real sockets/server/PPSSPP behavior, allocator/counter extremes and native/title runtime remain limitations.

The documentation-only checks from the existing research validators can be reused without their binary-inspection sections; proprietary executable reads and historical fixed-file-count assertions are outside this stage. [Stage 4B readiness](STAGE4B_READINESS.md) separates offline completion from proposed real-I/O acceptance. Milestones3..8 remain unexecuted and require separate authorization.


## Stage 4B.1 completed control-owner verification

The twelve registered CTests comprise the unchanged ten original suites, a syscall-seam suite and an independent real-loopback entry. Existing coverage includes pending/immediate connect and SO_ERROR/peer checks, refusal/cancel/deadlines, exact independent wire bytes, short/interrupted/blocked writes, retained physical-write receipts,4096-byte/274-record feed subdivision, allocation/event pressure without duplicate input, EOF/truncation/unknown opcode, safe disposal and reused fd42. The delayed-LOGIN regression and failure-only diagnostics preserve all earlier assertions and exact expected histories.

| Execution environment | Observed verification |
|---|---|
| Manual macOS normal build outside sandbox, reported by user | `mhnet.control_socket`: **19,765 checks**,44 scripted descriptors opened/closed, zero live/duplicate closes. `mhnet.control_socket_loopback`: **947 checks**,15 real fixture descriptors opened/closed. Both pass; initial loopback duration **0.05s** |
| Manual normal-build repetition | `--repeat until-fail:20`: **all20 real-loopback executions passed**; no per-repeat counts/times supplied |
| Prior sandbox ASan+UBSan | **11 passing suites /449,958 checks**, zero warnings/findings; real-loopback test explicitly **skipped** at EPERM bind. Original ten suites430,193 + scripted19,765; no real-loopback sanitizer result |

**Stage 4B.1 COMPLETE; Stage 4B.2 CONDITIONALLY READY** only with explicit authorization and an identified owned local PRO server. No non-loopback networking occurred. Normal-build loopback success does not establish naturally occurring kernel short-write/EAGAIN coverage, sanitized real-loopback coverage, actual PRO registration or PPSSPP/native interoperability. The original macOS failure was consistent with the independently reproduced fixture timing defect; its exact historical bytes were not captured. Stage 4A and initial Stage 4B results remain historical evidence; no new tests or networking were executed for this documentation update.

See [Stage 4B control I/O](STAGE4B_CONTROL_IO.md) for the actual interface, historical and current results, resource accounting and evidence limits.


## Stage 4B.2 deterministic diagnostic coverage

The new `mhnet.pro_probe` suite verifies the actual CLI/support code using the existing syscall seam, with no OS sockets: configuration/non-loopback rejection, no-opt-in/help/dry-run without create, successful exact wire progression, empty/two-row scans, peer/BSSID joining, EOF-based join rejection, EOF/refusal, connect/scan/join deadlines, bounded heartbeat observation, cancellation, leave/cleanup, closure uncertainty, wait errno, nonzero failure codes and fresh second cycles. All prior test sources and exact comparisons remain unchanged. **232 new checks;23 scripted descriptors/23 close calls/zero live or duplicate closes.** Normal and ASan+UBSan pass12 suites /450,190 reported checks; the thirteenth test, real loopback, skips at EPERM bind. Zero final compiler warnings/findings. CLI help/full dry-run succeed without sockets. No actual PRO connection or OS signal-delivery test is claimed; Stage 4B.1 manual normal-build loopback evidence remains distinct from sandbox sanitizer coverage.

See [Stage 4B PRO experiment](STAGE4B_PRO_EXPERIMENT.md) for exact build/dry-run/manual commands, observed server identity, acceptance criteria and evidence limits.


## Stage 4B.2 explicit-source regression coverage

Targeted tests add alias-source configuration, bind-before-connect ordering, invalid source/destination rejection, actual bind errno with no connect/fallback and one close, getsockname IP/port/query failure, no Session/LOGIN on mismatch, endpoint retention and clearing across reset/fd reuse, explicit/default CLI diagnostics and socket-free dry run. Exact protocol byte comparisons remain intact. Normal/ASan+UBSan pass12 suites /450,665 reported checks (20,171 owner;301 probe;430,193 earlier core/integration); real loopback skips at EPERM. Source suites account for55 and31 scripted descriptors respectively, one close call each and no live/duplicate closes. This does not verify actual alias-source PRO admission or sanitized real sockets.

See [explicit-source evidence and manual command](STAGE4B_PRO_EXPERIMENT.md#explicit-loopback-source-binding-follow-up).


## Stage 4B.2 reconnect-delay coverage

Additional deterministic checks cover argument/raw-option validation and socket-free dry run;0/25/1000/30000ms progression; exactly closed resources before each wait/open; default, single-cycle, failed-cycle and final-cycle behavior; cancellation during and after the delay; wait error, backward/stalled clocks; no second open on failure; fresh incarnations and exact two-cycle wire histories. Current normal/ASan+UBSan:12 passing suites /450,800 reported checks including436 probe checks,46 probe descriptors/46 close calls/zero live or duplicate closes. Core/previous source-binding tests remain intact. Sandbox real loopback skips at EPERM. User-reported all13 manual macOS CTests passing and successful/failed real PRO experiments predate this refinement; they do not verify delayed same-process success or live-socket sanitizer coverage.

See [reconnection evidence and exact manual command](STAGE4B_PRO_EXPERIMENT.md#reconnection-timing-investigation).


## Stage 4B.2 final externally verified control-plane acceptance

The user-reported final actual PPSSPP1.20.4 run completes Stage 4B.2 control-plane acceptance: source127.0.0.2, server127.0.0.1:27312, ULUS10391/MHP2Q000, two successful same-process cycles with configured/actual wait and observed inter-cycle interval1000ms. Ports59247/59254; both cycles receive SCAN_COMPLETE/CONNECT_BSSID, observeMHP2Q023, transmit one heartbeat, collect4/4 terminal outcomes and finishOK/errno0; cumulative descriptors2 opened/2 close calls/2 confirmed closes. Immediate reconnect remains a known limitation; no minimum or universal delay has been established. This normal manual PRO evidence is separate from earlier all13 manual macOS CTests and sandbox12-suite/450,800-check normal/ASan+UBSan results that skipped real loopback. No new tests were run for this documentation update. Stage 4B.3 is CONDITIONALLY READY for a separately authorized shared-group peer discovery experiment; actual shared-peer/data-plane/native/gameplay compatibility remains unverified.

See [final manual validation](STAGE4B_PRO_EXPERIMENT.md#completed-control-plane-validation) and the [next experiment gate](STAGE4B_PRO_EXPERIMENT.md#next-experiment-gate); earlier sections retain their historical checkpoint results.


## Stage 4B.3 shared-peer acceptance prerequisites — not executed

Current `pro_probe.cpp` prints the initial active roster (MAC/IPv4/name/local) and subsequent SessionMembershipChange MAC/state lines, but does not require a specific remote peer for successful completion. Later event lines do not print complete updated peer details. Stage 4B.3 acceptance must therefore separately identify the expected owned remote peer and matching product/group/identity configuration, corroborate it with independent PPSSPP-side observations, and verify server isolation before execution. Treat historicalMHP2Q023 as a candidate and reconfirm its current presence and expected-peer association before using it; scan discovery is not shared-peer discovery. Use the [canonical experiment gate](STAGE4B_PRO_EXPERIMENT.md#next-experiment-gate) for provenance and manual success criteria. No implementation/test changes, test reruns or Stage 4B.3 networking are part of this audit; all historical counts and experimental/root-cause limitations remain preserved.
