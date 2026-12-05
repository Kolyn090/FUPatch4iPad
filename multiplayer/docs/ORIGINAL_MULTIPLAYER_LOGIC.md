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
(Superseded by section 17: all except 6705 are now implemented for two hunters.)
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


## 10. Stage4D.2A — readiness and departure investigation

Checkpoint verified clean before this investigation: branch `experimental/ppsspp-multiplayer`,
HEAD `27b03da` (`docs(mhnet): consolidate research and sustained membership acceptance`). All
seven approved commits are present. Only this reference is updated. Heartbeat acceptance is
retained without reopening its implementation. This section supersedes earlier incomplete
670x associations in sections7–8 where specifically resolved below.

### Established state machine and its boundary

```mermaid
flowchart TD
    Q["Quest member: status 3"] -->|"6701 flag 1 / success"| R["Ready: status 4"]
    R -->|"6701 flag 0 / success"| Q
    R -->|"host start validation"| S["Select ready participants"]
    S -->|"6702; await 6703; prune failures"| I["Assign compact indices"]
    I -->|"repeat 6704; read matching"| D["Departure descriptor: status 5"]
    D -->|"QuestNet initialization"| N["Indexed gameplay connections"]
    N -.->|"loading / area-entry barrier unresolved"| A["Quest area"]
```

Solid edges describe established code operations, not physical cross-platform acceptance.
The native upper chain and resident PSP selection/distribution functions are verified; complete
PSP overlay/UI equivalence and the dotted edge are not. “Ready” here is original `IN_MATCH`,
not a renamed gameplay transport peer state. Low-level room state is another variable.

### Transition, owner and participant responsibilities

| Transition | Responsible functions / state | Communication and condition | Evidence level |
|---|---|---|---|
| Set ready | Native10022C8CC→10000FF6C(1), worker1000101E8; PSP request worker088B1AE0 | Member6701/01 carries BE16 room token plus ready flag; host validates membership, stores native participant+E7, returns6701/02 and publishes count | V native wrapper and PSP producer/caller, host receiver |
| Cancel ready | Native10022CA78→10000FF6C(0); callback10022CACC | Same6701 operation with flag0; success returns hunter status3, restores advertised owner and resends6101. This is not a proved6705 operation | V native instructions |
| Commit ready status | Native callback10022C954 | Success sets status4 and resends6101; busy bit800 cleared, result stored+2100/+2104. Request requires status3 at+187C | V |
| Publish ready count | PSP088B21D0 /088B22AC; native100010768 /100010A24 | 6706 broadcasts count of valid quest participants whose ready flag is nonzero. Member accepts only current owner and raises event3. Store PSP09A29AE8/native100756F2C | V both consumers/native count getter100010708 |
| Authorize host start | Native10022CC28→1000100A0→worker1000110E0 | Require hostFlag1 and status4; busy bit2000. Low-level check100011874 confirms the local participant ready flag; errors include not-host8004, not-ready8033, already-start8031 | V native |
| Select candidates | Native worker phases0–1; PSP088B2BC0 /088B2C20 | Initial6708 broadcast; enumerate valid quest participant table. Nonready remotes get6707. Ready entries enter temporary start roster; local entry acknowledged locally, remotes receive6702 | V native, PSP selected instructions/calls |
| Start notification / acknowledgment | PSP088B2300 /088B2424, ack088B24E4 /088B23E8; native100010AA0 /100010BE8, ack100010C9C /100010B28 | 6702 carries BE16 room token; receiver requires room state2, current-owner sender, matching token and entered-matching flag. Valid request sends6703 and event1. Host marks matching temporary entry+E7 on acknowledgment via100010B80 | V |
| Exclude/cancel a participant | PSP088B25B4 /088B269C; native100010D14 /100010D9C | 6707 carries the same token; current owner + matching token leads to low-level state4/event14. Used for initially nonready peers and start candidates that never acknowledge | V |
| Prune / assign indices | Native worker phase3; PSP088B2ED4 | Keep acknowledged entries, preserve iteration order, assign dense sequential indices. Native strideEC/index+E6/ack+E7; PSP strideC8/index+C4/ack+C5 | V |
| Distribute indexed roster | Native phase4,100010F0C /100010FFC; PSP088B2FFC,088B2854 /088B29A4 | 6704 has recipient-specific local index, participant count, then explicit index/I/D/B records. Local host installs the same roster without loopback. Member sets native arrival latch1007558C7 | V |
| Read roster / commit departure state | Native10022CE28→10001013C→100011700; callback10022CEAC | Member waits for arrival latch; host read path can complete locally.10001018C copies descriptor to LobbyNet+10C0; callback sets hunter status5 and resends6101 | V native; PSP read initializer088B31F8 corroborates role split/timer |
| Initialize QuestNet | Native call1002036E4→1002C1014→100007D44; PSP088AB068→088A9914 | Uses the supplied descriptor's count/local index and identities, not hall visual slots or PRO discovery order | V; complete UI-to-call sequencing U |
| Loading and first area | StageManager/QuestNet caller context surrounds native1002036E4 | Setup is reached in stage initialization, but exact “all loaded” notification, failure path and area-entry predicate are not established | U beyond the setup boundary |

**Important host rule:** the recovered code does not require every hall/quest participant to be
ready. It selects ready entries and excludes others. A future MHNet adapter must not introduce
an all-members-ready gate, sort the roster, fabricate acknowledgments or include unacknowledged
members. The exact UI policy for offering the departure command remains separate.

### Timers and bounded settlement

- Host start worker1000110E0 initializes retry budget3. It sends6702 to selected remotes and
  waits on per-entry acknowledgment flags; a60-update counter governs resend rounds. After the
  bounded wait/retries it prunes missing acknowledgments rather than inventing success for them.
  PSP088B2C20/088B2D74 corroborate60-count initialization and resend calls.
- After pruning, the host distributes6704 with a5-update delay and a3-count distribution budget.
  PSP088B2ED4/088B30CC corroborate those constants and return to distribution phase4. This is
  timed repetition, not evidence of a dedicated6704 application acknowledgment.
- Native read worker100011700 waits for1007558C7 on a member; a150-update budget can fail with
  8034 (matching cancellation). PSP088B31F8 initializes the same0x96 count for the member path;
  the host branch advances immediately. Do not interpret these counts as measured seconds.
- Header transaction/repeat machinery remains separate:6701 has kind1/2 and repeat5;6702/6703
  repeat5;6704/6706 repeat0;6707/6708 repeat2 (corrected in section 17 from the native descriptor table). Response matching still needs the existing transaction
  history. No timer extension or substitute response is justified.

### Roster identity and state requirements

The authoritative selection starts from the original quest table, not platform GameKit/PRO order.
Native ready flags occupy entries at1007566B8 with stride130; temporary selected/acknowledged
records start100756B7C with strideEC. Distributed local-index/count output is100756F30/+1,
records+4. Native owner comparison100015220 and token comparison100015550 protect transition
consumers. The latter compares the transmitted u16 to100755CD4. Unknown identity, wrong owner,
wrong token, duplicate/out-of-range index, impossible local index/count and inconsistent source
must not be converted into successful state transitions by MHNet.

