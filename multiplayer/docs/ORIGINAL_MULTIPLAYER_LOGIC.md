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
| 0,1 | 6001,6002 /10 | F | Quest maintenance; physical PASS only iPad host / PSP member |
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


## 11. Facing-direction observation: movement codec audit

Operator reports matching position/movement with intermittent facing disagreement. **Relationship
with rejected77-byte6402 traffic remains UNVERIFIED.** No production change is justified yet.
This investigation reuses cached producer/consumer exports and existing captures; no new tools,
regression, debugger, physical experiment, build or extraction.

### Exact supported pose fields

Offsets below are relative to the16-byte payload after the X header. Scalars are raw little-endian
on both PSP and iOS. X starts with LE32 subtype then destination (PSP header12/native20 bytes).
Outer lobby lengths remain big-endian and are not the encoding of the pose scalars.

| Payload offset | Size / encoding | Subtype10 producer PSP / native | Consumer effect |
|---|---|---|---|
| 00 | 4, IEEE754 binary32 LE | player+200 /+2F0 | Target world X at PSP+650/native+770 |
| 04 | 4, IEEE754 binary32 LE | player+208 /+2F8 | Target world Z at PSP+658/native+778; Y not transmitted |
| 08 | 2, raw u16 LE angle code | low half of PSP+1F4 /native+2E4 | Conditional heading at PSP+320/native+420 |
| 0A | 1 | Unwritten by subtype10 producer | Unread by subtype10 consumer; codec zeroes |
| 0B | 1, u8 | state category PSP+298/native+388 | Guarded state transition, not an unconditional animation overwrite |
| 0C | 1, u8 | motion/action PSP+299/native+389 | Compared/applied through state logic |
| 0D | 1 | Unwritten by subtype10 producer | Unread by subtype10 consumer; codec zeroes |
| 0E–0F | 2 | Unwritten | Codec zeroes |

Single-record subtype10 datagrams are74 PSP /92 native bytes. Payload begins at absolute
PSP58/native76; heading is therefore at PSP66–67/native84–85 (decimal datagram offsets).
Within X, heading is PSP+14/native+1C (hex). No separate pitch/roll/full rotation matrix is
established for this packet. Degrees/radians, angular scale, handedness and wrap interpolation
are not independently calibrated across platforms; do not invent a sign flip, offset or scaling.

### Why position delivery does not prove facing delivery

PSP09AB0B58 /native1002A2194 emit subtype10 on a20-update countdown, unless the local
player suppression field is nonzero. Consumers09AB0C10 /1002A8590 always update target X/Z
and interpolate over20 updates or snap when the native distance test requires it. Heading is
written only if Cockpit predicate08838AB4 /100380124 returns true.

**Predicate verified on both ISAs:** state category must be0 and motion must be15–27 inclusive,
excluding17. Native uses mask1FFB after subtracting15; the PSP13-entry table at08931210 has the
same result. Thus many ordinary movement states do not apply the transmitted heading through
this subtype10 store, even though their positions update. This is original game behavior, not
codec rejection. Where those states obtain final visual facing requires further bounded tracing
of rotation/animation updates; it is not established solely by the pose consumer.

State handling also has guards: category6 and changed motion can invoke the state setter;
category0 compares existing/new motion using the normal set {0,1,2,3,4,12}. It does not blindly
replace every action state. Native setter1002A2B24 mirrors PSP09AAEFA8 on this path. Subtype10
cadence and local interpolation mean corresponding screen frames need not be simultaneous.
Whether those effects explain the operator's particular mismatch remains a hypothesis.

### Related nested subtypes

- **15, supported on6404:** current-state reply to14. PSP09AB1290 /native1002A8868 writes
  heading directly (native current+2E4 and target+420; PSP analogous current/target fields),
  sets current and target position, applies motion/state through the vtable, updates the flag
  from payload0D, and sets a10-update timer. Payload08–09 remains the same angle code;
  payload0A is an area/seat byte emitted by09AB1378 /1002A8910 but not read by these consumers;
  0D is a real flag here, unlike subtype10. Codec preserves00–0D and zeroes0E–0F.
