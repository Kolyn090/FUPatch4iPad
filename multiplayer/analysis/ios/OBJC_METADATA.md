# Stage 3A Objective-C metadata

**CONFIRMED.** A standard-library Mach-O parser independently walked `__objc_classlist`, class/metaclass `class_ro_t`, 24-byte method entries, ivars, protocols and `__objc_selrefs`; results were cross-checked against `otool -ov`. The inventory contains **99 defined classes**, **1,293 selector-reference slots** and **16,093 LC_FUNCTION_STARTS entries**. These counts describe stored metadata, not unique selectors or successfully recovered functions. Full inventories remain local.

## Relevant classes

| Class | Class object VA | Role established by inspected metadata/code |
|---|---|---|
| `GameCenterSupport` | `0x10069D1D0` | NSObject subclass; 99 instance methods, one class method; `GKMatchDelegate`; instance size 336 |
| `ReceiveData` | `0x10069D180` | Queue record: `_sender` NSString at +8; `_packet` NSData at +16 |
| `LobiViewController` | `0x10069D090` | UIViewController subclass; 32 instance methods, `+getInstance`; instance size 384 |
| `HexNakamap` | `0x10069D0B8` | Bundled social SDK wrapper / superclass metadata; no gameplay-transport evidence |
| `Nakamap` | `0x10069E530` | Account setup, invitations, friends and social groups |
| `NKNakamapViewController` | `0x10069E6C0` | Embedded social view and `openChatWithGroupID:chatName:` / `openChatWithGroupUID:chatName:` |
| `ISNetworkOperation` | `0x10069E5D0` | Request/response NSData and NSURLConnection delegate lifecycle |
| `Reachability` | `0x10069CDC0` | Local Wi-Fi reachability/status notifications |

## GameKit implementations and type encodings

These are recovered method names and encoding strings, not invented C prototypes. For Objective-C instance calls x0 is self, x1 is `_cmd`; explicit integer/object arguments begin at x2. Encoded stack-style byte positions do not change the ARM64 register ABI. `i` is int, `S` unsigned short, `B` bool, `q` signed 64-bit, `@` object, `*` char pointer, `^v` void pointer.

| Selector | IMP VA | Metadata encoding |
|---|---|---|
| `-authenticatePlayer` | `0x1004528a4` | `v16@0:8` |
| `-isAuthenticatePlayer` | `0x100452a9c` | `B16@0:8` |
| `-initMatchMaking` | `0x100452ac8` | `v16@0:8` |
| `-localPlayerDidChange:` | `0x100452c5c` | `v24@0:8@16` |
| `-matchMaking:` | `0x100452d1c` | `i20@0:8i16` |
| `-matchAdditional` | `0x1004532c4` | `v16@0:8` |
| `-disconnect` | `0x1004536e4` | `v16@0:8` |
| `-isLeader` | `0x100453758` | `i16@0:8` |
| `-match:player:didChangeState:` | `0x100453824` | `v40@0:8@16@24q32` |
| `-match:shouldReinvitePlayer:` | `0x100453a40` | `B32@0:8@16@24` |
| `-match:didFailWithError:` | `0x100453a48` | `v32@0:8@16@24` |
| `-match:didReceiveData:fromPlayer:` | `0x100453a4c` | `v40@0:8@16@24@32` |
| `-receiveUDP:maxLength:sender:recvPort:` | `0x100453f34` | `i44@0:8^v16i24*28^S36` |
| `-receiveCon:` | `0x1004540d4` | `i24@0:8^{TcpProtocolInfo=SBc[16c]}16` |
| `-update` | `0x100454684` | `i16@0:8` |
| `-UdpOpen` | `0x100455860` | `i16@0:8` |
| `-UdpClose:` | `0x1004558ac` | `v20@0:8i16` |
| `-sendUDP:playerID:` | `0x1004558dc` | `i32@0:8@16@24` |
| `-sendUDPALL:` | `0x100455994` | `i24@0:8@16` |
| `-sendTCP:playerID:` | `0x100455a18` | `i32@0:8@16@24` |
| `-getMatchPlayers:` | `0x100455ad0` | `v24@0:8^{gcMatchingInfo=[4{gcPersonInfo=[16c]}]I}16` |
| `-matchEnd` | `0x100455cc4` | `v16@0:8` |
| `-matchCancel` | `0x100455d38` | `v16@0:8` |
| `-TcpOpen:port:` | `0x100455dac` | `i28@0:8r*16S24` |
| `-TcpConnect:` | `0x100455e00` | `i20@0:8i16` |
| `-TcpClose:` | `0x100456018` | `v20@0:8i16` |
| `-TcpListen:` | `0x100456070` | `i20@0:8S16` |
| `-TcpAccept:sender:port:` | `0x1004560c0` | `i36@0:8i16*20^S28` |
| `-TcpSend:senddata:sendlen:` | `0x100456228` | `i32@0:8i16r^v20i28` |
| `-TcpRecv:recvdata:recvlen:` | `0x100456374` | `i32@0:8i16^v20i28` |
| `+sharedManager` | `0x100452514` | `@16@0:8` |

