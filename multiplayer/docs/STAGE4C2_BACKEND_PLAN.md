# Stage 4C.2 — MHNet GameCenterSupport backend: implementation plan (revised, for review)

**Status:** plan only; nothing here is implemented.

**Builds on:**
- the 4C.0 design ([STAGE4C_NATIVE_INTEGRATION](STAGE4C_NATIVE_INTEGRATION.md)): a hybrid selector-level adapter with no fake GameKit objects;
- the 4C.1B probe ([STAGE4C1B_INSTRUMENTATION](STAGE4C1B_INSTRUMENTATION.md));
- the 4C.1C runtime evidence ([STAGE4C1C_RUNTIME_VALIDATION](STAGE4C1C_RUNTIME_VALIDATION.md)).

**Revision:** 2026-11-30, after operator review points 1–7 and the checkpoint review (save-identity dependency, room collisions). Native addresses are from the [Ghidra reference executable](STAGE4C1B_INSTRUMENTATION.md#81-ghidra-reference-executable-vs-production-runtime-build). The production iPad build is identical in all code cited here.

**First experiment goal:** native MHFU on the iPad chooses **Play with Friends** with an explicitly configured hall number. The adapter then:
1. joins the corresponding PRO group on a controlled local PRO server over the LAN;
2. reports matchmaking success only once a real remote PRO peer is present;
3. leaves cleanly.

Lobby UDP is still dropped in 4C.2 and is bridged in 4C.3. Rank-based automatic matchmaking and gameplay transport are out of scope.

## 1. Identity separation (review point 1)

There are three distinct identities. None may be derived from or written into another, except where stated.

| Identity | Representation | Owner / lifetime | Consumers |
|---|---|---|---|
| **Native game-facing identity** | 16 bytes: `_PlayerInfo` roster entry 0 (`gcPersonInfo char[16]`) | `GameCenterSupport`; in-memory only | `getMatchPlayers:` / wrapper `0x1004570DC` and facades `0x10035F0C8` / `0x10035F100` (see below) |
| **MHNet transport identity** | Virtual MAC (6 bytes, locally administered) + ASCII nickname for PRO. Its native form is the alias: 12 lowercase MAC hex + 4 NUL (16 bytes) | MHNet `Session`/`PeerRegistry`; per session | PRO LOGIN/CONNECT; codec destination/identity conversion |
| **Hunter save identity** | 64-bit save ID at save `+0x6511C` (minidata 0x71–0x78), hunter name and character data | Save file; **persistent** | Save handling; copied verbatim into lobby records by the game and the codec |

**Original authentication callback writes** (CONFIRMED, `localPlayerDidChange:` `0x100452C5C`):
- `setLocalPlayer:` (GKLocalPlayer);
- `setPlayerID:` (NSString);
- `strncpy` of `[playerID UTF8String]` into roster entry 0 (at most 16 bytes).

The `authenticatePlayer` implementation (`0x1004528A4`) only installs `[GKLocalPlayer localPlayer].authenticateHandler`. OBSERVED in 4C.1C: the callback arrives on the main thread via KVO (`NSKVONotifying_GKLocalPlayer`).

**Consumers of roster entry 0** (CONFIRMED callers of facade `0x10035F0C8`):
- `0x10000EBB0`: copies the 16 bytes as the local lobby identity.
- `0x1001FF3BC`, save-data initialization: copies **bytes 3–5 into the save ID** at `+0x6511C…E`. This is how the original mints the persistent save ID from the GameKit identity at save creation.
- `0x1002011E0`–`0x10020123C`: copies the save ID (8 bytes from `+0x6511C`) and identity bytes 3–5 + RTC fields into a record (INFERRED to be a per-session hunter/guild record; its persistence is unverified).
- Facade `0x10035F100` callers: PTP/PDP endpoint creation (`0x1002174A4`, `0x100217728`, `0x100217B88`, `0x100217D74`) use it as the local endpoint address.

**Rules for MHNet mode:**
- **GameKit authentication is never started.** No Game Center player ID reaches roster entry 0, PRO or PSP traffic.
- **Roster entry 0 holds the MHNet alias only while an MHNet session is active,** from session start to reset. Outside a session it is 16 zero bytes, the same as before any Game Center login. So the save-creation path `0x1001FF3BC` cannot mint a save ID from the alias, because save creation does not occur inside an online hall session (INFERRED; the adapter logs any entry-0 read that happens outside a session).
- **The save ID, hunter name and save-format handling are never written** by the adapter or MHNet. The codec copies minidata 0x71–0x78 verbatim (Stage 4B.5).
- **The PRO nickname** comes from configuration (printable ASCII), never from the save.

### 1.1 Persistent identity dependency on roster entry 0 (checkpoint review)

**Every caller of the save-ID routine `0x1001FF3BC`** (exhaustive direct-call scan, then function-pointer resolution):
- It has **one** direct caller, `0x1003F15F0`, inside task state `0x1003F1448`.
- That state function has no direct callers. It is installed as a task's next-state pointer by:
  - `0x1003F24E8`, the on-screen-keyboard name-entry completion handler `0x1003F24B0`, which first copies the entered 16-byte name;
  - `0x1003F0B94`, in task function `0x1003F0900`.
- The surrounding module carries the `hxUIMemoryStick.h` / `this->player[sex] != NULL` / `init2` assertions.
- `0x1001FF3BC(GameSys)`:
  - zeroes the 0x60480-byte character area from `+0x4A58`;
  - copies the name from `+0x4A4`;
  - mints the 64-bit save ID at `+0x6511C`: bytes 0–2 = roster entry 0 bytes 3–5, the rest from the RTC getter `0x10035E890`;
  - is followed by `0x100201CB0`.
- **It runs only during new hunter creation** (CONFIRMED: single call path), and not during ordinary saving, existing-hunter loading, Gathering Hall entry or departure.

**A second persistent consumer:** record builder `0x100201034` (the copy at `0x10020120C`). It writes into a record:
- the current save ID;
- entry-0 bytes 3–5;
- RTC fields;
- a counter at `GameSys+0x68482`, incremented;
- the hunter name.

Its callers are:
- the same character-creation task (`0x1003F1B74`, reached from `0x1003F14BC`);
- the Felyne Kitchen UI (`hxUIKitchen.cpp`, `0x10041CE34` ← `0x100419190`/`…2DC`/`…344`, near `getSetCatPlId`);
- an edit/convert task (`hxUIEditTask.cpp`, `convertKitchen`, `0x1003F69A8`).

INFERRED: it mints owner IDs for kitchen Felyne records, which are saved.

**Consequence of entry 0 being zero outside a session:**
- New hunters (and kitchen records) created while entry 0 is zero get identity bytes `00 00 00`, followed by the RTC-derived bytes.
- **That is already what the original produces whenever Game Center has not authenticated in the current process.** OBSERVED in 4C.1C: authentication starts only at Online Guild entry, about 232 s after launch, so a hunter created from the title screen has entry 0 still zero.
- The only original behaviour that differs is a hunter or Felyne created *after* going online in the same process: the original then writes Game Center ID bytes, while MHNet mode writes zeros. The format is identical, and both values are reachable in the original.
- **The worse alternative is rejected:** if entry 0 held the MHNet alias permanently, it would leak ASCII MAC-hex bytes into persistent save and Felyne IDs.

**Identity-lifetime adjustment** (part of the design):
1. The adapter writes the alias into roster entry 0 **only from PRO join success until reset**, not at configuration load or authentication.
2. Every terminal path (failure, `matchEnd`, cancel, forced disconnect, background) zeroes entry 0 before the reset completes.
3. Diagnostics count `getMatchPlayers:` reads per adapter state, so any read during a session can be compared with the session window.
4. Neither minting site is in the lobby/hall task code. Both are character creation and the kitchen/edit UIs, which INFERRED are unreachable while inside an online Gathering Hall session.
5. **Initial native MHNet experiments use a disposable hunter.**
6. No save patch, migration or rewrite is part of 4C.2.

**Result:** no unresolved design issue. The residual INFERRED item, reachability of those UIs during a session, is covered by the lifetime rule and the disposable-hunter requirement.

## 2. Unsupported gameplay TCP (review point 2)

**Dependencies of the original Tcp\* methods** (CONFIRMED):

| Method (encoding) | GameKit/session dependency | Original return values |
|---|---|---|
| `TcpOpen:port:` (`i28@0:8r*16S24`) | None: claims a free `_socketTable` slot | Slot 0–3, or **-1** if all are used |
| `TcpListen:` (`i20@0:8S16`) | None (slot table) | Slot, or **-1** |
| `TcpConnect:` (`i20@0:8i16`) | `matchingFlg`, then `receiveCon:` / `sendTCP:playerID:` (builds `NSMutableData` and goes through GameKit) | -1 unused slot; **-2** not matching; -3; … |
| `TcpAccept:sender:port:` (`i36@0:8i16*20^S28`) | `matchingFlg`, `receiveCon:`, `sendTCP:playerID:` | -1 unused slot; **-2** not matching; 0 nothing pending; >0 |
| `TcpSend:senddata:sendlen:` (`i32@0:8i16r^v20i28`) | `matchingFlg`, then `[myMatch sendData:toPlayers:withDataMode:error:]` | **-1** not matching. Otherwise `error != nil`. The error variable is zeroed first (`0x1004562B0`), so **with a nil `myMatch` it returns 0 (success) while sending nothing** |
| `TcpRecv:recvdata:recvlen:` (`i32@0:8i16^v20i28`) | `matchingFlg`, `_recvLockTCP`, `_recvDataTCP` queue | **-1** not matching, otherwise the length |
| `TcpClose:` (`v20@0:8i16`) | Clears the slot, then `receiveFlushTCP` (locks the TCP queue) | — |

**Why the originals are unsafe in MHNet mode:**
- In MHNet mode `matchingFlg` must report YES while a session is active, because the UDP send wrapper `0x100456D44` gates on it for 4C.3.
- The original `TcpSend` would then message a nil `myMatch` and report a silent success.
- `TcpConnect`/`TcpAccept` would call `sendTCP:` into GameKit.

**Unsupported-operation path (MHNet mode only).** The adapter hooks all seven methods. Their encodings are verified in the metadata, and they are installed with the rest of the all-or-nothing set. In MHNet mode they return the original's own "not available" values without touching GameKit, the slot table or game buffers:

| Method | Return in MHNet mode | Facade result seen by the game (CONFIRMED facade mapping) |
|---|---|---|
| `TcpOpen:port:`, `TcpListen:` | -1 | -1 |
| `TcpConnect:` | -2 | -1 (`0x10035F224`: <0 → -1) |
| `TcpAccept:sender:port:` | -2 | -1 (`0x10035F258`) |
| `TcpSend:senddata:sendlen:` | -1 | `0x80410719` error (`0x10035F2E4`) |
| `TcpRecv:recvdata:recvlen:` | -1 | WOULD_BLOCK (`0x10035F2AC`: ≤0) |
| `TcpClose:` | No-op | 0 |

Out-parameters (`sender`, `port`, `recvdata`, `recvlen`) are not written. Each call is counted and logged change-only. Any gameplay or quest attempt therefore fails through the game's normal communication-error handling (INFERRED; to be observed). **In pass-through mode every Tcp\* hook forwards to the original unchanged.** No gameplay transport is implemented.

## 3. Room mapping (review point 3)

**Group names (CONFIRMED):**
- PRO groups are exactly 8 bytes, alphanumeric until NUL, matched with `strncmp` within the game's product scope (pinned PPSSPP `454387f4…`, `proAdhocServer.cpp` `connect_user`).
- MHFU's groups are the 6-byte prefix **`MHP2Q0`** or **`MHP2A0`** plus two decimal digits **00–23**, so `MHP2Q000`…`MHP2Q023` and `MHP2A000`…`MHP2A023`.
- PSP evidence: `0x08899874` / `0x088B0724` ([ROOM_MAPPING](../analysis/protocol/ROOM_MAPPING.md)).
- MHNet `format_room` produces exactly these names: `{ULUS10391, family Q/A, index 0–23}` → `MHP2` + `Q`/`A` + `0` + 2 digits.
- Previous successful runs used **`MHP2Q000`** (4B.2 control, 4B.6.3B visibility, 4B.6.4B movement) and **`MHP2Q023`** (4B.3 peers, 4B.4 PDP capture, 4B.6.2 announce). In each case the PSP side's group was read from the PPSSPP AdhocServer log.
- The earlier shorthand "MHP2Q/A00–23" in this plan meant these same 8-byte names.

**Native representation chain** (CONFIRMED unless marked):

| Stage | Value | Evidence |
|---|---|---|
| UI hall number (Play with Friends) | Decimal 1…999,999,999 | `0x1003DFBF0` / `0x100232480` |
| GameSys+0x68614 and `requestEnterHall` argument | The same number; the standard task path leaves bit 30 clear | `0x100232454`, `0x10022A35C` |
| GameKit `playerGroup` | The same number | `0x10022A398` → `setPlayerGroup:` (OBSERVED: 12345) |
| Native retained hall descriptor | Descriptor `(group & 0xBFFFFFFF) % count`. `count` = 24, set by the read-hall callback (`0x10000ECE0`). Each descriptor = 6-byte read-hall prefix + `sprintf("%d", i)` zero-padded to 2 digits (`0x10000ED10`–`0x10000ED68`) | `0x10022A3E4`–`0x10022A410` |
| Read-hall prefix | `MHP2Q0` when `requestReadHall` (`0x10022A1D0`) bit 0 is clear (standard tasks), `MHP2A0` when set (alternate task `0x100429C9C`) | `0x10022A210`–`0x10022A234` |

**Consequences:**
- The native game already derives an `MHP2Q0nn` descriptor from the hall number. For Play with Friends **12345** on the standard path that is `12345 % 24 = 9`, so **`MHP2Q009`**.
- The descriptor's first 12 bytes are copied into task storage (`0x10000EDAC`). Whether they then appear in lobby records or other state the PSP side checks is **UNKNOWN**.
- The modulo is many-to-one (1 and 25 both give `MHP2Q001`). There is **no** recovered relationship between a PSP UI hall label and its index. The PSP side's group must be read from its PRO join (PPSSPP AdhocServer log).

**4C.2 mapping rule:** explicit, and consistent with the game's own descriptor.
- The configuration lists explicit entries `hall number → PRO group`.
- The adapter **accepts an entry only if** its group equals the native-derived descriptor for that number: standard family `Q`, index = number % 24. For example `12345 → "MHP2Q009"`. Any mismatching or unlisted number is refused with first flag -1.
- This is a consistency check, not an assumed arithmetic mapping. A number is never converted unless the operator listed it, and the listed group must equal what the game itself selected.
- The adapter logs the number, the derived descriptor index and the joined group.
- Rank keys `1000000000`–`1000000003` (descriptors 16–19) and the alternate (`A`, bit-30) path are refused in 4C.2.
- For the experiment, the PSP/PPSSPP player must join the same group (for example `MHP2Q009`). The operator confirms it from the PPSSPP AdhocServer log.

**Modulo-24 collisions** (CONFIRMED formula):
- Every number n and n + 24k selects the same descriptor. Each of the 24 Q descriptors is reached by about 41.7 million different hall numbers in 1…999,999,999.
- Examples: 1, 25 and 12337 → `MHP2Q001`; 24, 24000 and 12336 → `MHP2Q000`; 12345 → `MHP2Q009`.
- The rank keys 1000000000–1000000003 land on descriptors 16–19, so they collide with codes ≡ 16–19 (mod 24).
- A GameKit match separated players by the full number, but the PRO group cannot: all colliding numbers share one PRO group.

**Experimental configuration validation:**
- Exactly **one** hall entry is allowed.
- Duplicate or ambiguous group mappings are rejected: two numbers that resolve to the same group, or a group listed twice.
- Any entry whose group differs from the native-derived descriptor is rejected.
- **Initial experiment: hall number `24000` → `MHP2Q000`.** 24000 % 24 = 0; it has five digits, as the game's own hint recommends; and Q000 is the group of the successful 4B.2/4B.6.3B/4B.6.4B runs.

**PSP labels stay separate.** The PSP hall-label → group relationship is *not* derived from this formula. The PSP/PPSSPP player must be in `MHP2Q000`, confirmed from the PPSSPP AdhocServer log, as in the earlier runs.

## 4. Backend ownership and mode (review point 4)

**Mode selection:**
- Decided **once per process**, at the first `authenticatePlayer`.
- A valid configuration selects **MHNet mode for the rest of the process**. A missing or invalid configuration selects **pass-through mode for the rest of the process**: every hook forwards to the original, as in the probe.
- Changing mode requires an app restart.
- **In MHNet mode GameKit is never called and there is no fallback.** Any later error becomes an MHNet failure result (first flag -1 or forced disconnect), never a GameKit call.

**Threads** (all three OBSERVED in 4C.1C) plus the owner:

| Thread | Calls it makes | Adapter rule |
|---|---|---|
| Game thread (`update` about 30 Hz, hall-entry wrappers, roster reads, lobby UDP) | All lifecycle selectors | Short lock on adapter state; enqueue commands; never blocks |
| Main thread (lifecycle, background cancel wrapper `0x100456BC4`: `setMatchProc:29`, first flag -2, `matchCancel`, `setForceDisconnectFlg:`) | Cancel and forced disconnect | Same lock; enqueue Cancel or ForceDisconnect with the current generation; never blocks |
| Background thread (reset + `update` polling while backgrounded) | `update`, `initMatchMaking` | Same lock; one-shot results use atomic exchange, so -10000 is delivered at most once across threads |
| **Owner** (serial queue, 10–20 ms timer) | ControlSocket, Session, and PdpBridge from 4C.3 | The only code that touches MHNet or sockets. Publishes snapshots tagged with the generation |

**Generations:**
- Every hall entry (`setMatchProc:1`) creates generation N.
- `initMatchMaking`, `matchEnd` and cancel retire it.
- Owner results for a retired generation are discarded. This covers 4C.1C's cross-thread reset, which happened 14 ms after a `matchEnd` on another thread.

**Failure and cleanup:**
- **During matchmaking:** connect, login, scan, join, refusal, timeout or local-network denial gives first flag -1, then the owner closes. The game shows its error and resets, as OBSERVED for failures.
- **During an established session:** PRO connection loss or server error makes `update` return **-10000 once**, mirroring the original forced-disconnect return in state 31, then -1. That the game handles this as a disconnect is INFERRED and to be observed.
- **`matchEnd` / cancel:** a 500 ms grace (the 4B ordering), then PRO DISCONNECT with confirmed close.
- **Background (`setForceDisconnectFlg:YES`):** immediate teardown, -10000 once, no reconnection.
- Every path ends with: roster entry 0 cleared, roster count 0, `matchOnline` 0, proc 0, group 0 (the observed `initMatchMaking` reset).

## 5. Matchmaking success (review point 5)

**Consumer of flag 2** (CONFIRMED, hall task, poll at `0x10000F128` via `0x100456B28`):
- **0:** keep waiting (`0x10000F274`).
- **≥ 1:** set task phase `+0x2337E = 2` (`0x10000F2F0`). The next pass reads the roster (`0x10000F10C` → `getMatchPlayers:`) and calls Lobi status `0x1003DF0BC` with **1 if the count is > 1, otherwise 6** (`0x10000F110`–`0x10000F120`). It then advances the phase.
- **-2:** cancel path (`0x10000EFAC`; OBSERVED `matchEnd`).
- **Other negatives:** error dialog, with flags `+0x2337E = 1` and `Cockpit+0x15B4 = 1`.

The original GameKit state machine also reaches flag 2 only with roster count > 1 (state 6).

**Adapter rule.** Report flag **2** only when all of the following hold for the current generation:
1. the PRO session is logged in and joined to the expected group;
2. the roster snapshot contains the local alias plus **at least one actual remote PRO peer**, taken from the Session's active membership (never fabricated);
3. that peer's IPv4 passes the peer validation in section 6;
4. the snapshot is internally consistent (count = 1 + peers ≤ 4, unique aliases).

Otherwise, after the original's 15 s matchmaking wait (15,000,000 µs, CONFIRMED in states 3/4), report -1 and clean up. Peers that arrive later update the roster. A peer that leaves is removed on the next publish.

## 6. LAN networking (review point 6)

**The default is unchanged.** MHNet stays loopback-only (127.0.0.1/127.0.0.2) unless the adapter constructs it in an explicit **LAN mode** with configured endpoints. `mhnet_pro_probe` and the existing tests keep loopback-only behaviour.

| Item | Rule |
|---|---|
| IPv4 parsing | Strict dotted quad: four decimal octets 0–255, no leading `+`/spaces, no hostnames |
| Allowed server/local | RFC 1918 (10/8, 172.16/12, 192.168/16) or link-local 169.254/16 (excluding 169.254.0.0/24 and 169.254.255.0/24). Never loopback, unspecified, multicast, broadcast, network or broadcast address of a /24, or public |
| Local address | Must equal an address of an up, non-loopback interface (`getifaddrs`) when the session starts; otherwise -1 |
| Peer validation | PRO peer IPv4 must be private or link-local **and** listed in configuration `peers`. Loopback peers are rejected with a diagnostic: if PPSSPP runs on the PRO server host, it must connect to the server's LAN address so the server reports a LAN IPv4 |
| TCP control | One connection from `local:0` (explicit bind, ephemeral port) to `server:port` (default 27312), with the existing timeouts and confirmed close |
| UDP (4C.3) | PdpBridge binds exactly `local:10000` (the existing exact-bind rule). Port in use → -1. Port 20001 is not bound in this stage |
| Port ownership | Each host owns its own binds; the adapter owns its sockets only during a session and releases them on every terminal path |
| iOS permission | `NSLocalNetworkUsageDescription` through a separately approved opt-in `info_changes` variant. The first connection triggers the prompt. Until permission is granted, connections fail, which is treated as connect failure (-1), logged, with no retry loop |
| Scope | No listening TCP sockets, no broadcast/multicast, no public PRO servers, no automatic discovery |

**Configuration** (operator-written, read once at the first `authenticatePlayer`): `Documents/MHNetConfig/mhnet.json`, retrieved and edited through Finder file sharing.

```json
{ "server": "192.168.x.y", "port": 27312, "local": "192.168.x.z",
  "mac": "02:..:..:..:..:..", "nickname": "<ASCII>",
  "peers": ["192.168.x.y"], "halls": { "24000": "MHP2Q000" } }
```

## 7. Diagnostics (review point 7)

- `setForceDisconnectFlg:` moves to bounded **change-only** logging, using the existing recorded-versus-observed `StateTrack` (with the `"gap"` marker after suppression) and the per-selector call count in summaries. In 4C.1C this removes about 3,370 repeated value-0 lines. The YES/NO transitions, including the background `YES`, remain recorded.
- New adapter events:
  - mode decision (once);
  - configuration validation result (no addresses beyond what the operator wrote; the MAC is shown as an alias hash);
  - generation start and end;
  - owner state changes (connect, login, join, peer add/remove, leave, close);
  - the flag results with their reason;
  - Tcp\* unsupported counts.
- The verified `CLOCK_UPTIME_RAW` ns→ms conversion, file limits, privacy rules and the asynchronous writer are unchanged.

## 8. Selector ownership summary

| Group | MHNet mode | Pass-through mode |
|---|---|---|
| Authentication (`authenticatePlayer`, `authenticated`, `isAuthenticatePlayer`, `localPlayerDidChange:`) | Adapter (configuration-backed; no GameKit) | Original |
| Lifecycle (`setPlayerGroup:`, `setMatchOnline:`/`matchOnline`, `setMatchProc:`, `setFirstMatchMakingFlg:`/`isFirstMatchMaking`, `update`, `matchMaking:`, `matchAdditional`, `initMatchMaking`, `matchEnd`, `matchCancel`, `disconnect`, `setForceDisconnectFlg:`) | Adapter | Original |
| Roster (`getMatchPlayers:`, `deletePlayer:`, `deleteAllPlayerPerson`) | Adapter snapshot | Original |
| UDP (`matchingFlg`, `UdpOpen`, `UdpClose:`, `sendUDP:…`, `sendUDPALL:`, `receiveUDP:…`, `match:didReceiveData:…`) | Adapter. 4C.2: accept and drop, receive 0. 4C.3: PdpBridge | Original |
| Tcp\* (7) | Unsupported path (section 2) | Original |
| `match:player:didChangeState:`, `match:didFailWithError:` | Observed only | Original |

**Installation:** all-or-nothing at the constructor. The set is 37 selectors: the 25 probe selectors plus `initMatchMaking`, `setFirstMatchMakingFlg:`, `matchOnline`, `getMatchPlayers:`, `matchingFlg` and the seven Tcp\*, all with encodings verified in the metadata. Each hook checks the process mode.

## 9. Implementation sequence

| Step | Content | Verification |
|---|---|---|
| 4C.2.0 | MHNet explicit LAN mode (section 6) and the probe change-only `setForceDisconnectFlg:` (implemented: [STAGE4C2_0_LAN_TRANSPORT](STAGE4C2_0_LAN_TRANSPORT.md)) | ctest normal + ASan; loopback defaults unchanged; probe host tests |
| 4C.2.1 | Adapter state, mode lock, roster/identity rules, the configuration parser, the hall rule (section 3), the Tcp\* unsupported path (implemented: [STAGE4C2_1_NATIVE_ADAPTER](STAGE4C2_1_NATIVE_ADAPTER.md)) | Host fixture tests: modes, the success rule (no peer means no flag 2), timeout, cross-thread cancel/reset with generations, Tcp\* return values with untouched out-parameters, entry 0 empty outside a session |
| 4C.2.2 | Owner queue with ControlSocket/Session, PRO join/leave, no UDP. **Mandatory:** the single-backend ownership rules of [STAGE4C2_1_NATIVE_ADAPTER §7](STAGE4C2_1_NATIVE_ADAPTER.md#7-owner-contract-for-4c22-and-concurrency) (one resource-owning session; no reconnect before confirmed retirement or while closure is uncertain; expired extracted joins never connect; no fabricated `closed`) | Implemented: [STAGE4C2_2_BACKEND_OWNER](STAGE4C2_2_BACKEND_OWNER.md). Deterministic host tests run the real `ControlSocket`/`Session` against a scripted PRO server, because LAN mode refuses loopback. A LAN check on the Mac is still to come |
| 4C.2.3 | iOS build; separately approved identity and local-network key; IPA from the original decrypted IPA with the `ipad-air-m2` profile (implemented: [STAGE4C2_3_NATIVE_INTEGRATION](STAGE4C2_3_NATIVE_INTEGRATION.md); 37 hooks; local-network key approved) | The 4C.1B packaging checks |
| 4C.2.4 | Manual device run with a **disposable hunter**: Play with Friends with hall number 24000; PPSSPP joined to the same group from a LAN address | The native peer joins; PPSSPP lists it; flag 2 only after the peer is present; Lobi status 1 path; clean departure |
| 4C.3 | Lobby UDP through PdpBridge | Native hunter visible in PPSSPP and vice versa |

Each step needs separate authorization. The probe IPA `b39c32ee…` and the raw 4C.1C evidence are kept unchanged.

## 10. Open questions for the device run

1. Does the hall task proceed normally after flag 2 and Lobi status 1 without GameKit?
2. Do the native retained descriptor `MHP2Q0nn` and PRO group consistency matter to later lobby records? Compare with PPSSPP in the same group.
3. How does the game react to the Tcp\* unsupported results if a quest is attempted?
4. What happens with the local-network prompt on first connect, and on denial?
5. What is the game's handling of `update` -10000 after mid-session PRO loss?
