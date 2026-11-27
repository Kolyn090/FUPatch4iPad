# Stage 3C PSP session and connection semantics

CONFIRMED below is static resident-path evidence. No live session, scheduling measurement or firmware behavior is VERIFIED. [API contracts](GAME_NETWORKING.md), [identity/groups](IDENTITY_AND_ROOMS.md), [native slots](../ios/VIRTUAL_CONNECTIONS.md), [native matchmaking](../ios/STATE_MACHINE.md).

## Platform initialization and membership

Initializer **0x088AC5E0** advances an operation's state byte at +1 through 0→10→11→12→13→14. Adhoc mode invokes NetInit(0x20000,0x20,0,0x20,0), AdhocInit, ctlInit(stack 0x2000,priority 0x30,product 0x09A1DC30), and AddHandler(callback 0x088AC0E8,user 0). State 14 sets completion=1 and returns success. Negative results populate operation+8 and error completion=2. The alternative infrastructure branch uses Inet/Apctl rather than proving a different Adhoc wire protocol.

**0x088AC308** configures the platform networking utility: a size0x44 structure at 0x09A1DC4C, Adhoc action2 and group pointer0x09A1DC40. Its asynchronous state loop calls utility NIDs listed in [IMPORTS.md](IMPORTS.md#other-networkplatform-declarations); observed status2 invokes the update call, 3 invokes shutdown, and 0 completes or reports error, with separate cleanup states 90/91. Exact original utility API names remain unresolved. It supplies group membership behavior despite absent direct ctl Create/Connect/Join imports.

Callback **0x088AC0E8** handles event 1 by clearing stored error and setting flag 2, event 2 by clearing error and setting flag 4, event 0 by storing the error and forwarding `(error,8,user)`, and event 3 by forwarding `(0,7,user)` to up to eight registered game callbacks. Original thread/executor and callback timing are UNKNOWN; the numeric events are not renamed Matching events.

Teardown **0x088AC870** uses its state byte at +2 and completed-init level at +5. It conditionally disconnects and waits on callback flags, removes the handler, then calls ctlTerm, AdhocTerm, NetTerm and completes at state 24. This is asynchronous ordered cleanup, not immediate context destruction. Full cancellation/late-event behavior and all alternate task exits remain unverified.

```mermaid
flowchart LR
    I["Net → Adhoc → ctl → handler"] --> U["Utility configuration / selected eight-byte group"]
    U --> E["Ctl event flags / callbacks"]
    E --> P["Peer list / lobby / per-peer connections"]
    P --> D["Disconnect, wait, delete handler, term"]
    N["Native auth and 32-target GameKit update loop"] -.-> A["Proposed lifecycle bridge"]
    A -.-> E
```

Dashed edges are proposed adaptation, not recovered one-to-one state transitions. PSP's task states are distinct from native's 32-dispatch-target matchmaking loop and four virtual socket slots.

## Per-peer PTP progression

Driver **0x088A748C** maintains 32-byte peer entries and states 0..8. State1 advances after a code-level 1.0 threshold; state 2 opens a connection with remote logical port **20000+local participant index**, then state 3 polls connect. The listener path state 4 uses local port **20000+remote participant index**, then state 5 polls accept. Accepted MAC[6] must equal the expected peer. On success it closes the old listener and replaces its handle with the **new accepted SDK handle**; a mismatched accepted peer is closed. State 6 is connected; state 7 closes and becomes failed state 8. Overall completion waits for entries in states 0/6/8. Retry/timeout branches close or restart connections. Neither the threshold nor SDK retry settings are observed runtime measurements.

PTP-open/listen configure buffer 0x2000, retry interval250000 and retry count100; listen backlog 3. Connect/accept poll with timeout 0 / nonblocking 1. Native uses virtual type-2 control messages and accept reuses a slot, requiring separate backend listener/accepted ownership. Native slot identifiers are not PSP descriptors, and native control messages are not PSP application bytes.

## Data, error and departure requirements

PDP creation binds the config's logical port and local MAC; deletion invalidates the game handle. PDP messages retain datagram boundaries and source identity. Lobby uses port 10000, bulk gameplay20001; reliable peer ports are indexed as above. PSP send wrappers return byte counts on success; receive wrappers translate WOULD_BLOCK to zero bytes. PTP send treats a successful **short** count as game error-12. PTP receive returns the actual count and the game accumulates incomplete six-byte-framed records. These contracts require backend buffering, count/error translation and deliberate backpressure; plain forwarding of socket return values is insufficient.

The game actively queries PTP state/buffer availability and the reliable constructor can omit a class of record under pressure. Native's inspected status helper is synthetic (connected state 4 / space 0x2000), and its reliable facade reports full requested success without updating the caller length. Shared framing therefore does not establish identical queue policy.

Ctl disconnect, peer refresh and PTP close are different operations. Peer removal must update registry, connection ownership, pending I/O and game-facing state consistently. PSP leader/sort policy, all higher-level player-departure consequences, cancellation races, callback ordering and quest authority remain UNKNOWN. No Matching or GameMode import/direct call was recovered in the resident scope. Do not add mandatory Matching callbacks merely because PPSSPP provides them.