`GKMatchDelegate` protocol object at `0x1007341F0` declares seven optional methods, including both older NSString-player and newer GKPlayer callback forms. Optional protocol entries have IMP zero: they are declarations, not implementations. This class implements the older `match:didReceiveData:fromPlayer:` and `match:player:didChangeState:` forms. `match:didFailWithError:` is a single `ret` at `0x100453A48`; `match:shouldReinvitePlayer:` returns false at `0x100453A40`. Do not infer useful error logging from protocol conformance.

`GKLocalPlayer`, `GKMatchRequest` and `GKMatchmaker` have imported class symbols. `GKMatch` and `GKPlayer` are additionally named by type/protocol metadata. No `GKSession` implementation or reference was found. See [GAMEKIT.md](GAMEKIT.md) for actual call sites and [FUNCTIONS.md](FUNCTIONS.md) for callers and semantics.

## GameCenterSupport ivars

Offsets below are **bytes from self**, as read through the metadata ivar-offset pointers. The original spelling `_isResponseSened` is preserved.

| Offsets | Fields and types |
|---|---|
| +8 | `_PlayerInfo`: `gcMatchingInfo`, four `gcPersonInfo` entries with player-name char[16], then unsigned current-person count |
| +80, +88, +96 | `_recvLockTCP`, `_recvLockUDP`, `_recvLockCon`: NSLock |
| +104, +112 | `_pInfoLock`, `_pTcpInfoLock`: NSLock |
| +120 | `_socketTable`: four `TcpProtocolInfo` records; ushort port, bool used, signed-char response state, char address[16]; observed stride 20 |
| +200 | `_handleUDP`: int; reference count/open gate in inspected UdpOpen/Close code |
| +204–213 | Authentication, online, matchmaking, auto-cancel, matched, disconnected, matching, freeze, additional-match, forced-disconnect flags |
| +216, +220, +224, +228 | Unsigned `_playerGroup`; int `_matchProc`, `_firstMatchMakingFlg`; unsigned `_oldCurrentPersons` |
| +232, +236 | int `_errorStatus`, `_updateReturn` |
| +240, +248, +256, +264 | uint64 disconnect, previous-microsecond, Wi-Fi-off and additional-player times |
| +272, +280, +288 | NSMutableArray `_recvDataTCP`, `_recvDataUDP`, `_recvDataCon` |
| +296, +304, +312, +320, +328 | NSString `_playerID`; GKLocalPlayer `_localPlayer`; GKMatch `_myMatch`; GKMatchRequest `_matchRequest`; Reachability `_wifiReachability` |

The char[16] peer representation is a native player string, **not evidence of a six-byte PSP MAC**. Instance-relative offsets must not be used as absolute memory addresses.

## Lobi metadata boundary

`LobiViewController` stores NKBadgeButton +320, parent UIViewController +328, NKNakamapViewController +336, status int +344, message-count int +348, account NSString +352, join/open bools +360/+361, external-group-ID/name NSStrings +368/+376. Significant selectors and IMPs appear in [LOBI.md](LOBI.md). Group IDs here belong to social/chat operations; their equivalence to GameKit playerGroup or PRO group[8] is unproven.

No metadata type string establishes native/PSP gameplay packet equivalence, callback thread identity or a supported replacement ABI.
