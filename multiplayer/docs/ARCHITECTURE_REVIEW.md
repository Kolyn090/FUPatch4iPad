# MHNet architectural review (read-only, 2026-12-07)

Scope: the review the operator requested after `4E.4-quest-departure-1` failed physical acceptance.
No production code, IPA, physical experiment, commit or push was made for it. Evidence labels
follow `ORIGINAL_MULTIPLAYER_LOGIC.md`: **V** verified (disassembly, source or log), **I** inferred,
**U** unknown. Source references are to the working tree on `experimental/ppsspp-multiplayer`
(HEAD `0345afd` plus the uncommitted 4E.2–4E.4 changes).

## 1. Conclusions

1. **The architecture is not fundamentally wrong.** The transport, PRO session, codec and hook
   layers are well bounded, single-owner and heavily tested. Most physical failures were not
   transport bugs.
2. **The flaw is in where peer membership is decided.** The game-facing GameKit roster
   (`Adapter::roster_`) is written by four sources with different meanings:
   - PRO roster publications;
   - three original `deletePlayer:` callsites;
   - MHNet's own presence expiry;
   - `deleteAllPlayerPerson`.

   It is not a projection of the one authority MHNet actually has, the PRO session. Every
   lifecycle failure since §22 (4D.2F, 4D.3C, 4E.4) is the same pattern:
   - a game-side "peer failed" decision, made from a signal that means something different under
     MHNet than under GameKit;
   - MHNet turns that decision into a permanent roster erasure;
   - nothing restores the peer while PRO still lists it.
3. **Compatibility policies are compensating for that.** Remote-close (4D.2F), the termination
   classes (4E.4) and presence retention (4D.3C) each suppress one signal at one callsite or one
   errno. Each was correct for the case it fixed, but the next combination (more hunters, another
   platform mix, another exit order) reaches the same erasure through a path nobody suppressed.
4. **The 4E.4 failure is the clearest example (§4.5).**
   - What the log shows (V): the transport fix worked.
   - What the code shows (V): the game still issued exactly one QuestNet status-6 deletion.
   - Leading explanation (I): a PSP's status table marked the departed iPhone failed. MHNet
     forwards that table unchanged, and the iPad's game adopted the "failed" value.
   - A PSP sets that value whenever a PTP stream is not established, which is normal PSP
     behaviour. On a native it means `deletePlayer:`. Two-hunter sessions cannot show this.
5. **The tests check MHNet's contracts, not the original game's behaviour.** No test runs the
   game's QuestNet or LobbyNet state machines, a PSP peer's reactions, or three or more mixed
   participants. A failure whose cause lies in the game's reaction to MHNet's signals is invisible
   offline by construction (§8).
6. **Recommendation:** refactor, not rewrite (§10, §11).
   - Make PRO membership the single source of truth for the GameKit roster.
   - Classify `deletePlayer:` by callsite as an advisory, quest-scoped event.
   - Replace the per-errno stream rules with one liveness contract.
   - Before the code change, build an original-behaviour model harness that reproduces the 4E.4
     failure offline.

## 2. Current architecture

### 2.1 Components

```mermaid
flowchart TB
  subgraph Game["Original native game (unchanged)"]
    LN["LobbyNet: hall, 6xxx records, watchdog 100228AF8"]
    QN["QuestNet: status machine 100007FB4, pumps 100008258/100008634"]
    GCS["GameCenterSupport facade (C wrappers 1002179xx, 10035Fxxx)"]
    LN --> GCS
    QN --> GCS
  end
  subgraph Hooks["mhnet_native.mm (37 ObjC method hooks)"]
    H1["GameKit/session hooks: matchMaking, update, getMatchPlayers, deletePlayer, ..."]
    H2["UDP hooks: sendUDP, receiveUDP, UdpOpen/Close"]
    H3["Tcp* hooks: TcpOpen..TcpRecv"]
  end
  GCS --> H1 & H2 & H3
  subgraph Core["Portable core (mhnet/)"]
    AD["Adapter: GameKit state, roster_, presence_, ledger"]
    NL["Native lobby queues, NativeStreamSlots, IdentifyReplyGate"]
    OW["BackendOwner (owner thread)"]
    SE["Session + PeerRegistry (PRO membership)"]
    CS["ControlSocket (PRO TCP)"]
    PDP["PdpBridge/PdpSocket (lobby UDP, port 20001)"]
    PTP["PtpTransport/PtpBridge (QuestNet streams)"]
    TR["Translation: lobby_codec, gameplay_filter, guild_card"]
  end
  H1 --> AD
  H2 --> NL
  H3 --> NL
  AD <--> OW
  NL <--> OW
  OW --> SE --> CS
  OW --> PDP
  OW --> PTP
  OW --> TR
  CS <--> PRO["PRO server"]
  PDP <--> Peers["PSP (PPSSPP) and native peers"]
  PTP <--> Peers
```

