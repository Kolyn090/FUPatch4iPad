# Stage 3D transport and lifecycle adaptation

Original behavior is **CONFIRMED static/source** in [PSP game networking](../analysis/psp/GAME_NETWORKING.md), [native ABI](../analysis/ios/NATIVE_ABI.md), [native slots](../analysis/ios/VIRTUAL_CONNECTIONS.md), [PSP session](../analysis/psp/SESSION.md) and [direct-P2P specification](../analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification). All MHNet requirements here are **PROPOSED**. No runtime timing, connectivity or hook contract is VERIFIED.

## Initial profile and shared invariants

Use explicit legacy IPv4 direct-P2P, offsets 0, relay/ENet/UPnP off, distinct peer IPv4 addresses, selected product ULUS10391, explicit eight-byte PSP group, maximum four title participants. These are prototype constraints, not claims about general device/network compatibility. Control login uses TCP27312; PDP is raw UDP; PTP is plain TCP. Neither GameKit type/port envelope nor type2 virtual handshake is transmitted to PPSSPP. No Matching/GameMode/Discover requirement was established by resident title callers.

Core mutations and I/O completions execute on one serialized worker, with injected clock/socket/allocator interfaces for deterministic tests. Native/GUI callers enqueue commands or perform synchronized bounded polls; callbacks/events are delivered outside locks and never inline reentrantly during a state mutation. Every operation/handle/event carries context and membership generations. A local successful send means accepted into a bounded owned queue, never remote game delivery.

## PDP operations

| Operation | Original PSP / native difference | Required adapter pre/postcondition |
|---|---|---|
| Create | PSP binds localMAC/port/buffer; native increments shared-open count and ignores these arguments | Core owns one endpoint per explicit logical port 10000/20001 and refcounted users; no descriptor leaks. Native bridge must retain consumed config before ignoring it or use a proved fixed-channel policy |
| Delete | PSP handle invalidation; native shared refcount | Idempotent internal cleanup, stale public handle rejected; final owner closes endpoint and purges its generation's queued datagrams |
| Unicast | PSP resolves MAC→IPv4/port; native targets string/GKMatch | Require current member and numeric logical port, canonical alias conversion, complete copied bytes before return. Port10000 passes approved lobby codec; port 20001 passes approved gameplay policy |
| Broadcast | Both fan-out concepts; different sentinels and native inner destination | Snapshot eligible current-generation remote members. Send identical converted application datagram per target; no subnet broadcast assumption and no self echo. Inner unicast filter remains unchanged in meaning |
| Receive | Raw PDP supplies sourceMAC/port; native dequeues whole queued record and truncates/drop remainder on short buffer | Core preserves datagram boundary and source metadata; unknown IPv4 is rejected. Core short-buffer result TOO_SMALL reports required size without consuming. The native compatibility shim's recovered truncation/drop behavior is tested separately; initial native entry requires enough capacity for every translated record |
| Poll/timeout | PSP calls timeout0/flag1 on observed receive; native controls ignored | Initial title surface is nonblocking. No data→WOULD_BLOCK, no synthetic zero-length game message. Explicit bounded deadlines on async requests; no worker spin or sleep in native/UI caller |
| Send failure | PSP wrapper returns count/error; native facade status0/-1, outer wrapper reports full requested count | Admit atomically or reject before copy/publish. Fan-out partial OS failures are reported per target; no invented remote acknowledgement or retry of already queued stream bytes |

