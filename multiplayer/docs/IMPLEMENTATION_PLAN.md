# Stage 3D implementation readiness and bounded next steps

**Final offline acceptance (December 2, 2026):** Stage 4C.3C is accepted offline after
independent review with zero Critical, High, Medium or Low findings. Operator-executed normal,
ASan/UBSan and TSan UDP loopback fixtures all passed after configuring the temporary loopback
alias. Earlier pending-review and environmental-blocker statements below are historical.
**Physical receive-only acceptance remains pending.** No bidirectional UDP activation is implied.


**Current native follow-up:** [1A synchronization is accepted](STAGE4C3C1A_UDP_LIFETIME_SYNC.md#final-independent-acceptance);
[1B receive accounting and diagnostics](STAGE4C3C1B_RECEIVE_ACCOUNTING.md) are implemented and
await independent 1C review. No further networking activation is authorized by these records.
Unavailable UDP loopback coverage and physical receive-only validation remain outstanding;
earlier implementation gates and deferred-work notices below preserve their historical scope.

**Current checkpoint:** [Stage 4B.4.3 offline lobby schema research](STAGE4B_LOBBY_SCHEMAS.md) is complete for the three observed keys (0x6101, 0x6402, 0x6003); no schema was activated. [Stage 4B.4.2 actual receive-only capture](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) is externally VERIFIED: 16 complete current-member PSP lobby datagrams, 1880 bytes, zero rejections, confirmed TCP/UDP closure. Stage 4B.4.1 receive diagnostics passed the user's manual macOS run (15/15 CTest entries, real TCP and UDP loopback included). [Stage 4B.3](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) control-plane discovery and departure remain VERIFIED. No outbound PDP, real PTP, translation delivery, native integration or gameplay is established. Earlier gates/results below describe their historical checkpoints.

**Historical Stage 4B.3.1 checkpoint: diagnostic implementation and offline verification complete.** Stage 4B.2 actual control-plane validation remains complete; Stage 4B.3.2 shared-peer execution is CONDITIONALLY READY only with separate authorization, independently reconfirmed peer/group and verified isolation. No live shared-peer experiment has run. See the [peer experiment guide](STAGE4B_PEER_EXPERIMENT.md); earlier checkpoint statements and counts below are historical.

**Overall readiness: CONDITIONALLY READY for a standalone Stage 4A prototype.** The offline contract is specific enough to implement without another broad static audit. It is **not ready for complete native/PSP Gathering Hall or quest integration**: descriptor/minidata conversion, roster authority and native runtime state contracts remain blocking gates. Stage 3D implements nothing and performs no live networking.

## Evidence-backed minimum scope

1. Pure deterministic MAC↔canonical peer alias conversion plus membership/generation registry, exact Q/A group formatter and explicit room selection. This does not require a reversible mapping from old HR/code groups to PSP rooms.
2. Bounded bidirectional lobby header codec with an initial **17-row allowlist**:14 proved empty bodies and3 proved identity grammars. Preserve BE32 prefix, transaction/status, repeat/opaque/sentinel fields; canonicalize only the proved ignored PSP identity tail2.
3. Pinned direct-LAN PRO control parser/state, PDP datagrams and PTP stream/handle management, with fake transport/clock tests before any socket experiment. Keep native slot semantics outside core.
4. Common six-byte gameplay framing and four anonymous protocol-control bodies as synthetic fixtures; preserve game-supplied indices. Do not call unknown quest/movement bytes compatible.
5. Session coordinator, symbolic errors and bounded diagnostics with explicit readiness layers. Platform-neutral GUI values/events only; no GUI implementation, native hook, production integration or optional Matching/GameMode subsystem.

[Architecture](MHNET_ARCHITECTURE.md), [interface](MHNET_INTERFACE.md), [transport](TRANSPORT_ADAPTATION.md) and [acceptance tests](TEST_SPECIFICATION.md) supply operation/ownership/failure contracts. Existing repository tools and test infrastructure should be used; no new dependency is required by this specification.

## Lobby coverage and unsupported messages

The [38-row matrix](../analysis/protocol/LOBBY_MESSAGE_MATRIX.md) totals **14 HEADER_ONLY,3 HEADER_AND_BODY,3 SPECIAL_HANDLING,18 UNKNOWN**. Safe unchanged bodies are exactly the 14 empty-body rows 0/1/2/3/7/13/14/16/18/19/21/29/31/37. Identity-only rows 22/24/27 change body width/length as well as the header. Roster rows 20/23/32 require identity, descriptor/minidata and participant-state handling; they are not initial supported schemas.

Unknown rows 4/5/6/8/9/10/11/12/15/17/25/26/28/30/33/34/35/36 remain rejected. Among them,0x6402/0x6404 descriptor exchange and variable minidata are material entry/discovery gates; scalar writer equality does not settle semantics. Ordinary constructors9/11/25/33 were not recovered; all 38 receiver addresses are documented. Do not expand support based only on a matching table or permissive original reader.

## Questions answered and remaining blockers

| Question | Current answer / consequence |
|---|---|
| Is a limited lobby translator sufficient for currently understood operations? | Sufficient for the specified17 isolated row grammars under supplied registry/session preconditions; **not established as sufficient for room entry, full participant synchronization or shared hall operation** |
| Which bodies are safe unchanged? | Only the 14 empty bodies in the initial lobby allowlist. Three identity-bearing rows need body conversion. Matched scalar shapes remain unsupported until their session meaning is sufficient |
| Which gameplay records support unchanged forwarding? | Anonymous inner controls `04 00 01 ff`, `05 00 02 ff XX`, `04 00 03 ff`, `04 00 04 ff`, with exact lengths and coherent participant/session state. No concrete quest or movement body is established as universally unchanged-safe |
| What prevents full implementation? | Descriptor/minidata field schemas (including changed size offsets/strides), required roster/authority/index invariants, unsupported required messages, native ABI/lifecycle/status and remaining identity consumer coverage |
| What can runtime evidence resolve? | Actual operation-to-message correlation, participant assignment/join/removal ordering, sequence reset, native callback threads/status/timing/capacities, room labels/family meanings and necessary descriptor fields; use bounded traces, then only targeted schema analysis |
| Can Stage 4A begin without broad static analysis? | **Yes**, for offline allowlisted codec/identity/explicit room/control parser/fake transport/session tests, once implementation is requested. Live PPSSPP/native stages have separate prerequisites |

Deterministic encoding and group syntax are READY as proposed standalone values. Known-schema codec and core transport/lifecycle are CONDITIONALLY READY subject to their explicit tests. Real native hall/gameplay integration remains BLOCKED by the named contracts, not by a need to audit the whole executable.

## Implementation sequence and review boundaries

| Boundary | Concrete reviewable result | Gate before proceeding |
|---|---|---|
| A. Offline values and codec | Pure identity/group functions, complete-row schemas, fixture/negative tests, capability report | No undocumented pass-through or invented parser semantics; all documented vectors and bounds pass |
| B. Offline transport/session | Control parser, fake PDP/PTP, generation/ownership/error tests and diagnostic traces | Short-I/O, stale events, cancellation and cleanup pass; no game process or live service required |
| C. Controlled local network | Explicitly configured standalone client plus server/PPSSPP test endpoint | Separate authorization; complete milestones3..5 with independent peer observations |
| D. Required title schemas | Small paired captures/targeted consumers for descriptor/minidata and roster messages needed by selected hall flow | Define supported state transition/authority/index policy before enabling those rows; no blind struct copy |
| E. Native integration design | Exact ABI bridge, compatible room descriptor/task state, safe input identity and complete caller coverage | Runtime verification of blockers below; a separate approved hook/build plan is needed |
| F. Actual title interoperability | Shared hall, then bounded quest/gameplay scenarios | Milestones7/8; document scope and failures, never promote transport success to game success |

No language/framework or binary-patching strategy is mandated prematurely. Preserve production patches and installation behavior when integration is later scoped; raw binaries/projects remain ignored. No commit/push or branch change is part of Stage 3D.

## Native runtime entry prerequisites

- **Lobi/UI:** preserve the validated Phase15-A workaround. The common research input still contains the original `addSubview:` call at 0x1003DF09C; it must not be launched as though already safe. Historical crash prevention did not restore multiplayer, and complete social/UI thread safety is not proven.
- **Authentication:** native reset/start/poll0x100456A24/6980/69B4 is distinct from PRO login and matchmaking. Supply deliberate backend-availability/pending/failure semantics only after observing consumed game states; do not fake unconditional authentication success.
- **Network facade coverage:** data, local aliases, roster, four slots and lifecycle/group/status services must form a coherent replacement. No synthetic alias may escape into an unreplaced GameKit string-target send or stale delegate callback.
- **Game transitions:** native descriptor/count/family and lobby completion/error states remain necessary even if backend room selection is explicit. PRO BSSID is not a substitute for game-level participant synchronization.
- **Runtime safety/semantics:** verify caller register/length side effects, expanded packet capacities, connection handle ownership, callback executor, generation/reset behavior and participant authority. Determine current platform/signing/local-network requirements during that separately scoped integration step.

The known crash, current GameKit error and application-level compatibility are independent problems. Nothing here diagnoses remote-service shutdown, removes Lobi/account gates globally or claims interoperability.

## Stage 4A.1 implemented checkpoint

The [standalone foundation](../mhnet/README.md) now implements C++17 fixed-width values, canonical unicast/broadcast identity conversion, a single-owner membership/generation registry and explicit product/group formatting/parsing. It uses isolated CMake/CTest under `multiplayer/mhnet/`; outputs stay in ignored `multiplayer/local/build/mhnet/`. No tool/dependency or PPSSPP implementation was imported.

The macOS toolchain configured/built successfully with zero compiler warnings. All 3 deterministic CTest suites passed (identity 12,689 / registry 264 / room 686 checks), using synthetic fixtures without game code. Bounds are four active peers including self and three retiring references; explicit release or leave/reset handles the retiring limit. Registry-local removal does not claim transport closure, queue cleanup or event delivery.

Only this foundation checkpoint is complete. Lobby codec, control parser/client, fake/live transports, PDP/PTP, workers, native ABI/hooks, GUI and game synchronization remain deferred. The historical readiness assessment above is preserved; completing values/registry/room tests does not complete milestone 1's lobby codec or authorize automatic continuation.

## Stage 4A.2 implemented checkpoint

The [standalone codec](../mhnet/README.md#stage-4a2-codec-interface-and-implemented-policy) implements exactly 17 approved lobby grammars bidirectionally:14 empty bodies and identity rows 22/24/27. All 21 other rows reject. Complete record/datagram operations preserve sequence/header fields, validate exact widths/lengths/counts and canonicalize PSP auxiliary bytes. Output is staged, body/payload limits are 768/8,192 bytes, and the registry is read-only.

The bounded synthetic fragment harness isolates source/direction/generation and specifies error/EOF/reset behavior. Default source is remote; local sources require opt-in. Retiring references require exact caller-attested key/slot/MAC permits because full source-self/removal semantics are unresolved. No permit broadens active routing or the allowlist. These are explicit adapter policies, not original title behavior.

All 4 suites passed normally and under installed ASan+UBSan: foundation 13,639 plus codec 6,379 checks (20,018 total), zero compiler warnings or sanitizer findings. Golden row 22 matches 34/52 bytes; row 28 stays structural-only and rejects in production. Allocation failure, malformed/unsupported combinations, maximum expansion and fragmentation tests pass. Existing foundation behavior is unchanged; codec status values were appended.

This completes the scoped codec checkpoint, not all wider milestone 1 work or game compatibility. PRO control, transport/lifecycle, gameplay forwarding, descriptor/minidata reconstruction, native hooks and GUI remain deferred. Full-hall schemas and native/session/authority runtime gates remain unresolved. Do not continue automatically into PRO implementation.

## Stage 4A.3 offline PRO control implemented checkpoint

The [wire and lifecycle contract](../mhnet/README.md#stage-4a3-pro-wire-interface) is implemented independently in C++17: six C2S packed encoders, six typed S2C decoders, a bounded incremental parser and synchronous `ProControl` fake-I/O/clock model. Pinned PPSSPP/aemu layouts and peer-before-BSSID ordering were verified locally; no source/dependency was imported. Existing identity, room, registry and lobby codec behavior/tests are unchanged; six new symbolic statuses are appended.

**PROPOSED policies:** parser feeds are at most 4,096 bytes / 64 records, with at most 192 incomplete bytes retained. Outbound owned buffers are at most 1,024 bytes / 16 records; event and distinct scan limits are 128 / 64. Two event slots reserve terminal outcome/membership invalidation. Feed publication is transactional; control backpressure consumes no input and supports exact retry. Scan results publish only on completion, exact raw group/BSSID duplicates coalesce, and unsupported groups remain observations. Membership events carry local connection/join/generation tags for the existing registry; DISCONNECT requires unique IPv4 resolution. No participant indices or BSSID leadership are inferred.

LOGIN fully written is a local outcome, not an ACK; valid SCAN_COMPLETE establishes responsiveness, and a valid join-context BSSID establishes only backend membership. Leave has no ACK and PING has no pong. Partial-write receipts include offsets, retaining suffixes without interleaving. The fake clock schedules one heartbeat every 2,000 ms after full write and enforces configurable 5,000 ms login/write/scan/join deadlines. These differ from server timeouts. Cancel/leave/failure requires closing/discarding the old stream and an explicit reset before a new connection; local generations cannot identify late untagged responses.

**VERIFIED:** normal and ASan+UBSan builds pass all 6 CTest suites, **25,062 checks** (20,018 unchanged + 4,213 protocol + 831 control), zero compiler warnings/sanitizer findings. Coverage includes all splits/partial EOFs, golden layouts, all 48 rooms, partial/no-progress writes, stale events, scan/join/leave/deadline behavior, transactional failures, bounded quotas and fake-consumer registry admission. New allocation-failure branches were reviewed without dedicated injection; existing codec injection remains intact. Generated outputs remain ignored.

Stage 4A.3 is complete **offline only**. No sockets, live PRO registration, PPSSPP/native game process, PDP/PTP, gameplay forwarding, production or GUI changes exist in this checkpoint. Full session coordination remains Stage 4A.5; missing title schemas/native runtime gates remain. Stop before Stage 4A.4; further work requires its own scope.

## Stage 4A.4 simulated transport implemented checkpoint

The [transport interface and ownership contract](../mhnet/README.md#stage-4a4-simulated-transport-interface) now implements independently authored offline PDP/PTP on a deterministic I/O seam. PDP shares one generation-scoped endpoint per explicit port 10000/20001 with unique refcounted owners, atomically snapshots/stages broadcast fan-out, resolves active IPv4/MAC routes and preserves datagrams/metadata on TOO_SMALL. Explicit local delivery bypasses the backend; zero-byte backend records require an explicit receive policy. PTP separates allocated/connecting/connected/listening/accepted resources, owns ordered partial-write offsets and receive bytes, and accepts only valid current-member endpoints. Game-supplied reliable-port indices are preserved; there is no wire handshake or extra framing.

**PROPOSED implemented limits:** PDP payload 8,192 bytes, per-endpoint queues 32,768 bytes/16 records, aggregate 65,536 bytes/32 records, 16 owners and 64 completion credits. PTP defaults to 8 handles, 0x2000 outbound/8,192 receive bytes per connection, 16 writes per connection/64 globally and 128 completion credits. Bounds are configurable within documented ceilings. Five-second connect/accept/write deadlines use injected time, separate from game inactivity 20/60 code units. Each admission reserves terminal storage; reset/close invalidates resources before release, purges pending bytes and emits at most one outcome. EOF drains queued receive bytes before DISCONNECTED; fatal/reset paths purge them. Registry synchronization handles peer removal/generation invalidation without another roster; the future coordinator must orchestrate these calls before retiring-identity release.

The separate gameplay diagnostic framer validates 6..255-byte totals, the 0x10 four-byte-vector requirement, fragments/coalescing/EOF and generation/connection/source isolation. It makes no quest/body compatibility claim. A test-only native four-slot model consumes/replaces the listener after accept while preserving its slot and atomic peer/port outputs; core accepted handles remain independent. Neither component implements a native ABI hook or generic gameplay path.

**VERIFIED:** all **8/8 CTest suites / 28,982 checks** pass normally and under installed ASan+UBSan (25,062 unchanged + PDP 758 + PTP/framer/model 3,162), with zero compiler warnings/sanitizer findings. Fake-resource histories end with zero live resources and exactly one close each. Targeted allocation countdowns exercise fan-out, send/receive/drain staging and diagnostics; other allocation paths and lifetime exhaustion were reviewed, not exhaustively injected. Generated outputs remain ignored. Existing foundation, lobby and PRO implementations/tests are unchanged; six symbolic statuses were appended only.

Stage 4A.4 is complete **offline only**; no live networking/registration, server, emulator/game execution, proprietary artifact modification, production/GUI/dependency change, branch change, commit or push occurred. Additional shared value/seam/framer files keep responsibilities narrow; no scope deviations. The coordinator, live backend, native readiness/ABI and unsupported title-schema/authority gates remain deferred. Stop before Stage 4A.5.

## Stage 4A.5 offline session implemented checkpoint

The [session coordinator](../mhnet/README.md#stage-4a5-offline-session-coordinator) now composes validated configuration, the sole registry, existing PRO/PDP/PTP, the 17-schema lobby codec, a synthetic lobby harness and diagnostic gameplay framing. Registry lifetime exceeds reference consumers; injected I/O outlives the session. No mutable component reference escapes. Minimal read-only configuration accessors expose existing validators without simulating startup; no existing behavior, status ordinal or test was changed.

**PROPOSED implemented policy:** pre-BSSID CONNECT entries are provisional and hidden from public data/roster access. Only matching BSSID plus successful join outcome opens backend membership. Effective coordinator status is separate from the original PRO result, so identity conflicts cannot publish a successful join. Removal synchronizes transport resources before copied roster publication; retry stages prevent duplicate mutation/publication on allocation failure. Retiring references last until generation end; no automatic codec permits or title removal semantics are invented.

Layered snapshots distinguish control progress, backend membership, explicit synthetic transport readiness and permanently unavailable game synchronization. Raw fixture sends/framing require an explicit configuration opt-in. Lobby translation is explicit: outbound converts before atomic admission; inbound uses verified transport metadata and reports whether dequeue consumed a rejected datagram. Native slots remain test-only. Cleanup gates public access before registry invalidation/resource release, clears queued/framing state and retains outcomes. Reset requires an explicit owner attestation that old control transport/input/completions were discarded.

Bounded central events (default128, ceiling256) preserve source outcomes with retryable batch cursors; diagnostics (default64, ceiling128) may overwrite history with visible drops. Diagnostic sequences, PRO write records/operations, control connections and data generations/incarnations are distinguished. Public snapshots are copied, source/result allocations are retryable, and terminal history never shares the lossy diagnostic ring. Existing resource/deadline limits apply. No live I/O, callback or worker is added.

**VERIFIED:** the baseline matched 28,982 checks/8 suites at `07ae9ea`. Final normal and ASan+UBSan builds pass **9 suites / 31,921 checks**, including **2,939 session checks**, zero compiler warnings/sanitizer findings. Tests cover membership interleavings, data ownership, both codec directions, rejected admissions, diagnostic metadata, backpressure, explicit closure, allocation retries and exact-once cleanup. Exhaustive allocator faults, uint64 lifetime exhaustion and other platforms remain untested and documented.

**All implemented components now participate in one offline session lifecycle.** Real networking, native authentication/ABI/readiness, unsupported descriptor/minidata/roster schemas and participant authority remain separate gates. No production/GUI/dependency/license change, proprietary execution/modification, branch change, commit or push occurred. Stage 4A.5 is complete; stop before the larger Stage 4A.6 combined integration harness.

## Stage 4A.6 offline integration completed

The [test-only integration harness](../mhnet/README.md#stage-4a6-integration-harness) drives public Session APIs for independent native-side sessions plus a synthetic PSP peer and scripted PRO fixture. Expected control/lobby/gameplay bytes are constructed independently; real pending PDP bytes and reported PTP prefixes traverse the virtual network. All17 supported lobby schemas pass both directions, all21 rejections remain enforced, and provisional/game-readiness distinctions remain intact. No second production implementation or extra wire framing was introduced.

Seven scenario groups use three deterministic schedules with A/C replay comparisons:27 primary/replay +36 boundary executions =63. They cover two/three/four participants, explicit index/port plans, both transports, leave/cancel/reconnect/EOF/deadlines, bounded pressure, selected allocation retries and ownership. End-of-scenario accounting requires one close per resource, no live resources/pending data deliveries, exactly one result per admitted token and no invalidated framing bytes. The harness bounds its own queues/histories/loops and reports failing schedule/step.

**VERIFIED:** preflight matched clean `b43fe35`, nine suites31,921 checks. Final normal and ASan+UBSan builds pass **10/10 suites /430,193 checks** (prior31,921 unchanged + integration398,272), zero compiler warnings/final sanitizer findings. A stale queue reference in the new harness was fixed after ASan detection; no production-core defect, behavior/status/schema change or old assertion modification was needed. Only the CTest suite list changes outside tests/docs.

The initial offline Stage 4A scope is complete. [Stage 4B readiness](STAGE4B_READINESS.md) is **CONDITIONALLY READY** for separately authorized standalone real-I/O implementation and local experiments. A real control/data owner, accepted-descriptor staging, bounded read/receipt queues, platform errors/binding/truncation and actual closure must be implemented before connecting. Full title lobby/native/hall/quest gates remain BLOCKED by required schemas, authority and runtime evidence. The scripted fixture does not prove server availability, OS behavior, real in-flight UDP lifetime or actual PSP/native acceptance. No live networking, proprietary loading/execution, production/GUI/dependency change, branch change, commit or push occurred. Stop after Stage 4A.6; do not start Stage 4B.


## Stage 4B.1 complete; Stage 4B.2 conditionally ready

The separate POSIX control owner and independent loopback fixture are implemented; deterministic tests verify exact bytes, bounded retained input/receipts, first-loss preservation and close/reset/reused-descriptor behavior. The narrow core addition is an allocation-free deferred EOF/error handoff, required when ordinary loss admission is backpressured. The fixture timing/drain correction preserves exact comparisons and expected bytes; the historical macOS failure was consistent with the independently reproduced timing defect, but its exact byte discrepancy was not captured.

**VERIFIED manually outside the sandbox, normal macOS build:** scripted control19,765 checks,44 descriptors opened/closed with zero live/duplicate closes; real loopback947 checks,15 fixture descriptors opened/closed; both suites pass and all20 repeated loopback executions pass. Initial loopback duration was0.05s. Prior sandbox ASan+UBSan verification passed11 suites /449,958 checks without warnings/findings but skipped real loopback at EPERM bind. These are separate evidence sets, not a sanitized real-loopback pass; the430,193 original checks and initial checkpoint results remain preserved.

**Stage 4B.1 is COMPLETE. Stage 4B.2 is CONDITIONALLY READY**, subject to explicit authorization and identification of an owned local PRO server with recorded build/configuration and numeric endpoint. Current endpoints remain127.0.0.1-only. No non-loopback networking, actual PRO registration, implementation changes or Stage 4B.2 work are part of this documentation update. Real data transports and title/native interoperability remain deferred.

See [Stage 4B control I/O](STAGE4B_CONTROL_IO.md) for the actual interface, historical and current results, resource accounting and evidence limits.


## Stage 4B.2 diagnostic preparation complete

A standalone CLI reuses unchanged ControlSocket/Session with validated127.0.0.1-only options, explicit execution opt-in, safe help/dry-run, finite monotonic waits, LOGIN/SCAN/join/BSSID/heartbeat/leave progression and terminal/descriptor cleanup. Empty scans do not prevent a valid join; a second cycle is explicit and fresh. No second parser/registry/socket owner or core change is introduced. The user identified an owned PPSSPP1.20.4 installation and IPv4 wildcard27312 listener; actual connection is still withheld. Record isolation/build/protocol/log evidence and obtain explicit execution authorization before the documented manual command. Normal/ASan+UBSan results:12 passing suites /450,190 reported checks,232 new probe checks, no final warnings/findings; real loopback skipped at EPERM, not sanitized live verification. Existing tests and Stage 4B.1 manual evidence are preserved. No actual registration or later-stage implementation is claimed.

See [Stage 4B PRO experiment](STAGE4B_PRO_EXPERIMENT.md) for exact build/dry-run/manual commands, observed server identity, acceptance criteria and evidence limits.


## Stage 4B.2 explicit loopback source binding

Expose optional `--source-ip` through existing ControlSocketOptions/source bind, accepting only127.0.0.1/127.0.0.2 with ephemeral port0; destination remains exactly127.0.0.1. Verify getsockname before Session establishment, report requested/observed sources and reject mismatches without fallback. Retain errno and exact-once cleanup. The user-reported initial PRO reset and existing PPSSPP connection motivate a duplicate-IP hypothesis, not a confirmed cause; manual alias binds succeeded. Source implementation/verification is complete; the next PRO attempt remains manual, with no interface/server/wire/data-plane changes from Codex.

See [explicit-source evidence and manual command](STAGE4B_PRO_EXPERIMENT.md#explicit-loopback-source-binding-follow-up).


## Stage 4B.2 targeted reconnect timing refinement

The user reports real control-registration successes, an immediate same-process second-cycle reset and successful separate one-second-spaced processes. Pinned source admits new streams before processing existing EOF and separates leave from registration logout, but its16-user duplicate-IP cap differs from the reported installed-server behavior. Root cause is not conclusive. Add only probe-level `--reconnect-delay-ms`0..30000 (default0), after successful closure/drain/reset and before the next explicitly requested cycle, with finite monotonic/cancellation-aware waits and actual timing output. No further networking-core change or automatic retry is introduced. Implementation and deterministic verification complete; delayed actual PRO execution remains manual.

See [reconnection evidence and exact manual command](STAGE4B_PRO_EXPERIMENT.md#reconnection-timing-investigation).


## Stage 4B.2 control-plane completion and Stage 4B.3 gate

Stage 4B.2 is COMPLETE within the diagnostic control-plane scope. The user reports successful two-cycle same-process execution against owned PPSSPP1.20.4 using127.0.0.2 →127.0.0.1:27312, ULUS10391/MHP2Q000 and1000ms reconnect delay. Actual wait and observed inter-cycle interval were both1000ms; source ports59247/59254, valid scan/BSSID responses, MHP2Q023 scan observation, one heartbeat and4/4 terminal outcomes per cycle, bothOK/errno0 and2 opened/2 close calls/2 confirmed closes. Immediate reconnect remains a known failure;1000ms is a tested local policy, not a universal protocol requirement. The timing hypothesis is strengthened but the rejection mechanism remains unproven. Stage 4B.3 is CONDITIONALLY READY for separately authorized shared-group peer discovery only; native/data-plane/gameplay gates remain. No implementation, test rerun, networking, commit or push is part of this update.

See [final manual validation](STAGE4B_PRO_EXPERIMENT.md#completed-control-plane-validation) and the [next experiment gate](STAGE4B_PRO_EXPERIMENT.md#next-experiment-gate); earlier sections retain their historical checkpoint results.

## Stage 4B.3.1 complete; separate Stage 4B.3.2 gate

Reuse the existing PRO/registry/Session/socket pipeline. Implemented only tool-level grouped expected-peer arguments, current exact-group scan/BSSID safeguards, current-generation same-record identity checks, bounded arrival plus observation windows, complete initial/event/final roster diagnostics and separate failure/departure/cleanup outcomes. Legacy wire/progression, source/destination limits, reconnect delay and the fail-closed data plane remain intact. No networking-core defect or API change was required.

Offline tests and documentation verification are recorded in the [test specification](TEST_SPECIFICATION.md#stage-4b31-shared-peer-diagnostic-coverage). Next: obtain separate live-experiment authorization after independently reconfirming installed PPSSPP version, owned peer/MAC/IP/group and server isolation; capture independent PPSSPP-side observations under the [peer guide](STAGE4B_PEER_EXPERIMENT.md). No data-plane, native/GUI or gameplay implementation is authorized by this checkpoint.

## Stage 4B.3 closure and Stage 4B.4.1 receive-only preparation

[External evidence](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) closes reciprocal control discovery, game-facing enumeration and voluntary departure/cleanup. Preserve immediate-reconnect uncertainty and earlier counts. The next bounded implementation is a separate diagnostic UDP receive owner, not a real Session data backend: source127.0.0.2, configured lobby destination under explicitly confirmed offset0, before-CONNECT bind, generation-aware source resolution and conservative roster-boundary draining, raw hex plus read-only allowlisted header inspection, explicit budgets and complete descriptor cleanup. No UDP send/PTP/native path is enabled.

Offline implementation and [verification](TEST_SPECIFICATION.md#stage-4b41-receive-only-pdp-coverage) complete. Stage 4B.4.2 actual packet capture remains separately authorized with [installed-setting/port prerequisites](STAGE4B_PDP_EXPERIMENT.md); API send lengths24/74/186 are motivation, not datagram/schema evidence. No broader networking-core refactor was needed.

## Stage 4B.6 owned real PDP bridge checkpoint

Implemented, with offline and isolated-loopback verification only: real UDP endpoints for 10000/20001, the bridge pump and a native-facing lobby interface. No PPSSPP, PRO server or native process was involved. Next gates, each separately authorized: a bridged diagnostic against owned PPSSPP, then the native ABI shim. See [TRANSPORT_ADAPTATION.md](TRANSPORT_ADAPTATION.md#stage-4b6-owned-real-pdp-bridge).

## Stage 4B.6.1 active hall diagnostic checkpoint

Committed `fc90fc1`, and run once live in Stage 4B.6.2 ([result](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b62-live-result): accepted 0x6202; the PPSSPP lingering-peer issue is unresolved). It is an explicit active mode of the existing probe, so no new transport, registry or protocol engine was added.

- `ControlSocket` gains a second factory that takes an explicit data io. Only such an owner exposes its `Session` (`data_plane_session()`) for one `PdpBridge`. The default owner stays fail-closed.
- `tools/hall_announce.*` builds the synthetic 0x6201 and 0x6205 records and checks them through the codec.
- `pro_probe` drives the gate, bounded transmission, 0x6202 verification, application departure, PRO departure, cleanup and the 12-item report.

Contract, field provenance, the participant-record blocker and the Stage 4B.6.2 command template are in [STAGE4B_HALL_DIAGNOSTIC.md](STAGE4B_HALL_DIAGNOSTIC.md). Next gate: the separately authorized Stage 4B.6.2 live run.

## Stage 4B.6.3A visibility mode checkpoint

Committed `0cbcafa`. Live visibility succeeded in Stage 4B.6.3B ([result](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63b-live-visibility-result)). It extends the 4B.6.1 probe with no new transport, schema or registry. The extensions are visibility builders, a joiner-style sequencer, an allowlist with exact caps, the visibility phase scheduler and the departure grace. Contract: [STAGE4B_HALL_DIAGNOSTIC.md](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63a-bounded-visibility-mode-implemented-not-run-live). Next gate: the Stage 4B.6.4 movement diagnostic (proposed).

## Stage 4B.6.4A movement mode checkpoint

Implemented (uncommitted), with offline and loopback verification only. It adds the movement template parser and builder (`hall_announce`), `HallMode` allowlists and caps, the movement scheduler, the pose tracking and the report line in the probe, plus `multiplayer/tools/extract_movement_template.py`. No new schema, transport or registry. Contract: [STAGE4B_HALL_DIAGNOSTIC.md](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b64a-bounded-movement-mode-implemented-not-run-live). Next gate: the separately authorized Stage 4B.6.4B live run.

## Stage 4B.6.4B and Stage 4C

Stage 4B.6.4B live movement succeeded ([result](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b64b-live-movement-result)). A narrowly scoped report fix (`outbound_total` including type 10) is proposed. Stage 4C native integration is assessed in [STAGE4C_NATIVE_INTEGRATION.md](STAGE4C_NATIVE_INTEGRATION.md), with no implementation.


## Stage 4C.3C.1A synchronization implementation

[Bounded receive barrier and frozen contexts](STAGE4C3C1A_UDP_LIFETIME_SYNC.md) are implemented, awaiting review. Session-scoped sockets remain bound; Adapter state serializes lifetime eligibility and leaf-queue transactions. Provisional limits are eight socket calls per endpoint/step, 256 per attempt and 1,000 ms; request churn cannot reset them. Exact barrier discards and close-flush results are recorded. No full Stage 4C.3C or transactional statistics acceptance is claimed: Stage 4C.3C.1B and its final matrix remain pending. No physical run or IPA was made.