Reuse existing I/D/B conversion for6704, but its leading local index and per-record indices need
new bounded validation; ordinary6605 roster support is not equivalent. Four indexed entries are
774 PSP /910 native body bytes and exceed the existing768 cap. A two-hunter subset can fit;
any later cap change needs independent scope/validation. Original parser permissiveness is not
permission for opaque forwarding. No complete6705 request producer/role was recovered here;
it must not be enabled merely because its name resembles cancellation.6708's observed effect is
room-cache removal for a departing sender (100010E8C), not proof that it is a loading acknowledgment.

### PDP and PTP: established ordering, not an assumed transport choice

All examined670x constructors use the existing lobby sender, so readiness, selection, start/ack,
exclusion and indexed-roster distribution run over **PDP logical10000**. No PTP call is required
by those inspected resident matching workers. That bounded negative finding does not exclude
other uninspected overlay traffic during loading.

After the descriptor is available, gameplay initialization stores count/local index/identities
at PSP09A1D710+22/+23/+24 and native10074C9C0 with the same hexadecimal offsets. Peer-role setup
PSP088A73B8 / native100008EB8 gives self state6, lower indices connector1, higher indices
listener4. PSP088A748C uses PTP wrappers for indexed connections: remote20000+local index for
connectors and local20000+peer index for listeners. Native controller100008EB8 performs the
corresponding native stream operations; this is later than lobby670x settlement, not its carrier.
Gameplay datagrams use PDP20001 (PSP088A79E4→088AAFA4; native100008270).

The gameplay initial readiness exchange is distinct again: PSP088A93A4 periodically queues
category1 command1 through088A868C, tracks per-index readiness/participant bits and has bounded
failure progression. Receiver088A874C responds and updates participant state. Native matching
control effects are retained in the earlier gameplay report. This proves an initial network
barrier exists; it does **not** prove command1 means “quest assets finished loading” or identifies
which final upper condition admits the first area. Keep those semantic claims unresolved.

FreedomUniteRecomp's existing `host/adhoc.c` PDP/PTP implementations and `host/net/` opaque
transport remain useful API/backend references; no explicit game-level departure translator is
present. The current private MPA.5R harness executes appenders, not these stateful workers. It
cannot settle departure by providing bytes without original owner/token/transaction state.

### Minimum changes, ordered by dependency — proposal only

1. **Bound readiness:** add proved6701 request (u16 token/u8 flag),6706 ready count and eligibility
   for supported6701 result; preserve game-owned responses. Cover ready/cancel-ready in both roles.
   Review already-supported6101 status4/5 against compatibility presence, whose credit currently
   accepts only2/3; do not simply expand credit without transition/lifetime evidence.
2. **Bound departure selection:** add6702(token), admit existing6703 ack, add6707(token) and admit
   existing6708 with proved routing/state rules. Keep cancellation, wrong-token/owner and missing-ack
   cases in the same increment. Do not enable unrelated6705 or X payloads.
3. **Indexed roster:** add6704 using existing I/D/B codecs and strict count/index/authority checks;
   preserve host-selected order and recipient local index atomically through the upper descriptor.
   Limit initial scope to two hunters; no universal index permutation or four-member promise.
4. **Gameplay backend and boundary:** reuse portable PDP/PTP ownership/permit/state machinery,
   but implement the missing native stream selector/backend integration and validated gameplay
   session mapping before enabling20001. A lobby departure codec alone cannot satisfy the actual
   game connection initializer. Do not remove all transport/schema gates together.
5. **Close the remaining loading edge before claiming synchronized quest entry:** trace existing
   upper callers of the descriptor/QuestNet setup and the per-index initial network barrier to
   the exact first-area predicate on both platforms. Only then define the minimum proved gameplay
   control/schema subset. Combat and result/reward support are not implied by entering an area.

Steps1–3 are a coherent lobby-transition subset, not a completed quest-entry implementation plan.
The minimum *complete* synchronized-entry patch set remains conditional on step5 and native
stream ABI evidence. Offline byte fixtures alone cannot establish loading or physical acceptance.

### Exact evidence and remaining uncertainties

- Native existing disassembly `local/stage3a/disassembly.txt`:10022C8CC/10022CA78 (ready/cancel),
  10022CC28/10022CE28 (start/read),10022CEAC–10022CF9C (descriptor/status5),
  1000110E0–1000116B8 (host worker; state/timer/index stores checked against instructions),
  100011700–100011870 (read worker),100011874 (local ready test),100010B80 (ack flag),
  1002036C0–1002036E4 (LobbyNet+10C0 to QuestNet).
- Existing `local/stage3d/lobby-native-receivers.txt` and `lobby-psp-receivers.txt` establish paired
  670x consumers. MPA.3 resident direct-call cache locates the PSP phase functions above.
- A targeted read through installed ModKit `Code` decoded only those resident PSP ranges from
  existing `local/psp/EBOOT.ELF`; SHA-256 matched
  `106f796cb72e5c092a70c0a505839b5a55205c9ccb1cdd54db231f76e2a5b12e`.
  No new analyzer, extraction, file generation or whole-program static pass was used.
- PSP gameplay barrier: `local/stage3d/participant-psp-decomp2.txt`088A93A4 and
  `participant-psp-decomp4.txt`088A874C. Transport order/index evidence also remains in
  `analysis/protocol/PARTICIPANT_ORDERING.md` and `GAMEPLAY_COMPATIBILITY.md`.

Full PSP upper overlay readiness/loading calls, final first-area gate, exact linkage of each
loading asset milestone to network readiness, every native stream-selector ABI/lifetime rule,
and the broader6705 transaction purpose remain unresolved. No complete end-to-end departure
verification or runtime result is claimed. MPA.5 remains suspended. No production changes,
new framework, debugger, live experiment, builds, IPA, commit or push occurred.

