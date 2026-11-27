# Stage 3A focused native function catalog

All addresses are **unslid virtual addresses**, with identity and file mappings in [BINARY_IDENTITY.md](BINARY_IDENTITY.md). Metadata-backed names below are original runtime names; “unnamed” and “facade” are descriptive labels only. Every size is a hex **adjacent LC_FUNCTION_STARTS extent**, including possible padding; it is not a claim about recovered source size.

## Game boundary catalog

Contracts below are **CONFIRMED instruction/metadata observations** unless explicitly marked inferred or pending. Argument types of unnamed C functions remain **INFERRED**; ObjC types are independently listed in [OBJC_METADATA.md](OBJC_METADATA.md). Callers include selected direct BLs and resolved selector loads; they are not exhaustive dynamic call graphs. A zero direct-BL caller count cannot exclude a tail branch, function pointer or framework callback.

| Entry VA / extent | Name or descriptive boundary | Selected callers / references | Observed arguments, result, callees and state |
|---|---|---|---|
| `0x10035f154` / `0x54` | C facade | Game callers; BL 0x100217BFC | Calls 0x100456E44 with output/capacity/sender/port; result 0 becomes 0x80410709, otherwise writes length and returns status 0 |
| `0x10035f1a8` / `0x70` | C facade | Game callers | Destination 16-byte compare against 0x1005C7950, then 0x100456D44; return nonzero maps to -1 |
| `0x10035f2ac` / `0x38` | C facade | Game callers | Calls 0x100457078 with handle/output/capacity, writes returned length; <=0 becomes 0x80410709 |
| `0x10035f2e4` / `0x28` | C facade | Game callers | Calls 0x10045701C with handle/input/length; nonzero becomes 0x80410719, otherwise status 0 |
| `0x100452514` / `0x74` | +sharedManager | Class dispatch throughout wrappers | Singleton access for GameCenterSupport |
| `0x1004528a4` / `0x98` | -authenticatePlayer | 0x100456980 via selector load 0x1004569A8 | GKLocalPlayer localPlayer, authenticateHandler / setAuthenticateHandler:; block at 0x10045293C |
| `0x10045293c` / `0xf4` | Authentication block | Block pointer in 0x1004528A4; framework invocation | View-controller presentation or isAuthenticated / localPlayerDidChange: path; source callback types from framework usage, not original C signature |
| `0x100452c5c` / `0xc0` | -localPlayerDidChange: | Authentication callback; ObjC dispatch | Explicit object x2; setLocalPlayer:, playerID UTF8String copied to local roster char[16] |
| `0x100452ac8` / `0x194` | -initMatchMaking | 0x100456A24 bridge via selector load 0x100456A4C | Initializes state, roster count, queues and socket table; no registration packet proved |
| `0x100452d1c` / `0x240` | -matchMaking: | update selector loads 0x100454DFC / 0x100455330 | Int x2 selects attributes 0xFFFF or 0xFFFF0000; request 2..4 players, numeric group; dispatch main block, returns 0 |
| `0x100452f5c` / `0x88` | Match request block | Block pointer in 0x100452D1C | sharedMatchmaker; findMatchForRequest:withCompletionHandler:, completion 0x100452FE4 |
| `0x100452fe4` / `0x258` | Match completion block | Block pointer in 0x100452F5C | Match x1/error x2 after block x0; installs GKMatch/delegate or branches on NSError code; code 2 special-cased |
| `0x1004532c4` / `0x190` | -matchAdditional | update state machine | Adjusts request with roster count/max 4 and dispatches main block; full add-player transitions pending |
| `0x1004536e4` / `0x74` | -disconnect | matchMaking:, completion and lifecycle dispatch | matchingFlg gate; myMatch disconnect, setDisconnectedFlg:1; void metadata result |
| `0x100453758` / `0xcc` | -isLeader | Native ObjC/C bridge callers | Locked char[16] roster comparison via strncmp; returns selected minimum-name index; gameplay authority meaning inferred |
| `0x100453824` / `0x21c` | -match:player:didChangeState: | GKMatchDelegate callback | Match x2, player string x3, state x4 per metadata; peer-table/connection-state updates; full event semantics pending |
| `0x100453a40` / `0x8` | -match:shouldReinvitePlayer: | GKMatchDelegate callback | mov w0,#0; ret (false) |
| `0x100453a48` / `0x4` | -match:didFailWithError: | GKMatchDelegate callback | ret only; does not report NSError |
| `0x100453a4c` / `0x4e8` | -match:didReceiveData:fromPlayer: | GKMatchDelegate callback | Match x2, NSData x3, sender x4; length >=4; type 0/1/2 dispatch to bounded locked queues; other values dropped |
| `0x100453f34` / `0x1a0` | -receiveUDP:maxLength:sender:recvPort: | 0x100456E44, selector load 0x100456E84 | Buffer x2, int capacity x3, sender char* x4, ushort* x5; dequeues/copies stripped payload, outputs sender/port, returns copied length or 0 |
| `0x1004540d4` / `0x234` | -receiveCon: | TcpConnect: / TcpAccept: | TcpProtocolInfo* x2; searches connection queue; port/peer slot handshake helper, complete contract pending |
| `0x100454438` / `0x54` | -initTimeOut | Match request / cancel / completion paths | gettimeofday-based microsecond value stored via setOldMicroSecondTime: |
| `0x100454684` / `0x11dc` | -update | 0x100456B5C via selector load 0x100456B84 | Int result; state machine, flags, timeout/reachability and matchmaking calls; all switch branches not reconstructed |
| `0x100455860` / `0x4c` | -UdpOpen | C bridge / ObjC dispatch | Increments int handle/open count; first open flushes UDP queue; returns count; no OS socket |
| `0x1004558ac` / `0x30` | -UdpClose: | C bridge / ObjC dispatch | Decrements count, clamps <=0 to zero and flushes; explicit handle argument not used in inspected body |
| `0x1004558dc` / `0xb8` | -sendUDP:playerID: | 0x100456D44, selector load 0x100456DE0 | NSData x2 / peer object x3; GKMatch mode 1; -1 inactive, otherwise NSError-pointer boolean |
| `0x100455994` / `0x84` | -sendUDPALL: | 0x100456D44, selector load 0x100456E04 | NSData x2; sendDataToAllPlayers mode 1; same result convention |
| `0x100455a18` / `0xb8` | -sendTCP:playerID: | TcpConnect: / TcpAccept: selector loads 0x100455F3C / 0x1004561D0 | NSData x2 / peer x3; GKMatch mode 0; used by type-2 control, same error-pointer return |
| `0x100455ad0` / `0x6c` | -getMatchPlayers: | 0x1004570DC via selector load 0x10045710C | gcMatchingInfo* x2; copies 0x44 bytes under pInfoLock; void result |
| `0x100455cc4` / `0x64` | -matchEnd | 0x100456B90 bridge | Sets matchOnline=1, matchProc=0x1B or 0x1D based on matchMakingFlg; no direct disconnect in this method |
| `0x100455d38` / `0x74` | -matchCancel | update and 0x100456BC4 bridge | initTimeOut; if matchMakingFlg, GKMatchmaker cancel; does not itself clear all session flags |
| `0x100455dac` / `0x54` | -TcpOpen:port: | 0x100456EA8 via selector load 0x100456EDC | C-string peer x2, ushort port x3; virtual slot allocation, not socket(); exact exhaustion/index rules pending |
| `0x100455e00` / `0x17c` | -TcpConnect: | 0x100456F38 via selector load 0x100456F68 | Int slot x2; checks matching/use/address/response, polls receiveCon:, sends type 2 with port in mode 0; returns negative gate errors, 0 pending or 1 connected |
| `0x100455f7c` / `0x9c` | Unnamed packet builder | Direct BLs 0x100456DA8 and 0x1004562F0 | Inferred x0 bytes, w1 length, w2 port, w3 type; NSMutableData length+4; returns owned object subsequently released by sender |
| `0x100456018` / `0x58` | -TcpClose: | C bridge / ObjC dispatch | Int slot x2; clears virtual slot state; no POSIX close import |
| `0x100456070` / `0x50` | -TcpListen: | 0x100456F7C via selector load 0x100456FAC | ushort port x2; virtual listener slot; full reuse/backlog rules unknown |
| `0x1004560c0` / `0x168` | -TcpAccept:sender:port: | 0x100456FC0 via selector load 0x100456FFC | Listener int x2, char* sender x3, ushort* port x4; receiveCon: and type-2 response; full handle semantics pending |
| `0x100456228` / `0x14c` | -TcpSend:senddata:sendlen: | 0x10045701C via selector load 0x100457058 | Slot x2, input x3, int length x4; type 1 envelope and direct GKMatch mode 0; -1 gate error or NSError-pointer bool, not bytes sent |
| `0x100456374` / `0x29c` | -TcpRecv:recvdata:recvlen: | 0x100457078 via selector load 0x1004570B4 | Slot x2, output x3, capacity x4; matching port/peer queue record, strip four bytes, copy min length, remove full record; -1 invalid/inactive or copied length/0 |
| `0x100456980` / `0x34` | Unnamed authentication bridge | BL 0x100217E54 in 0x100217CE8 | sharedManager then authenticatePlayer; no explicit argument |
| `0x100456b5c` / `0x34` | Unnamed update bridge | BLs 0x100228B1C / 0x100351E0C | sharedManager then update; propagates ObjC result through tail dispatch |
| `0x100456c88` / `0x44` | Unnamed numeric group bridge | Game callers not fully traced | Explicit x0 becomes setPlayerGroup: x2 on sharedManager; mapping to room/product unknown |
| `0x100456d44` / `0x100` | Unnamed datagram send bridge | BL 0x10035F1FC in 0x10035F1A8 | Inferred payload x0, length x1, destination string x2 or null, port x3; matching gate, type-0 builder and targeted/all send; release temporary packet |
| `0x100456e44` / `0x64` | Unnamed datagram receive bridge | BL 0x10035F17C in 0x10035F154 | Preserves/reorders x0..x3 to ObjC x2..x5: output/capacity/sender/port |
| `0x10045701c` / `0x5c` | Unnamed reliable send bridge | BL 0x10035F2F0 in 0x10035F2E4 | Reorders handle/input/length to TcpSend:senddata:sendlen: |
| `0x100457078` / `0x5c` | Unnamed reliable receive bridge | BL 0x10035F2C0 in 0x10035F2AC | Reorders handle/output/capacity to TcpRecv:recvdata:recvlen: |
| `0x1004570dc` / `0x44` | Unnamed roster bridge | BLs 0x1002299C8 / 0x100229A00; other facade callers | gcMatchingInfo* x0 forwarded to getMatchPlayers: |
| `0x100457198` / `0x7c` | Unnamed reachability query | Outside gameplay data path | SCNetworkReachabilityCreateWithName for www.capcom.co.jp, GetFlags and CFRelease; not an HTTP request or service-health probe |

