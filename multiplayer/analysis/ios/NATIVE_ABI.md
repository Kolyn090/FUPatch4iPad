# Stage 3B game-facing networking ABI

Scope: static analysis of the unchanged [common-baseline image](BINARY_IDENTITY.md), SHA-256 `25ff0f7ea91f58b2e1531080d9a9c55e9363f7a66031b1da89abf193826f92b4`. Existing Stage 3A Ghidra project and raw instruction/metadata results were reused. New scripts and decompilation stay ignored under `multiplayer/local/stage3b/`. No hook, backend or runtime test was implemented.

**CONFIRMED** below means instruction-level register/memory behavior. PSP API correspondence and source-like type names are **INFERRED** from that behavior plus the independently inspected PSP signatures. A complete original C declaration cannot be recovered for an argument the implementation ignores. These tables specify the consumed ABI, not a runtime-VERIFIED hook signature.

## Four primary facades

Arguments arrive in ARM64 x0–x6, with scalar values used through their w-registers where noted. Pointers are 64-bit; `int32*` means a pointer to exactly four bytes, not host `long*` or `size_t*`. Port storage is two bytes. Status is interpreted through **w0** by the observed callers; do not infer a signed 64-bit return from a decompiler's `ulong`.

| VA / inferred correspondence | Argument lanes actually consumed | Ignored lanes supplied by observed callers | Output and status |
|---|---|---|---|
| `0x10035F154`, PDP receive | x1 writable peer[16]; x2 writable ushort port; x3 writable payload; x4 int32 capacity/length pointer | x0 handle; w5=0 timeout; w6=1 nonblocking flag | Calls `0x100456E44(payload,*length,peer,port)`. If result is zero: w0=`0x80410709`, length left unchanged. Otherwise writes result to *length and returns 0. A negative result is not separately rejected at this facade |
| `0x10035F1A8`, PDP send | x1 readable peer[16]; low 16 bits of x2 port; x3 payload; low 32 bits of x4 length, sign-extended by downstream builder | x0 handle; w5=0 timeout; w6=0 flag | Exact 16-byte destination comparison selects targeted/broadcast. Native wrapper result 0 becomes status 0; any nonzero becomes -1. Does not return byte count |
| `0x10035F2AC`, PTP receive | low 32 bits x0 slot index, sign-extended downstream; x1 payload output; x2 int32 capacity/length pointer | w3=0 timeout; w4=1 flag | Calls `0x100457078(slot,payload,*length)`, always writes returned int32 to *length; result >0 gives status 0, <=0 gives `0x80410709`, including internal -1 |
| `0x10035F2E4`, PTP send | low 32 bits x0 slot index; x1 readable payload; x2 readable int32 length pointer | w3=0 timeout; w4=0 flag | Dereferences *length, calls `0x10045701C`; return 0 gives status 0, nonzero gives `0x80410719`. Does **not** update *length, including on failure |

The in/out length is **signed int32 in the downstream methods** (`sxtw` / signed comparisons). The valid caller domain uses nonnegative bounded sizes. Negative sizes and invalid pointers are not sanitized by these facades. Port values are passed as native numeric ushorts and are encoded little-endian only in the GameKit envelope; [gameplay fields](SERIALIZATION.md) have their own byte order.

Compact instruction evidence:

```asm
0x10035F16C  ldr w1, [x19]       ; x19 saved incoming x4 length pointer
0x10035F188  str w0, [x19]       ; receive updates length only on nonzero result
0x10035F2C4  str w0, [x19]       ; PTP receive updates length unconditionally
0x10035F2EC  ldr w2, [x2]        ; PTP send reads a four-byte length
0x10035F300  csel w0, wzr, w8, eq ; w8 = 0x80410719
```

## Immediate game callers and polling