**Continuation:** the native first-area gate and the native stream-selector ABI/lifetime are
resolved in [section 16](#16-stage4d2a-continuation--questnet-setup-to-first-quest-area). The PSP
overlay counterpart of the gate is still unresolved.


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


## 16. Stage4D.2A continuation — QuestNet setup to first quest area

Scope: the transition after the indexed 6704 roster has been read (status 5) up to the first
quest area. The 670x negotiation in section 10 is not repeated. Sources are the existing cached
native disassembly `local/stage3a/disassembly.txt` with `metadata.json` selector names, cached
PSP decompilations `local/stage3d/participant-psp-decomp2.txt` and `lobby-psp-receivers.txt`,
and the existing transport design in [TRANSPORT_ADAPTATION.md](TRANSPORT_ADAPTATION.md). No new
extraction, analysis framework, debugger, build or runtime experiment was used. Labels: **V**
verified from instructions, **I** inferred, **U** unresolved.

```mermaid
flowchart TD
    D["6704 read, status 5"] --> Q["QuestNet init 1002C1014"]
    Q --> C["Per-peer PTP connect / listen (Tcp* methods)"]
    C -->|"all peers settled: connected or dropped"| P["Open PDP 20001"]
    P --> R["Command 1 readiness exchange"]
    R -->|"all answered, or 15.0 deadline drops the rest"| N["Controller state 4, QuestNet+0xF = 1"]
    N --> L["prepareQuest: command 2 (0x3C), quest/stage load"]
    L --> E["command 3, resume game-record delivery"]
    E --> B{"Area barrier 100203E64"}
    B -->|"every participant counted, or 1800 updates"| F["Fade in: first quest area"]
```

### QuestNet initialization (V native, V PSP constants)

- Native game task 1002036C0 passes LobbyNet+0x10C0 (the 6704 descriptor: local index at +0,
  count at +1, 0xEC-stride identities) to `QuestNet` singleton init 1002C1014 (source module
  `quest_net.cpp`). It builds the compact config and calls 100007D44, then sets QuestNet+0xE local
  index, +0xF ready=0, +0x178 failure latch=0 and +0x17C/+0x17D active/mode.
- Config constants are equal on both platforms except one: 0.05, 1000, inactivity +0x4C
  (native 60.0, PSP 20.0), connection/readiness deadline +0x50 = **15.0**, +0x54 = 60.0. Native
  stores +0x50 at controller+0x134. PSP 088AB068 writes 0x41A00000/0x41700000/0x42700000.
- Config callbacks (native): data 1002C1118 at +0x140, peer-departure (status 5) 1002C1260 at
  +0x150 setting QuestNet+0x17B bit, peer-failure (status 6) 1002C1278 at +0x160 setting
  QuestNet+0x179 and +0x17A bits. PSP equivalents 088AB35C, 088AB490, 088AB4B0.
- Per-frame tick 1002C12F4 runs only while System+0x58B19E4 bit 0 (online) and +0x17C are set.
  It sets QuestNet+0xF=1 once controller state is 4 (100008058), and latches +0x178 and tears
  down through 1000098D8 when failure predicate 100008070 reports error 7. That predicate is
  "error words controller+0x120/+0x124/+0x128 nonzero, or the local participant status is 6".
  QuestNet+0x17D=1 selects a tick without game-record delivery (100007CE0); 0 selects the full
  pump 100007CBC→100008B34, which parses records (100009B9C) and calls the data callback.

### Native stream selector and ABI (V)

Native PTP wrappers (open 100217460, connect 1002175D0, listen 1002176E8, accept 100217848,
close 100217AD4, recv 1002179B0, send 100217A50, PDP open 100217B60) choose a backend by global
0x100742910. Value 1 calls the GameCenter facade 10035F1xx–10035F2xx. Every function of the other
backend (100351600–1003516A0) is a stub returning 0, so **the seven ObjC `Tcp*` methods are the
only live native stream backend**. Facade-to-method mapping and result conversion:

| Method (imp) | Original behavior | Facade result seen by game |
|---|---|---|
| `TcpOpen:port:` 100455DAC | Claims one of 4 slots of 0x14 bytes {u16 port, used, conn, peer[16]}; conn=0; returns slot or -1 | Slot / -1 |
| `TcpConnect:` 100455E00 | -1 unused slot, -2 `matchingFlg` false, -3 empty peer. `receiveCon:` match → conn=0xFF, **1**. Else first call sends a 4-byte `{02,00,port}` request via `sendTCP:playerID:` and returns **0** | 1→0 success, 0→0x80410709 pending, <0→-1 |
| `TcpListen:` 100456070 | Claims a slot with empty peer; returns slot or -1 | Slot / -1 |
| `TcpAccept:sender:port:` 1004560C0 | `receiveCon:` match by port (any peer) → conn=0xFF, writes 16-byte peer and *port = its own listen port, replies `{02,00,port}`, returns **1**; 0 none pending; -1/-2 | The **same slot id** becomes the connection; 0→pending |
| `TcpSend:senddata:sendlen:` 100456228 | Requires matching, used and conn<0; sends `{01,00,port}`+payload reliable to one player; 0 ok | 0 ok, else 0x80410719 |
| `TcpRecv:recvdata:recvlen:` 100456374 | Takes the first queued message whose port and peer match; copies min(len-4, max) and **drops the remainder**; -1 not connected | >0 length; ≤0 (including -1) → WOULD_BLOCK |
| `TcpClose:` 100456018 | Clears slot; when no slot remains used, flushes the TCP queue | 0 |

Native PTP get-status 100217988 is a stub that always reports state 4 with 0x2000 buffer. Recv
maps errors to WOULD_BLOCK. **The native game cannot observe stream closure through status or
recv.** Peer loss is detected only by send failure, per-peer inactivity (+0x130) and controller
deadlines. A replacement must therefore keep the original return contract and must not rely on
the game noticing EOF.

### Indexed connection establishment and PDP 20001 activation (V native)

Controller 100008EB8 keeps 0x20-byte per-peer entries {state, retry time, phase time, identity16,
handle}. Lower indices start connector state 1, higher indices listener state 4, self state 6.

| State | Action | Exit |
|---|---|---|
| 1 connector wait | Wait 1.0 after the last attempt | → 2 |
| 2 open | `open(identity, 20000 + local index)` | ≥0 → 3; <0 → 7 |
| 3 connecting | Deadline phase time + 15.0 (→7). Connect pending: after 10.0 close and → 1 (re-open). Other error: close → 1 | success → 6 |
| 4 listen | `listen(20000 + peer index)` | ≥0 → 5; <0 → 7 |
| 5 accepting | Deadline +15.0 (→7). -1 pending; ≤-2 → 7 | ≥0 → 6 |
| 7 / 8 | Close handle; 8 = closed after failure | settlement |

Both ends therefore use the same logical port, 20000 + the higher participant index, which
matches PSP 088A748C. The controller waits until every peer is in {self, 6, 8}. Then state-6
handles are installed, each state-8 peer gets status 6, and **only then** PDP 20001 is opened
(1000093D8: 100217B60 with 0x4E21). Controller state becomes 3.

### Readiness exchange and failure paths (V both)

- State 3 resends command 1 (`04 00 01 FF`) every 1.0. Responding peers move 1→2. When every
  remote peer has answered, they become 3 and the controller reaches state 4. On the 15.0
  deadline, answered peers become 3 and **unanswered peers become 6** (PSP 088A93A4 lines with
  `param_1+0x9a`; native 100009480–1000096C8). The quest continues with the remaining peers.
- Status 6 (100007FB4) on a remote peer calls `[GameCenterSupport sharedManager] deletePlayer:`
  with its identity, closes its handle and fires the failure callback (QuestNet+0x179/+0x17A).
  In MHNet this reaches the existing `deletePlayer:` hook as a non-timeout removal.
- Status 5 (gameplay command 4) fires the departure callback (QuestNet+0x17B) only.
- Controller-wide failure (QuestNet+0x178) needs a local status 6 or a nonzero error word. Which
  operations write those words, and which UI path shows "A communications error has occurred",
  are **U**.
- With the current MHNet `Tcp*` hooks (open/listen return -1), the iPad drops the PSP peer at
  settlement, while the PSP side times out after 15.0 and drops the iPad. **I:** each side would
  continue alone rather than share an area.

### Loading barrier and first-area predicate (V native, U PSP)

Game task `prepareQuest` (`game_task_*.cpp`, around 1002038EC):

1. Online case 10020390C waits for QuestNet+0xF == 1, sends gameplay command 2 with extra byte
   0x3C (100007D3C→100009758) and sets +0x17D=1, which suspends game-record delivery.
2. The following cases load quest and stage data (Quest, StageManager, FileSys).
3. Case 100203E30 sends command 3 (100007D40→1000097E4), sets +0x17D=0 (records flow again)
   and clears a frame counter.
4. **Barrier 100203E64:** for each participant index below LobbyNet+0x10C1 (count), it counts the
   participant if its QuestNet+0x17A failure bit is set, or if PlayerManager entry i exists and
   either its +0x2DA equals GameSys+0x28 or its +0x15B8 bit 1 is set. When the count equals the
   participant count, the task advances to the fade-in that enters the area. **After 1800 updates
   it advances regardless** (frame counter +0x50, compare 0x708).

Consequences: entry does not require every hunter to be connected (failed peers count as done,
and the 1800-update fallback always proceeds). A *shared* area requires the remote hunter's
PlayerManager entry to be populated and updated by game records delivered through the data
callback. Writers of +0x2DA include 1001EECCC/1001EEF38 next to data-dispatch target 1001EF894,
but their attribution to specific network records is **U**. So are the meanings of GameSys+0x28,
+0x15B8 bit 1 and command byte 0x3C, and the PSP overlay equivalent of this barrier.

### Does status 4/5 need continued 6101 presence credit? (V code, I timing)

The native roster watchdog (100228AF8, deletion 100228EE0, 601 eligible updates) only counts
while the local hunter status is 1–4 and the peer record status is 1–4. MHNet's mirror
(`native_presence.cpp`) applies the same window. MHNet grants credit only for incoming 6101
status 2/3, so status 4 and 5 reports are treated as inactive.

- **Status 4 needs it.** A ready member can wait in status 4 for as long as the host delays the
  start, and the watchdog keeps counting. Without credit (or translation of the original reset
  traffic) a PSP peer in status 4 can be deleted from the native roster after the 601-update
  window. The minimal change is to treat a valid progressing 6101 status 4 like 2/3 for credit,
  within the existing lifetime, sequence and departure rules.
- **Status 5 does not.** The watchdog stops at local status 5, and QuestNet then owns peer
  lifetime through its own deadlines and inactivity. Credit is not needed and should not be
  extended there.

### Minimum complete implementation for two hunters in one area

Established requirements, in dependency order:

1. Section 10 lobby subset: 6701/6706, 6702/6703/6707/6708 and a two-hunter 6704.
2. Status-4 presence credit as above.
3. A real native stream backend behind the seven `Tcp*` hooks: real TCP to the PPSSPP peer at
   20000 + higher index (offset 0), peer chosen from the roster alias → MAC → PRO IPv4, accepted
   connections only from that peer, the exact return contract in the table above, whole-buffer
   send, and stream receive that never drops bytes (the game accumulates records itself; the
   original drop-remainder rule must not be copied). The existing Stage 3D PTP owner design in
   TRANSPORT_ADAPTATION.md already covers ownership, slot reuse and close rules. One slot suffices
   for two hunters.
4. PDP 20001 in both directions, opened by the game after settlement. The 6-byte gameplay frame
   is identical, so no lobby header translation applies. Frames should be validated (total
   6–255, sender index below count, peer identity matches the roster).
5. Continuous gameplay traffic on PTP and 20001, or peers are dropped by the inactivity check
   (PSP 20.0, native 60.0).

Policy decision required before step 4–5: category 2/3 inner record bodies are not proven
equivalent. Entry with visible hunters needs those records to reach PlayerManager; forwarding
them inside validated frames would contradict the "no opaque bodies" rule unless Kolyn approves a
bounded exception. Without them the 1800-update fallback still enters the area, but hunters may
not see each other.

Still unresolved: the PSP overlay `prepareQuest` equivalent and its barrier; the record types
that populate the remote PlayerManager entry; error-word writers and the popup path; clock units
of the float deadlines; PSP connection-phase details beyond the shared config field. No
production change, extraction, build, debugger, experiment, IPA, commit or push occurred.


## 17. Stage4D.2B implementation — lobby readiness and departure (offline PASS)

Implements the section 10 lobby subset and the section 16 status-4 presence rule. Gameplay
PDP 20001, native PTP and unknown gameplay payloads remain disabled.

**Header facts used (V, native descriptor tables 0x1004BE366..0x1004BE3FE, indices 0x1C..0x25,
plus broadcast/unicast selector 0x10000E82C in each constructor):**

| Key / kind | Repeat | Destination | Body |
|---|---|---|---|
| 6701/01 request | 5 | unicast | BE16 room token + u8 ready flag (0 or 1) |
| 6701/02 result | 5 | unicast | header only, game-owned status |
| 6702 start | 5 | unicast | BE16 room token |
| 6703 acknowledgment | 5 | unicast | header only |
| 6704 indexed roster | 0 | unicast | u8 local, u8 count, count × [u8 index, I, D, B] (native 100010F0C) |
| 6706 ready count | 0 | broadcast | u8 count |
| 6707 exclusion | 2 | unicast | BE16 room token |
| 6708 start room-cache removal | 2 | broadcast | header only |

Section 10's "6707 repeat 0" was wrong; the table gives 2.

**Code changes:**

- `lobby_codec.cpp`: new quest-table rows 6701/01, 6702, 6704, 6706 and 6707, gated by the
  existing experimental capability. Tokens and flags are copied unchanged. Validation: exact
  body size, repeat, destination kind and zero request status; ready flag 0/1; ready count ≤ 4.
  6704 reuses the existing I/D/B converters (identity membership, descriptor check, minidata
  conversion) and adds: exactly two entries, indices equal to their position (host order, never
  permuted), local index below count, distinct identities, host (source) present, unicast
  recipient present at exactly the local index, and recipient different from the host. Three
  entries return `unsupported_schema`; four exceed the unchanged 768-byte cap (`too_large`).
- Outbound eligibility (`quest_lobby_record_eligible`): the new rows pass through the same
  header validation; header-only 6701/02 (unicast), 6703 (unicast, status 0) and 6708
  (broadcast, status 0) are admitted with their exact repeat. 6705 stays closed.
- `native_adapter.cpp`: incoming 6101 status 4 now earns compatibility-presence credit like
  2/3, with the existing source incarnation, generation, sequence/transaction anti-replay,
  1000 ms freshness and departure rules. Status 5 still does not.

MHNet adds no timers, retries, acknowledgments, selection or index assignment: the games keep
their own 670x workers, so retry budgets, exclusion of unready peers and index order are the
original behavior on both ends.

**Offline verification:** new `departure_workflow` in `mhnet.hall_codec` (5191 checks total)
covers both directions for host→member (6701/02, 6702, 6704, 6706, 6707, 6708) and member→host
(6701/01 ready and cancel, 6703), outbound eligibility, capability gating, malformed bodies,
wrong repeat/destination/status, 6705 refusal, roster index/order/authority errors, three/four
hunter rejection, truncation, stale identities and stale generation. `mhnet.native_presence`
(54848 checks) adds status-4 credit, replay refusal, status 1/5 non-credit and departure precedence;
the earlier assertion that status 4 earns no credit was updated to the new rule. Full regression
29 tests: 28 PASS plus the pre-existing sandbox skip of `pdp_bridge_loopback`, in both the normal
and ASan/UBSan builds. Changed sources compile for arm64 iOS with `-Wall -Wextra -Werror`
(syntax only; no dylib or IPA built).

**Remaining compatibility gaps:** no physical run yet; 6705 unsupported (no full producer);
three- and four-hunter rosters; the PSP overlay `prepareQuest` barrier; and everything after
status 5 in section 16 (native `Tcp*` backend, PDP 20001, gameplay records). Until those exist,
a successful departure negotiation is expected to end with each side dropping the other at the
QuestNet connection phase (section 16, inferred).


## 18. Stage4D.2C — QuestNet transport assessment (blocked before implementation)

Stage4D.2B is retained unchanged. This stage mapped QuestNet's transport requirements (section
16) onto existing components. No production code was changed: the one piece that would make the
transport useful, carrying gameplay frames, is blocked by an unresolved content interface, and the
remaining missing pieces are new infrastructure that the stage rules say not to build in that case.

