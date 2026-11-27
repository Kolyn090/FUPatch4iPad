# Stage 3C actual PSP game networking

This report concerns the **game ELF**, not PPSSPP's generic HLE architecture. Identity, import NIDs and precise stub VAs are in [BINARY_IDENTITY.md](BINARY_IDENTITY.md) and [IMPORTS.md](IMPORTS.md). Recovered behavior is CONFIRMED static; native/MHNet substitutions are INFERRED. No API execution or network result is VERIFIED.

## Reached resident services

| PSP service / calling game function | Observed arguments and return use | Native equivalent / proposed MHNet responsibility |
|---|---|---|
| `sceNetInit`, `sceNetAdhocInit`, `sceNetAdhocctlInit`, AddHandler; 0x088AC5E0 | Net allocator 0x20000, priority arguments 0x20; ctl stack 0x2000, priority 0x30, product structure 0x09A1DC30; callback 0x088AC0E8/user 0. Negative results populate error/completion state | Native reset/auth/start/status services replace different platform lifecycle; context/login/group/callback infrastructure |
| Local address; 0x088AA370 / 0x088AA67C / 0x088AAED0 / 0x088ACB1C | NetGetLocalEtherAddr writes MAC[6] for socket creation/identity. WlanGetEtherAddr additionally has separate callers | Native 16-byte local-identity aliases and roster; registry must map six-byte identity |
| PDP create; 0x088AAED0 | Local MAC, ushort config port at +0x12, buffer 0x2000, flag 0; returned SDK handle/error mapped by 0x088AA14C | Native 0x100217B60→0x10035F138; `mhnet_pdp_open` plus per-port ownership |
| PDP receive; 0x088AAF28 | id, temporary MAC[6], caller port/buffer, int length pointer, timeout 0, flag 1; WOULD_BLOCK→0 bytes, successful result→actual length and copied MAC | Native 0x100217BC4→0x10035F154; `mhnet_pdp_recv`, status/identity translation |
| PDP send; 0x088AAFA4 | id, six-byte copied destination, port, payload, signed-16-extended length, timeout 0, flag 0; success→requested length, errors normalized | Native 0x100217C4C→0x10035F1A8; `mhnet_pdp_send`, broadcast and application translator |
| PDP delete; 0x088AB028 | Valid handle invokes delete with secondary 0, then caller handle=-1 | Native 0x100217CB0→0x10035F13C; close/queue ownership |
| PTP open; 0x088AA370 | local MAC, local port config+0x12, remote MAC, remote port +0x10, buffer 0x2000, retry interval 250000, retry count 100, flag 0 | Native 0x100217460→0x10035F218; `mhnet_ptp_open` |
| PTP connect; 0x088AA520 | id, timeout 0, nonblocking flag 1; WOULD_BLOCK→-1, successful status→0; other errors normalized | Native 0x1002175D0→0x10035F224; pending/connect state |
| PTP listen; 0x088AA67C | local MAC/port, buffer 0x2000, interval 250000, count 100, backlog 3, flag 0 | Native 0x1002176E8→0x10035F250; backend listener with translated game handle |
| PTP accept; 0x088AA83C | listener, peer-MAC output, port output, timeout 0, flag 1; WOULD_BLOCK→-1, success→new SDK handle | Native 0x100217848→0x10035F258; native reuses listener slot, PSP does not |
| PTP receive; 0x088AAC80 | id, buffer, int length pointer initialized from signed-16 capacity, timeout 0/flag 1; WOULD_BLOCK→0, success→updated byte count | Native 0x1002179A4→0x10035F2AC; `mhnet_ptp_recv` with stream buffering |
| PTP send; 0x088AAD58 | id, payload, int length pointer, timeout 0/flag 0; SDK success with a short count becomes **-12** at this game wrapper | Native 0x100217A44→0x10035F2E4; buffer partial backend writes before reporting native full success |
| PTP close/status; 0x088AAE10 / 0x088AA9B4 | Close invalidates game handle; GetPtpStat feeds state/buffer checks and game peer progression | Native 0x100217AD4 / synthetic 0x100217988; close and explicit backpressure/status policy |
| ctl Scan / GetScanInfo / GetPeerList; 0x088AE020 / 0x088B0724 / 0x088B0604 | Scan starts asynchronously; scan linked list matched against eight-byte candidate names; peer query first sizes then fetches a bounded linked list and copies six-byte MAC entries | Native numeric-group matchmaking/roster differs; `mhnet_scan`, peers and group membership bridge |
| ctl Disconnect/DelHandler/Term, AdhocTerm, NetTerm; 0x088AC870 | Ordered teardown according to completed initialization level; disconnect callback flags are polled before later cleanup | Native delayed end/cancel/reset state machine requires translation |

Direct NID call sites distinguish these from mere import declarations. PSP input a0–a3,t0–t3 and stack/return handling were checked in targeted integer code; generic decompiler prototypes can omit an argument unless annotated from the actual PSP API. [GAME_FUNCTIONS.md](GAME_FUNCTIONS.md) records address-level callers and source limits.

## Actual subset and exclusions

Both PDP and PTP are **actually called by resident game networking code**. The per-peer driver at **0x088A748C** opens/connects and listens/accepts, while gameplay data uses 0x088AAC80 / 0x088AAD58. PTP status is actively queried. PTP Flush is imported without a found resident direct call.

No AdhocMatching library or GameMode import/call was recovered. All five Discover imports lack resident direct callers. These services remain outside the **minimum supported by this evidence**. Missing overlays, indirect calls and other game modes prevent a universal non-use claim. The separate NetInet/Apctl branches are an infrastructure-mode path and do not establish the selected Adhoc peer protocol.

```mermaid
flowchart TD
    I["Game init/tasks"] --> C["Resident net and ctl lifecycle"]
    C --> N["sceNet / sceNetAdhoc / sceNetAdhocctl"]
    N --> CB["0x088AC0E8 control event callback"]
    CB --> C
    G["Gameplay constructors / parsers"] --> W["0x088AA... game socket wrappers"]
    L["Lobby sequence and record layer"] --> W
    W --> D["PDP raw datagrams"]
    W --> T["PTP reliable streams and status"]
    C --> U["Networking utility NID state machine"]
    X["Unobserved overlays / indirect callers"] -.-> G
```

The dashed edge marks incomplete coverage. PSP imported stubs are resolved at platform load time; their on-disk return/syscall placeholders are not the implementation of PDP/PTP.

## Error and buffer contracts

The common normalizer **0x088AA14C** maps platform status bits into game-local negative codes. Examples: **0x80410709→-1**, **0x80410719→-14**, **0x80410715→-11**, **0x8041070C→-6**, **0x80400706→-12**. Receive wrappers special-case WOULD_BLOCK to 0 bytes; connect/accept use -1 pending. These correspond in purpose to native game wrappers but are not numerically interchangeable with every native facade status.

PSP game lengths at these wrappers are often sign-extended **16-bit**, whereas the syscall length cells are **32-bit**; native counterparts use low-32-bit lengths more directly. Peers are MAC[6] inside a broader 16-byte generic address container. Sends/receives use caller-owned buffers, synchronous SDK calls and stack-local output cells. Full lifetime, callback thread scheduling and hardware behavior remain untested.

The [pinned direct PPSSPP backend](../protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification) specifies raw UDP PDP and plain TCP PTP. Title code adds the framing described in [SERIALIZATION.md](SERIALIZATION.md). PPSSPP's buffer/partial-count behavior is source-confirmed; exact PSP firmware execution was not measured. Do not infer game-message compatibility from the shared syscall shape alone.
