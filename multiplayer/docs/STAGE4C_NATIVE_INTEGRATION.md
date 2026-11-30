# Stage 4C — native iOS integration assessment (read-only)

**Status:** architectural assessment only. Nothing is implemented, no hook exists, and nothing was run. Evidence labels follow the project convention. Native addresses refer to the identified MHFU iOS 1.00.11 image ([BINARY_IDENTITY](../analysis/ios/BINARY_IDENTITY.md)). Static findings come from the Stage 3A/3B/4B research linked below, not from new runtime observation.

**Goal of the stage sequence:** an actual iOS MHFU hunter, using its own game-generated hunter data, appears and moves inside PPSSPP's Gathering Hall. MHNet sits between the native game and a PRO server and translates native lobby datagrams to PSP form.

## 1. What Stage 4B already proved, and what changes natively

**Proven on the PSP side (Stages 4B.6.2–4B.6.4B):**
- the native-format lobby records MHNet constructs, translated by the codec, are accepted by actual PSP MHFU: hall entry, presence, status, state replies, movement and departure;
- the PDP bridge, Session and identity registry carry them correctly over a real PRO group.

**What changes natively.** The synthetic templates (hunter fields, pose, path) and MHNet's own lifecycle scheduler are **not needed**. The native game builds and sends every lobby record itself:
- 0x6201/0x6202/0x6101, from its own minidata builder `0x1001FDCCC`, real save data and lobby state machine;
- type 10/14/15, from its player object.

MHNet only has to deliver bytes between the game's networking boundary and the PDP bridge, translating identities, and provide what GameKit provided: identity, peers and matchmaking. The visibility and movement diagnostics become the **reference** for what a correct native exchange looks like.

## 2. Native networking hook boundary

The game reaches the network only through a small facade cluster at `0x10035F0C8`–`0x10035F30B` ([NATIVE_ABI](../analysis/ios/NATIVE_ABI.md)). That cluster calls into the Objective-C class `GameCenterSupport` ([GAMEKIT](../analysis/ios/GAMEKIT.md), [NETWORKING](../analysis/ios/NETWORKING.md)).

| Facade VA | Role | Downstream | Relevance |
|---|---|---|---|
| `0x10035F1A8` | PDP send (peer[16], port, payload, length) | `0x100456D44` → `sendUDP:playerID:` / `sendUDPALL:` (twelve-`X` sentinel = broadcast) | **Lobby send.** Port 10000 lobby queue (`0x10000E7E4`, `0x100218584`/`0x100218814`); port 20001 gameplay (`0x100008270`) |
| `0x10035F154` | PDP receive (peer[16] out, port out, payload, length in/out) | `0x100456E44` (dequeues GameKit type-0 records) | **Lobby receive**, polled by `0x100008634` and the lobby receive path |
| `0x10035F138` / `0x10035F13C` | PDP create / delete | `UdpOpen` / `UdpClose:` (refcount) | Endpoint lifetime |
| `0x10035F2AC`, `0x10035F2E4`, `0x10035F218`–`0x10035F294` | PTP receive/send/open/connect/listen/accept/close | `Tcp*` methods (GameKit virtual connections, [VIRTUAL_CONNECTIONS](../analysis/ios/VIRTUAL_CONNECTIONS.md)) | Gameplay/quests; **out of scope** for the hall |
| `0x10035F0C8`, `0x10035F100` | Local identity (copies roster entry 0, peer[16]) | `0x1004570DC` | Must return MHNet's local alias |

**Recommended boundary: the `GameCenterSupport` methods, not raw facade VAs.** That means swizzling the Objective-C selectors for authentication, matchmaking, roster and UDP send/receive.
- **Why:** it keeps the game's own code, register conventions and facade error mapping untouched (WOULD_BLOCK `0x80410709`, the length semantics). It also avoids binary branch patches near existing UI patches, and selectors are stable names in the metadata ([OBJC_METADATA](../analysis/ios/OBJC_METADATA.md)).
- **Fallback:** facade-level replacement keeps exactly the documented free-function ABI.

