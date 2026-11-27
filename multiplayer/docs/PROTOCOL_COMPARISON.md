# PPSSPP and native MHFU comparison

| Layer | Pinned PPSSPP source evidence | Native MHFU evidence | Interoperability consequence |
|---|---|---|---|
| Rendezvous | PRO product/group registry | GameKit and legacy Lobi referenced in existing research | Need a native room discovery and lifecycle bridge |
| Identity | Virtual MAC, nickname, product | Game Center authentication state unconfirmed | Mapping requires native caller evidence |
| Groups | Eight-byte name plus group BSSID | Native room identifiers/filters unknown | Cannot equate a server group and native room |
| Peer matching | PDP-based options and role decisions | Native handshake unknown | Acceptance/options may require translation |
| Data | Generic PDP/PTP/Matching/GameMode payload delivery | Native gameplay serialization unknown | Largest blocker to assuming compatibility |
| Reachability | P2P vs postoffice relay, offsets | Native transport/permission policy unknown | Choosing server host alone is insufficient |
| Threads | MIPS waits and queued callbacks | UIKit background-thread assertion observed | Recover native executor contracts before bridging |

PPSSPP columns are **CONFIRMED** from the citations in [architecture](../analysis/psp/ARCHITECTURE.md), [packets](../analysis/protocol/PACKETS.md), [transport](../analysis/protocol/TRANSPORT.md) and [matching](../analysis/psp/MATCHING.md). Native columns are **UNKNOWN** except the **VERIFIED** historical crash and room-selection observations in [Phase 15-A](../../docs/phases/research-phase15-online-guild-crash.md#device-observations-and-scope), lines 26–32. Consequences are **INFERRED** research requirements, not claims of already known native interfaces.

MHFU regional product crosslinking permits the listed PSP editions to share this server's game namespace. It proves neither game payload equivalence across all releases nor native-client compatibility. The inspected code has no additional literal MHFU product/title special case in its generic client/Matching paths; external compatibility flags and transport code remain uninspected. [proAdhocServer.cpp, crosslinks, lines 187-189](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L187-L189) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L187-L189)) [sceNetAdhocMatching.cpp, compat flag in NetAdhocMatching_Start, lines 1712-1718](../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L1712-L1718) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L1712-L1718))

No conclusion about permanent remote-service shutdown follows from a native communication error. The report leaves authentication, routing, matchmaking implementation and remote availability open. [Native research record](../../docs/phases/research-phase15-online-guild-crash.md#device-observations-and-scope).

## Stage 2 LAN scope

**CONFIRMED.** Source closure for the legacy P2P data path now specifies direct UDP/TCP framing. The earlier missing-transport finding is resolved for that selected backend. Separate [relay questions](../analysis/protocol/TRANSPORT.md#relay-and-udp-alternatives) remain outside this pass. The network-format evidence is in [TRANSPORT.md](../analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification), with imported function/line references.

**INFERRED.** Treat three outcomes independently: a parsed control scan/join establishes control compatibility; an independently observed peer nonce exchange establishes that tested transport path; native/PSP MHFU gameplay requires game-message and simulation evidence. The [local experiment plan](ROADMAP.md#stage-2-minimum-viable-local-experiment-design) defines these gates.
