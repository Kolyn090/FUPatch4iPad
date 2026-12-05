# Original multiplayer logic and MHNet compatibility

> **Current disposition:** Stage4D.1.3 sustained quest membership physically PASSes only for
> iPad host / PSP member. Reverse roles, cancellation/rejoin and quest departure remain
> unaccepted by that session. MPA.5 live debugger development/acquisition is **SUSPENDED**;
> retain it as research evidence, not an active milestone. Earlier PENDING/no-IPA/readiness
> statements below are historical snapshots, superseded by
> [physical acceptance](STAGE4D1_3_PHYSICAL_ACCEPTANCE.md) and
> [suspension limits](MPA5_KNOWN_LIMITATIONS.md).


Read-only audit, 2026-12-04. Production baseline includes the uncommitted Stage4D.1.3
6001/6002 eligibility correction. Its offline verification passes; sustained-membership
physical acceptance remains **PENDING**. Stage4D.1.2 physically passed initial joining,
member agreement, hunter visibility and quest status; sustained membership failed.

**Evidence labels:** V = verified static producer/consumer/state effect; P = physical
observation; I = inference; U = unresolved. A packet's purpose, structural support,
outbound eligibility and successful game consumption are separate claims. Original symbols
are absent unless an assertion string supplies a name. Native addresses are unslid ARM64;
PSP addresses apply to the cached US ULUS10391 executable/identified overlays, not EU/JP offsets.

## 1. Subsystem map

| Subsystem | Initialization and state owner | Maintenance / transition / termination | Current boundary |
|---|---|---|---|
| Hall discovery and presence | Platform peer discovery, then game lobby participant table and callbacks | Poll/identity exchange, join window, minidata refresh, explicit leave, peer loss and silence | Detailed below; established hall functionality P; some outbound paths suppressed |
| Hunter synchronization | Game roster copied from low-level participants; local visual slots assigned | 6101 changes hunter state; X10 moves remote hunter; X14/15 initializes pose | Supported subset V/P; native-only roster acknowledgment uses compatibility presence |
| Quest advertisement/membership | Poster creates room; board caches owner/token/details; member requests admission | Roster/details, join/result, member changes, independent6001/6002 maintenance, cancellation | Initial workflow P; heartbeat correction V/offline PASS, physical retest pending |
| Readiness and departure | Original enter/start/read/cancel-matching operations; separate ready flags and indexed roster | Host/member checks, ready-count updates, start acknowledgment, gameplay descriptor | Partial V; transition protocol remains intentionally incomplete |
| Gameplay synchronization | Explicit count/local index/identity configuration; per-index connection states | PDP20001, indexed PTP endpoints, sequences, inactivity and session-control commands | Framing/control effects V; simulation schemas unsupported; transport gated |
| Completion and return | Gameplay teardown exists; upper result/return orchestration not traced end-to-end | Close handles, settle session, reconstruct hall state; exact result/reward dependencies U | No mixed-platform completion claim; no exhaustive gameplay audit performed |

These are separate state machines. A PRO peer, a low-level hall participant, a rendered hunter,
a quest member and a gameplay index are different objects. Neither a transport connection nor
successful translation establishes membership in the other four.

```mermaid
flowchart TD
    H["Hall: status 2"] -->|"create room"| Q["Quest member: status 3"]
    H -->|"discover, details, join"| Q
    Q -->|"enter matching succeeds"| R["Ready: native status 4"]
    R -->|"cancel matching"| Q
    Q -->|"exit or dissolve, then settle"| H
    R -->|"host starts; indexed roster required"| G["Gameplay session"]
    G -.->|"upper result/return path unresolved"| H
```

The status4 name `IN_MATCH` is verified by native assertions. The complete PSP upper readiness
transition and the dotted return edge are not established here. Room-state numbers below belong
to a different low-level state variable; room state2 is not hunter status2.

## 2. Reusable original implementations and evidence

FreedomUniteRecomp supplies the original game's logic through generated guest C, not a new
host quest implementation. The inspected checkout's `build-all/mhfu_host_us.vcxproj` is a
Windows build description; it is not a local complete generated US source tree. Existing
private MPA.5R generated C covers six functions, including three calibrated appenders. No full-game
generation/build or additional harness is needed for this audit.

