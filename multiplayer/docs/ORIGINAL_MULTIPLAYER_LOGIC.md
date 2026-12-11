# Original multiplayer logic and MHNet compatibility

> **Current checkpoint:** Stage4E.2/4E.3 implementation and saved offline verification are
> preserved. Later four-hunter quest evidence establishes exercised connection/entry only,
> not every role, exit order or return lifecycle. Stage4E.4 physical acceptance **FAILED**;
> transport termination handling remains implemented, not a successful membership correction.
> The original-game harness subsequently reproduces PSP status-vector-driven roster removal
> offline (57 assertions PASS; deterministic repeats). Its networking/second-native models and
> unexecuted LobbyNet/loading remain limitations. Phase2 has **not started**. Earlier pending
> or untested statements below are historical checkpoints; see ARCHITECTURE_REVIEW.md and
> `native/mhnet/test/original/HARNESS.md` for the current distinction.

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


## 22. Stage4D.2F — post-quest Gathering Hall defect (investigation, root cause open)

### Physical results (operator, runtime `4D.2E-hunter-area-sync-1`)

PASS: area flicker eliminated by the subtype-2 translation; visibility, movement and area
transitions normal in quests; both devices return to the Gathering Hall. **FAIL after return:**
the iPad cannot see the PSP hunter; the PSP shows the iPad hunter's name but no model. Hall only.

### Evidence

- **PPSSPP** `multiplayer/local/stage4d2e/ppsspp-mhnet-area-sync-20261204-230204.txt` (two quests,
  PRO group `MHP2Q000` kept throughout, no leave/rejoin until the final disconnect at 12:50).
  QuestNet cleanup on the PSP is normal: PTP closed and the 20001 PDP socket deleted after each quest
  (08:44/09:19, 11:48). Datagrams the PSP **received from the iPad** on port 10000, by phase:

  | Phase | 206 B (6005/6201/6202 participant) | 186 B (6101) | 74 B (6402) | 24 B |
  |---|---|---|---|---|
  | Hall before quest 1 | **4** | 110 | 35 | 41 |
  | Hall after quest 1 | **0** | 317 | 160 | 136 |
  | Hall after quest 2 | **0** | 132 | 81 | 70 |

  The PSP itself broadcast ten 206-byte participant records after each return (re-entry), and
  received none back. The iPad's 6402 records carry the name descriptor, which explains why the PSP
  shows a name but builds no model: no participant record (D+B) arrived after the quest.
- **Native 4D.2E log: not found** (latest on disk is the 4D.2C run,
  `~/Downloads/mhnet-native-20261205T033553Z-38011.log`). In that comparable run, after quest start
  MHNet translated and submitted every native lobby datagram (codec rejections frozen at 1550 from
  before the quest, eligibility suppressions 0) and delivered every received lobby datagram
  (`rx_bridge == rx_enqueued`). Compatibility-presence counters stopped changing at quest start
  (refreshes 25, retained 2, expired 0): no credit and no expiry after the quest.

### What this establishes and what it does not

- V: MHNet did not drop native participant records after the quest; the **native game produced
  none** (PSP log + 4D.2C counters). The PSP did re-announce. QuestNet transport cleanup is normal
  on the PSP side; the PRO membership never changed.
- U: why the native game does not re-enter/announce and does not admit the PSP. Native
  `requestEnterLobby` (10022A668) has three callers (10022EBE0, 10022F858 via LbManager/LobbyTask
  checks, 10042A044); which one runs on quest return and what gates it was not resolved.

Candidate causes, in order of fit (none verified):
1. **A filtered gameplay record is part of the return-to-hall handshake.** Family 7 (native
   1002C1400, PSP 088AB980: PlayerManager, Cockpit, Quest, GameSys effects, accepted from any sender)
   and family-10 subtypes 7/10 are removed by the Stage4D.2C filter. If quest-end coordination
   travels there, the native would wait in a state that neither re-announces nor admits the PSP.
2. **Native hall table no longer holds the PSP** after QuestNet teardown (presence stopped ticking
   for it), and the PSP's re-entry burst reached the native while it was still loading, so it was
   discarded by the game; the native then has nothing to answer and no reason to re-announce.
3. Presence anti-replay after a PSP lobby-sequence restart (would block credit, not production of
   participant records; does not by itself explain item 2 of the PSP log).

6202/6205 are not implicated by the counters: no native 6202 or 6205 was produced after the quest
(eligibility suppressions stayed 0).

### Stage4D.2E native log analysis (`~/Downloads/mhnet-native-20261205T040354Z-38053.log`)

Runtime `4D.2E-hunter-area-sync-1`. This supersedes the "native log not found" note above.

- **After each return the native runs the identification exchange, not hall entry.** The tap shows
  `0x6004` identify requests (six in 0.4 s after quest 1, again after quest 2) and **no 0x6201 or
  0x6005**. The PSP received them and answered with ten 206-byte `0x6005` replies at the same 33 ms
  cadence (PPSSPP 08:46.947–08:47.346). MHNet translated and delivered them: `rx_bridge` equals
  `rx_enqueued`, `rx_rejected` stays 0, and presence keeps refreshing (refreshes 38 → 48).
- **The native accepted the PSP into its low-level table but created no hunter (V).** Native 6005
  receiver 10000DBA4 builds the entry, then: not-present check 10000DEB0, insert 10000DF10, and only
  if both succeed **and room state byte 0x10074CB40 != 2** raises events 5/7 via 10000FCAC. The 6004
  requests stopped after the replies, so the insert happened; no hunter appeared, so the gate failed.
- **Room state 2 is the departure state (V).** It is written by the departure commit 10001018C
  (1000101B8). The only other writers found are lobby initialisation (10000F5EC = 3, 10000F600 = 1)
  and the hall-entry worker 10000F95C on completion (10000FB70 = 1; that worker sends 0x6201 via
  10000FBC4). The native sent no 0x6201 after either quest, so neither reset had run when the PSP's
  replies were inserted. Once inserted, the PSP no longer triggers 0x6004, so nothing retries.
- PSP side (I): the PSP never sent 0x6004 (its table kept the iPad), so it never receives a 0x6005
  that would rebuild the iPad hunter; it keeps only the name from 0x6402.
- Native-only 0x6402 X22 roster acknowledgements (142-byte datagrams, 66-byte payload = four
  16-byte identities + index + count, section 6) are rejected far more often after the return (146
  after quest 1, 112 after quest 2, 2 before). X22 has no PSP equivalent; compatibility presence
  replaces it. Not a cause, but a symptom that the native sees its roster as unsettled.

**Root cause (narrowed, not fully verified):** after a quest the native stays in low-level room
state 2, so the PSP's identification replies are stored without creating a hunter. What the original
game uses to leave state 2 on return (hall-entry restart through `requestEnterLobby` callers
10022EBE0/10022F858/10042A044, or a quest-end record that the Stage4D.2C filter removes, such as
family 7 or family-10 subtypes 7/10) is still unidentified. A correction must restore that original
transition; forcing the state or replaying 0x6005 would be an invented behavior and is not proposed.

### Targeted static trace: the original return-to-hall transition (V unless marked)

- **The intended transition is lobby re-entry through `requestEnterLobby`.** lobby_task step
  10022F7C8 runs when the scene manager targets an online lobby scene (LbManager+0x34 != -1 and
  scene table 0x100573504 entry byte 2 bit 0). It clears GameSys+0x28 (the quest network index)
  and calls `requestEnterLobby` (10022A668), as does the initial hall-entry step 10022EBE0.
- `requestEnterLobby` runs only when hunter status LobbyNet+0x187C masked with 0xFB equals 1, so
  status 1 or 5 (5 = departure descriptor). It calls lobby init 10000F560, which:
  * room state 2 (departed) → 3, then records the low-level table's members in a returning-members
    list at 0x1007554F8+0x23548 (100015568) and keeps the existing PDP endpoint;
  * room state 0 → 1, then opens PDP 10000 (first entry).
  The 6005 receiver's hunter gate (room state != 2) is therefore satisfied once this has run.
- **All room-state writers:** 1000101B8 (departure, = 2), 10000F5EC (= 3), 10000F600 (= 1),
  10000FB70 and 10000FB9C (hall-entry worker 10000F95C, which sends 0x6201 via 10000FBC4). No
  gameplay record handler writes it.
- **Families 7 and 10 cannot drive this directly.** Family 7 (1002C1400) touches PlayerManager,
  Cockpit, GameSys and Quest; family 10 (1002C18A0) touches System, GameSys, Quest, Cockpit and
  Evdemo. Neither references LobbyNet, LbManager or LobbyTask. An indirect effect through quest
  completion state cannot be excluded statically (I). Native-asserting family-10 subtypes 7/10
  stay blocked: no counterpart was found and nothing ties them to this transition.
- **Native identification gate:** the 0x6003 receiver (10000D9D4) sends 0x6004 only for a sender
  in the platform list (0x10074CB40+0x28) that is absent from the low-level table (+0x68), the same
  table the 0x6005 receiver fills. The iPad's 0x6004 requests prove the PSP was missing from that
  table on return.