- **14, supported on6402/6404:** requests that reply. One residue byte after the X header;
  it contains no heading. Its77-byte native /59-byte PSP shape is valid when all schema and
  routing checks pass. It is not a rejected family by default.
- **9, unsupported:** shares the16-byte pose slot with10/15 in both central producers.
  PSP event9 dispatches it to09AB0A28; native pose consumer1002A847C reads heading/state/motion,
  writes target heading+420, copies target position and updates the real0D flag. Its current
  heading+2E4 store is conditional in the cached decompilation; no universal snap claim follows.
  Full caller purpose and cross-platform acceptance remain unresolved. It is a stronger pose
  candidate than an unidentified one-byte payload, but not evidence it caused this observation.
- **11/12/13, unsupported:** central native producer copies a2-byte argument (X length16 hex,
  total datagram78); PSP handlers09AB0F60/09AB0FF8/09AB10D0 are local-player interactions.
  The cached12 consumer changes local minidata/seat-related state and resends6101, rather than
  directly writing remote heading. A2-byte payload alone does not identify an angle. No facing
  purpose is assigned without caller/consumer evidence.
- Guild-card, transactional and native roster-ack subtypes retain their documented purposes;
  none is promoted to a rotation update from rejection frequency.

### Codec disposition and captured-evidence limits

`lobby_codec.cpp::convert_hall_record` copies payload00–09 bit-exactly in both directions;
heading is neither shifted nor swapped nor converted to floating point.0B/0C are copied to
identical offsets. Only producer-unwritten/unread bytes are zeroed for10. Correct12↔20-byte
X header conversion accounts for the payload shift. Finite checks apply only to X/Z. **No
incorrect rotation-field translation was found.** Existing saved fixtures include heading bytes
00 40 and exact two-direction byte comparison, but are not a live all-angle/facing calibration;
no historical tests were rerun.

PID37835 logs1929 sampled native77-byte6402/status21 rejections, without nested type or payload
bytes; outgoing fidelity writing failed. In the known D+X grammar,77 bytes leaves only one byte
after the native X header, insufficient for a full10/15 pose or even a2-byte angle. This bounds
what can be inferred from shape; it does not prove the rejected record actually has that grammar.
The same size is used by supported14, so neither subtype nor behavioral relevance follows from
length. Periodic movement is92 native bytes, a different shape. PPSSPP console size lines cannot
supply rejected native payload bytes or the exact applied heading/state at the mismatch instant.

The existing stable-membership experiment establishes only that those rejections did not prevent
that membership outcome. It does not establish they cannot indirectly affect facing. Current
static evidence supports examining original state-gated facing and other pose callbacks; it does
not support enabling77-byte opaque traffic or changing the movement codec. The missing evidence
is the rejected nested ID/body and paired sender/receiver pose/state at the observed mismatch;
no new acquisition or physical experiment is requested or performed here.

Evidence: `local/stage4b46/d1.txt`09AB0C10 and producer assembly; `d2.txt`088D64E0
(VFPU decompilation limit); `local/stage4b43/native-4b44.txt`1002A2194,
`native-4b44b.txt`1002A8590; `local/stage4b48/native-f5.txt`1002A8910/1002A8868;
`local/stage4d1/native.txt`central copier and1002A847C; `psp.txt`event9 and09AB0F60;
`local/stage4b46/d3.txt`09AB0FF8. Predicate native instructions are at
`local/stage3a/disassembly.txt:910026`; PSP table/instructions were read through existing ModKit
from the established US ELF. Existing source reviewed: `mhnet/src/lobby_codec.cpp:520` and
`mhnet/tests/hall_codec_tests.cpp`movement fixtures. Previous Stage4D.2A documentation is preserved.


## 12. One-byte6402 candidate identification

**Result:** native nested subtype20 (`0x14`) is the unique matching broadcast among the traced
original one-byte producer paths, and a **strong inference** for the frequent77-byte rejections.
The exact rejected runtime subtype is **not byte-confirmed**: neither sampled text log exposes
its nested type, and PID37835 outgoing fidelity failed. This section resolves the earlier unknown
purpose of20 through original state logic; it does not enable a schema or change that evidence limit.