Threads (V, `native_owner.hpp:7-23`, `native_adapter.hpp:2-26`, `native_lobby.hpp:2-10`):
- Game threads call hooks, which take only the Adapter's short state lock or a queue leaf lock.
- One owner thread owns every socket, the PRO session, translation and stream servicing.
- Hand-off happens through bounded queues and generation- or incarnation-tagged results.

This part is sound: single owner, no I/O under locks, explicit retirement ledger, and stale-ticket
rejection everywhere.

### 2.2 Who owns multiplayer state

| State | Owner | Writers | Authority it should follow |
|---|---|---|---|
| PRO membership (`PeerRegistry`) | Session (owner thread) | PRO CONNECT/DISCONNECT, generation change (`session.cpp`) | itself (authoritative) |
| Admitted remotes (`Adapter::backend_peers_`) | Adapter | `ResultKind::roster` from owner (`native_owner.cpp:448`) | PRO membership |
| **Game-facing roster (`Adapter::roster_`, `getMatchPlayers:`)** | Adapter | roster results; `deletePlayer:` (`native_adapter.cpp:290-305`); presence expiry (`:590-612`); `deleteAllPlayerPerson` (`:318-321`) | **should be PRO membership; is a mix** |
| Hall presence credit (`presence_`) | Adapter | lobby receive path, update tick, roster carry-over (4D.3C) | MHNet heuristic (601 updates) |
| Hall participant table (game memory, T list) | game LobbyNet | 6201/6205/6004/6005 records, watchdog | the game's view of `getMatchPlayers:` |
| QuestNet peer status (0x10074CA28) | game QuestNet | send pump, recv pump, status-vector apply, controller timers (§4.5) | the game's own rules |
| Stream slots (`NativeStreamSlots`) | shared (hooks and owner) | hooks (open/close/send/recv), owner (connected, broken, remote_closed, peer_lost) | transport plus PRO membership |
| PTP connections (`PtpTransport`) | owner | socket events, `synchronize` with PRO roster | transport |
| Quest participant count | Session | 0x6704 roster observed in the lobby codec (`session.cpp:601-604`) | game (6704) |

Two different identity tables (QuestNet 0x10074C9E4, LobbyNet B+0x10C4) and the adapter roster all
describe "who is in the session". Only the PRO registry is authoritative, yet the game-facing
roster lets game-side decisions override it, and only PRO changes can undo that
(`STAGE4C2_1_NATIVE_ADAPTER.md` "Roster republication").

### 2.3 Membership flow today

```mermaid
flowchart LR
  PRO["PRO roster publication"] -->|roster result| R["Adapter roster_"]
  D1["deletePlayer: from LobbyNet watchdog 100228EE0"] -->|retained if credited, else erase| R
  D2["deletePlayer: from QuestNet status 6 (100008018)"] -->|erase| R
  D3["deletePlayer: from Quest loop 1002C1E54 (unreachable, §4.5)"] -->|erase| R
  PX["presence expiry (601 silent updates)"] -->|erase| R
  R --> GM["getMatchPlayers: to hall P list to hunter table T"]
```

A peer erased by D2 stays erased until PRO publishes a roster again, which happens only when PRO
membership actually changes (V, §37 "Every path that removes a peer").

## 3. The three abstractions compared

| Concern | Original iOS (GameKit) | Original PSP (adhoc/PRO) | MHNet |
|---|---|---|---|
| Membership authority | GKMatch (player state callbacks); `deletePlayer:` reflects real failures | adhoc matching / PRO server | PRO session, but the game roster also takes game deletions |
| Lobby datagrams | GKMatch unreliable with envelope | PDP | PDP plus `lobby_codec` translation |
| Quest streams | GKMatch reliable: `TcpSend` to an in-match player always 0; remote `TcpClose` sends nothing (§22, 100456228) | PTP (TCP), observable state | PTP to each peer, `NativeStreamSlots` exposing GameKit-like returns |
| Stream failure visible to QuestNet | Never: socket status always 4 (`100217988`), `TcpRecv` never negative (`10035F2AC`), only `TcpSend` ≠ 0 (V, this review) | Yes: `GetPtpStat` state ≠ 4 gives status 6 on every send pump (`088A7F6C`, V) | Only through `TcpSend` = 1, as MHNet's rules allow (4D.2F/4E.4) |
| Peer liveness | GameKit disconnect plus game timers (60 s inactivity) | PTP state plus game timers (20 s inactivity) | PRO membership, plus whatever the game infers |
| Effect of QuestNet status 6 | `deletePlayer:`: the GameKit player list loses the peer | close the PTP only; the hall roster is unaffected | `deletePlayer:` gives a permanent roster erasure while PRO still lists the peer |
| Status vector (frame flag 0x10) | carries only values iOS peers produce | carries 6 for any disconnected peer | forwarded unchanged between platforms (`gameplay_filter.hpp:3-6`) |

