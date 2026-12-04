# Stage 4D.0 — Shared protocol assessment

Baseline74d11da; read-only production investigation. Existing notification observer remains
uncommitted and unchanged. Latest notification experiment is **inconclusive**: operator reports
no false notification despite repeated retained timeouts. Bug remains OPEN, low priority;
retain the optional observer. It is not a prerequisite to quest-posting development.
Equipment rendering is operator-confirmed on both platforms. Native accepted quest absent from
PSP board remains OPEN; native-to-PSP gifting remains OPEN/deferred, not investigated here.

## Decision

Retain MHNet and extend its existing structural codecs by **proven body grammar plus explicit
exceptions**. A universal opaque forwarder is not justified. Much envelope/field conversion is
already generic; a new message need not require a new hand-written translator. However a carrier
family is not a promise that every nested payload shares the same ABI or semantics. There is
no defensible percentage of whole-protocol compatibility from the bounded evidence.

## Confirmed shared paths and differences

| Layer | Existing evidence | Reusable operation / limit |
|---|---|---|
| Lobby construction | PSP088AFE90 / native10000E5CC; append helpers in serialization records | BE32 prefix, BE16 header fields, packed20/30-byte record; map6/16-byte destination and recalculate body length. Preserve sequence/transaction, not source-length counter stride. No global byte swap or host alignment insertion. |
| Sequence/dispatch | PSP088ADA44,088AD87C,088AE988,088AEB80; native1002186F8,100218584,10000D450,10000DC78 | Same transport-prefix role and key+kind handler lookup. Kind2 also consults transaction history; state/response rules still matter. |
| Participant data | Existing D/B translators in lobby_codec.cpp | D is BE16(18)+18 bytes. Identity appenders use8/16-byte containers (distinct from6/16 destination). B is PSP0xA0/native0xBA: first0x79 game bytes copied, control flags/status relocated, bounded gaps/padding handled explicitly. Not a wholesale struct copy. |
| D+X game channel | PSP0889D8A8 / native1002293A0; events9 and0xB via0889B1A4/10022AAF0 and unicast handler | 6402 and6404 share grammar. X has LE32 type,6/16 destination and PSP2-byte residue:12/20-byte header. Transform D/X once; copy only payload layouts proved shared. |
| Gameplay | PSP088A7860/088A812C/088A8C78; native100008270/100009B9C | Matching six-byte framing, optional four-byte peer-state vector, variable inner records. Some anonymous control records are byte-identical; arbitrary simulation payloads are not proved equivalent. |

Equal X payload examples already exist: fixed scalar/vector slots (types1/3/4/11–15/17 by
recovered constructor table); types10/15 have stronger consumer/runtime evidence and existing
special padding/finite-value handling. Equal size alone is insufficient: types6/7/8 have
source-field differences; type18 is composite; types0/2/16 differ in layout/size; type5 is
variable and unresolved. Native-only19–22 have no recovered PSP producer switch equivalent.
These are examples of reusable grammar versus exceptions, not a new allowlist or an exhaustive
message investigation. No quest semantics are assigned to these numbers without caller evidence.

## Policy versus compatibility

Fundamental correctness: current-member identity mapping, recipient routing, nested identities,
length/buffer bounds, body grammar, participant/session index meaning, native selector ABI,
UDP lifetimes, permits, anti-replay presence credit and terminal settlement. Native GameKit
wrappers/virtual connection handshakes must not be forwarded as PSP application traffic.

Experimental restrictions: outbound_lobby_eligible currently admits a small hall set;
convert_hall_record admits only selected X types; native UDP hook rejects non10000 traffic;
PdpBridge consumes/drops20001; native TCP selectors remain unsupported. These are staged support
boundaries, not evidence that quest traffic is inherently incompatible. They cannot safely be
removed together without replacing their validation. Minidata gap/seat/ASCII policies are hall
profile assumptions to re-evaluate only if the representative path needs them. Zeroing proved
unwritten/unread bytes and reshaping identities are compatibility rules; arbitrary padding
passthrough is not automatically safer. Logging availability is never networking authorization.

## Shortest next increment

1. Stage4D.1: follow **one quest-post operation** to its existing central producer and PSP
   consumer (including the recovered PSP overlay when relevant). Establish carrier/type,
   actual body grammar and required quest/state fields; compare the matching PSP producer.
   Current quest-board absence is consistent with unsupported X/state handling, but the exact
   failed message and cause are UNKNOWN. The advertisement could also involve minidata or a
   native-only mechanism: do not name a quest type or enable a family from this observation.
2. Reuse D/X, participant or identity-list conversion as appropriate. Represent proved shared
   payloads with a bounded schema/size rule and generic copy, reserving specialized transforms
   for actual layout differences. Enable only the validated related workflow subset in BOTH
   codec and outbound eligibility. Test representative values and family exceptions, then
   target quest appearing on PSP, join/cancel and roster agreement. No every-message survey.
3. Next prove transition/session participants, ordering and endpoints. Native20001 requires an
   explicit validated PDP path; retain current permit/lifetime/accounting machinery. Reuse
   gameplay framing and proved common records without pretending arbitrary combat bytes match.
4. Reuse portable PtpTransport state/completion/queue logic, but add the missing real stream
   backend and native selector adapter. Current PdpSocketIo::open rejects non-datagram resources;
   portable PTP is not already an installed native TCP path. Preserve native slot/listener
   ownership, partial I/O, participant-index ports20000+index and reconnect cancellation.
   First end-to-end goal: two hunters enter one fixed quest; broad combat acceptance comes later.

A higher interception point at1002293A0 could expose typed X payloads, but cannot remove the
PSP serialization differences, native-only semantics or session/index requirements. It would
add hooks and bypass proven transport boundaries while solving no demonstrated blocker. The
existing GameCenterSupport byte boundary already removes the irrelevant GameKit envelope.
Prefer incremental codec extension; reconsider interception only for a concrete untranslatable
structure with a verified common semantic API on both games.

## Evidence and limits

Reused analysis/psp/SERIALIZATION.md, analysis/ios/SERIALIZATION.md,
analysis/protocol/{LOBBY_TRANSLATION,LOBBY_MESSAGE_MATRIX,GAMEPLAY_COMPATIBILITY,PARTICIPANT_ORDERING}.md,
STAGE4B_LOBBY_SCHEMAS.md (later overlay/consumer findings supersede its older missing-overlay
notes), TRANSPORT_ADAPTATION.md and current lobby_codec/native_lobby/pdp_socket/ptp_transport
sources. Historical matrix readiness labels are not current production allowlist claims.
No new Ghidra run, packet enumeration, evidence reconciliation, regression tests, code change,
IPA or experiment was needed. Shared framing is confirmed; universal payload/gameplay
compatibility and the quest-posting root cause are not. This is a strategy, not Stage4D.1
implementation or authorization to loosen current gates.

## Stage 4D.1 outcome

The authorized implementation follows this decision. A representative native/PSP quest acceptance
trace identifies structured room advertisement `0x6606`, with `0x6602` discovery replies, rather
than an added X type. The previously missed shared room-writer helper corrects the older
HEADER_ONLY classification for those two rows. Bounded joining/member-list/cancellation support
and offline verification are recorded in [Stage 4D.1](STAGE4D1_QUEST_ADVERTISEMENT_JOINING.md).
Physical quest-board/join/cancel acceptance remains pending; gameplay/PTP remain restricted.