### Complete bounded candidate enumeration

The existing central native producer1002293A0 initializes X length21 decimal (`0x15`). Its
0–22 jump table at100229804 has exactly three slots that retain that length without writing
an application argument:14,20,21. Subtype23 takes the out-of-range default and is separately
accepted by the native receiver's0–23 dispatch. The producer also permits other out-of-range
numbers mechanically, but the inspected receiver ignores numbers above23; these are not
established additional game messages. No other recovered in-range producer case yields this size.

All four candidates have **X=LE32 type + alias16 + one unwritten residue byte**. They are77-byte
native single-record D+X datagrams (4+30+20+2+21). The residue is not a meaningful boolean,
angle or readiness byte: these branches do not copy the supplied argument and their receiving
branches do not read that residue. PSP producer0889D8A8 has an explicit14 case with X length13
(12-byte X header plus residue); its recovered0–18 dispatch has no20/21/23 semantic counterpart.
Above-range/default emissions must not be confused with supported PSP game behavior.

| Subtype | Producer/caller and destination | Receiver / exact bounded effect | PSP counterpart | MHNet status |
|---|---|---|---|---|
| 14 (`0x0E`) | Central producers0889D8A8/1002293A0; PSP09A6DED0 and09A7D698 slot/state-request paths; native10022079C after remote-player setup,10023127C after player+1590 countdown | PSP event9→09AB1378; native dispatch10022AF94→1002A8910. Local hunter replies15 to requester; request contains no pose | Verified request and reply machinery; PSP59/native77 bytes | Supported6402/6404 type14; matching valid broadcasts translate, not unsupported by default |
| 20 (`0x14`) | Native LobbyNet auxiliary update100229870, call100229B10; destination null, so6402 broadcast. In Lobi status1: obtain match roster via1004570DC; count>1 emits20, count<=1 changes Lobi status to6 instead | Native dispatch10022B0F8. Check Lobi status/login. Initial status outside1/6 takes the19 broadcast/flag0 response path. For status1/6, isLogin true returns; otherwise a fresh status10 check is required for19 directed/flag1 response (status may change between calls). No direct status4, pose/heading or quest-member store | No case in PSP0–18 game dispatcher or producer table | Unsupported; strong candidate for rejected77-byte6402 |
| 21 (`0x15`) | Native receiver of19, call10022B0E8: sender identity passed explicitly, so6404 directed. Sent for the recovered nonzero19 flag / eligible Lobi state / login path; also sets local Lobi status6 | Native dispatch10022B15C: `setStatus(4)` then return. No residue read and no hunter rotation/state-field update | None recovered | Unsupported; same native size but known emission is6404, not6402 |
| 23 (`0x17`) | Native LobbyNet update100228AF8, call100228E18: explicit remote identity, so6404 directed. Per-entry timer and roster-ack-index relationship gate it; local-self branch acts locally instead | Native dispatch10022B1BC: LobbyNet+2108=1. Same failure/control marker used by error paths; not a pose update. Complete UI consequences remain unresolved | None recovered | Unsupported; cannot call it harmless, but known emission does not match6402 |

This accounts for legitimate one-byte-shape native cases accepted by the recovered dispatcher.
It is not a blanket compatibility classification of arbitrary header/body forgeries or every
possible higher-level producer bypassing1002293A0.

### Native20 purpose, calling conditions and frequency

The caller is the original **Lobi integration state machine**, not hunter movement or quest
membership maintenance. Native LobbyNet update calls100229870 at1002291D0. That helper calls
1003DF100 (`LobiViewController getStatus`); its state1 branch at1002299C4 reads the match roster
and either moves to status6 or broadcasts20 at100229AF8–100229B10. No subtype20-specific
countdown or acknowledgment-backoff occurs along this branch: it can repeat on each eligible
update while that Lobi status persists. The central sender still requires its original active
network/status gates; this is not a promise that every update sends a socket datagram.

