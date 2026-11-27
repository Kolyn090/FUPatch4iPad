# Stage 3C PSP game imports

CONFIRMED from the game's `.lib.stub` descriptors, NID arrays and eight-byte import stubs: **34 libraries, 272 function imports**. The parser independently decoded name/version/attributes/word count/function count/NID table/stub table. Function names below are resolved against already imported, pinned PPSSPP HLE registrations, not guessed from the stub bytes. Raw inventories remain ignored locally. [Binary identity and mapping](BINARY_IDENTITY.md).

Direct call sites were independently decoded from resident `.text` MIPS **JAL/J** instructions. Delay-slot instructions remain part of argument/return analysis. Counts do not establish runtime execution, and do not cover indirect calls or missing overlays. Caller arguments/results and native/MHNet correspondence are in [GAME_NETWORKING.md](GAME_NETWORKING.md) and [GAME_FUNCTIONS.md](GAME_FUNCTIONS.md).

## Adhoc, identity and control imports

| Library | NID | PSP stub VA | Resolved function | Resident direct sites | Authoritative local registration |
|---|---|---|---|---|---|
| sceNetAdhoc | `157E6225` | `0x890e508` | sceNetAdhocPtpClose | `0x88aaeac` | [sceNetAdhoc.cpp:5072](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5072) |
| sceNetAdhoc | `4DA4C788` | `0x890e510` | sceNetAdhocPtpSend | `0x88aadd0` | [sceNetAdhoc.cpp:5073](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5073) |
| sceNetAdhoc | `6F92741B` | `0x890e518` | sceNetAdhocPdpCreate | `0x88aaf08` | [sceNetAdhoc.cpp:5067](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5067) |
| sceNetAdhoc | `7F27BB5E` | `0x890e520` | sceNetAdhocPdpDelete | `0x88ab044` | [sceNetAdhoc.cpp:5070](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5070) |
| sceNetAdhoc | `877F6D66` | `0x890e528` | sceNetAdhocPtpOpen | `0x88aa4f8` | [sceNetAdhoc.cpp:5074](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5074) |
| sceNetAdhoc | `8BEA2B3E` | `0x890e530` | sceNetAdhocPtpRecv | `0x88aad0c` | [sceNetAdhoc.cpp:5075](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5075) |
| sceNetAdhoc | `9AC2EEAC` | `0x890e538` | sceNetAdhocPtpFlush | **none found** | [sceNetAdhoc.cpp:5079](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5079) |
| sceNetAdhoc | `9DF81198` | `0x890e540` | sceNetAdhocPtpAccept | `0x88aa974` | [sceNetAdhoc.cpp:5076](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5076) |
| sceNetAdhoc | `A62C6F57` | `0x890e548` | sceNetAdhocTerm | `0x88acaac` | [sceNetAdhoc.cpp:5065](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5065) |
| sceNetAdhoc | `ABED3790` | `0x890e550` | sceNetAdhocPdpSend | `0x88aaff4` | [sceNetAdhoc.cpp:5068](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5068) |
| sceNetAdhoc | `B9685118` | `0x890e558` | sceNetAdhocGetPtpStat | `0x88aabac` | [sceNetAdhoc.cpp:5080](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5080) |
| sceNetAdhoc | `DFE53E03` | `0x890e560` | sceNetAdhocPdpRecv | `0x88aaf4c` | [sceNetAdhoc.cpp:5069](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5069) |
| sceNetAdhoc | `E08BDAC1` | `0x890e568` | sceNetAdhocPtpListen | `0x88aa818` | [sceNetAdhoc.cpp:5077](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5077) |
| sceNetAdhoc | `E1D621D7` | `0x890e570` | sceNetAdhocInit | `0x88ac718` | [sceNetAdhoc.cpp:5064](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5064) |
| sceNetAdhoc | `FC6FC07B` | `0x890e578` | sceNetAdhocPtpConnect | `0x88aa630` | [sceNetAdhoc.cpp:5078](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5078) |
| sceNet | `0BF0A3AE` | `0x890e580` | sceNetGetLocalEtherAddr | `0x88aa4bc`, `0x88aa7e0`, `0x88aaee0`, `0x88acb98` | [sceNet.cpp:2041](../../references/ppsspp/Core/HLE/sceNet.cpp#L2041) |
| sceNet | `281928A9` | `0x890e588` | sceNetTerm | `0x88acaf0` | [sceNet.cpp:2038](../../references/ppsspp/Core/HLE/sceNet.cpp#L2038) |
| sceNet | `39AF39A6` | `0x890e590` | sceNetInit | `0x88ac66c` | [sceNet.cpp:2037](../../references/ppsspp/Core/HLE/sceNet.cpp#L2037) |
| sceNet | `50647530` | `0x890e598` | sceNetFreeThreadinfo | **none found** | [sceNet.cpp:2042](../../references/ppsspp/Core/HLE/sceNet.cpp#L2042) |
| sceWlanDrv | `0C622081` | `0x890e5a0` | sceWlanGetEtherAddr | `0x8853cc4`, `0x8858500`, `0x88b0564` | [sceNet.cpp:2088](../../references/ppsspp/Core/HLE/sceNet.cpp#L2088) |
| sceWlanDrv | `D7763699` | `0x890e5a8` | sceWlanGetSwitchState | `0x88993e8`, `0x88abe68`, `0x88abe84`, `0x88abec8` | [sceNet.cpp:2087](../../references/ppsspp/Core/HLE/sceNet.cpp#L2087) |
| sceNetAdhocctl | `08FFF7A0` | `0x890e5b0` | sceNetAdhocctlScan | `0x88ae040` | [sceNetAdhoc.cpp:5368](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5368) |
| sceNetAdhocctl | `20B317A0` | `0x890e5b8` | sceNetAdhocctlAddHandler | `0x88ac808` | [sceNetAdhoc.cpp:5364](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5364) |
| sceNetAdhocctl | `34401D65` | `0x890e5c0` | sceNetAdhocctlDisconnect | `0x88ac950` | [sceNetAdhoc.cpp:5366](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5366) |
| sceNetAdhocctl | `6402490B` | `0x890e5c8` | sceNetAdhocctlDelHandler | `0x88ac9d8` | [sceNetAdhoc.cpp:5365](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5365) |
| sceNetAdhocctl | `81AEE1BE` | `0x890e5d0` | sceNetAdhocctlGetScanInfo | `0x88b07f8` | [sceNetAdhoc.cpp:5372](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5372) |
| sceNetAdhocctl | `9D689E13` | `0x890e5d8` | sceNetAdhocctlTerm | `0x88aca48` | [sceNetAdhoc.cpp:5363](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5363) |
| sceNetAdhocctl | `E162CB14` | `0x890e5e0` | sceNetAdhocctlGetPeerList | `0x88b0628`, `0x88b0674` | [sceNetAdhoc.cpp:5379](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5379) |
| sceNetAdhocctl | `E26F226E` | `0x890e5e8` | sceNetAdhocctlInit | `0x88ac78c` | [sceNetAdhoc.cpp:5362](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5362) |
| sceNetAdhocDiscover | `52DE1B97` | `0x890e6c0` | sceNetAdhocDiscoverUpdate | **none found** | [sceNetAdhoc.cpp:5952](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5952) |
| sceNetAdhocDiscover | `941B3877` | `0x890e6c8` | sceNetAdhocDiscoverInitStart | **none found** | [sceNetAdhoc.cpp:5951](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5951) |
| sceNetAdhocDiscover | `944DDBC6` | `0x890e6d0` | sceNetAdhocDiscoverGetStatus | **none found** | [sceNetAdhoc.cpp:5953](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5953) |
| sceNetAdhocDiscover | `A2246614` | `0x890e6d8` | sceNetAdhocDiscoverTerm | **none found** | [sceNetAdhoc.cpp:5954](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5954) |
| sceNetAdhocDiscover | `A423A21B` | `0x890e6e0` | sceNetAdhocDiscoverRequestSuspend | **none found** | [sceNetAdhoc.cpp:5956](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L5956) |

**Confirmed observed subset:** Net init/term/local address; Adhoc init/term; PDP create/delete/send/receive; PTP open/connect/listen/accept/close/send/receive plus status polling; ctl init/term/add/delete handler/disconnect/scan/get-scan-info/get-peer-list; WLAN address/switch checks.

**Imported but no resident direct call found:** PTP Flush, NetFreeThreadinfo and all five AdhocDiscover functions. No `sceNetAdhocMatching` library or GameMode API import exists in this executable's import table. No direct Matching/GameMode call is recovered. This narrows the observed resident path; it does not prove absent indirect/dynamically loaded overlay behavior across every game mode.

## Other network/platform declarations

`sceNetApctl` has six imports, with direct calls on the alternative infrastructure-mode paths. `sceNetInet` has 16 imports; exact names were not resolved from the existing imported source subset. They remain NID-labeled in local analysis rather than being named by resemblance to POSIX calls. Internet mode is separate from the Adhoc branch used for this comparison; it was not exhaustively reversed.

Several `sceUtility` imports are called in the networking setup region: NID **4DB1E739** at stub **0x0890E490**, **6332AA39** at **0x0890E4A0**, **91E70E35** at **0x0890E4B8**, and **F88155F6** at **0x0890E500**. Their state/argument use is documented in [SESSION.md](SESSION.md); exact names remain unresolved here. Attempts to read the pinned primary registration online did not return usable source. No additional source dependency was imported. Do not assign API names from memory alone.

Remaining imports cover kernel/threading, file I/O, graphics, controls, audio/media, power and utility services. They were inventoried but excluded from the networking audit. A local two-register time-return helper is described by its call-site behavior rather than an unresolved original symbol.

## Export distinction and minimum scope

The system export table described in [BINARY_IDENTITY.md](BINARY_IDENTITY.md) is distinct from imported network functions. No original game source symbol is recovered by naming an SDK stub. The networking wrappers/constructors in [NATIVE_EQUIVALENTS.md](NATIVE_EQUIVALENTS.md) are address-labeled game functions.

The native 25-address proposal is a native entry coverage set; it is not proof that all 25 conceptual MHNet services are needed. Actual PSP caller evidence requires datagrams, reliable connections, group control, identity/peer registry and lifecycle/callback adaptation. No observed resident path justifies mandatory AdhocMatching, GameMode, Discover or relay implementation. Full API behavior still follows the pinned PPSSPP specifications, while title-specific callers can use only a subset of it.