## Threading, ownership and interpretation

- C facades and wrappers run on their caller's thread; no new executor is selected there. Callee-saved registers are saved/restored in the ordinary inspected prologues; semantic argument/result mapping above follows ARM64 moves and memory operations, not guessed decompiler prototypes. This is analysis, not an ABI suitable for patch injection.
- `matchMaking:` and `matchAdditional` dispatch request blocks to the main queue. The authentication, match, peer-state and receive callback executor is UNKNOWN without platform/runtime evidence. No measurement or whole-app thread-safety claim follows.
- Receive, roster and socket-table operations use the separate NSLock fields documented in [OBJC_METADATA.md](OBJC_METADATA.md). Native send buffers are copied into NSMutableData, then released by the wrapper after synchronous framework invocation. Receive records retain sender/packet via their properties and copy payload before dequeue. Exact future adapter retention/locking must be specified separately.
- Header types 0/1/2, four-byte prefix, native ushort port, four slots, char[16] identity and 64-entry queue eviction are concrete observations. They are not a recovered PSP gameplay message schema. See [NETWORKING.md](NETWORKING.md) for exact instruction snippets and limits.

## Lobi/crash catalog

[LOBI.md](LOBI.md) contains the checked Objective-C methods, call graph and all six supplied sites. Additional unnamed wrapper extents:

| VA | Extent | Selected callers / behavior |
|---|---|---|
| `0x100229870` | `0x364` | Game routine; BL at +0x50 sets account, +0x54 calls initializer; queries Lobi status and GameKit roster; complete game-state role unknown |
| `0x1003DEFE0` | `0xDC` | Only direct BL found at `0x1002298C4`; no args consumed; zeroes globals, singleton/view access, addSubview:, sets one-byte gate; no local dispatch |
| `0x1003DF100` | `0x34` | Status callers include `0x10000F100`, `0x100229994`, several sites in `0x10022AAF0`; singleton/getStatus int |
| `0x1003DF134` | `0x3C` | BL `0x100383B34`; singleton/messageCount followed by `sxth w0,w0` |
| `0x1003DF170` | `0x8C` | BL `0x1002298C0`; character-buffer conversion and setPAccountName:; no new thread |

## Analysis coverage and limitations

The existing Ghidra 12.1.4 installation lacked a Mac decompiler. Ghidra **12.2/JDK 25** supplied it. Broad automatic analysis was stopped after warnings in unrelated functions; no complete whole-program analysis is claimed. Focused headless scripts imported the Mach-O, disassembled selected functions, queried references and generated local decompiler output. A scoped pass used LC_FUNCTION_STARTS boundaries, removed accidental interior function splits in the local project, and marked the imported stack-check failure stub non-returning to prevent false fall-through into the next function. These are analysis annotations, not executable changes.

The initial no-analysis decompilation could invent extra arguments, merge adjacent functions through an unrecognized non-returning call, lose tail-call return types, or omit indirect-switch cases. The authoritative evidence here is metadata, byte-level ARM64 branch decoding, selector-reference pointers and inspected instructions. Returned-register semantics override a decompiler's `void` or `ulong` guesses. Full state-machine switches, complete callback schedules, indirect callers and gameplay serialization remain intentionally unresolved. No full proprietary listing or pseudocode is included in tracked research.