### Requirement → existing component

| QuestNet requirement (section 16) | Existing component | Covers it? |
|---|---|---|
| Indexed listener/connector, generation-safe handles, one terminal outcome per operation | `PtpTransport` (Stage 4A.4) via `Session::ptp_open`/listen/connect/accept | **Yes**, state machine and ownership |
| Port 20000 + higher participant index | `reliable_port(index)` (rejects index ≥ 4); explicit caller-supplied indices in `PtpTransport::open/listen` | **Yes** |
| Expected-peer check on accept; peer resolved from roster | `PtpTransport::listen(expected_peer)`, `resolve_transport_ipv4`, `PeerRegistry` | **Yes** |
| Partial writes, whole-buffer acceptance, ordered stream receive | `PtpTransport::send`/`pending_write`/`report_write` (offset-preserving), `incoming`/`receive` | **Yes**, logic only |
| EOF, failure, close, reset; no stale completions on reuse | `PtpTransport::eof`/`transport_failed`/`close`/`reset`, generation tokens | **Yes**, logic only |
| Gameplay frame validation (6..255, vector bit, incomplete tails) | `GameplayDiagnosticFramer` | **Yes** for framing; it grants no forwarding permission |
| Real TCP sockets for the seam | `SimulatedTransportIo` has only the datagram `PdpSocketIo`; stream create/listen/connect/accept return `unsupported_profile` | **No** |
| Native `Tcp*` contract (slots 0–3, 1/0/negative results, same slot after accept, recv ≤0 → WOULD_BLOCK, status stub) | Hooks exist but return the original "not available" values; no adapter state maps slots to `PtpTransport` handles across the game and owner threads | **No** |
| PDP 20001 after settlement | `PdpBridge` binds 20001 but drops inbound; native send hook refuses non-10000 ports | **No**, deliberately |
| PPSSPP-compatible peer transport reference | FreedomUniteRecomp `host/adhoc.c` sends PTP/PDP through its own `net/client.c` hub protocol | API semantics only; **not** wire-compatible with PPSSPP/PRO |