- External `host/adhoc.c`: `hle_PdpSend/Recv`, `hle_PtpOpen/Connect/Listen/Accept/Send/Recv/Close`
  and guest callback dispatch. `host/net/proto.h` carries opaque PDP/PTP payloads inside its own
  hub protocol. Those hub IDs are not MHFU6000/6400/6600/6700 messages.
- External `host/region.h`, `seeds/us/`, `tools/region_seeds.py`: regional address/generation
  references; the header explicitly marks some derived US addresses unverified. No blanket
  EU-to-US or PSP-to-iOS offset rule is used here.
- ModKit `packages/mhfu/src/mhfu/mips.py` and the existing MPA.3 index already supply cached
  function/caller discovery. No replacement analyzer or new discovery pass was run.
- MPA.3 indexes cover298 overlays and resident code; MPA.4's166 normalized functions/108
  comparisons are structural evidence, not game-state equivalence. MPA.5R's27 calibration
  executions and later reference corpus establish I/D/B serialization only, not membership logic.
- FreedomUniteRecomp's GPL host implementation remains an inspection reference. No host code
  is copied into production. The separately pinned MIT recompiler does not grant redistribution
  rights to generated game code; private generated artifacts remain ignored.

Sources: [execution boundary](../local/mpa5r/EXECUTION.md),
[MPA.3 index summary](../local/mpa3/SUMMARY.md), [MPA.4 limits](../local/mpa4/SUMMARY.md).
External root: `/Users/kolynlin/Code/FreedomUniteRecomp`.

## 3. Hall and hunter lifecycle — detailed

| Responsibility | PSP | Native iOS | Verified effect |
|---|---|---|---|
| Enter lobby / register callbacks | 08899954 | 10022A668 | Initializes lobby; registers17 callbacks, including event9 and event18 |
| Upper hall-entry state machine | 09A6D640 | Upper native UI not re-traced here | Build B, enter lobby, request join, wait completion, then guild-card exchange |
| Join operation / completion | 088B0FF8 / 0889A3D8 | Completion10022BB74 | Adds self, broadcasts6201; completion copies low-level participant table to game roster |
| Copy participant table | 088B0E2C | 10000F884 | Copy count and records; closes the historical joiner-roster gap |
| Poll receive | 088AF1D4 | 10000D9D4 | Known platform peer absent from participant table: send6004; otherwise refresh entry |
| Add participant / event5 | 088AF848 / 0889C914 | 6201 receiver10000DCEC | Descriptor/minidata create or update participant; hall capacity governs6202 result |
| Slot synchronization | 088994AC | 100229F10 | First-free visual slots for eligible statuses; not authoritative gameplay indices |
| Remote spawn caller | 09A6E0FC | Existing rendering path, not re-traced | Consumes newly assigned slot and participant appearance |
| Minidata event18 | 0889C2F0 | 10022B814 | Updates stored B, including quest-state/owner fields |
| State setter / resend | 0889CF34 / 0889D6EC | 100229268 / 1002292F4 | Changes advertised hunter status and emits6101 |
| Voluntary hall-leave producer/consumer | 088B14C0 / 088AF6EC | 10000FE0C / 10000DFF0 | 6205 removes participant; PSP event6 handler0889AFAC removes game roster record |
| Platform peer-loss path | 088AEC3C | Adapter/backend removal path | Another termination path; not equivalent evidence of delivered6205 |

**V, join responsibilities:** joiner broadcasts6201. Existing members return6202 (success or
hall-full8072). The joiner accumulates those replies during a **0x5A-update join window** before
copying the low-level table into the game roster. Event7 need not create roster records: the
completion copy does it.6004/6005 are the fallback identification exchange for platform peers
missing from that table, not substitutes proved equivalent to every6202 exchange.

**V, hunter state:** PSP participant stride C8, identity at+0, D at+8, B at+20;
native game participant stride130, minidata starts at+28. B itself is A0 versus BA bytes.