| Game wrapper VA | Confirmed call and caller-visible behavior |
|---|---|
| `0x100217BC4` | BL to PDP receive at `0x100217BFC`. Saves capacity w4 in a stack int32; receives peer into a temporary 16-byte object, supplies timeout=0/flag=1. WOULD_BLOCK returns **0 bytes** without overwriting caller peer output; other negative status propagates. On success copies all 16 sender bytes and returns copied payload length. Payload and port outputs are passed directly |
| `0x100217C4C` | BL to PDP send at `0x100217C84`. Copies destination's full 16 bytes to stack; passes timeout=0/flag=0. Nonnegative facade status is replaced by original requested length w4, negative status propagates. A local status success is therefore reported as the entire requested byte count |
| `0x1002179A4` | BL to PTP receive at `0x1002179D8`, timeout=0/flag=1. WOULD_BLOCK becomes 0; other error propagates; success becomes updated length |
| `0x100217A44` | BL to PTP send at `0x100217A7C`, timeout=0/flag=0. On nonnegative status returns original low-32-bit requested length. Native facade does not report partial sends |

These are free-function register conventions at the facade. An upstream object argument must not be inserted into the facade prototype. Both data families are reached: main receive `0x100008634` calls PDP wrapper twice and PTP wrapper; main send `0x100008270` calls broadcast PDP and per-peer PTP. A second, lobby/control datagram family reaches PDP via `0x100218584` / `0x100218814`.

Receive callers poll until no data. `0x100008634` maintains per-peer reliable accumulation buffers and parses complete records after adding new bytes; its native backend nevertheless dequeues whole GameKit records on each short receive. The lobby datagram send queue retries selected records on a **250,000-microsecond code threshold** (`0x100218814`), with counters carried in local queue metadata. This is a static threshold, not a measured timing result. See [SERIALIZATION.md](SERIALIZATION.md).

## Neighboring facades

Only the networking cluster `0x10035F0C8`–`0x10035F30B` is relevant. Earlier neighboring functions are font/rendering code; the next constructor at `0x10035F30C` belongs to input handling and was excluded from further analysis.

| VA | Consumed input / output | Observed native effect | PSP correspondence / usage evidence |
|---|---|---|---|
| `0x10035F0C8`, `0x10035F100` | x0 writable peer[16]; return 0 | Copies roster entry 0 through `0x1004570DC` | Local address/identity helper; the latter is called by listener, PDP-create and authentication wrappers; unlike PSP MAC retrieval, output is 16 bytes |
| `0x10035F138` | Inputs ignored by downstream `UdpOpen`; returns int count | Tail-branches `0x100456CCC` → `UdpOpen`; increments shared UDP-open refcount | PDP create-shaped caller `0x100217B60` supplies local peer, ushort port, buffer size 0x2000, flag 0; these allocation parameters are ignored |
| `0x10035F13C` | Low 32 bits x0 forwarded; return 0 | `0x100456D00` → `UdpClose:` decrements count, argument unused by method | PDP delete-shaped; caller `0x100217CB0` sets its handle to -1 after call |
| `0x10035F218` | x2 peer[16], low 16 bits x3 destination port; returns slot | Moves x2→x0, x3→x1; tail-branches `0x100456EA8` → `TcpOpen:port:` | PTP open-shaped; BL at 0x1002174D4 in game wrapper 0x100217460. Local peer/port x0/x1 and buffer/retry/flag slots are unused |
| `0x10035F224` | Low 32 bits x0 slot | `0x100456F38` → `TcpConnect:`; native 0→WOULD_BLOCK, negative→-1, positive→0 status | PTP connect-shaped; BL at 0x100217610 in polling game wrapper 0x1002175D0 |
| `0x10035F250` | Low 16 bits x1 port; returns slot | Tail-branches `0x100456F7C` → `TcpListen:` | PTP listen-shaped caller `0x1002176E8` supplies local peer, port from config +0x12, buffer 0x2000, retry interval 250000, retry count 100, backlog 3, flag 0; only port survives |
| `0x10035F258` | Low 32 bits x0 slot; x1 peer[16] output; x2 ushort port output | Native accept 0→WOULD_BLOCK; negative→-1; positive→**original listener slot** | PTP accept-shaped caller `0x100217848` supplies timeout=0/flag=1. Unlike PSP accept, native listener slot is reused as connected handle |
| `0x10035F294` | Low 32 bits x0 slot; return 0 | `0x100456EF4` → `TcpClose:` | PTP close-shaped caller `0x100217AD4` invalidates caller's int handle to -1 |