### The blocker: what the transport would carry

- **PDP 20001 carries only category 3.** The datagram constructor (PSP 088A7860, native
  100008270) writes category 3 into byte 1 (`analysis/psp/SERIALIZATION.md`). Category 3 inner
  bodies are unidentified, so no 20001 datagram may be forwarded under the current rules.
- **The PTP stream mixes categories.** Its frames carry category 1 control (commands 1–4, byte-
  exact and verified) together with category 2 and other records routed to separate queues
  (PSP 088A8E3C). MHNet cannot forward the stream as a whole without forwarding unidentified
  bodies.
- **Filtering inside the stream is unverified.** Each frame carries sender index, epoch and BE16
  sequence state checked per sender (PSP 088A7AF0; native 100008634 path). Whether a receiver
  tolerates a removed frame is not established, so dropping category 2 frames could break the
  connection in ways the original game never produces.
- **Category 1 alone does not keep peers.** With only category 1 carried, connections and the
  command-1 readiness exchange could complete (QuestNet+0xF on both sides). After command 3 the
  game expects player records, and per-peer inactivity (PSP 20.0, native 60.0) would then drop
  the peer (inferred). The area barrier would still pass through its 1800-update fallback, with
  each hunter alone.

So a transport built now could at most demonstrate connection setup and readiness before an
expected drop, and it would need two new components (a real stream implementation of the
`SimulatedTransportIo` seam and a cross-thread native slot bridge). Under the stage rule
"report the blocker rather than develop new infrastructure", neither was built.

### What unblocks it (proposed order)

1. **Stage4D.2D, content compatibility (static research).** Identify the category 2/3 record
   families that reach the data callback (native 1002C1118 dispatch values 1–10; PSP 088AB35C)
   and the PlayerManager fields the barrier reads (+0x2DA, +0x15B8 bit 1). Compare their PSP and
   native constructors and consumers for byte compatibility, starting with the records that create
   and update the remote hunter. Use cached exports only.
2. **Then Stage4D.2C implementation, reusing the components above:** a POSIX stream
   `SimulatedTransportIo` next to `PdpSocketIo`, driven by the existing native owner; native
   `Tcp*` hooks backed by `PtpTransport` handles through `Adapter` state (four slots, original
   return values, accept reusing the listen slot, recv never dropping bytes); and 20001 opened in
   both directions for frames the 4D.2D allowlist proves compatible, validated by the existing
   framer. Two hunters only.

Nothing in this section was built, run or physically tested. Stage4D.2B results are unchanged.


## 19. Stage4D.2D — gameplay record compatibility

Sources: cached native disassembly (`local/stage3a`), PSP EBOOT and the existing MPA.3 overlay
cache (`game_task.ovl`, load 0x09A5F300), decoded with the ModKit venv's `rabbitizer` and
throw-away scripts kept out of the repository. No extraction, build, debugger or experiment.
Labels: **V** verified from instructions, **I** inferred, **U** unresolved.

### Two layers, one record format (V)

- **Frame** (unchanged from section 16): byte 0 total length, byte 1 flags with category in the
  low nibble, byte 2 sender index, byte 3 epoch, BE16 sequence at +4, optional 4-byte peer
  vector when flags & 0xF0. Categories: 0 skipped, 1 QuestNet control (commands 1–4), **2 and 3
  both deliver to the game data callback** (2 = reliable stream queue, 3 = datagram queue on
  20001), anything else sets error word +0x120 = 5 (native pump 100008B54).