The asymmetry in the last three rows is the core of the quest-departure defects. The PSP treats
status 6 as a normal and harmless consequence of a peer leaving. The native treats it as removal
from the match. MHNet makes the two talk directly.

## 4. Lifecycle audit

### 4.1 Hall entry (4E.3, physical PASS)
- The original LobbyNet uses `getMatchPlayers:` as its platform peer list, plus 6004/6005 and
  6201 records.
- MHNet translates the records and gates the unsolicited native 0x6005 by request correlation
  (`IdentifyReplyGate`, `native_lobby.hpp:144-156`).
- Sound: a verified protocol difference, handled in the translation layer.

### 4.2 Quest preparation and setup (4E.2, physical PASS for four)
- QuestNet initialization, the connect/listen roles, the readiness exchange and the PDP 20001
  activation follow §16.
- The quest participant count comes from 0x6704. Before 0x6704 has been seen, the filter assumes
  two hunters (`session.cpp:604`). That default is fragile, though harmless for now.

### 4.3 Gameplay
- Records are forwarded only when their layout is verified, and translated where the layouts
  differ: movement, subtypes 2 and 14, supply box, monster and system families
  (`gameplay_filter.cpp:106-140`).
- Sound. The one untranslated semantic field is the per-peer status vector (§4.5).

### 4.4 Individual quest departure (original, V unless marked)
- Quest exit `100206CD0` → `1002C129C` → `1002C12C0`:
  - departure `10000985C`: if the local status is 3, queue command 4 and set the local status
    to 5;
  - one QuestNet tick, which flushes the queue;
  - teardown `1000098D8`: every status is set to 0 without the setter, so no `deletePlayer:`, and
    every handle is closed.
- If the local status is 4, entered with command 2 and a 60 s timeout at area transitions
  (`100203948`, `100205268`), no command 4 is sent. Remaining peers keep the departed peer in
  status 4.
- Remaining natives: command 4 gives status 5 (departure callback, Cockpit message, player
  cleanup, no deletion). Status 5 is excluded from the inactivity and deadline checks
  (`100009118` loop: statuses 1–4 only).
- In the original iOS game, a peer that leaves first is therefore never deleted. Its slot is
  cleared silently when the remaining hunter's own quest exit tears down QuestNet.

### 4.5 The 4E.4 failed acceptance (`mhnet-native-20261207T020913Z-39523.log`, iPad)

Log (V; monotonic ms; quest load at 2116197707, 64.5 s before the close):

| ms | Line | Event |
|---|---|---|
| 2116262237 | 1915 | `quest.stream remote_closed=1 broken=1 peer_reset_closed=0 send_failures=0 discarded=0 closed=0 last_reason=orderly_eof` |
| 2116262370 | 1916–1917 | `adapter roster=3`; `quest.stream.end orderly_eof=1`, all other reasons 0 |
| 2116262403 | 1918 | `hall.state room=2 status=5 lb_scene=-2`: T loses `9ef34ab2f774` (the iPhone), `platform_count=2` |
| 2116262470 | 1920 | `quest.stream closed=1` |
| window to 2116264104 | 1939 | `summary deletePlayer:=1` (one call; none in any later window) |
| 2116268470–268636 | 1998–2007 | hall return (`lb_scene` 0, then −1, room 2→3→1, status 5→2) with three hunters |

- `broken=1` together with `remote_closed=1` is expected: `mark_remote_closed` sets the slot
  state to broken with the remote-closed flag, and both counters rise (`native_lobby.cpp:395-398`).
  It is not a failure.
- One `deletePlayer:` paired with one game `TcpClose` (`closed=1`) is the signature of the
  QuestNet setter `100007FB4(idx, 6)`: `deletePlayer:` via `100008018`, then close `100217AD4`.
- The Quest loop's `deletePlayer:` (`1002C1E54`) cannot add a second call. Its failure bit is
  cleared at loop entry (`1002C1D5C`) and re-read later (`1002C1E30`). This explains why every
  quest deletion in the logs counts exactly 1.

Every path to status 6 during a quest (controller state 4), checked against this run:

| Site | Trigger | This run |
|---|---|---|
| `10000859C` send pump | `TcpSend` wrapper `100217A44` returns ≠ length; the facade returns an error only if the ObjC `TcpSend` ≠ 0 | ruled out (V): every nonzero MHNet return except `-1` is counted in `send_failures` (0), and `-1` needs an unmatched or freed slot (`native_lobby.cpp:341-353`) |
| `100008A8C` recv pump | `TcpRecv` wrapper < 0 | impossible on iOS (V): `10035F2AC` maps r ≤ 0 to WOULD_BLOCK and `1002179A4` maps that to 0 |
| `100009B7C` | socket status ≠ 4 | impossible (V): `100217988` always writes state 4 |
| `100009AE0` | RTT counter ≥ +0x13C (15) | impossible (V): the status stub writes 0x2000, which forces the counter to 0 |
| `1000093C0`, `100009680` | settlement and readiness deadlines | not in state 4 (V) |
| `100009950` → `1000099AC` | GameKit result 10002 marks every remote 6 | not this run: it would delete all three remotes (V) |
| `100009118` deadline | status 4 and command-2 timeout (60 s) elapsed | possible (I); not coupled to the close |
| `10000911C` inactivity | status 1–4 and no vector frame or command for +0x130 = 60 s | possible (I); not coupled to the close |
| **`1000099F8` vector apply** | frame flag 0x10 from a peer in status 3/4: any entry 6 sets that peer to 6, **including a departed peer in status 5** | **leading explanation (I)** |

Why the vector path is the leading explanation (I):
1. A PSP sets status 6 for any peer whose PTP is not established, on every reliable send pump
   (`088A7F6C`, V, called first by `088A812C`). The iPhone's close ends its PTP to each PSP.
2. The PSP includes its status vector at least every 1–2 s (`088A812C`, V; the native is the same
   in `100008258`). MHNet forwards header bytes and the vector unchanged (V).
3. The native applies 6 to any non-6 entry (`1000099AC`, V). The setter calls `deletePlayer:` on
   any transition to 6, including 5 → 6 (`100007FB4`, V).
4. It explains why §22 (iPad plus one PSP) passed after 4D.2F and four-hunter sessions fail:
   propagation needs a third participant that is a PSP.
5. Timing fits: about 0.27 s after the close here, and 0.35 ± 0.2 s in the §37 run. The vector
   cadence allows 0–1 s.

What would confirm it without a new experiment:
- the PPSSPP logs or the iPhone log of this run;
- otherwise, the model harness (§12) reproducing the deletion offline.

A 60 s timer is the alternative. The 64.5 s quest makes it worth excluding, but it would not track
the close in two independent runs.

**§37 reassessed.**
- Its statement "no other path yields status 6 within 0.35 s of the close" is wrong: it omitted
  the vector path.
- Its reset hypothesis is unsupported: this run had an orderly EOF, and the deletion happened
  anyway.
- The 4E.4 transport changes are correct and their diagnostics proved useful, but they do not fix
  the defect.

### 4.6 Transport cleanup and hall resynchronization
- After quest exit both games close their handles. MHNet frees the slots, and PTP connections are
  discarded by incarnation (V).
- Hall resync depends on `getMatchPlayers:`. A peer erased in the quest stays absent until a PRO
  roster change (V, §37). This is where the quest-scoped game decision becomes session-scoped.

### 4.7 Peer departure and rejoin (§27, §33, §34)
- PRO DISCONNECT removes a peer from the registry, a roster result removes it from the adapter,
  and rejoin creates a new incarnation (V).
- The hall LobbyNet watchdog (`100228EE0`) would delete natives periodically, because PSPs never
  send the native type-22 acknowledgment. Presence retention keys off that callsite and a
  601-update credit window (`mhnet_native.mm:601`, `native_adapter.cpp:290-305`). It works, but it
  is a second, separate patch on the same erasure mechanism.

## 5. Findings

- **F1. Competing writers of membership.**
  - Game-facing membership has four writers (§2.3).
  - PRO is the only authority MHNet has, but the game's deletions override it until the next PRO
    change.
  - Evidence: `native_adapter.cpp:290-321,590-612`; `native_owner.cpp:448`; §27, §37.
- **F2. Forwarded semantic state.**
  - The status vector is the only untranslated field whose meaning differs by platform
    (`gameplay_filter.hpp:3-6`).
  - It is the probable 4E.4 trigger (I, §4.5).
- **F3. The native failure detector is patched piecemeal.**
  - The original iOS contract is simple: streams to in-match players never fail (§22).
  - MHNet reproduces it per case: remote close only after an orderly EOF (4D.2F), then peer resets
    (4E.4), with PRO loss handled separately (`native_owner.cpp:781-889`).
  - The rules depend on how a close arrived (errno, ordering, drain timing), which is exactly what
    varies across devices and stacks.
- **F4. Callsite- and timing-keyed policies.**
  - Presence retention: return address `0x100228EE0` plus 601 updates plus receive-token credit.
  - Remote-close: termination class plus PRO membership.
  - The identification gate: request correlation.
  - Only the last is a protocol translation with a verified rule (§36). The first two are
    lifecycle policies that would be unnecessary if membership had one source (F1).
- **F5. Hidden coupling between the hall and the quest.**
  - A quest-time decision (QuestNet status 6) changes hall state (the hunter table) through the
    shared `getMatchPlayers:` roster.
  - In the original, the coupling was harmless because GameKit never produced a false status 6.
