# Native iOS/iPadOS integration boundary

**CONFIRMED.** PPSSPP imports PSP syscalls through registered HLE wrappers and hands opaque payloads to network operations. None of these seven files maps the native MHFU executable's GameKit/Lobi calls to PSP adhoc operations. **UNKNOWN.** Native packet layouts, session identifiers, peer roles, game-specific ports and supported language/revision combinations. [sceNetAdhoc.cpp, HLE registration, lines 5063-5092](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5063-L5092) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L5063-L5092)) [sceNetAdhoc.cpp, sceNetAdhocctl registration, lines 5361-5392](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5361-L5392) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L5361-L5392)) [sceNetAdhocMatching.cpp, sendBulkDataPacket, lines 409-459](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L409-L459) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L409-L459))

**VERIFIED (repository-recorded tester report).** Phase 15-A permits native Online Guild room selection after skipping one UIKit view attachment. Room entry still produces a communication error. This is evidence about that tested native build, not evidence of a working PPSSPP session. The report identifies GameKit and legacy Lobi integration and leaves Game Center authentication and service availability unresolved. The source for this historical claim is the [Phase 15-A report, Device observations and scope](../../../docs/phases/research-phase15-online-guild-crash.md#device-observations-and-scope), lines 26–32. No native address beyond that report's UI call site is proposed here.

| Boundary | Specifiable from inspected PPSSPP | Additional native evidence required |
|---|---|---|
| Identity | MAC[6], nickname[128], product[9]; MHFU region aliases | GameKit player identifier, display name, session key and mapping rules |
| Group discovery | Game-scoped alphanumeric group names; scan records and BSSID | Native room model, filters, capacity, host election and join state |
| Peer membership | Control peers versus Matching members | Native peer/session object ownership and delegate transitions |
| Data | PDP datagrams, PTP stream, matching BULK, GameMode replicated area | Actual game message headers, payload semantics, endianness, ordering and reliability |
| Lifecycle | Async login, scan/join events, timeout and cancellation | Native thread affinity, callback ABI, object lifetime and retry expectations |
| UI | No PPSSPP UI view attachment needed for peer protocol | Safe native room-selection integration, consent and error presentation |
| Platform | Generic socket and permission call sites | Actual iOS permission flow, plist/entitlements, networking API and background policy |

PPSSPP side is **CONFIRMED**, native side **UNKNOWN**. Evidence for each PPSSPP row is in the [client interface tables](CLIENT_INTERFACE.md) with source ranges. Table cells describing native data are investigation questions, not recovered structures.

## Proposed architecture, unimplemented

```mermaid
flowchart TB
    UI["Native room and player UI: existing behavior to recover"] --> BR["Proposed ABI and callback bridge"]
    GAME["Native MHFU simulation and serializer: unknown protocol"] --> BR
    BR --> STATE["Proposed identity, group and peer state"]
    BR --> CODEC["Possible game payload translation: unverified"]
    STATE --> CTL["PRO-compatible control client"]
    CODEC --> PEER["Selected peer transport and optional Matching"]
    CTL <--> S["PPSSPP control service"]
    PEER <--> P["PPSSPP peer or relay"]
    EXEC["Proposed serialized network executor"] -.-> BR
    EXEC -.-> STATE
```

**INFERRED.** The game bridge should sit at an observed networking abstraction that carries complete game messages and lifecycle events. Replacing a UI chat attachment or changing only server lookup cannot implement unknown gameplay semantics. If native and PSP message bodies differ, the CODEC box may require a stateful protocol translator. If gameplay rules differ, even a translator may be insufficient. The opaque data paths above explain this uncertainty.

## Platform questions

**UNKNOWN.** These files do not establish an iOS deployment contract for local-network privacy, multicast/broadcast permissions, raw socket availability, background execution, Game Center entitlement needs, distribution or signing. sceNetAdhocctlInit calls System_RequestLocalNetworkPermission; its comment concerns Android and the implementation is outside the import. It cannot justify an iOS entitlement claim. Determine the actual app networking APIs and consult current platform documentation during implementation. [sceNetAdhoc.cpp, sceNetAdhocctlInit permission request, lines 1935-1938](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L1935-L1938) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L1935-L1938))

**INFERRED.** Use a synthetic stable virtual MAC rather than depend on hardware identity, because getLocalMac reads emulator configuration. Proving uniqueness against PPSSPP's five-byte MAC comparison matters. The native identity mapping must be tested for collision and reconnect behavior. [proAdhoc.cpp, getLocalMac, lines 2098-2112](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L2098-L2112) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L2098-L2112)) [proAdhoc.cpp, isMacMatch, lines 156-161](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L156-L161) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L156-L161))

Stage 2 closes the PPSSPP direct-backend framing and legacy control-client questions. It adds no independently observed native game interface or runtime compatibility result. The prioritized [native procedure](INVESTIGATION_TARGETS.md#stage-2-prioritized-native-arm64-procedure) specifies which imports, buffers, state transitions and callbacks to examine next.