- **Record** (`AQ_USR_HEAD`, `putData` native 1002C1A58 / PSP 088AB4DC, byte-identical code):
  byte 0 = payload size + 4 (≤ 0xFF, native asserts), byte 1 = queue selector (1 → datagram
  queue, otherwise reliable; native 100008168), byte 2 = subtype, byte 3 = family. Records hold
  no MAC or alias; the sending player is identified by family = player index + 1.

So "category 2/3" is only the channel. Compatibility is a property of each (family, subtype)
record, and the same record may travel on either channel.

### Dispatch (native `usr_data_exec` 1002C1118, PSP 088AB35C) (V)

| Family | Native target | PSP target | Notes |
|---|---|---|---|
| 1–4 | Player vtable +0xB0 (`Player::netRecv` 1002B4694) | Player vtable +0x58 (`game_task.ovl` 09A71AB0) | Same slot (22). Skipped when the sender is the local index (GameSys+0x28) |
| 7 | 1002C1400 | 088AB980 | System records, accepted from any sender |
| 8 | `EnemyManager` 1001EF894 | overlay 09AB3640 | Monster sync |
| 10 | 1002C18A0 (`receiveSystem`) | 088AB7D8 | Quest system records |
| 5, 6 | ignored | ignored | |
| **9, 0, > 10** | **`__assert_rtn` (crash)** | ignored | Platform difference: such a record must never reach native |

GameSys+0x28 is the local player's network index on both platforms (`netSend` requires
player+0x2DA native / +0x1E6 PSP to equal it).

### Player records (families 1–4)

Native `Player::netSend` (1002B328C) and PSP (09A70A30) both switch on subtype 1–15 and pass a
per-subtype payload size to `putData`; both `netRecv` switch on the same subtypes. Sizes, from
the senders:

| Subtype | 1 | 2 | 3–5 | 6 | 7, 8 | 9, 15 | **10** | 11–14 |
|---|---|---|---|---|---|---|---|---|
| Native payload | 0x2C | 0x1C | 0x14 | 0x1C | 0x4 | 0x10 | **0x14** | 0x18 |
| PSP payload | 0x2C | 0x1C | 0x14 | 0x1C | 0x4 | 0x10 | **0x18** | 0x18 |

Receiver field offsets match for every subtype within the loads decoded (the native compiler
merges some loads, for example one 64-bit load at +0x20 for PSP's +0x24 flags and +0x28 bitfield
word). Bitfields agree bit for bit where checked (subtype 10 word at +0x14: 19-bit motion,
4-bit area index, 6-bit value, two flag bits and the sign bit).

**Subtype 10 is the one layout difference (V).** It carries position (f32 ×3 at +4), heading
(u16 at +0x10), the flags halfword and the motion/area bitfield word at +0x14. Native puts the
flags at **+0x12** (record 0x18 bytes); PSP leaves +0x12 as padding and puts the flags at
**+0x18**, with padding at +0x1A (record 0x1C bytes). Translation moves the flags, zeroes the
padding and rewrites record byte 0 (0x18 ↔ 0x1C). This is a field move, not a semantic change.

Barrier-relevant records (V): subtypes 1, 2 and 3 set the remote player's "loaded" bit (native
+0x15B8 bit 1, PSP +0x111C bit 1), which the section 16 barrier reads. The barrier's other test,
"+0x2DA equals GameSys+0x28", is simply "this is the local player". Subtype 1 also carries the
full initial position and state. Appearance comes from the lobby minidata (6101/6704 B), which
Stage4D.2B already translates; no gameplay record was found carrying equipment. Subtype 10 is
the per-update position/heading/motion/area record (I: the movement stream).

### Other families

- **Family 10 (V container, U fields):** subtypes 1–13 have identical payload sizes (1, 8, 8,
  1, 8, 12, 8, 1, 1, 8, 1, 1, 1). Native asserts on subtype 0 or > 13; PSP's table also accepts 0.
- **Family 7 and family 8: U.** Family 8 (monsters) is host-authoritative and outside the
  "enter and see each other" milestone. Family 7 senders were located (native 1002C1CBC, PSP
  088AB7C4) but not compared.
- **Category 1 control:** commands 1–4 remain byte-identical (section 16).

### Sequencing when a record or frame is dropped (V native, U PSP)

- Native reliable frames (stream path in 100008634) update the sender's epoch (+0x114) and
  last sequence (+0x118) **without any rejection**. Dropping a whole reliable frame, or rebuilding
  a frame with fewer records and a corrected byte 0, does not make native reject later frames.
- Native datagram frames are accepted only if byte 3 equals the epoch learned from that sender's
  reliable frames **and** the BE16 sequence is newer than the last one (shared with the reliable
  path). Gaps are allowed. A datagram that arrives before any reliable frame from its sender is
  dropped.
- Inactivity is refreshed by every record processed from that sender, on either channel.
- The PSP reliable-path check (088A8E3C) was not re-read; whether PSP tolerates removed frames is
  **U**. PSP datagram handling (088A7AF0) is documented as the same stale-rejection rule.

### Classification

| Class | Records |
|---|---|
| Pass through unchanged (layout verified) | Category 1 commands 1–4; player subtypes 1–9 and 11–15; family 10 subtypes 1–13 (size-level only) |
| Header/identity adaptation | None inside records. Frame sender index and family are game participant indices, which Stage4D.2B keeps identical through 6704 |
| Body translation | Player subtype 10 (flags +0x12 ↔ +0x18, length 0x18 ↔ 0x1C) |
| Platform-specific | Families 0, 9, > 10 and family 10 subtype 0 crash native (assert); must be refused toward native |
| Unresolved | Family 7, family 8, field semantics of family 10 |

### Minimum justified plan for resuming Stage4D.2C (two hunters)

1. Transport as in section 18 (real stream implementation of the existing seam, `Tcp*` slot
   bridge, 20001 delivery), reusing `PtpTransport`, `reliable_port` and the framer.
2. A **record-level gameplay filter** on both channels, applied per frame: validate the frame,
   walk records, allow category 1 commands 1–4, player subtypes 1–9/11–15 with their exact sizes,
   translate subtype 10, allow family 10 subtypes 1–13 with exact sizes; drop family 7/8 records
   and anything else by rebuilding the frame with a corrected length (native tolerates this; PSP
   tolerance is the first thing to confirm physically). Never deliver family 0/9/>10 to native.
3. Preserve frame header bytes 2–5 and the peer vector unchanged; no index rewrite.
4. First physical check: connection, readiness, barrier passed with the remote hunter loaded,
   both hunters visible and moving in the same area, and no inactivity drop for a few minutes.
   Monsters (family 8) and quest-system details (family 7, family 10 semantics) follow later.

Nothing here was implemented or run. Stage4D.2B is unchanged.


## 20. Stage4D.2C — QuestNet transport implementation (offline PASS)

### Evidence gaps closed first (V)

- **PSP stream receiver tolerates removed records and frames.** PSP 088A8E3C parses each stream
  frame and calls 088A8B98, which, like native, only records the sender's epoch (+0x114) and last
  BE16 sequence (+0x118) and **always returns 0**; there is no sequence rejection. Frames are then
  queued by category (2 → 09A1D6D0, else 09A1D6B8). Section 19's "U, PSP" is resolved.