Selector strings were checked from the existing Mach-O's selector references rather than trusting
misleading cached objc-message comments:100699A50=`getInstance`,10069A1C8=`getStatus`,
10069A1C0=`setStatus:`,10069A1F8=`isLogin`. Wrappers1003DF100/1003DF0BC/1003DF2C0 reach those
methods on the `LobiViewController` instance. This establishes auxiliary Lobi status/login/peer
negotiation. A complete product/UI protocol name for every status is not recovered and is not
invented from the numbers.19 carries richer Lobi data; this investigation does not reverse that
entire structure or propose forwarding it to PSP.

A PSP cannot return the native19/21 Lobi negotiation through its recovered dispatcher. **Inference:**
Lobi status1 can therefore keep generating20 throughout the mixed hall session. That predicts
frequent77-byte6402 rejection before and during quest posting and is consistent with continued
movement/gestures/behavior and sustained quest membership. It does not prove runtime Lobi
status1 or identify every logged sample without payload/state evidence.

For14, the captured hall reference establishes initial request/reply exchange; a later native
retry path decrements player+1590 and resets it to300 before requesting14 from a particular peer.
The latter is directed6404. Its initial broadcast is event-driven after slot/player setup.
For21, emission is incoming19-driven; no separate periodic sender was found in the cached direct
calls.23 is timer/ack-state driven with an explicit recipient; its complete timing contract is
outside this identification. Log sampling frequency is not the native producer's scheduling rate.

### Consequences for facing, behavior and departure

14 can indirectly affect visible facing: it requests supported15, whose consumer directly applies
heading/pose. A valid14 is already codec-supported. Native20/21 branches operate on Lobi status
and richer Lobi responses, not player position, angle, motion, ready flags,6706 counts or departure
roster indices.23 sets a shared error/control flag and might affect subsequent game flow, but it
is neither an angle update nor a matching broadcast from the known caller. No candidate justifies
changing heading conversion, quest timers, readiness authority or the accepted heartbeat policy.

**Runtime attribution boundary:** for a valid record emitted through the traced central broadcast
path,14 is supported and20 is the remaining unsupported one-byte broadcast candidate. This makes
20 a substantially stronger explanation than a generic unknown X subtype. Nevertheless, sampled
status21/length77 alone cannot rule out malformed/other construction paths or show which nested
ID the rejected record actually contained. The missing datum is the original native record's
LE32 nested type at **datagram offset56–59 decimal** (record+52), with its header/D/X boundaries;
Lobi status alongside it would corroborate the repeated-send condition. One intact existing raw
record is enough to discriminate; no new capture is requested or run here.

Evidence: native producer table100229804; receiver table10022B40C (slots14/20/21/23 mapped to
10022AF94/10022B0F8/10022B15C/10022B1BC), in existing `local/ios/MH Unite`;
`local/stage3a/disassembly.txt`100229870–100229B14,10022B0A8–10022B164,
100228DC8–100228E3C,100220790–10022079C and100231254–10023127C.
PSP switch: existing MPA.3 resident cache,0889D8A8 jump table08931FBC; cached
`local/stage4d1/psp.txt`0889B1A4 and producer case14. Source review of `lobby_codec.cpp`
confirms14 admission and20/21/23 rejection. Existing observations remain in
`STAGE4D1_3_PHYSICAL_ACCEPTANCE.md`. Only this documentation was updated; Stage4D.2A and
facing-audit work remain preserved, with no production change, build, new tooling, extraction,
debugger, experiment, IPA, commit or push.


## 13. Stage4D.1.4 — orientation lifecycle and proposed correction

**Confirmed compatibility gap: subtype9 target-pose delivery is unsupported.** This is a
stronger orientation dependency than native Lobi20. The operator's particular facing mismatch
is still not causally verified. No heading predicate, codec or production behavior is changed.

### Local target, current heading and turn progression

Native10028C0CC computes local target heading by adding the camera angle returned by10000C3C4
to player+598, maskingFFFF. Native local-motion paths at1002A65A8/1002A65F4 store that result
in target+420; nonlocal branches can retain the supplied target. Current rendered heading is
player+2E4 (u32 storage, low16 used); target is+420 (u16). State transitions can also copy current
back to target (1002A3038), or commit target to current (1002A312C). Thus current and target are
not interchangeable even when the same uint16 wire representation can hold either.

