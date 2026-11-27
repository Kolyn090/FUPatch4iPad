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
