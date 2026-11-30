# Stage 3C PSP/native compatibility matrix

**Current checkpoint:** [Stage 4B.4.3 offline lobby schema research](STAGE4B_LOBBY_SCHEMAS.md) is complete for the three observed keys (0x6101, 0x6402, 0x6003); no schema was activated. [Stage 4B.4.2 actual receive-only capture](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) is externally VERIFIED: 16 complete current-member PSP lobby datagrams, 1880 bytes, zero rejections, confirmed TCP/UDP closure. Stage 4B.4.1 receive diagnostics passed the user's manual macOS run (15/15 CTest entries, real TCP and UDP loopback included). [Stage 4B.3](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) control-plane discovery and departure remain VERIFIED. No outbound PDP, real PTP, translation delivery, native integration or gameplay is established. Earlier gates/results below describe their historical checkpoints.

This is a **static** comparison of the [hash-identified PSP ELF](../analysis/psp/BINARY_IDENTITY.md) with the [native common baseline](../analysis/ios/BINARY_IDENTITY.md). It does not establish runtime interoperability. IDENTICAL means the **bounded feature named in the row** matches; ADAPTABLE means a defined semantic adapter appears possible; DIFFERENT means confirmed incompatible representation/behavior; UNKNOWN means insufficient evidence. Confidence is separate: CONFIRMED static evidence, INFERRED interpretation, VERIFIED runtime observation, UNKNOWN absent evidence. No row is runtime VERIFIED.