| B field, excluding length prefix | PSP | Native | Meaning / rule |
|---|---|---|---|
| Initial game bytes | 00–78 | 00–78 | Save/equipment/appearance data preserved |
| Room metadata byte | 93 | A3 | Producer-owned room metadata |
| Room owner | 98–9D | A8–B7 | Registered MAC6 versus alias16 |
| Host flag | 9E | B8 | Poster1, member0 after successful room entry |
| Hunter status | 9F | B9 | Hall2, room3; native matching4; accepted codec range0–5 |

Room entry/post callbacks set status3 and resend6101. Exit sets status2/flag0 and resends;
the original producer may retain the previous room reference. Cancellation must not invent
clearing. Visual slot lookup uses PSP LobbyTask+50 / native+60; gameplay indices are separate.

**MHNet gap V:** native outbound6202 is suppressed although its codec is implemented.
This leaves the native-as-existing-hall-member / PSP-as-announcing-joiner path incompletely
supported. Existing successful sessions do not establish that entry order. Native outbound6205
is also suppressed: explicit leave delivery is missing in that direction, though platform
departure/expiration can remove the hunter. Neither gap is proved to cause the one-minute
quest dissolution. Both deserve bounded policy review before claiming symmetric hall lifecycle.

Evidence: [hall lifecycle and later join-window correction](STAGE4B_LOBBY_SCHEMAS.md),
[quest-state fields](STAGE4D1_2_HUNTER_QUEST_STATE.md),
[current policy](../mhnet/src/native_lobby.cpp), [suppression tests](../mhnet/tests/native_send_tests.cpp).
Later sections of historical documents supersede their older “overlay absent” and roster-gap notes.

## 4. Quest advertisement, admission and cancellation — detailed

| Operation | PSP functions | Native functions | Message and state dependency |
|---|---|---|---|
| Accept/post selected quest | 09A8A5E8 →08899BE8 →088B3778 | 10040DB8C →10022BE44 →100011B30 | Creates owner/token and room state; this is not a new X type |
| Advertise / read room | 088B4B94 /088B4C64,088B6458 | 100012BBC /100012C2C,1000128DC | 6606 broadcast;6601 discovery and6602 reply |
| Shared room writer | 088B63A4 | 100012B18 | Owner I,66-byte details block, composite quest value, lock/count/max/token/options |
| Game cache update, event12 | 0889BF08 /0889CA88 | 10022B4D8 /10022D150 | Board cache is separate from hunter B status |
| Board details request/wait | 09A8E288 /09A8F420; wrapper08899E80 | Native board details path not fully mapped | Requests6605 roster; result/callback gates confirmation |
| Join request / host consumer | 088B4E54 /088B4FAC | 100012E60 /100012F4C | 6603/01; room token/password/authority checked by game |
| Join result | 088B5380 /088B4FA4 | 100013264 /100012F44 | 6603/02, matching transaction/status; no synthesized success |
| Roster request / reply / read | 088B5898 /088B5AC8 /088B5968 | 1000139F0 /100013BF0 /100013A68 | 6605/01→02; repeat5; ordered I/D/B/flag entries |
| New member update | 088B5C30 /088B5D3C | 100013410 /100013D18 | 6608, participant identity and state |
| Member exit / result | 088B5478 /088B5568,088B57A0 | 100013554 /1000135E4,100013908 | 6604/01→02; token, transaction and game-owned cancellation |
| Room removal | 088B4CA4 /088B4D78 | 100012C70 /100012CF0 | 6507 removes matching room cache; active owner match can trigger room state4/event14 |
| Authority-related member change | 088B5EDC /088B5FC8 | 100013870 /100013DD4 | 6609: owner-authorized identity update/reset, event16; full host-transfer policy U |
| Owner/count update | 088B624C /088B6338 | 1000134BC /100014018 | 660B: identity/count storage and event17; not an indexed gameplay roster |

**V, availability:**6602 status8000 is an empty negative response; successful6602 and6606
carry the room body. The quest identifier is the original composite u32, not an MHNet-assigned
number. Inner recipient, outer UDP broadcast, room owner and transport sender are distinct.
An externally broadcast6605 reply can still have a valid explicit inner recipient.