PSP current+1F4 (u32, low16) and target+320 (u16) follow the same distinction. Resident turning
code088D6C20 onward computes `(target-current)&FFFF`, chooses sign from bit15 and masks updated
current toFFFF. Native10028BD7C onward performs the corresponding modular subtraction/sign-bit
choice. Both snap within the selected step or advance toward target on the short modular arc.
This establishes **modulo65536 angle codes**, not a need to byte-swap or negate across platforms.
An angular full-cycle interpretation is consistent with the wrap and half-range test, but exact
cardinal world-axis directions / positive-yaw handedness are not independently established here.
The full PSP camera-plus-input producer path has not been paired with native10028C0CC; no claim
of complete angular-frame calibration is made.

A demonstrated original behavioral difference: PSP's inspected turning path selects stepFA4
(4004) or5B0 (1456) for a guarded category1/motion26–29 branch; native's inspected path uses71C
(1820). Native and PSP have further state guards and local update cadence differences, so these
are not universal degrees-per-second measurements. They can explain transient convergence-rate
variation in principle; do not repair it by changing original game timers or turn predicates.

### Pose paths and exact field ownership

| Path | PSP | Native | Heading source and application |
|---|---|---|---|
| Event-driven target pose9 | Producer09AB08E8 / consumer09AB0A28 | Producer1002A7388 / consumer1002A847C | Serialize target+320/+420; receiver always stores target, unlike10 |
| Periodic movement10 | 09AB0B58 /09AB0C10 | 1002A2194 /1002A8590 | Serialize current+1F4/+2E4; receiver target-angle write gated by state0/motion15–27 except17 |
| State request14 | Existing slot/spawn/retry paths | Existing slot/spawn/retry paths | No angle; invokes15 producer |
| State reply15 | 09AB1378 /09AB1290 | 1002A8910 /1002A8868 | Serialize target angle; receiver directly sets current and target pose/angle |

Subtype9 has the same16-byte slot offsets as15: X/Z f32 LE at00/04, target-angle u16 LE at08,
area/seat byte0A in selected states, category/motion0B/0C, real bit0 flag0D, unwritten0E–0F.
Its0A byte is not read by the inspected9 consumers; producer does not initialize it on every
branch. It must not be assigned identity/index semantics or used to establish orientation.
Some nonzero-state native producer branches truncate X/Z to integer-valued floats; state0 uses
current or target coordinates according to motion (motion15 uses target position,17 seat state).
Those are game-owned choices; the adapter must preserve the actual transmitted values.

Both9 consumers set target angle unconditionally, but copy it to current immediately only when
existing player X and Y are both zero (PSP+200/+204, native+2F0/+2F4); that condition is **not**
a verified “stopped moving” check. They set target X/Z, apply flag0D (PSP+10F8/native+1594 bit0),
start10-step positional interpolation and dispatch state/motion as needed. Type10 uses20-step
position interpolation and ignores0D. Type15 sets current/target pose and a10-update state timer.
The distinction is real and rules out treating9 as merely another periodic10.

Native9 calls at1002A677C and1002A6A90 pass null destination and forced-send argument1 after
interaction/state-control branches, producing6402 broadcast. PSP's cached caller/body mapping
identifies the paired09AB08E8 constructor, with the same target-angle and flag source. Other
state/virtual callers are not fully enumerated. These paths establish an event-driven pose update;
they do not establish that every stop/turn-in-place/gesture invokes9. Ordinary gesture/state
synchronization observed physically remains valid, but is not evidence that all pose updates
are delivered. Local-state changes, target turning and periodic current-angle broadcasts can
therefore disagree at a particular frame even with matching movement coordinates.

### Current MHNet audit

Both the nested codec and native outbound policy admit6402/10,6402/14,6404/14 and6404/15.
The supported15 response is **not suppressed** by current eligibility. Native translation must
still pass source/recipient membership, outer/nested destination agreement, generation/lifetime,
shape and finite-coordinate checks. There is no proof a particular failed-facing moment had a
missing14 or15 response; available console logs do not expose those state values.

