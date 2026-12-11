
> **r8 distribution update — scoped manual PASS (operator report).** Hall-full presentation
> now works in the observed r8 attempt. Both browser device profiles now include the
> attempt-scoped reason correction and28 guarded observer sites. Browser/iPhone distribution
> acceptance beyond that observed iPad scenario remains PENDING. Provisioning, configurations,
> saves and ordinary patching retained. Earlier r7/frozen distribution notes are historical.
> ARM64 and browser compilation only; no tests, complete IPA, gameplay or servers executed.

# Public PRO membership admission diagnostic correction

Runtime: public-membership-diagnostic-1. Source and compile inspection only; no tests executed.
Physical acceptance pending. Browser patcher assets intentionally remain at the prior build.

## Evidence and original behavior

PID43041 log (Downloads/mhnet-native-20261211T031030Z-43041.log): gen2/gen5 terminated with
capacity_reached15, gen4 with invalid_nickname8, membership layer3, no OS errno. Gen5 joined
with3 peers at424 control bytes, then failed at563 (another139-byte CONNECT). Initial563-byte
batches match4 CONNECT records plus7-byte BSSID. The offending nickname bytes were not logged.

Cached PPSSPP proAdhoc.cpp addFriend keeps an independent discovery list, updates nickname
metadata for known MACs and caps it at MAX_ADHOC_FRIENDS256. It does not equate discovery
capacity to MHFU's four-hunter game table. Friends are prepended; deleteFriendByIP selects the
first token match. Original game joins remain the6201/6202 path: handlers088AF848/0889C914
and native10000DCEC enforce capacity/full8072. This correction does not replace those decisions.

## Corrected admission policy

Session owns a PRO catalog of at most256 remote peers, separate from PeerRegistry's unchanged
three remote game slots. Existing admitted peers are never evicted by new advertisements.
A validated peer that cannot fit the projection remains waiting; its packets receive no game
routing/identity authorization. The existing receive paths discard nonprojected sources.

On a genuine PRO disconnect, resolve the newest known token match over the full catalog,
including waiting peers. Removing a waiting peer cannot remove an admitted hunter. If an
admitted peer leaves, retain the survivors and promote the oldest waiting peer into the vacant
projection slot, using normal registry incarnation/transport synchronization and full roster
publication. No hunter minidata, join acknowledgment or game action is fabricated. The FIFO
waiting policy is MHNet's stable bounded projection policy, not a claim that original MHFU
exposes all256 PRO peers. Game-owned capacity predicates and indexed quest roster stay intact.

The256-entry discovery bound mirrors PPSSPP: additional validated unknown advertisements are
ignored/counted, without eviction or ending the session. Beyond that bound, ignored peers are
not tracked or promoted. Shared-token DISCONNECT cannot uniquely identify a peer; newest-known
resolution remains a protocol limitation, especially when peers beyond the catalog limit exist.
No claim of unbounded membership or unique shared-IP disconnect identification is made.

MAC validity, local identity, alias/MAC-tail collisions, and LAN endpoint collisions remain
strict, including collisions against waiting peers. Same MAC with a changed transport token
still fails closed. Existing LAN allowlisting, lifetime/generation checks, replay protection,
retirement/rejoin handling and Phase2 PRO ownership remain in place. Catalog state is cleared
on membership teardown. Allocation-pressure retries do not consume a disconnect before its
lookup completes; promotion has a retained stage before transport refresh/publication.

## Remote metadata

Registry accepts remote nickname bytes up to the actual128-byte wire width. Empty, control,
non-ASCII and full-width values are opaque bounded metadata, not game identity or a game-name
encoding assertion. Parser still stops at first NUL. Known-MAC nickname updates cannot change
MAC/token identity or routing revision. Local configured/login nicknames retain existing ASCII
and127-byte restrictions. Actual hunter names in game descriptors have unchanged validation.
No nickname is copied into a fixed native name buffer; aliases remain MAC-derived.