- **MHNet does not intervene in this path.** At the return the only GameCenterSupport call in the
  4D.2E log is `UdpClose:` (QuestNet's PDP), and no lobby record was rejected or suppressed.
- **PSP side (I):** the PSP kept the iPad in its table, never sent 0x6004, and therefore never
  receives a 0x6005 that would rebuild the iPad hunter. This is the expected consequence of the iPad
  not completing re-entry and not re-announcing; it is not a separate defect.

### Remaining unverified link

Statically, the failure is between "return to hall" and "room state leaves 2": either
`requestEnterLobby` did not run (scene conditions, or hunter status not 1/5 at that moment), or the
PSP was dropped from the native low-level table before it ran, so lobby init recorded no returning
member. Which one cannot be decided from code or from the current logs, which hold no room state,
hunter status or LbManager values. **No correction is justified yet.** The smallest evidence step is
to have the existing hunter diagnostic observer (which already reads LobbyNet+0x187C) also record
room state 0x10074CB40, the low-level table identities (+0x68) and LbManager+0x34 at the return.
That is a diagnostic production change and needs authorization; it also needs the observer's
existing write failure (8-file cap) cleared first (since removed, with all other diagnostic
retention limits).

### Next evidence (no new tooling)

The Stage4D.2E native log (`Documents/MHNetDiagnostics/mhnet-native-*.log` from the 4D.2E run)
is needed to verify: native lobby keys sent around the return (tap/`lobby.out`), presence and
roster changes, `deletePlayer:` counts and owner gameplay counters (whether family-7 records were
being removed at quest end). Statically, the next step is to trace native caller 10022F858's gate
and family-7 subtypes on both platforms. **No correction is proposed until one candidate is
verified.**

### Stage4D.2F hall-return diagnostic (authorized, read only)

Runtime `4D.2F-hall-return-diagnostic-2`, IPA
`multiplayer/local/stage4d2f/MHFU_mhnet_stage4d2f_hall_return_diag_uuid_ipad_r2.ipa` (SHA-256 below,
in the handoff). The first build (`-1`, `..._diag_uuid_ipad.ipa`, SHA-256
`957457211c9d24e9fae353f40cf008786363020c7b11904ce9fbe5b25eeffd43`) is kept but superseded. Only the dylib
changed; Stage4D.2E behavior, configuration, 42 patches and 15 observers preserved.

- New `native_hall_state` (core) reads, on the game update thread and only on the UUID-verified
  executable, through `vm_read_overwrite` with ≤ 16-byte bounded reads that may fail: room state
  0x10074CB40; LobbyNet+0x187C status; LbManager+0x34; GameSys+0x28 (quest network index);
  platform count/identities 0x10074CB40+0x24/+0x28; low-level table identities +0x68 (stride
  0x130). Singletons are resolved through their GOT cells each poll (no cached pointers).
- The native log gets one `hall.state` line only when any value changes (`room`, `status`,
  `lb_scene`, `quest_index`, `platform_count`, text `T=` table and `P=` platform aliases). Mapping to
  the four hypotheses: no `status`/`room` change at return → requestEnterLobby not executed; status
  not 1/5 at return → status gate; `room` 2→3 with an empty or PSP-less `T=` → incomplete table;
  `room` 3 then back to 2, or the PSP leaving `T=` later → a later transition undoing it.
- Diagnostic retention (standing requirement, [AGENTS.md](../../AGENTS.md)): every MHNet diagnostic
  writer (hunter evidence, probe/native log, lobby capture, receive and send fidelity) has no
  file-count limit, file-size cap, rotation, archival or deletion. Earlier files stay where they
  are; new files use `O_EXCL` names, so nothing is overwritten. In-memory and per-line bounds that
  protect memory safety are unchanged. The first build's archival was removed before any run.
- No game state, packet, transport, timer or synchronization change. Tests: `native_presence`
  (hall reader with fake address space), hunter runtime 24 checks (nine files accumulate, no archive), probe log
  (no size cap), native host 1860 checks with fidelity and capture expecting no limits (normal and
  ASan), core suite 31/31.

### Stage4D.2F-r2 physical result: where the transition fails

Run with runtime `4D.2F-hall-return-diagnostic-2` (native log `mhnet-native-20261205T154527Z-38317.log`,
hunter evidence `mhnet-hunter-20261205T154800Z-38317.jsonl`, PPSSPP
`ppsspp-mhnet-hall-return-20261205-104513.txt`). Recording succeeded: 20 `hall.state` lines, all
`valid=1`; hunter evidence complete (40 records, 0 read failures, 0 collisions). Clock alignment by
the native 6004 burst (native 2050238.679 s = PSP 50:16.572).

| Phase | room | status | lb_scene | platform / table |
|---|---|---|---|---|
| Hall, joined | 1 | 1→2→3 | 4 | P=PSP, T=self+PSP |
| Ready / depart | 1→2 | 4→5 | 4→-1→-2 | P=PSP, T=self+PSP |
| Gameplay end (PSP 50:13.4) | 2 | 5 | -2 | **P empty, T=self only** |
| Hall reentry | 2→3→1 | 5→2 | 0→-1 | P empty, T=self only |

- `requestEnterLobby` ran and its status gate passed (status 5; room 2→3 then 1). Hypotheses 1
  and 2 are refuted; hypothesis 3 (incomplete table) holds, with the cause upstream.
- PSP 50:12.123 sends a final 14-byte gameplay frame and closes PTP/PDP 20001 in the same
  millisecond (it stays in the PRO group until the native's `matchEnd`). About 1.3 s later the
  native calls `deletePlayer:` (non-timeout path; `adapter roster=2→1`), MHNet retires the PSP
  presence, and the PSP leaves the platform list and table while the native is still in gameplay.
- Failing link: `BackendOwner` stream servicing (native_owner.cpp, `cv->phase ==
  PtpPhase::draining_eof`) marks the native slot broken as soon as EOF is seen, before
  `ptp_receive_gameplay` delivers bytes still queued in the transport. `PtpTransport` keeps those
  bytes in `draining_eof` and returns them until empty. The PSP's last frame, sent with the FIN, is
  therefore discarded. Its contents were not captured; the frame is inferred (I) to carry the
  departure command, without which the native never sets the PSP to status 5 and its inactivity
  path sets status 6, which calls `deletePlayer:` (section 16).
- Correction (authorized, implemented): in `draining_eof` the owner keeps delivering inbound
  gameplay bytes through the existing stream filter into the native slot, and marks the slot broken
  only when `ptp_receive_gameplay` returns `disconnected` (nothing left); no outbound writes while
  draining. A slot not yet connected at EOF is closed as before. Frame validation, ordering, the
  broken-slot contract (TcpRecv drains buffered bytes then would-block, TcpSend fails with 1) and
  cleanup are unchanged. No departure record is fabricated; hunter status and `deletePlayer:`
  are untouched.
- Tests: `test_questnet_eof_drain` (native host, through the hooks and owner thread) covers a
  complete frame + EOF, a final frame split over three reads, two frames with the second split,
  and EOF with no data. Each waits for the slot to break before the native reads, then checks
  exactly-once in-order delivery, would-block after drain, no write after EOF, one socket close and
  slot retirement. The three data cases fail on the previous owner. Native host 1972 checks
  (normal and ASan), core 31/31, hunter runtime 24.
- IPA `multiplayer/local/stage4d2f/MHFU_mhnet_stage4d2f_eof_drain_uuid_ipad.ipa`, runtime
  `4D.2F-eof-drain-fix-1`, SHA-256 `3e431ca3318e2adb84f2995cb2acc61315f93e3c8ddc76c17ccdb5516e7d14ef`;
  only the dylib changed (42 patches, 15 observers, configuration, bundle identifier preserved;
  `hall.state` diagnostic and unrestricted retention kept). The rejected 0x6402 record at reentry
  is outside this change. Physical acceptance pending.

### Stage4D.2F EOF drain physical result: PSP-first teardown still deletes the PSP

Run with runtime `4D.2F-eof-drain-fix-1` (native `mhnet-native-20261205T162659Z-38353.log`, hunter
`mhnet-hunter-20261205T162944Z-38353.jsonl`, PPSSPP `ppsspp-mhnet-eof-drain-20261205-112707.txt`).
Quest 1 return: PSP visible (PASS). Quest 2 return: PSP invisible (FAIL); the PSP returned first.
Clocks aligned on the native 6004 reentry burst (native 2052832.559 s = PSP 33:30.358).

| | Quest 1 (PASS) | Quest 2 (FAIL) |
|---|---|---|
| PTP roles | PSP connects, native accepts | PSP listens, native connects |
| Who tears down first | **native**: PSP sees EOF (`PtpRecv` 0) at 29:47.703, then closes | **PSP**: 14-byte frame + `PtpClose` + `PdpDelete` at 33:13.523 |
| Native leaves gameplay | ~2 s after teardown, roster 2 | 17 s after teardown |
| Native `deletePlayer:` / roster | none / 2 | at 33:14.66, roster 2→1, P and T lose the PSP (lb_scene -2) |
| Reentry | room 2→3→1, status 5→2, PSP in T | room 2→3→1, status 5→2, T=self only |

- Quest 2 starts clean: roster 2, PSP in P and T, room 1→2, status 4→5 as in quest 1. No
  transport, roster or lobby state carries over incorrectly; `quest_index` 0 vs 1 tracks the
  swapped PTP roles only. The PSP's hall broadcasts begin at 33:17.4, after the deletion, so lobby
  announcements received during gameplay are not the trigger.
- The EOF drain was not exercised in quest 1 (the native closed first, the PSP sent no final frame).
  In quest 2 it was, and the deletion still happened, so the lost final frame was not the only link.
- Verified trigger (timing, both PSP-first runs): the deletion lands on the native's first PTP
  send after the PSP's EOF. Native keepalives run every ~2.03 s. Quest 2: last one received by the
  PSP at 33:12.623, next due 33:14.65, deletion 33:14.66. r2: 50:11.385, next 50:13.41, deletion
  50:13.40. Once drained, MHNet's broken slot makes `TcpSend` return 1, and the native treats a
  send failure as peer loss (status 6 → `deletePlayer:`, section 16).
- Divergence from the original contract: original `TcpSend` (100456228) sends reliably to a
  player still in the match and returns 0. A remote `TcpClose` only clears the remote's own slot
  and sends nothing, so the original native never sees a send failure when a peer tears down first.
  Peer lifetime then follows the departure command and the native's own inactivity/deadlines.
- Cause: asynchronous teardown order (PSP first), not repeated-session state. The failing step is
  MHNet's post-EOF `TcpSend` failure.
- Minimum correction (proposed, not implemented): when a slot is broken **because the peer closed
  after a clean drain**, `TcpSend` returns 0 and discards the bytes, matching the original. Keep 1
  for local transport failures (send error, malformed stream). Keep the EOF drain, `TcpRecv`
  draining then would-block, and cleanup unchanged. Genuine PSP loss stays covered by the PRO
  roster and the native's inactivity deadline. Test: PSP frame + EOF, then native sends return 0,
  no socket write, no `deletePlayer:`-inducing failure; local send error still returns 1.
- Not established: the 14-byte final frame's contents (not captured). Not needed for this step.

### Stage4D.2F remote-close fix (authorized, implemented)

- `PtpTransport` records whether `draining_eof` came from an orderly peer shutdown
  (`PtpConnectionView::orderly_eof`) or from a failure (reset, timeout, cancellation).
- After the drain, the owner marks an orderly-closed slot `mark_remote_closed`, and other failures
  `mark_broken` as before. On a remote-closed slot `TcpSend` returns 0 and discards the bytes:
  nothing is queued and no socket write happens. Buffered receive data still drains, and
  `TcpRecv` then would-blocks.
- Each owner pass checks the slot's peer against the current PRO roster. Once the peer leaves the
  roster, or membership ends, `mark_peer_lost` restores `TcpSend` = 1. Closing, session reset or
  reusing the slot clears the state.
- Unchanged: EOF drain, frame validation, ordering, cleanup, slot ownership, PRO removal,
  `deletePlayer:` and the game's own inactivity handling. No timers or fabricated packets.
- Tests:
  - core slots: remote close accepts and discards, a failure stays 1, peer lost gives 1, reuse
    clears the state;
  - transport: `orderly_eof` is set for EOF and not for ECONNRESET;
  - native host `test_questnet_eof_drain`: the four orderly cases now expect `TcpSend` 0 with no
    write; ECONNRESET expects 1; a PRO peer departure turns sends to 1; slot reuse on the next
    quest sends normally and still reports 1 on a socket failure.
  - Results: native host 2021 checks (normal and ASan), core 31/31 (normal and ASan/UBSan),
    hunter runtime 24.
- IPA `multiplayer/local/stage4d2f/MHFU_mhnet_stage4d2f_remote_close_uuid_ipad.ipa`, runtime
  `4D.2F-remote-close-fix-1`, SHA-256 `858bf3102626f99b79214b16ad495cd41800748fe10fe0d2c499b982ece7de5b`.
  Only the dylib changed: 42 patches, 15 observers, configuration, bundle identifier, `hall.state`
  diagnostic and unrestricted retention are preserved. Physical acceptance pending; the test must
  include a quest where the PSP returns first.
- **Physical result (Stage4D.3A report): PASS.** Hunter visibility is restored when the PSP returns
  to the hall first. The section 22 root cause is closed.

## 23. Stage4D.3A — shared supply box (investigation)

Physical report: in a fresh session and in a later quest, both PSP and native can freeze in the
supply-box UI when taking an item, and box contents are not shared. The remote-close fix restored
hunter visibility when the PSP returned first. Static sources: native `MH Unite` (llvm-objdump),
PSP `EBOOT.ELF` (MPA.3 venv rabbitizer), MPA.3 native reference cache. No new tooling.

### The supply box is family 7, subtypes 1 and 2 (V both)

| Step | Native | PSP |
|---|---|---|
| Take request (sender) | 100393100 | (same record, PSP sender 088AB6D0) |
| Family-7 sender | 1002C1C40 → putData 1002C1A58 (family 7, selector 0) | 088AB6D0 → 088AB4DC (family 7, selector 0) |
| Family-7 receiver | 1002C1400 (jump table 1002C1880, subtypes 1–8; else assert) | 088AB980 (table 089321F0, subtypes 0–8; 0 ignored) |

- **Contents (I for the writer, V for the reader):** GameSys+0x390 holds 32 entries of
  {u16 item id, s16 count}, the quest's supply list, read by both platforms at the same offsets.
  GameSys+0x410/+0x414 is a 64-bit "taken" mask (bit = entry index). The list is local quest
  data; the mask is the only shared state. The list writer was not traced.
- **Request (V):** the box UI (native 100393100) stores the entry index (UI object +0x675) as
  payload byte 1. In a network game it sets the requester's wait state, player +0x738 bit 16
  (PSP +0x614 bit 16), a 1800-update timeout at player +0x710 (PSP +0x5EC), and the host index
  at +0x712. It then sends family 7 subtype 1. **Every hunter, host included, takes items only
  through this request.** Offline, the same function grants the item at once and sets the mask
  bit locally.
- **Authority (V both):** only the hunter whose GameSys+0x28 equals GameSys+0x420 (the host
  index) handles subtype 1. If the mask bit is set, the result is 0xFF; otherwise it sets the bit
  and the result is the index. It then broadcasts subtype 2.
- **Reply, subtype 2 (V both):** {requester index, result, 2 bytes unused, mask lo u32, mask hi
  u32}.
  - Every receiver copies the mask into GameSys+0x410/+0x414. This is what keeps box contents
    identical.
  - The requester with a valid result clears the wait bit, adds entry {id, count} to the pouch
    (native 10028C16C, PSP 088D72A4) and posts the pickup notice (native 10039326C, PSP 0884853C).
  - On 0xFF, or on another hunter's reply, the requester player's timeout is set to 1, which
    ends that wait.
- **UI wait release (V):** the wait ends only on subtype 2. The +0x710 countdown is the only other
  exit; its expiry handler was not traced (U).
- **Subtypes 3–8 (V layout, I purpose):** request/reply pairs for a 6-slot shared ownership table
  (GOT object at native 0x100618310). Hosts arbitrate it the same way, and the senders are in
  player action code. They are not the supply box, and are listed only because they share this
  receiver.

### Field layouts (V, sender and receiver on both platforms)

| Subtype | Payload | Native sender | PSP sender | Receivers read |
|---|---|---|---|---|
| 1, 2 | 12 (record 16) | 8 bytes + u32 at +8 | bytes 0, 1; u32 +4; u32 +8 (bytes 2–3 unwritten) | r+4 requester, r+5 index/result, r+8 and r+0xC mask (LE u32) |
| 3–8 | 8 (record 12) | 8 bytes | bytes 0, 1 and 6 bytes | r+4, r+5, r+6..r+0xB slot owners |

There are no bitfields. The mask bit index is `index >> 5` (word) and `index & 0x1F` (bit) on
both. Selector byte r+1 = 0 on both. GameSys offsets +0x28, +0x390, +0x410/+0x414 and +0x420 are
identical. The player-side wait fields differ by platform but stay local and are never on the
wire. Native asserts on family-7 subtype 0 or > 8; PSP ignores subtype 0.

### Why it fails under MHNet (V)

`filter_gameplay_frame` forwards only player families 1–4 and family 10 (section 20), so every
family-7 record is removed in both directions.
- A non-host's subtype-1 request never reaches the host, and no subtype 2 comes back, so the
  requester stays in the wait state.
- No subtype 2 reaches the other device, so the taken mask and box contents diverge.
- Whether the host's own request is looped back locally was not traced (U). Either way the
  non-host is always stuck, which matches the report that each platform freezes.

The layouts are identical, so forwarding unchanged is correct. No translation is needed.

### Minimum implementation proposal (not implemented)

1. In `gameplay_filter.cpp`, forward family-7 records unchanged in both directions when the
   subtype is 1 or 2, the record is exactly 16 bytes, and the selector is ≤ 1 (the existing
   check). Every other family-7 record stays dropped. Native's assert on subtype 0 or > 8 can
   never be reached.
2. Optional, same rule: subtypes 3–8 at exactly 12 bytes. Their layouts are verified identical,
   and forwarding them restores the original shared-ownership exchange. They lie outside the
   supply box, so they need separate authorization.
3. Tests:
   - in gameplay_filter_tests: subtypes 1 and 2 pass byte for byte both ways; wrong sizes,
     subtype 0, subtype 9 and (unless authorized) 3–8 are dropped; the existing
     `record(7, 1, 2)` case stays dropped.
   - native host: a PSP subtype-2 frame reaches the native receive path unchanged.
4. No change to the EOF drain, remote-close handling, the lobby or diagnostics.

### Stage4D.3A implementation (authorized)

- `gameplay_filter.cpp` forwards family-7 subtypes 1 and 2 unchanged in both directions, only at
  exactly 16 bytes and with selector ≤ 1. Header, vector, requester, result, unused bytes and
  mask are byte for byte. Subtypes 0 and 3–8, wrong sizes and every other unsupported record are
  removed as before. There is no inventory, grant, acknowledgment, arbitration or timeout logic:
  the original game handles all of that.
- Tests:
  - `supply_box_family7` (gameplay filter): both directions, categories 2 and 3 with and
    without a vector; request, granted and taken replies with nonzero masks; mixed frames that
    keep record order; wrong sizes, subtypes 0, 3, 4, 8, 9 and selector 2 removed; overrun is
    still malformed.
  - Native host: a PSP subtype-2 frame reaches `receiveUDP` unchanged with a subtype-3 record
    removed, and a native subtype-1 request leaves unchanged.
  - Results: gameplay filter 1932 checks; core 31/31 (normal and ASan/UBSan); native host 2028
    (normal and ASan); hunter runtime 24.
- IPA `multiplayer/local/stage4d3a/MHFU_mhnet_stage4d3a_supply_box_uuid_ipad.ipa`, runtime
  `4D.3A-supply-box-sync-1`, SHA-256 `7d3e0838bb05d18e746678d9cf9f1c0b4c41d60acb51154aeb2f2c07cfdf4438`.
  Only the dylib changed. The EOF drain and remote-close fixes, configuration, bundle identifier,
  42 patches, 15 observers, `hall.state` and unrestricted retention are preserved. Physical
  acceptance pending. Physical report (Stage4D.3B request): supply-box synchronization appears fixed.

## 24. Stage4D.3B — large monster authority and synchronization (investigation)

Physical report: PSP and native both see the same large monster, but it stays stationary on both
and its position differs substantially between devices. Static sources: native `MH Unite`
(llvm-objdump), PSP `game_task.ovl` (MPA.3 overlay `slot1_6642AB57.bin`, load `0x09A5F300`) and
`EBOOT.ELF`, MPA.3 native reference cache, §23 family-7 research. V = verified on both platforms,
I = inferred. Offsets below are record-relative (header `[size, selector, subtype, family]` at +0).

### Family 8 is the enemy channel (V)

- Receiver: native EnemyManager `1001EF894`, PSP `09AB3640`, same structure. `r[4]` is the enemy
  slot (0–19; native table EM+0x1438 + 8·slot, PSP obj+0x1220 + 4·slot). If the slot holds an
  enemy, the record goes to the per-enemy receiver (native `1001E8E4C`, PSP `09ACE978`). If the
  slot is empty and the subtype is 4, a creation is queued (native EM+0x14E0/14E4/14E8 = 1, slot,
  `r[0x3B]`; PSP +0x1278/127C/1280). A second queued creation asserts on native.
- Sender: native `1001E397C(enemy, subtype, …)`, PSP `09ACD858`. Runs only in a network game,
  `putData` family 8, selector 0. Five subtypes; no other family-8 subtype exists on either side.

| Sub | Payload | Purpose | Key fields (both platforms) |
| --- | --- | --- | --- |
| 1 | 0x3C | full state | +4 slot, +5/+6/+8 action ids, +0xA u16, +0xC f32×3 position, +0x18 u16×3 rotation, +0x20 byte, +0x22..0x33 nine u16 part values, +0x34..0x3B state, +0x3D, +0x3E area nibbles, +0x3F flags |
| 2 | 0x38 | light state | +4 slot, +0x34/0x35, +0x36/+0x38 u16, +0x3A area nibbles, +0x3B flags |
| 3 | 0x3C | action change | +4 slot, +5/+6/+8, +0x34/0x35, +0x36/+0x38, +0x3B, +0x3C flags |
| 4 | 0x3C | authority handover / creation | +4 slot, +5/+6/+8, +0x20, +0x36/+0x38/+0x3A, **+0x3B new controller index**, +0x3C area nibbles, +0x3D flags |
| 5 | 0x14 | position snap | +4 slot, +6 u16, +8 area, +0xC f32×3 position |

### Sender and receiver layouts compared, including bitfields (V)

Equal sizes were not taken as proof. Every store in both senders and every bitfield read in both
receivers was matched by byte position:

- Native packs subtype 1's tail as a u32 at +0x3C: bits 8–15 = 0x8BC, 16–19 area, 20–23 second
  area or 0xF, bit 24 = 0x5B5, bit 25 = 0x778 bit 8, bits 26–29 = 0x5B2. PSP writes the same
  bytes individually: +0x3D = 0x774 (= native 0x8BC), +0x3E = area | second area << 4, +0x3F =
  bit0 0x4B9, bit1 0x638 bit 8, bits 2–5 0x4B6. Little-endian, the bytes are identical. Native
  receiver reads `ubfx` 8/8, 20/4, 26/4 and `ldrb +0x3F` bit 0; PSP reads `lbu +0x3D/+0x3E/+0x3F`.
- Subtype 2: native u16 +0x3A (area low nibble, second area bits 4–7, 0x5B5 bit 8) equals PSP
  bytes +0x3A (area nibbles) and +0x3B bit 0. Both receivers read +0x3A nibbles and +0x3B bit 0.
- Subtype 3: flags byte +0x3C on both (bit0 0x5B5/0x4B9, bit1 0x778/0x638 bit 8, bits 2–5
  0x5B2/0x4B6); +0x3B = 0x8BC/0x774.
- Subtype 4: native u16 +0x3C (area nibbles low byte; bit 8, 9, 10–13 flags) equals PSP +0x3C
  area byte and +0x3D flags byte. Both receivers store `r[0x3B]` as the controller index (native
  enemy +0x824, PSP +0x6DC) and recompute the controller flag (native +0x823, PSP +0x6DB).
- Part values +0x22..0x33: native `1001E8974` packs (u8 & 0xF) << 12 | u16 & 0xFFF for eight
  entries plus one u16; PSP `func_9ACE1D8` is the same packing. Native's sender asserts the
  ranges (< 0x10, < 0xFA1); PSP masks instead.
- Enemy field map: native − PSP offsets are 0xF0 in the low region (position 0x2F0/0x200,
  rotation 0x2E0/0x1F0, slot 0x2DA/0x1E6, area 0x38A/0x29A) and 0x148 in the network region
  (0x823/0x6DB, 0x824/0x6DC, 0x827–0x82E/0x6DF–0x6E6). Area numbers come from map data on both
  (native `10032EB48`, PSP `func_88C7774`).

**Result:** family-8 subtypes 1–5 are byte-compatible in both directions. No translation is
needed, unlike player subtypes 2 and 10.

### Creation, ownership and AI gating (V native, PSP structure matched)

1. **Creation and placement.** Each device creates the quest's large monster locally from quest
   data. Family 8 does not create a monster that already exists; it only queues one for an empty
   slot when a subtype 4 arrives.
2. **Networked enemies.** Enemy init `1001DF708` acts only when enemy +0x778 bit 1 is set. That bit
   comes from the per-species table byte +0x60 bit 0 (set at `1001DF690`). It is a species
   property, not a slot or size check (table contents not dumped).
3. **Initial authority.** If a queued creation matches the slot, +0x823 = (local index ==
   `r[0x3B]`). Otherwise +0x824 = 0 and +0x823 = (local index == 0). **Player 0 controls by
   default.**
4. **AI gating.** +0x823 (PSP +0x6DB) gates AI throughout the enemy code. A non-controller runs no
   AI and only applies received subtypes 1–5.
5. **Ownership transfer** (update `1001E1B1C`):
   - The controller, when its own hunter is absent or in another area (unless GameSys+0x2E == 7),
     picks a present hunter in the monster's area who is not in state 4/6. It clears +0x823, sets
     +0x824 to that index and **sends subtype 4**.
   - A non-controller takes control only when the recorded controller (+0x824) is absent and it is
     the lowest present index. It then sends subtype 4.
   - The receiver of subtype 4 sets +0x824 = `r[0x3B]` and +0x823 = (local index == `r[0x3B]`).
6. **Small versus large.** Only species with the table flag take part. Non-networked enemies run
   AI locally on every device and send nothing (I: small monsters, consistent with them not being
   reported as broken).
7. **Family-7 subtypes 3–8** (six-slot table, GOT `0x100618310`). All of their senders
   (`10026F414`, `100275938`, `100278F6C`, `1002770D4`, `1002B2E70`, `1002C1CEC`) are outside the
   enemy code range (`1001C0000`–`100200000`) and none touch EnemyManager. They are not part of
   monster authority or movement and remain blocked.

### Why the monster is stationary and misplaced under MHNet (V mechanism, I trigger)

MHNet removes every family-8 record. Consequences:

- **Position differs.** Each device spawns and places its own copy, and no subtype 1/5 ever
  corrects the other.
- **Non-controller is frozen.** The device that is not index 0 has +0x823 = 0 and runs no AI, so
  its copy stays where it spawned.
- **Controller freezes too (ownership deadlock).** When the index-0 hunter is not in the monster's
  area while the other hunter is, the controller hands over: it clears its own +0x823 and sends a
  subtype 4 that MHNet drops. The new controller never learns of it. It also never self-promotes,
  because the recorded controller (index 0) is still present. Neither device runs AI, so the
  monster is stationary on both.

This is missing ownership negotiation together with missing state records. It is not missing
initialization: creation is local on both devices. The trigger (which hunter reached the area
first) is inferred; it can be confirmed from existing native captures of dropped family-8
subtype-4 records, without a new run.

### Minimum implementation proposal (not implemented)

In `gameplay_filter.cpp`, forward family 8 unchanged in both directions only when all of these
hold:

- selector 0;
- subtype 1–5 at exactly 4 + {0x3C, 0x38, 0x3C, 0x3C, 0x14} bytes;
- slot `r[4]` < 20;
- for subtype 4, `r[0x3B]` < participants.

Everything else stays removed. That one rule restores the original handover, controller AI and
non-controller state application. No translation, arbitration, authority forcing or synthesized
records.

Risks to cover in tests and the physical run:

- Slot numbers must match on both devices for the same monster; the native diagnostics already
  record `r[4]`.
- Native asserts if a second creation is queued while one is pending. This is original behavior.
- PSP 12-bit part values ≥ 0xFA1 could reach native; check whether native's receiver asserts, as
  its sender does.

Deferred: damage, death, carving and rewards. They need monster authority working first.

### Stage4D.3B implementation (authorized)

- `gameplay_filter.cpp` forwards family-8 subtypes 1–5 unchanged in both directions only when the
  selector is 0, the record is exactly 4 + {0x3C, 0x38, 0x3C, 0x3C, 0x14} bytes, slot `r[4]` < 20,
  and for subtype 4 the handover index `r[0x3B]` < participants (the 6704 roster count; two
  hunters in Stage 4D). Frame header, vector and record order are unchanged. Every other family-8
  record, family-7 subtypes 0 and 3–8 and all other unsupported records are removed as before.
  There is no monster AI, ownership assignment, position correction, timer or synthesized record.
- Tests:
  - `monster_family8` (gameplay filter): all five subtypes, both directions, categories 2/3 with
    and without a vector, slots 0/7/19, byte preservation including subtype 1's bitfield bytes.
    Handover indices 0–5 (only 0–1 forwarded). Slots 20, 21 and 0xFF, wrong sizes, subtypes 0, 6
    and 9, and selector 1 are removed. A mixed frame of player, supply-box and monster records
    keeps order. Overrun stays malformed.
  - Native host: a PSP frame with subtypes 1 and 5 (an invalid-slot record removed) reaches
    `receiveUDP` unchanged. A native subtype-4 handover to index 1 reaches the wire, and index 2
    is removed.
  - Results: gameplay filter 2226 checks; core 31/31 (normal and ASan/UBSan); native host 2035
    (normal and ASan); hunter runtime 24 (normal and ASan).
- IPA `multiplayer/local/stage4d3b/MHFU_mhnet_stage4d3b_monster_sync_uuid_ipad.ipa`, runtime
  `4D.3B-monster-sync-1`, SHA-256 `09db1311d9fd8b656d1e4f0805bf03c3348969de46bb6c869e10201843214e65`.
  Only the dylib changed. The supply box, EOF drain and remote-close fixes, configuration, bundle
  identifier, 42 iPad patches, 15 observers, `hall.state` and unrestricted retention are
  preserved.
- Physical acceptance (operator): hunter gameplay and area synchronization PASS; PSP-first return to hall PASS; supply-box synchronization observed working; large monster synchronization observed working. Full combat, damage, monster death, carving, rewards and monster ownership transfer: pending verification.
- **Next objective after physical acceptance: iPhone 12 compatibility.** Reuse the shared MHNet
  implementation unchanged and first investigate the existing iPhone patch profiles in
  `patches/mhfu-ios.json` before any device-specific change.

## 25. Legacy Capcom reachability gate (iPhone 12 finding, corrected in the shared dylib)

- **Finding (V, native).** In the Online Gathering Hall entry state machine (`0x100217D18`,
  substate 0), the game calls `0x100457198` before `initMatchMaking` and `authenticatePlayer`
  (`0x100217E50`). That function runs `SCNetworkReachabilityCreateWithName("www.capcom.co.jp")` and
  `SCNetworkReachabilityGetFlags`, and returns 1 (reachable over Wi-Fi), 2 (cellular) or 0. Only 1
  continues; 2 and 0 set error substates 2 and 1. MHNet loads its configuration at the first
  `authenticatePlayer`, so on a network that cannot reach that host (for example a LAN without
  Internet) neither the configuration, the backend nor the local-network permission is ever
  reached. The iPhone 12 log (`4D.3B-monster-sync-1`, 9 lines, no `authenticatePlayer`) matches.
  This is not device-specific: the gate is unpatched code shared by every profile.
- **Correction (authorized, `4D.3B-reachability-gate-1`).** After the hooks install on the
  UUID-verified executable, the dylib rebinds the executable's two lazy symbol pointers
  (`__DATA,__la_symbol_ptr` `0x1006187D0` CreateWithName, `0x1006187D8` GetFlags). The wrappers
  call the real functions. A reference created for exactly `www.capcom.co.jp` is remembered. When
  its flags are queried, the adapter makes the same single-flight configuration decision that
  `authenticatePlayer` makes. Only if MHNet is selected are the flags reported as Reachable (so the
  gate returns 1). Otherwise, and for every other host, the real result is returned. Normal
  behavior without a usable configuration, PRO connection errors and iOS local-network permission
  handling are unchanged. No executable, layout or protocol change.
- **Tests:** host `test_reachability_gate`: valid configuration means MHNet, flags 2 and the owner
  started, and the later `authenticatePlayer` reuses the decision (one load, original not called).
  Another host keeps its real result and leaves the mode undecided. A missing configuration gives
  the real result, pass-through and the original `authenticatePlayer`. Native host 2045 checks
  (normal and ASan); hunter runtime 24. Dylib audit: no exports, no test symbols, no new
  framework dependency (`dlsym`).
- **IPA:** `multiplayer/local/iphone12_13_14_gate/MHFU_mhnet_iphone12_13_14.ipa`, SHA-256
  `14c733eb7a464e6d9772f850a9e98a67859006607414a214f199c3d28d6b6dbf`. The executable is unchanged from
  the first iPhone IPA (`e21c2085…`, 37 steps, 15 hooks); only the dylib was replaced. The earlier
  iPhone and iPad IPAs are preserved. Physical acceptance pending.

## 26. Automatic network configuration (runtime `4D.3B-auto-network-1`)

Finding that motivated it: copying one device's `mhnet.json` to another reproduces its `local`
address (owner preflight `not_found`, status 16, when no interface has it) and its `mac` (the PRO
server refuses the second login with "Already Existing MAC"), and the static `peers` list excludes
every player not written into it. Implemented without a new protocol, reusing PRO membership:

- **Required keys:** only `schema` and `server`. Every other key is optional; explicit values keep
  their previous meaning and validation (backward compatible).
- **Local IPv4** (`local` absent or `"auto"`): resolved by the owner at every session start
  (`select_local_interface`): the source address the OS routes toward the PRO server (UDP
  `connect` + `getsockname`, no traffic) when it is an active LAN interface and not the server;
  otherwise the unique active LAN interface sharing the longest prefix with the server. A tie fails
  (`endpoint_conflict`), none fails (`not_found`), both as a preflight start failure. Because it is
  per session, a network change is followed by the next join. Counted as `local_auto_selected`.
- **Virtual MAC** (`mac` absent or `"auto"`): `MHNetConfig/mhnet-mac`, generated once per
  installation (random, locally administered, unicast), written with exclusive create (0600, fsync;
  a failed write removes it), then reused. An existing invalid file is never overwritten; the
  configuration is refused (`invalid_mac`, pass-through). The config probe record reports only
  `local_auto` and `mac_auto` (2 = created now), never the address or MAC.
- **Peers** (`peers` absent or `[]`): discovery. PRO CONNECT/DISCONNECT membership is the source;
  any LAN unicast peer is admitted except this device's own address. Non-LAN, loopback and
  broadcast addresses are still refused, and identity checks (own MAC = `local_identity`,
  duplicates, session lifetime) are unchanged. A non-empty `peers` list keeps the allow-list.
- **Defaults:** `port` 27312, `nickname` "MHNet", `halls` {24000: MHP2Q000}, `lobby_udp`
  bidirectional, `questnet` true when lobby UDP is bidirectional (explicit `false` still disables).
- **Unchanged:** packet validation and filters, reachability gate, UI profiles, unrestricted
  diagnostic retention. Without a configuration file (or without `schema`/`server`) MHNet stays
  pass-through. No server-selection UI yet.
- **Verification:** core 31/31 (normal and sanitizer), native host 2101 checks (normal and ASan),
  hunter runtime 24. Physical acceptance pending.

## 27. Stage 4D.3C — native-to-native hall reentry (investigation)

Physical run, runtime `4D.3B-auto-network-1` (PPSSPP log
`multiplayer/local/auto_network_r1/ppsspp-mhnet-auto-network-20261205-162530.txt`; no native device
logs were supplied). PASS: automatic configuration, iPad + iPhone + PSP in one hall, both natives
staying after the PSP leaves, native-to-native quest. Defect: with PPSSPP only as the PRO server,
one native leaves the hall and returns; afterwards the hunters cannot see each other.

**PRO server timeline (verified):**

| Time | Event |
|---|---|
| 26:27 / 27:09 | iPad (.181, MAC 96:2e:…) and iPhone (.213, MAC 9e:f3:…) join `MHP2Q000`; the iPhone's join does not disturb the iPad |
| 28:00 | PSP leaves the group and stops playing (never returns) |
| 31:09 | iPad leaves group, closes PRO (hall exit) |
| 31:14.580 | iPad reconnects with the **same persistent MAC** and joins |
| 31:14.661 | **iPhone leaves and stops playing, 81 ms later**, with no user action |
| 31:32.130 | iPhone reconnects (same MAC) and joins |
| 31:32.165 | **iPad leaves and stops playing, 35 ms later** |

Each rejoin makes the device that stayed in the hall close its own PRO session. The game on that
device is then alone, so each hunter catalog shows a single name.

**Cause: MHNet identity management (`PeerRegistry` retiring list), not PRO, packet eligibility or
LobbyNet.** On the PRO DISCONNECT the staying device's session calls `PeerRegistry::remove`, which
moves the peer from `active_` to `retiring_` (`registry.cpp:143`). `release_retiring` exists but
has no production caller (only `registry_tests`/`hall_codec_tests`), so the entry stays for the
whole PRO session. The returning peer's CONNECT carries the same MAC, so `PeerRegistry::connect`
returns `retiring_identity` (`registry.cpp:116`). `Session` treats any non-ok connect as fatal:
`cleanup(status, membership, true)` (`session.cpp:135`) closes the control connection. That is the
leave seen on the server. The persistent MAC makes it reproducible every time; the explicit MACs
used before automatic configuration were just as persistent, so the defect predates 4D.3B-auto
and also applies to a PSP leaving and returning while a native stays. A related limit:
`kMaxRetiringPeers = 3`, so a fourth departure in one session makes `remove` return
`capacity_reached`, which is also fatal.

Not reached, so not implicated: 6101 presence, 6004/6005 identification, 6201/6202/6205 hall entry
and exit, and native participant table rebuilding. The session ends before any lobby traffic from
the returning peer is admitted. PRO membership itself behaves correctly: a clean DISCONNECT, a new
CONNECT with the same identity, and no "Already Existing MAC". Session generation and presence
sequence handling are per session and unaffected on the device that returns (it starts a new
session). Expected native evidence on the staying device: membership diagnostic
`retiring_identity`, followed by session closure (to be confirmed if the device logs are pulled).

**Minimum proposed correction (not implemented):** allow reconnection of a retiring identity.
- In `Session`'s CONNECT path, when the registry reports `retiring_identity` for the same MAC, call
  `registry_->release_retiring(membership_, mac)` and then `connect` again.
- Removal has already run `refresh_transports` and advanced `routing_revision`, so PDP/PTP stamps
  from the old incarnation are rejected as before, and the returning peer is published as a new
  member (`publish_member_`, since it is not in `active_`).
- A different MAC on the same IP still meets the existing `endpoint_conflict` check, which needs
  the same treatment only if the retiring entry holds that IP: release the retiring entry with a
  matching IP before connecting.
- To remove the capacity failure, release the oldest retiring entry when `retiring_` is full,
  instead of failing the session.
- Tests: core session/registry tests for depart, rejoin and admit (with an old-incarnation stamp
  rejected), a fourth departure, and one native host scenario. No protocol change.

**Correction (authorized, runtime `4D.3C-peer-rejoin-1`).** Implemented in `Session`'s membership
path (`session.cpp`). The existing `PeerRegistry::release_retiring` is reused, and registry
semantics are unchanged:
- **Reconnection:** on PRO CONNECT, if no active remote entry matches by MAC, IP or the last five MAC
  bytes, every retiring entry that matches by MAC, IP or last five bytes is released first. Then the
  normal `connect` runs. This covers a peer returning with the same MAC and IP, and a new MAC
  reusing a departed peer's IP. Any clash with an *active* identity is not released and still
  fails closed (`identity_conflict`, `endpoint_conflict`, or `retiring_identity` when a retiring
  MAC claims an active IP).
- **Capacity:** on DISCONNECT, a full retiring list (3) releases its oldest entry before `remove`,
  so capacity never ends a healthy session.
- **No inheritance:** removal still runs `refresh_transports`, and both removal and release advance
  `routing_revision`. The old incarnation's PTP connection stays terminal with no resources, its
  outbound tickets stay invalid (queued entries count as `lobby_stale_peer` and are never
  translated), and its receive context stays invalid. The returning peer gets a fresh ticket and is
  published as a new member.
- **Diagnostics:** `SessionHealth::released_retiring`.
- **Tests:**
  - `session_tests`: rejoin with an old PTP handle and lobby encoding.
  - `lan_policy_tests`: IP reuse, five leave/rejoin cycles with the unaffected peer kept,
    active-clash fail-closed, and seven consecutive departures (`retiring_capacity`).
  - `native_owner_tests`: stale ticket and receive context after rejoin.
- **Results:** core 31/31 (normal and sanitizer), native host 2101 checks (normal and ASan), hunter
  runtime 24.
- **IPAs:** `multiplayer/local/peer_rejoin_r1/`.
  - iPad `MHFU_mhnet_ipad_peer_rejoin_r1.ipa`
    (`ef88e9492d9579208b8d6afd69682143631c6270bfef9a83e1f94f9cfb46ef4a`).
  - iPhone `MHFU_mhnet_iphone12_13_14_peer_rejoin_r1.ipa`
    (`80555f5e6806bef0bade36efaf15c2b99aff4034e7220bb5ebc5c9b04f683236`).
  - The same dylib in both (`3d3ebae203da3f2269e0af092525cbcd90b8f3213518fdb3b0fca64c538b5c05`).
  - Shared automatic configuration `mhnet.json` (`e50f2f41…`).
  - Physical acceptance pending.

**Reported regression after `4D.3C-peer-rejoin-1` ("natives lose each other when the PSP leaves"):
not a regression, the PRO server exited.** Log
`multiplayer/local/peer_rejoin_r1/ppsspp-mhnet-peer-rejoin-20261205-165409.txt` (no device logs
supplied):

| Time | Event |
|---|---|
| 56:37.882 / 56:38.220 | PSP leaves group, `sceNetTerm` (the game's normal hall exit) |
| 56:38 to 56:41 | Both natives stay connected; no MHNet-initiated leave |
| 56:41.648 | Both natives "left/stopped" **in the same millisecond** as `AdhocServer: Shutdown complete`, then `UPnPService` end and `Leaving main` |

So PPSSPP itself quit, taking the built-in PRO server with it, and the server closed both native
sockets. In the accepted 4D.3B-auto run, PPSSPP kept running after the PSP's identical
`sceNetTerm` (28:01) and the natives stayed connected until 32:47.

The 4D.3C code was not even exercised. A single DISCONNECT with an empty retiring list runs the
previous `remove` path unchanged. Release-on-CONNECT runs only on a CONNECT, and oldest-entry
eviction only when 3 entries are already retiring. Neither happened. The unaffected-peer tests
pass because no MHNet defect exists to reproduce, and server shutdown is outside `Session`.

**Follow-up check (macOS unified log, operator reports PPSSPP was not deliberately closed):**
- **Correct log:** the only PPSSPP process after the 4D.3C IPAs were built (16:47) is pid 670. It
  ran 16:54:09–16:56:42 (kernel: runtime 2:31), which matches this log exactly. No PPSSPP process
  ran after it. The previous process (pid 99787, 16:42–16:46) predates the 4D.3C build.
- **What triggered shutdown:** at 16:56:41.579 PPSSPP's AppKit logged `trackMouse send action on
  mouseUp` and `SDLWindow … windowShouldClose: prevented close`. The window's close control
  received a mouse click; SDL turns that into its quit event. 69 ms later came the orderly
  shutdown: AdhocServer teardown, then `Leaving main`, then `proc_exit`.
- **No crash and no preceding error:** there is no crash report, and the only error after 54:20 is
  the PSP game's own `PdpSend(-1)` on its already-deleted socket during `sceNetTerm`, which is
  harmless. Universal Control activated a Mac screen edge at 16:56:36, so the click may well have
  been inadvertent.
- **Both earlier runs ended the same way:** the accepted 4D.3B-auto run (16:32:47) and pid 99787
  (16:46:44) were also closed through the window's close control.

Conclusion unchanged and verified: the natives were disconnected by the PRO server process ending,
not by MHNet.

Operating note: the PPSSPP instance acting as PRO server must stay open for the whole session.
When the PSP player wants to leave, they leave the hall in game rather than quitting PPSSPP. No
correction proposed.

**Reproduction 2 (17:10 run, `ppsspp-mhnet-peer-rejoin-20261205-171051.txt`):**
- **PRO server:** stays up. The PSP leaves at 11:57.468; the iPhone and iPad stay in the PRO group
  until 12:40.230 and 12:43.094 (their own leaves, about 43 s later); the server shuts down at
  12:58. Neither native disconnected from PRO when the PSP left.
- **Device logs:** the logs for this run are `mhnet-native-20261205T220925Z-38675` (iPad, MAC 96:2e)
  and `…221004Z-30948` (iPhone, MAC 9e:f3). Both recorded through the whole session. The pair
  `…215453Z`/`…215542Z` belongs to the 16:54 run.
- **Join order:** PSP, then iPhone, then iPad. The iPhone is the senior native.
- **iPhone (the failing side):**
  - PSP removal at +0: the hall table drops f83c (game 6205 processing) and the adapter roster goes
    3→2. The owner issued a single roster update; there was no membership event for the iPad
    (owner `roster=2` total, `rejected_peers=0`, registry untouched).
  - +0.9 s: the hall table drops 962e (the iPad) and the adapter roster goes 2→1. The summary
    counts `deletePlayer:=2` in that window (PSP and iPad), so the **game itself called
    `deletePlayer:` for the surviving iPad**. MHNet's presence retention did not hold it
    (`retained` stays 3, `expired` 0).
  - iPad presence refreshes on the iPhone stop at the PSP removal (last refresh 1 s before; none
    afterwards). The iPhone stays matched and connected to PRO until the user leaves 43 s later.
- **iPad:** after the PSP removal, roster 3→2, the hall table keeps 9ef3 (the iPhone), and presence
  refreshes and retention continue. It is unaffected until the iPhone's PRO leave.
- **Comparison:** in the accepted 4D.3B-auto run and the 16:54 run, the iPad joined before the
  iPhone. In the 16:54 run the iPhone (junior) kept the iPad and continued refreshing. The
  failure is on the *senior* surviving native, the one that takes over the hall after the PSP
  (the original first member) leaves.
- **Classification:** not PRO, PeerRegistry, retirement or session generation. The deletion
  comes from the original LobbyNet path on the new senior native, combined with presence crediting
  that stops for the remaining peer.
- **Still open (resolved below):** which caller issued the `deletePlayer:`.

### First-member departure: original logic and root cause (static and log trace)

- **The `deletePlayer:` callers:** the C facade `100457120` has exactly three static callers.
  - `100008018`: QuestNet peer status 6 (section 16). Gameplay only.
  - `1002C1E54`: the Quest/PlayerManager loop over QuestNet failure and departure bits
    (+0x179/+0x17B). Gameplay only.
  - `100228EE0`: the LobbyNet update `100228AF8` roster-acknowledgment watchdog. Each nonlocal
    status 1–4 record's +0x12C counter reaches 601 and is reset only by a native type-22 roster
    acknowledgment.

  In the hall, only `100228EE0` applies. The iPhone's two `deletePlayer:` calls in the window are
  this watchdog firing: one retained (`retained` 2→3) and one, for the iPad, erased.
- **No hall owner or senior role:** the hall paths (6201/6202 join, 6205 leave, 6101 minidata, slot
  sync `100229F10` first-free, the type-22 acknowledgment sent by every member every 15 updates)
  are symmetric. The owner and host fields are quest-room fields (B+0xA8/+0xB8), and room
  heartbeats are owner-based (section 5). Nothing in the hall makes the earlier-joined hunter take
  over duties when the first member leaves. The join-order hypothesis is **not supported**.
- **Packets MHNet does not carry:** native type-22 roster acknowledgments (6402 body 108,
  translation status 20, 84 on the iPhone) have no PSP equivalent and are rejected by design. So
  between two natives the watchdog fires periodically for every remote, and MHNet's compatibility
  presence retention is what keeps each peer alive. 6202 and 6205 suppression only affect joins and
  voluntary leaves. Nothing else needed for a departure is suppressed.
- **Root cause (MHNet presence lifetime):**
  - When the PSP leaves, the owner publishes the new roster. `Adapter::publish_locked` sees
    `changed` (count and routing revision) and calls `invalidate_receive_locked()`.
  - That revokes **every** peer's presence: credited/pending/watching cleared,
    `silent_ticks = 601`, sequence state reset, `receive_acknowledged_ = false`.
  - The surviving iPad must re-earn credit: the receive barrier re-acknowledges, then a new
    admitted 6101 arrives, then a presence tick.
  - If the native watchdog for that peer fires inside that window, the retention test
    (`credited && silent_ticks < 601`) fails and the peer is erased. On the iPhone it fired 0.9 s
    after the PSP removal.
  - On the iPad the iPhone's timer fired later, after credit was restored, so it was retained
    (`retained` 3→4).
  - The outcome depends on each record's 601-update phase, not on join order, so earlier passes
    were favourable timing. The mechanism dates from the 4C.3D/4D.1.2 presence design; it is not
    introduced by 4D.3C, whose `session.cpp` path was not exercised.
- **Minimum justified correction (proposed, not implemented):**
  - In `publish_locked`, when only other peers change (same core generation, UDP epoch and lobby
    resource, and the surviving peer's MAC and incarnation unchanged), keep that peer's
    presence credit, silence count and sequence/transaction state, and rebind its `lifetime` to
    the new receive token.
  - Keep the receive revision bump and queue flush (stale datagram isolation). Fully invalidate,
    as today, on a generation, epoch or resource change, or on the peer's own new incarnation.
  - Departed and retired tombstones stay.
  - Review whether retention must also tolerate the few frames before the barrier re-acknowledges
    (`receive_acknowledged_` false).
  - Tests: three peers, remove one; a watchdog deletion for a surviving credited peer is retained
    both immediately after removal and after re-acknowledgment; the removed peer's queued and
    stale traffic stays rejected; a new incarnation still starts without credit.
  - No PRO, registry or peer-rejoin changes.
- **Code note:** the 4D.3B-auto → 4D.3C diff (session.cpp) leaves a single PSP DISCONNECT on the
  previous path, so the desync cannot come from that diff unless a CONNECT or a fourth departure
  occurred.

### Stage 4D.3C surviving-peer presence correction (authorized, runtime `4D.3C-peer-presence-2`)

- **Change (`native_adapter.cpp`, `publish_locked`):** on a roster change with the same core
  generation and lobby resource, each presence record whose ticket matches the current session
  generation and a remaining peer's MAC **and** incarnation is carried over: credit, silence count,
  sequence/transaction and departed/retired tombstones, rebound to the new receive token. A record
  whose credit belonged to an older receive token keeps only its tombstones. Departed peers'
  records are dropped; new or returning incarnations start with an empty record.
- **Unchanged:** the receive revision bump, receive and outbound queue flush, stale-token and
  stale-ticket rejection. A UDP lifetime change (`advance_udp_epoch_locked`), a session generation
  change or a core generation/lobby resource change still clears all credit.
- **Barrier window:** `presence_carried_` (cleared by every full invalidation and by
  `flush_receive`) lets the watchdog retention check and the silence counter run for carried
  records before the receive path re-acknowledges, so a watchdog firing immediately after a
  departure keeps a credited survivor, and a silent survivor still expires after 601 updates.
  New stat: `presence_carried`.
- **Not changed:** the original watchdog, type-22 handling (no fabrication), PRO membership,
  `session.cpp` peer-rejoin.
- **Tests (`native_presence_tests.cpp`, `survivor_presence`):** four hunters with C removed (A and B
  keep credit, silence 50 and incarnation, and are retained by an immediate watchdog call);
  old-token and departed-ticket traffic rejected; A's replayed announcement does not refresh;
  C returning (addition) keeps A/B and gives C no credit; a carried silent peer expires after 601
  updates; three hunters with B removed; UDP reopen and core generation/lobby resource change
  still reset. Core normal + sanitizer (31/31), native host normal + ASan (2101 checks), hunter
  runtime (24) pass.
- **IPAs:** `multiplayer/local/peer_presence_r2/` (same dylib in both).
- **Physical result (operator report):** three-hunter hall synchronization works and the PSP
  leaving no longer disrupts the remaining native hunters. Native-to-native re-entry after a
  departure was not separately reported for this runtime.

## 28. Stage 4D.3D — empty gathering hall initialization (investigation)

- **Path:** hall selection → `setMatchProc 1` → adapter `pending` (flag 0) → owner PRO
  connect/login/join of `MHP2Qnnn` → owner delivers `ResultKind::joined` with the PRO roster →
  `Adapter::deliver` (`native_adapter.cpp`, `joined`/`roster` case).
- **Root cause:** that case reports success only when `r.remote_count >= 1`. A join into an
  empty PRO group (0 remotes) sets `joined_waiting`: alias in entry 0, count 1, `matchingFlg` NO,
  first flag stays 0 (pending), so the game keeps showing the search. The first later `roster`
  result with a remote sets `matched`/flag 2, which is why both hunters enter at once when a
  second one joins. `check_deadline_locked` also fails `joined_waiting` after 15 s (flag -1).
- **Logs (`4D.3C-peer-presence-2`, both natives):** iPad gen 4 and iPhone gens 4/5 show
  `attempt=3 roster=1 matching=0 first=0` after the PRO join, then `attempt=4 roster=2 first=2`
  5.7–6.1 s later when the other hunter joined. The PRO join itself succeeded (`pro_joined=1`).
- **Original logic:** the iOS GameKit path requires two players (`matchMaking:` min 2; state 6
  sets flag 2 only for roster count > 1, otherwise recovery to state 11, flag -1). The rule was
  copied from that path in 4C.2.1 (`STAGE4C2_1_NATIVE_ADAPTER.md` transition table). The PSP
  ad hoc hall it replaces has no minimum: a PSP joins an empty PRO group alone (4C.2.4D:
  PPSSPP already alone in `MHP2Q000`).
- **A single-member match is already supported:** after other hunters leave, the same natives
  stay `matched` with `roster=1 matching=1` (e.g. iPad gen 4–6) and the lobby, receive barrier
  and presence paths run with zero remotes.
- **Minimum correction (implemented, see below):** in `Adapter::deliver`, a PRO `joined`
  result moves `pending` → `matched`, flag 2, whatever the remote count (PRO membership is
  confirmed by the join). Later `roster` results add peers as today. `joined_waiting` and its
  deadline become unreachable for joins; enum and handling can stay. Update the two tests that
  expect `joined_waiting` (`native_adapter_tests.cpp:148`, `native_owner_tests.cpp:320`) and add
  a test: solo join → matched, then a remote added and removed with no generation change. No
  PRO, owner, session, peer-rejoin, presence or network configuration changes.

### Stage 4D.3D solo hall correction (authorized, runtime `4D.3D-solo-hall-1`)

- `Adapter::deliver`: a `joined` result (only accepted from `pending`, i.e. after the PRO join is
  confirmed) sets `matched`, flag 2, `matchingFlg` YES with any remote count. `roster` results
  are still rejected while `pending`, so nothing reports success before PRO membership. Failure,
  lost, closed and the 15 s deadline before the join are unchanged. GameKit mode is untouched
  (the adapter is MHNet-only).
- Tests: `native_adapter_tests` `solo_join_success` (solo entry, stays matched past 15 s,
  peer joins, four hunters, all remotes leave, peer re-enters in the same generation, failed PRO
  join gives flag -1, no join still times out); the deadline case for a solo join now expects
  success; `native_lobby_tests` (solo join is matched, broadcast ticket valid, no peer ticket);
  `native_owner_tests` (PRO join with an empty group matched, then peers join and leave). Core
  normal + sanitizer 31/31, native host normal + ASan 2101, hunter runtime 24.
- IPAs: `multiplayer/local/solo_hall_r1/` (same dylib in both).
- Physical result (operator report): PASS on `4D.3D-solo-hall-1`; independent entry into an
  empty gathering hall works.

## 29. Stage 4D.3E — gathering hall item, Guild Card and Felyne Comrade exchange (investigation)

Sources: cached decompilations only. PSP event-9 handler `0889B1A4` and native `10022AAF0`
(`local/stage4b43/psp-4b44.txt`, `native-4b44.txt`); central producers PSP `0889D8A8` and native
`1002293A0` (`local/stage4d1/psp.txt`, `native.txt`); subtype 11/13 handlers `09AB0F60` /
`1002A868C`/`1002A8720`/`1002A874C`. No new extraction. Payload sizes below are nested X
payloads (X length minus the 12-byte PSP / 20-byte native X header). C = confirmed in both builds'
code, I = inferred, U = unknown.

### Shared transaction mechanism (items and Felyne Comrades)

- Both exchanges use one per-local-player transaction block (PSP player +0x5C8.., native
  PlayerManager player +0x6E4..): state byte (+0x5C8/+0x6E4: 0 open, 0xFF giver completed,
  1 recipient success, 2 recipient failure), partner identity (+0x5CE MAC6 / +0x6EA alias16),
  item id u16 and quantity u16 (+0x5CA,+0x5CC / +0x6E6,+0x6E8), Felyne slot index (+0x5D8 /
  +0x6FC) and a 16-byte Felyne token (+0x5DC / +0x700). C.
- The giver validates the request: sender identity equal to the stored partner, the echoed
  values equal to the stored offer, state still 0. Then it completes once (state 0xFF), replies
  status 0, and otherwise replies status 1. Either way it clears the block and calls
  `0889D608`/`0889D6EC` (native `10022D8E8`/`1002292F4`), I: ends the exchange mode. C.
- The recipient's result handler does **not** check the sender; it trusts the reply (C), so exact
  directed delivery matters.
- Replies go back to the sender as directed 0x6404 (producer with a destination); a null
  destination broadcasts 0x6402. Producers refuse in LobbyNet states 0/1/5. C.
- Guild Cards use a separate GuildCard-singleton chunk protocol (below), not this block.

### Item exchange (X types 6, 7, 8)

| Type | Direction | Payload (both) | Receiver action |
|---|---|---|---|
| 6 | giver → recipient | 4: u16 item, u16 qty | store offer, start receive action (`09AAEF70`/`1002A5B9C`, state 5/0x10): I, the accept prompt |
| 7 | recipient → giver | 4: u16 item, u16 qty (echo) | check partner, item, qty, state; check availability (`088568AC`/`100201A88` ≥ qty, I); remove qty from the giver (`088D72A4`/`10028C16C` with −qty); reply 8 status 0, else 8 status 1 |
| 8 | giver → recipient | 8: u16 item, u16 qty, u32 status | status 0: add qty, notification 0xD with the item; else state 2 |

- Semantics: a move. The giver's inventory is debited when it accepts 7, before 8 reaches the
  recipient; a lost 8 loses the item (original behaviour). C.
- Rejection/cancellation and timeout are not network messages: no 7 is ever sent, and the local
  receive-action state machine ends the exchange. I; its timer is U.
- Eligibility: the giver's availability check at 7 is the only network-side restriction seen;
  menu-level eligibility (which items can be offered) is in the UI and was not traced. U.
- The item id is carried as a raw u16 on both platforms. Equal numbering of the PSP and iOS item
  tables is likely (same game data) but not verified. U, to check before enabling.

### Felyne Comrade exchange (X types 17, 18)

| Type | Direction | Payload (both) | Receiver action |
|---|---|---|---|
| 17 | requester → owner | 16: token (+0x5DC / +0x700) | check partner, token, state; reply 18 status 0 and mark complete, else 18 status 1 |
| 18 | owner → requester | 0x88: 0x70 comrade record, 0x12-byte owner hunter name at 0x70, u32 status at 0x84 | status 0: store the record in the requester's preselected slot (+0x5D8 / +0x6FC) and show "received" with the comrade's name-table entry; else state 2 |

- The 18 producer serializes the owner's comrade slot (PSP GameSys+0x69BEC + slot×0x70, native
  GameSys+0x67300 + slot×0x70), so the stride is the same. Both builds sanitize the **same**
  offsets before sending: byte 0 cleared, 0x12, 0x14, 0x22, 0x24, 0x25, 0x2A and 0x4A zeroed, and
  the low byte of the u16 at 0x20 forced to 0x55. The PSP copies field by field and native uses
  memcpy, so the record layout is identical by construction (I, strong). The owner name comes
  from GameSys+0x4A0 (PSP) and GameSys+0x4A4 (native), 0x12 bytes, as in the hall roster.
- Semantics: a move. On status 0 the owner deletes its slot (`088511B4` / `1001FC998`) and logs
  the transfer with the partner's roster entry (`09C279F0` / Training `425DEC`) before 18 is
  delivered. C. The requester registers the comrade (PSP: direct copy, type byte 8 for slots 0–2
  and 4 otherwise, counter at +0x10 cleared, per-slot flag cleared; native: Training
  `10022E0B8`). Save persistence follows the game's normal save. I.
- No fragmentation: one 0x88-byte payload.
- How the requester learns the owner's 16-byte token and picks the slot (the offer step) is not a
  separate PSP network type in 0–18, so it is UI/local state, or a field of an earlier exchange.
  U. It is needed only to explain a failure; the network contract is 17 → 18.

### Guild Card exchange (X types 0–3, 16; related 4/5)

- Type 2 (chunk 0, broadcast after join completion) starts the automatic exchange. The receiver
  stores the chunk in GuildCard (`088FC934` / `1003D1E24`, last args 1 and is-16) and acks with 3.
  For type 2 chunk 0 it also sends its own card back as type 16. Type 3 ack: chunk index 5 commits
  the card (`088FC848` / `1003D1DBC`); otherwise send chunk index+1 as type 2. Type 0/1 is the same
  chain without reciprocation (I: explicit send) and with ack 1. The GuildCard-busy flag and hall
  states 4/5 suppress receipt. C.
- Chunks 0–5. PSP: 8-byte save id (GameSys+0x679A0) + 0x2E0 data (chunk 5: 0x218) from GameSys
  +0x67758 + u32 index + u32 aux: payload 752 (0x2F0), block 0x1078. Native: 8-byte save id
  (GameSys+0x6511C) + 0x2DC data (chunk 5: 0x1C0) from GameSys+0x64ED8 + 2×u32: payload 748
  (0x2EC), block 0x100C. C. The blocks differ by 108 bytes and every chunk boundary shifts by
  4×index, so a chunk of one platform does not map to the same chunk of the other.
- Card recognition is passed the save id (I: existing-card update by save id); the field map of
  the 0x1078/0x100C blocks (identity, statistics, platform-only fields) is **not** in the cache.
- Types 4/5: request/reply of an indexed fixed block (static table PSP 0x08A5C560 / native
  0x10080A2E0, 0x2E0 each, indices ≥ 0x24 only 0x80 bytes) copied into an outstanding buffer at
  LobbyNet +0x1B04/+0x2118. Purpose U; same 0x2FC X size.
- Native-only types 19–23 (PSP switch ends at 18): 19/20/21 drive a native state machine
  (`1003DF100`), 22 is the roster acknowledgment, 23 sets LobbyNet+0x2108. Not exchange-related.
- Types 11/12/13 (u16 payload) are seat-index requests and replies (seat table +0x628 / +0x7FA,
  LbManager state 0x14). Not part of the exchanges.

### MHNet compatibility

- **Filtering:** `convert_hall_record` allows only 0x6402 types 9/10/14 and 0x6404 types 14/15.
  Types 0–8, 16, 17 and 18 return `unsupported_schema`, so every exchange is dropped in both
  directions, native-to-native included (all native traffic is converted to the PSP wire form).
  This explains the open "native item gift not received by PSP" note (4C.3D).
- **Size classification:** `inspect` accepts message bodies only for payload 16 or 1. Item
  payloads 4/4/8 and Felyne 18 (0x88) are refused as malformed before the type check. Felyne 17
  (16 bytes) passes sizing but fails the allowlist.
- **Size limit:** the 768-byte body cap fits items and Felyne (largest: native 18, body 180).
  Guild Card/type-5 bodies are 788 (PSP) and 792 (native), above the cap; the 8192-byte datagram
  and queue limits are not a problem.
- **Directed delivery:** 6/7/8/17/18 travel as 0x6404 with the lobby and X destinations set to the
  partner. The codec already requires the X destination to repeat the outer one and converts both
  through the registry (MAC6 ↔ alias16). The givers compare the converted sender with the partner
  they stored from their own roster table (MAC on PSP, alias on native), so consistent registry
  mapping is enough. Recipients do not check the sender, so no exchange record may ever be
  broadcast or rerouted.
- **Field comparison:** items and Felyne 17 are the same bytes on both platforms. Felyne 18 is the
  same 0x88 bytes by construction (same record stride and sanitization). Guild Cards differ in
  layout and chunking and need a field map that does not exist yet.
- **Loss:** both moves debit the giver before the result is delivered (original behaviour).
  MHNet must not drop or reorder 7/8/17/18 once admitted (no queue eviction for these records).

### Minimum implementation proposal (not implemented)

1. **Items and Felyne (codec-only, no new state):** classify 0x6404 message payloads 4 (types
   6, 7), 8 (type 8), 16 (type 17) and 0x88 (type 18). Allow exactly those type/size pairs,
   directed only (0x6404, outer and X destinations equal and a registered peer), payload copied
   bit-exact. Keep everything else rejected. Exempt these records from drop-oldest eviction.
   No synthesized acknowledgments, inventory or comrade handling. Before enabling, check
   statically that the PSP and iOS item-id tables match, and confirm the Felyne record fields at
   one or two offsets (name, level). Tests: round trip for each type in both directions, wrong
   sizes and broadcast forms rejected, a three-hunter hall with directed delivery only to the
   partner.
2. **Guild Cards (separate stage, needs more analysis first):** a focused static extraction of the
   GuildCard block layout on both builds (writer at GameSys+0x67758/+0x64ED8 and the card viewer)
   to build a field map, then a design for converting a whole card. The chunk boundaries differ,
   so conversion needs per-sender reassembly of all six chunks while the receiver's real acks pace
   delivery, plus a raised body cap for these records only (≥ 792). It is deferred until the map
   exists, because equal chunk counts do not establish compatibility. Types 0/1 follow
   automatically once 2/3/16 work; 4/5 stay rejected until their purpose is known.
3. Everything else is unchanged: accepted gameplay, automatic network configuration, presence,
   peer rejoin, solo hall, UI profiles and diagnostic retention.

### Stage 4D.3E.1 implementation: item and Felyne exchange (runtime `4D.3E1-exchange-1`)

**Targeted verification (before implementation):**
- **Item ids:** the item-add routine on both builds (PSP `088D72A4`, native `10028C16C`
  "stackItem") bounds ids at < 0x4ED, treats id 0x80 as a no-op and reads 24-byte rows (max carry
  at +3) from PSP 0x0899D2B8 / native 0x100708DB0. All 1261 rows are **byte-identical** between
  the PSP RAM image and the iOS executable, so ids and per-item limits match. The availability
  check (`088568AC`/`100201A88`) is the pouch count of that item, so the giver must still hold the
  quantity at accept time. Over-carry clamping on receipt is the original behaviour on both builds.
- **Felyne record:** the receivers copy the full 0x70 record into slot < 13. The PSP
  `0889BCB4` does this field by field (u8/u16/u32 at the same offsets), native Training
  `10022E0B8` with memcpy. Both then set byte 0 to 8 (slots 0–2) or 4, clear the u16 at +0x10 and
  register the comrade. Both CPUs are little-endian. The record is compatible as serialized.
  Minor difference: the PSP clears its per-slot flag for every slot, native only for slots 0–2
  (local bookkeeping, not carried).
- **Sizes, routing, repeat:** 0x6404 only (repeat 0, status 0, outer destination = X destination =
  a registered peer). PSP bodies 38/38/42/50/170 and native 46/46/50/58/178 for 6/7/8/17/18.
  Producer state gates (LobbyNet state not 0/1/5) are the game's own and are unchanged.

**Implementation:**
- `lobby_codec.cpp`: 0x6404 message bodies with payload 4, 8 and 0x88 are classified (payload 16
  already was). `exchange_variant` allows exactly 6/4, 7/4, 8/8, 17/16 and 18/0x88 on 0x6404,
  both directions. The payload is copied byte for byte and only the identities are converted.
  The 0x6402 forms and every other type/size pairing stay rejected, as do Guild Card types.
- `native_lobby.cpp`: `outbound_lobby_eligible` admits exactly these native variants.
  `native_lobby_critical` marks them critical, so the inbound queue evicts movement before them
  and never evicts one exchange step for another (a full queue of critical records drops the
  newcomer, counted, as for announcements). The outbound queue never evicts. FIFO order is kept.
- No acknowledgments, retries, inventory or comrade handling: the game's own transaction runs
  end to end. Native-to-native exchanges use the same path (native → PSP wire → native).
- **Tests** (`hall_codec_tests` `exchange_messages`): all five types in both directions, item
  ids and quantities, status values, a byte-exact Felyne result. Four-hunter directed delivery to
  peers 3 and 4. Broadcast forms, unknown and departed recipients and X/outer destination
  mismatch rejected. Wrong type/size pairings and truncated records rejected. Outbound
  eligibility and the critical flag. Queue pressure: four exchange steps evict four movement
  records, keep their order, and a fifth critical record is dropped rather than evicting a step.
  Core normal + sanitizer 31/31, native host normal + ASan 2101, hunter runtime 24.
- **IPAs:** `multiplayer/local/exchange_r1/` (same dylib in both). Physical acceptance pending at the time; item exchange was then PASS on `4D.3E1-exchange-2` (see physical results below), and Felyne Comrade exchange PASS on `4D.3E2-guildcard-2` (§32, §34 summary).
  Assumption for the physical test: the game sends offer 6 as directed 0x6404, like every reply.
  A broadcast 6 would still be rejected and would show up as `unsupported_schema`/`malformed`
  in the diagnostics. Guild Cards remain for Stage 4D.3E.2.

### Stage 4D.3E.1 physical failure and correction r2 (runtime `4D.3E1-exchange-2`)

**Failure (exchange_r1).** Observation: the iPad tries to give a Potion to the PSP hunter; the
give list shows the other hunter greyed out and refuses it. Only log after the r1 build: PPSSPP
`local/peer_rejoin_r1/ppsspp-mhnet-peer-rejoin-20261205-185021.txt` (18:50:21–18:53:07 local, one
native peer, no quest). The PSP received the iPad's 0x6101 about twice a second until 52:00.689 and
none for the remaining 67 s, while the iPad's 0x6402 position (74 B) and keepalive (24 B) traffic
continued. No exchange datagram either way. The native log `mhnet-native-20261205T235038Z-38732.log`
was not found on the Mac (newest native log in Downloads: 22:47Z).

**Give-list predicate (C, identical in both builds).** List draw PSP `08829B58` → `0882A8B8`,
native `1003A66xx` → `10036FE24`; confirm PSP `0881CB2C`, native `10036F6D4`. They read only the
other hunter's participant-record lobby status (PSP minidata 0x9F = record+0xBF, native 0xB9 =
record+0xE1): 5 → name drawn with attribute 10 (grey) and confirm refused (sound 0x15); 0 → empty
slot; anything else selectable. Native confirm also refuses when its own status is 5. No item,
transaction-block or offer field is read. The status is written only to the local record (PSP
`0889CF34`, native `100229268`); value 5 comes only from the departure commit (PSP `0889ACC0`,
native `10022CF94`). A peer record changes only by copying that peer's 0x6101 (PSP `0889C2F0`,
unconditional) or at first insertion by 0x6201 (`0889C914`, adds only if absent, never updates).
MHNet copies the status byte unchanged. **No status 5 could exist in the logged run, so the grey
entry is not explained by the available evidence (U).** The predicate is left untouched.

**Offers are published in minidata, not by an X type (C).** After a hunter is chosen, the giver
writes partner identity, item and quantity into its own participant record and resends 0x6101
(PSP `0889D3FC` + `0889D6EC`; native `10022DBB8` + `1002292F4`); Felyne offers write the 16-byte
token and partner (`0889D504` / `10022DC54`). The recipient detects an offer addressed to itself by
scanning records (PSP `0889D7E8` item / `0889D848` Felyne; native `10022DCE4` / `10022DD34`, polled
from PlayerManager `1002A6828`), prompts (native `1003854FC`, carry-capacity check) and then sends
X 7. The clear (`0889D608` / `10022D8E8`) zeroes partner, item and quantity but **keeps the token**.

| Minidata field | PSP | Native |
|---|---|---|
| Felyne token (16) | 0x7C–0x8B | 0x82–0x91 |
| Partner identity | 0x8D–0x92 (MAC6) | 0x93–0xA2 (alias16) |
| Item u16 / quantity u16 | 0x94 / 0x96 | 0xA4 / 0xA6 |
| Still unknown (must stay zero) | none | 0x7C–0x81, 0x92 |

**Root cause.** `convert_minidata` required zero across PSP 0x7C–0x9D / native 0x7C–0xB7 apart
from seat and room fields, so the giver's offer turned every 0x6101 into `malformed_record` for as
long as the offer stood (after any Felyne offer, for the rest of the session). The recipient never
saw the offer and its view of the giver froze, matching the log at 52:00.689.

**Correction r2 (`lobby_codec.cpp` `convert_minidata` only).** Token copied byte for byte in both
directions, also with no partner (original retention). Partner converted through the existing
registry with the room-owner routine (`map_header_identity`, MAC6 ↔ alias16). All-zero partner:
item and quantity copied as-is (the recipient tests partner == self first). Broadcast partner:
`malformed_record`. Partner not a current member (departed or unknown, `missing_membership`):
partner, item and quantity emitted as zero, token kept, status/presence translated, so an offer is
never redirected and the announcement still flows. Other registry errors propagate. Unknown native
bytes 0x7C–0x81 and 0x92 are still rejected; X 6/7/8/17/18 handling is unchanged.

**Tests** (`hall_codec_tests` `exchange_offer_minidata`): repeated 0x6101 through a whole item
then Felyne exchange (idle, standing offer, clear, token offer, token retained, offer to the local
hunter), statuses 2 and 3 with and without a room owner, both directions, datagram sizes 186/222,
native outbound eligibility, matching 0x6201 participants; unknown partner emptied, broadcast
partner rejected, unknown native bytes rejected beside a valid offer; partner removed from the
registry mid-offer over repeated announcements while an offer to a surviving hunter still maps.
Existing gap tests moved to the still-unknown native bytes. Core normal + sanitizer 31/31, native
host normal + ASan 2101, hunter runtime 24.

**IPAs** (`multiplayer/local/exchange_r2/`, only the dylib changed): iPad
`MHFU_mhnet_ipad_exchange_r2.ipa` `f534a1b851d7d349fef1d6686427b2c3e25ab35783ab71bec38c425e360b1186`,
iPhone 12/13/14 `MHFU_mhnet_iphone12_13_14_exchange_r2.ipa`
`93520f8ae1749728ffa8ab913910187c5615ed5be42a3633b03a39f6132c1945`, dylib
`c37b4993266012bae85fb07ea3ddafbf800f68bbb2233677cb93996ed8fb3f4b`. Physical acceptance pending;
the grey-entry question stays open.

### Stage 4D.3E.1 physical results (runtime `4D.3E1-exchange-2`)

| Case | Result |
|---|---|
| Gathering Hall item exchange, iPad → PSP | PASS |
| Gathering Hall item exchange, PSP → iPad | PASS |
| Native-to-native item exchange | PASS |
| In-quest item exchange | PASS with the existing implementation |
| Felyne Comrade exchange | Implemented; offline tests PASS; physical verification deferred (test hunters have not unlocked combat Felynes) |
| Guild Card exchange | Not implemented (Stage 4D.3E.2) |
| Three-hunter quest | Communication error observed; exact failure point unverified |

- **Correction:** the earlier read-only conclusion that the original game has no in-quest item
  exchange (QuestNet family 7 subtypes 3–8 treated as unrelated, LobbyNet producers refusing in
  gameplay status) is wrong. In-quest exchange works physically through paths MHNet already
  forwards; its exact protocol remains unidentified (U).
- The greyed-out give-list entry seen with exchange_r1 was not reproduced as a blocker with r2; its
  cause remains unexplained (status-5 predicate unchanged).

_Stage 4D.3E.2 physical: Felyne Comrade exchange PASS on `4D.3E2-guildcard-2` (see §32)._

## 30. Stage 4D.3E.2A — Guild Card structure mapping (investigation)

Baseline §29. Investigation only: nothing implemented, built or committed. FreedomUniteRecomp and
ModKit hold no Guild Card data. Sources: cached decompilations plus targeted extractions in
`multiplayer/local/stage4d3e2/` (gitignored): native `n1`–`n4`, PSP `p1`–`p5`, and the PSP
overlay at 0x09C2xxxx decompiled from `stage4b45/ULUS10391_1.01_0.ppst.raw` (that overlay is not in
the stage4b46 RAM image). Evidence labels as before: C confirmed in code, I inferred, U unknown.

### Location and size

- Card book and own card are contiguous in GameSys save data (C): book at GameSys+0x4A58,
  96 entries (0x60), followed immediately by the own card. PSP 0x4A58 + 96×0x1078 = 0x67758;
  native 0x4A58 + 96×0x100C = 0x64ED8. Per-entry index table (date stamp, flags; not transmitted):
  PSP GameSys+0x687D0, native +0x65EE4, stride 0x28.
- The PSP chunk store `088FC934` copies a received card into the book field by field, which gives
  the PSP field boundaries directly (C). The native side copies 0x100C bytes with one memcpy; its
  boundaries come from the writers and readers (C unless marked).

### Field map (PSP offset / native offset)

| PSP | Native | Size | Field | Conversion |
|---|---|---|---|---|
| 0x000 | 0x000 | 0x12 | Hunter name | copy |
| 0x012 | 0x012 | 2 | u16 from a save byte (+0x4C1 / +0x4C5); meaning U | copy |
| 0x014 | 0x014 | 2 | u16 from save +0x4C2 / +0x4C6 (I: weapon) | copy |
| 0x016 | 0x016 | 5×2 | u16 equipment ids, save stride 0xC (I: armour) | copy |
| 0x020 | 0x020 | 7×2 | Quest clear counters (summed /100 in `0887EBFC`; incremented in `08874C58`) | copy |
| 0x02E | 0x02E | 2 | padding | — |
| 0x030 | 0x030 | 4 | u32 accumulator capped at 999999 (`088795F4`); meaning U | copy |
| 0x034 | 0x034 | 0x62 | Greeting text | copy |
| 0x096 | 0x096 | 1 | byte copied by the PSP store; writer not found (U) | copy |
| 0x097 | 0x097 | 1 | byte from GameSys+0x44BC / +0x44C0 | copy |
| 0x098 | 0x098 | 1 | HR tier 0–6 (thresholds 0x46/0x7A/0xA7/0xC0/0x10F/0x164) | copy |
| 0x099 | 0x099 | 1 | padding | — |
| 0x09A | 0x09A | 3×2 | three u16 settings, zeroed at new game; native load copies their low bytes to GameSys+0xAE..0xB0; PSP reads 0x9A at `08B5A844`; meaning U | copy |
| 0x0A0 | 0x0A0 | 8 | 35-bit quest completion mask (award 0x29 needs 0xA4 == 7 and 0xA0 == 0xFFFFFFFF; native compares the u64 with 0x7FFFFFFFF) | copy |
| 0x0A8 | 0x0A8 | 7×4 | Training-quest best records, compared with a 7-entry threshold table for award 0x29 | copy |
| 0x0C4 | 0x0C4 | 7×0x12 | Partner names for training quests 0xFA1+ (`0887A950`) | copy |
| 0x142 | 0x142 | 6 / 2 | padding (alignment of the next u64) | drop / zero |
| 0x148 | 0x144 | 8 | Awards u64 bitmask (`088551F0` / `1002004E8`) | relocate −4 |
| 0x150 | 0x14C | 31×8 | Monster records | **repack** (below) |
| 0x248 | 0x244 | 8 | Save id: card identity, also sent before every chunk | relocate −4 |
| 0x250 | 0x24C | 23×4 | Time records A: u32, bits 0–14 equipment code (four base-12 digits), bits 15–31 time (`0887E320`, quest ids 0x5209+) | relocate −4 |
| 0x2AC | 0x2A8 | 20×5×4 | Ranked time records A (five per quest) | relocate −4 |
| 0x43C | 0x438 | 23×4 | Time records B (parallel to A) | relocate −4 |
| 0x498 | 0x494 | 20×5×4 | Ranked time records B | relocate −4 |
| 0x628 | 0x624 | 11×2 | u16 array indexed by a monster byte (×100 award check) | relocate −4 |
| 0x63E | 0x63A | 2 | padding | — |
| 0x640 | 0x63C | 10×0x88 | Hunting history (identical entries: +0/+1 date bytes, +2 u16 date, +4 type, +6 param; same builders `08858840` / `1002004E8`) | relocate −4 |
| 0xB90 | 0xB8C | 13×0x40 / 13×0x38 | Felyne Comrade snapshot (`09C26778` / `10042160C`) | **restride** (below) |
| 0xED0 | 0xE64 | 5×0x1C | Comrades-given log (`09C279F0` / `100425DEC`) | relocate |
| 0xF5C | 0xEF0 | 5×0x1C | Comrades-received log (`09C27C30` / `100425F0C`) | relocate |
| 0xFE8 | 0xF7C | 5×0x1C | Third comrade list keyed by name and level (`09C268D0` / `1004255A0`) | relocate |
| 0x1074 | 0x1008 | 2 | Given count (cap 0xFA) | relocate |
| 0x1076 | 0x100A | 1 | Received count (cap 0xFA) | relocate |
| 0x1077 | 0x100B | 1 | u8 counter (`088795F4` / `1003BC604`); meaning U | relocate |

Log entry (0x1C, both, C): +0 byte (comrade +1), +1 byte (comrade +0x16; list 3: level from
`088581C0`), +4/+5 date bytes, +6 u16 date, +8 name 0x12, +0x1A two bytes padding.

**Felyne snapshot entry** (C, same source slot layout: 13 slots of 0x70, PSP GameSys+0x69BEC,
native +0x67300): PSP +0x00..+0x0B = native +0x00..+0x0B (flags, two bytes, byte from +0x16, u16
level-derived values ×2, u16 from +0x2A, bytes +0x4B/+0x4A); PSP +0x0C..+0x0F padding; PSP +0x10
u32 = native +0x0C, PSP +0x14 u32 = native +0x10 (source +0x34/+0x38); PSP +0x18 name 0x12 = native
+0x14; PSP +0x2A 0x10 bytes = native +0x26 (source +0x60); padding PSP +0x3A..+0x3F, native
+0x36..+0x37. Only filled slots are packed from entry 0; the rest is zero.

**Monster record** (31 entries, stride 8, C): PSP +0 u8 flags (bit 0 from `08852F1C`, bits 1–2
and 3–4 tiers), +1 u8 not written (U), +2 u16 bits 0–13 count with bits 14–15 preserved (U),
+4 u16 time×10, +6 u16 time×10. Native +0 u32: bits 0–4 the same flags (bits 3–4 confirmed;
bits 0–2 I), bits 5–6 U, bits 7–20 count (capped at 9999), bits 21–31 preserved (U); +4/+6 the same
u16 values. Conversion is lossless for the known fields; the unknown bits have no counterpart.

**108-byte difference (C):** 4 bytes at 0x142 (PSP pads the awards u64 to an 8-byte boundary,
native does not) plus 13 × 8 bytes in the Felyne snapshot (0x40 vs 0x38 per entry) = 108. Every
field is accounted for; there are no platform-only fields, only different padding and packing.

### Transmission (both builds, C)

- X types 0/2/16 carry a chunk: payload = 8-byte save id (own card +0x248 / +0x244) + data
  (PSP 0x2E0, chunk 5 copies 0x218; native 0x2DC, chunk 5 0x1C0) + u32 transfer key (aux) + u32
  chunk index. PSP X size is fixed at 0x2FC (payload 752); native payload 748. The chunk-5 tail
  beyond 0x218 / 0x1C0 is not initialised by the sender (stack bytes) and the receiver ignores it.
- X types 1/3 are acknowledgments: payload 12 = {u32 result, u32 aux, u32 index}. On an ack below
  index 5 the sender sends chunk index+1 (same aux) to the acker; on index 5 it records the result
  in its 3-entry outgoing table (`088FC848` / `1003D1DBC`: state 2 and recipient identity match).
  This is the sender's result record, not a card commit (corrects §29).
- Type 0 = manual send (ack 1); type 2 = automatic chunk 0 after joining (ack 3), and the receiver
  of a type-2 chunk 0 sends its own card back as type 16. Senders refuse in hall states 0/1/5;
  receivers refuse while GuildCard is busy or in hall states 4/5.
- Arguments of the store: sender identity, save id, data, index, aux, auto (1 for types 2/16, 0
  for type 0), is-16 (unused in the store body).

### Reception, duplicates, registration and persistence (both builds, C)

- Ten reassembly slots (PSP 0x1090 each: MAC6, save id, u16 timeout 300, u16 chunk mask, aux,
  0x1078 buffer; native 0x102C each with alias16). Own save id → ignored (0). A slot is keyed by
  save id + aux; chunk 0 resets the mask; each chunk sets its bit and refreshes the timeout.
  Chunks for a complete slot are ignored (0). No free slot → 3.
- When all six chunks are present: if a card with the same save id is already in the book, it is
  overwritten at once (update; index-table date stamp refreshed; return 1). Otherwise an automatic
  transfer (types 2/16) is discarded (0): **automatic exchange only updates cards already
  registered.** A manual transfer stays complete in the slot, other complete slots with the same
  save id are cleared, the pending flag is set (PSP GuildCard+0xA728, native +0xA36C) and 2 is
  returned; the card UI then registers it.
- Registration (`088542EC` / `1001FF9E8`): match by name (0x12) and save id → overwrite; else the
  first empty entry (name[0] == 0); 96 full → 0. The book is part of the normal save data; no save
  call is made on receipt (I: persisted by the next game save).
- The card's identity is its 8-byte save id only; the store's update path does not compare names,
  registration does.

### MHNet audit

- Codec: types 0–3 and 16 return `unsupported_schema` on both keys; payload sizes 752/748 and 12
  are not recognised by the size classification either.
- Size: chunk message bodies are PSP 786 and native 790 bytes (D 20 + X length 2 + X header 12/20
  + payload), above the 768-byte cap (§29's 788/792 were 2 bytes high). Ack bodies are 46/54.
  Datagram and queue limits (8192) are not an issue.
- Native send eligibility (`outbound_lobby_eligible`) has no card or ack forms, so native card
  records are suppressed before sending.
- Routing: types 0/1 and later chunks are directed to one hunter; automatic chunk 0 (type 2) is a
  broadcast (§29); the destination of type 16 is I (the sender of chunk 0).
- Queue: a lost chunk or ack stalls the transfer until the receiver's timeout; card records must be
  exempt from drop-oldest eviction like the other exchange records.

### Cross-platform chunking constraint (C, arithmetic)

*Stage 4D.3E.2B (below) supersedes the conclusions of this subsection and of the proposal that
follows: one relay acknowledgment per direction removes the deadlock without reading game memory.*

The six chunks cannot be translated one by one, and the original acks pace every chunk:

- **Native → PSP:** PSP chunk 1 already needs native bytes from native chunk 2 (native data sits
  4 bytes lower after 0x142, so PSP chunk k ends 4k bytes past native chunk k). With one-to-one ack
  pacing this works only if the bridge on the sending native builds all PSP chunks from the
  sender's own card in its GameSys (the bytes the game itself sends), checks each native chunk
  against that copy, and forwards PSP chunk k only when native chunk k is sent. Acks map one to one.
- **PSP → native:** native chunk 4 ends inside snapshot entry 12, which lies in PSP chunk 5
  (PSP 0xE90+). After PSP chunk 4 only native chunks 0–3 can be built, but the PSP sends chunk 5
  only after a fifth ack. Without a bridge-generated ack or a repeated chunk this deadlocks, so a
  native recipient cannot receive a PSP-format card under the no-fabricated-acknowledgment rule.
- **Native → native:** native traffic is converted to PSP wire form, so the receiving native hits
  the same deadlock. A lossless native-to-native transfer needs the native layout on the wire
  (bit-exact, only identities translated), sent only to peers known to be native. MHNet's
  registry does not record a peer's platform, and a native-layout chunk must never reach a PSP
  (the PSP store uses the index for a memcpy offset). Converting through the PSP layout would also
  drop the unknown monster-record bits.

### Unresolved

- Meanings: 0x012, 0x030, 0x096, 0x09A–0x09F, 0x1077 (layout and conversion known).
- Monster-record bits: PSP +1 and u16 bits 14–15; native bits 5–6 and 21–31 (are they ever
  non-zero in real saves?). Native flag bits 0–2 assumed equal to PSP.
- Type 16 destination; card UI call site of registration; meaning of the transfer key (PSP
  `088900C4(…, 1) & 0xFFFF`).
- Timeout unit of the reassembly slot (300; I: frames).
- No card capture exists yet; every size above is from code, not traffic.

### Minimum implementation proposal (not implemented)

1. **Native → PSP manual exchange (types 0/1), directed only.** Bridge on the sending native:
   on native chunk 0 snapshot the own card (GameSys+0x64ED8), verify each native chunk equals the
   snapshot slice, convert the whole card once (table above), emit the matching PSP chunk per
   native chunk, translate acks one to one (result, aux, index copied). Raise the body cap for
   these records only (≥ 790). No synthesized packets; any mismatch drops the transfer.
2. **PSP → native and native → native:** blocked by the chunking constraint. Needs a decision:
   either allow one bridge-generated ack per transfer (PSP chunk 4, later replaced by the
   receiver's real results) or add a native-layout wire form with peer platform discovery
   (new infrastructure). Without one of these, only native → PSP is possible.
3. **Automatic exchange (types 2/16):** low value (updates existing cards only) and involves a
   broadcast; leave rejected until 1 and 2 are settled.
4. **Evidence first:** capture one PSP card (PPSSPP save state with a populated book) and one
   native card to confirm the unknown bits are zero and the chunk sizes on the wire.

### Stage 4D.3E.2B — Guild Card protocol relay (design and verification only)

Design only: nothing implemented, built or committed. Inputs: §30 field map, the native X handler
`10022AAF0` (cached `stage3b/decomp.txt`), PSP `0889B1A4`/`0889D8A8`, the native manual-send UI
(`1003BF3F0`), MHNet logs in the operator's Downloads, current PPSSPP save states.

**Acknowledgment semantics (C, both builds identical).** An ack (type 1 for type-0 transfers,
type 3 for types 2/16) carries {u32 result, u32 aux, u32 index}; result is the receiver store's
return (0 ignored/own card/already complete, 1 existing card updated, 2 stored or pending, 3 no
slot). The sender's reaction depends **only on the index**: below 5 it sends chunk index+1 with
the same aux to the acker, whatever the result; at 5 it writes the result into its outgoing table
entry (`088FC848` / `1003D1DBC`, matched by recipient identity), which the card UI reports. No
sender resends a chunk; the manual send arms a 300-tick UI timer (GuildCard+0x34) and sends chunk 0
to up to three selected recipients, each with its own aux (`System(1)`). So an intermediate ack
only advances the sender by one chunk and asserts nothing the game records; only the index-5 ack
carries a recorded outcome.

**Chunk dependency map (C, from the §30 byte map; script `gcmap.py`, scratch).** Data chunks:
PSP j = [j×0x2E0, …), native i = [i×0x2DC, …); monster-record repacking stays inside one record.

| Target chunk | Needs source chunks | Spill |
|---|---|---|
| native 0, 1 | PSP 0, 1 | — |
| native 2 | PSP 1, 2 | — |
| native 3 | PSP 2, 3 | — |
| native 4 | PSP 3, 4, **5** | native 0xE00–0xE4B (74 bytes, snapshot entries 10–12) |
| native 5 | PSP 5 | — |
| PSP 0 | native 0 | — |
| PSP 1 | native 1, **2** | PSP 0x5BC–0x5BF (4 bytes) |
| PSP 2 | native 2, **3** | PSP 0x898–0x89F (8 bytes) |
| PSP 3 | native 3, **4** | PSP 0xB74–0xB7F (12 bytes) |
| PSP 4 | native 4 | — |
| PSP 5 | native 4, 5 | — |

**One relay acknowledgment per direction is sufficient (verified by schedule).** The relay keeps
original ordering (target chunks 0…5 in order, one in flight) and forwards every real ack it can.

PSP sender → native receiver (relay on the receiving native):

| Source event | Relay action |
|---|---|
| PSP chunk 0–3 | build and deliver native chunk 0–3 |
| native ack 0–3 | forward as PSP ack 0–3 (index unchanged) |
| PSP chunk 4 (validated, buffered) | **relay ack: index 4, aux, result copied from native ack 3** |
| PSP chunk 5 | build and deliver native chunk 4 |
| native ack 4 | consume (the PSP already advanced); then deliver native chunk 5 |
| native ack 5 | forward as PSP ack 5 with the real result |

Native sender → PSP receiver (relay on the sending native):

| Source event | Relay action |
|---|---|
| native chunk 0 | deliver PSP chunk 0; PSP ack 0 → native ack 0 |
| native chunk 1 (validated, buffered) | **relay ack: index 1, aux, result copied from PSP ack 0** |
| native chunk 2 / 3 / 4 | deliver PSP chunk 1 / 2 / 3 |
| PSP ack 1 / 2 | forward as native ack 2 / 3 (index rewritten) |
| PSP ack 3 | consume; deliver PSP chunk 4 (needs only native 4) |
| PSP ack 4 | forward as native ack 4 |
| native chunk 5 | deliver PSP chunk 5; PSP ack 5 → native ack 5 with the real result |

This replaces §30's own-card read: no GameSys access is needed. Native → native over the PSP wire
is the two relays in series (sender relay, PSP-format transfer on the wire, receiver relay), each
issuing its one relay ack; the receiver relay's ack 4 travels the wire to the sender relay like
any PSP ack. The final result always originates from the receiving game's real index-5 ack, so
registration, acceptance and completion are never fabricated.

**State per transfer** (key: source identity, destination identity, save id, aux): direction,
transfer family (type 0 with ack 1, or types 2/16 with ack 3; chunk 0's type kept per index),
source buffer (0x1078 or 0x100C), received-chunk mask, next target index, awaited target ack,
relay-ack-issued flag, last real result, last-activity time. Bound: one transfer per peer pair and
direction (four hunters: at most 12), freed at index-5 forwarding, on peer departure, on a
chunk-0 restart with the same key, or after the original timeout window (300 ticks; I: frames).

**Failure handling.** Index not equal to the expected next index, duplicate chunk, size or save-id
mismatch: drop the record, keep state (originals never resend, so the transfer then times out as
it would natively). Conversion failure (see fidelity): drop the transfer before any relay ack.
No target ack: no further relay action; the sender's UI timer and the receiver's slot timeout
expire as in the original. Native ack 4 never arriving: native chunk 5 is not delivered and the
PSP sender, already advanced by the relay ack, never receives ack 5 (shown as not sent). Peer
leaves: state freed; later records for it fail identity mapping as today.

**Automatic refresh (types 2/16).** Chunk 0 of type 2 is a broadcast on 0x6402 (C, traffic: 29
native 0x6402 broadcasts of 824 bytes = 4 + 30 + 790 were rejected by MHNet with `too_large` in
the operator's logs). Chunk 0 converts alone (PSP 0 ↔ native 0), so the broadcast is converted
once; each recipient's ack then starts its own directed relay transfer. Type 16 replies are
handled the same way. Automatic transfers only refresh cards already registered (§30); manual
transfers (type 0) are the only way to add cards. Both use the same relay.

**Round-trip fidelity.** Every named field maps one to one with equal width: monster count 14
bits on both (PSP u16 bits 0–13, native u32 bits 7–20; native writes cap at 9999, PSP values up to
16383 remain representable), monster flags 5 bits on both, Felyne snapshot entries carry the same
0x36 data bytes. Not representable on the other platform: PSP monster byte +1 and count bits
14–15; native monster bits 5–6 and 21–31. Padding (PSP 0x142–0x147, 0x63E, snapshot +0x0C..+0x0F
and +0x3A..+0x3F; native 0x142–0x143, 0x63A, snapshot +0x36..+0x37) carries no data and is written
as zero; the chunk-5 tail beyond the copied length is ignored by receivers and written as zero.
Policy: if any non-representable bit is set, drop the transfer (no lossy conversion); then both
round trips are exact for all data bytes. Evidence: the two current PSP own cards
(`ULUS10391_1.01_0/1.ppst`, GameSys 0x09999DA0; book empty) have all non-representable bits and
pads zero. No native card bytes exist: MHNet logs record sizes only and no native save is
available; obtaining one needs a diagnostic capture or a save export (not done; no new build).

**Size and restriction audit (derived from the original senders).** X sizes: PSP chunk 0x2FC
(type 4 + MAC dest 8 + payload 752), PSP ack 0x18 (payload 12); native chunk 20 + 748 = 0x300,
native ack 20 + 12. Message bodies (D 2+18, X length 2): PSP chunk 786, native chunk 790, PSP ack
46, native ack 54. Needed MHNet changes, exact pairs only:
- body cap: accept 786 (PSP form) and 790 (native form) only for types 0/2/16 with those payloads;
  the general 768 cap stays for every other record;
- classification: payloads 752/748 for types 0/2/16 and 12 for types 1/3;
- routing: type 2 index 0 broadcast on 0x6402; everything else directed on 0x6404 with the X
  destination equal to the outer one; no broadcast acks;
- native send eligibility: native bodies 790 (types 0/2/16) and 54 (types 1/3);
- queue: card records exempt from drop-oldest eviction, like the other exchange records;
- the 8192-byte datagram and queue limits are sufficient.

**Remaining limitations.** No native card data has been seen, so the native-only monster bits are
unverified (the drop policy makes this safe but could block real cards if those bits are used).
Native flag bits 0–2 are inferred equal to PSP. The type-16 destination and the timeout unit are
inferred. The relay acknowledgment is the one deliberate exception to "no bridge-originated
acknowledgments"; it is limited to one per direction per transfer, never at index 5, and its
result is a copy of the latest real result from the same receiver.

### Stage 4D.3E.2C — implementation (`4D.3E2-guildcard-1`, offline PASS, physical pending)

Implemented as designed above, with no separate native protocol: every Guild Card record on the
wire is in PSP layout.

- **Converter** (`mhnet/guild_card.{hpp,cpp}`). `psp_card_to_native` and `native_card_to_psp`
  map every byte through `guild_card_psp_offset`. Padding is written as zero. Monster records are
  repacked (PSP flags u8 + count u16 ↔ native u32 bits 0–4 / 7–20). Unrepresentable values (PSP
  byte +1, flag bits 5–7 or count bits 14–15; native bits 5–6 or 21–31) make the whole transfer
  drop (`unrepresentable`), and no partial card is ever forwarded.
- **Codec.** The codec stays stateless and carries only PSP-layout card records (payload 752,
  bodies PSP 786 / native relay form 794) and acks (payload 12, bodies 46 / 54).
  - Types 2/16 are allowed on 0x6402 or 0x6404, type 0 on 0x6404 only, and acks 1/3 on 0x6404
    only. Index must be ≤ 5, and a broadcast must be index 0.
  - The 768-byte body cap is lifted only for that exact card body in experimental hall mode
    (`kMaxGuildCardBodyBytes = 794`).
  - The native send filter (`outbound_lobby_eligible`) admits the relay form. The receive queue
    marks game-form card records (body 790) and acks as critical.
- **Relay** (`GuildCardRelay`, in the native owner, bidirectional mode only). It runs the exact
  schedules above. The game form (payload 748) is converted to and from the relay form and never
  reaches the codec.
  - There are 20 slots (the original receiver's 10 per direction), keyed by direction, peer MAC
    and aux.
  - Chunks must arrive in order with the same save id. A repeated or out-of-order chunk is
    dropped (`unexpected`), and so is an ack for an index that is not awaited.
  - The one relay acknowledgment per transfer is native ack 1 (native→PSP) or PSP ack 4
    (PSP→native). Its result is copied from the latest real result of the same receiver.
  - PSP ack 3 is consumed and replaced by PSP chunk 4 (native→PSP). Native ack 4 is consumed and
    replaced by native chunk 5 (PSP→native). The index-5 result is always forwarded unchanged
    from the receiving game and then releases the slot.
  - Automatic chunk 0 (type 2, 0x6402 broadcast) is converted statelessly per broadcast. A slot
    is opened from the first directed ack 0.
- **Owner.**
  - `process_lobby` hands each dequeued entry to the relay before translation. Relay outputs
    either go through the existing translate/tap/eligibility/submit path (`submit_lobby`) along
    the entry's route, revalidated with `outbound_valid`, or are admitted to the game's receive
    queue as critical records from the remote hunter's ticket.
  - `pump_receive` gives translated port-10000 records to the relay. These count as
    `lobby_rx_card`, which joins the `lobby_rx_bridge` identity.
  - When the receive context changes, `retain` drops transfers of departed peers or of reused
    MACs with a new incarnation. `flush_lobby` (session end) resets the relay, and `expire` drops
    slots idle for 15 s.
- **Diagnostics.** Two change-only lines on the existing probe: `lobby.guildcard` (chunks
  in/out, forwarded/relay/consumed acks, final results, broadcasts, received records) and
  `lobby.guildcard.fault` (unrepresentable, unexpected, no transfer, capacity, expired,
  forgotten, stale route, refused delivery). No retention limits.

**Tests.**
- `mhnet_guild_card_tests` (5840 checks):
  - conversion, including round trips of the two PSP reference cards;
  - the six chunk dependencies and the exact schedules;
  - native→PSP, PSP→native and native→native, manual and automatic, with real final results 1
    and 2 preserved;
  - duplicate, out-of-order and retransmitted chunks;
  - lost acks and chunks (the sender never sees a fabricated result);
  - departure, reentry and identity reuse, expiry, capacity, and unrepresentable monster bits;
  - directed routing among four hunters with simultaneous transfers;
  - codec sizes and filters.
- `native_owner` `lobby_guild_card` covers the owner path end to end over scripted UDP.
- Older tests that asserted the 768-byte rejection of card records were updated (`hall_codec`,
  `pdp_bridge`).
- Results: all 32 core suites pass in normal, ASan+UBSan and TSan builds; native host tests pass
  in normal, ASan and TSan; hunter runtime tests pass in normal and ASan.

**Fixtures.** The PSP reference cards are physically captured: the own cards from the current
PPSSPP save states, `multiplayer/local/guildcard_r1/psp_own_card_state{0,1}.bin` (gitignored).
All native cards in the tests are synthetic (`synthetic_native`). No physically captured native
card exists yet.

**Remaining uncertainty.**
- Native monster flag bits 0–2 are still inferred equal to PSP.
- The type-16 destination and the original timeout unit are still inferred.
- Real native cards have not been checked for the unrepresentable bits.
- A route stamp that becomes stale mid-transfer (roster change) stalls the transfer until the
  original timeout, which is intended: no fabricated recovery.

## 31. Remote hunter health flicker (corrected in `4D-health-sync-1`)

**Observation (operator):** on PSP, a native teammate's health bar alternates between full and the
real value, only after the teammate has taken damage. Native behaviour is unconfirmed.

**Sources:** native `Player::netSend` 1002B328C / `netRecv` 1002B4694 (Ghidra, `stage3a`
project, `QuestFocus.java`), PSP `game_task.ovl` (`mpa3/overlays/slot1_6642AB57.bin`, load
0x09A5F300, sender 09A70A30, receiver 09A71AB0), and native disassembly `stage3a`. Existing
logs record no gameplay record contents, so this is established statically.

**Health fields (V).** Native player +0x3D4 = current vital H and +0x526 = red (recoverable)
vital R. PSP equivalents: +0x2E4 and +0x41E. Both are set to the maximum vital at
initialisation (native 100076850 / 10008A7C4, getter 1001E43FC). They are compared as
`H < k·R` at 100086888. Only player subtypes 1 and 14 write them on the receiver. No other
record or family touches them.

| Subtype | Native record (LE, record-relative) | PSP record | Same? |
|---|---|---|---|
| 1 | H word +0x28 bits 19–26; R byte +0x2C | same (recv 09A71CE8 / 09A71D10) | yes |
| **14** | **+0x17: area 0–3, tame 4–7; u16 +0x18: F bit 0, V bits 1–15; H byte +0x1A; R byte +0x1B** | **+0x17: area 0–3, tame 4–6, F bit 7; u32 +0x18: V 0–14, H 15–22, R 23–30** | **no** |

Here V is native +0x51C / PSP +0x414 (15 bits, valid when F = 1) and tame is native +0x732 /
PSP +0x60E. The senders are native case 0xE (ending at the shared tail 1002B3EEC) and PSP 09A71900–09A71A48. The
receivers are native case 0xE and PSP 09A72CD4–09A72D28. Bytes 0–0x16 are common.

**Root cause (V).** MHNet forwards subtype 14 unchanged (`gameplay_filter`, size 0x18 only).
- A PSP receiver of a native record reads H = `(native H << 1) | V bit 14` and
  R = `(native R << 1) | native H bit 7`. That is about twice the real value, which the bar
  shows as full.
- Subtype 1 carries the correct H, so the bar alternates. Before damage, H = max and both
  values show full, so no flicker is visible.
- Expected but not observed: once H falls below half of the maximum, the doubled value is no
  longer full.
- The reverse direction gives a native receiver about H/2 and R/2 (plus R bit 0 in H bit 7).
  It also misplaces F (taken from V bit 0, so V is written spuriously) and tame bit 3. Whether
  the native HUD makes this visible is unconfirmed.

This is the same class of defect as §21 subtype 2: an equal payload size hid a different
bitfield packing.

**Minimum correction (proposal).** In `gameplay_filter`, translate player subtype 14 in both
directions, like subtype 2 (payload 0x18; copy bytes 0–0x16):
- PSP → native: `b = +0x17`, `w = u32 +0x18`, `F = b>>7`; native +0x17 = `(b & 0x7F)`;
  u16 +0x18 = `F | (F ? (w & 0x7FFF) : 0) << 1`; +0x1A = `(w>>15) & 0xFF`;
  +0x1B = `(w>>23) & 0xFF`.
- Native → PSP: `b = +0x17`, `u = u16 +0x18`; PSP +0x17 = `(b & 0x7F) | (u & 1) << 7`, with
  tame ≥ 8 unrepresentable (the native sender asserts < 8); u32 +0x18 =
  `((u>>1) & 0x7FFF) | H << 15 | R << 23`.
- Add fixtures for both directions with damaged H ≠ R, odd values, and F set and clear.

Subtypes 11 (checked: same packing) and 12–13 (not rechecked for non-area fields) carry no
health.

### Stage 4D health sync — implemented (`4D-health-sync-1`, offline PASS, physical pending)

`gameplay_filter` now translates player subtype 14 in both directions with `translate_vitals`.
It follows the subtype 2 pattern, and both share the representability probe and counters.
- Bytes 0–0x16 are copied unchanged. Area, tame, flag F, the 15-bit value V, current vital H
  and red vital R are repacked as specified above. V is carried whether or not F is set.
- Native tame ≥ 8 has no PSP representation. Such a record is dropped and counted as
  `records_unrepresentable`, never truncated.
- PSP word +0x18 bit 31 is never written by the PSP sender and never read by either receiver,
  so it is not forwarded (the same treatment as subtype 2's PSP +0x1E..0x1F).
- Subtype 1 is unchanged.

Tests (`gameplay_filter`, `vitals_translation`):
- both directions and round trips, in categories 2 and 3;
- full, damaged and zero health, odd and even values, H ≠ R, flag set and clear;
- the boundaries of every repacked field (area 15, tame 7, V 0x7FFF, H/R 0 and 255);
- unchanged bytes 0–0x16 for several fills;
- PSP bit 31 noise, and native tame 8 and 15 dropped;
- mixed frames with subtypes 1 and 14, movement and a removed record, in both directions;
- the size check.

Results: all 32 core suites pass in normal, ASan+UBSan and TSan builds; native host tests pass
in normal, ASan and TSan; hunter runtime tests pass in normal and ASan. IPAs are in
`multiplayer/local/health_sync_r1/` (one dylib, Guild Card relay included).

## 32. guildcard_r1 physical failure: native sender stuck at "Giving..." (corrected in `4D.3E2-guildcard-2`)

**Evidence.**
- Native log `~/Downloads/mhnet-native-20261206T184715Z-39165.log`: line 1 is `loaded … "4D.3E2-guildcard-1"`, and the mode is bidirectional.
- PPSSPP log `multiplayer/local/guildcard_r1/ppsspp-mhnet-guildcard-20261206-134654.txt` covers 13:46:54–13:48 local time.
- The native outbound tap is sampled, so the PSP log's complete PDP list is the reference.

**What crossed the wire.** The only Guild Card traffic was the hall-entry automatic exchange, at 47:59 PSP time.
- The native broadcast chunk 0 was converted by the relay statelessly. The tap shows `seq=0 key=25602 in=828 out=810 bcast=1`, and the PSP received it as 810 bytes.
- The PSP answered with ack 0 (70 bytes) and sent its own automatic chunk 0 (810 bytes).
- Nothing card-sized moved after that. No give chunk from either game appears in the PSP log.

**Relay counters at the end of the session.**

| Counter | Value | Explained by |
|---|---|---|
| `broadcasts` | 1 | the native automatic chunk 0 |
| `rx_records` | 2 | PSP ack 0 + PSP chunk 0 |
| `acks_forwarded` | 1 | PSP ack 0 delivered to the native game |
| `chunks_in` | 1 | PSP chunk 0 |
| `chunks_out` | 2 | the native broadcast + PSP chunk 0 delivered locally |
| `unexpected` | 3 | records the relay rejected |
| `expired` | 2 | both automatic-exchange slots expired after 15 s |
| `capacity`, `unrepresentable`, `stale`, `refused` | 0 | — |

So the relay is invoked, and every record the native game sent after the broadcast was rejected as `unexpected`.

**Failure point (V).** The native game sends all hall traffic, directed 0x6404 records included, through `sendUDPALL`.
- Every native `lobby.out` in all captured logs has `bcast=1`, including the earlier 0x6404 records. The recipient is carried only in the record header's 16-byte destination alias.
- The send hook (`lobby_send`, `player == nil`) therefore admits these with a broadcast `PeerTicket`.
- `GuildCardRelay::outbound` drops the record in two places:
  - a directed game chunk when `rec.broadcast != route.destination.broadcast` (header directed, route broadcast);
  - every game acknowledgment when `route.destination.broadcast` is set.
- It also keys out-slots on `route.destination.mac`, which is the broadcast MAC for these sends.

These three drops cover `unexpected = 3`:
- the native chunk 1 of the automatic transfer;
- the native ack 0 for the PSP automatic chunk;
- the native manual-give chunk 0 (type 0, 0x6404, directed in the header), dropped before a slot opened, which matches `capacity = 0` and only two expiries.

The original sender never receives an acknowledgment, so it stays at "Giving...", exactly as before. The codec, the send hook (`malformed/type/too_large = 0`), the queue (`too_large = 0`), the filter and owner eligibility were not reached for these records, and none of them rejected one.

The offline tests modelled native directed records as sent along a directed route, which the real game never does. The 142-byte 0x6402 broadcast rejected as `malformed_record` is pre-existing (66–84 per session in earlier logs) and is not on the card path. §30 shows the transfer depends on no announcement field, unlike §29.

**Minimum correction (proposal).** In `GuildCardRelay::outbound`:
- take the recipient from the record header's destination alias (`decode_unicast`), not from the route;
- accept a broadcast route for directed records and acknowledgments (it is the native transport) and stop comparing it with the header;
- keep header-broadcast only for automatic chunk 0 on 0x6402;
- key slots on the decoded MAC, with incarnation filled from the peer ticket on the first inbound record (already done for out-slots) or from the receive context.

Relay outputs keep using the entry's route and stamp, so they reach the header recipient as other 0x6404 records do. Change the test model so native records travel on a broadcast route with a directed header, and add that as a regression for manual give, automatic exchange and acknowledgments in a four-hunter hall.

### Correction — implemented (`4D.3E2-guildcard-2`, offline PASS, physical pending)

- `parse_native_guild_card` decodes the header destination alias (`destination`,
  `destination_valid`).
- `GuildCardRelay::outbound` takes the session's current peers, and resolves the recipient from
  the header and its identity (incarnation) from those peers.
  - A broadcast route (`sendUDPALL`) is accepted for directed chunks and acknowledgments.
  - A directed route must name the same recipient.
  - A header broadcast is accepted only for automatic chunk 0 on 0x6402.
  - An unknown or departed recipient, an undecodable alias or a disagreeing route is dropped and
    counted as `unknown_recipient`. On the probe it is included in `lobby.guildcard.fault`
    `refused`.
- Slots are keyed on the resolved MAC. Relay outputs reuse the game's own route and stamp, and
  the header still names the recipient, so delivery stays directed.
- Conversion, schedules, the single relay acknowledgment and the genuine final acknowledgment
  are unchanged. The §31 subtype 14 translation is preserved.

Tests:
- The model now sends every native record through a broadcast route with a directed header,
  and delivers by PSP header destination.
- New `routing` cases:
  - sendUDP and sendUDPALL;
  - manual native→PSP and native→native in a four-hunter hall, where only the recipient
    receives anything;
  - unknown, departed and undecodable recipients;
  - a disagreeing route, and a broadcast header on a directed route;
  - an acknowledgment to an unknown recipient;
  - departure during simultaneous transfers.
- PSP→native, automatic refresh and four-hunter simultaneous transfers run under the new
  model.
- The owner test sends through `kBroadcastMac`.

Results: all 32 core suites pass in normal, ASan+UBSan and TSan builds; native host tests pass
in normal, ASan and TSan; hunter runtime tests pass in normal and ASan. IPAs are in
`multiplayer/local/guildcard_r2/`.

### Physical acceptance on `4D.3E2-guildcard-2` (operator, 2026-12-06)

- **Guild Card exchange: PASS.** Only the directions and the manual exchange as exercised by the
  operator are covered. The other directions, complete data fidelity and automatic card refresh
  are not physically verified.
- **Felyne Comrade exchange: PASS.** This resolves the deferred physical acceptance in §29.
- **Hunter health synchronization: PASS.** The health bar no longer flickers (§31). Healing
  behaviour is not separately verified.

## 33. False Felyne offer from self after PRO server loss and hall reentry (corrected in `4D-disconnect-fix-1`)

Observed on `4D.3E2-guildcard-2`. The PRO server shut down while the iPad stayed in the game. When
the hunter went back into the Gathering Hall, a Felyne "giving" offer appeared from the local
hunter. No exchange had been started in that session. No native or PPSSPP log from that session
is available; the newest native log (`4D.3E2-guildcard-1`, 13:48) shows the same loss path but no
reentry after it.

**Original offer predicate** (CONFIRMED, native `0x10022DD34`; item twin `0x10022DCE4`). For a
participant record `r` (stride 0x130 from LobbyNet +0x740):

- Felyne offer: `memcmp(r+0xBB, localAlias, 16) == 0` **and** `u16 r+0xCC == 0`; returns `r+0xAA`.
- Item offer: the same partner test **and** `u16 r+0xCC != 0`.
- `r+0xAA` token, `r+0xBB` partner and `r+0xCC` item are minidata 0x82, 0x93 and 0xA4 (§29).
  `localAlias` is the global at `0x1007558CC`. **The token is never tested.**
- Callers loop over every slot `0..count-1` (+0x1477), the local slot included: hall notifier
  `0x10022EEC0` (icon 0x1EE and sound, LobbyNet status 2 or 4), row icon `0x100383F90` and menu
  test `0x100385444`.

**Where the local alias comes from** (CONFIRMED). `requestEnterLobby` (`0x10022A668`) zeroes the
participant table and calls `0x10000F560`. That function bzeroes the lobby net block from
`0x1007554F8`, then copies `getMatchPlayers:` entry 0 (via `0x10000EB88` → `0x10035F0C8` →
`0x1004570DC`) into `0x10074D0C0` and into `localAlias`. This runs on every hall entry, including
reentry from IN_HALL or IN_QUEST.

**Root cause.** On an established-session loss, `Adapter::session_lost_locked` calls
`clear_roster_locked`, which memsets the whole roster, so entry 0 becomes 16 zero bytes. The game
stays IN_HALL (log: `update.result -10000`, `adapter roster=0`, then `hall.state status=2`). The
next hall entry copies that zero entry into `localAlias`. The local record's partner is zero
(table bzero, and `0x10022D8E8` clears it) and its item is zero. So the predicate reads
`partner == localAlias && item == 0` as true on the local slot, and the game shows a Felyne offer
from self. Retained tokens play no part. The original never reaches this state after
authentication: entry 0 is the Game Center player ID and no disconnect clears it.

**Same mechanism elsewhere.** While `localAlias` is zero, any record with a zero partner and zero
item also matches. That includes idle remote records, and partners the codec emits as zero for
non-members (§29). The menu would offer to accept them, and acceptance reads that record's
`r+0xAA` token. Self-record lookups in `0x10022DC54` and `0x10022D8E8`, and recipient checks
against `localAlias`, also run on the zero value. The item notification needs a nonzero item, so
it does not fire from default state. PSP is not affected, because PPSSPP's local MAC is never
zero.

**Minimum correction.** On unexpected loss, keep roster entry 0 (the local
alias, count 1) and clear only the remotes and session state. The game's own reset paths
(`initMatchMaking`, `matchEnd`, `matchCancel`, `setForceDisconnectFlg`, a new attempt) still run
`end_attempt_locked`, which clears entry 0. So "zero outside a session" still holds once the game
leaves the online flow (plan §1.1), and the original predicate, tokens and cleanup are untouched.

**Predicted log signature.** After `terminal=1` or `lost=1` and `-10000`, a `hall.state` line
shows the local `T=` entry as `-` after reentry.

**Correction (`4D-disconnect-fix-1`, IPAs in `multiplayer/local/disconnect_fix_r1/`).**
- `Adapter::session_lost_locked` keeps roster entry 0 (local alias) with count 1 after
  `clear_roster_locked`. Remotes, presence, backend peers, receive state and the owed leave are
  released as before. `session_active_` stays false, and `matchingFlg`, `matchOnline` and
  `update()` (-10000 once, then -1) are unchanged. The kept alias does not mean there is a PRO
  connection.
- Only an established session that is lost is affected (`closed`, `lost`, or an identity
  conflict while matched). Failures before a session still leave entry 0 zero.
- The explicit paths all clear entry 0 through `end_attempt_locked`: `initMatchMaking`,
  `matchEnd`, `matchCancel`, the cancel wrapper, `setForceDisconnectFlg`, restart, and a new
  entry. `localPlayerDidChange:` is still dropped in MHNet mode.
- The Felyne and item predicates, tokens, exchange logic and codec are unchanged.
- Diagnostic: the `adapter` line now carries `identity_preserved`. After a loss it shows
  `roster=1`.
- Tests:
  - `native_adapter` `disconnect_identity`: loss in the hall and during a quest, an empty-hall
    session, repeated disconnected hall entry against a model of the original copy and the Felyne
    predicate, reconnection and discovery, every explicit reset, and pre-session failures.
  - `native_owner` `server_loss_keeps_local_identity`: a FakePro hangup, then reconnection.
  - Two existing expectations changed from `count 0` to the kept local alias.
- Results: 32/32 normal, ASan+UBSan and TSan; native host 2101; hunter runtime 24 (normal, ASan
  and TSan).
- Physical acceptance: false SELF Felyne offer PASS on `4D-disconnect-fix-1` and again on `4D-disconnect-fix-2`.

## 34. Hunter stays in the hall after PRO server loss (corrected in `4D-disconnect-fix-2`)

Physical result on `4D-disconnect-fix-1`:
- The false SELF Felyne offer: PASS (§33).
- After the PRO server stopped, the iPad hunter stayed inside the Gathering Hall.

**Original consumers of `update`** (CONFIRMED; wrapper `0x100456B5C` has two callers).

- **LobbyNet update `0x100228AF8`** acts only on a positive result:
  - `10001` clears LobbyNet `+0x2108` (unless latched by `+0xC`).
  - `10002` latches `+0xC`, sets `+0x2108` and calls `deleteAllPlayerPerson` (`0x100457164`).
  - Any other positive value, such as `10000`, sets `+0x2108`.
  - **Negative values (-1, -10000) are ignored.**
- **Background loop `0x100351DD8`**: while the app is in the background, it polls `update`
  until it gets `-10000` (or the app returns to the foreground), then ends the background task.
  This is the only reader of -10000.

**Where the original produces these codes** (`-[GameCenterSupport update]` `0x100454684`):
- `matchOnline == 0` → -1.
- `wifiReachability getOffStatus` → `10000`, on every call while the network is off;
  `matchOnline` is left unchanged.
- `getRealStatus` → `10001` within 5 s of `wifiOffTime`, otherwise `10002`.
- -10000 comes only from state 31 with the force flag, which is the background path.

A lost peer only shrinks the roster and drives the state 18/31 recovery; it never ends the hall.

**Original disconnected-hall behaviour** (CONFIRMED):
- **Trigger.** The hall task `0x100230FC0` checks `Net +0x17/+0x18` (`0x10023C74C`) or LobbyNet
  `+0x2108`. Either one shows the communication-error dialog (0x82) and switches to `0x1002315DC`.
- **Exit sequence in `0x1002315DC`.** Fade; LobbyNet close (`0x100228AB0`: clears `+0xD`,
  `+0x2108`, status `+0x187C`, busy flags); `Net` disconnect (`0x10023C694`); check
  disconnection; reload player data; then leave through `LbManager` (`0x10021DD4C(…,6)`,
  `+0x34 = 5`) and continuation `0x100231A80`.
- **Destination.** The game leaves the online hall. It does not stay there and does not switch
  to an offline hall. The exact destination scene is INFERRED from the `LbManager` mode.
- **Net disconnect.** The net task state 2 (`0x100218118`) calls `matchEnd` once and polls
  `matchOnline` until it is 0. A later entry is the normal `setMatchProc:1` path.
- **Quest.** Quest and transfer paths check `+0x2108` the same way: `0x100231E10`
  (`prepareMvStgOnlineToOnline`), `0x10023281C` and `0x10042B7D0`.

**Cause.** On an established-session loss, MHNet sets `online_ = false` and returns -10000 once,
then -1. LobbyNet ignores both, so `+0x2108` is never set and the hall error path never runs. The
hunter stays IN_HALL with no session. The 13:48 log matches this: `update.result -10000`, then
`-1`, then `hall.state status=2`. The hunter left only when the app was backgrounded
(`setMatchProc 29`, cancel wrapper). That log ends there, and no log of a reconnect after a loss
is available.

**Minimum correction.** Report an unexpected PRO session loss the way the
original reports lost connectivity:
- Keep `matchOnline` as it is, so LobbyNet reads the code.
- Return `10000` from `update` on every call until the game's own reset: `matchEnd` and
  `initMatchMaking` through net state 2, the cancel wrapper, or a new attempt.
- Leave `matchingFlg` false, keep the §33 local alias, and release remotes and transport as now.
- Keep -10000 only for the `setForceDisconnectFlg` path.

The game then runs its own dialog → LobbyNet close → `matchEnd` → leave sequence. No scene change
is forced from MHNet. Tests that expect `kUpdateForcedDisconnect` after a loss would expect
`10000` instead.

**Background after a loss** (now resolved). Before this fix a loss left no active attempt, so a
later background cancel (`setForceDisconnectFlg:YES`) got no -10000, and the background loop
waited until the app returned to the foreground. In the original, the cancel wrapper
(`0x100456BC4`: state 29, first flag -2, `matchCancel`, force flag) runs with `matchOnline` kept
and no match. States 29 → 31 then take the forced branch, because the roster count is below 2,
and return -10000. With `matchOnline` now kept, MHNet does the same.

**Correction (`4D-disconnect-fix-2`, IPAs in `multiplayer/local/disconnect_fix_r2/`).**
- **`session_lost_locked`.** It no longer clears `online_` and no longer owes -10000. It sets
  `connection_lost_`. The §33 local alias, the remote clearing and the owed leave or confirmed
  close are unchanged; `matchingFlg` stays false.
- **`update()` order:**
  1. The forced -10000, if owed, once.
  2. `!matchOnline` → -1 (the original gate).
  3. `connection_lost_` → `kUpdateConnectionLost` (10000), on every call.
  4. Otherwise 0.
- **What clears `connection_lost_`.** `end_attempt_locked` (`matchEnd`/`initMatchMaking` through
  net state 2, the cancel wrapper, `setMatchProc` start, restart or cancel, the force path) and
  `reset_game_state_locked`.
- **Cancel after a loss.** `setMatchProc:29` and `matchCancel` after a loss record the cancelled
  generation, so `setForceDisconnectFlg:YES` in the same wrapper returns -10000 once, then -1.
  A plain cancel (force NO) returns 0, as before.
- **Not a loss.** A failed join, before any session, is unchanged.
- **Unchanged.** MHNet adds no dialog, no scene change and no reconnection logic. The original
  LobbyNet, hall, quest and `LbManager` handlers run, and reconnection is the normal
  `setMatchProc:1` entry. §33 is kept.
- **Diagnostics.** `stats.connection_losses` and `stats.connection_lost_reports`; the existing
  `update.result` line shows `value=10000`.
- **Tests.**
  - `native_adapter` `connection_loss_reporting`:
    - loss in the hall (`lost`) and during a quest (`closed`): 10000 on every one of 50 calls,
      `matchOnline` kept, §33 roster kept, transport released;
    - a LobbyNet model sets `+0x2108` on 10000 and ignores -10000 and -1;
    - `matchEnd` and `initMatchMaking` give -1, and a later force gives -1;
    - a plain cancel;
    - backgrounding after a loss through a model of `0x100351DD8`, which gets -10000 on its first
      poll;
    - force without a loss is unchanged;
    - reconnection, a new entry, and a failed join.
  - `native_owner` `server_loss_then_background`.
  - Earlier loss expectations moved from -10000/-1 to persistent 10000 with `matchOnline` kept:
    the adapter, owner and native host tests, including §33's.
- **Results.** 32/32 normal, ASan+UBSan and TSan; native host 2101 checks (ASan, TSan and normal);
  hunter runtime 24 (normal, ASan, TSan).
- **Physical acceptance (`4D-disconnect-fix-2`): PASS.** False SELF Felyne offer does not appear, and after an unexpected PRO server shutdown the hunter leaves the hall through the original communication-error path. Backgrounding after a loss and reconnection after the exit are covered by tests only and are not separately verified on device.

**Milestone physical acceptance (Stage 4D.3E and the disconnect fixes, consolidated).** "Accepted
on" is the runtime where each item was physically verified. The latest runtime is
`4D-disconnect-fix-2`; only the rows accepted on it were retested there. The other rows are
earlier acceptances that were not retested on the latest runtime.

| Area | Accepted on | Result | Retested on `4D-disconnect-fix-2` | Scope not verified |
|---|---|---|---|---|
| Hall item exchange, iPad → PSP (§29) | `4D.3E1-exchange-2` | PASS | No | — |
| Hall item exchange, PSP → iPad (§29) | `4D.3E1-exchange-2` | PASS | No | — |
| Native-to-native item exchange (§29) | `4D.3E1-exchange-2` | PASS | No | — |
| In-quest item exchange (§29) | `4D.3E1-exchange-2` | PASS | No | — |
| Guild Card exchange (§30, §32) | `4D.3E2-guildcard-2` | PASS | No | Unexercised directions; full data fidelity; automatic card refresh |
| Felyne Comrade exchange (§29) | `4D.3E2-guildcard-2` | PASS | No | — |
| Hunter health synchronization (§31) | `4D.3E2-guildcard-2` | PASS (flicker resolved) | No | Healing behaviour |
| Event Quest crossplay, matching Apollo-injected PSP DLC | operator report (before `4D-disconnect-fix-2`) | PASS for shared quest entry | No | Quest completion and rewards |
| False SELF Felyne offer (§33) | `4D-disconnect-fix-1`, `4D-disconnect-fix-2` | PASS | Yes | — |
| Unexpected server loss and hall exit (§34) | `4D-disconnect-fix-2` | PASS | Yes | Loss during a quest; backgrounding after a loss |


## 35. Stage 4E.1 — MHNet restrictions and protocol compatibility audit (investigation)

Baseline `0345afd`. Read-only: no production change, build, IPA or commit. Sources are the
current MHNet sources, earlier sections (§16–§24, §29–§31), the cached native decompile and PSP
overlay assembly used for §31, and the cached native disassembly. FreedomUniteRecomp and ModKit
contain no netcode material. Labels: **V** verified from instructions, **I** inferred, **U**
unresolved. Online Group Training and Challenge Quests are deferred.

### Part 1. Restrictions inventory

Classes: **O** original game behaviour, **S** necessary memory-safety or crash-avoidance check,
**A** artificial MHNet limitation.

| # | Restriction (source, condition) | Reason introduced | Original PSP / native | Player impact | Class | Still needed | Minimum correction |
|---|---|---|---|---|---|---|---|
| R1 | `gameplay_filter.hpp:14` `kGameplayHunters = 2`; `gameplay_filter.cpp:95` rejects participants ≠ 2; `:99` sender `f[2] < participants`; contexts fixed at 2 in `session.cpp:629–630, 696, 710` | Stage 4D.2C scope (two-hunter acceptance only) | Both run QuestNet for 2–4 participants (indices 0–3, §16) | Any frame from index 2 or 3 is malformed. On PTP that fails the stream (`session.cpp` `transport_failed`); on PDP it is dropped | A | No | Upper bound 4, and pass the actual quest participant count (R2) to every filter context |
| R2 | `lobby_codec.cpp:76, 278, 568` `kIndexedRosterHunters = 2`; 6704 with 3 or 4 entries returns `unsupported_schema` | Stage 4D.2B scope; "rejected, never truncated" | 6704 carries 2–4 entries on both (native 100010F0C) | Three- and four-hunter departures never deliver the indexed roster; consistent with the observed three-hunter "communication error" (§29, failure point was unverified) (I) | A | No | Accept 2–4 entries; the translator already loops over `count` with a 4-entry member table |
| R3 | `lobby_codec.hpp:16` `kMaxLobbyBodyBytes = 768`, applied at `lobby_codec.cpp:283, 293, 319, 748, 781` | Stage 4A.2 resource bound | No equivalent cap; 4-entry 6605 is 773 (PSP) / 909 (native) bytes and 4-entry 6704 is 774 / 910 | Rooms and departures with four hunters are rejected; three fit (6605 682, 6704 683 native) (§4) | S as a bound, A at 768 | Bound yes, value no | Exact-size exemption for 4-entry 6605/6704, the pattern already used for Guild Card bodies (`kMaxGuildCardBodyBytes`) |
| R4 | `gameplay_filter.cpp` family 7 keeps subtypes 1–2 only | Stage 4D.3A scope: only the supply box was traced | Both forward subtypes 3–8 (record 12, no bitfields, §23) | Non-host requests in the 6-slot shared ownership table never get a grant; the requester waits for the player +0x710 timeout (I) | A | No | Forward subtypes 3–8 unchanged at record size 12, selector ≤ 1, `r[4]` < participants |
| R5 | Family 7 subtype 0 and > 8; family 10 subtypes 7 and 10; families 0, 9 and > 10 dropped | Native `__assert_rtn` on these (§19, §20, §23) | PSP ignores them; native crashes | None (PSP ignores, native never sends) | S | Yes | — |
| R6 | Families 5 and 6 dropped | Both platforms ignore them (§19) | Ignored on both | None | O | Harmless | — |
| R7 | Exact per-subtype sizes, selector checks, family = sender + 1, enemy slot `r[4]` < 20, subtype 4 controller `r[0x3B]` < participants | Prevent out-of-range indices into player and enemy tables | Same sizes from both senders (§19, §24) | None for valid traffic | S | Yes; the controller bound follows R1 automatically | — |
| R8 | Frame 6..255 bytes, byte 0 = length, flags 0 or 0x10, category 1–3, at most 64 kept records; movement records dropped from the end if PSP growth would exceed 255 | u8 length field; subtype 10 grows 4 bytes native → PSP | The u8 length is original; neither game builds a larger frame | The 64-record cap cannot trigger ((255 − 6) / 4 = 62). A dropped movement record is superseded by the next one | S | Yes | — |
| R9 | Player subtypes 2 and 14 dropped when unrepresentable after translation | Different bitfield packing (§21, §31) | — | Only out-of-range values (area > 15, etc.) are lost | S | Yes | — |
| R10 | Hall X allowlist (`lobby_codec.cpp:665–670`): 6402 types 9/10 (16), 14 (1), card 2/16; 6404 types 14, 15, 6/7/8, 17/18, card 0/1/3 | Each type enabled only after its layout was proven | X 4/5, 9, 11/12/13 and native 19–23 exist (§6) | Unknown effects are not reproduced; no reported symptom | A (pending evidence) | Until each layout is mapped | None now (Part 2) |
| R11 | Minidata unknown bytes must be zero: native 0x7C..0x81 and 0x92 (`lobby_codec.cpp:452`); status ≤ 5 (`:458`) | Fail closed on unmapped fields | Unknown writers (U) | If the game ever writes these bytes, the hunter's 0x6101/participant record is rejected. exchange_r1 failed exactly this way (§29) | S (fail closed) | Yes, until mapped | None now; check existing logs for minidata `malformed_record` before changing |
| R12 | 6705 unsupported (`lobby_codec.cpp:60`) | No complete producer recovered (§7, §10) | Exists on both | No reported symptom | A (pending evidence) | Until mapped | — |
| R13 | Identity and routing: sources must be current registry members, nested room and offer references must map to a current unicast member, 6704 indices dense and unpermuted, recipient listed at the local index, no duplicates | Prevent spoofed or stale identities (§4, §17, §29) | The games trust their transports | None for valid traffic | S | Yes | — |
| R14 | Single configured hall: `setMatchProc:1` with another group is refused; proc 18 (restart) refused (`native_adapter.cpp:201–204`) | Stage 4C.2 scope | Native restarts matchmaking after the background force path; many hall numbers | Players must use the configured hall; no automatic re-matchmaking after backgrounding | A | Design decision | Deferred |
| R15 | LAN policy (`lan_policy.hpp`): peers and the PRO server must be private or link-local; public addresses, including CGNAT 100.64/10, are refused; at most 8 explicit peers | Stage 4C.2.0 safety scope | PSP reaches a PRO server anywhere; native used Game Center over the Internet | No Internet play and no CGNAT-range VPNs (for example Tailscale) | A | Policy decision | Deferred; an explicit opt-in would be needed |
| R16 | Queues: PTP 8 resources, 0x2000 outbound / 8192 receive bytes and 16 writes per connection; PDP 32768 bytes / 16 records per endpoint; 4 native stream slots; 64 KiB rings; ledger 4 slots | Bounded memory (§20) | Native has exactly 4 Tcp slots; accept reuses the listening slot | Four hunters need 3 slots and up to 6 PTP resources (index 0: 3 listeners plus 3 accepted); within the limits | S | Yes | — |
| R17 | Diagnostics: probe token bucket 8/s, burst 32 per channel (`native/probe/probe_log.h:27–28`), with a `gap` marker | Avoid log floods on game threads | — | None on gameplay. Throttles emission only; stored files are never capped, rotated or deleted | S | Yes | — |
| R18 | Matchmaking deadline 15 s; presence timeout 601 ticks, credit age 1000 ms | Original deadline (15,000,000 µs); presence compatibility (§27) | Original deadline on native | — | O / S | Yes | — |

### Part 2. Field-level compatibility of forwarded records

Equal sizes are not proof. Subtype 2 (§21) and subtype 14 (§31) were equal-size records whose
bitfields are packed differently. All three player bitfield differences were found only by
comparing bit positions.

- **Player senders, all 15 subtypes (V, new here).** Native `Player::netSend` 1002B328C (cached
  decompile) was compared against PSP 09A70A30 (cases at 0x9A70AD0..0x9A71900, jump table
  0x09C0C390), bit by bit. Payload offset is 0x84 − stack offset on native and sp offset − 0x24
  on PSP. Subtypes 1, 3–5, 6, 7, 8, 9/15, 11, 12 and 13 are identical. Examples: subtype 1 u64
  words at +0x1C and +0x24 and u16 at +0x18; subtype 12 status bits 0–18 of +0x14 and bits 4–13
  of +0x16; subtype 13 bits 7–15 of +0x16. Only subtypes 2, 10 and 14 differ, and all three are
  already translated. Receivers were compared at offset level in §19; the sender match covers
  the bit layout.
- **Family 7 subtypes 1–2** (§23), **family 8 subtypes 1–5** including the subtype 1 tail and
  12-bit part packing (§24), and **family 10** receiver against receiver (§20): verified.
- **Family 7 subtypes 3–8 (V layout, I purpose).** Payload 8 (record 12) with no bitfields
  (§23). Native receiver 1002C1400: the host (GameSys+0x28 == +0x420) arbitrates a 6-slot
  ownership table (Quest helpers 0x1002C030C / 0x1002C02FC / 0x1002C0320) in pairs 3/4, 5/6
  and 7/8. On a grant (4) the requester calls 0x100256CA8(player, 0, 0x7F), then sends 5 or calls
  0x1002B2E70(player, slot). Likely purpose: ownership of carried or delivered objects. The
  game identifier is not established. This is not in-quest item exchange, which works today
  through forwarded paths (§29).
- **Combat, damage, status effects and monster interaction.** Every player subtype and every
  family 8 subtype is forwarded, and no other family 8 subtype exists (§24). The only gameplay
  records still removed are R4 (family 7 3–8) and the R5/R6 records that the receiving platform
  ignores or crashes on. Damage, death, carving and reward synchronization are therefore either
  carried by forwarded records or computed locally; which one is U and needs a physical full
  hunt.
- **Residual risks (U).** PSP part values ≥ 0xFA1 reaching native: native's sender asserts the
  range and the receiver was not checked (§24). Family 10 subtype 2 reads past its declared size
  on both platforms (an original quirk, §20).
- **Unresolved lobby records.** 6705, hall X 4/5 (indexed fixed-block request and reply), 9,
  11/12/13 and native 19–23 stay rejected (R10, R12). Each needs both senders mapped before it can
  be forwarded. None is linked to a reported symptom.

### Part 3. Three- and four-hunter readiness

| Path | State | Blocker |
|---|---|---|
| Hall roster and presence | Three-hunter hall physically PASS (§27); registry, adapter roster and PDP fanout support 4 (`kMaxPeers = 4`) | — |
| Room roster 6605 | Accepts 1–4 | R3 at 4 entries |
| Readiness 6701 / 6706 | Ready count ≤ `kMaxPeers` | — |
| Indexed roster 6704 | Translator loops over `count`; dense indices, recipient check | R2; R3 at 4 entries |
| PTP connections | Lower index listens on 20000 + the higher index (§16). `reliable_port` accepts index < 4; 4 native slots | — |
| PDP 20001 | Per-destination send; fanout supports 3 remotes | — |
| Participant indexing | Frame byte 2, family = index + 1, 4-byte peer vector, preserved unchanged | R1 |
| Gameplay ownership | Host index GameSys+0x420 (supply box, family 7 table); monster controller through family 8 subtype 4 | R1 (the controller bound follows it); R4 |

### Prioritized corrections (not implemented)

1. **Three-hunter quests (R1 + R2, one change).** Accept 2–4 entries in 6704. Record the
   accepted 6704 count for the current generation and pass it to every gameplay filter context
   (`session.cpp` 629–630, 696, 710) instead of the fixed 2. Reject gameplay until a count is
   known. The bound must be the actual count, not 4: a record from a missing index would reach
   a player slot the game never created. Update the `mhnet_native.mm:547` log text. Tests
   should cover 3- and 4-entry 6704 in both directions, plus frames from indices 2 and 3.
2. **Four-hunter rooms and departure (R3).** Add an exact-size exemption for 4-entry 6605/6704
   bodies (773/774 PSP, 909/910 native), mirroring the Guild Card exemption.
3. **Shared ownership records (R4).** Forward family 7 subtypes 3–8 unchanged at record 12,
   selector ≤ 1, `r[4]` < participants. Benefits two-hunter quests too. The purpose is
   inferred, so physical observation is needed.
4. **Evidence first, no code yet:** minidata unknown bytes (R11) via existing log counters, and
   the native receiver range for part values ≥ 0xFA1.
5. **Deferred decisions:** LAN-only policy (R15), single hall and restart (R14), and the
   unmapped lobby records (R10, R12).

Expected physical check after 1–3: three, then four hunters (mixed PSP and native) depart, pass
the area barrier, see each other move, share supply box and monster state, and stay connected.
Not verified: full hunt damage, death, carving and rewards.

### Stage 4E.2 implementation: three- and four-hunter quests (`4E.2-four-hunters-1`)

Corrections 1 and 2 from the list above, implemented together. Correction 3 (family 7
subtypes 3–8), the LAN-only policy, hall selection and the unmapped lobby records are
unchanged.

- **Indexed roster (R2).** `lobby_codec.cpp` accepts 0x6704 with 2–4 entries in both directions.
  The two-entry constant is removed. The translator already loops over `count`, and its checks
  are unchanged: dense, unpermuted indices; the recipient at the local index; the sender present;
  no duplicates; current members only. Emitted order and the local index are preserved.
- **Size cap (R3).** New `kMaxQuestRosterBodyBytes = 910`. A body above 768 is admitted only when it
  is a four-entry 6605 (kind 2) or 6704 (kind 0x10) at its exact size. The size is derived from
  the layout: stride = 1 + identity (PSP 10 / native 18) + 20 + 2 + minidata (0xA0 / 0xBA),
  which is 193 / 227. 6605 = 1 + 4 × stride (773 / 909) and 6704 = 2 + 4 × stride (774 / 910),
  checked with `static_assert`. This exemption sits next to the Guild Card one in
  `inspect_header`, the translated-size check, `translate_lobby_record` and the outbound shape
  gate. Any other size above 768, including a fifth entry, stays `too_large`. Three-entry rosters
  were already under 768.
- **Downstream audit.** Every other path already fits:
  - Lobby datagram: 8192.
  - PDP datagram: 8192.
  - Native receive/fidelity: 8192 per record.
  - Lobby stream slots: 2 × `kMaxPeers`.
  - Native Tcp slots: 4, and accept reuses the listening slot.
  - Owner stream ports: 20000–20003.
  - PTP resources: 8, and index 0 needs at most 6.
  - PDP fanout: 3 remotes.
  - Send fidelity: roster count ≤ `kMaxPeers`.
  No other change was needed.
- **Participant count (R1).**
  - `Session` records the count of each 0x6704 it translates successfully, outbound or inbound
    (`indexed_roster_count`, read-only, header-validated), for the current membership generation.
  - Every gameplay filter context (PTP stream pair, PDP send and receive) uses that count.
    `kGameplayHunters` is now the upper bound 4.
  - Before a roster is seen, the count stays at the previous two-hunter default
    (`kGameplayDefaultHunters`), so behaviour before 6704 is unchanged. §35 originally suggested
    rejecting gameplay instead; that was not done.
  - A mid-quest departure keeps the count, because indices are never renumbered. A later roster,
    for example a two-hunter quest after a four-hunter one, replaces it.
- **Sender validation and ownership.** The rules are unchanged: frame byte 2 < count, family =
  index + 1, and the monster handover `r[0x3B]` < count. The supply box request and reply now
  also require the requester `r[4]` < count, because both receivers index the player table with
  it. Valid traffic always satisfies this (§23).
- **Diagnostics.** A new `questnet.roster` probe line logs the participant count when it changes
  (0 = no roster in this generation). The QuestNet enable line now says 2–4 hunters.

**Tests (offline PASS):**
- `mhnet.hall_codec` (6729 checks): 3- and 4-entry 6605 and 6704 in both directions, every
  local index, host first or not, emitted order preserved, exact sizes, ±1 byte and fifth
  entry rejected, capability gate, duplicate / recipient / count-mismatch / departed-member
  rejections, `indexed_roster_count`, and native outbound eligibility.
- `mhnet.gameplay_filter` (2856 checks), for 2, 3 and 4 participants and every sender index:
  - frames outside the roster are malformed;
  - movement, area (subtype 2) and health (subtype 14) are translated;
  - another hunter's family is removed;
  - supply box request and reply work, and a requester outside the roster is removed;
  - monster handover works for every controller from every sender;
  - control commands 1–4 (start and completion) pass;
  - a 4-participant stream reassembles, and a 3-participant stream fails closed on index 3.
- `mhnet.questnet_transport` (507 checks), a Session with four hunters:
  - default two-hunter scope before any roster;
  - a PSP host's 3- and 4-entry rosters received and translated, and the count updated;
  - PDP 20001 unicast to each remote, broadcast to all three, and receive from every remote index;
  - full PTP topology for local index 1: connect on 20001, listen on 20002 and 20003, two
    accepts, and send and receive on all three streams;
  - mid-quest departure of index 3: the count is kept and indices 0 and 2 keep working;
  - a native host's outbound 3-entry roster sets the count.
- Regression:
  - Core suite 32/32 in normal and ASan/UBSan (`pdp_bridge_loopback` is the existing
    sandbox skip).
  - `native_host_test` 2101 checks, normal, ASan and TSan.
  - `hunter_runtime` 24 checks, normal and ASan.
  - Existing two-hunter tests unchanged except the expectations that asserted the old
    rejections.

**Packaging.** Both IPAs carry the same dylib:
- dylib SHA-256 `14cb058f47534f35b040508ef915ca896a28f54b4bf7a1c9186e6520169b9782`.
- `multiplayer/local/four_hunters_r1/MHFU_mhnet_ipad_four_hunters_r1.ipa`, SHA-256
  `db64954d78e6dee2870a506a792a76f70e96067e07db565acf1133b836009b74`.
- `multiplayer/local/four_hunters_r1/MHFU_mhnet_iphone12_13_14_four_hunters_r1.ipa`, SHA-256
  `6b9cd64b4e56f7e0ca74df7a03efbb8daf437edbd12457fabddbe1c03720c5a0`.
- Only `libmhnet_native.dylib` changed compared with the accepted sources.

**Not verified (physical pending):**
- three- and four-hunter departure on devices;
- mixed PSP and native rooms with three or four hunters;
- mid-quest departure, quest completion and return to the Gathering Hall with more than two
  hunters;
- the earlier three-hunter "communication error" (expected to be resolved by R2, unconfirmed).

Still deferred: family 7 subtypes 3–8, damage / death / carving / reward synchronization, LAN-only
networking, hall selection and the unmapped lobby records.

## 36. Stage 4E.3 — fourth hunter cannot enter the Gathering Hall

Investigated on runtime `4E.2-four-hunters-1` (read-only); the approved correction is runtime
`4E.3-hall-entry-1` (uncommitted, physically untested). Labels: **V** verified from instructions or logs, **I** inferred, **U** unresolved.

### Physical result (operator)

| Hall | Result |
|---|---|
| Mac PPSSPP + Windows PPSSPP | PASS, after setting the Windows port offset to 0 and restarting PPSSPP |
| Mac + Windows + iPhone (iPhone third) | PASS |
| Mac + Windows + iPad, iPhone joins fourth | FAIL, communication error |
| Mac + Windows + iPhone, iPad joins fourth | FAIL, communication error |

### Evidence used

- Mac PPSSPP log `~/Desktop/ppsspp-windows-test.txt` (PRO host; times are minute:second of the
  local hour). The two native logs named by the operator (`mhnet-native-20261206T222647Z-33147.log`,
  `mhnet-native-20261206T223222Z-39366.log`) were not on this Mac during the investigation, so
  their claims are not independently verified here (see "Confirmation still owed").
- Native disassembly and decompile of the `4E.2-four-hunters-1` iPad executable (focused Ghidra
  project, `objdump`), the PSP combined RAM project (`stage4b46`), and the native log
  `mhnet-native-20261205T224738Z-38694.log` for the joiner's outbound order.

**PRO and PDP timeline (V, Mac PPSSPP log).**

| Time | Event |
|---|---|
| 22:33 | Windows (MAC e4:8d:…, after restart) joins `MHP2Q000` |
| 26:24 | iPad joins (third hunter) and stays until 30:37 |
| 27:29.720 | iPhone joins as the fourth hunter |
| 27:31.314–.412 | Mac receives four 206-byte datagrams from the iPhone, one per frame |
| 27:31.445 | Mac sends one 206-byte reply (0x6202), then the iPhone's second round follows |
| 27:32.163 | iPhone leaves the group, 0.85 s after its first join datagram (retry at 27:41 fails the same way) |
| 31:20, 32:16 | iPhone joins as the third hunter: three 206-byte datagrams per round, Guild Card exchange starts about 3 s later (PASS) |
| 32:52.422 | iPad joins as the fourth hunter |
| 32:53.900–54:003 | Mac receives four 206-byte datagrams from the iPad, one per frame |
| 32:54.036 | Mac sends one 206-byte reply |
| 32:54.899 | iPad leaves the group, 1.0 s after its first join datagram |

The joiner sends **one 206-byte record per remote hunter plus one** in each round: three with two
remotes, four with three. Mac answers each round with exactly one 206-byte reply.

### Native and PSP hall entry (V)

| Step | Native | PSP |
|---|---|---|
| Join start: clear table, add self, broadcast 0x6201, 0x5A-frame window | `0x10000F94C` → `0x10000FBC4` | `0x088B0FF8` → `0x088B1204` |
| Join result on 6201 send failure | status 0x8003 → completion sets LobbyNet `+0x2108` | status 0x8003 |
| 0x6201 receiver: hall-full test, add or update sender, always reply 0x6202 | `0x10000DCEC` | `0x088AF500` |
| Hall-full predicate | `0x10000DE40`: 1 + table entries **equal to the sender** ≥ 4 (practically never) | `0x088AFBC0`: **all valid entries, including the sender if already present** ≥ 4 |
| 0x6202 receiver: non-zero status → send 0x6205, fail the join (status 0x8072) | `0x10000FD00` | `0x088B13B8` |
| 0x6005 receiver: add sender; if new and state ≠ 2 raise event 5 (roster add) | `0x10000DBA4` | `0x088AF454` |
| Join completion: copy low-level table into the game roster | `0x10022BB74` → `0x10000F884` | `0x0889A3D8` → `0x088B0E2C` |
| Record fetch: drop own records; first record's destination must be self or broadcast | `0x10000E3AC` | `0x088AFC34` |
| **Unsolicited 0x6005 to every newly listed match player** | `0x1002183F8`, called each lobby frame from `0x10000EBE4` (`getMatchPlayers` copy) via `0x10000D450` | **none** (`0x088B0604` only fills the adhocctl peer list) |

`0x1002183F8` is native-only GameKit glue. It keeps a three-slot list of announced remotes
(`0x100745ED8`) and sends a directed 0x6005 (`0x10000DB0C`) to each player that appears in the
match list. The joiner therefore announces itself to all three members, and each existing native
announces itself to the joiner. The native log of an earlier joiner shows the order: 0x6005
(`key=24581`) then 0x6201 (`key=25089`), 11 ms apart, repeated 266 ms later (V,
`mhnet-native-20261205T224738Z-38694.log`).

All four-participant capacities are sufficient: low-level table 4 × 0x130 (native) / 4 × 200
(PSP), game roster LobbyNet `+0x740` 4 × 0x130, platform peer list 4 × 16, announcer list 3 remotes,
slot synchronization 4 visual slots, MHNet adapter roster 4 (§35, 4E.2 tests). Identity mapping is
per peer and unaffected.

### Root cause (V; the 0x8072 value itself is I, see "Log confirmation")

1. The native joiner's announcer sends a directed 0x6005 to each PSP member before its 0x6201.
   MHNet forwards it (outbound 0x6005 is eligible; a broadcast-route record with one unicast
   destination is sent to every peer and receivers filter).
2. The addressed PSP accepts it in `0x088AF454`: the joiner becomes a new low-level entry and the
   PSP game adds its hunter.
3. The joiner's 0x6201 then reaches `0x088AF500`. With three hunters already present, the PSP's
   table holds four valid entries (itself, the other PSP, the existing native, the joiner), so
   `0x088AFBC0` returns 4 and the PSP replies 0x6202 with **status 0x8072 (hall full)**, even though
   the "fourth" entry is the joiner itself.
4. The joiner's `0x10000FD00` receives the non-zero status, sends 0x6205 (blocked by MHNet's
   eligibility policy: the rejection the operator saw) and fails the join with 0x8072. The game
   shows the communication error, closes LobbyNet and calls `matchEnd`; MHNet closes the PRO
   session gracefully (`lost=0`).

With three hunters the same early 0x6005 leaves the PSP at three entries, so 0x6201 is accepted
(update) and the join succeeds, which is why the defect appears only for the fourth hunter. Between
natives it never appears, because the native hall-full predicate does not count the announced
joiner. A PSP joining fourth is unaffected: PSPs send no unsolicited 0x6005.

**What does not contribute.**
- The 0x6205 suppression: the joiner's 0x6205 is a consequence of the hall-full reply. The PSP
  removes the departed joiner through its platform peer-loss path, as the successful iPhone entry
  at 31:20 after the iPad left at 30:37 shows.
- The 0x6202 suppression on the existing native: it only means the joiner learns that native
  through the announcer or the 0x6003 → 0x6004 → 0x6005 fallback (already the three-hunter path,
  §27). It cannot produce a non-zero status.
- 4E.2 roster and gameplay limits: hall entry happens before any 0x6704 or QuestNet traffic.
- Stale entries: Windows' first instance (wrong port offset) never reached the Mac PSP, so it
  created no Mac table entry.

### Smallest correction (proposal, approved)

Restore the PSP meaning of 0x6005 toward PSP peers: **an identification reply is sent to a PSP only
in answer to that PSP's 0x6004.**
- On each inbound PSP 0x6004 from a current peer, record one owed reply for that peer (per session
  generation and incarnation).
- An outbound native 0x6005 whose header destination is a **PSP** peer is transmitted only if a
  reply is owed to that peer, and consumes it. Otherwise it is dropped and counted (new diagnostic
  counter, e.g. `lobby.tx.policy unsolicited_identify`).
- 0x6005 addressed to native peers is unchanged, so native-to-native announcements keep their
  original behaviour.
- No new packets, no translation change, no change to 0x6201/0x6202/0x6205 policy or to the PSP's
  own predicate.

Effect: the PSP adds the joiner from its 0x6201 (event 5 as today), counts three entries and
replies status 0. Existing natives are still learned through the 0x6003 → 0x6004 → 0x6005 fallback
after the join window, as in the passing three-hunter case; a PSP joining a hall with natives
learns them the same way (at most one 2 s poll later than with the announcement).

Tests to add: PSP-mixed four-hunter hall entry where the native joiner announces to three members
(announcement to a PSP dropped, to a native kept, 0x6201 accepted with status 0); solicited 0x6005
after an inbound 0x6004 still sent once; stale owed replies cleared on peer removal and generation
change; existing two- and three-hunter hall tests unchanged.

### Log confirmation (V)

Both native logs were read after they were copied (`~/Downloads`). Times are the logs' millisecond
clock. `33147` is the run where the iPhone joined fourth, `39366` the run where the iPad did.

| Check | `33147` | `39366` |
|---|---|---|
| First join round: three `key=24581` (0x6005) then `key=25089` (0x6201), same 20 ms burst | lines 72–75 | lines 72–75 |
| Joiner's `key=25093` (0x6205) | 200 ms after the 0x6201 (line 101) | 233 ms after the 0x6201 (line 111) |
| `lobby.tx.policy eligibility` 0 → 1 (the 0x6205 is refused) | line 106 | line 117 |
| Second round repeats 3 × 0x6005 + 0x6201 | lines 114–117 | lines 121–124 |
| `hall.state` T list | joiner + existing native, no PSP | joiner + existing native, no PSP |
| `matchEnd`, then graceful close, `lost=0`, `platform_count=3` | lines 228, 241 | lines 130, 142 |

The joiner's 0x6205 comes only from `0x10000FD00` after a non-zero 0x6202 status, so a PSP rejected
the join (V). The logs record sizes, not bodies, so the status value 0x8072 is inferred from the
PSP predicate (I). Nothing in the logs contradicts the root cause.

### Implementation (`4E.3-hall-entry-1`)

`IdentifyReplyGate` (`native_lobby.hpp/.cpp`), owned by `BackendOwner`, bidirectional lobby only:
- **Inbound.** Each translated lobby datagram from a current peer is walked; every exact 0x6004
  record (family 2, empty body), unicast or broadcast, owes its sender one 0x6005. Owed replies are
  keyed by the peer ticket (MAC + incarnation): a new incarnation replaces the old count.
- **Outbound.** Before the local 0x6201 of the session generation, a datagram holding a 0x6005 is
  sent only if every 0x6005 record answers an owed reply of the peer it is addressed to (the
  record's destination alias); the reply is consumed. Otherwise the whole datagram is dropped and
  counted. Any other datagram is untouched; malformed walks are left to the existing policy.
- **Join.** The first transmitted datagram holding a 0x6201 ends the gate for the generation. After
  that every 0x6005 passes as before, and solicited replies are still counted.
- **Cleanup.** Owed replies of peers that leave the roster are purged on the next send; a
  generation change resets everything.
- **Diagnostics.** `lobby.tx.policy` gains `identify_requests`, `identify_answered`,
  `identify_suppressed`. Retention is unchanged (no limits).

**Deviation from the approved wording ("for PSP recipients").** On the wire every MHNet peer uses
PSP form, so the owner cannot tell a PSP from a native recipient. The gate is therefore scoped by
time instead of platform: only the joiner's pre-0x6201 window is gated, and only unsolicited
0x6005. This window is exactly where the PSP double count happens. Effects on natives:
- Existing natives' later announcements (after their own join) are unchanged.
- A native joiner's announcement to an existing native is also held back until it is asked. The
  native 6201 receiver adds the joiner by itself (§27), and the existing native learns the joiner's
  identity through the 0x6003 → 0x6004 → 0x6005 fallback (§27). Whether this changes anything
  visible between natives is physically untested.

No packets are created, translated differently or acknowledged; 0x6201/0x6202/0x6205 policy and
both games' predicates are unchanged.

**Tests.**
- `native_lobby` (core): two-, three- and four-hunter entry (pre-join announcements suppressed, the
  0x6201 and later 0x6005 pass), solicited unicast and broadcast 0x6004 (one reply per request,
  whole-datagram decision, non-0x6005 records unaffected, wrong-shape 0x6004 and broadcast tickets
  ignored), joining last, first and in the middle, departure, rejoin with a new incarnation, stale
  incarnation, generation reset, malformed walks.
- `native_host_test` `test_lobby_identify_gate`: the same sequence through the real hooks, owner,
  translator and scripted UDP (suppressed, asked, answered once, re-suppressed, 0x6201, then
  unrestricted).
- Regression: core ctest 32/32 in normal, ASan/UBSan and TSan builds (`pdp_bridge_loopback` skipped
  as before); `native_host_test` 2121 checks normal/ASan/TSan; `hunter_runtime` 24 checks
  normal/ASan; iOS dylib builds with `-Werror`. The test-build warnings in `gameplay_filter_tests`,
  `hall_codec_tests` and `lan_policy_tests` predate 4E.3.

**Physical IPAs** (`multiplayer/local/hall_entry_r1/`, accepted sources with only the dylib
replaced; `preparation-report.json` holds the hashes): `MHFU_mhnet_ipad_hall_entry_r1.ipa`,
`MHFU_mhnet_iphone12_13_14_hall_entry_r1.ipa`.

**Physical acceptance owed (not verified).**
- Mac + Windows PPSSPP + iPad + iPhone, each native joining fourth (both orders).
- Native-first orders (natives join before PSPs), and a hall of two natives plus one PSP.
- Departure and rejoin of a native while three remain.
- Expected native evidence: `identify_suppressed` > 0 and no `eligibility` increase on the
  joiner; on PSPs, a SCENET log with no 0x6202 non-zero status.

### PPSSPP configuration requirement (V, operator)

Every PPSSPP instance must use **port offset 0** (direct P2P). After changing the port offset,
**restart PPSSPP**; the operator's run passed only after the restart. With a non-zero offset the
instance still joins the PRO group but exchanges no lobby records: the first Windows instance in
this run received the Mac's datagrams on 10000, and the Mac received nothing from it (V). The port
mismatch is the inferred mechanism (I).

## 37. Stage 4E.4 — asymmetric peer loss during a quest

Investigated on runtime `4E.3-hall-entry-1` (both natives, read-only); the approved correction is
runtime `4E.4-quest-departure-1` (uncommitted, physically untested). Labels: **V** verified from logs or disassembly, **I** inferred, **U**
unresolved.

### Evidence and clock correlation

- iPad `mhnet-native-20261207T001549Z-39442.log`, iPhone `mhnet-native-20261207T010357Z-34134.log`
  (operator copies in `~/Downloads`). No PPSSPP log for this run was on the Mac (the newest,
  `~/Desktop/ppsspp-windows-test.txt`, predates it), so PRO-server timing comes from the natives.
- Each log uses its own monotonic millisecond clock. Offset iPad − iPhone = 1 608 444 747 ms,
  anchored on the quest load (`lb_scene=-2` → quest index set: iPad 2113051184.042, iPhone
  504606436.848). Independent checks: the file-name start times give the same quest start within
  0.2 s (01:18:09.6Z / 01:18:09.8Z), and the iPhone's app termination (504802878) maps to 116 ms
  before the iPad's next PRO roster publication (2113247741.300). Accuracy ≈ ±0.2 s.

### Observations (all V)

| Event | iPad | iPhone (iPad clock) |
|---|---|---|
| QuestNet roster, 4 participants | 2113048517.696 | 504603799.896 (−0.1 s) |
| Quest load | 2113051184.042 | anchor |
| iPhone stops calling `Tcp*` (quest exit; 828 of ~936 calls in its last quest window) | | ≈504693780 (2113138527) |
| iPad game calls `deletePlayer:` (summary `deletePlayer:=1` in 2113128832–2113139833), `adapter roster=3` | 2113138879.959 | |
| iPad hunter table drops slot 1 (`9ef34ab2f774`, the iPhone's entry 0), `platform_count=2` | 2113138913.289 | |
| Hall return (`lb_scene=0`) | 2113154412.443 | 504697286.138 (12.4 s before the iPad) |
| iPad hall with 3, iPhone hall with 4 (T lists) | from 2113154545 | throughout |
| iPhone terminates → PRO roster on the iPad (`owner.joins roster` 3→4) | 2113247741.300 | 504802878.282 |

- The iPad's deletion follows the iPhone's quest exit by ≈0.35 s. The iPhone left the quest first.
- No PRO change reached the iPad between the quest start and the iPhone's termination: `owner.joins
  roster` (count of roster publications) stays 3 from 2112993186 to 2113247741, the session stays
  joined (`owner phase=4`), and `owner.closes` is unchanged (V).
- No in-quest `deletePlayer:` on the iPhone; its roster stays 4 until termination (V).

### Every path that removes a peer (V, code)

- Registry: only a PRO DISCONNECT record (`Session` membership step → `registry_->remove`) or a new
  membership generation. Neither happened.
- Owner → adapter roster: only `ResultKind::roster` from a `SessionMembershipChange`, or session
  loss / end. None in the window.
- PTP/PDP transport closure, presence ticks, the 4E.3 identification gate and peer incarnations
  never remove a registry peer.
- Adapter: `deletePlayer:` erases the entry (`erase_player_locked`, original `0x100455B3C`). The
  hall presence retention applies only to the LobbyNet watchdog callsite `0x100228EE0` in
  bidirectional mode. An erased peer that is still in PRO comes back only with the next roster
  publication (`STAGE4C2_1_NATIVE_ADAPTER.md`, "Roster republication").

**The removal is local: the iPad's own game called `deletePlayer:` (V). The PRO server is not
involved (V).**

### Why the iPad's game deleted the iPhone

- In a quest the facade `0x100457120` has two callers: QuestNet peer status 6 (`0x100008018`) and
  the Quest/PlayerManager loop `0x1002C1E54`. The loop shows the departure message for the
  departure bit (+0x17B) and the failure bit (+0x179), but calls `deletePlayer:` only for the
  **failure** bit (V, disassembly). A clean quest departure does not delete a player.
- A failure needs a stream failure seen by the game (status 6 after `TcpSend` returns 1, §16). In
  the original, `TcpSend` to a player still in the match returns 0, and a remote `TcpClose` sends
  nothing (§22), so the original never deletes a peer that leaves the quest first (V, §22).
- MHNet makes `TcpSend` return 1 only for a slot marked **broken** without `remote_closed`
  (`NativeStreamSlots`). A slot becomes remote-closed only if `PtpTransport` read an orderly EOF
  before any other error (`invalidate`, first status wins). A reset or write error first
  (`transport_failure`), or a write timeout, marks it broken (V, code).
- Therefore the iPad's stream slot for the iPhone was classified as **broken** when the iPhone
  closed it (I; no other path yields status 6 within 0.35 s of the close).

**Root cause.** When a native leaves a quest before another native, its PTP close reaches the
remaining native as a stream failure instead of the orderly remote close that the 4D.2F correction
handles. The remaining native's game treats it as peer loss and calls `deletePlayer:`, MHNet erases
the peer from the GameKit roster for the rest of the session, and nothing republishes it because
PRO membership never changed. The departing native is unaffected, so the loss is one-sided.

- I, likely transport mechanism: the iPhone's `PtpSocketIo::close` is a plain `close(fd)`. XNU
  answers any segment that arrives for a closed descriptor with RST. If the iPad's data was in
  flight or sent before it read the FIN, the RST follows. XNU then reports `ECONNRESET`, because the
  socket error is checked before end-of-stream. PPSSPP peers (4D.2F) produced a readable EOF first.
- U: whether the reset was seen on receive or on send. Stream counters (`stream_broken`,
  `stream_remote_closed`) and the break reason are not logged, so this cannot be confirmed from the
  existing logs.
- Native-only: a PSP departure takes the verified 4D.2F remote-close path, and the iPad deleted
  neither PSP (one `deletePlayer:` in the window).

### Interactions with earlier corrections

- 4E.3 identification gate: not involved. Generation 2 had already joined, so every 0x6005 passed.
  Diagnostic defect found: `lobby.tx.policy` posts 10 fields but the probe keeps 8 (`kMaxKeys`), so
  `identify_answered` and `identify_suppressed` never reach the log. 4E.3 hall entry evidence must
  come from the hall result itself (four participants on both devices, V).
- 4D.3C presence retention: hall-only by design. It never covers quest-path deletions.
- 4D.2F remote close: covers orderly EOF only. This is the gap.
- §33/§34 session-loss handling: not triggered (no session loss until termination).

### Correction (`4E.4-quest-departure-1`)

**Transport (`PtpTransport`, `PtpBridge`).**
- Each connection records why it left `connected` (`PtpTermination`, first cause wins) with its
  errno: `orderly_eof`, `peer_reset_receive` (ECONNRESET on receive), `peer_reset_send` (EPIPE or
  ECONNRESET on send), `receive_error`, `send_error`, `stream_fault` (MHNet's own malformed-frame or
  capacity fault), `write_timeout`, `connect_failed`, `local_close`, `peer_removed`,
  `membership_ended`. Only the first three are the peer's own end (`ptp_peer_terminated`).
- A peer reset keeps the bytes already received for draining, like an orderly EOF. Path failures
  drop them as before.
- After a failed write the bridge no longer reads the closed descriptor in the same pass, so a
  second, local error cannot discard the bytes the first cause kept.
- Unchanged: socket ownership and exactly-once close, incarnation and generation checks, peer
  removal on PRO DISCONNECT (`synchronize`), the EOF drain.

**Owner (`service_streams`).** After the drain, a slot whose connection ended by the peer's own
action while the peer is still a PRO member is marked remote-closed: the 4D.2F rule, now for any
peer-side end and not only an orderly EOF. Everything else is marked broken exactly as before.
That covers path errors, write timeouts, MHNet stream faults, a peer PRO already removed, and a
connection discarded at membership change.

**Why this cannot hide a genuine failure indefinitely.**
- Remote close ends when the PRO server removes the peer or the session ends: `mark_peer_lost`
  restores `TcpSend` = 1 on the next owner pass.
- It also ends when the game closes or reuses the slot (normal quest exit).
- A dead device or a lost network ends the PRO TCP connection, so PRO removes the peer.
- Path failures (timeouts, unreachable host or network) were never peer terminations, so they still
  fail at once.
- No timers, packets or game-state transitions are added. Peer lifetime follows match membership,
  which is the original GameKit contract (§22).

**Diagnostics.**
- `quest.stream` (change-only): connected, remote_closed, peer_reset_closed, broken, removed,
  peer_lost, send_failures (`TcpSend` returned 1), discarded, closed, last_reason (`PtpTermination`
  ordinal, named in the text), last_errno.
- `quest.stream.end`: one counter per `PtpTermination`.
- Probe records widened to 12 fields and 64 text bytes. Array posts are size-checked at compile time
  (`post(name, fields)`), and any runtime overflow is counted and logged as
  `truncated fields=… lines=…`. Retention unchanged (no caps, rotation or deletion).
- Audit: every probe post was checked. Only `lobby.tx.policy` (10 fields) was cut. `lobby.send`
  and `lobby.receive` deliberately split into `.limit` / `.owner` events. Text was cut at 39
  characters, which shortened lifecycle notification names; it now fits them.

**Tests.**
- Core `questnet_transport`: the reason for each end, which ends keep or drop buffered bytes,
  stream faults, local closes.
- Host `test_questnet_eof_drain`, ten scenarios through the real hooks:
  - PSP orderly EOF in the four existing shapes;
  - native peer reset on receive with buffered data;
  - peer reset on send after data;
  - path failures on receive and on send;
  - PRO departure before the reset;
  - the local native leaving first;
  - PRO departure ending remote close;
  - slot reuse in the next quest.
  Each scenario checks the GameKit roster (kept unless PRO removed the peer), the reason counters,
  and the `quest.stream` log line.
- Host `test_lobby_identify_gate`: all ten `lobby.tx.policy` fields reach the log, with no
  truncation.
- Probe `log_host_test`: a full 12-field record, a counted oversize post, a 63-character text and
  a full lifecycle name.
- Regression: core ctest 32/32 in normal, ASan/UBSan and TSan builds (`pdp_bridge_loopback`
  skipped as before); `native_host_test` 2312 checks normal/ASan/TSan; `hunter_runtime` 24 checks
  normal/ASan; probe host tests OK; iOS dylib builds with `-Werror`.

**Physical IPAs** (`multiplayer/local/quest_departure_r1/`, accepted sources with only the dylib
replaced; hashes in `preparation-report.json`): `MHFU_mhnet_ipad_quest_departure_r1.ipa`,
`MHFU_mhnet_iphone12_13_14_quest_departure_r1.ipa`.

**Remaining uncertainty.**
- The TCP-level event in the failing run is inferred, not observed: probably a reset after the
  iPhone's plain `close()`, per XNU's handling of data that arrives for a closed descriptor. Those
  logs predate the new counters. The correction covers both possibilities (reset on receive, reset
  on send) and an orderly EOF, so it does not depend on which one occurred.
- If a native close ever surfaced as another errno (e.g. ETIMEDOUT), it would still be treated as a
  failure. The new `quest.stream` reason and errno would show it.
- Hall resynchronization after return is covered offline only through the kept GameKit roster and
  the absence of a `TcpSend` failure. The game's own hall behaviour with the retained peer is the
  same path the PSP-first case already uses (§22, physical PASS), but it is unverified for
  native-first departures.

**Physical acceptance owed (not verified).**
- A four-hunter quest where each native leaves first in turn, and where a PSP leaves first.
- Every remaining hunter keeps the leaver and returns to a hall of four.
- Expected evidence on the remaining native: `quest.stream remote_closed` rising, with reason
  `orderly_eof` or `peer_reset_*`; `send_failures` unchanged; no `deletePlayer:` in the quest window.

### Physical acceptance of `4E.4-quest-departure-1`: FAILED (iPad `mhnet-native-20261207T020913Z-39523.log`)

Full analysis: `ARCHITECTURE_REVIEW.md` §4.5. Summary:

- **Log (V, iPad monotonic ms).**
  - Quest load at 2116197707.
  - At 2116262237: `quest.stream remote_closed=1 broken=1 peer_reset_closed=0 send_failures=0
    discarded=0 closed=0 last_reason=orderly_eof`.
  - At 2116262370: `adapter roster=3`, and `quest.stream.end` shows `orderly_eof=1` with every
    other reason 0.
  - At 2116262403: T and P lose `9ef34ab2f774`; `lb_scene` is still −2.
  - At 2116262470: `closed=1`.
  - One `deletePlayer:` in the window ending 2116264104, none later. The hall return
    (2116268470–268636) shows three hunters.
- **`broken=1` with `remote_closed=1`** is the remote-closed slot state (`mark_remote_closed` sets
  `broken` and the flag; both counters rise). It is not a failure (V).
- **The deciding path.** One `deletePlayer:` plus one game `TcpClose` is the QuestNet setter
  `100007FB4(idx, 6)` (`100008018`, then `100217AD4`) (V).
  - The Quest loop's `deletePlayer:` (`1002C1E54`) is unreachable in normal flow. Its failure bit
    is cleared at loop entry (`1002C1D5C`) before it is re-read (`1002C1E30`) (V). That corrects
    the "two callers in a quest" statement above: only the setter deletes.
- **Status-6 sites ruled out for this run (V):**
  - send pump `10000859C`: every nonzero MHNet `TcpSend` return except −1 is counted, and
    `send_failures=0`;
  - recv pump `100008A8C`: the iOS facade `10035F2AC`/`1002179A4` never returns a negative;
  - status checks `100009B7C` and `100009AE0`: the status stub `100217988` always reports state 4
    and backlog 0x2000;
  - readiness and settlement: not in state 4;
  - `100009950`: it would mark every remote 6.
- **Remaining sites.**
  - Status-vector apply `1000099F8`/`1000099AC`. It runs for flag-0x10 frames from a peer in
    status 3/4, and sets any non-6 entry to 6, including a departed peer in status 5. It is the
    leading explanation (I).
  - The controller's 60 s status-4 deadline (`100009118`) and 60 s inactivity (`10000911C`,
    statuses 1–4 only). Possible, but not coupled to the close (I).
- **PSP side (V, `pd.sh` decompiles).** `088A7F6C`, called first by the reliable send pump
  `088A812C`, sets status 6 for any peer whose `GetPtpStat` state is not 4. `088A812C` carries the
  status vector at least every 1–2 s. MHNet forwards the vector unchanged
  (`gameplay_filter.hpp:3-6`). Propagation needs a third participant that is a PSP. That explains
  why the §22 two-hunter case passed after 4D.2F.
- **The quest-exit path (V).**
  - Exit `100206CD0` → `1002C12C0`: command 4 only if the local status is 3, then one tick, then
    teardown `1000098D8`, which zeroes every status without the setter and closes the handles.
  - Command 2 (status 4, 60 s, area transitions `100203948` and `100205268`) suppresses
    command 4.
  - In the original iOS game, a peer that leaves first is never deleted.
- **Reassessment of this section.**
  - "No other path yields status 6 within 0.35 s of the close" is wrong: the vector path was
    omitted.
  - The TCP reset inference is unsupported for this run, which had an orderly EOF and still
    deleted.
  - The 4E.4 transport changes and diagnostics are correct but do not fix the defect.
- **Correction to §16:** config +0x54 is stored at controller +0x134 (60.0), and +0x50 at +0x13C
  as the integer 15 (`100007F28-100007F40`, V).
- **Open (U):**
  - the iPhone and PPSSPP logs of this run;
  - PPSSPP's PTP status after a remote close;
  - whether game code relies on the status-6 erasure from `getMatchPlayers:` during a quest.

  No fix is proposed here: incremental fixing is suspended pending the architectural review.

### Phase 2 correction (2026-12-08, offline, uncommitted)

MHNet no longer turns the game's quest decision into a network-membership change:
- `deletePlayer:` from any original caller (`10000801C`, `100228EE4`, `1002C1E58`) keeps a
  PRO-listed peer. The only exception is a peer whose own 0x6205 departure was received.
- Presence expiry is removed.
- A stream that ends while its peer is in PRO keeps `TcpSend` at 0.

The original game routines, timers, status setters and the forwarded vector are unchanged. The
iPad game still sets 6 and still calls `deletePlayer:` in the 4E.4 case (harness, V).

Updated expectations: `test_questnet_eof_drain` scenarios 6/7 now expect 0 while the peer is a
member. Details: ARCHITECTURE_REVIEW.md §15; harness results:
`native/mhnet/test/original/HARNESS.md`.

### Phase 2 physical acceptance (§37 closure for the observed case)

Physical acceptance of `phase2-pro-membership-1` (2026-12-08, operator report): **PASS for the
observed scenario.** The iPad no longer lost the iPhone hunter after returning from a quest, which
was the 4E.4 failure. No device logs have been analysed yet. Not physically verified: other
return orders (PSP-first, iPad-first), genuine disconnect and rejoin, repeated quests, 0x6205
departure, the documented residuals, and the deferred pre-0x6704 two-participant default. Those
remain verified offline only (harness) or open.

## Seat reservation compatibility correction (I8 r2; physical acceptance pending)

Current findings supersede the earlier "no native seat field" inference and historical
unsupported-seat entries above. No game-owned predicates, availability decisions or animation
code are changed. The observed sit-button failure is not proven to be an I8 regression.

Native local interaction1002A6534, branch1002A7128, sets LbManager+8=0x14, +0x38=0x5A,
and emits X11 through1002293A0. Recipient10022DE1C chooses a roster identity by the original
ordering/status rules (can be self). PSP local interaction09AAD350 has the corresponding
pending-state/seat-request branch. Native request consumer1002A868C /PSP09AB0F60 checks
seat occupancy and replies X13 to the requester. Native reply1002A874C /PSP09AB10D0 checks
sender and pending state; success enters1002A7588 /09AAF970, which checks eligible motion
and occupancy, sets target position/heading, starts motion15 and records the claim. X12's
consumer1002A8720 /09AB0FF8 clears the local claim and resends6101. Original pending-state
and later animation transitions remain game-owned; the numerical0x5A counter is not changed.

| Carrier/subtype | Payload contract | Current support |
|---|---|---|
| Directed6404/11 | Exactly2 bytes; low byte seat index, second byte unread by request consumer | Both directions; byte copy |
| Directed6404/13 | Exactly2 bytes; seat index then availability (0 occupied, nonzero available) | Both directions; original result copied |
| Directed6404/12; broadcast6402/12 | Exactly2 producer bytes; release consumer does not depend on payload contents | Both directions; byte copy |

Both central producers copy a short for11/12/13: PSP0889D8A8 writes X length0x0E
(header12+payload2); native1002293A0 writes0x16 (header20+payload2). These are two-byte
slots, not a demonstrated endian-swapped scalar. No interpretation/rewrite of the second
request/release byte is required. Native12's fallback recipient helper10022DF20 returns null
if the referenced participant is absent; the central producer maps null to broadcast, otherwise
unicast. Native11 uses an address of the selected identity,13 the requester's identity. The
existing explicit local-send path in PdpTransport handles self; no fabricated network response
is added. Headers, repeats, sender membership, nested/outer destination equality, route,
generation and lifetime validation remain in the existing pipeline. All other two-byte nested
types and broadcast11/13 remain unsupported. Native D/X body44 /PSP36; full datagrams78/60.
This does not enable the unrelated77-byte native variant.

Native1002A8B04 writes seat index+1 to the local participant record+0xBA. The native B
minidata starts at record+0x28, so its seat offset is0x92. Occupancy reads LobbyNet+0x7FA,
stride0x130, agree. PSP09AAF970 writes record+0xAC; B starts+0x20, giving0x8C; occupancy
reads LobbyNet+0x628, stride0xC8. Zero is no claim/release. Both bytes now map bidirectionally
in the shared minidata converter used by6101 and embedded participants/quest rosters. Native
0x92 is no longer incorrectly rejected as padding; other gap-byte checks remain unchanged.
Native-to-native travels via the existing PSP wire representation, preserving the same claim.

Evidence reused: local/stage4d1/{native,psp}.txt (producer/dispatcher and11–13 consumers),
local/stage4b46/{d3,d6}.txt (PSP action/claim paths), local/stage3a/disassembly.txt
(native1002A7128,1002A7588,1002A8B04,10022DE1C,10022DF20). I8 gesture still requires three
touches/1.2s, with cancellation/delays disabled and simultaneous recognition allowed; no static
basis establishes consumption of an ordinary single-finger sit tap.

Runtime i8-seat-compatibility-2. Compilation/package inspection only; no tests or gameplay
executed. Manual acceptance must establish claim/release, occupied-seat rejection and sitting
in the exercised platform directions; source symmetry alone does not prove physical success.

## I8 r2 manual acceptance

Operator reports manual I8 r2 PASS for UIKit settings panel, hall selection and seat interaction. This is observed acceptance for the exercised session; all24 halls, every profile operation, occupied-seat contention and all platform/host-role combinations are not individually established. No new diagnostic log was reviewed for this acceptance. No tests or rebuild were performed during checkpoint preparation.

## Public hall-full presentation correction

Localized lobby bank0/message0x25E and its existing8052 Dialog callers are verified. The
pinned iPad r2 patch adds8072 equality to1002324AC/100232F24 only; result/admission/cleanup
are unchanged. See PUBLIC_MEMBERSHIP_ADMISSION.md r2 for resource offsets and passive6202
status diagnostics. Physical acceptance pending; PRO peer count is not game hall occupancy.


## Public membership r3 — Arcade hall-full presentation

PID43109 confirms delivered6202 status8072,6205 and graceful matchEnd without update10000.
The r2 EnterHall selectors were correctly packaged but missed rCallbackEnterLobby
(10022B94C), which preserves result8072 at LobbyNet+2104 and sets failure flag+2108.
Arcade common error handler10042B87C selected index4F/message50 (communications error).
The guarded r3 patch at10042B89C selects existing index4C/message4D for8072 only,
without changing result, failure flag, bit15, admission or cleanup. Existing EnterHall
presentation patches are retained for their separate paths. Other Arcade errors preserve
the original bit15 selector. Runtime public-membership-diagnostic-3; manual acceptance
PENDING. No tests or gameplay executed. Browser assets remain unchanged.


## r5 LobbyTask common-error presentation and coverage audit

PID43337 gen2 delivers8072 twice; graceful rejection persists but generic text is observed.
Packaged r4 contains all r2/r3 branches. Earlier Arcade-only coverage was incomplete.

Cached native disassembly direct reads of LobbyNet+2108 (five):

| Read | Role | Coverage |
|---|---|---|
|100231084|LobbyTask common-error path in100230FC0|r5 result8072 selector at10023108C|
|100231EA0|EnterHall state-machine error precheck|Separate EnterHall/setup path; retained result selector1002324AC|
|1002328CC|Alternate EnterHall state-machine error precheck|Separate EnterHall/setup path; retained result selector100232F24|
|100232BD4|Initialization step after1002289CC/reset and10022A1D0|Setup failure path before EnterHall request; unchanged|
|10042B890|Arcade common-error handler|Retained r3 selector10042B89C|

For original6202 rejection,10000F94C completes through10001498C to rCallbackEnterLobby
10022B94C, which stores the result at2104 and sets2108. LobbyTask's caller10022FDA8
executes100230FC0 for its active state before further state processing. At10023108C the
r5 guarded branch reads2104 and selects the existing localized lobby25E caller10023109C
for8072. Otherwise it executes original LDR and returns to original TBZ100231090. The
success text branch bypasses bit15 clearing, preserving flags and cleanup. Scratch x10/x11,
SP and NZCV restored on both branches. No callback result or game-owned state is written.
This audits direct accesses in the cached executable, not a proof of arbitrary indirect aliases
or runtime UI execution. Both known common consumers of the EnterLobby failure now covered.

Private assembler/disassembler evidence: multiplayer/local/public-admission/ipad-r5/
lobby-selector.s/.o. Static encoding comparison and packaged byte/branch verification are
artifact inspection, not execution tests. Runtime public-membership-diagnostic-5; manual
acceptance PENDING. r4 diagnostics retained. registration.* fields now explicitly core_gen
for transport/codec/recipient stages and native_gen for owner/permit/barrier/copy stages.
Zero unavailable epoch/incarnation fields retain their previous meaning. No networking,
capacity, timer, solo entry or retention changes. Browser assets unchanged.


## r6 minidata room-owner discovery reference

PID43385 independently confirmed A8:D8:F2:0F:E7:00: ten6005 and24/25 of6101 fail
codec status22 missing_membership while header-only6003/6004 pass. The nonzero room-owner
reference is a strict dependency in convert_minidata: PSP B+98 MAC6 → native B+A8 alias16.
The packet sender itself is actively admitted; unrelated referenced owners may be waiting
in the separately validated PRO discovery catalog. The exact referenced MAC was not captured.

The shared minidata converter now tries active registry mapping first, then supplements
ONLY this room-owner field from a bounded, owned, generation-bound snapshot of existing
PRO catalog MACs. Session supplies it only for a joined relay membership with matching
registry generation. Existing canonical encode_unicast/decode_unicast define both directions;
no owner is cleared, guessed or inserted into any registry. Unknown/disconnected identities,
broadcast/invalid aliases and other validation failures remain rejected. Retiring-identity
errors remain errors; fallback applies only to missing_membership. No room byte/state edits.

This is metadata reference resolution, not a new participant, routing destination, transport
source or presence source. All source/header/roster identities still use the active registry.
Waiting traffic still receives status16; four-hunter projection, Phase2 membership, capacity,
solo admission and timers are unchanged. Promotion is unchanged: PID43385's32 status16
records all preceded promotion; no selected inbound records after promotion were captured.

LobbyContext owns up to256 MACs (same bound as existing PRO catalog), avoiding dangling
references during catalog mutation. Stream policy equality compares the snapshot so pending
streams cannot silently cross a changed discovery-reference context. LAN retains prior mapping
behavior (no discovery fallback). r5 presentation patches, passive diagnostics, explicit
core_gen/native_gen and retention preserved. Browser assets unchanged.

Runtime public-membership-diagnostic-6. ARM64 compile/package inspection only; no tests,
gameplay or servers. Manual acceptance PENDING. Local artifact report: ipad-r6/delivery-report.json.


## r7 passive hall-admission error propagation observer

Runtime public-membership-diagnostic-7; manual acceptance PENDING. No presentation or
networking correction in this increment. r6 room-owner mapping and r5 presentation patches
remain byte-identical; browser assets unchanged.

Existing hunter observer assembly helpers, HunterRegisters/Memory reader, exact-target
validation and asynchronous probe reused. Separate callback cell10074C998 occupies verified
unused bss/common alignment padding; existing hunter cell10074C990 unchanged. Shared
state-saving trampoline at1000030A0 saves SIMD, GPR, NZCV/FPCR/FPSR and errno, invokes an
optional diagnostic callback, restores state, then executes each original instruction.
Sites are original non-PC-relative STR/prologue/RET instructions. No game storage, result,
text or predicate is written by the callback. Only diagnostic state and callback cell change.

Original admission completion is observed at10022B984 (rCallbackEnterLobby, incoming w9).
admission.complete always logs this result;8072 enables a diagnostic-only session marker.
All18 direct STR writes to LobbyNet+2104 are observed while that marker is active, including
successful callbacks overwriting a prior error. admission.result_write records old/next
values, site/object, error flag and read validity immediately BEFORE the displaced original
STR. It is not a second game write. The marker survives matchEnd/teardown and is reset
when native session generation changes; it never controls game admission or dialog selection.

admission.matchEnd snapshots result/error flag before the existing adapter match_end call.
Final Dialog100440050 and MessageDialog1003667DC entries log original caller, text pointer,
current result/error/room flags and resource/bank/message ID. Getter entry/return pairs
10021F8A4/10021F8E4,1001FCC50/1001FCC90,100435230/100435270 correlate exact returned
text pointers with IDs in a per-thread16-entry cache. resource0=Lobby,1=GameSys,2=Arcade.
Unmatched pointer is explicitly message/bank/resource=-1, never guessed from text or the
last lookup. A static cache match is message provenance, not proof the operator saw that UI.

All error-flow probe events bypass sampling/token buckets. Existing logger queue/write-failure
accounting and unlimited unique-file retention unchanged. Require admission.observer installed
before interpreting absence. Validation failure leaves the observer cell null and never gates
multiplayer. Private hook manifest/assembly under multiplayer/local/public-admission/ipad-r7/observer/.
Compile and static/archive inspection only; no tests, gameplay, servers, commits or pushes.