No outgoing PTP flush facade was established here. `0x1004570D4` is a constant-zero helper; do not assign it a syscall solely from adjacency. Open/connect and listen/accept paths all have direct game-wrapper callers. Their reachability during a particular lobby or quest event still needs runtime evidence. Direct BL searches also miss tail branches and function pointers; “not found” is not a whole-program absence claim.

## Independent PSP signature comparison

The imported PPSSPP revision implements these PSP argument sequences. Its additional `MIPSState*` parameter is HLE infrastructure, not a game ABI argument; guest pointer arguments are not native ARM64 pointers. MAC storage on PSP is **6 bytes**, versus the recovered native **16-byte peer record**.

| PSP API | Game argument sequence in inspected implementation | Source |
|---|---|---|
| PdpCreate / Delete | `(mac, port, bufferSize, flag)` / `(id, unknown)` | [sceNetAdhoc.cpp:2126](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L2126), [2765](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L2765) |
| PdpSend | `(id, mac, port, data, len, timeout, flag)` | [2180](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L2180) |
| PdpRecv | `(id, addrOut, portOut, buf, dataLengthInOut, timeout, flag)` | [2431](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L2431) |
| PtpOpen | `(srcmac, sport, dstmac, dport, bufsize, rexmt_int, rexmt_cnt, flag)` | [3910](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L3910) |
| PtpConnect | `(id, timeout, flag)` | [4311](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L4311) |
| PtpListen | `(srcmac, sport, bufsize, rexmt_int, rexmt_cnt, backlog, flag)` | [4375](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L4375) |
| PtpAccept / Close | `(id, peerMacOut, peerPortOut, timeout, flag)` / `(id, unknown)` | [4091](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L4091), [4350](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L4350) |
| PtpSend / Recv | `(id, data, dataSizeInOut, timeout, flag)` | [4450](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L4450), [4528](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L4528) |

These correspondences are supported by argument order and callers, not recovered native symbols named `sceNetAdhoc*`. The native code ignores many controls the PSP implementation validates and acts on. The proposed `mhnet_*` context/handle/event API has different argument order and completion policy and cannot be substituted directly at these VAs.

## Ownership, error namespaces and ABI limits

Input peer/payload pointers are borrowed during synchronous calls. Send copies payload into an owned NSMutableData before the C wrapper releases that packet after framework invocation; an asynchronous replacement must copy/retain input before returning. Receive writes into caller-owned payload/peer/port storage and releases/dequeues its source record. It returns no borrowed payload pointer.

Native short receives copy `min(capacity,payload length)` and discard the queued record remainder. PDP's facade can report an empty payload as WOULD_BLOCK after dequeue; PTP invalid/inactive-slot -1 is also collapsed to WOULD_BLOCK while the negative count is written back. Preserve actual caller-visible behavior or document a deliberate future incompatibility; the conceptual MHNet API's preserve-on-short-buffer policy is not the native ABI.

The pinned [ErrorCodes.h:605–632](../../references/ppsspp/Core/HLE/ErrorCodes.h#L605-L632) independently names `0x80410709` WOULD_BLOCK and `0x80410719` THREAD_ABORTED. The latter is used here as a generic native reliable-send failure mapping; it does not establish that a native thread was aborted. Native low-level negative gate results and game-level lobby errors belong to different namespaces.

The register shuffle, four-byte dereferences, two-byte ports, error bits and direct callers are statically CONFIRMED. Original typedef spellings, ignored-argument signedness, invalid-input safety, indirect callers, callback executors and a deployable replacement ABI remain UNKNOWN or INFERRED. No signature here is promoted to VERIFIED without runtime/caller validation. [CLIENT_INTERFACE.md](CLIENT_INTERFACE.md) separates the proposed MHNet API from these observations.