- **F6. Diagnostics answer "what happened to MHNet", not "what did the game decide".**
  - `deletePlayer:` is logged only as a count.
  - Its caller is already resolved for retention (`presence_caller`) but not logged.
  - QuestNet statuses and forwarded vectors are not observed.
  - Each physical failure therefore needed a static trace to find the deciding path.
- **F7. Tests validate MHNet's own contracts.** See §8.
- **F8. Defaults that encode early scope.**
  - Two participants before 0x6704 (`session.cpp:604`).
  - The four-hunter maxima are game limits (`types.hpp:63`, `native_adapter.hpp:43`) and are
    correct.

## 6. Compatibility policies classified

| Policy | Stage | Class | Reason |
|---|---|---|---|
| Lobby record translation (`lobby_codec`) | 4B.5–4E.2 | necessary | verified layout differences |
| Gameplay record whitelist and translation | 4D.2C–4D.3B, health sync | necessary | verified layouts; drops only unrepresentable records |
| Status vector pass-through | 4D.2C | **incorrect in mixed sessions (I)** | the PSP's 6 means "PTP gone"; on a native it deletes |
| 0x6005 identification gate | 4E.3 | necessary | verified PSP request/response semantics |
| Guild Card relay (chunking, acknowledgment relay) | 4D.3E.2 | necessary, complex | chunk sizes differ by platform; keep, but model-test it |
| Remote close (`TcpSend` 0 after orderly EOF) | 4D.2F | necessary effect, fragile rule | depends on close classification; subsumed by one liveness contract |
| Peer-reset termination classes | 4E.4 | redundant as policy, keep as diagnostics | premise not confirmed; same effect as above |
| Hall presence retention | 4D.3C | necessary effect, fragile implementation | callsite, timing and credit keyed; subsumed by PRO-sourced membership |
| Roster republication only on PRO change | 4C.2.1 | incomplete | the only recovery from game deletions |
| Solo hall matched on PRO join | 4D.3D | necessary | follows PRO membership |
| Session-loss identity and error path | §33, §34 | necessary | follows PRO/session authority |
| Inbound critical-entry eviction | 4C.3 | necessary | protects departures and announcements |
| Two-participant default | 4D.2C | fragile | should be "unknown" until 0x6704 is seen |

## 7. What MHNet must do and what the game keeps

MHNet must:
- provide membership, as one projection of PRO into the GameKit roster;
- reproduce the GameKit transport contract (reliable to in-match players, no failure except
  membership loss);
- translate records whose bytes or semantics differ by platform;
- map identities;
- report diagnostics.

The original game keeps:
- quest-level peer lifecycle: status machine, departure, its timers and Cockpit messages;
- hall participant logic.

MHNet must never invent game state, packets, acknowledgments or timers.

Grey zone: game decisions that are only meaningful under GameKit, mainly `deletePlayer:`. They
should reach MHNet as information, classified by callsite, and should not mutate PRO-derived
membership.

## 8. Do the tests model the original game?

Status:
- 32 core suites test components (session, registry, transports, codecs, adapter, owner).
- `native_host_test.mm` (about 30 scenarios, more than 2300 checks) drives the real hooks, with
  the test acting as the game.

What is missing (V, by inspection):
- No test runs the game's decisions: the QuestNet status machine (send and recv pumps, vector
  apply, controller timers), the LobbyNet watchdog, or `deletePlayer:` issued by the game in
  response to MHNet's signals.
- No PSP behaviour (`088A7F6C` marking a disconnected peer 6, its vector broadcasts, 20 s
  inactivity).
- No multi-node scenario with three or four participants of mixed platforms, no exit-order
  permutations, no repeated quests across exits.

Why the 4E.4 tests passed while the device failed:
- They assert that `TcpSend` returns 0 and that the roster is kept.
- The roster was lost by a `deletePlayer:` the game issued, which no test issues.
- The tests encoded the hypothesis being fixed (resets), so they could not falsify it.
- The same applies to 4D.2F and 4D.3C: each test checks MHNet's response to the stimulus the
  developer expected, not the game's response to MHNet.

## 9. Scalability

- **Participant counts:** limits of 4 are game limits.
  - Two-participant sessions cannot exercise third-party effects (status-vector propagation,
    LobbyNet acknowledgments relayed between natives).
  - Defects appear first at 3–4.
- **Platform mix:** native↔native and native↔PSP pairs behave differently on close, because the
  PSP observes PTP state and the native does not. With N natives and M PSPs, every combination
  where M ≥ 1 and N + M ≥ 3 can propagate a PSP status 6 to natives (I).
- **Join order:** the hall paths are symmetric (§27). Quest roles come from 0x6704 indices. No
  order dependence was found.
- **Repeated quests:** slot incarnations and PTP generation checks isolate quests (V). Erased
  roster entries carry over between quests (F1).
