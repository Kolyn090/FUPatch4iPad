# Stage 4C — native iOS integration design (Stage 4C.0, static)

**Status:** architectural design only. No hook, dylib, IPA change or run exists.
- Evidence labels follow the project convention.
- Native addresses refer to the identified MHFU iOS 1.00.11 image ([BINARY_IDENTITY](../analysis/ios/BINARY_IDENTITY.md)).
- Stage 4C.0 re-verified the native interface from the local disassembly, ObjC metadata and selector references. The full inventory, wrapper map and ownership table are in [GAMECENTERSUPPORT_SURFACE](../analysis/ios/GAMECENTERSUPPORT_SURFACE.md).
- This document holds the design decisions built on that inventory.

**Goal:** an actual iOS MHFU hunter, using its own game-generated data, appears and moves in PPSSPP's Gathering Hall. MHNet sits between the native game and a PRO server.

## 1. Baseline and what changes natively

- **Baseline:** commit `e1c7688` (Stage 4B.6.4B), clean tree.
- **Proven on the PSP side (4B.6.2–4B.6.4B):** codec-translated native-format lobby records are accepted by actual PSP MHFU (entry, presence, status, state replies, movement, departure) over a real PRO group.
- **What changes natively.** The native game generates every lobby record itself:
  - minidata builder `0x1001FDCCC` from real save data;
  - type 10/14/15 from its player object;
  - its own departure sequence.

  So the synthetic templates and MHNet's diagnostic scheduler are **not used** natively. MHNet's job shrinks to:
  - transport and translation of the bytes the game already produces;
  - providing what GameKit provided: identity, roster, room membership and completion signals.

  The 4B diagnostics remain the **reference** for a correct exchange.

## 2. Verified native interface (summary)

From [GAMECENTERSUPPORT_SURFACE](../analysis/ios/GAMECENTERSUPPORT_SURFACE.md), all CONFIRMED:
- **13 facades** at `0x10035F0C8`–`0x10035F308`, each with **one game caller** in the game net-wrapper layer `0x100217460`–`0x100217F00`. The two identity facades are the exception: each serves several callers.
- **27 C wrappers** at `0x100456980`–`0x100457198`. Each is `[GameCenterSupport sharedManager]` + one selector (or a short fixed sequence).
- **An exhaustive scan** of the `GameCenterSupport` class reference shows no other game code talks to the object. The only exception is singleton creation in `-[AppDelegate applicationDidFinishLaunching:]`.
- **Lifecycle callers into the wrappers:**
  - `applicationDidEnterBackground:` (cancel/force-disconnect, then `update`);
  - `BackGroundGCDisconnectTimer:`;
  - `AudioSessionDelegate beginSuspend:`/`beginSuspendFailur:`.
- **The rest of the object's state** changes only through GameKit callbacks (auth handler, `findMatchForRequest` completions, `match:player:didChangeState:`, `match:didReceiveData:fromPlayer:`, `match:didFailWithError:`).

**Therefore the complete game ↔ backend contract is:** the selector set used by the 27 wrappers, plus the values those selectors return. That is the property the boundary decision rests on.

## 3. Integration-boundary comparison

| Criterion | A. Swizzle every `GameCenterSupport` selector the wrappers use (replace backend) | B. Replace the 13 facades (binary branch patches) | C. Hybrid: swizzle the lifecycle, roster and UDP selectors; leave TCP/PTP selectors original |
|---|---|---|---|
| Hooks | About 25 instance methods via `method_setImplementation` on one class | 13 VA patches reimplementing the free-function ABI | About 20 methods (A minus Tcp*) |
| State-machine compatibility | Replaces `update` with an MHNet-driven implementation of the same return contract; the GameKit machine is bypassed | **Insufficient alone:** lifecycle (`update`, `firstMatchMakingFlg`, `matchOnline`, roster) is reached through wrappers, not facades, so the GameKit machine still runs and fails | Same as A for the hall |
| Object ownership | The singleton stays (allocated by the game); no GameKit objects are created; game-visible values (class 1) live in the adapter | Facades own nothing, but the GameKit object still drives the lobby | As A |
| ABI risk | ObjC method type encodings are known from metadata | Hand-written arm64 at hardcoded VAs; register conventions per facade | Low |
| Threading risk | Methods are called on game and AppDelegate threads; the adapter must marshal (section 7) | The same, plus GameKit callbacks continue | As A |
| Patch compatibility | No byte ranges touched; independent of the 36–39 UI ranges | New `__text` byte ranges | As A |
| Hardcoded addresses | None at runtime (selectors and the class looked up by name) | 13 VAs, version-specific | None |
| Instrumentation | Natural: log entry, arguments and return of each selector (4C.1 uses exactly this) | Requires trampolines | Natural |
| Failure behaviour | If the adapter cannot start, `update` and the first flag return the game's existing failure values (-1), so the game shows its normal error | Partial patches can leave the GameKit machine half-driven | As A; untouched TCP selectors keep their original "not connected" failure |
| Maintainability | One adapter class mirroring the selector list | Version-pinned assembly | Best |

