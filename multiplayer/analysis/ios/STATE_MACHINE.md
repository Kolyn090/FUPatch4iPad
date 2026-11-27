# Stage 3B matchmaking state machine

Scope is `-[GameCenterSupport update]` at **0x100454684**, plus request/completion helpers and selected game task callers. No live service or timing behavior was measured. Static branch/state values are CONFIRMED; lifecycle labels are descriptive/INFERRED, and a complete runtime transition trace remains UNKNOWN.

## Dispatch and analysis method

The implementation reads `matchProc`, subtracts 1, checks unsigned value <=31, then uses **32 signed relative offsets** from VA **0x1004557E0**. `ldrsw` at **0x100454814**, add at **0x100454818**, and `br x8` at **0x10045481C** establish the dispatch. State 0 and values outside 1..32 take the default/common return path. Each target below was independently decoded from the actual table and checked to lie within the function's instruction region. Ghidra's switch recovery was checked against those targets and relevant instruction paths; no invented original enum names are used.

The table records recovered branches and shared actions, not an exhaustive truth table of concurrently mutable flags. Especially in states 8, 12–14 and 19, one case can enter shared code or perform multiple state writes during a single update. Those ordering details must not be flattened into unconditional diagram edges.

| State (decimal) | Exact entry VA | Recovered action / transition conditions |
|---|---|---|
| 1 | `0x100454820` | Wait for isDisconnectTimeOut; true enters the state-2 request block. |
| 2 | `0x100454838` | If updateReturn==0, call matchMaking:0 and set state 3; otherwise set firstMatchMakingFlg=-2. |
| 3 | `0x100454864` | Nonzero error clears error and sets first flag -2/state 0. Completed matchmaking request resets timer and sets 4. Pending request at 15,000,000 us calls cancel and sets 7. |
| 4 | `0x1004548a8` | While matching, expectedPlayerCount==0 sets 6; otherwise 15,000,000-us threshold sets 5. |
| 5 | `0x10045491c` | matchedFlg triggers disconnect and clears matchingFlg; otherwise after 5,000,000 us set freeze flag. Either recovery action sets 7. |
| 6 | `0x10045495c` | Roster count>1 sets first flag 2 and state 12. Otherwise matched/timeout recovery reaches 7; an inactive wait remains in this state. |
| 7 | `0x100454990` | Reset timer; set 8. |
| 8 | `0x1004549b8` | When request no longer active, set 11; if matching still active, reset roster count to 1, detach match delegate, flush queues and set 9. At 5,000,000 us call cancellation helper. |
| 9 | `0x100454adc` | After 5,000,000 us disconnect and set 10. |
| 10 | `0x100454b24` | Conditionally timestamp disconnect at 15,000,000 us or roster count<2, then shares state-11 failure cleanup; timestamp condition is not a wait around that cleanup. |
| 11 | `0x100454b88` | Set first flag -1 and matchProc=0. |
| 12 | `0x100454bb4` | Reset timer, set 13, then enter its shared processing in the same call. |
| 13 | `0x100454be0` | Inspect errorStatus: positive codes except 3/13 return the code after clearing error and state; negative or 3/13 writes state 16 before shared processing. Request finished: autoCancel leads 16, otherwise reset timer/set 14. Active request at 10,000,000 us sets 25. Shared paths can overwrite an earlier state write. |
| 14 | `0x100454c30` | Expected-player count==0 and matched flag advances toward 16, handles addMatched timing, and can return to 12 at full computed population. Nonzero expected count at 15,000,000 us sets 15; unmatched-at-zero-count uses a 5,000,000-us freeze/recovery branch. |
| 15 | `0x100455678` | Shared branch sets 16. |
| 16 | `0x100454c94` | Snapshot playerIDs.count + expectedPlayerCount + 1 into oldCurrentPersons; reset timer and set 17. |
| 17 | `0x100454d30` | Population unchanged: after 3,000,000 us elect leader, leader sets addMatched=1/state 22, nonleader sets 12. Population changed: set 16. |
| 18 | `0x100454dc4` | After disconnect wait, updateReturn==0 calls matchMaking:1, sets first flag 2 and state 19; otherwise state 0. |
| 19 | `0x100454e38` | Error follows shared error-return path. Request done plus autoCancel sets 18; request done and unmatched resets timer/sets 20. Other branches wait. |
| 20 | `0x100454e88` | While matching, expected count==0 sets 16; at 15,000,000 us with outstanding expected peers set 21. |
| 21 | `0x100454efc` | matched flag disconnects/clears matching; otherwise after 5,000,000 us sets freeze. Recovery sets 16. |
| 22 | `0x100454f3c` | If request active, cancel and set 23; otherwise set 24. |
| 23 | `0x100454f7c` | Request no longer active enters state-24 work. At 5,000,000 us calls cancellation helper; otherwise waits. |
| 24 | `0x100454fb4` | If computed population<4 and isLeader()==0, call matchAdditional. In either case set 12. |
| 25 | `0x10045504c` | finishMatchmakingForMatch on current match, reset timer, set 26. |
| 26 | `0x1004550bc` | After 5,000,000 us use same leader decision as 17: leader→22 with addMatched=1, other→12. |
| 27 | `0x100455108` | Call matchCancel; set 28. |
| 28 | `0x100455130` | Request finished enters state-29 work. At 5,000,000 us calls cancellation helper; otherwise waits. |
| 29 | `0x1004553e4` | After isDisconnectAdterAddTimeOut: if not matching set 31; otherwise reset timer, roster count=1, detach delegate, flush queues, set 30. |
| 30 | `0x10045515c` | After 5,000,000 us disconnect; set 31. |
| 31 | `0x100455194` | At 15,000,000 us or roster count<2, timestamp disconnect. Forced flag: reset timer, state 32, clear force, return -10000. Otherwise initMatchMaking reset. |
| 32 | `0x10045525c` | After 5,000,000 us set 18. |