- **Internet play:**
  - PTP and PDP connect peers directly by LAN address (`lan_policy`, local interface discovery).
  - Internet play needs a relay or NAT traversal in the transport layer only, if membership and
    translation stay transport-agnostic.
  - Today the owner mixes transport servicing with lifecycle policy (`service_streams` decides
    `TcpSend` semantics), which would make that harder.

## 10. Options

| Option | Content | Cost | Risk |
|---|---|---|---|
| A. Retain and patch | Next fix: rewrite or suppress vector 6 for PRO-present peers | small per defect | continues the pattern: each new combination is a new physical failure; vector rewriting changes game state on the wire |
| **B. Targeted refactor** | (1) PRO-sourced roster plus classified `deletePlayer:`; (2) one stream liveness contract; (3) original-behaviour model harness; (4) decision diagnostics | moderate: adapter roster and presence (~300 lines), owner stream policy (~120), new harness | changes a confirmed original semantic (`deletePlayer:` erasure); needs the model and the open question in §13 first |
| C. Redesign | for example a full GKMatch emulation, or PSP-side semantics everywhere | large | discards verified, tested components without evidence they are wrong |

## 11. Recommendation and migration

Option B, in this order. Each step is separately testable.

1. **Harness first (no production change).**
   - Transcribe the verified state machines into a test-only model: native QuestNet (setter,
     pumps, vector apply, controller loop), PSP QuestNet (`088A7F6C`, `088A812C`, `088A84B4`),
     the LobbyNet watchdog, and GameCenterSupport roster semantics.
   - Run N natives and M PSPs over the real MHNet core (Adapter, slots, gameplay filter) with an
     in-process PRO.
   - Acceptance: the harness reproduces the 4E.4 deletion offline. If it cannot, the vector
     hypothesis is wrong.
2. **Decision diagnostics.**
   - Log every `deletePlayer:` with its callsite class (watchdog, QuestNet status 6, quest loop,
     unknown).
   - Log the observed status vectors per peer: counts of 5 and 6 in forwarded frames, read in the
     gameplay filter.
   - Diagnostics only, so that the next physical run answers its question directly.
3. **Membership projection.**
   - `roster_` is always PRO membership. `deletePlayer:` from QuestNet hides the peer from
     `getMatchPlayers:` only until the local quest teardown (or is ignored).
   - The watchdog callsite is ignored while PRO lists the peer, which replaces presence retention.
   - `deleteAllPlayerPerson` keeps its confirmed semantics.
   - Genuine loss stays covered by PRO membership.
4. **Stream liveness contract.**
   - `TcpSend` returns 0 to any slot whose peer is a current PRO member, whatever happened to the
     socket. It returns 1 only after PRO loss, session end or a local fault.
   - Termination classes remain diagnostics.
5. **Re-derive the acceptance matrix from the harness.**
   - Dimensions: participants 2–4, platform mixes, every exit order, repeated quests.
   - Physical runs then confirm a small set of predicted outcomes.

Risks:
- Step 3 departs from the original `deletePlayer:` erasure. That is justified only if nothing
  in the game needs a QuestNet-failed peer missing from `getMatchPlayers:` during the quest (U,
  §13).
- PRO liveness detection is slower than GameKit's for a dead device, so a dead peer stays visible
  until PRO drops it. The PSP world already behaves that way.

## 12. Verification strategy

- **Model-based multi-node tests** (step 1): properties checked over the full matrix, not
  examples. Examples:
  - "no hunter that PRO still lists disappears from any remaining hunter's hall after any quest
    exit order";
  - "no status 6 reaches a native for a PRO-present peer unless a local fault occurred".
- **Trace conformance:** replay captured logs (`hall.state`, `quest.stream`, `adapter`, `owner`
  events) against the model's predicted event order. Divergence means the model or MHNet is wrong
  before any device is used.
- **Differential checks against the original code:** the model's functions are transcriptions
  with addresses. Each gets a table test derived from the disassembly branch conditions. Where
  practical, also check against FreedomUniteRecomp's PSP code paths.
- **Diagnostics that decide** (step 2): every physical failure should identify the deciding
  original path from the log alone.
- **PSP-side runtime evidence with existing tooling:** the MPA.5 bounded PSP evidence runner
  (ModKit plus the recorder, `MPA5_RUNTIME_ACQUISITION.md`) can record each PSP status-6
  transition at `088A84B4`, with the peer index, during the next physical run. That settles the
  vector hypothesis on the PSP side. It needs a new recipe, not new infrastructure. The suspension
  limits in `MPA5_KNOWN_LIMITATIONS.md` apply: stop only on status 6, which is rare, so quest
  timing is not disturbed.
- **Physical testing** becomes confirmation of model predictions for a small matrix, not
  discovery.

## 13. Open questions and remaining uncertainty