Subtype9 is rejected in both codec directions, and native outbound eligibility also excludes it.
It uses74 PSP /92 native bytes, not the77-byte Lobi-candidate shape. Current10 codec preserves
00–09,0B,0C exactly and only zeroes the verified unwritten bytes; no rotation-field or motion-byte
relocation bug was found. Treating9 as10 would lose real flag0D and still retain the wrong semantic
heading-update behavior. Treating its16-byte size as proof of full equivalence is also insufficient;
the paired original producers and consumers supply the actual structural/behavioral evidence.

### Smallest evidence-supported proposal, before implementation

Extend the existing D/X schema and copy rules for **verified broadcast6402 subtype9**, reusing
I/D conversion and finite X/Z checks. Preserve target-angle00–09, category/motion0B/0C and the
real flag0D; canonicalize unread residue0A and0E–0F, unless a demonstrated additional consumer
requires0A. Enable the matching exact variant in native outbound eligibility. Retain all identity,
routing, transactional, length, generation and lifetime checks; no new serializer or heading
scale conversion is needed. Add producer-shaped two-direction fixtures and policy/transport
coverage in the existing infrastructure when implementation is authorized.

This restores an established omitted target-pose path; it is **not a verified cure for the specific
physical symptom**. Do not modify type10's original heading predicate, inject repeated14 requests,
change turn rates, enable Lobi traffic or claim all stop/gesture cases are covered. A physical
orientation acceptance result is still absent. Exact cross-platform camera/world handedness,
full turn-in-place/stop caller closure and live current-versus-target values at the mismatch
remain unresolved; no additional experiment is initiated here.

Evidence: native cached disassembly10028C0CC,10028BD10–10028BE88,1002A3038/1002A312C,
1002A7388–1002A74A0,1002A847C–1002A858C and the two callsites above; PSP existing ModKit
reads of mapped `local/mpa3/overlays/slot1_052BA1E8.bin`09AB08E8–09AB0B58 and resident
ELF088D6BD0–088D6CC0. Cached MPA.3 function mappings supply their bounds. Earlier10/15
exports and codec source references remain in section11. Existing documentation changes for
Stage4D.2A, facing and Lobi identification are preserved. Only documentation changed; no new
tooling, debugger, acquisition, physical experiment, extraction, build, IPA, commit or push.


## 14. Stage4D.1.4 implementation — offline PASS, physical review completed

The proposal in section13 is implemented for **broadcast6402/subtype9 only**. Existing D/X
conversion now accepts its16-byte pose slot in both directions, checks finite X/Z, preserves
payload00–09 (position/target heading),0B/0C (state/motion), and the real flag0D. Unread0A and
unwritten0E–0F are zeroed. Native outbound policy admits exactly this existing58-byte native
body variant. No new serializer or opaque forwarding is introduced;6404/9 and Lobi20 remain
unsupported. Existing10 and14/15 behavior is unchanged.

Identity/recipient validation, schema bounds, atomic mixed-record handling, generation/lifetime
and final send permits remain unchanged. No original turning, predicate, interpolation or
watchdog changes; configuration remains compatible. Packaged runtime is
`4D.1.4-hunter-target-pose-1`. This restores the established
missing target-pose path, without claiming the physical facing symptom is resolved.

New fixtures verify both directions, flags0/1, nontrivial target headingAB34, state6/motion15,
residue canonicalization, NaN rejection on both axes, malformed lengths, nested/outer identity
mismatch, wrong destination/carrier and unsupported20. Send tests verify exact PSP bytes and
flag retention at the mocked socket, broadcast fan-out, every truncation, unsupported mixed
batches and send revocation after UDP closure. Existing movement/response tests remain active.