**Recommendation (evidence-supported; PROPOSED for implementation): C, the hybrid selector-level boundary.**
- **It is the smallest reliable boundary.** The 27-wrapper block is the game's only contract (CONFIRMED). Facades alone (B) cannot replace lifecycle, because `update`, `isFirstMatchMaking`, `matchOnline` and the roster wrappers do not pass through facades.
- **What gets swizzled:**
  - lifecycle: `authenticatePlayer`, `authenticated`, `isAuthenticatePlayer`, `initMatchMaking`, `setMatchOnline:`, `setMatchProc:`, `setFirstMatchMakingFlg:`, `isFirstMatchMaking`, `update`, `matchEnd`, `matchCancel`, `setForceDisconnectFlg:`, `matchOnline`, `setPlayerGroup:`;
  - roster: `getMatchPlayers:`, `deletePlayer:`, `deleteAllPlayerPerson`;
  - UDP: `UdpOpen`, `UdpClose:`, `matchingFlg`, `sendUDP:playerID:`, `sendUDPALL:`, `receiveUDP:maxLength:sender:recvPort:`.
- **TCP stays original.** The hall does not use PTP (gameplay-only callers, CONFIRMED).
- **No fake GameKit objects and no swizzling of GameKit classes.** GameKit is simply never asked to authenticate or matchmake, because `authenticatePlayer` and the `update` request states are replaced.

**What would invalidate the recommendation (check in 4C.1):**
1. A game path reaching `GameCenterSupport` through a dynamically built selector, or another class touching GameKit directly (the static scan found none).
2. `update` side effects the game depends on beyond its return value and the first flag (none seen).
3. The lobby task requiring Lobi status transitions driven by GameKit state (`0x10000F100` reads the roster to set Lobi status; [STATE_MACHINE](../analysis/ios/STATE_MACHINE.md)).
4. GameKit-originated calls before the swizzle is installed. The swizzle must be installed in the dylib constructor, before `applicationDidFinishLaunching:` creates the singleton.
5. Inlined callers bypassing the wrappers (not observed).

## 4. Architecture

```mermaid
flowchart TB
    subgraph Game["MHFU iOS game (code unchanged)"]
        L["Lobby task / hall UI"]
        N["Lobby send queue and receive poll"]
    end
    subgraph Dylib["Injected dylib (Objective-C++)"]
        S["Swizzled GameCenterSupport selectors (adapter)"]
        Q["Bounded queues: submit, deliver; immutable state snapshot"]
        O["Serial owner queue: one MHNet context"]
    end
    subgraph MHNet["MHNet static libraries"]
        C["ControlSocket (PRO TCP)"]
        SE["Session and PeerRegistry"]
        P["PdpBridge (UDP 10000) with experimental_hall codec"]
    end
    L -->|"C wrappers"| S
    N -->|"facades then C wrappers"| S
    S <--> Q
    Q <--> O
    O --> C
    O --> SE
    O --> P
    C <-->|"LAN TCP"| PRO["PRO server"]
    P <-->|"LAN UDP"| PSP["PPSSPP PSP MHFU"]
```

Swizzled methods never touch sockets. They read the snapshot or push into bounded queues and return immediately.

## 5. Native lobby packet flow and framing

```mermaid
sequenceDiagram
    participant G as Game lobby send queue
    participant F as Facade 0x10035F1A8
    participant W as Wrapper 0x100456D44
    participant A as Adapter sendUDP or sendUDPALL
    participant O as Owner and MHNet
    participant R as Adapter receiveUDP
    G->>F: peer16, port 10000, payload, len
    F->>W: sentinel memcmp gives nil playerID for broadcast
    W->>W: matchingFlg gate, envelope type 0 and port LE, then payload
    W->>A: NSData of envelope plus payload
    A->>A: check type 0 and port, strip 4 bytes, copy payload
    A->>O: submit destination alias or broadcast, port, payload copy
    O->>O: PdpBridge submit_lobby, codec native to PSP
    O->>O: receive_lobby, codec PSP to native
    O->>R: deliver sender alias, port 10000, native payload
    R->>G: copy min of capacity and length, sender16, port; empty returns 0 so WOULD_BLOCK
```

