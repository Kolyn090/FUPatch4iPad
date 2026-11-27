# Architecture and source index

**CONFIRMED.** PSP game calls enter registered HLE wrappers, which validate emulated memory, update shared state and delegate control traffic to external adhocctl routines and data traffic to Transport(). The built-in PRO server and postoffice relay are separate optional services. Matching is implemented on PDP; GameMode uses a periodically scheduled PDP exchange. [sceNetAdhoc.cpp, HLE tables, lines 5063-5092](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5063-L5092) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L5063-L5092)) [sceNetAdhoc.cpp, __AdhocctlNotify, lines 606-665](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L606-L665) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L606-L665)) [sceNetAdhoc.cpp, SetupAdhocRelayMode, lines 1504-1567](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L1504-L1567) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L1504-L1567)) [sceNetAdhocMatching.cpp, NetAdhocMatching_Start, lines 1706-1774](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L1706-L1774) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L1706-L1774)) [sceNetAdhoc.cpp, __GameModeNotify, lines 430-589](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L430-L589) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L430-L589))

```mermaid
flowchart TB
    Game["Original PSP game: room logic and gameplay payloads"] --> API["PSP networking HLE wrappers"]
    API --> CTL["adhocctl state and event scheduler"]
    API --> MATCH["Matching state, options, callbacks"]
    API --> GM["GameMode master and replicas"]
    MATCH --> PDP["PDP datagram API"]
    GM --> PDP
    API --> PDP
    API --> PTP["PTP stream API"]
    CTL --> EXT["Imported external adhocctl session library"]
    EXT <--> SERVER["PRO server: product and group registry"]
    PDP --> TRANS["Imported transport interface"]
    PTP --> TRANS
    TRANS --> DIRECT["P2P backend"]
    TRANS --> RELAY["Postoffice backend and relay"]
    RELAY -. "distinct service from control server" .-> SERVER
```

## Responsibility split

| Component | Implemented responsibility | Outside its demonstrated responsibility |
|---|---|---|
| PRO server | Validate login, normalize product, enumerate groups, notify peers and BSSID, expire clients, chat | MHFU rules, game payload translation, peer Matching acceptance |
| PPSSPP HLE | Translate PSP calls, memory and errors, timers, peer lists, socket queues, Matching/GameMode, callbacks | Inventing game packet meanings |
| Transport dependencies | Backends selected by HLE, actual session/socket operations | Direct formats resolved in Stage 2; relay implementation deferred |
| Original PSP game | Supplies payloads, option bytes, peer decisions and API parameters | Full behavior cannot be derived from generic HLE alone |
| Proposed native adapter | Reproduce selected peer/control contracts plus game ABI bridge | Native addresses, packet equivalence and active services remain unknown |

**CONFIRMED** for the first three call-site responsibilities, **INFERRED** for the game's higher-level role, and **UNKNOWN** for native equivalence. [proAdhocServer.cpp, server_loop, lines 1954-2077](../../references/ppsspp/Core/HLE/proAdhocServer.cpp#L1954-L2077) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L1954-L2077)) [sceNetAdhocMatching.cpp, SelectTarget and SendData, lines 1811-1948](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L1811-L1948) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L1811-L1948)) [sceNetAdhocMatching.cpp, SendData, lines 2359-2428](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L2359-L2428) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L2359-L2428)) [sceNetAdhoc.cpp, sceNetAdhocPdpSend, lines 2180-2408](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L2180-L2408) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L2180-L2408))

## Source index

All seven requested files were inspected by declarations, function index and cross-file paths. Large title/crosslink tables and platform/savestate code were reviewed for relevant dependencies. The cited ranges are the evidence for claims, rather than a claim that this subset can build independently.

| File | Analysis entry points |
|---|---|
| proAdhoc.h | Packed control declarations, PSP/host structures, matching constants, shared state |
| proAdhoc.cpp | Friend registry, identity resolution, matching queues/timeouts, control login/poll/keepalive |
| proAdhocServer.h | Server user/game/group node ownership and limits |
| proAdhocServer.cpp | Crosslinks, login, connect/disconnect, scans/chat, TCP listener and parser |
| sceNetAdhoc.h | Scheduler request types, API declarations, server-list modes, Discover structures |
| sceNetAdhoc.cpp | Registered PSP API families, transport selection, blocking waits, callbacks, GameMode and Discover |
| sceNetAdhocMatching.cpp | Context lifecycle, serialization/parsing, role/state logic and callbacks |

The file hashes below identify the imported bytes actually inspected. The pin and copyright provenance are recorded in [UPSTREAM.md](../../references/ppsspp/UPSTREAM.md) and [THIRD_PARTY_NOTICES.md](../../../THIRD_PARTY_NOTICES.md).

| Imported file | SHA-256 |
|---|---|
| proAdhoc.h | `206d50f01cb231d70a27cd6ced372e42c374ce5ac7441016a3e61b2609f317b2` |
| proAdhoc.cpp | `d4e5ff13fded02bb3f98f309ae561a3f0383c460c5a55803d69fcb4563b5d7a2` |
| proAdhocServer.h | `b1a06b3027ad028456ca5f7ea73988007942c759e9bd36f570750ffb0a07bdb0` |
| proAdhocServer.cpp | `6023d838b040b314c0b1da5ed4fba36a154e6b1b8b87a12dfe9fe6e1aad9fe82` |
| sceNetAdhoc.h | `0b7d67cabf674c833a6a44492d9a4fb6268147411d570c94359331b3f601bd34` |
| sceNetAdhoc.cpp | `961498f4c393fe7e36e6c29ea70b05ea17e02c85db724fd7ec3d38202fd105c1` |
| sceNetAdhocMatching.cpp | `61b9e7ddaa18868e3f9ce3f30825d5258dab6c7c493194832cf519135dea6b13` |

## Stage 2 source closure

The original seven-file inventory above is retained as the Stage 1 checkpoint. Stage 2 adds 19 source/header files and one submodule license. [UPSTREAM.md](../../references/ppsspp/UPSTREAM.md#stage-2-legacy-p2p-dependency-import) records every imported path, source repository/revision and checked blob ID. This includes the actual direct backend AdhocTransportP2P.cpp, the external control client and POSIX socket backend, base networking setup and exact error constants. The complete local experiment specification is now bounded to the legacy direct LAN path. Relay and native game integration remain separate.
