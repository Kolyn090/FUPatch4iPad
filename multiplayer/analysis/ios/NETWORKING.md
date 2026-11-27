# Stage 3A native networking architecture

Scope: static code and metadata in the [identified common baseline](BINARY_IDENTITY.md). **CONFIRMED** means observed binary behavior; **INFERRED** means a proposed interpretation or integration choice. No live networking was performed.

## Recovered layers

```mermaid
flowchart TB
    G["Game callers and serializer: only boundary callers inspected"] --> F["C facade near 0x10035F154: PSP-style error codes"]
    F --> W["C wrappers near 0x100456D44"]
    W --> H["Four-byte native packet envelope at 0x100455F7C"]
    W --> C["GameCenterSupport: identity, requests, virtual sockets"]
    H --> C
    C --> K["GKMatch / GKMatchmaker / GKLocalPlayer"]
    K --> R["GKMatchDelegate callback 0x100453A4C"]
    R --> Q["Locked UDP, TCP and connection queues"]
    Q --> W
    G --> L["Separate Lobi account, social group and chat UI wrappers"]
    L --> N["Nakamap SDK / embedded social view"]
    M["Proposed MHNet replacement boundary"] -.-> F
```

Solid edges are recovered call/data paths; the dashed MHNet edge is **hypothetical**. This does not identify the game's complete serializer or establish native/PSP message compatibility.

## Outbound datagrams

**CONFIRMED.** `0x10035F1A8` compares a destination's 16 bytes with a static value at `0x1005C7950`, substitutes null on equality, and calls `0x100456D44` at `0x10035F1FC`. The value's exact broadcast convention remains to be validated with callers. The wrapper checks `matchingFlg`, invokes `0x100455F7C` with type 0, and chooses `sendUDP:playerID:` (`0x1004558DC`) for a non-null destination string or `sendUDPALL:` (`0x100455994`) for null.

The builder consumes x0 payload pointer, w1 length, low 16 bits of x2 port and low 8 bits of x3 type (**inferred C argument types from instructions**). It allocates `NSMutableData` of signed length + 4, writes type at byte 0 and port at bytes 2–3, then copies payload at +4. Exact short evidence:

```asm
0x100455FE4  strb w22, [x0]
0x100455FE8  strh w23, [x0, #2]
0x100455FF4  add x0, x0, #4
0x100455FFC  bl 0x100496DAC       ; memcpy stub
```

Byte 1 has no explicit write in this helper; do not assign it a protocol meaning. The ushort is written/read directly on this little-endian image, without a byte swap. These are **native GameKit envelope bytes**, not the PRO control or Matching wire header.

At `0x100455968`, `sendUDP:playerID:` calls `sendData:toPlayers:withDataMode:error:` with data in x2, one-element player array in x3, **mode 1** in w4, error-out pointer in x5. `sendUDPALL:` uses `sendDataToAllPlayers:withDataMode:error:` at `0x1004559F0`, mode 1 in w3. The selector references are `0x10069A520` / `0x10069A528`. Both return -1 when matching is inactive; otherwise return whether the NSError pointer became non-null. They do not return a transmitted-byte count or consume the framework BOOL result. The outer `0x10035F1A8` maps a nonzero result to -1. Its wrapper returns 0 when matching is inactive, an important difference from the method's -1.

## Incoming datagrams

`-[GameCenterSupport match:didReceiveData:fromPlayer:]` at `0x100453A4C` receives match x2, NSData x3 and NSString sender x4. It requires data length >=4 and non-null bytes. Type 0 is accepted only while `_handleUDP` is nonzero; unknown types are dropped. Sender and original packet are stored in a `ReceiveData` object, under `_recvLockUDP`. At a queue count >=64 the oldest entry is removed before append (`0x100453D10`–`0x100453D54`). This is an observed drop policy, not a measured network limit.

`0x100456E44` tail-calls `receiveUDP:maxLength:sender:recvPort:` at `0x100453F34`. The method locks, takes the first packet, computes length minus 4, copies **min(payload length, caller capacity)** from +4, writes the header's ushort to the port output and copies the sender string into a zeroed 16-byte destination. It removes the entire queued packet even after a short copy. Empty queue returns 0. Buffer lifetime is bounded by the copy/queue operations; the future bridge must not expose an NSData pointer after release.

At `0x10035F154`, a receive result 0 maps to **`0x80410709`**; otherwise the output length is updated and status 0 returned. The pinned PPSSPP [ErrorCodes.h:613](../../references/ppsspp/Core/HLE/ErrorCodes.h#L613) independently names the same value `SCE_NET_ADHOC_ERROR_WOULD_BLOCK`. This is evidence of a PSP-style facade, **not** proof of identical gameplay serialization.

## Reliable channel and virtual connections

**CONFIRMED.** The “TCP” API is implemented through the same GameKit match, rather than imported POSIX stream functions. Four 20-byte `TcpProtocolInfo` slots track port, used flag, signed response state and peer string[16]. `TcpConnect:` at `0x100455E00` and `TcpAccept:sender:port:` at `0x1004560C0` send four-byte **type 2** connection records through `sendTCP:playerID:` (`0x100455A18`, mode 0). The callback admits type 2 only for a used slot with matching port, nonnegative response state and an empty or matching peer address; it queues connection records separately.

`TcpSend:senddata:sendlen:` (`0x100456228`) checks matching, slot-used and negative response state, builds **type 1** plus port and payload via `0x100455F7C`, and calls `GKMatch sendData:toPlayers:withDataMode:error:` directly at `0x10045634C`, **mode 0**. It returns -1 on a failed gate, otherwise the error-pointer boolean. The C facade at `0x10035F2E4` maps nonzero to `0x80410719`; zero is status success, not a byte count.

The receive callback routes type 1 only to a used, connected-state slot with matching port and 16-byte sender comparison, then queues in `_recvDataTCP`. `TcpRecv:recvdata:recvlen:` (`0x100456374`) searches by port and sender, copies min(capacity, packet length -4), and removes that complete record (`0x1004565B8`–`0x1004565E4`). No preservation of a truncated remainder occurs in this inspected path. The facade at `0x10035F2AC` stores the returned length and maps values <=0 to `0x80410709`.

**INFERRED.** These names expose a port-oriented compatibility abstraction above message-based GameKit. A future plain-TCP PTP backend needs deliberate buffering and return/status translation; copying the native envelope directly into PPSSPP PDP/PTP would add bytes the direct backend does not supply. The precise type-2 handshake progression and all error/slot lifecycle rules remain Stage 3B work.

## Threads, ownership and scope limits

The matchmaking request explicitly dispatches a block to `_dispatch_main_q` (`0x100452F40`), while receive queues and peer/socket data have separate NSLocks. Framework callback thread affinity is **UNKNOWN** from this executable alone. The synchronous wrapper functions do not themselves select a thread. The Lobi initialization UI attachment has no main-queue handoff in its recovered local chain; historical background-thread execution is [tester/crash-report evidence](LOBI.md), not inferred from a selector name.

The game-message bytes supplied to `0x10035F1A8` and `0x10035F2E4` remain opaque here. Their serializers, dispatch consumers, concrete ports, game product identity, role-specific payloads and correspondence to PSP MHFU are **UNKNOWN**. No current network service failure is diagnosed by these static paths.