**Envelope rule (decision):**
- **Outbound:** the adapter receives *envelope + payload*, because the envelope is built in the unswizzled C wrapper before `sendUDP:`. It **strips** exactly 4 bytes after checking byte 0 == 0 and port == 10000, and hands only the payload to MHNet. Port 20001 (gameplay) is dropped with a counter.
- **Inbound:** the swizzled `receiveUDP:maxLength:sender:recvPort:` serves records from MHNet's delivery queue **directly**. No envelope is recreated, because the envelope's only consumer was the original `receiveUDP:`, which is replaced. `_recvDataUDP` is not used, so there is no double delivery.
- **Result:** there is exactly one framing layer (the native lobby datagram), one translation (the codec in `PdpBridge`) and one delivery path.
- **Length checks:** outbound length must be ≥ 4 and the payload no longer than the codec's native maximum. Inbound copies `min(maxLength, len)`, matching the original truncation semantics (CONFIRMED). The record is removed even when truncated, as in the original.
- **Ownership:** NSData bytes are copied into an owned buffer before return. Delivered buffers belong to the delivery queue until copied into the game buffer.
- **Payload format (INFERRED; the first observation target):** the payload equals the native lobby datagram the codec expects (BE32 prefix + native records).

## 6. Identity, roster and room

**Identity:**
- **Local alias:** MHNet's native alias for a configured locally administered virtual MAC (12 lowercase hex + 4 NUL = 16 bytes).
- `getMatchPlayers:` copies the 68-byte `gcMatchingInfo` block (four 16-byte names + count) under a lock (CONFIRMED: type encoding plus `memcpy` 0x44 at `0x100455B18`). Entry 0 is local.
- **Remote entries:** aliases of PRO peers in the joined group, maximum 3, in join order.
- **Save format untouched:** the save-data ID was minted at save creation and is stored opaquely.
- **Sentinel:** twelve-`X` = broadcast, already MHNet's broadcast alias.

**Roster semantics:**
- Peer add/remove come from Session state on the owner queue. The adapter publishes an immutable roster snapshot under one lock, which `getMatchPlayers:` copies.
- `deletePlayer:` / `deleteAllPlayerPerson` affect only the published view (the game uses them when it drops a member). They never disconnect PRO peers.
- **Minimum population (INFERRED from states 4 and 6):** the original machine signals success (`firstMatchMakingFlg` = 2) only with roster count > 1. The adapter mirrors that: success when the local member plus at least one PRO peer is present, failure (-1) after a bounded timeout. Solo hall presence is out of scope for 4C.2.

**Room mapping:**
- `requestEnterHall` (`0x10022A35C`) passes its selection to `setPlayerGroup:` unchanged.
- Observed sources are `GameSys+0x68614`, `n | 0x40000000` for n in 1,000,000,000…1,000,000,003, and user-entered values 1…999,999,999 (CONFIRMED).
- **There is no numeric relation to MHP2Q0nn,** and the displayed hall number is not assumed to equal the PRO index.
- **Design:** an explicit configured table `playerGroup → RoomSelection`. Unknown values are refused (the first flag becomes -1, with no silent default).
- **4C.1 logs** every `setPlayerGroup:` value together with the hall the operator chose. That is the minimum logging needed.

## 7. Threads and lifecycle

- **One owned MHNet context** on a serial dispatch queue (the owner) with a 10–20 ms timer that:
  - steps ControlSocket;
  - calls `Session::advance_time`;
  - pumps PdpBridge;
  - drains submissions;
  - publishes snapshots.

  No MHNet call happens off the owner.
- **Game-facing methods** (game thread; AppDelegate on main) take a short lock, push or pop, and return. They never wait on the owner.
- **Bounded queues:**
  - submit: 64, refused when full, so the wrapper returns nonzero, the facade returns -1 and the game's resend path retries;
  - deliver: 64, drop oldest, matching the original `_recvDataUDP` policy (CONFIRMED).
- **No game structures are written from the owner.** The only shared data are the adapter's queues and snapshot.
- **`update` contract:**
  - -1 when `matchOnline` is false;
  - otherwise it reflects the owner snapshot: 0 while pending, with `firstMatchMakingFlg` 0 → 2 on joined + peer, and -1 on failure;
  - -10000 once on forced disconnect, which mirrors state 31 (CONFIRMED codes).
