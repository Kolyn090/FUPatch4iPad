# Findings

| Finding | Classification | Evidence |
|---|---|---|
| Built-in PRO server is TCP/IPv4 rendezvous on the integrated 27312 port | CONFIRMED | [proAdhocServer.cpp, create_listen_socket, lines 1814-1874](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L1814-L1874) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L1814-L1874)) [sceNetAdhoc.cpp, __NetAdhocInit, lines 1822-1826](../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L1822-L1826) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L1822-L1826)) |
| MHFU EU ULES01213 and JP ULJM05500 are mapped to US ULUS10391 | CONFIRMED | [proAdhocServer.cpp, crosslinks, lines 187-189](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L187-L189) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L187-L189)) |
| BSSID belongs to group and survives creator departure | CONFIRMED | [proAdhocServer.cpp, connect_user, lines 831-840](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L831-L840) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L831-L840)) [proAdhocServer.cpp, disconnect_user, lines 1014-1040](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L1014-L1040) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L1014-L1040)) |
| Group peers, matching members, data sockets and game sessions are distinct states | CONFIRMED for implementation separation | [proAdhoc.h, peer and socket records, lines 222-380](../references/ppsspp/Core/HLE/proAdhoc.h#L222-L380) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.h#L222-L380)) [proAdhoc.h, MatchingContext, lines 444-556](../references/ppsspp/Core/HLE/proAdhoc.h#L444-L556) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.h#L444-L556)) |
| Matching wire ACK is absent and DATA_ACK is locally generated | CONFIRMED | [sceNetAdhocMatching.cpp, sendBulkDataPacket, lines 445-459](../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L445-L459) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L445-L459)) |
| Modern client has external control and transport dependencies and optional relay/ENet paths | CONFIRMED | [proAdhoc.cpp, AdhocctlLogin, lines 1469-1493](../references/ppsspp/Core/HLE/proAdhoc.cpp#L1469-L1493) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L1469-L1493)) [sceNetAdhoc.cpp, SetupAdhocRelayMode, lines 1504-1567](../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L1504-L1567) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L1504-L1567)) |
| IP-only legacy departures and first-match IP resolution are problematic for shared public IPs | INFERRED limitation from CONFIRMED code | [proAdhocServer.cpp, disconnect_user, lines 981-1003](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L981-L1003) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L981-L1003)) [proAdhoc.cpp, resolveIP, lines 2350-2380](../references/ppsspp/Core/HLE/proAdhoc.cpp#L2350-L2380) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L2350-L2380)) |
| Native/PSP game-packet compatibility | UNKNOWN | Generic opaque payload forwarding does not specify native game encoding, [sceNetAdhoc.cpp, PtpSend, lines 4450-4515](../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L4450-L4515) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L4450-L4515)) |
| Native Online Guild crash prevention | VERIFIED through prior tester report, not re-tested here | [Phase 15-A](../../docs/phases/research-phase15-online-guild-crash.md#device-observations-and-scope), lines 26–32 |
| Native/PPSSPP multiplayer session | UNKNOWN, no demonstration in repository evidence | [Boundary](../analysis/ios/INTEGRATION_BOUNDARY.md) |

No new network runtime verification occurred in this task. The strongest actionable result is the bounded [native interface specification](../analysis/ios/CLIENT_INTERFACE.md), paired with explicit missing outer transport protocol and game-ABI dependencies.

See [protocol comparison](PROTOCOL_COMPARISON.md) for blockers and [roadmap](ROADMAP.md) for evidence-gated next steps.

## Stage 2 additions

**CONFIRMED.** The imported direct backend resolves the previous framing blocker: PDP is raw UDP data, PTP is a plain TCP stream, and MAC identity is supplied by the control peer registry's IPv4 mapping. The source receive port subtracts the receiver's local offset. Group-peer messages carry no per-peer offset field. The first controlled experiment therefore uses distinct LAN IPv4s and explicitly matching zero offsets. See the exact source ranges in [direct transport](../analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification).

**CONFIRMED.** External control session construction completes after sending LOGIN. No positive login acknowledgement is awaited or implemented by the inspected legacy server. A later valid scan/group response establishes that the server processed a post-login operation. The send helper can spin after a partial write; a new client should preserve the bytes and ordering while handling backpressure on its executor. See [control lifecycle](../analysis/psp/CLIENT.md#stage-2-external-control-client-lifecycle).

**UNKNOWN.** MHFU's actual PSP API subset and native message compatibility, GameKit error cause, relay/ENet outer formats, and platform-specific deployment constraints remain open. Metadata path/hash verification and source inspection are static evidence, not interoperability verification. The controlled experiment and native procedure are documented in [ROADMAP.md](ROADMAP.md) and [INVESTIGATION_TARGETS.md](../analysis/ios/INVESTIGATION_TARGETS.md).

## Stage 2 review record

Static validation checked all 20 approved imported files and the original seven files against their pinned Git blob IDs. The 25 declared mhnet functions each have a per-function contract row. Relative document links and source-range bounds passed checks, code fences and section uniqueness passed checks, and the documents contain ten Mermaid diagrams. Diagram rendering and network runtime tests were not performed. Source-derived expectations remain CONFIRMED or INFERRED; no new interoperability result is VERIFIED.

## Stage 3A native findings

The earlier native-boundary UNKNOWN statements describe Stage 1/2 coverage. The following static findings now supplement them; gameplay compatibility and runtime failure causes remain unresolved.

| Finding | Classification | Evidence |
|---|---|---|
| Requested native SHA-256 matches; ARM64 UUID matches earlier crash image; cryptid 0 | CONFIRMED static | [Binary identity](../analysis/ios/BINARY_IDENTITY.md) |
| This is the common patched baseline; all 36 common replacement ranges match; Phase 15-A NOP absent | CONFIRMED static | Manifest result hash and byte comparisons in [identity](../analysis/ios/BINARY_IDENTITY.md#patch-provenance) |
| GameKit, SystemConfiguration and Foundation are linked; no exact surveyed POSIX socket import, direct CFNetwork or MultipeerConnectivity load command | CONFIRMED static inventory, not runtime absence | [Imports](../analysis/ios/IMPORTS.md) |
| GameCenterSupport owns GKMatch lifecycle and game-data send/receive; Lobi has a separate social/account/chat/UI role in inspected paths | CONFIRMED scoped static paths | [GameKit](../analysis/ios/GAMEKIT.md), [Lobi](../analysis/ios/LOBI.md) |
| Native datagram/reliable facades share a four-byte type/port envelope and bounded locked receive queues; short receives remove the complete record | CONFIRMED static | [Networking](../analysis/ios/NETWORKING.md) |
| Native game-facing receive facades use 0x80410709, also named WOULD_BLOCK by PPSSPP; this suggests a useful port-oriented facade boundary | CONFIRMED value; INFERRED integration choice | [Networking](../analysis/ios/NETWORKING.md#incoming-datagrams), [candidate mapping](../analysis/ios/CLIENT_INTERFACE.md#stage-3a-native-candidate-mapping) |
| Six supplied Lobi/crash-related VAs checked against this exact image | CONFIRMED static, prior runtime result preserved | [Site table](../analysis/ios/LOBI.md#independent-check-of-previous-addresses) |
| Native numeric group/playerAttributes and 16-byte player strings map to PRO product/group/MAC | UNKNOWN | [Boundary](../analysis/ios/INTEGRATION_BOUNDARY.md#stage-3a-recovered-boundary) |
| Native game payloads and session authority can interoperate with PSP MHFU | UNKNOWN | Serializer and gameplay dispatcher not recovered; no session attempted |

Existing Ghidra 12.2 headless decompilation supplemented metadata and instruction analysis. Whole-program auto-analysis was stopped; exact function extents, non-returning stub annotation and decompiler/tail-call/switch limitations are recorded in [FUNCTIONS.md](../analysis/ios/FUNCTIONS.md#analysis-coverage-and-limitations). Proprietary raw output is local and ignored. No new runtime result is VERIFIED; the [Stage 3B list](../analysis/ios/INVESTIGATION_TARGETS.md#stage-3b-priorities-after-static-discovery) defines the remaining bounded work.

## Stage 3A review record

Focused headless export completed for 193 selected function entries (including metadata accessors and boundary helpers), with no per-function export error. Cross-checks passed for the input hash, all 36 common replacement ranges, the two supplied direct branch destinations and the actual `addSubview:` selector-reference pointer. All six supplied crash-related sites were separately inspected. Relative file links, Markdown heading anchors, source-line bounds and balanced code fences passed for the 15 new/updated research documents; they contain nine Mermaid blocks. Diagram rendering and runtime/network tests were not performed. `git diff --check` passed, and no local research asset is tracked. The pre-existing `.gitignore` edit was preserved.

## Stage 3B additions

**CONFIRMED static recovery:** both native PDP and PTP-shaped functions have direct game callers; lengths use int32 pointers, peers are 16 bytes, and several PSP-shaped controls are ignored. [NATIVE_ABI.md](../analysis/ios/NATIVE_ABI.md) records the consumed signatures and caller-visible errors/side effects. The twelve-X broadcast sentinel, numeric group's retained bit 30, local roster slot and minimum-name leader rule are in [IDENTITY_AND_ROOMS.md](../analysis/ios/IDENTITY_AND_ROOMS.md).

[SERIALIZATION.md](../analysis/ios/SERIALIZATION.md) recovers a six-byte gameplay frame on port 20001 and a separate port-10000 lobby format with BE32 sequencing, a 30-byte header, explicit endian writers and bounded IDs 0x6402, 0x6404 and 0x6701. These structural IDs are not assigned unsupported quest/gameplay meanings. [VIRTUAL_CONNECTIONS.md](../analysis/ios/VIRTUAL_CONNECTIONS.md) records slot reuse, listener consumption, type-2 handshake and queue semantics. [STATE_MACHINE.md](../analysis/ios/STATE_MACHINE.md) identifies all 32 switch targets and scoped transitions/statuses, separate authentication and Lobi coordination.

**INFERRED:** the higher C boundary plus companion identity/lifecycle services is preferable to isolated Objective-C replacements. The [25-address candidate matrix](../analysis/ios/CLIENT_INTERFACE.md#stage-3b-native-integration-contract) is behavioral coverage, not a binary patch count or proven sufficient adapter. **UNKNOWN:** title-specific PSP payload equivalence, full handler/quest schemas, stable namespace/authority mapping and live callback/error sequencing. No interoperability or current service failure diagnosis follows. No new runtime result is VERIFIED.

## Stage 3B review record

The existing Ghidra project was reused in read-only processing; focused exports covered 124 distinct selected entries across five passes, with no per-function export error. The assertion and stack-check failure stubs were annotated non-returning in the analysis session to prevent false decompiler fall-through; no executable bytes were changed. Independent byte checks passed for the unchanged input hash, all 36 common patch ranges, sentinel bytes, four-slot metadata, seven selected direct calls, four length-pointer instructions, both facade error constants, all 32 state-table targets, three message-table identifiers and direct caller evidence for all 25 candidates. Document links/anchors/source-line bounds/fences and `git diff --check` passed. The combined Stage 3A/3B working tree has 20 research documents containing 13 Mermaid blocks; rendering and runtime/network tests were not performed. Local raw assets remain ignored and untracked.

## Stage 3C PSP findings

These findings supplement the historical Stages 1–3B unknowns above; they are static, with no new runtime VERIFIED result.

| Finding | Confidence | Evidence / limit |
|---|---|---|
| Inputs match all three supplied SHA-256 values; PSP networking product setup uses ULUS10391 | CONFIRMED | [Identity](../analysis/psp/BINARY_IDENTITY.md); independent PARAM.SFO/disc identity absent |
| PSP imports 34 libraries/272 functions; resident game callers use PDP, PTP, ctl, Net and WLAN | CONFIRMED | [Import NIDs and call sites](../analysis/psp/IMPORTS.md), [API arguments/results](../analysis/psp/GAME_NETWORKING.md) |
| Matching/GameMode are not observed resident requirements | CONFIRMED bounded absence | No import/direct caller; absent overlays and indirect paths limit completeness |
| Six-byte gameplay framing and bounded parser behavior match native | CONFIRMED | [Serialization](../analysis/psp/SERIALIZATION.md); full command bodies UNKNOWN |
| PSP lobby 20/MAC[6] differs from native 30/peer[16] | CONFIRMED | Constructor, send and receive validation independently establish layouts |
| All 38 lobby constructor rows match across five fields; sample 0x6701 scalar body matches | CONFIRMED | Table equality does not establish copied descriptor/minidata schemas |
| Transport/lifecycle-only integration cannot preserve lobby protocol | CONFIRMED consequence | Application-level identity/header/body-boundary translation required; sufficient complete codec UNKNOWN |
| A bounded bridge remains plausible | INFERRED | [Compatibility matrix](COMPATIBILITY_MATRIX.md), no runtime interoperability |
| Native numeric-group/bit30 relation to PSP MHP2Q0/MHP2A0 groups, player ordering/authority and callback executor | UNKNOWN | [Rooms](../analysis/psp/IDENTITY_AND_ROOMS.md), [session](../analysis/psp/SESSION.md) |

Static limitations include generic MIPS rather than full Allegrex/VFPU support, stripped/partially available resident code, and decompiler prototype/tail-call limitations. No proprietary asset, imported dependency or production implementation was changed. The earlier generic Matching experiment is preserved as a service test proposal; Stage 3C does not establish Matching as required by MHFU.

## Stage 3C verification record

Independent byte-level checks passed for all three supplied SHA-256 values, ELF segment mapping, 34 libraries/272 imports, 12 networking JAL destinations, lobby constructor/send/validator offsets and MAC width, gameplay header/port instructions, sample 0x6701 call chain, all 38 × 5 constructor-table fields, transaction-copy rows, broadcast/product/prefix literals, the connected Q/A prefix initialization copy and short-send error instruction. Targeted Ghidra listings supported control flow, delay slots and wrapper contracts; they are not original source or runtime tests.

The existing native evidence checks also passed: seven direct facade/group calls, four length-pointer instructions, both error constants, all 32 matchmaking targets, three message IDs, direct callers for all 25 native candidates, four-slot metadata, broadcast sentinel and all 36 common replacement ranges. Historical crash BL destinations and addSubview selector remain unchanged. Documentation checks passed for relative links, anchors and code fences across all 16 changed/new Markdown reports (eight Mermaid blocks); Mermaid rendering itself was not exercised. `git diff --check` passed. Local proprietary assets and analysis outputs remain ignored/untracked. No networking experiment, dependency installation/import, executable or production change, commit or push occurred.

## Stage 3D findings

CONFIRMED means new bounded static evidence, PROPOSED means newly designed MHNet behavior; no new runtime result is VERIFIED.

| Finding | Evidence / classification |
|---|---|
| All 38 receiver rows matched;34 ordinary constructor rows reached on each platform | [Matrix](../analysis/protocol/LOBBY_MESSAGE_MATRIX.md); producers9/11/25/33 remain unrecovered, not absent |
| Lobby scope14 HEADER_ONLY /3 HEADER_AND_BODY /3 SPECIAL_HANDLING /18 UNKNOWN | Empty-body preservation is proved for 14; initial 17-schema codec is not sufficient proof of complete hall entry |
| Nested PSP identity is 8, not fixed-header6; native 16 | PSP 0x088B0240 appends8;0x088B0318 decoder copies at most6. Native0x10000E854/0x10000E9A0 use16. Proposed zero tail2 synthesis is semantic canonicalization |
| Opaque minidata objects differ | Size at PSP+0xA0/native+0xBA; upper participant stride 0xC8/0xEC. No safe blind blob copy established. *Stage 4B.4.3 correction: 0xEC is the native gameplay-session entry stride; the native lobby/minidata participant stride is 0x130 ([report](STAGE4B_LOBBY_SCHEMAS.md#remaining-unknowns)).* |
| Sequence resizing does not require renumbering | PSP sltu0x088AD998 / native cmp+b.ls0x100218664/668 accept newer nonzero, not exact strides. Proposed prefix preservation; reconnect/wrap remains lifecycle gate |
| Native retains same24 Q/A group descriptors | Native0x10022A1D0→0x10000F4AC and0x10022A2BC→0x10000ECB0; [room mapping](../analysis/protocol/ROOM_MAPPING.md) |
| HR/code namespace is separate from descriptor index | Four keys 1e9..+3; decimal codes 1..999999999; modulo24 descriptor aliasing. Bit30 applies to both in alternate context, not HR-versus-code |
| Native/PSP gameplay local index is supplied | Count/local/identity config at native 0x100007D44 / PSP 0x088A9914, supplied through differing upper session records; [participant invariants](../analysis/protocol/PARTICIPANT_ORDERING.md) |
| Four anonymous control bodies match | [Gameplay comparison](../analysis/protocol/GAMEPLAY_COMPATIBILITY.md); actual quest/movement schemas remain UNKNOWN and a PSP route enters absent overlay0x09AB3640 |
| Peer inactivity config differs20.0/60.0 | PSP/native code-unit values, not measured wall time; do not normalize blindly |
| Reversible canonical alias plus registry | PROPOSED lowercase MAC hex12+zero4, reserved/broadcast/collision/generation rules in [identity contract](../analysis/protocol/IDENTITY_MAPPING.md) |
| Explicit backend24selector can avoid legacy-code bijection | PROPOSED future strategy; native descriptor/task synchronization and literal mode/display meanings remain runtime gates. No GUI change |

The [architecture](MHNET_ARCHITECTURE.md), [interface](MHNET_INTERFACE.md), [transport adaptation](TRANSPORT_ADAPTATION.md), [test specification](TEST_SPECIFICATION.md) and [implementation plan](IMPLEMENTATION_PLAN.md) define module ownership, failure behavior, deterministic fixtures and separate live/native milestones. Readiness is **CONDITIONALLY READY** for standalone Stage 4A; real hall/gameplay integration remains gated. Lobi crash prevention, GameKit authentication, data facades and game-state synchronization remain distinct problems.

## Stage 3D verification record

Before new analysis, the branch was `experimental/ppsspp-multiplayer`, HEAD `ea2e702`, with a clean working tree. All three previously recorded input SHA-256 values matched before analysis and again during final verification. Existing Ghidra projects and pinned references were reused; no tool, processor extension or source dependency was installed/imported. Generic MIPS/EABI and missing-overlay limits are preserved.

Independent byte checks passed for all 38 paired receiver keys/kinds/pointers, all 34+34 ordinary-constructor call/index sets, missing-producer rows, PSP8/native16 body appender instructions, PSP6/native16 decoder caps, minidata offsets, room bucket immediates/count24/mask/branch/product/modulo evidence, participant-config stores and anonymous control-body stores/callback routing. Separate raw instruction checks confirmed the unsigned sequence comparison and branch. These are evidence consistency checks, not game execution or codec unit tests.

Four synthetic record byte sequences (two bidirectional fixture pairs) passed documented size/body-length/identity/broadcast/padding consistency checks. All 11 required new reports exist; relative links/anchors/source-line bounds, Markdown tables/fences/whitespace passed across the 16 changed/new reports, containing five Mermaid blocks. Mermaid rendering was not exercised. Existing native regression evidence passed for all 36 common replacement ranges, four-slot metadata, seven selected calls, length/error instructions, all 32 matchmaking targets, three table IDs, all 25 reached candidates and historical crash-call/selector checks. `git diff --check` passed.

Only research Markdown files are tracked changes: five existing reports updated and 11 new reports. Proprietary binaries and raw projects/scripts/listings remain ignored/untracked. No executable codec/MHNet, binary hook, GUI/production/dependency change, live network/game test, branch change, commit or push occurred. The Stage 4A acceptance suite is specified for future implementation, not reported as already passing.

## Stage 4B.4 runtime and schema findings

| Finding | Classification | Evidence |
|---|---|---|
| Real PSP lobby datagrams reach a standalone receiver over direct P2P, offset 0 | VERIFIED (user-executed capture, logs re-verified) | [PDP capture](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) |
| Runtime datagram = BE32 prefix + one 20-byte-header record; header fields match matrix rows 2/8/10 | VERIFIED | [Framing](STAGE4B_LOBBY_SCHEMAS.md#runtime-framing-findings) |
| Sequence prefix advances by record length + 4; one transaction counter shared across keys | INFERRED from 16 packets | Same |
| Repeat byte equals transmit count (6101 ×5, 6003 ×2); 0x6402 is unsequenced | VERIFIED runtime, CONFIRMED static send paths | Same |
| Native `sendMiniData` limits game minidata to 0x82 bytes; containers are PSP 0xA0 vs native 0xBA | CONFIRMED static | [0x6101](STAGE4B_LOBBY_SCHEMAS.md#0x6101-row-8--participant-minidata-broadcast) |
| 0x6402 X block: type LE32 + MAC6/pad (12 B) vs peer16 (20 B); most types have equal payload size, types 0/2/16 differ, 19–22 native-only | CONFIRMED static (native jump table vs PSP switch) | [0x6402](STAGE4B_LOBBY_SCHEMAS.md#0x6402-row-10--descriptor-plus-game-message-block) |
| Observed 0x6402 traffic is X type 10, an identical 16-byte slot on both builds | VERIFIED PSP runtime + CONFIRMED static | Same |
| 0x6402 type 10 is a conditional implementation candidate; 0x6101 is not ready | Assessment | [Readiness](STAGE4B_LOBBY_SCHEMAS.md#translation-readiness) |