| Subsystem | Classification | Confidence / evidence | Consequence or remaining gate |
|---|---|---|---|
| Gameplay record framing | IDENTICAL | CONFIRMED: six-byte layout, length byte, flags, BE16 field, optional vector and parser cases in [serialization](../analysis/psp/SERIALIZATION.md#gameplay-framing) | Compare participant mapping and command bodies before forwarding gameplay blindly |
| Complete gameplay payload semantics | UNKNOWN | UNKNOWN: representative outer copies, not full quest/combat/authority schemas | More bounded schema/handler comparisons and eventual synchronized gameplay tests |
| Lobby message framing | DIFFERENT | CONFIRMED: PSP 20/MAC[6], native 30/peer[16]; constructor, send and receive paths agree | Application translator required; shift fields/body and validate lengths, identities, embedded bodies and sequencing |
| Lobby identifiers / constructor tables | IDENTICAL | CONFIRMED: all 38 compared rows across five fields; IDs 0x6402/0x6404/6701 connected to producers | Equal keys do not prove equal handler meaning or complete bodies |
| Sample6701 scalar body | IDENTICAL | CONFIRMED: BE16 plus u8 on both sides | Whole record still incompatible because fixed header differs |
| Peer identity | DIFFERENT | CONFIRMED: PSP MAC[6] versus native peer[16]; both embedded in lobby | Bijection appears feasible, but alias collision/lifetime/ordering policy unresolved |
| Broadcast behavior | ADAPTABLE | INFERRED adapter over CONFIRMED FF6 versus native twelve-X sentinel and inner filtering | Translate transport fan-out and application destination together |
| Logical ports | IDENTICAL | CONFIRMED bounded paths: lobby10000, bulk20001, per-peer reliable20000+participant index | Physical endpoints and participant permutation still need adaptation |
| Group names / numeric rooms / bit30 | UNKNOWN | UNKNOWN mapping: PSP MHP2Q0/MHP2A0+ASCII00..23 versus native numeric group/bit30 | Connect Q/A prefix selection to native room values and higher-level selection; no arbitrary stringify/modulo rule |
| Player ordering / leader authority | UNKNOWN | UNKNOWN PSP ordering/leader compared with native self0/minimum-name rule | Prevent incorrect sender/vector/host indexing; overlays may contain relevant logic |
| PDP semantics | ADAPTABLE | INFERRED over CONFIRMED game wrappers and [source transport](../analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification) | Bind ports, translate handles/identity/status, preserve datagrams, select short-buffer policy |
| PTP semantics | ADAPTABLE | INFERRED over CONFIRMED separate PSP accept handle versus native slot reuse; partial counts/status differ | Listener ownership, stream accumulation, complete native sends, backpressure and cancellation |
| AdhocMatching | UNKNOWN | No library/import/direct call recovered in resident PSP scope; no native matching-option ABI | Exclude from evidence-based minimum; cannot prove universal non-use across missing overlays |
| GameMode | UNKNOWN | No import/direct call recovered in resident scope | No observed mandatory implementation; other modes/indirect coverage incomplete |
| Session lifecycle | ADAPTABLE | INFERRED: PSP Net/Adhoc/ctl/utility tasks versus native auth/32-target loop; [session evidence](../analysis/psp/SESSION.md) | Define readiness, scan/join, disconnect/retry/cancel and event generations explicitly |
| Error handling | ADAPTABLE | INFERRED adapter over CONFIRMED normalization/pending/short-send differences | Preserve caller-visible results and side effects; no real failure trace measured here |
| Callback scheduling | UNKNOWN | Static event forwarding recovered, actual threads/order/timing absent | Authorized runtime tracing required; no fabricated executor equivalence |

## Integration conclusion and minimum scope

**Application-level lobby translation is required.** Removing native's GameKit envelope and replacing its transport/lifecycle alone leaves a demonstrably incompatible lobby record. Shared gameplay framing and matching lobby IDs make further work plausible, but neither full body compatibility nor an adequate complete translator has been established. Evidence does not yet justify either a transport-only solution or a claim that full protocol reconstruction is unavoidable.

The minimum expected MHNet responsibilities are local direct control login/scan/join/leave/peer events, product/group and identity registry, PDP datagrams, PTP open/connect/listen/accept/send/receive/close plus game-required status, native lifecycle/roster/handle/error bridging, and an application codec for lobby headers and any differing embedded fields. The [25 native entry addresses](../analysis/ios/CLIENT_INTERFACE.md#smallest-complete-candidate-surface) are coverage boundaries, not 25 mandatory backend APIs or approved hooks. Matching, GameMode, Discover, relay and chat are not established requirements of the observed resident game path.

```mermaid
flowchart TD
    G["Native game serializers and task callers"] --> C["Required lobby codec / participant mapping"]
    G --> L["Lifecycle, roster, handle and error bridge"]
    C --> T["PDP datagrams / PTP streams"]
    L --> T
    T --> P["PPSSPP direct backend / actual PSP title"]
    U["Unresolved bodies, group mapping, ordering, timing"] -.-> C
    U -.-> L
```

All adapter boxes are proposals, not implementation. Dashed edges are unresolved constraints. Next gates are [listed in the roadmap](ROADMAP.md#stage-3c-outcome-and-remaining-gates); none authorizes live networking or production changes.

## Stage 3D refinements and readiness

The Stage 3C table above is retained as bounded history. New static evidence and PROPOSED contracts refine the implementation decision without promoting any row to runtime VERIFIED.

| Narrowed subsystem | Classification / confidence | Current contract / remaining gate |
|---|---|---|
| Empty lobby bodies | IDENTICAL / CONFIRMED for 14 rows | HEADER_ONLY bodies are exactly empty; header translation and game state still required |
| Identity-only bodies 22/24/27 | DIFFERENT / CONFIRMED widths/decoders | PSP length-prefixed8-byte container versus native 16; convert MAC/alias, lengths and canonical ignored PSP tail2 |
| Roster bodies 20/23/32 | DIFFERENT / CONFIRMED identity/strides; full conversion UNKNOWN | Explicit indices/authority plus opaque descriptor/minidata; not initially supported |
| Other18 lobby rows | UNKNOWN semantic portability | Matched scalar stores or receiver grammar alone does not prove safe unchanged forwarding |
| Lobby sequence prefix | IDENTICAL acceptance rule / CONFIRMED | Both accept strictly newer unsigned nonzero values, not exact strides; PROPOSED preserve original prefix despite resizing |
| Canonical alias contract | ADAPTABLE / PROPOSED from CONFIRMED string+memcmp consumers | Lowercase12hex+zero4 plus membership registry; collision/lifetime/native consumer tests required |
| Explicit24-room selection | ADAPTABLE / PROPOSED; descriptor construction CONFIRMED | Both retain MHP2Q0/A0+00..23; select backend group directly, keep native descriptor/task state coherent |
| Original HR/code-to-PSP bijection | No reversible mapping established; not required by new selector | HR keys 1e9..+3 and numeric codes remain distinct GK groups even when local descriptors alias modulo24; bit30 applies to both selection types in recovered alternate context |
| Game participant initialization | ADAPTABLE / CONFIRMED supplied count/local index/identity arrays | Preserve game assignment separately from platform roster; authority/late join/reconnect still UNKNOWN |
| Four anonymous inner controls | IDENTICAL bounded bytes/state effects / CONFIRMED | Supported unchanged fixtures under coherent indices/state; not named quest/movement messages |
| Complete hall/quest operation | UNKNOWN | Initial 17 lobby schemas and framing do not prove semantic completion or gameplay compatibility |

[All 38 rows](../analysis/protocol/LOBBY_MESSAGE_MATRIX.md), [codec](../analysis/protocol/LOBBY_TRANSLATION.md), [rooms](../analysis/protocol/ROOM_MAPPING.md), [gameplay](../analysis/protocol/GAMEPLAY_COMPATIBILITY.md). Overall **CONDITIONALLY READY** for the [standalone implementation scope](IMPLEMENTATION_PLAN.md); complete native integration remains gated on the named unknowns and runtime tests. No broad unrelated static analysis is needed before offline Stage 4A work.


## Separate runtime and implementation verification matrix

The Stage 3C/3D static comparison above is preserved unchanged. Its classifications, proposal-only diagram and statements that no row is runtime VERIFIED apply to those historical static tables. The matrix below records subsequent implementation/runtime evidence separately; it does not promote matching game framing or an offline fixture to native/PSP interoperability.

Evidence classes here are **CONFIRMED (static/source)** for inspected binary/source constraints, **VERIFIED (offline tested)** for executed deterministic fixtures, **VERIFIED (external runtime)** for manually observed results reported by the user, and **UNVERIFIED** where the relevant live capability has not been demonstrated. A source-visible diagnostic feature is not automatically an externally verified peer-discovery capability.

| Capability | Static/source evidence | Offline implementation verification | External runtime verification | Current limit or next gate |
|---|---|---|---|---|
| Game/lobby representation comparison | CONFIRMED bounded layouts and incompatible20-byte/MAC versus30-byte/alias lobby headers; Stage 3C/3D tables above | VERIFIED offline diagnostic framing and17-schema lobby codec; unsupported rows remain rejected | UNVERIFIED actual cross-game application-message exchange | Matching framing does not establish complete body semantics, authority or gameplay compatibility |
| Identity registry and explicit group selection | CONFIRMED identity-width/string constraints and Q/A room-name construction; native HR/code mappings remain as documented | VERIFIED offline alias round trips, registry/lifetime rules and room formatter | VERIFIED external use of ULUS10391/MHP2Q000 in restricted PRO control sessions | Native identity consumers, original matchmaking replacement and game participant assignment are unverified |
| Restricted TCP control owner and local source | CONFIRMED inspected owner uses existing bind/SO_ERROR/peer/getsockname path | VERIFIED offline retained receipts/input, errors, source allowlists, closure/incarnation/fd reuse | VERIFIED external normal-build macOS loopback and actual PRO operations with source127.0.0.2 and destination127.0.0.1:27312 | No broader endpoint/platform or naturally occurring kernel short-write/EAGAIN coverage is inferred |
| PRO LOGIN, SCAN_COMPLETE, room observations, CONNECT_BSSID, heartbeat and leave | CONFIRMED pinned packed legacy control protocol; no invented LOGIN/PING/leave ACK | VERIFIED offline exact records and bounded Session/probe progression | VERIFIED external owned PPSSPP1.20.4 control sessions, including the completed two-cycle run | Backend membership and product/group scan are not actual shared-peer discovery or game readiness |
| Delayed same-process reconnection | CONFIRMED probe source bounds and timing output; delay is probe policy, not a wire field | VERIFIED offline0/25/1000/30000ms waits, cancellation/failure and fresh lifetimes | VERIFIED external two successful cycles with requested/actual wait and observed inter-cycle interval1000ms,4/4 outcomes each,2 opened/2 close calls/2 confirmed closes | The tested1000ms policy is configuration-specific, not a universal cleanup threshold or protocol requirement |
| Immediate same-process reconnection | CONFIRMED pinned accept-before-existing-EOF ordering; installed admission mechanism not established | VERIFIED offline client reset/lifetime and zero-delay behavior | OBSERVED runtime limitation: immediate cycle2 reset with errno54 after LOGIN/SCAN | Failure is preserved; server-cleanup timing hypothesis is strengthened by delayed success but root cause remains unresolved |
| Active roster and membership event diagnostics | CONFIRMED source: initial/updated/final roster identity and generation/incarnation context; opt-in exact MAC+IPv4 same-active-nonlocal-record checks | VERIFIED offline pre/post-BSSID arrival, duplicates, removal, stale-state rejection, group safeguards and failure cleanup | VERIFIED external expected peer in exactMHP2Q023, with reciprocal PPSSPP enumeration | Stage 4B.3 COMPLETE in the observed discovery/voluntary-departure scope; legacy mode still has no expected-peer criterion |
| Reciprocal control-plane discovery and voluntary departure | CONFIRMED existing registry/control notifications | VERIFIED offline exact peer verification and lifecycle checks | VERIFIED external PPSSPP1.20.4/MHNet reciprocal discovery, game-facing peer enumeration, voluntary leave/removal and cleanup with Wi-Fi disabled | Not unexpected remote disconnect, arbitrary reconnect, character visibility or game data |
| Receive-only PDP diagnostics | CONFIRMED pinned direct UDP/offset and fan-out contracts | VERIFIED offline tool-only receiver, source resolution, boundary rejection, raw capture/limits and cleanup | UNVERIFIED actual PPSSPP UDP reception; no Stage 4B.4.2 capture yet | Explicit opt-in, confirmed offset0/direct mode and separate live authorization; no sends/PTP/native delivery |
| PDP datagrams and PTP streams | CONFIRMED bounded PSP/native semantic differences | VERIFIED offline simulated transports, framing, resource/partial-I/O semantics | UNVERIFIED real PDP/PTP exchange | Real data plane remains fail-closed; no live data transport is implemented in this control checkpoint |
| Native ABI/integration | CONFIRMED static candidate interfaces and unresolved consumers/thread/lifecycle constraints | VERIFIED offline test-only models do not execute the native ABI | UNVERIFIED actual native integration | No native hook, GameKit/authentication bypass validation or native-game networking is established |
| Shared Gathering Hall and gameplay | CONFIRMED only bounded static framing/schema evidence; unresolved bodies/authority remain | Offline synthetic fixtures do not prove actual title acceptance | UNVERIFIED shared hall, quest and gameplay synchronization | Shared-peer control discovery is verified; data/native/title gates remain separate |

The canonical [completed control-plane evidence](STAGE4B_PRO_EXPERIMENT.md#completed-control-plane-validation) preserves exact source ports59247/59254, group observations, status/errno and descriptor measurements. Earlier all13 manual macOS CTests and the sandbox normal/ASan+UBSan result of12 suites/450,800 checks with real loopback skipped at EPERM remain distinct evidence sets. Those historical documentation-audit results do not imply real-socket sanitizer success. New offline Stage 4B.3.1 coverage and its final targeted probe rerun are recorded separately in the [test record](TEST_SPECIFICATION.md#stage-4b31-shared-peer-diagnostic-coverage); no new actual-server result is inferred.

**Historical Stage 4B.3.1 readiness:** Stage 4B.2 COMPLETE within restricted PRO control-plane scope; Stage 4B.3 CONDITIONALLY READY for separately authorized shared-group peer discovery under the [expected-peer, PPSSPP-side evidence and server-isolation gate](STAGE4B_PRO_EXPERIMENT.md#next-experiment-gate). The earlier MHP2Q023 scan observation is only a candidate and must be reconfirmed before selecting it for execution. Stage 4B.3.1 diagnostic implementation and offline tests are now complete; no Stage 4B.3.2 experiment starts here. See the [peer guide](STAGE4B_PEER_EXPERIMENT.md).

## Stage 4B.4.8 hall-entry compatibility note

Runtime two-player PSP traffic plus static analysis of both builds show that the lobby state machines are mirrored, including join completion copying the participant table. The minimum Gathering Hall set and its per-message readiness are in [STAGE4B_LOBBY_SCHEMAS.md](STAGE4B_LOBBY_SCHEMAS.md#updated-minimum-two-participant-hall-set). The guild-card chunk layouts differ (PSP 0x2E0 vs native 0x2DC chunks) and are excluded from the minimum set.

## Stage 4B.5 experimental codec status

The minimum hall set is implemented offline behind `experimental_hall`. Native-game compatibility of these translations is **not** verified.

## Stage 4B.6 transport status

Real UDP PDP transport for logical ports 10000/20001 is implemented and loopback-verified with synthetic data. Lobby translation can run over it behind the opt-in. Gameplay port 20001 traffic is dropped, because no gameplay translation exists. No native or PPSSPP interoperability is verified.

## Stage 4B.6.2 runtime status

| Capability | Status | Evidence |
|---|---|---|
| Native-format 0x6201 → PSP over the real bridge, accepted by actual PSP MHFU (PPSSPP) | **VERIFIED (one live run, corroborated)** | 0x6202 status 0 after 63 ms (MHNet); 206-byte receive then send 30 ms later (PPSSPP log). [Result](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b62-live-result) |
| PSP 0x6202 / 0x6101 / 0x6402 type 10 / 0x6003 → native translation of live traffic | **VERIFIED (translation only)** | 11 live datagrams translated, 0 rejected; native delivery to a game not exercised |
| Native 0x6205 departure → PSP | Sent and received (PPSSPP log); game-level effect not observed | — |
| PPSSPP peer removal after MHNet departure | **Unresolved** | MHNet stayed listed after "Removing Friend Peer" (INFERRED installed-build resurrection by a late 0x6205). [Investigation](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b62-lingering-ppsspp-peer-investigation) |
| Synthetic hunter visibility in actual PSP MHFU (PPSSPP) | **VERIFIED (two live runs; visual plus logs)** | Rendered hunter with name, roster entry, entry and leave notices, removal on departure. [4B.6.3B](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63b-live-visibility-result) |
| Native → PSP 0x6003, 0x6101 status 2/1, 0x6404 type 15 over the bridge | **VERIFIED (live)** | 17 datagrams per run received by PPSSPP; member type 14 answered |
| Clean PPSSPP peer removal after departure | **VERIFIED in 4B.6.3B** (cause of the 4B.6.2 issue still INFERRED) | No listing or sends after "Removing Friend Peer" |
| Equipment rendering beyond the unarmored template | Not demonstrated | Template only |
| Synthetic hunter movement (type 10 outbound) | **VERIFIED (one recorded live run; logs plus stills)** | Walk then stand; 13 updates, 667–681 ms apart. [4B.6.4B](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b64b-live-movement-result) |
| Native iOS endpoint / mixed-platform hall | Not demonstrated | [Stage 4C assessment](STAGE4C_NATIVE_INTEGRATION.md) |
| Long-duration sync, cross-platform hall session, quests | Not demonstrated | — |
| Native iOS MHFU acceptance | Not demonstrated | No native endpoint |