- **Startup:** create the context lazily at `setMatchProc:1`/`18`, after `setPlayerGroup:`.
- **Cancellation** (`matchEnd`; the cancel wrapper with `setFirstMatchMakingFlg:-2`): the owner forwards the game's own departure datagrams already queued, waits the 500 ms grace, then sends PRO DISCONNECT with close attestation (the proven 4B ordering).
- **Repeated hall entry:** each entry creates a fresh generation, and stale deliveries are discarded by generation.
- **Background:** the existing AppDelegate path already calls the cancel wrapper with force-disconnect and then `update` (CONFIRMED). The adapter treats that as an immediate teardown and never reconnects silently.
- **Failed connection:** a bounded connect timeout leads to flag -1, and the game shows its normal failure.
- **Runtime assumptions to verify:**
  - the game-thread identity and the AppDelegate calling thread;
  - that `update` is polled regularly from the lobby task;
  - that the hall-entry-to-first-send timing fits the timeouts;
  - that no GameKit callback fires when auth and match requests are never made.

## 8. iOS build and injection feasibility

| Item | Finding |
|---|---|
| Architecture | Thin arm64 (CONFIRMED). The dylib is arm64 only |
| Deployment target | App minimum iOS 7.0, SDK 13.0 (CONFIRMED). MHNet uses `std::get` on `std::variant` and exception handling (`bad_alloc` catches), which libc++ availability gates to iOS 12+, so **the dylib minimum is iOS 12** (INFERRED; current devices are far newer) |
| C++ runtime | The app already links `libc++.1.dylib` (CONFIRMED). Build MHNet as static libs with `-std=c++17`, exceptions on, `-fvisibility=hidden`, linked into one dylib that exports nothing but a constructor |
| Adapter | Objective-C++ (`.mm`) using the runtime API only (`class_getInstanceMethod`, `method_setImplementation`), with no GameKit linkage |
| Load command | 40 load commands, `sizeofcmds` 5,104, `__text` at file offset `0x764C`. That leaves about 25 KB of zero bytes, of which 11,248 bytes before the former encrypted range at `0x4000` count as structural capacity (Stage 4C.1A), which fits `LC_LOAD_DYLIB @executable_path/Frameworks/<dylib>` (CONFIRMED arithmetic) |
| Patcher | **Stage 4C.1A added** opt-in `patch --inject-dylib` and read-only `macho-check` ([STAGE4C1A_DYLIB_INJECTION](STAGE4C1A_DYLIB_INJECTION.md)): structural padding check, append-only `LC_LOAD_DYLIB`, `LC_CODE_SIGNATURE` left to the re-signer. Validated on a local copy of the real executable; `otool -l` differs only by the new command |
| Signing | The patcher outputs an unsigned IPA, re-signed by AltStore/Sideloadly (README). These sign embedded dylibs in `Frameworks/` (INFERRED from their documented behaviour; to verify) |
| Entitlements | The re-signed build very likely lacks the Game Center entitlement (INFERRED). That favours bypassing GameKit. No entitlement is needed for BSD sockets |
| Local network | iOS 14+ asks for local-network permission on the first LAN traffic: add `NSLocalNetworkUsageDescription` through `info_changes`. Bonjour keys are not needed |
| iPad patches | Byte ranges are UI-only. Phase 15-A keeps Online Guild reachable. The dylib touches none of them; layout must be re-verified after injection |
| Logging-only dylib | Feasible with the same packaging. It needs no MHNet, no networking and no local-network prompt |

## 9. LAN audit (exact adaptations for an authorized iOS ↔ Mac LAN experiment)

| Location | Today | Needed |
|---|---|---|
| `mhnet/src/control_socket.cpp:15-16`, `:96` (`create_owner`) | Server must be 127.0.0.1; source 127.0.0.1/127.0.0.2 | An explicit allowlist: one configured server IPv4 and one configured local source IPv4 (private or link-local only); reject public addresses |
| `mhnet/src/control_socket.cpp:213-217` (verify stage 2) | Effective local IP must equal the source or loopback | Equal to the configured source (keep exactness) |
| `mhnet/src/pdp_socket.cpp:90` | Exact bind to the Session local IPv4 | Unchanged (already exact) |
| `mhnet/tools/pro_probe.cpp:115-116, 135, 157, 220-221, 328`; `mhnet/tools/pdp_capture.cpp:66` | Probe validation for 127.0.0.1/127.0.0.2 | The probe stays loopback; the native adapter has its own option validation |
| Session / registry | Already accept LAN peers (4B.4.8 capture) | Keep the expected-peer restriction option |

