# Native iOS/iPadOS integration boundary

**CONFIRMED.** PPSSPP imports PSP syscalls through registered HLE wrappers and hands opaque payloads to network operations. None of these seven files maps the native MHFU executable's GameKit/Lobi calls to PSP adhoc operations. **UNKNOWN.** Native packet layouts, session identifiers, peer roles, game-specific ports and supported language/revision combinations. [sceNetAdhoc.cpp, HLE registration, lines 5063-5092](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5063-L5092) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L5063-L5092)) [sceNetAdhoc.cpp, sceNetAdhocctl registration, lines 5361-5392](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5361-L5392) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L5361-L5392)) [sceNetAdhocMatching.cpp, sendBulkDataPacket, lines 409-459](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L409-L459) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L409-L459))

**VERIFIED (repository-recorded tester report).** Phase 15-A permits native Online Guild room selection after skipping one UIKit view attachment. Room entry still produces a communication error. This is evidence about that tested native build, not evidence of a working PPSSPP session. The report identifies GameKit and legacy Lobi integration and leaves Game Center authentication and service availability unresolved. The source for this historical claim is the [Phase 15-A report, Device observations and scope](../../../docs/phases/research-phase15-online-guild-crash.md#device-observations-and-scope), lines 26–32. The Stage 1/2 questions below are retained; Stage 3A's independently recovered native boundaries follow at the end.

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

## Stage 3A recovered boundary

**CONFIRMED static evidence.** The [common-baseline image](BINARY_IDENTITY.md) contains buffer/length/port/peer-string facades around `0x10035F154`–`0x10035F2E4`, ObjC wrappers around `0x100456D44`–`0x1004570DC`, and `GameCenterSupport` methods over GKMatch. [NETWORKING.md](NETWORKING.md) traces outbound type-0/type-1 messages, a four-byte GameKit envelope and the inbound delegate/queue/copy paths. [FUNCTIONS.md](FUNCTIONS.md) records argument moves, selected callers, result handling and analysis limits.

**INFERRED.** This game-facing facade is a stronger replacement candidate than the social UI layer. Preserve its caller-visible status codes, copied lengths, peer identity and lifecycle expectations while determining which PPSSPP services actually correspond. The [candidate mapping](CLIENT_INTERFACE.md#stage-3a-native-candidate-mapping) does not authorize or implement a binary hook.

Native and PSP direct transports already differ: GameKit messages carry a native envelope and player strings, native short receives discard remainders, and native reliable send returns an error-pointer boolean. PPSSPP direct PDP supplies raw payload/source identity from its peer registry; PTP is a byte stream with partial counts. These differences require explicit adapter policy even if gameplay bodies eventually match. No such match has been established.

Lobi initialization is a separate account/social-group/chat/UI path in the inspected chain. [LOBI.md](LOBI.md) verifies all six supplied historical sites and preserves the Thread 2 crash report. The historical crash establishes a UI execution defect in that tested build, not a networking wire format or complete scheduler contract. Current service health, authenticated session status, full native lifecycle, product/group/MAC mapping and gameplay compatibility remain **UNKNOWN**. Broader platform/deployment questions above remain open.

## Stage 3B contract recovery

The consumed ARM64 register lanes and length/peer/port effects are now [documented exactly where observable](NATIVE_ABI.md). Both PDP-shaped and PTP-shaped functions have direct game-wrapper callers, including open/connect and listen/accept. Native PTP accept reuses the listener slot; the game reports complete requested sends on success and maintains its own framed receive accumulation. [VIRTUAL_CONNECTIONS.md](VIRTUAL_CONNECTIONS.md) recovers the four-slot lifecycle and its limitations.

[SERIALIZATION.md](SERIALIZATION.md) separates the GameKit envelope from a six-byte gameplay header on logical port 20001 and lobby/control sequencing plus a 30-byte record header on port 10000. It records three bounded lobby message identifiers and explicit big-endian field writers. Payloads are no longer wholly opaque at the framing boundary, but full gameplay commands and their PSP equivalence remain UNKNOWN.

[IDENTITY_AND_ROOMS.md](IDENTITY_AND_ROOMS.md) establishes the twelve-X sentinel, local GameKit roster entry 0, minimum-name leader selection and bit-30/numeric-group behavior. [STATE_MACHINE.md](STATE_MACHINE.md) records the 32 dispatch entries, request/completion/status paths and the separate authentication polling contract. A hall task reads/sets Lobi status after matching but advances regardless of nonzero Lobi status at the inspected site; this is coordination rather than a recovered Lobi-account prerequisite for GameKit transport. It does not prove every later social/UI dependency absent.

The [minimum candidate surface](CLIENT_INTERFACE.md#smallest-complete-candidate-surface) combines data, identity, roster and lifecycle functions at the higher C boundary. Preference for this surface is INFERRED, and original typedefs/ignored argument types or runtime hook safety are not VERIFIED. The unknown PSP game protocol, numeric room/product/MAC namespace, peer authority and live callback ordering still block a replacement implementation or interoperability claim. No native code or production behavior was changed.

## Stage 3C required application boundary

The [actual PSP executable comparison](../psp/NATIVE_EQUIVALENTS.md) now establishes common six-byte gameplay framing and matching lobby constructor keys, plus a confirmed incompatible lobby header: **20-byte PSP/MAC6 versus 30-byte native/peer16**. Application translation is therefore required in addition to transport and lifecycle replacement. Removing only the GameKit envelope cannot resolve it. [Field evidence](../psp/SERIALIZATION.md), [current compatibility matrix](../../docs/COMPATIBILITY_MATRIX.md).

The prior higher C boundary remains a candidate for native caller isolation, but a codec must also receive the packet schema and identity/participant context. It must translate destinations/broadcast, shifted fields, lengths, sequence accounting and any differing descriptor/body fields in both directions. Whether that codec can stay limited is UNKNOWN; copied bodies and full gameplay/quest semantics are not proven equal. The four-slot native contract and separate PSP accepted descriptor require explicit ownership adaptation.

The PSP resident subset supports PDP/PTP/ctl, identity and callbacks; no Matching/GameMode import/direct call was found within available code. PSP Q/A prefix-selector semantics, numeric-room/bit30 relationship, ordering/leader authority and runtime executor/lifecycle confirmation remain gates. No source dependency, executable, production patch or hook was changed. Neither a live service diagnosis nor successful interoperability is established.