- **Family 10 fields compared receiver against receiver** (native `receiveSystem` 1002C18A0, PSP
  088AB7D8, tables 1002C1A24 / 089321B8). Subtype 2 writes the same six player-entry fields from
  the same record offsets (+4, +5, +6, +8 u16, +0xC, +0xD; the last two lie past the declared size
  on both platforms, an original quirk that reads stale buffer bytes either way); 6 passes the
  same 12-byte block to the quest object; 9 clears a per-sender halfword; 13 sets a per-sender bit;
  11 replies with subtype 5; 1, 3, 4, 5, 8 and 12 are ignored by both. **7 and 10 assert (crash)
  natively** while PSP ignores them, so they are never forwarded. Allowed: 1–6, 8, 9, 11–13.
- **Connector source port is ephemeral.** PSP 088A7534–088A7558 and native 100009248 build the
  open request as {peer16, u16 20000 + local index, u16 0}; the second port is the source port, 0.
  PPSSPP therefore connects from an ephemeral port, and MHNet's connector does the same.

### What was implemented

| Piece | Where | Behavior |
|---|---|---|
| Frame/record filter | `gameplay_filter.{hpp,cpp}` | Validates frame (6..255, byte 0 = length, flags 0 or 0x10, category 1–3, sender < 2, records ≥ 4 bytes, no trailing bytes). Keeps control commands 1–4 (exact bytes), player subtypes 1–9/11–15 (exact sizes, family = sender + 1), family 10 subtypes 1–6/8/9/11–13 (exact sizes); translates subtype 10 (flags +0x12 ↔ +0x18, length 0x18 ↔ 0x1C); removes everything else and rewrites byte 0. Header bytes 1–5 and the peer vector are never changed. An emptied frame without a vector is dropped. Growth toward PSP beyond 255 drops trailing movement records. Stream reassembly fails closed on a frame shorter than 6 |
| Session gameplay API | `session.{hpp,cpp}` | Opt-in `questnet_gameplay` (requires the hall gate and the QuestNet port rule). `ptp_send_gameplay` / `ptp_receive_gameplay` keep a per-handle filter pair that dies with the handle; send consumes all input or none. `pdp_send_gameplay` / `pdp_receive_gameplay` work only on the 20001 owner. Malformed streams fail the handle; malformed datagrams are consumed and dropped |
| PtpTransport port rule | `ptp_transport.*` | `ephemeral_connector_ports`: connectors bind port 0; listeners accept any source port; identity still by IPv4 |
| Real TCP | `ptp_socket.{hpp,cpp}` | `PtpSocketIo` (nonblocking TCP, TCP_NODELAY, no SIGPIPE, staged accept, exact-once close), `DataSocketIo` (one seam for PDP + PTP), `PtpBridge` (connect/accept completion, partial writes via PtpTransport offsets, bounded reads, EOF/failure) |
| PDP 20001 | `pdp_socket.*` | `PdpBridge` keeps 20001 datagrams for `receive_gameplay` and sends gameplay one-shot via `PdpSocketIo::send_gameplay` (20001 ↔ 20001 only) |
| Native slots | `native_lobby.*` | `NativeStreamSlots`: four slots with the original Tcp* return contract; stream recv never drops the remainder |
| Owner | `native_owner.*` | Separate gameplay outbound queue; connect/listen only on the game's own request; no MHNet retries; links slots to Session handles; data pump both ways; streams retired on session end; data-plane io destroyed only after its Session |
| Hooks/config | `mhnet_native.mm`, `native_config.*` | Optional `"questnet": true` (only with `lobby_udp` `bidirectional`); Tcp* hooks use the slots; sendUDP on port 20001 enters the gameplay queue; version `4D.2C-questnet-transport-1` |