**Payload framing (UNKNOWN, first item to verify).** The game's lobby builder produces the native lobby datagram: BE32 prefix plus 30-byte records with a peer[16] destination. The four-byte GameKit envelope (type 0 plus port) is added *below* the facade by `GameCenterSupport` ([LOBBY_TRANSLATION](../analysis/protocol/LOBBY_TRANSLATION.md)). So the bytes crossing `sendUDP:`/the facade should be exactly what `PdpBridge::submit_lobby` consumes. This is INFERRED and must be confirmed by the first instrumentation run.

## 3. GameKit and Lobi responsibilities to replace or adapt

| Responsibility | Native today | MHNet replacement |
|---|---|---|
| Authentication / local identity | `GKLocalPlayer` auth handler; `localPlayerDidChange:` copies `playerID` into roster entry 0 (16 bytes, strncpy) | Report "authenticated". Local identity = MHNet's native alias (12 lowercase MAC hex + 4 NUL) for a configured locally administered MAC |
| Matchmaking / room | `matchMaking:` builds `GKMatchRequest` (2–4 players, numeric `playerGroup` from the selected room, attributes), `findMatchForRequest` on the main queue; `requestEnterHall` (`0x10022A35C`) selects the room ([IDENTITY_AND_ROOMS](../analysis/ios/IDENTITY_AND_ROOMS.md)) | PRO LOGIN / SCAN / CONNECT to MHP2Q0nn. The native room selection maps to the room index (mapping UNKNOWN; observe it first) |
| Roster / peer events | `match:player:didChangeState:` adds and removes char[16] entries (max 4); `getMatchPlayers:`; `isLeader` | Synthesize add/remove for PRO peers using their native aliases; departure on PRO DISCONNECT |
| UDP data | `sendUDP:`/`sendUDPALL:` (GKMatch mode 1); `match:didReceiveData:fromPlayer:` queues type-0 records | `PdpBridge::submit_lobby` (port 10000) / `receive_lobby` → the native receive queue; port 20001 dropped (no gameplay translation) |
| Reliable "TCP" slots | Type-1/2 GKMatch records, 4 slots | Not needed for the hall; later PTP stage |
| Reachability / errors / state machine | The `update` state machine consults auth, matching flags, roster, reachability and timeouts; error codes stored from GameKit | Must drive the same flags (matching, online, error status) without GKMatch objects. **The largest unknown** (see blockers) |
| Lobi | Legacy social and room UI integration ([LOBI](../analysis/ios/LOBI.md)) | Not needed for transport; UI paths left as patched in Phase 15-A |

## 4. Peer identity and discovery

- **Native peer IDs are opaque 16-byte strings,** compared with memcmp/strncmp. MHNet's alias format fits: ASCII, NUL-padded, unique per MAC. The twelve-`X` broadcast sentinel is already MHNet's broadcast alias, and the registry already converts aliases to MACs.
- **Local alias:** derived from a configured virtual MAC. The save-data ID was generated once at save creation from the GameKit identity bytes, so it is unaffected (stored, preserved opaquely).
- **Discovery:** PRO peer records → roster add, so the native lobby's 0x6003/0x6004/0x6005 and 0x6201/0x6202 logic runs as designed. The native leader rule (`isLeader`, lowest name) operates on aliases and must not elect itself wrongly; INFERRED harmless for the hall.

## 5. Game-owned participant and movement data

Everything is native-generated, so there are no templates:
- descriptor = save-block name (UTF-16; the native→PSP codec accepts only printable ASCII, so **the native hunter name must be ASCII**);
- minidata from the real save (equipment, appearance, save ID), with lobby status from the native state machine;
- type 10 from the player object every 20 frames, type 14/15 on slot assignment;
- 0x6205 + 0x6101 status 1 on leaving.

