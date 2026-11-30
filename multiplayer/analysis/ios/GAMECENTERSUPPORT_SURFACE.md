# Stage 4C.0 GameCenterSupport surface and facade inventory

**Static analysis** of the identified MHFU iOS 1.00.11 image ([BINARY_IDENTITY](BINARY_IDENTITY.md)):
- thin arm64;
- `LC_ENCRYPTION_INFO_64 cryptid 0` (decrypted);
- `LC_VERSION_MIN_IPHONEOS 7.0`, SDK 13.0;
- 40 load commands, `sizeofcmds` 5,104.

Evidence comes from the local full disassembly and ObjC metadata (`multiplayer/local/stage3a/`, ignored), with selector references resolved from `__objc_selrefs` in the binary. CONFIRMED means instruction or metadata evidence. Earlier Stage 3A/3B findings ([NATIVE_ABI](NATIVE_ABI.md), [NETWORKING](NETWORKING.md), [STATE_MACHINE](STATE_MACHINE.md), [VIRTUAL_CONNECTIONS](VIRTUAL_CONNECTIONS.md), [IDENTITY_AND_ROOMS](IDENTITY_AND_ROOMS.md)) were re-checked rather than repeated.

## 1. Layering (CONFIRMED)

```mermaid
flowchart LR
    G["Game modules (lobby_net, gameplay net)"] --> W1["Game net wrappers 0x100217460..0x100217F00 (one per facade)"]
    W1 --> F["PSP-style facades 0x10035F0C8..0x10035F30B (13)"]
    F --> W2["C wrappers 0x100456980..0x100457198 (27): [GameCenterSupport sharedManager] + one selector"]
    W2 --> S["GameCenterSupport singleton (99 instance methods, GKMatchDelegate)"]
    S --> K["GameKit: GKLocalPlayer, GKMatchmaker, GKMatchRequest, GKMatch"]
    K -->|"delegate callbacks"| S
    G -->|"lifecycle, lobby tasks"| W2
    A["AppDelegate / AudioSessionDelegate"] -->|"background, suspend"| W2
```

**Narrow boundary (CONFIRMED by an exhaustive class-reference scan).** All 26 loads of the `GameCenterSupport` class reference (`0x10069C198`) lie in the C wrapper block, except one: `-[AppDelegate applicationDidFinishLaunching:]+0xAC` calls `+sharedManager` once to create the singleton. No game code sends other selectors to the object. **The game's entire GameCenterSupport interface is the 27 C wrappers**, plus GameKit's framework callbacks into the delegate methods.

## 2. Facade inventory (CONFIRMED boundaries; one game caller each except the identity facades)

| Facade VA (boundary) | Game caller | C wrapper → selector | Consumed arguments → result | Error / completion |
|---|---|---|---|---|
| `0x10035F0C8`–`0x10035F0FC` | `0x10000EBB0`, `0x1001FF428`, `0x10020120C` | `0x1004570DC` → `getMatchPlayers:` | x0 = out peer[16]; copies roster entry 0 | Returns 0 |
| `0x10035F100`–`0x10035F134` | `0x1002174A4`, `0x100217728`, `0x100217B88`, `0x100217D74` | `0x1004570DC` → `getMatchPlayers:` | Same (local identity) | Returns 0 |
| `0x10035F138` (tail branch) | `0x100217BA0` (PDP create) | `0x100456CCC` → `UdpOpen` | Arguments ignored by the method | UDP refcount |
| `0x10035F13C`–`0x10035F150` | `0x100217CCC` (PDP delete) | `0x100456D00` → `UdpClose:` | x0 forwarded | Returns 0 |
| `0x10035F154`–`0x10035F1A4` | `0x100217BFC` (PDP receive wrapper `0x100217BC4`) | `0x100456E44` → `receiveUDP:maxLength:sender:recvPort:` | x1 peer[16] out, x2 port out, x3 buf, x4 int32* len in/out | Result 0 → `0x80410709` (WOULD_BLOCK); else *len = result, return 0 |
| `0x10035F1A8`–`0x10035F214` | `0x100217C84` (PDP send wrapper `0x100217C4C`) | `0x100456D44` → `matchingFlg`, envelope `0x100455F7C`, `sendUDP:playerID:` / `sendUDPALL:` | x1 peer[16], x2 port, x3 payload, x4 length | memcmp(peer, twelve-`X` sentinel at `0x1005C7950`, 16) → broadcast; wrapper nonzero → -1 |
| `0x10035F218` (tail) | `0x1002174D4` | `0x100456EA8` → `TcpOpen:port:` | x2 peer, x3 port → slot | Slot or -1 |
| `0x10035F224`–`0x10035F24C` | `0x100217610` | `0x100456F38` → `TcpConnect:` | x0 slot | 0 → WOULD_BLOCK; <0 → -1; >0 → 0 |
| `0x10035F250` (tail) | `0x100217754` | `0x100456F7C` → `TcpListen:` | x1 port | Slot |
| `0x10035F258`–`0x10035F290` | `0x10021789C` | `0x100456FC0` → `TcpAccept:sender:port:` | x0 slot, x1 peer out, x2 port out | 0 → WOULD_BLOCK; >0 → listener slot |
| `0x10035F294`–`0x10035F2A8` | `0x100217B04` | `0x100456EF4` → `TcpClose:` | x0 slot | Returns 0 |
| `0x10035F2AC`–`0x10035F2E0` | `0x1002179D8` | `0x100457078` → `TcpRecv:recvdata:recvlen:` | x0 slot, x1 buf, x2 int32* len | *len = result; ≤ 0 → WOULD_BLOCK |
| `0x10035F2E4`–`0x10035F308` | `0x100217A7C` | `0x10045701C` → `TcpSend:senddata:sendlen:` | x0 slot, x1 data, x2 int32* len | Nonzero → `0x80410719` |