- Which path set status 6 in the failed run (vector propagation, I; 60 s timer, less likely).
  To resolve: the iPhone log and the PPSSPP logs of that run, or the harness.
  Harness follow-up: the mechanism is reproduced offline in3/4-hunter mixed sessions using
  original QuestNet on both ISAs and real iPad MHNet. FIN triggers PSP recv branch088A8EF8
  (RA088A8F00), status5→6, then native vector caller1000099FC issues the deletion while PRO
  remains unchanged. First transition here is recv-error, not the originally proposed GetPtpStat
  send-pump branch. Negative control withholds PSP ticks after exit and preserves status5/roster.
  See HARNESS.md and `local/harness/verification-gjuzm5mn/verification.json`. The physical run's
  exact path remains inferred; this is not full capture replay or complete PPSSPP emulation.
- PPSSPP's `GetPtpStat` state after a remote close (U). This review relies on the PSP code reacting
  to state ≠ 4. Whether PPSSPP reports the change immediately determines the timing.
- Whether any game code reads `getMatchPlayers:` during a quest in a way that relies on the
  status-6 erasure (U). This blocks step 3 and needs a static trace of `getMatchPlayers:` callers
  while `lb_scene` is −2.
- Whether the iPhone's own game deleted anything in this run (U, no iPhone log).
- §16 detail corrected: config +0x54 is stored at controller +0x134 (60.0), and +0x50 is stored
  as an integer 15 at +0x13C (`100007F28-100007F40`, V).

## 14. Phase1 executed-code follow-up

The initial §8 test gap now has a targeted harness: original native/PSP init, tick, exit, status
setters, pumps and vector apply run under Unicorn. The iPad uses real MHNet hooks, adapter,
owner, codec/filter and transports on SimNet. Original native6704 builders/queue/flush feed
MHNet for2–4 participants. Five scenarios,57 assertions PASS;3/4-hunter removals and negative
control repeat with byte-identical event/roster output. Exact evidence and commands: HARNESS.md.

This establishes a concrete counterexample to preserving membership only through transport
return-value policies: native TcpSend remote-close behavior cannot prevent an independently
received PSP vector from setting6. The original game issues the deletion itself; the harness
does not inject it. In the four-hunter run native removal follows exit by1.100s, not the exact
physical run delay. No60s native inactivity timeout is required.

Scope: one actual MHNet runtime, second-native GameKit peer model, PPSSPP HLE model, controlled
synthetic D/B profiles and controller descriptors. LobbyNet readers/watchdog, quest-area entry
and game-record application remain outside the harness. §8's historical absence statements
now apply to the earlier fixtures, not this added test. Recommendations in §§10–11 remain
proposals; no production refactor has been implemented. The physical cause remains inferred
though this mechanism is now demonstrated offline.

## 15. Phase 2 implementation (2026-12-08, uncommitted)

Implemented in the order of §11 (Option B):

1. Decision diagnostics.
   - `game.delete` event for every original `deletePlayer:`, with:
     - its caller, classified by the return address after the facade call: quest_status
       `0x10000801C`, hall_timeout `0x100228EE4`, quest_loop `0x1002C1E58`, or unknown;
     - the outcome;
     - the roster slot. The MAC is never logged.
   - `quest.vector` counts forwarded PSP peer-status vectors and their 5 and 6 entries.
   - `lobby.presence` reports deletions kept per caller, deletions honored and deletions not
     listed.
2. Membership projection.
   - `roster_` has a single source again: PRO publications. Session end and
     `deleteAllPlayerPerson` keep their confirmed semantics.
   - `Adapter::delete_player(name, caller)` keeps every PRO-listed member for every caller.
   - It erases a peer only if that peer announced its own hall departure (0x6205) in this
     incarnation. That is the original response to a real departure, and PRO removes the peer
     shortly anyway.
   - Presence retention and the 601-update expiry are removed. 0x6101 credit and silence remain
     as diagnostics.
   - Open question §13 is answered as follows. The original native-only session keeps a departed
     peer listed (§4.4). `getMatchPlayers:` readers (LobbyNet, the hall copy) run during quests.
     So no quest-scoped hide was added.
3. Peer-status semantics (objective 4).
   - The vector is forwarded byte for byte. Rewriting it would invent game state (Option A's
     drawback).
   - The incompatibility is resolved at the membership boundary instead: the game may mark a
     peer 6 for its quest, but that decision no longer changes network membership.
   - Assumption, not reverse-engineered: whether PSPs adopt each other's 6 entries.
4. Stream liveness contract.
   - `BackendOwner::end_stream` replaces the per-termination rules.
   - A stream that ends while its peer is a PRO member is reported as remote-closed: `TcpSend` 0
     and discard. This covers EOF, resets, path errors, write timeouts and transport discards.
   - Failure (1) is reported only after PRO loss (`mark_peer_lost`), at session end, or for a local
     fault (stream filter or resource fault, `local_close`, `membership_ended`).
   - New counter `stream_member_closed`; the termination class is a diagnostic only.
   - Contract change: native host `test_questnet_eof_drain` scenarios 6 and 7 (ETIMEDOUT receive,
     EHOSTUNREACH send) and the slot-reuse path failure now expect 0 while the peer is a member,
     then 1 after PRO leave.
