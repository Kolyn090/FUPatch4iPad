# Stage 3B virtual reliable connections

**CONFIRMED static behavior** of the [identified native image](BINARY_IDENTITY.md), from metadata, focused Ghidra output and inspected ARM64 instructions. These are GameKit message/slot operations, not OS TCP sockets. Source-like state labels below are descriptive. No packet exchange or runtime timing was tested.

## Slot layout and handles

`GameCenterSupport._socketTable` begins at self **+120**, with **four 20-byte entries**. Entry i is `self + 120 + 20*i`; returned handles are signed int32 indices **0–3**, with **-1** allocation failure. Slot 0 is valid. Table reset in `initMatchMaking` zeros all **0x50 bytes**.

| Slot offset | Width | Confirmed meaning / access |
|---|---|---|
| +0 | uint16 | Numeric logical port, directly loaded/stored; little-endian when serialized into native type-1/type-2 header |
| +2 | bool byte | `_isUsed`: 0 free, 1 allocated |
| +3 | signed char | Metadata spelling `_isResponseSened`; **0** initial, **1** request already issued, **0xFF / -1** connected gate |
| +4..+19 | char[16] | Peer identifier bytes. Empty first byte denotes a wildcard/listener; otherwise compared over all 16 bytes |

Metadata declares the layout; `madd ... #0x14`, `ldrb` at +2, `ldrsb` at +3 and 16-byte copies independently confirm it. Negative response state, rather than specifically equality to -1, enables type-1 receive and reliable send/receive gates. Observed transitions write only 0, 1 and 0xFF.

## Operations

| Method / VA | Exact state effect and result |
|---|---|
| `TcpOpen:port:` `0x100455DAC` | Linear scan from slot 0 for first unused entry. Set response=0, port=provided ushort, copy all 16 peer bytes, used=1. Return slot; all four used→-1. No connection request yet |
| `TcpListen:` `0x100456070` | Same first-free allocation; response=0, port=provided ushort, **only peer[0]=0**, used=1. Remaining peer bytes may retain old data until a connection record fills all 16. No OS backlog or separate socket |
| `TcpConnect:` `0x100455E00` | Unused→-1; matching inactive→-2; empty peer→-3. Otherwise poll `receiveCon:` for this slot. Matching queued record→response=-1 and return 1. No record and response=0→set response=1, send a four-byte type-2 record, release it, return 0. No record and response!=0→return 0 without resending |
| `receiveCon:` `0x1004540D4` | Locks connection queue, scans records with length >=4 for matching ushort port and either wildcard or exact peer[16]. Copies sender bytes into slot, removes **only that matching record**, returns 1; no match→0. Does not itself set response state |
| `TcpAccept:sender:port:` `0x1004560C0` | Unused→-1; matching inactive→-2. Poll receiveCon; no record→0. Match→response=-1; output peer[16]/port; send type-2 response to selected peer using reliable helper; return 1. **Reuses the listener slot** |
| `TcpSend:senddata:sendlen:` `0x100456228` | Requires matching, used slot, negative response state; failed gate→-1. Build type 1 with slot port and original payload, send via GKMatch mode 0, release packet. Return 0 when NSError pointer remains nil, 1 otherwise; does not return a byte count |
| `TcpRecv:recvdata:recvlen:` `0x100456374` | Same gate; failure→-1. Under TCP receive lock search matching port and peer[16]. Copy min(capacity,packet length-4), remove whole record, return copied length; no match→0. No retained remainder or native byte-stream assembly |
| `TcpClose:` `0x100456018` | Clears slot's used byte, leaving port/response/peer storage intact. If **any** other slot remains used, return without flushing. If all free, `receiveFlushTCP` clears both connection and reliable-data queues under their separate locks. No wire FIN/CANCEL is emitted |

The indexed methods do not show an index bounds check before table access. Allocation/close/listen do not acquire the table lock in their inspected bodies; the receive callback does. This documents the existing assumptions and does not establish race freedom. A future adapter must define its own validation/serialization policy without assuming the current methods already enforce it.

## Type-2 handshake and callback routing

Type-2 messages are four bytes: byte0=2, byte1 not explicitly written by the inspected constructors, bytes2–3=slot port in native little-endian order. Peer identity comes from GameKit's sender argument, not this record. `TcpConnect:` sends through `sendTCP:playerID:` at `0x100455F4C`; `TcpAccept:` sends its reply at `0x1004561E0`. The helper uses GKMatch mode 0.

At `0x100453A4C`, the data callback admits a type-2 record only when a slot is used, its response state is nonnegative, port matches and peer is wildcard or matches sender[16]. It queues the original record/sender in `recvDataCon`. Type-1 admission instead requires a used slot with **negative** response state and matching port/peer; its queue is `recvDataTCP`. Both queues evict the oldest record before adding when count >=64. Neither type supplies an operation generation or slot ID on the wire.

```mermaid
stateDiagram-v2
    [*] --> Free
    Free --> OpenPeer: TcpOpen copies peer and port
    Free --> Listening: TcpListen sets empty peer
    OpenPeer --> RequestSent: connect polls empty queue then sends type 2
    RequestSent --> Connected: receiveCon consumes type 2 response
    Listening --> Connected: accept consumes type 2 request and sends reply
    Connected --> Connected: type 1 data send and queue receive
    OpenPeer --> Free: close clears used
    RequestSent --> Free: close clears used
    Listening --> Free: close clears used
    Connected --> Free: close clears used
```

This diagram shows the normal **INFERRED request/response interpretation** of confirmed operations. A queued matching type-2 record can also be consumed by the first connect poll before it sends anything. The wire record has no request-versus-response bit. Repeated `TcpConnect:` after becoming connected is **not a sticky success query**: without another matching queue record it returns 0; the code does not return 1 merely because response==-1.

There is no method-local handshake timeout or resend once response=1. The send error is not used to reset that state. Game-facing polling/cancellation and the matchmaking state machine own the broader failure path. Closing/reopening one slot while another remains allocated does not flush stale queues; without a generation field, stale matching port/peer records are a future adapter concern, not a runtime-observed defect.

## Facade and PPSSPP differences

The [native ABI](NATIVE_ABI.md) maps connect pending→`0x80410709`, internal negative→-1, connected→0 status. Accept pending→`0x80410709`, negative→-1, success→**original listener handle**, not a newly allocated one. Close returns status 0; the outer game wrapper invalidates its int handle to -1.

PPSSPP's PTP open/connect/listen/accept/send/recv/close implementations are in [sceNetAdhoc.cpp:3910–4591](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L3910-L4591); its direct backend is [AdhocTransportP2P.cpp:592–1067](../../references/ppsspp/Core/HLE/AdhocTransportP2P.cpp#L592-L1067). PSP/PPSSPP accept creates a distinct connected handle while preserving the listener; native accept consumes the listener slot. PPSSPP PTP delivers an unframed byte stream with partial counts; native sends one type-1 message and reports full success/error, while short receives discard remainders. Game code above this backend does maintain stream-style accumulation buffers, so native receive record boundaries are not a safe substitute for recovered gameplay framing.

**INFERRED adapter requirements:** map native indices independently of backend handles; implement the caller-visible listener/accept contract; own buffering for partial TCP reads/writes; report native status/length effects; separate logical port from transport endpoint; manage cancellation, generations and teardown; translate player strings through a validated peer registry. Do not forward type-2 records into a PPSSPP PTP stream without evidence that PSP MHFU expects them. Actual PSP title behavior, timing tolerance, stale-record handling and physical execution remain UNKNOWN pending separate analysis/runtime validation.