**Preserve:**
- explicit destinations;
- one bounded control connection;
- the expected-peer restriction;
- generation checks;
- confirmed-close ownership;
- `experimental_hall` off by default;
- no public PRO;
- no unrestricted listening.

## 10. Technical debt (recorded separately, not fixed)

1. The probe report omits `outbound_total` (cap enforcement is correct).
2. A scheduler stall longer than the write timeout times out the next queued send (4B.6.4A).
3. Long-duration synchronization is unverified.
4. Post-movement type 15 is verified offline only.

**None blocks the logging-only dylib,** which links no MHNet. Items 2 and 3 matter from 4C.3 on, because app suspension can delay the owner queue.

## 11. Stage 4C.1 proposal (logging only)

**Objectives:**
- the dylib loads;
- no offline regression;
- the iPad layout is intact;
- record every call to the wrappers' selectors and the GameKit delegate callbacks (selector, arguments, return, thread ID), `setPlayerGroup:` values, and the `update` return and `firstMatchMakingFlg` sequence;
- if reachable: outbound envelope + payload length and the first 34 bytes.

**Constraints:**
- each swizzle calls the original implementation and returns its result unchanged;
- no authentication replacement, matchmaking, packet injection, PRO or MHNet linkage;
- logs go to an app-container file. Nothing beyond 34 payload bytes is logged, and no hunter name or save data (neither occurs in that range).
- The original failure (likely the missing Game Center entitlement) probably stops progress before any send. That is an accepted limitation: framing observation then moves to 4C.3.

**Build identity:** a separate display name and version suffix (for example "MHFU-log"), a separate IPA filename, and the existing patched IPA kept unchanged.

**Rollback:** reinstall the unchanged patched IPA. The dylib writes nothing outside its log file, and the save format is untouched.

**Prerequisites (each separately authorized):**
- the patcher `LC_LOAD_DYLIB` capability, as an opt-in patch variant (done in Stage 4C.1A);
- the dylib build;
- a device run.

## 12. Revised roadmap

| Stage | Scope | Exit criterion |
|---|---|---|
| **4C.0** | This design | Reviewed |
| **4C.1A** | Patcher load-command insertion (done, [details](STAGE4C1A_DYLIB_INJECTION.md)) | Synthetic tests pass; real-executable copy differs only by the new command |
| **4C.1B** | Logging-only dylib built and verified offline ([details](STAGE4C1B_INSTRUMENTATION.md)); probe IPA generated from the production iPad build, not installed | Host fixture tests pass; iOS arm64 dylib accepted by the 4C.1A injector |
| **4C.1C** | One device run of the probe build (done, [closeout](STAGE4C1C_RUNTIME_VALIDATION.md)) | Loads; patches intact; selector/thread/room/`update` trace captured |
| **4C.2** | Adapter replaces lifecycle + roster with MHNet ControlSocket over an allowlisted LAN, for explicit Play with Friends rooms only; UDP still dropped ([plan](STAGE4C2_BACKEND_PLAN.md)) | Native enters a hall as an MHP2Q0nn member; PPSSPP sees the PRO peer; `firstMatchMakingFlg` 2; clean departure |
| **4C.3** | UDP 10000 through PdpBridge (`experimental_hall`) | The native hunter is visible in PPSSPP and the PSP hunter natively, with real data; framing confirmed; clean departure |
| **4C.4** | Type 10/14/15 both directions under real play | Smooth movement both ways; heading and unit equivalence confirmed |
| **4C.5** | Robustness: repeated entries, background, long sessions, stall-timeout fix | Bounded, leak-free, no stale peers |
| Later | PTP/gameplay (quests) | Separate research |

## 13. Unresolved assumptions and blockers

1. **Payload framing:** INFERRED; first observed in 4C.1 (if a send is reached) or 4C.3.
2. **The `playerGroup` → MHP2Q0nn table:** needs 4C.1 logging.
3. **Lobi status coupling** in the hall task (`0x10000F100`): unknown whether it gates entry without GameKit.
4. **Solo hall presence** (roster count 1) is unsupported by the original machine (INFERRED).
5. **Thread identities** of the game loop and the AppDelegate calls.
6. **The Game Center entitlement** is absent from sideloaded builds (INFERRED). This may stop 4C.1 observation early.
7. **The native hunter name must be printable ASCII** (codec rule).
8. **Coordinate/heading equivalence:** INFERRED.
9. **The dylib needs iOS 12+** (INFERRED from libc++ availability).
10. **Re-signer handling** of the injected dylib: unverified (the patcher capability exists since 4C.1A).
11. **The MHNet LAN allowlist:** design only.