**V, roster ordering:** preserve emitted order and flags. Do not sort by transport peer order
or infer the gameplay local index from hall slots. Four-entry rosters exceed the current768-byte
body cap (773 PSP/909 native), so only up to three entries fit; two-hunter acceptance does not
establish four-hunter support.

**P:** advertisement/details and initial joining now work. The old details failure was resolved
by preserving original repeat5, not by allowing a broadcast inner roster destination.

Evidence: [advertisement/joining](STAGE4D1_QUEST_ADVERTISEMENT_JOINING.md),
[details correction](STAGE4D1_1_QUEST_DETAILS_CONFIRMATION.md),
cached `local/stage4d1/{native-room,psp-room,native-post,psp-post}.txt` and
`local/stage3d/lobby-{native,psp}{,-receivers}.txt`.

## 5. Independent maintenance mechanisms and dissolution

| Mechanism | Verified condition / state | Dependency / termination |
|---|---|---|
| Platform/PRO membership | Control connection and peer list | Peer removal retires identity/lifetime; not proof of quest membership |
| Low-level hall refresh | Participant refresh flags; existing900-update silence logic | Poll/participant traffic maintains low-level records; separate from quest timer |
| Native game roster acknowledgment | LobbyNet update100228AF8, record+12C signed counter | Native X22 resets counter;601 eligible updates can call deletion at100228EE0 |
| MHNet compatibility presence | Only valid progressing6101 status2/3 receives credit | Source incarnation, generation/lifetime, sequence+transaction anti-replay and silence safeguards; genuine departure still settles |
| Quest member maintenance | PSP088B72CC; signed09A292C2; latch09A292F8 | Owner6001 resets900-count budget; expiry enters room state4/event14 |
| Quest host maintenance | PSP088B70E8; table09A292C8, stride12 | Per-peer225-count timer, missed count, acknowledgment flag; missed threshold5 removes participant |

PSP room state09A289AC and host flag09A289B6 correspond to native1007558BC/1007558C6.
PSP stored room owner09A28CD8 corresponds to native100755C74. These are low-level room
fields, not B offsets or platform roster entries.

**V, heartbeat chain:** host producer088B75B8 /100014D2C emits empty6001. Consumer
088B7728 /1000153A0 requires member role, room state2 and sender equal to the stored owner,
sets the latch and sends6002 through088B7790 /10001542C. Host consumer088B7688 /100015308
resets that peer's timer225, missed count0 and ack flag1. Native peer table10075649C has stride20
hex14, with timer+10/missed+12/ack+13 hex; PSP offsets are+8/+10/+11 decimal.

**V, dissolution chain:** member timeout goes through088B7A50 (state4),088B6A80 (event14),
then0889C0D4 marks LobbyTask+12C4 bit400 when hunter status is3/4/5. This is a verified
game-state cancellation route. The final localized popup consumer is not fully traced. The same
event14 can also result from explicit room removal or invalid transition-owner/token/state checks;
the notification alone does not identify which path fired. Update counts are not measured seconds.

**V, corrected defect:** native6001/6002 translated successfully but were omitted from outbound
eligibility until Stage4D.1.3. Native PID37730 lines2790/2796 show6001 translation; translation
logging precedes policy. The correction admits the existing exact header-only records. **I:**
this explains sustained quest-member failure; physical correction acceptance remains pending.

**Future transition gap V:**6101 statuses4/5 do not earn compatibility-presence credit. When
readiness/departure is eventually supported, preserving a status byte is insufficient: the native
roster watchdog and receive lifetime must be reviewed for those legitimate transitions. This is
not authorization to extend credit or timers now.

Evidence: [heartbeat correction and accepted game logic](STAGE4D1_3_QUEST_MEMBERSHIP_HEARTBEAT.md),
[native watchdog/physical evidence](STAGE4C3D_BIDIRECTIONAL_LOBBY_UDP.md),
[presence rules](STAGE4D1_2_HUNTER_QUEST_STATE.md).

## 6. 6402/6404 and nested X: behavioral purpose versus support