## Gates, statuses and timeout arithmetic

Before dispatch, matchOnline false clears forceDisconnectFlg and returns **-1**. A nonzero `wifiReachability getOffStatus` stores the current microsecond value, sets updateReturn to **10000**, and returns it. A nonzero `getRealStatus` sets updateReturn to **10001** or **10002** according to a 5,000,000-us elapsed-time test, then continues dispatch. These numeric values are code observations, not a diagnosis of actual device reachability.

Normal/common return obtains updateReturn and clears it to 0. Shared error paths can instead return an NSError numeric code after clearing error/status state. Forced disconnect returns **-10000** at state 31. These are separate from PSP-shaped data-facade errors and from the higher-level lobby task's 0x800x namespace.

`initTimeOut` at **0x100454438** stores gettimeofday seconds*1,000,000 + microseconds. `isTimeOut:` **0x10045448C** and `isTimeOut:startTime:` **0x1004544FC** compare an unsigned **low-32-bit elapsed difference** with the uint32 threshold. Do not assume a monotonic 64-bit clock merely from the ivar's Q encoding. The named disconnect helper **0x100454550** clears flags after a 1,000,000-us difference when disconnectedFlg is set; otherwise it clears matchingFlg immediately and returns true. The additional-player disconnect helper **0x100454618** tests elapsed >=7,000,000 us. Thresholds are nominal code constants, not measured waits or performance results.

`firstMatchMakingFlg` is independently polled by **0x100456B28**. Observed writes include **0** pending/reset, **2** successful/proceeding, **-1** failure and **-2** cancellation/early-failure paths. The higher-level task at **0x10000EEDC** handles positive/nonpositive/-2 differently. It must not be replaced by updateReturn or a simple “socket connected” boolean.

## Request/completion contracts