## Diagnostics and manual acceptance

pro.membership logs change-only counts independent of relay-counter sampling: known,
waiting_announcements (cumulative capacity outcomes, not queue depth), catalog_limit,
promotions, opaque_names (accepted values that violated the old metadata policy), generation.
No nicknames, MACs or token values are printed. server.terminal keeps its existing meaning;
a nonfatal capacity diagnostic is not evidence of a terminal session failure.

Manually join the public hall; verify a fifth PRO announcement does not remove existing
hunters, unusual peer metadata does not terminate the session, and the projection stays4 total.
Check genuine admitted/waiting-peer departures, promotion, hall reentry and quest behavior.
Save complete native logs and ordinary PPSSPP console logs. No timed recording or debugger.
Native-to-native, shared-token cases, LAN and >256-peer exhaustion are not physically verified
by compilation. Existing test expectations for strict remote nicknames/capacity termination need
focused review when tests are separately authorized; no historical test PASS is claimed here.

## r2: original localized hall-full presentation

PID43073 gen1 records known4 / waiting_announcements1 / opaque_names1 without a membership
termination. It later leaves the hall through game-owned admission failure and matchEnd, not
update10000. Actual incoming6202 status was not present in that text log. Older archived
physical captures contain14 recognized6202 records, all status0; none confirms this rejection.
PRO discovery count alone is not hall occupancy evidence.

The existing localized full message is lobby bank0, index606 (0x25E): English
"Unable to enter because the room is full." File message_eur/lobby_str_e.pac, offset0x5617;
French/German/Italian/Spanish have the corresponding entry. Message table10071262E+0x24
contains0x25E. Lookup10021EDC0 selects bank0 via10021F8A4. Existing callers1002324E0 and
100232F58 use this message in8052 error branches, then Dialog100440050. Another caller
1002310B4 uses the same resource via the original full-message flag. No new strings are added.

r2 statically patches only CMP instructions1002324AC and100232F24. Each branches through a
32-byte stub at100003000/100003020, in verified zero executable header padding outside all
sections/load commands and beyond the existing observer cave. For8052, flags are preserved;
for8072, equality selects the existing full branch; for every other value the original CMP
flags and w9 are restored. The original B.NE and subsequent original instructions remain.
No return code is remapped, no admission/occupancy predicate or cleanup code is changed.
UUID,15 observer hooks and callback cell remain intact. The helper pins source executable
SHA25b49af0a1d88a699763e9ae3d7edb7eb0378454feaadd698957d36039b88f4d and checks site bytes,
branch ranges, executable mapping and cave vacancy before emitting the modified executable.
This is currently the pinned iPad executable only; browser assets are deliberately unchanged.

Passive hall.admission_response logs each delivered native6202 status, generation and record
length/offset, including an explicit hall_full flag for8072. Native headers are walked using
30 + the BE16 body length at record+4; the old passive incoming walker had incorrectly used
the family/kind bytes as a length. Correcting this logging traversal does not alter delivery,
codec validation, game memory, message handling or outgoing packets. The event describes
native delivery, not proof that the original game accepted or acted on a response.

Runtime public-membership-diagnostic-2. ARM64 compile/package inspection only; no tests,
gameplay or server execution. Manual acceptance must compare a genuine full refusal against
a genuine connection failure, and verify the logged actual6202 status. Do not infer either
case from the count of PRO advertisements. New iPad IPA changes only dylib and the two static
selector sites plus64-byte padding stubs. Configurations, I8 and public membership remain.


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


## r4 passive participant-registration diagnostics

Runtime public-membership-diagnostic-4. Networking/admission policies and all r3 presentation
patches retained. Browser assets unchanged; manual acceptance PENDING.

Registration keys6003/6004/6005/6101/6201/6202 bypass diagnostic sampling/token buckets.
The existing asynchronous probe and unlimited unique-file retention are reused. Its bounded
in-memory queue and IO failures remain possible; existing dropped/write-error accounting must
be checked before treating an absent event as proof. No packet is retained for logging retries.

