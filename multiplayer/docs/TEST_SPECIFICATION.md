# Stage 3D specification for Stage 4A and later tests

**Final offline acceptance (December 2, 2026):** Stage 4C.3C is accepted offline after
independent review with zero Critical, High, Medium or Low findings. Operator-executed normal,
ASan/UBSan and TSan UDP loopback fixtures all passed after configuring the temporary loopback
alias. Earlier pending-review and environmental-blocker statements below are historical.
**Physical receive-only acceptance remains pending.** No bidirectional UDP activation is implied.


**Current native accounting coverage:** [Stage 4C.3C.1B](STAGE4C3C1B_RECEIVE_ACCOUNTING.md#deterministic-regression-coverage)
records transactional native-ledger invariants, staged/physical accounting, closed/pending polls,
controlled interleavings and diagnostic freshness/field-limit tests. Its [verification matrix](STAGE4C3C1B_RECEIVE_ACCOUNTING.md#final-verification)
separates runnable sanitizer suites, authorized TCP loopback and unavailable UDP alias coverage.
Independent 1C and full receive-only acceptance remain pending. Earlier counts and gates below
are retained as historical evidence.

**Current checkpoint:** [Stage 4B.4.3 offline lobby schema research](STAGE4B_LOBBY_SCHEMAS.md) is complete for the three observed keys (0x6101, 0x6402, 0x6003); no schema was activated. [Stage 4B.4.2 actual receive-only capture](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) is externally VERIFIED: 16 complete current-member PSP lobby datagrams, 1880 bytes, zero rejections, confirmed TCP/UDP closure. Stage 4B.4.1 receive diagnostics passed the user's manual macOS run (15/15 CTest entries, real TCP and UDP loopback included). [Stage 4B.3](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) control-plane discovery and departure remain VERIFIED. No outbound PDP, real PTP, translation delivery, native integration or gameplay is established. Earlier gates/results below describe their historical checkpoints.

**Historical Stage 4B.3.1 checkpoint: diagnostic implementation and offline verification complete.** Stage 4B.2 actual control-plane validation remains complete; Stage 4B.3.2 shared-peer execution is CONDITIONALLY READY only with separate authorization, independently reconfirmed peer/group and verified isolation. No live shared-peer experiment has run. See the [peer experiment guide](STAGE4B_PEER_EXPERIMENT.md); earlier checkpoint statements and counts below are historical.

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

At the Stage 4B.2 documentation audit, `pro_probe.cpp` printed the initial active roster (MAC/IPv4/name/local) and subsequent SessionMembershipChange MAC/state lines, but did not require a specific remote peer for successful completion. At that checkpoint, later event lines did not print complete updated peer details. Stage 4B.3.1 below supersedes those diagnostic limitations. Stage 4B.3 acceptance must therefore separately identify the expected owned remote peer and matching product/group/identity configuration, corroborate it with independent PPSSPP-side observations, and verify server isolation before execution. Treat historicalMHP2Q023 as a candidate and reconfirm its current presence and expected-peer association before using it; scan discovery is not shared-peer discovery. Use the [canonical experiment gate](STAGE4B_PRO_EXPERIMENT.md#next-experiment-gate) for provenance and manual success criteria. No implementation/test changes, test reruns or Stage 4B.3 networking are part of this audit; all historical counts and experimental/root-cause limitations remain preserved.

## Stage 4B.3.1 shared-peer diagnostic coverage

**Full-regression checkpoint — VERIFIED offline:** all12 runnable suites passed in both normal and installed ASan+UBSan builds: **451,070 reported checks**, including **706 probe checks** (270 more than the historical436). All13 CTests remain registered; real loopback was separately **SKIPPED** in both builds because binding127.0.0.1 was denied. Its fixture closed its one opened descriptor. No compiler warnings or sanitizer findings were reported.

**Final probe refinement — VERIFIED offline:** the subsequent probe-only review preserves a successful verification status when departure fails, reports departure-attempt state, and routes post-join snapshot/confirmation failures through best-effort departure. One additional scripted scenario covers successful verification followed by departure failure, which still requires a nonzero overall result. The final probe suite passes **714 checks** normally and under ASan+UBSan, with zero warnings/findings. Only this affected suite was rerun after the refinement; the other11 suites, their source dependencies and their tests are unchanged from the full pass above. No final full-suite rerun or real-socket sanitizer success is claimed. No actual PRO connection or shared-group experiment was run. Prior manual macOS/PPSSPP results and historical counts remain unchanged.

| Targeted area | Executed deterministic evidence |
|---|---|
| Configuration | Grouped opt-in arguments; canonical expected IPv4; valid unicast MAC; malformed/local identity, incomplete flags, source restrictions and zero observation reject before sockets; socket-free dry-run |
| Existing group | Missing/ambiguous current scan blocks CONNECT; exact duplicate scan rows deduplicate; scan/join BSSID mismatch fails and departs |
| Peer acceptance | Expected peer before/after BSSID; both identity fields in the same nonlocal entry; wrong MAC, wrong IPv4 and split-record matches reject; missing peer reaches bounded deadline |
| Observation | Complete initial/updated/final roster output; quotes/backslashes escaped, nonprintable nickname rejected by existing registry; duplicate peers; removal after discovery; combined addition/removal in one socket step retains transient history without shared success |
| Lifetime | Pure copied-state predicate rejects local/retiring/wrong-generation/inactive/stale connection/incarnation states; EOF invalidates current membership; second-cycle verification cannot inherit first-cycle success |
| Failure ownership | Cancellation both awaiting and after discovery; transport EOF; successful bounded departure after verification failure; departure send failure preserves primary verification timeout, or retains successful verification while overall departure fails; all admitted terminal outcomes and descriptor cleanup |
| Legacy/data plane | Existing exact default/two-cycle control-wire assertions retained; shared-mode wire contains only the same LOGIN/SCAN/CONNECT/DISCONNECT records for a short observation; existing heartbeat/reconnect/source tests retained; ControlSocket still owns fail-closed data I/O |

New stale-state tests exercise the tool's read-only predicate with copied state and real owner generation invalidation via scripted EOF/fresh cycles. Existing Session tests retain stale-tag filtering coverage; no impossible wire-generation fields or new core injection seam were invented. The fixture uses scripted syscall I/O only, not an installed server or reciprocal PPSSPP observation.

At the full-regression checkpoint the probe accounted for **68 opened /68 close calls /0 live /0 duplicate closes**. The final targeted probe suite accounts for **69 /69 /0 /0** in each configuration. Existing control-owner full-suite accounting remains **55 /55 /0 /0**; the denied real-loopback fixture remains **1 opened /1 closed /0 live**, without a new loopback attempt. These are separate fixture totals, not actual PRO runtime descriptors.

The [manual Stage 4B.3.2 guide](STAGE4B_PEER_EXPERIMENT.md) requires separate authorization, current expected peer/group verification, independent PPSSPP-side observations and verified server isolation. Matching MHNet's roster alone is not reciprocal discovery or game compatibility. Real socket sanitizers, actual shared-peer discovery, PDP/PTP and native/gameplay remain unverified.

## Stage 4B.3 externally verified closure

The user reports final manual macOS regression success: all13 pre-PDP CTests, including actual TCP loopback, passed in0.99 seconds. The [actual shared-group run](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) independently establishes reciprocal control discovery, game-facing peer enumeration, voluntary departure and cleanup. No unexpected remote disconnect, arbitrary reconnect, character visibility or game-data delivery is inferred. MHNet monotonic and PPSSPP log clocks remain separate; prior sanitizer skips and exact historical counts are preserved.

## Stage 4B.4.1 receive-only PDP coverage

**VERIFIED offline:** full normal and installed ASan+UBSan runs each pass **13 suites /451,266 reported checks**. All15 CTests remain registered. Both actual socket fixtures skip independently: TCP bind permission denied; UDP127.0.0.2 bind denied with errno1. Each denied receiver/fixture accounts for one opened and one confirmed closed descriptor; the UDP sender was never opened. No live PPSSPP/PRO connection or actual game traffic was attempted. No compiler warnings or sanitizer findings were reported.

The new scripted receive suite passes **91 checks** and the expanded probe suite **811 checks**, retaining all prior regressions. Tests use independent payload construction and the established syscall seam; no dependency/framework was added.

| Newly exercised behavior | Evidence |
|---|---|
| Configuration/gating | Explicit opt-in, confirmed offset0,127.0.0.2 source, shared mode and one cycle; unsupported offsets/invalid limits reject before sockets; socket-free dry-run; legacy run makes no UDP syscall |
| Bind/ownership | UDP opens before CONNECT; exclusive bind/configuration/effective-endpoint failures close once; source mismatch rejects without fallback; ambiguous close fails without retry |
| Reception/context | Individual datagram boundaries and exact hex; source endpoint preservation; shared resolver with nonlocal/current generation checks; unknown, removed, local and stale sources reject |
| Membership boundary | Pre-membership capture never accepts; queued data crossing join is conservatively rejected until empty; EOF/control failure, generation/control-incarnation invalidation and cancellation close the receiver |
| Bounds | Packet and raw-byte budgets, byte-clipped prefix, OS-truncation unknown-length flag, complete oversized raw capture without acceptance, observation-time closure |
| Inspection | Existing allowlisted PSP/native header and boundary checks; multiple records; invalid direction, truncated header/body, unsupported schema, body cap and sentinel errors; raw bytes remain independent of inspection |
| Probe integration | Accepted packet success; no accepted packet fails and departs; bind failure sends no CONNECT; control failure/cancel/UDP read failure cleanup, departure after a closed UDP error and explicit ambiguous-close failure; no UDP send interface or native/game delivery |

Probe scripted **TCP** accounting:77 opened /77 close calls /0 live /0 duplicate closes. Its seven UDP-enabled scripted scenarios each open and close one UDP resource: six confirm closure; one intentionally reports ambiguous closure and incomplete cleanup while still completing TCP departure; receiver tests separately verify exact-once closure, including one deliberately ambiguous-close failure rather than false confirmation. Existing control-owner scripted accounting remains55/55/0/0. Fixture counters describe simulated ownership, not actual PRO runtime descriptors.

The separately registered `mhnet.pdp_capture_loopback` sends only independently constructed synthetic fixture bytes between owned loopback endpoints, using an ephemeral same port on127.0.0.1 and127.0.0.2 with no reuse option. It is not a PPSSPP/game experiment. The current environment's denied bind means real recvmsg flags, same-port alias coexistence and actual UDP delivery remain unverified here. Manual fixture validation can use:

```sh
ctest --test-dir multiplayer/local/build/mhnet -R 'pdp_capture|control_socket' -V
```

The [Stage 4B.4.2 capture guide](STAGE4B_PDP_EXPERIMENT.md) separately requires explicit authorization, reconfirmed isolation/peers, verified installed direct mode and effective port/offset mapping. Captured datagrams, member resolution, structural inspection and decoded application semantics are distinct acceptance layers. Header framing does not validate complete bodies, prove delivery to either game or permit translation.

## Stage 4B.4.1 manual macOS validation and Stage 4B.4.2 actual capture

**VERIFIED, user-reported:** 15/15 CTest entries passed in 1.12 seconds on a normal macOS build, including the actual TCP and UDP loopback entries that the sandbox runs skipped at EPERM. **VERIFIED externally, logs re-verified offline:** Stage 4B.4.2 received 16 complete accepted datagrams (1880 bytes, zero rejected/incomplete/truncated/oversized) with confirmed UDP and TCP closure. Evidence is in [the PDP guide](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) and [the 4B.4.3 report](STAGE4B_LOBBY_SCHEMAS.md#packet-corpus-integrity). Stage 4B.4.3 changed no executable code, so the regression suites were not re-run. Corpus validation used the ignored `multiplayer/local/stage4b43/verify_corpus.py`, which checks bytes, hashes, order, timestamps, endpoints, inspector outcomes and duplicates.

## Stage 4B.5 experimental hall codec coverage

**VERIFIED offline (this macOS host, normal and ASan+UBSan builds):** 16/16 CTest entries pass, with zero compiler warnings and no sanitizer reports. The real TCP and UDP loopback entries were exercised in both builds.

The new `mhnet.hall_codec` adds 453 checks (after the final validation refinements: UTF-16 surrogates, non-finite coordinates, native→PSP type 14); all other suite counts are unchanged:
- identity 12,689; registry 264; room 686; lobby codec 6,379;
- PRO protocol 4,213; PRO control 831; PDP transport 758; PTP transport 3,162;
- session 2,939; integration 398,272;
- control socket 20,171; probe 811; PDP capture 91.

Real-corpus translation was run locally against both gitignored captures; the results are in [STAGE4B_LOBBY_SCHEMAS.md](STAGE4B_LOBBY_SCHEMAS.md#stage-4b5-experimental-implementation). Fixture verification, real-corpus codec consistency and actual game acceptance are separate layers. Only the first two are established.

## Stage 4B.6 PDP bridge coverage

**VERIFIED on this macOS host:** 18/18 CTest entries pass in both the normal and ASan+UBSan builds, with no warnings and no sanitizer reports. All earlier suite counts are unchanged.

| Suite | Kind | Result |
|---|---|---|
| `mhnet.pdp_bridge` | **Scripted syscall seam, no OS sockets** | 563 checks (after review refinements) |
| `mhnet.pdp_bridge_loopback` | **Actual UDP sockets** (127.0.0.2 bridge, 127.0.0.1 fixture) | Passes (≈50 checks; varies with poll iterations); 2 sockets opened, 2 confirmed closes, also under sanitizers |

**What the scripted suite covers:**
- the gate's default-off behaviour and the mismatch rejection;
- exact local binding on both ports, bind conflict (`EADDRINUSE`) and wrong bound address, each with confirmed closure;
- PSP → native delivery with source metadata;
- rejection of unknown, local, removed and wrong-port sources, OS truncation and oversize;
- gameplay drop;
- wrong local recipient, unsupported/guild-card rejection without raw fallback;
- broadcast fan-out with no local echo, unicast routing, unicast destination mismatch;
- partial broadcast failure reported per destination;
- would-block retry, cancellation, queue bounds;
- peer removal before transmission;
- invalidation closing sockets and stopping delivery;
- reopening with fresh descriptors.

Added by the review refinements:
- null, oversized, truncated-header and invalid-length inputs before any dereference;
- outbound and inbound routing for all-broadcast, all-local, mixed broadcast/local, foreign, and mixed local/foreign datagrams;
- sustained submit/pump without draining, with backpressure and later drain;
- invalid completion capacity;
- ambiguous close (`closure_uncertain`, no retry, no reopen), ambiguous close during partial open;
- socket receive failure leading to degraded, close and reopen;
- close with pending sends (cancelled results with metadata);
- invalidation (an unhealthy pump, one invalid-state result);
- a perpetually would-block send reaching its timeout without transmission;
- a generation change through leave.

**What the loopback test covers:** real PSP → native receive and translation, gameplay drop on 20001, native → PSP translation and real transmission, unsupported inbound rejection, and confirmed cleanup. It exits 77 (skip) when loopback binding is unavailable, for example in a restricted sandbox or when port 10000 is held by another process. The bridge was not re-run against the gitignored real corpora, because it calls the same codec entry points already validated in Stage 4B.5.

## Stage 4B.6.1 active hall diagnostic coverage

**VERIFIED on this macOS host:** 19/19 CTest entries pass in both the normal and ASan+UBSan (Debug) builds, with no compiler warnings and no sanitizer reports. Earlier suite counts are unchanged except `mhnet.pro_probe`.

| Suite | Kind | Result |
|---|---|---|
| `mhnet.pro_probe` | **Scripted ControlSocket and PDP syscall seams, no OS sockets**; SYNTHETIC peer fixtures (`tests/hall_probe_fixture.hpp`) | 1,666 checks (was 811) |
| `mhnet.hall_probe_loopback` (new) | **Actual TCP and UDP sockets**: fake PRO listener on 127.0.0.1 (ephemeral), bridge on 127.0.0.2:10000/20001, scripted PSP endpoint on 127.0.0.1:10000 | Passes (≈130 checks; varies with poll iterations); `accepted_response`, 1 announcement + 1 departure byte-exact, UDP 2/2 and TCP 1/1 confirmed closes, also under sanitizers. Skip code 77 if binding is unavailable |

**What the scripted suite adds:**
- every required opt-in, incomplete and invalid configurations, conflicts with receive-only capture, and stray hall options in other modes;
- the participant-record blocker message;
- data-plane isolation: the default `ControlSocket` exposes no Session, and the legacy, shared and `--pdp-receive` modes open no bridge socket and send no UDP;
- construction: exact field values, codec translation 242→206 and 34→24, PSP→native round trip, tampered and invalid inputs;
- hunter-data template (synthetic, invented values): length, builder gap, all-zero rejection, empty-armor-slot count, bounded file loading, mutual exclusion with the zero acknowledgement, copying of 0x00–0x70 only, and an end-to-end run whose transmitted announcement differs from the zero form only in 0x00–0x70;
- continuous one-expected-peer restriction: an unexpected peer arriving after gate approval but before the physical send (pending announcement cancelled, nothing sent, `membership_change=before_announcement`), and during the response window (no departure, `after_announcement`);
- 20 end-to-end scenarios: accepted, hall full, silence with two copies 250 ms apart, wrong recipient, unknown source, unrelated traffic, reply before announcement, acceptance after copy 2, peer removal after transmission, session invalidation, send failure, cancellation, uncertain UDP close, two peers (gate abort), bind failure, single-copy mode, receive-budget exhaustion, conflicting statuses.

**Invariants asserted in every scenario:**
- only 0x6201 and 0x6205 leave, each byte-identical to an independently built PSP datagram, to the expected peer's IPv4:10000;
- at most 2 announcements and 1 departure; never 0x6101, 0x6402 or 0x6404;
- departure exactly when an announcement may have reached the game and the transport is still valid;
- all UDP and TCP descriptors closed and terminal counts reconciled;
- the report verdict printed.

`multiplayer/tools/test_extract_hunter_template.py` (Python `unittest`, 7 cases) checks that template output stays inside the real `multiplayer/local/`: parent traversal, outside paths, the root itself, a symlinked directory, symlinked files and dangling links are rejected.

These are synthetic and isolated results. Game acceptance of the announcement is not established.

## Stage 4B.6.3A visibility mode coverage

**VERIFIED on this macOS host:** 19/19 CTest entries pass in both the normal and ASan+UBSan builds, with no compiler warnings and no sanitizer reports. Only `mhnet.pro_probe` and `mhnet.hall_probe_loopback` changed.

| Suite | Kind | Result |
|---|---|---|
| `mhnet.pro_probe` | Scripted seams, SYNTHETIC template, pose and peer messages | 2,561 checks (was 1,666) |
| `mhnet.hall_probe_loopback` | Actual TCP and UDP sockets; announcement-only run, then visibility run (1 s window) | Passes (≈2,600–2,800 checks; varies with poll iterations), also under sanitizers |

**Coverage:**
- separate visibility authorization and option bounds;
- the announcement-only allowlist (status 2 not permitted) and exact per-kind caps (total 20);
- sequencer progression (1, 207, 231, 255, 441);
- pose-template validation (size, ±inf, NaN, all-zero) and builders;
- 17 visibility scenarios (listed in the [diagnostic spec](STAGE4B_HALL_DIAGNOSTIC.md#verification-synthetic-isolated)), including late hall-full responses, per-kind send failures with `partial` outcomes, and control loss during the grace;
- stationary-profile pose rejection (0xA–0xD), and 9 synthetic pose-extractor cases (`multiplayer/tools/test_extract_pose_template.py`);
- exact outbound bytes against independently built PSP datagrams, in send order, with prefix and transaction progression (including failed attempts);
- presence scheduling, the join hold, status 1 directly after 0x6205, and the 500 ms grace before PRO socket closure;
- wrong-sender and wrong-recipient type-14 rejection, early, late and unanswered requests;
- membership changes during visibility and during the grace;
- reserved departure capacity after a status-2 send failure;
- confirmed resource closure.

Existing 4B.6.1 scenarios now include the grace and pass unchanged otherwise. The template extractor checks (7) still pass.

These are synthetic results. Rendered hunter visibility needs a live run with operator confirmation.

## Stage 4B.6.4A movement mode coverage

**VERIFIED on this macOS host:** 19/19 CTest entries pass in both the normal and ASan+UBSan builds, with no warnings and no sanitizer reports.

| Suite | Kind | Result |
|---|---|---|
| `mhnet.pro_probe` | Scripted seams; SYNTHETIC template, pose, path and peer messages | 3,282 checks (was 2,561) |
| `mhnet.hall_probe_loopback` | Actual sockets: announcement-only, visibility (1 s) and movement (5 s) runs | Passes (≈7,200–7,600 checks; varies with polling), also under sanitizers |
| `multiplayer/tools/test_extract_movement_template.py` | Python `unittest`, SYNTHETIC packets | 16 cases |

Coverage is listed in the [diagnostic spec](STAGE4B_HALL_DIAGNOSTIC.md#verification-synthetic-isolated-1). The pose (9) and hunter (7) extractor checks still pass.

These are synthetic results; visual movement needs a recorded live run with operator confirmation.
