# Stage 3A GameKit lifecycle

**CONFIRMED static architecture.** The defined class `GameCenterSupport` conforms to `GKMatchDelegate`, owns GKLocalPlayer/GKMatch/GKMatchRequest objects, manages the native peer table and carries game packets. This finding is based on call-site selector references and data flow, not merely framework strings. Input identity: [BINARY_IDENTITY.md](BINARY_IDENTITY.md).

## Authentication and identity

`authenticatePlayer` at `0x1004528A4` obtains `GKLocalPlayer localPlayer`, checks `authenticateHandler` and installs a block using `setAuthenticateHandler:`. The block entry `0x10045293C` presents a supplied authentication view controller through the app's root view controller, or consults `isAuthenticated` and calls `localPlayerDidChange:`. The method `isAuthenticatePlayer` at `0x100452A9C` directly forwards `isAuthenticated`; the stored `_authenticated` flag should not be treated as independent evidence of an active authenticated service session.

`localPlayerDidChange:` at `0x100452C5C` uses `playerID` / `UTF8String` and a 16-byte `strncpy` into the local roster entry. The roster metadata is four char[16] entries plus a uint count. Peer arrival/departure is handled by `match:player:didChangeState:` (`0x100453824`): numeric state 0 returns immediately, 1 adds a previously absent peer if count <4, and 2 removes a matching remote entry and compacts the roster; `getMatchPlayers:` (`0x100455AD0`) copies **0x44 bytes** under `_pInfoLock`. Its C wrapper is `0x1004570DC`, called by both game UI/session routines and the Lobi-adjacent routine at `0x100229870`.

**UNKNOWN.** Actual authenticated player IDs, their lengths/truncation behavior in real sessions, uniqueness after the 16-byte copy, nickname mapping, and any conversion to virtual MAC[6]. No Game Center login was attempted. The peer ID is not a native hardware address or demonstrated PRO identity.

## Match acquisition and termination

| Entry / address | Recovered behavior |
|---|---|
| `initMatchMaking`, `0x100452AC8` | Resets flags, group, roster count, error status, 0x50-byte virtual-socket table and receive queues |
| `matchMaking:`, `0x100452D1C` | Configures request default/min players **2**, max **4**, numeric playerGroup from self; playerAttributes **0xFFFF** for argument 0, **0xFFFF0000** otherwise; resets flags/timeouts |
| Block `0x100452F5C` | Invoked on `_dispatch_main_q`; obtains `GKMatchmaker sharedMatchmaker` and invokes `findMatchForRequest:withCompletionHandler:` with completion entry `0x100452FE4` |
| Completion `0x100452FE4` | On non-null match / no error, checks expectedPlayerCount, replaces old match/delegate, sets matching flag, calls `finishMatchmakingForMatch:`; on error inspects `code`, stores codes other than **2**, sets first-match flag -1 and cancels |
| `matchAdditional`, `0x1004532C4` | Reconfigures request using current-person count and max 4; dispatches another main-queue block for adding players |
| `update`, `0x100454684` | Large state machine consulting authentication, matching flags, roster/reachability and timeout helpers; full transition meanings not recovered in this pass |
| `matchCancel`, `0x100455D38` | Resets timeout and, when matchmaking is active, asks the shared matchmaker to cancel |
| `disconnect`, `0x1004536E4` | If matching active, sends `disconnect` to myMatch and sets disconnected flag |
| `matchEnd`, `0x100455CC4` | Sets matchOnline true and matchProc to 0x1B or 0x1D according to matchMakingFlg; subsequent teardown belongs to the state machine |

Numeric masks, counts and error-code branching above are binary observations. They do not define a PRO group name, prove intended room/host roles, establish a GameKit error domain, or explain the tested communication error. Request creation is explicitly main-queue-dispatched at `0x100452F40`; framework completion/receive scheduling was not observed at runtime.

```mermaid
flowchart TD
    A["authenticatePlayer / authentication handler"] --> P["localPlayerDidChange: / playerID roster"]
    I["initMatchMaking: flags and queues reset"] --> R["matchMaking: request 2 to 4 players"]
    P -.-> R
    R --> M["Main queue block: findMatchForRequest"]
    M --> C["Completion: match and NSError"]
    C --> S["Success: attach delegate and match"]
    C --> E["Error code branch / cancellation"]
    S --> D["GKMatchDelegate data and connection changes"]
    D --> U["update state machine"]
    U --> T["disconnect / matchEnd / matchCancel"]
    U -.-> R
```

Dashed edges summarize **INFERRED** lifecycle dependencies/retry possibilities; they are not a complete recovered state diagram. No state transition timing is measured here.

## Data and delegate behavior

The two send modes are concrete instruction values: datagram helpers use **1**, stream/connection helpers use **0**. These correspond to the conventional GameKit unreliable/reliable distinction, but the OS transport implementation, loss behavior and delivery guarantees were not measured. The [data-path report](NETWORKING.md) details the native envelope, queues, truncation and return values.

The class implements the older NSString-player callbacks. The protocol metadata also declares newer GKPlayer callback forms with zero IMPs; their presence is not evidence that this class handles them. `match:didFailWithError:` at `0x100453A48` returns immediately, while the *match-acquisition completion* inspects an error code. Stage 3B should examine both sites when localizing a failure; changing the empty delegate alone would not explain the existing error.

`isLeader` (`0x100453758`) compares 16-byte roster names using `strncmp` and returns the index of the lexicographically smallest nonempty candidate. The exact relation between that index and gameplay host/authority is **INFERRED**, not recovered session authority.

## Comparison limits

GameKit numeric playerGroup and playerAttributes select requests; no PRO product[9], group[8] or BSSID equivalence was established. GameKit peer-string membership and its virtual socket table offer candidates for an adapter, not the existing PRO registry. GameKit “TCP” receives queued message records and discards truncated remainders; PPSSPP PTP supplies a byte stream. Native opaque payloads remain **UNKNOWN** relative to PSP MHFU. See [integration boundary](INTEGRATION_BOUNDARY.md).