Events registration.dequeued/translation/ineligible/mode_suppressed/identify_suppressed/eligible/
routing_refused/submitted separate translation from eligibility and submission. Destination
events carry each actual expanded remote MAC and operation ID; tx_call records the original
TransportWriteDisposition and errno; tx_final records terminal Status including cancellation,
timeout, stale permit and send failure. Final records summarize each unique selected family
in the parent, not each repeated record. Status0 terminal success proves only local send completion.

transport_read logs MAC/ports before source/port checks (status1 invalid source,2 wrong source
port,3 truncation); transport_admit and codec preserve exact Status ordinals. recipient_rejected/
accepted separate address filtering from conversion. queue uses InboundPush ordinals;
native_copy logs the frozen peer incarnation and receive epoch/revision, status1 for truncation.
delivery_stale observes rejected queued records. delivered is an additional hook observation,
not original-game acceptance. wire_seq is the BE32 packet prefix, not the queue sequence.

peer/dest are numeric48-bit MACs (format as12 hexadecimal digits); dest is the embedded record
recipient except tx_final where it is the actual transmission destination. Native broadcast
aliases decode to FFFFFFFFFFFF. Zero means unavailable/unparsed, not a fabricated identity.
Generation at transport/codec is core membership; owner/native-copy/permit events use native
lifetime generation. Fields unavailable at earlier stages (incarnation/epoch/revision) are0;
join stages by wire sequence, MAC and time, then operation ID for sends. registration.ports
adds ports/wire_seq alongside the named stage.

barrier_staged/barrier_socket record selected families discarded by the existing activation
barrier with the requested native lifetime. No barrier or routing decision is changed.
No tests/gameplay/server launch. Compile/package inspection only; see private ipad-r4 report.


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


## Checkpoint through public-membership-diagnostic-7

Operator reports scoped manual PASS for hall-full admission rejection and correct localized
message presentation. This does not establish acceptance of every r7 diagnostic hook or
all public-server, role or device combinations. Earlier PENDING presentation entries are
historical; compile/package PASS is separate from physical acceptance.

Unresolved: public discovery can exceed actual game occupancy; no hall-full inference from
peer count. PID43385 room-owner dependency correction r6 awaits targeted manual confirmation.
The promoted peer's status16 records all preceded promotion; post-promotion selected inbound
traffic was absent, so no promotion defect is established. Shared result2104 can be overwritten
by later callbacks; r7 observer awaits evidence to establish the exact dialog/result lifetime.
No additional fixes or validation runs performed for this checkpoint.

Distribution difference: browser assets intentionally remain the frozen I8 r2 + missing-only
provisioning build, runtime label i8-seat-compatibility-2, with hashes pinned in overlay.json.
They do NOT contain public-membership-diagnostic-1 through7 corrections/diagnostics. Native
source checkpoint is public-membership-diagnostic-7. Do not regenerate/promote browser assets
until separately authorized and accepted. Bundled template JSON and distributable MHNet dylibs
are deliberate public patch assets; private configurations, game binaries, captures, IPAs and
all multiplayer/local artifacts are excluded from Git.


## Browser r7 asset promotion

Current browser MHNet option now bundles public-membership-diagnostic-7, compiled from current
source with missing-only first-install provisioning. Historical I8-only/frozen notes above
are superseded by this promotion. Native settings, seating, public peer/nickname handling,
room-owner reference compatibility, hall-full patches and passive r7 observer are included.
Supported profiles unchanged: ipad-air-m2, iphone12-14. MHNet-disabled manifest/patch steps
unchanged. Bundle identity, save/config preservation and next-session settings behavior retained.