Central producers0889D8A8 /1002293A0 select the nested type and broadcast6402 or directed6404.
Receivers088AE610 /10000D214 raise event9;6404 receivers088AE814 /10000D3C8 raise event11,
forwarded to the same game handler0889B1A4 /10022AAF0. Destination, active-game flags and
sender-to-hunter-slot lookup govern consumption. The carrier alone has no single quest purpose.

| X type | Established game effect | MHNet mixed-platform support |
|---|---|---|
| 0/1 | V: same GuildCard subsystem and chunk/ack continuation in PSP event9; precise distinction from2/3 not fully mapped here | Unsupported |
| 2/16 and3 | V/P: guild-card chunks and acknowledgment/next chunk; layouts differ (PSP1078 versus native100C total source block) | Unsupported; optional to established minimum hall rendering |
| 4/5 | V: request indexed fixed-block data / receive-copy into an outstanding local buffer; semantic resource name U | Unsupported |
| 6/7/8 | V: local-player transactional fields, sender/argument matching and result handling; complete semantic/ABI contract U | Unsupported; no gifting investigation or implementation |
| 9 | V: remote hunter-slot lookup then PSP09AB0A28 | Unsupported; exact behavior U here |
| 10 | V/P: remote movement/heading/state interpolation, PSP09AB0C10 / native1002A8590 | Supported/eligible on6402 |
| 11/12/13 | V: local-player handlers09AB0F60/09AB0FF8/09AB10D0; selected cases receive sender identity | Unsupported; caller meaning U; not labeled readiness from equal size |
| 14 | V/P: request current local pose/state,09AB1378 /1002A8910; emits15 to requester | Supported/eligible6402 and6404; known request path is broadcast6402 |
| 15 | V/P:09AB1290 /1002A8868 sets current/target pose, motion/flag and10-update timer | Supported/eligible6404;6402/15 remains rejected |
| 17/18 | V: matched pending transaction and result/structured state application; complete schema and feature meaning U | Unsupported |
| Native22 | V: roster acknowledgment block, four16-byte identities plus index/count; resets native watchdog | Unsupported; PSP has no equivalent case; compatibility presence is separate |
| Other native candidates | MPA.3 observes19/21/22/23 selector candidates; default-slot/producer coverage limits apply | Unsupported; no complete semantic assignment for19/21/23 or missing20 from that scan |

MPA.4's equal-size/candidate-similarity results are not compatibility proofs. Native-specific type20
is mentioned in historical rejection policy, while MPA.3 did not recover a distinct20 producer
selector: that absence neither proves it cannot occur nor supplies its purpose.

**Observed rejection limit:** PID37730 has77-byte6402/status21 (`unsupported_schema`) entries
beginning before quest posting. Accepted native X14 also has length77. The text log does not
contain the rejected nested bytes, so size cannot establish that these are X14, a quest heartbeat
or any other type. The frequent rejection count is not a cause trace. Rejected824-byte6402 records
also do not by size alone establish guild-card identity. Outgoing fidelity failed in that session.

Evidence: `local/stage4d1/psp.txt` event9 cases; `native.txt` producer;
[later overlay and runtime findings](STAGE4B_LOBBY_SCHEMAS.md),
[discovery candidates](../local/mpa3/CANDIDATES.md),
[comparison confidence](../local/mpa4/SUMMARY.md).

## 7. Readiness, departure, gameplay and return: bounded mapping

**Newly consolidated V, native upper readiness:** cached instructions, rather than merged Ghidra
function tails, establish10022C8CC `requestEnterMatching`: require status3, set busy bit800,
invoke10000FF6C. Success callback10022C954 sets status4 (`10022CA3C–54`) and resends6101.
Cancel callback10022CACC sets status3, reloads room owner and resends.10022CC28
`requestStartMatching` requires host flag1/status4, sets busy bit2000 and calls1000100A0;
10022CE28 `requestReadMatching` requires status4 and calls10001013C. This internal matching
phase is not the platform GameKit matchmaker.