MHNet enables `experimental_hall` and forwards. Unsupported native records (guild-card types 2/3/16, other X types) are rejected and never forwarded; the 4B.4.8 analysis INFERS this is harmless. Coordinate and heading unit equivalence native ↔ PSP is still INFERRED (Stage 4B.4.6) and becomes testable here for the first time.

## 6. Threading and callback requirements

- **Game side:** the game polls PDP receive from its own loop (`0x100008634`; the lobby path) and sends synchronously through the facades. Callers expect immediate status and copy semantics (payload copied before return).
- **GameKit side:** request creation is main-queue dispatched; receive callbacks append to locked queues (`NSLock`). The framework callback thread is UNKNOWN.
- **MHNet:** a single-threaded pump, no internal threads. Recommended pattern:
  - run the ControlSocket step, `Session::advance_time`, the bridge pump and the receive drain from **one serial owner**: a dedicated serial dispatch queue or timer at about 10–20 ms;
  - hand data to the game via the same locked receive queue the game already polls;
  - native sends enqueue into MHNet through a lock-protected submission queue drained by the owner.

  This avoids calling MHNet from arbitrary GameKit or framework threads and never blocks the game thread on sockets.
- **Background and foreground:** iOS suspends sockets in the background. On resignActive: leave, linger, DISCONNECT. On return: fresh login only on explicit user action. No silent reconnection (consistent with Stage 4B rules).

## 7. MHNet library integration and iOS build

- **Library:** MHNet core is platform-neutral C++17. `mhnet_control_socket` and `mhnet_pdp_socket` use BSD sockets, which iOS supports. Build arm64 iOS static libraries (clang, iOS SDK, `-fno-exceptions` compatible paths to be checked) linked into one **injected dylib**, with a small Objective-C++ shim for swizzling.
- **Required MHNet changes (separately authorized):**
  - **LAN endpoints:** `ControlSocket` and the probe accept only 127.0.0.1/127.0.0.2 today. A native device reaches the PRO server and the PSP peer over the LAN, so allowlisted explicit LAN IPv4 endpoints are needed, with the same exact-bind discipline;
  - **local IPv4:** the PDP bridge binds the Session's local IPv4, which must be the device's LAN address;
  - **native-facing adapter:** an adapter (the conceptual API in [CLIENT_INTERFACE](../analysis/ios/CLIENT_INTERFACE.md)) between the shim and Session/PdpBridge.
- **Packaging:** the patcher (`mhfu_patch`) applies byte ranges, member add/remove and Info.plist changes. It does **not** yet insert a load command, so a new `LC_LOAD_DYLIB` capability (with Mach-O header space checks) is needed. The dylib ships as an added package member; signing follows the user's sideload re-signing.
- **Info.plist:** `NSLocalNetworkUsageDescription` (iOS 14+ local-network privacy) via the existing `info_changes`. No Bonjour services are needed for unicast UDP/TCP. Entitlements beyond standard networking are not expected (UNKNOWN until tested).

## 8. Native lifecycle and resource cleanup

Map native events to the proven Stage 4B lifecycle:

| Native event | MHNet action |
|---|---|
| Room selection | PRO login, scan, join |
| Peer add/remove | Roster updates |
| Lobby datagrams | Bridge |
| Hall exit (native 0x6205 + status 1) | Forward; then linger about 500 ms; DISCONNECT |
| `disconnect` / `matchEnd` | Bridge close, then PRO DISCONNECT and closure attestation |

The proven ordering is that the departure datagrams are read before PRO removal (4B.6.3B/4B.6.4B), and it must be preserved. Every terminal path closes UDP and TCP with confirmed-close accounting, as in the probe.

## 9. Existing patch compatibility

- **Byte ranges:** the current 36 to 39 byte ranges cover UI scale, safe area, HUD, analog, loading text, map, coating frame and null guards. None touches networking, so a swizzling dylib does not overlap them.
- **Phase 15-A** skips one UIKit view attachment so Online Guild room selection is reachable. The integration relies on that path.
- **Code caves:** none are needed if the dylib approach is used.
- **Re-verification:** after injection, the iPad layout features (safe area, controller support) must be re-checked, because load-order changes can affect early initialization.

