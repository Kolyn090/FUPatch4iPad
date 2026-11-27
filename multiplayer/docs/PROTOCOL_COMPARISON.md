# PPSSPP and native MHFU comparison

The initial source/Stage 3A table is retained below as history. The current actual-title assessment includes [Stage 3C](#stage-3c-actual-psp-title-comparison), [Stage 3D](#stage-3d-translation-contract) and the [compatibility matrix](COMPATIBILITY_MATRIX.md).

| Layer | Pinned PPSSPP source evidence | Native MHFU evidence | Interoperability consequence |
|---|---|---|---|
| Rendezvous | PRO product/group registry | GKMatchmaker request/completion paths recovered; Lobi social groups are a separate inspected path | Need a native room discovery and lifecycle bridge; no PRO scan equivalent recovered |
| Identity | Virtual MAC, nickname, product | GKLocalPlayer playerID copied into char[16] roster entries; actual authentication unknown | String-to-MAC/nickname/product mapping requires caller evidence |
| Groups | Eight-byte name plus group BSSID | Numeric playerGroup and playerAttributes 0xFFFF / 0xFFFF0000; actual room derivation unknown | These representations cannot be equated with PRO group/BSSID |
| Peer matching | PDP-based options and role decisions | GKMatch membership plus virtual type-2 connection messages / four slots | Full native slot/role handshake and Matching option correspondence unknown |
| Data | Direct PDP raw UDP; PTP plain TCP stream; opaque game bytes | GKMatch modes 1/0, native four-byte envelope, whole-record receive queues; gameplay serialization unknown | Framing/status/buffering differ before considering game payload compatibility |
| Reachability | P2P vs postoffice relay, offsets | SystemConfiguration reachability and GameKit; no surveyed direct POSIX socket imports | Availability flags do not establish matchmaking service health or permissions |
| Threads | MIPS waits and queued callbacks | Main-queue request dispatch, locked receive queues; historical UIKit background-thread assertion | Actual framework callback affinity and complete game executor contract unknown |

PPSSPP columns are **CONFIRMED** from the citations in [architecture](../analysis/psp/ARCHITECTURE.md), [packets](../analysis/protocol/PACKETS.md), [transport](../analysis/protocol/TRANSPORT.md) and [matching](../analysis/psp/MATCHING.md). Stage 3A native static observations are **CONFIRMED** in [NETWORKING.md](../analysis/ios/NETWORKING.md), [GAMEKIT.md](../analysis/ios/GAMEKIT.md) and [IMPORTS.md](../analysis/ios/IMPORTS.md); explicitly unknown fields remain **UNKNOWN**. The **VERIFIED** historical crash and room-selection observations remain in [Phase 15-A](../../docs/phases/research-phase15-online-guild-crash.md#device-observations-and-scope). Consequences and proposed substitutions are **INFERRED** research requirements.

MHFU regional product crosslinking permits the listed PSP editions to share this server's game namespace. It proves neither game payload equivalence across all releases nor native-client compatibility. The inspected code has no additional literal MHFU product/title special case in its generic client/Matching paths; external compatibility flags and transport code remain uninspected. [proAdhocServer.cpp, crosslinks, lines 187-189](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L187-L189) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L187-L189)) [sceNetAdhocMatching.cpp, compat flag in NetAdhocMatching_Start, lines 1712-1718](../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L1712-L1718) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L1712-L1718))

No conclusion about permanent remote-service shutdown follows from a native communication error. The report leaves authentication, routing, matchmaking implementation and remote availability open. [Native research record](../../docs/phases/research-phase15-online-guild-crash.md#device-observations-and-scope).

## Stage 2 LAN scope

**CONFIRMED.** Source closure for the legacy P2P data path now specifies direct UDP/TCP framing. The earlier missing-transport finding is resolved for that selected backend. Separate [relay questions](../analysis/protocol/TRANSPORT.md#relay-and-udp-alternatives) remain outside this pass. The network-format evidence is in [TRANSPORT.md](../analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification), with imported function/line references.

**INFERRED.** Treat three outcomes independently: a parsed control scan/join establishes control compatibility; an independently observed peer nonce exchange establishes that tested transport path; native/PSP MHFU gameplay requires game-message and simulation evidence. The [local experiment plan](ROADMAP.md#stage-2-minimum-viable-local-experiment-design) defines these gates.

## Stage 3A compatibility implications

The native game facades already expose port-oriented buffers and PSP-style `0x80410709` handling, making them **INFERRED** adapter candidates. They do not establish the actual PSP API subset or message equivalence. Native send status is not a PTP byte count, short native receives discard the remainder, peer identity is a string, and the four-byte native header is not present in PPSSPP's direct data framing. The [per-interface mapping](../analysis/ios/CLIENT_INTERFACE.md#stage-3a-native-candidate-mapping) records each gap. Lobi chat-group names and GameKit matching terms supply no substitute for PRO product/group/MAC and Matching packet evidence. No native/PSP payload equivalence, runtime compatibility or service-failure cause was demonstrated.

## Stage 3B native contract comparison

| Topic | Newly recovered native fact | PPSSPP / PSP consequence |
|---|---|---|
| API subset | Both PDP and all seven PTP-shaped lifecycle/data operations have direct game-wrapper callers | Native reliable transport is required by observed callers; actual PSP MHFU traces are still needed to establish its title-specific subset |
| ABI | 16-byte peers, two-byte port outputs, int32 length pointers, ignored timeout/flag controls | PSP has six-byte MACs; the proposed context/event API is not a drop-in ARM64 signature |
| Broadcast / identity | Exact twelve-X-plus-four-zero sentinel; local GameKit roster index 0; minimum-name leader selection | Needs a validated alias/MAC registry; do not send this sentinel as a PRO MAC |
| Rooms | Full uint32 group includes bit 30; local descriptor selection masks it | No recovered equivalence with PRO product[9], group[8] or BSSID |
| Application framing | Port 20001 has six-byte framed gameplay records; port 10000 has BE32 sequencing and 30-byte lobby header, with three bounded IDs recovered | These are game/application bytes, separate from native GameKit's four-byte envelope. PSP MHFU comparison must test them rather than assume translation or passthrough |
| Reliable handles | Four native slots; accept consumes/reuses listener slot; type-2 request/response carries port | PPSSPP PTP accepts into a distinct handle and has no such backend-added type-2 record |
| Buffering | Native send success reports complete requested length; short receives discard record remainder; game maintains its own framed accumulation | Adapter must handle partial TCP I/O and preserve caller-visible status/length; frame boundaries cannot be guessed from read calls |
| Session lifecycle | 32 matchProc dispatch entries, separate first-status/update/error values and authentication poll | Control registration, group membership, optional Matching and data readiness must remain distinct; no GameKit error cause or live service status is diagnosed |

Native facts are CONFIRMED static evidence in [ABI](../analysis/ios/NATIVE_ABI.md), [serialization](../analysis/ios/SERIALIZATION.md), [identity/rooms](../analysis/ios/IDENTITY_AND_ROOMS.md), [virtual connections](../analysis/ios/VIRTUAL_CONNECTIONS.md) and [state machine](../analysis/ios/STATE_MACHINE.md). Correspondence and adapter requirements are INFERRED. The [updated interface matrix](../analysis/ios/CLIENT_INTERFACE.md#stage-3b-native-integration-contract) records each native candidate and proposed MHNet mapping. PSP title payloads, Matching options/roles, host authority, runtime queues/timing and actual native/PSP equivalence remain UNKNOWN.

## Stage 3C actual PSP title comparison

Earlier sections retain the evidence available at each stage. The actual ELF now establishes the PSP subset and bounded protocol structures; the [compatibility matrix](COMPATIBILITY_MATRIX.md) is the current subsystem assessment. [PSP function equivalents](../analysis/psp/NATIVE_EQUIVALENTS.md) pair behavior, arguments and differences with the native implementation.

**CONFIRMED:** gameplay header of 6 bytes and complete/incomplete parser cases match; all 38 lobby table rows across five fields match. Ports 10000/20001 and indexed reliable ports 20000+participant index are connected to game send/connection paths. PSP uses actual PDP/PTP/ctl and MAC services; Matching/GameMode were not recovered as imports/direct callers in resident scope.

**CONFIRMED incompatible lobby framing:** PSP header of 20 bytes carries destination MAC[6] at 10..15; native header of 30 bytes carries peer[16] at 10..25. Repeat/unassigned/sentinel fields and body shift by 10. Prefix BE32 sequencing is a separate shared mechanism; local builder metadata and native GameKit envelope are not PSP wire bytes. ID 0x6701 has the same BE16+u8 body but different whole-record lengths. IDs 0x6402/0x6404 copy descriptors/minidata whose embedded fields are not completely established. [Field-level evidence](../analysis/psp/SERIALIZATION.md).

**Conclusion:** transport/lifecycle adaptation alone is insufficient; application-level lobby translation is required. A bounded translator appears plausible, but its sufficient scope is UNKNOWN. It must address identity, shifted boundaries, lengths, repeated-prefix sequence accounting, participant indices and embedded descriptors. Complete gameplay payload/quest authority, Q/A prefix selection versus numeric room mapping, PSP ordering/leader and callback timing remain open. No successful interoperability or current GameKit failure cause was established.

## Stage 3D translation contract

The [complete message matrix](../analysis/protocol/LOBBY_MESSAGE_MATRIX.md) separates14 empty bodies,3 bounded identity grammars,3 stateful roster messages and18 unresolved schemas/semantics. New evidence distinguishes fixed-header MAC6 from nested PSP identity containers8; native nested identities remain16. PSP identity decoders consume only six of those eight bytes in the proved rows. Descriptor/minidata bodies remain blocked, including changed PSP/native minidata size offsets+0xA0/+0xBA and participant strides 0xC8/0xEC.

Receivers compare strictly newer nonzero BE32 prefix values (PSP 0x088AD998, native 0x100218664); they do not compare an exact length-based successor. The proposed codec preserves prefixes, transactions/status and repeat/opaque/sentinel bytes, while converting header/body identities and lengths. [Exact bidirectional rules and fixtures](../analysis/protocol/LOBBY_TRANSLATION.md). Unknown rows are rejected, not passed through by a generic ten-byte deletion.

Native HR choices yield four keys 1e9..+3; valid codes preserve values1..999999999. Both paths can carry bit30 in the alternate Q/A context, so bit30 is not an HR/code discriminator. Both binaries retain24 same-format Q/A descriptors. Future explicit PSP group selection needs coherent native task/descriptor state, not a forced bijection with original GameKit numeric groups. [Room evidence](../analysis/protocol/ROOM_MAPPING.md).

Four anonymous gameplay-control inner bodies match with bounded guarded effects; no actual quest/movement body is thereby established as compatible. Game indices come from supplied session descriptors, not necessarily platform roster0 or discovery order. [Gameplay limits](../analysis/protocol/GAMEPLAY_COMPATIBILITY.md), [participant constraints](../analysis/protocol/PARTICIPANT_ORDERING.md).

The [implementation plan](IMPLEMENTATION_PLAN.md) is CONDITIONALLY READY for offline identity/allowlisted codec/direct-control/fake transport work. Descriptor/roster schemas, game authority, native lifecycle/ABI/thread/capacity and actual runtime operation traces remain prerequisites for full native/PSP hall integration. No runtime interoperability is claimed.