| Packet/dependency | PSP producer / consumer | Native producer / consumer | What is established |
|---|---|---|---|
| 6701/01→02 | 088B1CA8 /088B1DB0 | 100010410 /1000104B8 | V: native enter-matching worker1000101E8 calls request producer at100010320; host stores participant flag, sends result/count update |
| 6706 | 088B21D0 /088B22AC | 100010768 /100010A24 | V: count of valid entries with nonzero ready flag (native record+E7); member accepts owner count and emits event3; PSP destination09A29AE8/native100756F2C |
| 6702 /6703 | 088B2300 /088B2424;088B24E4 /088B23E8 | 100010AA0 /100010BE8;100010C9C /100010B28 | V: token/owner/state validation and acknowledgment in transition machinery; native invalid conditions also enter state4/event14; full departure handshake closure U |
| 6704 | 088B2854 /088B29A4 | 100010F0C /100010FFC | V: indexed participant roster, local index/count and I/D/B entries; native receive array strideEC |
| 6705/01→02,6707,6708 | See38-row matrix | See38-row matrix | Partial scalar/state/response effects; full cancel/read/start transaction associations U |

No general readiness/departure support follows from those associations.6701/01,6702,6704,
6705,6706 and6707 lack current codecs; codec-supported6701/02,6703 and6708 are suppressed.
Correctly translating only the acknowledgment half cannot enable the state machine.

**V, gameplay setup:** PSP088AB068 / native1002C1014 takes the upper assigned roster and
builds a compact count/local-index/identity config for088A9914 /100007D44. Upper strides
are C8/EC; compact identities have16-byte stride, but PSP identities still have only6 meaningful
MAC bytes. Stored gameplay count/local index/identities are PSP09A1D710+22/+23/+24 and
native10074C9C0 with the same offsets (hex). Never derive this order from visual hall slots.

Connection-role init088A73B8 / native100008EB8 gives lower indices connector state1,
higher indices listener state4, self state6. PSP088A748C uses reliable ports20000+index
(connector remote20000+local index, listener local20000+peer index). PSP088A7860/088A812C
and native100008270 construct gameplay framing;088A7BDC /100008634 resolve incoming source.
The sender index, epoch/sequence arrays, optional peer-state vector and streams all depend on
the same assigned order. Participant permutations cannot be repaired by editing one header byte.

Anonymous category1 commands1–4 have verified byte/state effects: readiness response;
3→4 plus extra byte;4→3;3→5 with termination progression. They are not proved quest reward,
completion or user-ready commands. Configured inactivity parameters differ (PSP20.0/native60.0),
without a verified universal wall-clock interpretation. Teardown088AA0BC /1000098D8 closes
configured resources. The full post-quest results/save/reward/return state machine, packet set
and host authority remain U; no game-result equivalence is claimed.

MHNet deliberately drops gameplay20001 in `pdp_socket.cpp`; native non10000 hooks and TCP/PTP
selectors remain gated. Portable PTP state/queue code is not an installed native stream backend.
FreedomUniteRecomp's PDP/PTP HLE and transport are reusable conceptual references, not a fix
for native ABI, participant assignment or simulation payload differences.

Evidence: `local/stage3a/disassembly.txt:562344` (enter),`:562559` (start),`:562687` (read);
matching request call `:9016`, success status4 `:562436` and ready-count getter `:9266`;
`local/stage3d/lobby-native-receivers.txt:1591,1744,1814,1951` and PSP counterparts;
[participant ordering](../analysis/protocol/PARTICIPANT_ORDERING.md),
[gameplay comparison](../analysis/protocol/GAMEPLAY_COMPATIBILITY.md).

## 8. Complete current matrix disposition

This accounts for all38 existing matrix rows, not every possible game packet. `F` means a
verified-shape variant is codec-supported and **eligible** native→PSP, not proof it was sent or
accepted. `S` means supported but native outbound policy suppresses it. `U` means no current
codec. PSP→native has no corresponding native outbound allowlist; registry/routing/lifetime
checks still apply. Hall/quest and X support require the experimental profile.

