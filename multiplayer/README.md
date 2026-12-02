# PPSSPP multiplayer research

**Final offline acceptance (December 2, 2026):** Stage 4C.3C is accepted offline after
independent review with zero Critical, High, Medium or Low findings. Operator-executed normal,
ASan/UBSan and TSan UDP loopback fixtures all passed after configuring the temporary loopback
alias. Earlier pending-review and environmental-blocker statements below are historical.
**Physical receive-only acceptance remains pending.** No bidirectional UDP activation is implied.


**Current native checkpoint:** [Stage 4C.3C.1A UDP lifetime synchronization](docs/STAGE4C3C1A_UDP_LIFETIME_SYNC.md#final-independent-acceptance) is accepted. [Stage 4C.3C.1B accounting and diagnostics](docs/STAGE4C3C1B_RECEIVE_ACCOUNTING.md) are implemented, pending independent 1C review. Authorized TCP loopback passes; UDP alias-dependent fixtures remain unverified. Full receive-only acceptance, physical receive-only reception and mutual visibility remain pending. Earlier stage summaries below are historical.


**Current checkpoint:** [Stage 4B.6.2](docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b62-live-result). One live run of the committed [Stage 4B.6.1 bounded active hall diagnostic](docs/STAGE4B_HALL_DIAGNOSTIC.md) showed actual MHFU in PPSSPP accepting a translated synthetic 0x6201 and replying with an accepted 0x6202, corroborated by the PPSSPP log. PPSSPP peer removal after MHNet's departure is unresolved. **Stage 4B.6.3B:** the [visibility mode](docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63a-bounded-visibility-mode-implemented-not-run-live) rendered a synthetic MHNet hunter in actual MHFU in PPSSPP in two live runs, with clean removal ([result](docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63b-live-visibility-result)). **Stage 4B.6.4B:** the [movement mode](docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b64b-live-movement-result) made the synthetic hunter walk and stop in actual MHFU. Next: [Stage 4C native iOS integration](docs/STAGE4C_NATIVE_INTEGRATION.md) (assessment only). Native iOS integration, mixed-platform sessions and gameplay interoperability are not verified. Agent handoff: [PROJECT_HANDOFF.md](../docs/PROJECT_HANDOFF.md).

This directory contains source-based analysis of the imported PPSSPP revision **454387f4a924164475cdc289d389fe8e4373039f**, Stage 3A/B native ARM64 analysis, Stage 3C PSP MHFU executable comparison and Stage 3D translation/implementation contracts. The project is investigating native MHFU iOS/iPadOS interoperability. The restricted standalone TCP control owner has completed Stage 4B.1 loopback validation and Stage 4B.2 actual PRO control-plane validation, including externally observed successful delayed same-process reconnection. Native MHFU-to-PPSSPP gameplay interoperability remains unverified.

## Read the analysis

| Question | Document |
|---|---|
| Overall layers and source index | [Architecture](analysis/psp/ARCHITECTURE.md) |
| Registration and server restrictions | [Server](analysis/psp/SERVER.md) |
| Client lifecycle and state | [Client](analysis/psp/CLIENT.md) |
| Game-facing PSP API behavior | [API](analysis/psp/API.md) |
| Matching state and callbacks | [Matching](analysis/psp/MATCHING.md) |
| Wire opcodes and layouts | [Opcodes](analysis/protocol/OPCODES.md), [packets](analysis/protocol/PACKETS.md) |
| Groups and peer discovery | [Discovery](analysis/protocol/DISCOVERY.md) |
| Session and data flow | [Session](analysis/protocol/SESSION.md), [transport](analysis/protocol/TRANSPORT.md) |
| Proposed native interface | [Client specification](analysis/ios/CLIENT_INTERFACE.md) |
| Native binary and tools | [Identity](analysis/ios/BINARY_IDENTITY.md), [imports](analysis/ios/IMPORTS.md) |
| Native architecture and evidence | [Networking](analysis/ios/NETWORKING.md), [Objective-C metadata](analysis/ios/OBJC_METADATA.md), [functions](analysis/ios/FUNCTIONS.md), [call graphs](analysis/ios/CALL_GRAPH.md) |
| GameKit versus social/chat UI | [GameKit](analysis/ios/GAMEKIT.md), [Lobi and crash verification](analysis/ios/LOBI.md) |
| Native ABI and actual payload boundaries | [ABI](analysis/ios/NATIVE_ABI.md), [serialization](analysis/ios/SERIALIZATION.md) |
| Native room/peer and session contracts | [Identity/rooms](analysis/ios/IDENTITY_AND_ROOMS.md), [virtual connections](analysis/ios/VIRTUAL_CONNECTIONS.md), [matchmaking state machine](analysis/ios/STATE_MACHINE.md) |
| Native unknowns and prerequisites | [Boundary](analysis/ios/INTEGRATION_BOUNDARY.md), [investigation targets](analysis/ios/INVESTIGATION_TARGETS.md) |
| Actual PSP game identity, imports and callers | [Binary](analysis/psp/BINARY_IDENTITY.md), [imports](analysis/psp/IMPORTS.md), [networking](analysis/psp/GAME_NETWORKING.md), [functions](analysis/psp/GAME_FUNCTIONS.md) |
| PSP/native packet and session comparison | [Serialization](analysis/psp/SERIALIZATION.md), [identity/rooms](analysis/psp/IDENTITY_AND_ROOMS.md), [session](analysis/psp/SESSION.md), [function equivalents](analysis/psp/NATIVE_EQUIVALENTS.md), [compatibility matrix](docs/COMPATIBILITY_MATRIX.md) |
| Lobby translation and all38 message rows | [Codec contract](analysis/protocol/LOBBY_TRANSLATION.md), [message matrix](analysis/protocol/LOBBY_MESSAGE_MATRIX.md) |
| Proposed identity/room and participant policies | [Identity](analysis/protocol/IDENTITY_MAPPING.md), [rooms](analysis/protocol/ROOM_MAPPING.md), [participant ordering](analysis/protocol/PARTICIPANT_ORDERING.md), [gameplay comparison](analysis/protocol/GAMEPLAY_COMPATIBILITY.md) |
| Standalone MHNet readiness and acceptance | [Architecture](docs/MHNET_ARCHITECTURE.md), [interface](docs/MHNET_INTERFACE.md), [transport](docs/TRANSPORT_ADAPTATION.md), [test specification](docs/TEST_SPECIFICATION.md), [implementation plan](docs/IMPLEMENTATION_PLAN.md) |
| Implemented offline session, codecs, virtual-network integration and tests | [MHNet build/API/coverage](mhnet/README.md) |
| Standalone PRO diagnostic client and owned-server manual experiment | [Stage 4B.2 completed control-plane validation](docs/STAGE4B_PRO_EXPERIMENT.md#completed-control-plane-validation) |
| Reciprocal peer discovery and departure completed | [Stage 4B.3 runtime evidence](docs/STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) |
| Receive-only PDP diagnostics and completed actual capture | [Stage 4B.4.1/4B.4.2 guide and results](docs/STAGE4B_PDP_EXPERIMENT.md) |
| Runtime-driven lobby schema research (0x6101, 0x6402, 0x6003) | [Stage 4B.4.3 report](docs/STAGE4B_LOBBY_SCHEMAS.md) |
| TCP owner interface, loopback restriction and validation gate | [Stage 4B.1 control I/O](docs/STAGE4B_CONTROL_IO.md) |
| Controlled local-network readiness and missing real-I/O work | [Stage 4B readiness](docs/STAGE4B_READINESS.md) |
| Findings, protocol differences, next steps | [Findings](docs/FINDINGS.md), [comparison](docs/PROTOCOL_COMPARISON.md), [roadmap](docs/ROADMAP.md) |

## Evidence conventions and limits

**CONFIRMED** means implemented in inspected source or established by static binary evidence, with the evidence kind identified. **INFERRED** marks interpretation. **VERIFIED** requires independently observed runtime evidence. **UNKNOWN** marks insufficient evidence. No PPSSPP runtime tests or native/PSP interoperability tests were performed for this analysis. Source comments citing upstream tests do not make those tests VERIFIED here.

**PROPOSED** marks newly designed MHNet behavior, separate from original game behavior and from evidence confidence. Stage3D readiness applies to a standalone allowlisted prototype, not complete title interoperability.

Each source citation names its file, function or structure, and inclusive line range in the imported copy, plus a link to the declared pinned revision. Local line anchors depend on the viewer. The [source index](analysis/psp/ARCHITECTURE.md#source-index) records file hashes. The declared provenance comes from [UPSTREAM.md](references/ppsspp/UPSTREAM.md). Stage 2 checked the original seven local Git blob hashes against pinned upstream tree metadata and checked all 20 newly imported files against their pinned blob IDs.

[LICENSE.TXT](references/ppsspp/LICENSE.TXT) contains GPL v2. Each inspected source file carries a GPL v2-or-later notice, copyright and warranty disclaimer. [Third-party notices](../THIRD_PARTY_NOTICES.md) acknowledge PPSSPP and original PRO Online contributors. Those notices and the imported source are preserved.

Stage 2 imported the approved direct P2P and control-client dependencies. The legacy LAN control, PDP and PTP contracts are now source-specified. Relay implementations and native MHFU protocol equivalence remain unresolved. [Missing dependencies](analysis/ios/INVESTIGATION_TARGETS.md#missing-source-dependencies) lists the known exact paths and why they matter.

## Stage 2 outcome

The current priority is legacy P2P on a controlled local Wi-Fi network. [TRANSPORT.md](analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification) records raw UDP PDP and plain TCP PTP framing, port mapping and error semantics. [CLIENT.md](analysis/psp/CLIENT.md#stage-2-external-control-client-lifecycle) records external session construction and parsing. [CLIENT_INTERFACE.md](analysis/ios/CLIENT_INTERFACE.md#stage-2-per-interface-lan-contract) classifies every proposed function and its remaining design questions. The [local experiment](docs/ROADMAP.md#stage-2-minimum-viable-local-experiment-design) is designed and unimplemented. No network runtime result is claimed.

## Stage 3A outcome

The local executable matches SHA-256 `25ff0f7ea91f58b2e1531080d9a9c55e9363f7a66031b1da89abf193826f92b4`. It is the common patched baseline, with all 36 common replacement ranges present, rather than the later iPad production executable. Binary/raw extraction/decompilation/project files remain ignored and untracked under `multiplayer/local/`.

**CONFIRMED static findings:** `GameCenterSupport` implements port-oriented datagram and reliable-message facades over `GKMatch`; native packets have a four-byte type/port envelope and locked receive queues. Game-facing facades include PSP-style `0x80410709` error handling. Lobi provides a separate account/social-group/chat/UI path; the six supplied historical crash-related addresses were independently checked. Existing Phase 15-A device findings and executable hashes are preserved.

Native player-string/MAC mapping, complete matchmaking transitions and native/PSP gameplay serialization remain **UNKNOWN**. The [candidate interface mapping](analysis/ios/CLIENT_INTERFACE.md#stage-3a-native-candidate-mapping) is hypothetical. [Stage 3B targets](analysis/ios/INVESTIGATION_TARGETS.md#stage-3b-priorities-after-static-discovery) prioritize caller ABI, payload schemas, numeric room/group derivation and virtual connection semantics. No native code, IPA, production patch or dependency was changed; no live session was attempted.

## Stage 3B outcome

Static recovery now records consumed ARM64 argument lanes, direct game callers for both datagram and reliable services, exact broadcast sentinel and room/group behavior, the four-slot connection lifecycle and all 32 matchmaking dispatch targets. Payload analysis identifies six-byte gameplay framing on port 20001 and a separate sequenced lobby/control format on port 10000, including a 30-byte header and three bounded message IDs. This establishes framing and candidate interfaces, not full gameplay semantics or PSP compatibility.

The [integration matrix](analysis/ios/CLIENT_INTERFACE.md#stage-3b-native-integration-contract) proposes a C-level coverage set of 25 entry addresses across data, identity, roster and lifecycle services; it is not a hook implementation or runtime-verified ABI. Native/PSP title-specific payload comparison, namespace/authority mapping and runtime sequencing remain blockers. All executable hashes, production patches and earlier research are preserved. New raw analysis stays local and ignored; no networking experiment, dependency import, commit or push occurred.

## Stage 3C outcome

**Application-level lobby translation is required.** Actual PSP constructors, sender and validator establish a **20-byte header / MAC[6]**, versus native **30-byte header / peer[16]**. Six-byte gameplay framing and all 38 compared lobby constructor rows across five fields match, but full gameplay bodies and embedded descriptor identities are not proven equivalent. [Comparison and limits](docs/COMPATIBILITY_MATRIX.md).

PSP resident callers use PDP and PTP, control lifecycle/scan/peer queries and MAC identity. No Matching or GameMode import/direct call was recovered; missing overlays limit universal non-use claims. The connected ULUS10391 product setup supports the expected USA identity without independent disc metadata. Existing Ghidra 12.2 generic MIPS/EABI was used; Allegrex/VFPU support is incomplete. The MHP2Q0/MHP2A0 prefix-selector relationship to native numeric groups/bit30, player ordering/authority and actual callback scheduling remain unresolved. All three input hashes are unchanged; no implementation or runtime experiment was performed.

## Stage 3D outcome

**CONDITIONALLY READY for standalone Stage 4A implementation; complete native hall/gameplay integration remains gated.** All 38 lobby rows now have PSP/native receiver addresses and bounded schemas/unknowns: **14 HEADER_ONLY,3 HEADER_AND_BODY,3 SPECIAL_HANDLING,18 UNKNOWN**. An initial 17-row codec can cover empty and bounded identity bodies; descriptor/minidata and roster synchronization prevent a claim of sufficient full lobby support. Fixed PSP header identities are 6 bytes, but nested body containers are 8 bytes versus native 16. [Readiness and exact limits](docs/IMPLEMENTATION_PLAN.md).

The proposed alias is 12 lowercase MAC hex characters plus four NUL bytes, with an explicit membership registry. Native retains the same24 Q/A-prefixed descriptors as PSP beneath HR/code matchmaking; bit30 is not HR-versus-code. A future24-room selector may select backend groups directly with coherent native descriptor/task state, without mapping every original number to a PSP room. Game participant indices are supplied separately from GameKit's self0 roster; preserve their assignment. Four anonymous session-control bodies match, while actual quest/movement schemas remain UNKNOWN. Prefixes can be preserved across resized lobby records because receivers require newer sequence values, not exact byte-count strides.

The 11 new reports specify modules, ownership/errors/lifecycle, pseudocode, synthetic hex fixtures and progressive offline/live/native acceptance gates. No MHNet code, binary hook, production/GUI change, dependency import or network experiment was made. All three executable hashes and earlier research remain preserved.

## Stage 4A.1 outcome

The [standalone MHNet foundation](mhnet/README.md) is implemented in C++17 with isolated CMake/CTest: fixed-width values, strict canonical unicast/broadcast alias conversion, bounded membership/generation registry and exact `ULUS10391` / Q/A room formatting. The installed macOS build passed without compiler warnings; all 3 dependency-free suites passed (13,639 synthetic checks). Generated output stays under ignored `multiplayer/local/build/mhnet/`.

No lobby codec, control client, socket/PDP/PTP code, worker, native hook or GUI integration was added. No game code was launched/loaded and no networking interoperability is demonstrated. Production/upstream/dependencies are unchanged; no branch change, commit or push occurred. Later Stage 4A scope remains deferred.

## Stage 4A.2 outcome

The [standalone lobby codec](mhnet/README.md#stage-4a2-codec-interface-and-implemented-policy) translates 17 approved family/kind/key grammars bidirectionally, rejects 21 unsupported rows, stages datagrams transactionally and provides bounded synthetic fragmented-record input. It reuses the read-only registry and canonical identity codec. Prefixes remain unchanged; nested PSP identity8/native 16 conversion and explicit membership/reference policies are tested without reconstructing opaque blobs or participant authority.

All 4 CTest suites pass:20,018 checks, including 6,379 new codec checks. Installed ASan+UBSan also passes 4/4, with zero compiler warnings or sanitizer findings. Golden row 22 payload sizes are 34/52; row 28 stays structural-only and unsupported. Generated output remains ignored.

This is limited standalone codec correctness, not native/PSP interoperability. No PRO client, live sockets, PDP/PTP, gameplay forwarding, native hook, production/GUI/dependency change, binary loading/modification, branch change, commit or push occurred. Stage 4A.2 stops before PRO control implementation.

## Stage 4A.3 outcome

The [standalone PRO control interface](mhnet/README.md#stage-4a3-pro-wire-interface) now implements C2S PING/LOGIN/CONNECT/DISCONNECT/SCAN/CHAT serialization, all six S2C record types, bounded incremental parsing and simulated control lifecycle with explicit write/time seams. Wire sizes/order were checked against the pinned local PPSSPP/aemu references. Partial writes retain suffixes, scans publish on completion, and locally tagged membership events pass to the existing registry through a test-only consumer. Cancellation/leave/failure requires a fresh control connection; tags do not identify delayed records on the same stream.

All **6 CTest suites / 25,062 synthetic checks** pass normally and under installed ASan+UBSan with zero compiler warnings or sanitizer findings; four existing suites remain unchanged. Parser/queue/event/scan limits, strict outbound text, deadlines and close/reset behavior are explicit proposed MHNet policies. See the [implemented checkpoint](docs/IMPLEMENTATION_PLAN.md#stage-4a3-offline-pro-control-implemented-checkpoint) for bounds and remaining gates.

No live networking occurred. A fully written LOGIN is not a server ACK; scan responsiveness and backend BSSID membership are not native authentication or hall readiness. Actual PRO registration/PPSSPP interoperability, sockets, PDP/PTP, full coordination and native/gameplay integration remain deferred. No proprietary binary loading/modification, production/GUI/dependency change, branch change, commit or push occurred. Stop after Stage 4A.3.

## Stage 4A.4 outcome

The [simulated transport APIs](mhnet/README.md#stage-4a4-simulated-transport-interface) implement PDP endpoint ownership, active-member unicast, atomic broadcast fan-out and bounded datagram receive, plus independent PTP listener/accepted handles, fake connect/accept progression, ordered partial writes and buffered stream receive. Game participant indices explicitly select reliable ports; discovery order never assigns them. Registry synchronization, operation credits and monotonic tokens protect cleanup and reuse. The gameplay framer is diagnostic only; the four-slot native ownership model stays test-only.

All **8 CTest suites / 28,982 synthetic checks** pass normally and under ASan+UBSan, with **zero compiler warnings or sanitizer findings**. Six earlier suites are unchanged. Tests verify exactly-once resource closure, queue limits, allocation/admission failures, partial I/O, stale generations, cancellation/timeouts, EOF and complete reset. Current limits, policies and deferred owner responsibilities are in the [implemented checkpoint](docs/IMPLEMENTATION_PLAN.md#stage-4a4-simulated-transport-implemented-checkpoint).

**No live networking occurred.** No real sockets, PRO server, PPSSPP/native game execution, proprietary artifact/production/GUI change, new dependency, branch change, commit or push occurred. Session coordination remains Stage 4A.5; live interoperability, missing title schemas and native readiness/ABI/authority verification remain separate gates. Stop after Stage 4A.4.

## Stage 4A.5 outcome

The [offline session coordinator](mhnet/README.md#stage-4a5-offline-session-coordinator) now composes the registry, PRO, simulated PDP/PTP, supported lobby codec and explicit synthetic/diagnostic utilities. It validates configuration, gates provisional CONNECT observations until matching BSSID/join confirmation, coordinates peer removal and cleanup, preserves distinct token/generation domains, and publishes copied layered snapshots. Reliable outcomes use bounded backpressure; diagnostic history may overwrite old entries with visible drops. Reset explicitly requires the owner's old-control-transport discard attestation.

All implemented components can participate in one offline session lifecycle. **9/9 suites /31,921 checks** pass normally and under ASan+UBSan: prior eight suites28,982 unchanged + session2,939, with zero compiler warnings or sanitizer findings. Resource histories verify one close each and no residual resources. Three read-only configuration accessors are the only existing component additions; no status, schema or dependency changed.

**No live networking occurred.** Backend joining and synthetic peer readiness are not game synchronization or native/PPSSPP interoperability. Native ABI/authentication, unsupported title schemas and participant authority remain unresolved. No production/GUI/proprietary artifact change, game launch, branch change, commit or push occurred. Stop after Stage 4A.5; the larger Stage 4A.6 offline integration harness remains deferred.

## Stage 4A.6 outcome

The [test-only integration network](mhnet/README.md#stage-4a6-integration-harness) completes the documented initial offline scope. Independent PRO/PSP fixtures exercise public Session operations for two/three/four participants, all17 lobby schemas both directions, all21 rejections, actual PDP payloads/PTP prefixes and cleanup/backpressure/reconnection. Three deterministic schedules cover63 primary/replay/boundary executions, with exact-once resource/outcome accounting and no residual data deliveries.

**10/10 suites /430,193 checks** pass normally and under ASan+UBSan: earlier nine31,921 unchanged + integration398,272. Final builds have zero compiler warnings or sanitizer findings. A new-harness stale queue reference was corrected after sanitizer detection; no production-core change was needed. Historical research/results/hashes and all existing restrictions are preserved.

[Stage 4B is CONDITIONALLY READY](docs/STAGE4B_READINESS.md) for separately authorized real-I/O implementation and controlled local experiments, starting with one standalone control connection. A socket owner/backend and bounded resource/input/receipt handling remain unimplemented. Full title lobby/native/shared hall/quest interoperability stays BLOCKED by schemas, authority and runtime evidence. **No live networking, server/emulator/game process, proprietary loading/modification, production/GUI/dependency change, branch change, commit or push occurred.** Stop after Stage 4A.6.


## Stage 4B.1 complete; Stage 4B.2 conditionally ready

The [real TCP owner](docs/STAGE4B_CONTROL_IO.md) uses explicit nonblocking127.0.0.1-only sockets outside the platform-neutral Session core, bounded input/receipts, copied diagnostics and actual-close-before-reset ownership. Real PDP/PTP and synthetic gameplay remain disabled. A narrow allocation-free loss handoff preserves original transport failure/EOF under Session pressure.

**Stage 4B.1 COMPLETE. VERIFIED manually outside the sandbox, normal macOS build:** scripted control **19,765 checks** /44 descriptors opened/closed /zero live or duplicate closes; real loopback **947 checks** /15 fixture descriptors opened/closed. Both suites pass; all20 repeated loopback executions pass. The initial loopback execution took0.05s. No non-loopback networking occurred.

Prior sandbox ASan+UBSan verification passed11 suites /449,958 checks without warnings/findings but **skipped real loopback** at EPERM bind; it does not establish sanitized real-socket coverage. Historical research, initial verification counts and the fixture investigation remain preserved in the report. The original macOS failure was consistent with the independently reproduced fixture timing defect; its historical exact byte discrepancy was not captured.

**Stage 4B.2 CONDITIONALLY READY**, subject to explicit authorization and identification of an owned local PRO server and its numeric endpoint/build/configuration. No actual PRO registration, PPSSPP/native interoperability or broader connectivity is verified. This update changes documentation only; no implementation, networking, Stage 4B.2 work, commit or push occurred.


## Stage 4B.2 diagnostic client prepared; PRO experiment pending

The [standalone `mhnet_pro_probe`](docs/STAGE4B_PRO_EXPERIMENT.md) implements explicit opt-in, socket-free help/dry-run, bounded monotonic control progression and cleanup, optional fresh second cycle and layered status output around unchanged ControlSocket. The loopback-only client and fail-closed data plane are preserved. The user identified PPSSPP1.20.4 (`/Applications/PPSSPPSDL.app`, process `PPSSPPSDL`) with IPv4 TCP `*:27312`; the intended client destination is127.0.0.1:27312 for ULUS10391. Server isolation/build/log prerequisites and exact manual commands are documented. **No PRO connection was initiated by Codex.** The [later explicit-source follow-up](docs/STAGE4B_PRO_EXPERIMENT.md#explicit-loopback-source-binding-follow-up) records the user's reset-before-response experiment, unconfirmed duplicate-IP hypothesis and optional127.0.0.2 source bind; the next actual attempt remains manual.

Normal and ASan+UBSan pass12 suites /450,190 reported checks, including232 new probe checks; the real-loopback CTest skips at EPERM bind, not a sanitizer pass for live sockets. All previous suites remain intact. The new seam accounts for23 descriptors/23 close calls/zero live or duplicate closes; no final warnings/findings. No PPSSPP/native game launch, non-loopback networking, production/GUI/dependency change, branch change, commit or push occurred. Preparation is complete; actual registration, PPSSPP/native multiplayer and game synchronization remain unverified.


## Stage 4B.2 reconnect timing refinement

The user reports four successful real PRO control-registration sessions from127.0.0.2, an immediate same-process second-cycle reset, successful one-second-spaced separate processes, and all13 manual macOS CTests passing. [The reconnect investigation](docs/STAGE4B_PRO_EXPERIMENT.md#reconnection-timing-investigation) preserves exact timestamps and the unresolved server-cleanup/client-state distinction. Probe-only `--reconnect-delay-ms`0..30000 (default0) now provides a bounded, cancellation-aware wait after successful closure/cleanup and before the next cycle, with measured timing and no retries or core changes. Current sandbox normal/ASan+UBSan:12 suites /450,800 reported checks, loopback skipped at EPERM, no warnings/findings. No actual delayed PRO connection from Codex; no commit or push. Game synchronization remains unavailable.


## Stage 4B.2 control-plane complete; Stage 4B.3 conditional

**Stage 4B.2 COMPLETE within its documented control-plane scope.** The user reports successful two-cycle same-process PRO execution against owned PPSSPP1.20.4,127.0.0.2 →127.0.0.1:27312, ULUS10391/MHP2Q000. Configured/actual wait and observed inter-cycle interval were1000ms. Both cycles receive scan/BSSID responses, observeMHP2Q023, transmit one heartbeat, collect4/4 outcomes and finishOK/errno0; source ports59247/59254 and cumulative descriptors2 opened/2 close calls/2 confirmed closes. [Final evidence](docs/STAGE4B_PRO_EXPERIMENT.md#completed-control-plane-validation) preserves prior experiments and separate sandbox sanitizer limits.

Immediate reconnect remains a known limitation.1000ms is the tested local reconnect policy, not a universal protocol requirement; success strengthens the cleanup-timing hypothesis without establishing the original rejection mechanism. **Stage 4B.3 CONDITIONALLY READY** for a separately authorized shared-group peer discovery experiment with an identified owned peer. No shared-peer/native/PDP/PTP/gameplay compatibility is claimed. This update changes documentation only; no networking, implementation, test rerun, commit or push.

## Stage 4B.3.1 outcome

Expected-peer diagnostics and deterministic coverage are complete. The opt-in probe checks the exact scanned group and one current active nonlocal MAC+IPv4 record, reports complete roster changes and final membership, and preserves separate departure/cleanup results. Existing core and fail-closed data plane are unchanged. [Test evidence](docs/TEST_SPECIFICATION.md#stage-4b31-shared-peer-diagnostic-coverage) remains separate from prior actual Stage 4B.2 control registration. [Stage 4B.3.2 shared-peer execution](docs/STAGE4B_PEER_EXPERIMENT.md) is CONDITIONALLY READY only under separate authorization after reconfirming candidates, independent PPSSPP-side observations and server isolation. No runtime peer discovery or gameplay compatibility is claimed.

## Stage 4B.4 outcome

**Stage 4B.4.1** receive-only diagnostics passed the user's manual macOS regression run: 15/15 CTest entries in 1.12 s, including actual TCP and UDP loopback. **Stage 4B.4.2** actual capture against owned PPSSPP 1.20.4 (direct P2P, offset 0, MHP2Q023) received 16 complete current-member datagrams (8 × 0x6101, 4 × 0x6402, 4 × 0x6003; 1880 bytes) with confirmed closure. The logs were re-verified offline. **Stage 4B.4.3** confirmed the runtime framing against the static PSP lobby model and produced PSP/native field correspondence for the three keys:

- 0x6003 is the supported reference case.
- 0x6402 type 10 is a conditional future candidate, blocked on descriptor equivalence and the game consumer.
- 0x6101 minidata is not ready (container 160 vs 186 bytes, lobby-owned tail unknown).

[Details](docs/STAGE4B_LOBBY_SCHEMAS.md). This was offline research and documentation only: no executable, schema, native or production change, and no networking by the agent.
