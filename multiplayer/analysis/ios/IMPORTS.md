# Stage 3A imports and linked libraries

Input identity and local evidence storage: [BINARY_IDENTITY.md](BINARY_IDENTITY.md). Findings below are **CONFIRMED static declarations**; linking alone does not establish runtime use, service health or packet format.

## Direct dependencies

`otool -L` lists these 23 dependencies:

| Dependency group | Libraries / frameworks |
|---|---|
| Multiplayer | **GameKit** |
| Network status and higher-level requests | **SystemConfiguration**, **Foundation**, CoreFoundation, Security |
| UI and sharing | UIKit, CoreGraphics, QuartzCore, CoreText, MessageUI, AssetsLibrary |
| Media and input | GameController (weak), CoreMedia, AVFoundation, AudioToolbox, OpenAL, OpenGLES, Accelerate |
| Other | AdSupport (weak), CoreData, libobjc.A.dylib, libc++.1.dylib, libSystem.B.dylib |

**No direct load command** names CFNetwork or MultipeerConnectivity. That excludes neither Foundation's internal networking nor transitive framework dependencies. No imported class or selector reference for `MCSession`, `MCNearbyServiceAdvertiser`, `MCNearbyServiceBrowser`, `NSNetService` or `NSNetServiceBrowser` was found in the inspected metadata/string inventory. No `DNSService*` import was found. Bonjour usage hidden inside GameKit remains UNKNOWN.

## Imported symbol survey

`nm -nm` reports **516 undefined symbol entries**. Relevant declarations:

| Import | Meaning established by references |
|---|---|
| `_OBJC_CLASS_$_GKLocalPlayer` | Authentication / player identity calls in `GameCenterSupport` |
| `_OBJC_CLASS_$_GKMatchRequest` | Native matchmaking request construction |
| `_OBJC_CLASS_$_GKMatchmaker` | Match acquisition and cancellation |
| `_objc_msgSend`, `_objc_msgSendSuper2` | Dynamic Objective-C dispatch; concrete selectors must be resolved per call site |
| `_OBJC_CLASS_$_NSURLConnection`, its metaclass | Foundation request/delegate paths, including `ISNetworkOperation` and advertising components |
| `_SCNetworkReachabilityCreateWithAddress`, `CreateWithName`, `GetFlags`, `ScheduleWithRunLoop`, `SetCallback`, `UnscheduleFromRunLoop` | Reachability notification classes; these do not carry game packets |

`GKMatch` and `GKPlayer` occur in type metadata/delegate declarations without corresponding imported class symbols; objects can arrive from framework callbacks. `GKSession` was not found in imported symbols, selectors or extracted strings. The recovered gameplay transport uses `GKMatch`; it is not evidence of the older `GKSession` model.

## Explicit socket check

None of the following exact POSIX function imports occurs: `socket`, `bind`, `connect`, `listen`, `accept`, `send`, `sendto`, `sendmsg`, `recv`, `recvfrom`, `recvmsg`, `setsockopt`, `getsockopt`, `select`, `poll`, `getaddrinfo`, `shutdown`, `close`. No `CFReadStream*`, `CFWriteStream*` or `CFSocket*` import was found.

The absence is scoped to this executable's static imports. Dynamic lookup and framework-internal sockets were not ruled out. In particular, the native `UdpOpen` / `TcpOpen:` names do **not** imply OS UDP/TCP sockets: the inspected paths use GameKit messages and in-process queues. See [NETWORKING.md](NETWORKING.md).

## Traffic classification

| Component | Evidence | Classification |
|---|---|---|
| `GameCenterSupport` | `GKMatchDelegate`; send and receive paths at `0x1004558DC`, `0x100455A18`, `0x100453A4C` | Game session coordination and game data |
| `LobiViewController`, `Nakamap`, `NKNakamapViewController` | Group/account/chat selectors and view presentation | Social/chat/account/UI integration; no recovered game-data forwarding edge |
| `ISNetworkOperation` | `NSURLConnection` response/data/error methods | Higher-level request layer associated with bundled SDK functionality; full endpoint routing not recovered |
| `CBAPIConnection`, `CBTaggedURLConnection`, `CBReachability` | Chartboost class names and Foundation request/reachability metadata | Advertising/service traffic; excluded from gameplay trace |
| `Reachability` | `reachabilityForLocalWiFi:` and status notification | Network availability input, separate from successful matchmaking |

No endpoint was contacted. Static API presence does not prove that authentication, matchmaking, chat or HTTP services currently work.