## 10. Minimum instrumentation for the first native runtime experiment

**Stage 4C.1: observe only, no network behaviour change.** An injected dylib swizzles the `GameCenterSupport` methods (`sendUDP:playerID:`, `sendUDPALL:`, `match:didReceiveData:fromPlayer:`, `matchMaking:`, the `requestEnterHall` caller path, `localPlayerDidChange:`, the peer-state callback) to **log only**, then calls the originals. It logs:
- payload length;
- the first 34 bytes (prefix and native header);
- port, the destination class (sentinel or peer) and the thread.

Logs stay local; no hunter name or save data is printed. It answers:
1. **framing:** whether the bytes at the facade equal the native lobby datagram format the codec expects;
2. **room mapping:** room selection → `playerGroup` values;
3. which thread GameKit callbacks and game sends run on;
4. that injection preserves existing patch behaviour.

GameKit is unauthenticated offline, so 4C.1 may only reach the pre-matchmaking states. That alone confirms injection, threads and room values. Framing needs at least one lobby send, which may require 4C.2.

## 11. Proposed staged plan

| Stage | Scope | Exit criterion |
|---|---|---|
| **4C.0** | Static: complete the `GameCenterSupport` selector and flag inventory used by `update`; specify the shim interface; design the patcher `LC_LOAD_DYLIB` insertion and iOS build of MHNet; LAN endpoint policy | Reviewed design; no device run |
| **4C.1** | Logging-only injected dylib (above) on the user's device or iPad-on-Mac | Injection works; existing patches intact; room values, threads and (if reachable) framing observed |
| **4C.2** | Replace authentication, matchmaking and roster with MHNet ControlSocket (LAN PRO server); data still dropped | Native enters an online room as a PRO member of MHP2Q0nn; PPSSPP lists the native peer; clean leave |
| **4C.3** | Route port-10000 lobby datagrams through PdpBridge (`experimental_hall`) | **The native hunter appears in PPSSPP's hall**, and the PSP hunter appears natively, using real hunter data on both sides; clean departure |
| **4C.4** | Both directions of type 10/14/15 under real play | Native hunter moves smoothly in PPSSPP and vice versa; heading and unit equivalence confirmed visually |
| Later | PTP/gameplay translation for quests (separate research) | — |

Each stage needs separate authorization, follows the Stage 4B discipline (explicit opt-ins, bounded sessions, no silent reconnection, local-only logs), and is not a standalone game client.

## 12. Unresolved assumptions and blockers

1. **The native state machine without GKMatch.** `update` and the completion handlers check GameKit objects, flags, reachability and error codes. Faking them may need more than method swizzling, for example a stub GKMatch-like object. This is the main blocker, to be scoped in 4C.0.
2. **Facade framing:** INFERRED equal to the codec's native format; verify in 4C.1/4C.2.
3. **Room selection → PRO group mapping:** UNKNOWN.
4. **Injection mechanics:** load-command insertion, signing and device trust.
5. **LAN endpoints:** loopback-only restrictions in ControlSocket and the probe must be extended under the same exact-bind and allowlist discipline; iOS local-network permission flow.
6. **Threading:** framework callback threads UNKNOWN; the serial-owner design must be validated.
7. **Native hunter name must be printable ASCII** (codec rule), or a repertoire policy is needed.
8. **Unit equivalence** (coordinates and heading) native ↔ PSP: INFERRED.
9. **Guild-card traffic** from both sides is dropped: INFERRED non-gating.
10. **Known MHNet limitation:** a scheduler stall longer than the write timeout can time out the first queued datagram (Stage 4B.6.4A).
11. No mixed-platform session, long-duration synchronization or quest synchronization has been tested.