PRO peer membership must precede data acceptance. IP resolution and source-port reversal are defined by the pinned direct backend; shared-IP/NAT/offset variants require a separate profile. UDP fragmentation/reassembly is not an application feature of this prototype. [Lobby bounds](../analysis/protocol/LOBBY_TRANSLATION.md#bounds-buffering-and-failure-behavior) apply before allocation or native delivery.

## PTP ownership and progression

Core connection states are CLOSED→ALLOCATED→CONNECTING→CONNECTED or ALLOCATED→LISTENING→accepted separate CONNECTED handle; failure/cancel closes owned resources and emits exactly one terminal operation outcome. Handles include generation and are never OS descriptors exposed to a game. Connect/accept return PENDING without creating a second operation on each poll. Completion requires socket result/peer membership, not merely a timer.

PSP accepts a **new handle** while keeping listener ownership distinct. Native accepts into its original virtual slot (four slots, indices 0..3). The native shim owns `{slot,generation,backend_listener,backend_connection}`: accept success closes/detaches the backend listener according to the native consume-listener contract, replaces its backend resource, returns the original native slot and publishes peer/port outputs together. Failed accept leaves listener usable. The native per-peer driver0x100008EB8 proceeds to connected state without the PSP driver's explicit close/replace sequence; do not copy that PSP sequence onto an already reused native slot.

Remote peer/port must match the intended current-generation connection policy; an arbitrary accepted socket cannot impersonate another roster entry. Native type2 requests/responses are replaced by socket connect/accept completion, not forwarded. Logical reliable ports are 20000+game participant index; preserve [game-assigned indices](../analysis/protocol/PARTICIPANT_ORDERING.md), not arrival order.

| Data/lifetime event | Proposed invariant |
|---|---|
| Send | Copy the entire requested buffer or reject it atomically. Worker retains offset after every short OS write; retry WOULD_BLOCK from that offset, never resend the already written prefix. Native success preserves original length cell and reports full accepted count through its wrapper; PSP-style core callers receive actual accepted count/status |
| Queue exhaustion | Reject whole request with NO_SPACE; no short native success. Initial per-connection outbound budget0x2000 bytes is configurable and a prototype policy, not original reliable delivery capacity |
| Receive | Append partial TCP reads into owned per-connection storage. Expose available bytes without treating recv boundaries as messages. A six-byte gameplay framer may validate record lengths in a test/diagnostic layer; the existing native game already accumulates incomplete records |
| Framing | Require total byte>=6 and<=255; optional peer vector requires sufficient bytes. Parse complete records repeatedly, retain incomplete suffix, bound storage, reject malformed lengths. Do not insert a length prefix, MAC preface, GameKit envelope or lobby framing into PTP |
| EOF | Deliver already queued complete data according to explicit close policy, then EOF/DISCONNECTED; incomplete diagnostic/gameplay record at EOF is TRUNCATED, never fabricated padding |
| Close/cancel | Mark unusable before releasing descriptor, cancel pending requests, purge generation-specific queues and ensure one terminal outcome. A reused native slot cannot receive old bytes/completions |
| Retry/deadline | Preserve caller controls where consumed; PSP open/listen uses interval250000/count 100 and game has its own polling timers. Worker uses injected monotonic deadlines. Do not claim those values reproduce OS TCP keepalive or measured game timing |
| Status/backpressure | Core reports real state and queue capacity; the native status stub originally returns synthetic connected/space0x2000. A native shim must explicitly choose compatible status behavior and validate it against reached callers before native testing; unknown congestion must not be reported as remote success |

Targeted config evidence additionally shows PSP 0x088AB068 sets the inactivity field at config+0x4C to 20.0 while native 0x1002C1014 sets60.0; both reach game+0x130 and corresponding peer-time checks. These are code-unit values, not measured seconds. Preserve caller/game timing independently of transport deadlines; do not normalize them merely to make a shared timeout constant. [Gameplay evidence](../analysis/protocol/GAMEPLAY_COMPATIBILITY.md).

## Control lifecycle and status

Control ownership is CLOSED→TCP_CONNECTED→LOGIN_SENT→SERVER_RESPONSIVE→JOINING→JOINED→LEAVING; any state can terminate on local cancel/EOF/error. LOGIN has no success ACK: complete local write establishes LOGIN_SENT only. Parsed SCAN_COMPLETE establishes responsive server; join BSSID establishes processed membership, not application readiness. Initial join is serialized with scan/leave; unsupported concurrent requests fail BUSY.

Registration uses source-confirmed packed fields and lengths: nickname 128, product 9, MAC6; TCP parser handles partial/combined records by opcode-specific fixed length. Reuse [control packet definitions](../analysis/protocol/OPCODES.md) and [client state evidence](../analysis/psp/CLIENT.md#stage-2-external-control-client-lifecycle). Do not copy host structs with compiler padding onto the wire. Control heartbeat/timeout behavior remains separate from game retry/sequence logic.

Join accepts an explicit RoomSelection, not a guessed hash of HR/code. Validate group name/product and current generation; process peer notifications before admitting their data; publish stable immutable peer snapshots. Native game readiness has separate authentication/start/first-status/update/query contracts: neither TCP connected, empty scan nor one BSSID is sufficient to synthesize every success flag. Game lobby synchronization remains a later readiness state.

Leave immediately blocks new sends, advances membership generation and cancels pending joins before sending DISCONNECT when possible. Do not wait for an invented self-leave ACK. Close listeners/connections, clear receive/send/sequence/roster state and suppress late old-generation events. Notify consumers of membership loss without inventing a successful game leave exchange. Reset/destroy waits for worker cleanup and detaches event subscribers. Transport failure, PRO membership loss, game rejection and user cancel are distinct outcomes.

## Error namespaces and native compatibility

Core uses symbolic outcomes OK/PENDING/WOULD_BLOCK/TOO_SMALL/INVALID/NO_SPACE/TIMEOUT/REFUSED/DISCONNECTED/CANCELLED/UNSUPPORTED/PROTOCOL_ERROR, with original errno/PSP status retained only in diagnostics. No new numeric ABI is assigned by this document.

The native shim preserves **32-bit** status lanes and int32 lengths, **two-byte** ports and16-byte identities. Known mappings: connect/accept pending→0x80410709; PDP send failure→-1; PTP send failure→0x80410719; native PTP receive no-data→0x80410709 with length 0. The recovered invalid-slot receive can write -1 length while reporting WOULD_BLOCK; keep that compatibility behavior distinct from core INVALID, with a diagnostic. PDP WOULD_BLOCK leaves length/output identity unchanged. Native short receive copy/drop is an explicit compatibility boundary, not the core queue contract. Validating those effects and translated capacities is mandatory before any shim is considered deployable.

Original PSP game normalizer0x088AA14C maps platform values to game-local errors; original native matchmaking update has another status namespace including10000/-10000. Do not feed errno or codec UNSUPPORTED directly into either namespace. Higher-level async failure mapping remains a native runtime integration gate until caller state transitions are confirmed. A codec/schema refusal must remain visible and prevent a false READY state.

## Stage 4B.4.1 diagnostic receive policy

The [receive-only owner](STAGE4B_PDP_EXPERIMENT.md) is a tool boundary, not completion of the real PDP backend described above. It requires explicitly confirmed zero offsets/direct mode, binds127.0.0.2 before CONNECT, retains bounded raw datagrams and rejects uncertain pre-membership/roster-boundary traffic before current-member resolution. Physical source ports are recorded independently of TCP; no source-port10000 assumption is imposed. No reuse/fallback, UDP send, PTP or application/native delivery is added. Unknown/truncated/oversized/budget-clipped payloads are reported honestly. Actual installed routing/ports and reception remain separately gated.