5. Acceptance matrix from the harness: HARNESS.md "Phase 2 verification".
   - Refactor: 365/365 PASS.
   - Baseline `8faaa60` with the same harness: 45 invariant failures.

Contract changes in unit tests, documented in place:
- `native_presence_tests`: retention/expiry assertions now assert the diagnostic `fresh` state
  plus survival of the member. `outstanding_expiry` was replaced by `silence_never_removes`.
  Departure compaction is covered with four hunters.
- `native_adapter_tests` `native_roster_contract`: deletion is advisory for every caller.
- `gameplay_filter_tests` `peer_status_vector`: the vector is unchanged, and the counters are checked.

Suites run:
- core CTest: 32/32;
- native host (normal, ASan/UBSan, TSan): 2,327 checks each;
- harness: 8 scenarios.

Not done:
- F8: the participants default is still 2 before a 6704 is seen.
- No physical run, IPA or commit.

Risk as stated in §11: a dead device stays listed until PRO drops it.

### 15.1 Final pre-commit review (2026-12-08)

The review passed with no code defect. It reused existing tests and evidence.

**0x6205 hall-departure exception.**
- 0x6205 is the voluntary hall leave (`10000FE0C`/`088B14C0`). The joiner also sends it after a
  hall-full 0x6202 reply.
- Quest entry and quest exit produce none: the physical 4E.4 counters show no native 0x6205
  after the quest (V). So quest-only departures never reach the exception, and the harness
  confirms that.
- The tombstone records the decision but erases nothing itself. The erase happens only when the
  game then calls `deletePlayer:` for that peer, which is the original consequence of a 0x6205.
- The tombstone belongs to one peer incarnation. A UDP-lifetime reopen with the same incarnation
  does not undo it. Rejoining through PRO creates a new incarnation with no tombstone, and the
  next PRO publication lists the peer again.
- Residual asymmetry (accepted, documented): a peer that sent 0x6205 but stays in PRO is absent
  from `getMatchPlayers:` until the next PRO publication restores it. In the known flows (hall
  leave, rejected join) PRO leave follows.
- In the non-bidirectional lobby modes no tombstone is recorded, so the peer stays listed until
  PRO removes it, which is the safe direction.
- Tests: `ordinary_departure`, `identities_reconnection`, `survivor_presence` (four-hunter
  compaction), `admission_and_freshness` (departure from a full queue).

**Stream termination while the peer is in PRO.**
- Every transport end goes through `draining_eof` with its first cause recorded, or removes the
  connection. That covers orderly EOF, resets, `transport_failure`, `write_timeout`, cancel and
  membership end.
- After the drain, receive returns `disconnected`, so `end_stream` applies the membership test
  whatever the cause. Covered by `test_questnet_eof_drain` scenarios 0–8: ETIMEDOUT receive (6),
  EHOSTUNREACH send (7), PRO leave first (8), plus the reuse path.
- These are treated as local faults (failure, `TcpSend` 1):
  - filter failure (`malformed_record`, which also records `stream_fault`);
  - resource exhaustion;
  - `ready()` refusals (stale generation, missing membership, connection already gone).
- Residual edge (not changed; no observed or tested occurrence): if PRO re-announced a member's
  MAC with a new IPv4 address without a leave, `synchronize()` drops the connection. A pass that
  then sees `invalid_endpoint` reports failure although the peer is still a member.

**Remaining roster writers.**
- `publish_locked` (PRO results).
- `clear_roster_locked`: session end, failure, lost connection, `init_match_making`,
  `set_player_group`.
- The honored-departure erase.
- `deleteAllPlayerPerson`. Its only game caller is LobbyNet's `update` handler for result 10002
  (`100228B90`, single `bl` in the image). MHNet's `update` never returns 10002 (only 0, −1,
  −10000, 10000), so this path is unreachable under MHNet.
- Presence, the gameplay filter and the stream owner do not write the roster.

**Deferred:** F8. Before the first 0x6704, the gameplay filter assumes two participants. Frames
from indices 2–3 that arrive before the roster are rejected as malformed.

### 15.2 Physical acceptance

Physical acceptance of `phase2-pro-membership-1` (2026-12-08, operator report): **PASS for the
observed scenario.** The iPad no longer lost the iPhone hunter after returning from a quest, which
was the 4E.4 failure. No device logs have been analysed yet. Not physically verified: other
return orders (PSP-first, iPad-first), genuine disconnect and rejoin, repeated quests, 0x6205
departure, the documented residuals, and the deferred pre-0x6704 two-participant default. Those
remain verified offline only (harness) or open.