Existing tools/prepare_mhnet_assets.py reuses pinned historical device bases and guarded r7
patch recipes in memory; no full IPA is generated. Device bytes must match the shared ranges
before applying r7 changes. Original slice, ordinary outputs, historical bases, r7 outputs
and rebuilt runtime have explicit hash guards. Only sparse deltas and redistributable MHNet
assets enter patches/mhnet and the built web app; assembly stays multiplayer/local/distribution/r7.

Runtime SHA256 f06ca29c5306fadd94895668e3e71e20a892902b75174e4d3b29b965893eb6fb, identical
to packaged r7. iPad output986b449195c5ba4f057f02b0364c68e21a5bbdcc203080312a7123527a9cb322;
iPhone output53bf06ace78a5ddb6fd357e4c4d2ff470eae4618eefd8a0a58b05751034d95e5. Config/list
hashes unchanged. Known historical MHNet inputs are explicitly recognized for guarded refresh;
unknown variants fail closed. Manual browser-generated iPad/iPhone acceptance remains PENDING.
No tests, full IPA generation, games, servers, commit or push.


## r8 admission-result lifetime correction

PID43545 generation2 establishes the failure: at2285660191.694 result_write10022B984
stores8072; at2285660224.974 result_write10022BB98 legitimately stores0; at2285660291.639
Dialog caller1002310FC sees result0/error_flag1 and selects GameSys bank0 message4F0.
This supersedes the earlier uncertainty about whether cleanup alone lost the result. The
previous scoped r7 manual PASS did not cover this callback ordering.

r8 preserves the completed high-bit failure in separate process-owned state, never in the
original shared result. Original EnterLobby request site10022A8AC starts a fresh attempt
only after the game's busy checks; generation, attempt and LobbyNet object identify it.
Completion10022B984 captures the first pending result. Cancellation (matchCancel/proc29),
new request or generation clears the reason. matchEnd does not prematurely discard it.
The original roster-read STR at10022BB98 remains executed and unmodified.

Only existing final Dialog callers1002310FC (LobbyTask) and10042B8EC (Arcade) may use a
matching unconsumed8072 with the original error flag set. Exact getter-pointer provenance
must identify their generic or already-full text. Lobby GameSys0/4F0 is replaced with
LbManager0/25E through original getter10021EDC0; Arcade0/50 uses original getter100435230
for0/4D. Only saved Dialog text argumentx2 changes. Result, flags, predicates and original
admission/cleanup behavior remain untouched. Existing earlier presentation patches retained.
After original Dialog stores its selected text at1004400B4, observer1004400B8 verifies the
same Dialog object/text and consumes the reason. No speculative error selector is added.

Reuses guarded r7 observer assembly/register preservation with two additional sites:
10022A8AC displacedAA1303E1 and1004400B8 displaced39003A63. Runtime validation checks every
hook and cave hash before installing the callback. Installation no longer depends on opening
the diagnostic log. admission.reason_selected and admission.reason_presented supplement
existing unsampled admission observations; retention unchanged. No network code or policy
changes. Runtime public-membership-diagnostic-8; manual acceptance PENDING. Browser assets
remain r7. Local package/verification report: multiplayer/local/public-admission/ipad-r8/.
No tests, gameplay or server execution; ARM64 compilation and static/archive checks only.

Delivery verification: ARM64 iOS compile/link with Wall/Wextra/Werror succeeded. Archive CRC,
member comparison, bundle identity, ARM64 executable/dylib and load reference verified. Only
executable and dylib differ from the trusted base. All28 hook originals, displaced opcodes
and branch targets verified; all bytes outside guarded observer ranges match the r6
presentation-patched executable. Browser r7 dylib SHA remains
f06ca29c5306fadd94895668e3e71e20a892902b75174e4d3b29b965893eb6fb.
IPA SHA256921c66f8d2d29eaba728046130a5aaddd7569b695f483d1ae15433ffe09b6dc8,
813292676bytes. Existing configuration/saves preserved; compatible signing and in-place update
required. No tests run. r8 physical/manual acceptance remains PENDING.