**Game-level users of the PDP wrappers (CONFIRMED callers):**
- **lobby:** create `0x10000F610`, delete `0x10000F474`, send `0x1002188DC` (the lobby send queue, `0x100218814`), receive `0x1002185E8`;
- **gameplay:** create `0x1000093E4`, delete `0x10000994C`, send `0x1000083D4`, receive `0x100008688`/`0x100008840`;
- **PTP:** gameplay only (`0x100009254` open, and so on).

Logical ports are 10000 (lobby) and 20001 (gameplay) ([IDENTITY_AND_ROOMS](IDENTITY_AND_ROOMS.md)).

## 3. C wrapper → selector map (CONFIRMED, selectors resolved from selrefs)

| Wrapper | Selector(s) | Game callers |
|---|---|---|
| `0x100456980` | `authenticatePlayer` | `0x100217E54` |
| `0x1004569B4` | `authenticated`, `isAuthenticatePlayer` (stored false → 0; live false → -1; true → 1) | `0x100217EF0` |
| `0x100456A24` | `initMatchMaking` | `0x100217E50` |
| `0x100456A58` | `setMatchOnline:1`, `setFirstMatchMakingFlg:0`, `setMatchProc:1` | `0x10000F3E8`, `0x10022A39C` (`requestEnterHall`) |
| `0x100456ACC` | `setMatchOnline:1`, `setMatchProc:18` | `0x10000F2EC` |
| `0x100456B28` | `isFirstMatchMaking` | `0x10000F128` (hall task) |
| `0x100456B5C` | `update` | `0x100228B1C` (lobby task), `-[AppDelegate applicationDidEnterBackground:]+0x1BC` |
| `0x100456B90` | `matchEnd` | `0x100218148` |
| `0x100456BC4` | `setMatchProc:29`, `setFirstMatchMakingFlg:-2`, `matchCancel`, `setForceDisconnectFlg:` | `0x10023C588`, `-[AppDelegate applicationDidEnterBackground:]+0x124`, `-[AppDelegate BackGroundGCDisconnectTimer:]`, `-[AudioSessionDelegate beginSuspend:]`, `-[AudioSessionDelegate beginSuspendFailur:]` |
| `0x100456C50` | `matchOnline` | `0x100218130` |
| `0x100456C88` | `setPlayerGroup:` | `0x10022A398` (`requestEnterHall`) |
| `0x100456CCC` / `0x100456D00` | `UdpOpen` / `UdpClose:` | Facades |
| `0x100456D44` | `matchingFlg`, `stringWithCString:encoding:` (UTF-8), `sendUDP:playerID:` / `sendUDPALL:`, `release` | PDP send facade |
| `0x100456E44` | `receiveUDP:maxLength:sender:recvPort:` | PDP receive facade |
| `0x100456EA8` … `0x100457078` | `TcpOpen:port:`, `TcpClose:`, `TcpConnect:`, `TcpListen:`, `TcpAccept:sender:port:`, `TcpSend:senddata:sendlen:`, `TcpRecv:recvdata:recvlen:` | PTP facades |
| `0x1004570D4` | Constant 0 | `0x10000F274` |
| `0x1004570DC` | `getMatchPlayers:` (68-byte roster copy) | `0x10000EC08`, `0x10000F10C`, `0x1002299C8`, `0x100229A00`, identity facades |
| `0x100457120` | `deletePlayer:` | `0x100008018`, `0x100228EE0`, `0x1002C1E54` |
| `0x100457164` | `deleteAllPlayerPerson` | `0x100228B90` |
| `0x100457198` | Reachability helper (SCNetworkReachability) | `0x100217DD4` |

## 4. GameCenterSupport state and ownership

**Ivars (metadata, CONFIRMED offsets):**
- `_PlayerInfo`: 4 × char[16] plus `_currentPersons`, @8 (68 bytes);
- locks: `_recvLockTCP`/`UDP`/`Con`, `_pInfoLock`, `_pTcpInfoLock`, @80–112;
- `_socketTable`: 4 × 20 bytes, @120;
- `_handleUDP` @200;
- flags `_authenticated` … `_forceDisconnectFlg`, @204–213;
- `_playerGroup` @216, `_matchProc` @220, `_firstMatchMakingFlg` @224, `_oldCurrentPersons` @228, `_errorStatus` @232, `_updateReturn` @236;
- timers @240–264;
- queues `_recvDataTCP`/`UDP`/`Con` @272–288;
- `_playerID` @296;
- GameKit objects `_localPlayer`, `_myMatch`, `_matchRequest` @304–320;
- `_wifiReachability` @328.