Preserved: participant indices (frame byte 2, family), epoch and sequence bytes, the games' own
timers (transport deadlines 20 s connect / 60 s accept sit beyond the games' 15.0/10.0), the
games' readiness, selection and failure behavior. No record, acknowledgment or keepalive is
fabricated. Native never receives family 0/9/>10 or family-10 subtypes 7/10.

### Verification (offline)

- `mhnet.gameplay_filter` 564 checks: compatible records unchanged, loaded-state carriers
  (subtypes 1–3), movement translation both ways, mixed frames, reconstruction, 255-byte growth,
  invalid families, framing violations, stream reassembly in 1/2/7/64-byte chunks, fail-closed.
- `mhnet.questnet_transport` 295 checks: configuration gates, ephemeral connector, connect
  pending → done, partial input and partial TCP writes, would-block, PSP→native chunked reads,
  malformed stream closes its socket, EOF after queued data, refused connect, hard receive error,
  Session invalidation closes every descriptor exactly once, listener rejects a stranger and
  accepts the peer's ephemeral port, PDP 20001 both directions, native slot return contract.
- Native host integration (`native_host_test` 1860 checks, normal/ASan/TSan): installed hooks →
  owner thread → scripted sockets for 20001 both ways and a full Tcp* connect/send/recv, then
  cleanup on session end.
- Full suite 31/31 in normal and ASan/UBSan builds (pdp_bridge_loopback is the existing sandbox
  skip); `native_config` adds questnet parsing; changed sources compile for arm64 iOS with
  `-Wall -Wextra -Werror` (syntax only; no dylib or IPA built).

### Remaining limitations and readiness

- **Transport is implemented; gameplay compatibility is verified only for the allowlisted
  records.** Families 7 and 8 (monsters), combat and rewards are removed, not supported.
- Gameplay datagram sends are owner-checked (joined, receive-ready context, ticket and outbound
  stamp) rather than going through the lobby's one-shot send permits.
- Both games' QuestNet traffic is assumed to be two hunters (participant count 2).
- PSP field semantics behind the matched layouts are inferred from identical code paths, not
  observed at runtime.

**Readiness for the first shared quest-area experiment: ready to build an experimental IPA**,
with `"lobby_udp": "bidirectional", "questnet": true`, once authorized. Suggested first check:
both hunters depart, pass readiness and the area barrier, appear and move in the same area, and
stay connected a few minutes; monsters are expected not to synchronize.


## 21. Stage4D.2E — physical acceptance and remote-hunter area flicker

### Physical results of the Stage4D.2 IPA (operator)

PASS: quest readiness and departure, both hunters in the same quest area, mutual visibility and
bidirectional movement. Runtime `4D.2C-questnet-transport-1` is confirmed by native log
`~/Downloads/mhnet-native-20261205T033553Z-38011.log` (SHA-256 prefix `9f750205fe46d098`, line 1
`loaded … "4D.2C-questnet-transport-1"`, line 8 `questnet "enabled…"`). PPSSPP console
`multiplayer/local/stage4d2/ppsspp-mhnet-questnet-20261204-223529.txt` (prefix `c86b5ffc9733854d`)
shows the PSP side opening PTP to the iPad at port 20001 with source port 0, as section 20 expected.
Neither text log records gameplay record contents, so the defect below is established statically.

**Defect:** whenever a hunter is outside the initial area, its remote copy alternates between the
correct area and the initial area, briefly disappearing; both directions; persists while standing
still; never in the initial area.

### Root cause (V): player subtype 2 packs its bitfields differently

Every player subtype that carries an area index was compared sender against sender and receiver
against receiver (native `Player::netSend` 1002B328C / `netRecv` 1002B4694; PSP `game_task.ovl`
09A70A30 / 09A71AB0). Area index (4 bits, converted by native 10032EBFC / PSP 088C77D8 into
player +0x38A / +0x29A):

| Subtype | Native location | PSP location | Same? |
|---|---|---|---|
| 1 | word +0x28 bits 27–30 | byte +0x2B bits 3–6 | yes |
| **2** | **word +0x1C bits 12–15** | **byte +0x1B bits 4–7** | **no** |
| 3–5 | unaligned +0x12 bits 11–14 | byte +0x13 bits 3–6 | yes |
| 10 | word +0x14 bits 19–22 | byte +0x16 bits 3–6 | yes |
| 11–14 | +0x18 / +0x17 low nibble | +0x18 / +0x17 low nibble | yes |

Subtype 10's complete layout was re-verified, including the platform size difference: position at
+4/+8/+0xC, heading u16 +0x10, motion/area/flag bitfield word +0x14 (identical bits), flags u16 at
native +0x12 / PSP +0x18. Its translation is correct.

Subtype 2 (payload 0x1C on both, so the size table could not reveal it) has the same bytes up to
+0x17 (position, f32 at +0x10 from player +0x3BC/+0x2CC, heading u16 +0x14, byte +0x16) but a
different bitfield tail:

| Field (native / PSP player offset) | Native record | PSP record |
|---|---|---|
| Quest value (Quest 1002B8354 / 0886A35C) | word +0x18, whole word | word +0x18 bits 0–16 |
| A (+0x384 / +0x294), 4 bits | word +0x1C bits 0–3 | word +0x18 bits 17–20 |
| B (+0x380 / +0x290), 3 bits | word +0x1C bits 4–7 | word +0x18 bits 21–23 |
| C (+0x381 / +0x291), 4 bits | word +0x1C bits 8–11 | word +0x18 bits 24–27 |
| Area index | word +0x1C bits 12–15 | word +0x18 bits 28–31 |
| D (+0x382 / +0x292), u16 | u16 +0x1E | u16 +0x1C (PSP +0x1E unwritten) |

Senders and receivers on each platform agree with these tables (native recv 1002B4844–1002B4884,
PSP recv 09A71F48–09A71FDC). Forwarded unchanged, a native receiver takes the area from the PSP's
D halfword high nibble, and a PSP receiver takes it from the native quest value's top nibble
(normally 0). Both decode to a fixed small index, the initial area in practice (I), so the
receiver alternates between subtype 10's correct area and subtype 2's wrong one, and nothing is
visible in the initial area. The other fields A–D and the quest value are also misplaced.

Answers to the specific questions: subtype 10 translates the area correctly; several player
subtypes (1, 2, 3–5, 10, 11–14) write the same area field, and subtype 2 is the one decoded from
the wrong bits; repetition while standing still points to subtype 2 being sent periodically (I,
its caller is virtual and was not traced); no family 7/8 record writes the player area, so the
filter's removal of 7/8 is not involved; the two channels do not conflict, the record layout does.
Section 19's statement that receiver offsets match for every subtype was wrong for subtype 2.

### Proposed minimal correction (not implemented)

In `gameplay_filter`, translate player subtype 2 in both directions like subtype 10 (same record
size 0x20; bytes 0–0x17 copied unchanged):

- PSP → native: `w = PSP word +0x18`; native word +0x18 = `w & 0x1FFFF`; native word +0x1C =
  `A | B<<4 | C<<8 | area<<12 | D<<16` with `A=(w>>17)&0xF, B=(w>>21)&7, C=(w>>24)&0xF,
  area=(w>>28)&0xF, D=PSP u16 +0x1C`.
- Native → PSP: `q = native word +0x18`, `v = native word +0x1C`; PSP word +0x18 =
  `(q & 0x1FFFF) | (v&0xF)<<17 | ((v>>4)&7)<<21 | ((v>>8)&0xF)<<24 | ((v>>12)&0xF)<<28`;
  PSP u16 +0x1C = `v>>16`; PSP +0x1E..0x1F = 0.

Add fixtures for both directions with a non-initial area and distinct A–D values, then rebuild the
IPA. No other record or channel change is indicated by the evidence.

### Stage4D.2E correction — implemented, offline PASS

- Offsets confirmed record-relative (header included): native sender record base `sp+0x8`
  (fields at `sp+0x20`/`sp+0x24` = +0x18/+0x1C), PSP base `sp+0x20` (`sp+0x38`/`sp+0x3C`); both
  receivers index the copied record, as for subtype 10. Little-endian on both.
- Width differences: the quest value is the clamped quest timer (native Quest 1002B8354 /
  PSP 0886A35C: `+0x10` or `+0xA0/+0x68`, negative → 0). PSP holds 17 bits; native holds 32. B is
  3 bits on PSP; native reserves 4 but its sender asserts B < 8. PSP → native is always exact.
  Native → PSP is exact for quest ≤ 0x1FFFF and B ≤ 7; any other record is **dropped and counted**
  (`records_unrepresentable`), never truncated. All other fields have equal widths.
- `gameplay_filter` now translates player subtype 2 in both directions (bytes 0–0x17 copied;
  quest, A, B, C, area, D moved per the tables above; PSP +0x1E..0x1F written as zero); subtype 10
  and everything else unchanged. No caching, timers or rendering workaround.
- Tests: `mhnet.gameplay_filter` 1858 checks (both directions, all 16 area values with nonzero and
  maximal neighbours, width boundaries, round trips, PSP padding ignored, unrepresentable native
  values dropped, mixed 2+10 frames); `mhnet.questnet_transport` 295; native host 1860 (ASan);
  normal and ASan/UBSan builds.
- IPA `multiplayer/local/stage4d2e/MHFU_mhnet_stage4d2e_area_sync_uuid_ipad.ipa`, SHA-256
  `540d315380f8d60741fdcd81a65b7de5a4e62e03295638191fe4d80c32f79497`, runtime
  `4D.2E-hunter-area-sync-1`; only the dylib changed (`43bd05c1…`); 42 patches and 15 observers
  verified; Stage4D.2 configuration reused unchanged. Physical check pending.

### Stage4D.2 physical status after the area-sync IPA (operator)

PASS: quest readiness, departure and shared quest entry; mutual hunter visibility and
bidirectional movement in quests; area-transition flicker fixed by runtime
`4D.2E-hunter-area-sync-1`; both hunters return to the Gathering Hall.
**FAIL: post-quest Gathering Hall synchronization** — the iPad cannot see the PSP hunter; the PSP
shows the iPad hunter's name but not its model. Monsters, combat and rewards remain unsupported or
unverified; reverse host/member roles remain unverified. Next: **Stage4D.2F**, post-quest hall
re-synchronization.