- **0x100452D1C** `matchMaking:` sets request default/min=2, max=4, numeric group and attributes 0xFFFF for argument 0 or 0xFFFF0000 otherwise. It resets flags/error/timeouts and dispatches **0x100452F5C** to the main queue. That block calls findMatchForRequest:withCompletionHandler: with completion **0x100452FE4**.
- Initial completion on error-free non-null match sets matchingFlg, calls finishMatchmakingForMatch:, detaches old delegate, sets myMatch and assigns self as delegate. Error code **2** is excluded from its stored-error/cancel branch; other codes set errorStatus, first flag -1 and cancel. It always resets timeout and clears matchMakingFlg.
- **0x1004532C4** `matchAdditional` sets min/default=roster count+1, max=4, same numeric group, attributes 0xFFFF0000. Main-queue block **0x100453454** calls addPlayersToMatch:matchRequest:completionHandler: for current match. Completion **0x1004534FC** treats error codes **2 and 13** specially, stores other codes, cancels on error, resets timer and clears matchMakingFlg. Successful completion may set autoCancel when expected count is zero and finishes matchmaking.
- **0x100455D38** `matchCancel` resets timeout and asks GKMatchmaker to cancel only while matchMakingFlg is true; it does not synchronously clear that flag. **0x1004536E4** `disconnect` calls current match disconnect only while matchingFlg is true, then sets disconnectedFlg. Framework callback ordering remains unobserved.

```mermaid
stateDiagram-v2
    [*] --> InitialWait
    InitialWait --> InitialRequest: states 1 and 2
    InitialRequest --> WaitPeers: request completion and states 3 and 4
    WaitPeers --> MembershipLoop: roster greater than one, state 6 to 12
    WaitPeers --> InitialRecovery: timeout or peer-change recovery
    InitialRecovery --> IdleFailure: states 7 through 11
    MembershipLoop --> AddPlayers: leader decision, states 17 and 22 through 24
    AddPlayers --> MembershipLoop: state 12 and completion processing
    MembershipLoop --> RestartRequest: state 18 path
    RestartRequest --> MembershipLoop: states 19 through 21
    MembershipLoop --> Teardown: matchEnd or forced cancellation
    Teardown --> Reset: states 27 through 31
    Teardown --> RestartRequest: forced path through state 32
```

This diagram groups the CONFIRMED numeric branches; it omits flag-dependent alternatives and does not claim a complete event ordering. The exact entries/conditions are in the table.

## Game-facing lifecycle and authentication

| C wrapper VA | Confirmed operation |
|---|---|
| `0x100456980` | Start authenticatePlayer |
| `0x1004569B4` | Stored authenticated flag false→0; otherwise live isAuthenticatePlayer false→-1, true→1 |
| `0x100456A24` | initMatchMaking reset |
| `0x100456A58` | matchOnline=1, first flag=0, state=1 |
| `0x100456ACC` | matchOnline=1, state=18 |
| `0x100456B28` | Return firstMatchMakingFlg via isFirstMatchMaking |
| `0x100456B5C` | Return update result |
| `0x100456B90` | matchEnd; method sets matchOnline=1 and state 27 if request active, otherwise 29 |
| `0x100456BC4` | State=29, first flag=-2, cancel, then store caller's force-disconnect flag |
| `0x100456C50` | Return matchOnline |
| `0x100456C88` | Store caller's uint32 playerGroup |

Authentication is a **separate initialization/polling path**: `0x100217CE8` has a branch calling reset and authentication, then polling `0x1004569B4` and selecting follow-up states according to its result. The inspected GameCenterSupport update itself does **not** call isAuthenticated or the Lobi API. Stage 3A's broad “authentication/state machine” description should be read with this narrower recovered separation. Exact enforcement across every alternate entry path and actual login success remain UNKNOWN.

## Lobi coordination and remaining uncertainty

Hall entry **0x10022A35C** first sets the GameKit group and starts state 1, without a Lobi readiness check in that prefix. The subsequent task **0x10000EEDC** polls firstMatchMakingFlg; a later branch calls Lobi status accessor **0x1003DF100** at **0x10000F100**. If status==0 it reads the GameKit roster and sets Lobi status to 6 for fewer than two players or 1 otherwise. The branch then advances the task; **nonzero Lobi status also advances**, via `cbnz w0,0x10000F248`. This is coordination, not a wait for Lobi account/group completion at that site.

The separate game routine **0x100229870** still drives Lobi initialization/status work as recorded in [LOBI.md](LOBI.md). No evidence establishes that attaching the Lobi view is required for GameKit payload transmission. Nor does this scoped trace prove that every higher-level lobby/social gate can be removed. Complete social status meanings, indirect task transitions, asynchronous callback ordering, transient NSError domains/codes and actual service availability remain UNKNOWN. Preserve the existing crash workaround; no patch or bypass is proposed here.