| Matrix rows | ID / kind | Disposition | Purpose / limitation |
|---|---|---|---|
| 0,1 | 6001,6002 /10 | F | Quest maintenance; correction not physically accepted yet |
| 2,3,4 | 6003,6004,6005 /10 | F | Poll, identification request/reply |
| 5 | 6201 /10 | F | Hall entry announcement |
| 6 | 6202 /10 | S | Hall entry reply, success/full |
| 7 | 6205 /10 | S | Explicit hall departure |
| 8 | 6101 /10 | F | Hunter minidata incl. quest state; only admitted statuses2/3 earn presence credit |
| 9,11 | 6401,6403 /10 | U | Descriptor/X receive paths known; ordinary producers/purpose unresolved |
| 10,12 | 6402,6404 /10 | F, partial | Only nested variants listed above; other X types unsupported |
| 13,14 | 6601,6602 /10 | F | Discover / room reply (negative8000 empty) |
| 15,16 | 6603 /01,02 | F | Quest join / result |
| 17,18 | 6604 /01,02 | F | Quest member exit / result |
| 19,20 | 6605 /01,02 | F | Details/member-list request / ordered roster |
| 21,22,23 | 6606,6507,6608 /10 | F | Advertisement, room removal, new member |
| 24 | 6609 /10 | F | Authority-related identity/member change; full migration semantics U |
| 25,26 | 660A /01,02 | U | Request scalar / member-count reply; complete producer/transaction role U |
| 27 | 660B /10 | F | Identity/count update |
| 28,29 | 6701 /01,02 | U / S | Matching participant registration / response |
| 30,31 | 6702,6703 /10 | U / S | Guarded transition / acknowledgment |
| 32 | 6704 /10 | U | Indexed transition roster |
| 33,34 | 6705 /01,02 | U | Unclosed matching operation/result; success reply contains byte |
| 35 | 6706 /10 | U | Ready-participant count |
| 36,37 | 6707,6708 /10 | U / S | State-validated scalar / empty counterpart; complete transaction purpose U |

Counts: **22 rows have an eligible variant;5 are codec-supported but suppressed;11 unsupported**.
These counts include partial X carriers, so they are not a protocol-coverage percentage.
Derived directly from current `lobby_codec.cpp` tables, `quest_lobby_record_eligible` and
`native_lobby.cpp`; historical matrix “ready” labels are not the production policy.

`BackendOwner::service_outbound` logs translation before eligibility. Distinguish
`lobby_translated`, `lobby_eligibility_suppressed`, `lobby_submitted`, socket `send_success`,
incoming translation and actual native receive delivery. Unsupported records also reject an
otherwise valid multi-record datagram atomically; rejection totals are not all independent
game-level failures. Diagnostic availability never supplies authorization.

## 9. Recommendations and remaining uncertainty

1. Keep the existing narrow6001/6002 correction; obtain separately authorized sustained-membership
   acceptance before changing another quest mechanism. No further correction is justified solely
   by77-byte6402 rejection frequency.
2. Review codec-supported6202/6205 outbound omissions as explicit hall lifecycle gaps. Their
   producer/consumer purpose is established; any later correction should retain exact schema,
   source/routing/lifetime validation and distinguish both entry orders and genuine departures.
3. Before quest departure, follow the already located matching callbacks, ready-count6706 and
   indexed roster6704 through gameplay configuration. Resolve participant authority/order,
   status4/5 liveness and cancellation as one transition dependency; do not enable isolated IDs
   or all6402 types. Current port/PTP gates remain appropriate.
4. Leave guild cards, gifting, bulk-resource X and combat/result schemas unsupported until their
   concrete workflow needs them. Equal sizes, candidate matches and a working recompiled PSP
   transport do not establish native layout or game-state compatibility.

The final localized dissolution UI consumer, exact physical trigger and update-rate-to-seconds
conversion remain unresolved. Host migration, full matching transaction settlement, all X caller
semantics, gameplay simulation authority and completion/return are bounded unknowns, not claimed
audited implementations. This reference consolidates existing analysis and targeted cached
instruction inspection; no new analysis framework, extraction, generation, build, regression,
debugger, game execution, production edit, IPA, commit or push was performed.