| Class | State | Rationale |
|---|---|---|
| **1. Game-visible contract (must be preserved)** | `firstMatchMakingFlg` values (0 pending, 2 proceeding, -1 failure, -2 cancel), polled by the hall task; `update` return codes (0, -1 offline, 10000/10001/10002 reachability, NSError codes, -10000 forced disconnect); `matchOnline`; `matchingFlg` (gates sends); the roster as returned by `getMatchPlayers:` (count + four 16-byte names, entry 0 = local); `receiveUDP` copy, length and port semantics; `deletePlayer:` / `deleteAllPlayerPerson` effects; `playerGroup` value stored as given | Read by game code through the wrappers |
| **2. Framework-owned (replaceable)** | `_localPlayer`, `_myMatch`, `_matchRequest`, GameKit callbacks (`match:player:didChangeState:`, `match:didReceiveData:fromPlayer:`, `match:didFailWithError:`, auth handler), `_playerID` source | Exist only to talk to GameKit |
| **3. Backend-specific (bypass)** | The `update` `matchProc` 1–32 machine (GKMatchmaker requests, `expectedPlayerCount`, leader election, `matchAdditional`, cancel waits), timers, the 4-byte GameKit envelope, the 64-entry drop-oldest UDP queue as an implementation | Encodes GameKit matchmaking policy, not game semantics |
| **4. Uncertain** | Reachability returns 10001/10002 and how the game reacts; NSError codes surfaced through `update`; Lobi status coordination in the hall task (`0x10000F100`); `_handleUDP` toggling; framework callback threads; the game loop thread | Not resolved statically |

**Can the state machine run without GameKit objects?** Not as is. States 2/18 call `matchMaking:` (GKMatchmaker), and others read `expectedPlayerCount`, `playerIDs` and `finishMatchmakingForMatch:`. Instead, the game-visible contract (class 1) can be provided by a replacement for the selector surface. That makes faking GameKit objects unnecessary. **INFERRED** sufficiency, to be confirmed by Stage 4C.1 logging of the actual transition sequence and return values.

## 5. Lobby data path and the GameKit envelope (CONFIRMED except where noted)

**Outgoing:**
1. The game's lobby builder enqueues a datagram.
2. The send queue `0x100218814` (250,000 µs resend threshold) calls `0x1002188DC` → wrapper `0x100217C4C` → facade `0x10035F1A8`.
3. The facade compares the destination with the twelve-`X` sentinel: equal means broadcast.
4. `0x100456D44` checks `matchingFlg`, builds **NSMutableData = 4-byte envelope** [byte 0 = type 0, byte 1 unwritten, bytes 2–3 = port LE] **+ payload** (`0x100455F7C`).
5. It calls `sendUDP:playerID:` (NSString from the 16-byte peer, UTF-8) or `sendUDPALL:`.
6. That calls `GKMatch sendData…` in mode 1 (unreliable).
7. Result: 0 ok, nonzero error, matching inactive -1.

**Incoming:**
1. `match:didReceiveData:fromPlayer:` requires length ≥ 4 and type 0 while `_handleUDP` ≠ 0, then appends `ReceiveData(sender, packet)` under `_recvLockUDP`; at ≥ 64 entries the oldest is dropped.
2. `receiveUDP:maxLength:sender:recvPort:` pops the first record, copies **min(capacity, length − 4)** from +4, writes the port from bytes 2–3 and the sender into a zeroed 16-byte buffer, and removes the whole record.
3. An empty queue returns 0, so the facade returns WOULD_BLOCK.

**Consequence.** The game payload never contains the envelope. It is added inside `0x100456D44` before `sendUDP:` and stripped inside `receiveUDP:`. The payload format is the native lobby datagram the MHNet codec translates (BE32 prefix + native records with peer[16] destinations); this is INFERRED from the Stage 3D/4B static model and needs runtime confirmation.

## 6. Identity, roster and room (CONFIRMED)

**Identity:**
- Local identity is roster entry 0, filled by `localPlayerDidChange:` (strncpy of `playerID`, at most 16 bytes, which may be unterminated).
- Remote entries come from `match:player:didChangeState:` (state 1 adds if count < 4; state 2 removes and compacts).
- Comparisons use strncmp(16) in the roster and memcmp(16) in the virtual sockets and sentinel.

**Room:**
- `requestEnterHall` (`0x10022A35C`) passes its uint32 argument unchanged to `setPlayerGroup:`.
- Sources:
  - `GameSys +0x68614` (callers `0x100232040` / `0x100232C60`);
  - `n | 0x40000000` for n in [1,000,000,000 … 1,000,000,003] (`0x10042A418`–`0x10042A444`, plus three similar callers);
  - user-entered values 1 … 999,999,999 (Stage 3B).
- **There is no numeric relation to PSP MHP2Q0nn groups.** A mapping must be explicit configuration.