Verification:19/19 relevant codec/registry/transport/presence/adapter/integration suites PASS;
4/4 hall-codec/send/owner/bridge suites ASan+UBSan PASS; `git diff --check` PASS.
Evidence and exact source hashes: `local/stage4d1/target-pose/verification.json` and neighboring
build/test logs. No historical research or physical tests were rerun. No debugger, new tooling,
physical experiment, IPA, commit or push. Report these changes/results before packaging.


## 15. Stage4D.1.4 limited physical acceptance and deferred visual limitation

Operator observation: facing is consistent during sufficiently large movements. Small movements
combined with large heading changes can leave remote orientation inconsistent. This remaining
issue is **low-priority, visual and deferred**. Retain the verified subtype9 compatibility
correction; do not investigate or modify movement thresholds, interpolation, original heading
predicates or turning rates further. This is limited physical acceptance, not complete orientation
accuracy or proof that subtype9 cured every case. Development focus returns to **Stage4D.2 quest
readiness and departure**, using the established section10 dependency order.

Reviewed existing console `local/stage4d1/ppsspp-mhnet-target-pose-20261204-203433.txt`:
1986 iPad receives on10000, comprising960×186 bytes,595×74,417×24,5×218,4×206,2×119,
and one each59/216/35. First/last receives35:16.483→41:55.783 span399.300s (6m39s).
The595 74-byte records are compatible with several supported pose types; their size does not
prove subtype9 identity or its count. No per-packet payload decoding is claimed.

At41:55.846 PSP `sceNetAdhocctlDisconnect` returns00000000 with successful disconnect callback;
server records PSP group leave, then native group leave42:55.488. Server shutdown43:45.931 and
`Leaving main` close the console normally. No networking error indicator was found in this
console review. A startup missing `/font/zh_gb.pgf` warning is unrelated to subtype9 evidence.
Matched native evidence is now available: `/Users/kolynlin/Downloads/mhnet-native-20261205T013444Z-37908.log`,
runtime `4D.1.4-hunter-target-pose-1`. Final accounting reconciles15087 dequeued =1986 translated
+12686 rejected +415 stale-peer discards;15088 accepted queue entries =15087 popped +1 flushed.
All1986 translations were submitted, with zero eligibility/routing/expiry suppression;
1986 socket attempts succeeded, zero socket failures, and1986 PSP receives match in aggregate.
This establishes aggregate delivery, not individual subtype9 transmissions. Sampled6402 records
and74-byte PSP lengths do not distinguish9/10/15; subtype9-specific activity remains unverified.
Incoming2002 bridge results =1992 deliveries +10 bridge rejections; their individual causes are
not exposed here. Presence ends at193 refreshes,19 retentions, zero expirations. Stale-peer
counts begin after the peer roster drops to1 at1999336566.979, consistent with PSP's voluntary
exit approximately59s before native matchEnd; they are not evidence of active-session expiry.
Final owner cleanup is graceful=1, forced=0, uncertain=0, outstanding=0; queues drain to0.
Frequent77-byte6402/status21 rejections persist; stable membership and this review do not
establish their necessity. Both optional diagnostic writers report write failure (fidelity line75,
hunter line2918), so binary/JSONL evidence cannot establish packet-specific pose activity.
The text logs do not expose the filesystem failure cause; no new diagnostic tooling is warranted.

Disposition: **limited physical acceptance; remaining visual discrepancy deferred; no networking
regression identified in the matched logs**. Retain the structurally verified subtype9 correction.
Existing offline19-suite and4-suite sanitizer PASS results remain unchanged. Development returns
to Stage4D.2. No new experiment, tooling, tests, build, IPA, production change, commit or push.

### Departure observation — Stage4D.2 remains OPEN

The operator reports a PSP quest departure attempt displaying **“A communications error has
occurred”** in this session. This is a game/UI observation, not an error string independently
recovered from the console, and its exact timestamp/packet cause is unestablished. Aggregate
successful socket sends and later graceful disconnect do not establish departure success or
exclude a game-level transition failure. Readiness, departure, loading and gameplay remain
unaccepted. Track this separately in Stage4D.2; no causal attribution to subtype9, Lobi traffic,
PDP or PTP is justified by this review. See `STAGE4D1_4_PHYSICAL_ACCEPTANCE.md`.
