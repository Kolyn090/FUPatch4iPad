
> **r8 distribution update — scoped manual PASS (operator report).** Hall-full presentation
> now works in the observed r8 attempt. Both browser device profiles now include the
> attempt-scoped reason correction and28 guarded observer sites. Browser/iPhone distribution
> acceptance beyond that observed iPad scenario remains PENDING. Provisioning, configurations,
> saves and ordinary patching retained. Earlier r7/frozen distribution notes are historical.
> ARM64 and browser compilation only; no tests, complete IPA, gameplay or servers executed.

# Research roadmap

> Native public-membership r8: attempt-scoped admission failure retained separately through
> roster-read result overwrite, then consumed by verified hall-full Dialog presentation.
> Manual acceptance PENDING; no networking/admission changes. Browser assets stay r7.
> See PUBLIC_MEMBERSHIP_ADMISSION.md. No tests/gameplay/server execution.

> Physical acceptance of `phase2-pro-membership-1` (2026-12-08, operator report): **PASS for the
> observed scenario.** The iPad no longer lost the iPhone hunter after returning from a quest, which
> was the 4E.4 failure. No device logs have been analysed yet. Not physically verified: other
> return orders (PSP-first, iPad-first), genuine disconnect and rejoin, repeated quests, 0x6205
> departure, the documented residuals, and the deferred pre-0x6704 two-participant default. Those
> remain verified offline only (harness) or open.

> **Current checkpoint:** Stage4E.2/4E.3 implementation and saved offline verification are
> preserved. Later four-hunter quest evidence establishes exercised connection/entry only,
> not every role, exit order or return lifecycle. Stage4E.4 physical acceptance **FAILED**;
> transport termination handling remains implemented, not a successful membership correction.
> The original-game harness subsequently reproduces PSP status-vector-driven roster removal
> offline (57 assertions PASS; deterministic repeats). Its networking/second-native models and
> unexecuted LobbyNet/loading remain limitations. Phase 2 (PRO-authoritative roster, advisory
> `deletePlayer:`, one stream liveness contract, decision diagnostics) is implemented and verified
> offline, uncommitted (ARCHITECTURE_REVIEW §15; harness 365 PASS, baseline 45 invariant
> failures); physical acceptance pending. Earlier pending
> or untested statements below are historical checkpoints; see ARCHITECTURE_REVIEW.md and
> `native/mhnet/test/original/HARNESS.md` for the current distinction.

> **MHNet architectural review (read-only, 2026-12-07): [ARCHITECTURE_REVIEW.md](ARCHITECTURE_REVIEW.md).** Incremental bug
> fixing is suspended. Finding: the components are sound, but the game-facing GameKit roster has
> several writers (PRO publications, three `deletePlayer:` callsites, presence expiry) instead of
> following PRO membership. Each lifecycle defect since §22 was a game-side "peer failed" decision
> turned into a permanent roster erasure. Recommendation: targeted refactor (PRO-sourced roster,
> callsite-classified `deletePlayer:`, one stream liveness contract), preceded by an
> original-behaviour multi-node model harness that must reproduce the 4E.4 failure offline. No code
> changed.

> **Stage 4E.4 — FAILED physical acceptance (`4E.4-quest-departure-1`, iPad log
> `mhnet-native-20261207T020913Z-39523.log`; §37 addendum).** The transport fix worked as designed
> (orderly EOF, `remote_closed=1`, `send_failures=0`, `discarded=0`; `broken=1` is part of the
> remote-closed state), yet the iPad's game still made one QuestNet status-6 transition
> (`deletePlayer:` plus `TcpClose`) and the hall returned with three hunters. Send, receive and
> socket-status paths are ruled out (V). Leading explanation (I): a PSP marks the departed iPhone 6
> because its PTP is no longer established (`088A7F6C`), MHNet forwards the PSP's status vector
> unchanged, and the native adopts it (`1000099AC`), even for a departed peer. The §37 reset
> hypothesis is unsupported. Still open: the iPhone and PPSSPP logs of the run, PPSSPP's PTP status
> after a remote close.

> **Stage 4E.4 — asymmetric peer loss during a quest: correction implemented (`4E.4-quest-departure-1`, IPAs in `multiplayer/local/quest_departure_r1/`; §37).**
> When a native left a quest before another native, the remaining native's MHNet saw the PTP close
> as a stream failure (inferred: the peer's reset), so `TcpSend` failed, the game called
> `deletePlayer:`, and the GameKit roster lost the peer while PRO kept it (iPad hall of 3, iPhone
> hall of 4). Not the PRO server (V). Correction: every PTP end is recorded with its cause, and any
> peer-side end (orderly EOF, or reset on receive/send) from a peer still in PRO now takes the 4D.2F
> remote-close path (`TcpSend` 0, bytes drained) until PRO removes the peer. Path errors, timeouts,
> stream faults and PRO departures still fail. New `quest.stream`/`quest.stream.end` diagnostics;
> probe records widened to 12 fields (fixes the cut `lobby.tx.policy` identify counters) with a
> compile-time check. Offline PASS; physical pending. The TCP reset itself remains inferred.

> **Stage 4E.3 — fourth hunter hall entry failure: root cause confirmed, correction implemented (`4E.3-hall-entry-1`, IPAs in `multiplayer/local/hall_entry_r1/`; §36).**
> A native joining as the fourth hunter with a PSP present fails with a communication error. The
> native game's GameKit glue (`0x1002183F8`) sends an unsolicited 0x6005 to every member before its
> 0x6201; the PSP adds the joiner from it, then its original hall-full test (`0x088AFBC0`, ≥ 4 valid
> entries) counts the joiner itself and answers the 0x6201 with 0x8072, and the joiner aborts.
> Three hunters and native-only halls are unaffected. Both native logs confirm the sequence (3 ×
> 0x6005, 0x6201, then the joiner's refused 0x6205 200–233 ms later). Correction: until the local
> 0x6201 of a session generation, a 0x6005 is sent only as the reply to its addressee's 0x6004
> (MHNet cannot tell PSP from native recipients on the wire, so the gate is scoped to the pre-join
> window, not by platform). Offline PASS (core, host, hunter, sanitizers); physical pending.
> **PPSSPP requirement:** port offset 0 on every instance, and restart PPSSPP after changing it.

**Stage4D.3C — native-to-native hall reentry: corrections implemented: peer rejoin (`4D.3C-peer-rejoin-1`) and surviving-peer presence across roster changes (`4D.3C-peer-presence-2`; see §27). Physically observed on `4D.3C-peer-presence-2`: three-hunter hall synchronization works and the PSP leaving no longer disrupts the remaining natives. **Stage4D.3D — solo entry into an empty hall: correction implemented (`4D.3D-solo-hall-1`, IPAs in `multiplayer/local/solo_hall_r1/`; see §28). Physical PASS on `4D.3D-solo-hall-1`: independent entry into an empty gathering hall works.** **Stage4D.3E — hall item, Guild Card and Felyne exchange: investigated (§29), not implemented. Items (X 6/7/8) and Felyne Comrades (X 17/18) share one transaction block, have identical payloads on both platforms and are blocked only by the MHNet codec's type/size allowlist; Guild Cards differ in layout and chunking, exceed the 768-byte body cap and need a field map first.** **Stage4D.3E.1 — item and Felyne exchange implemented (`4D.3E1-exchange-1`, exchange_r1 physical FAIL: offers ride in the giver's 0x6101 minidata, which MHNet rejected). Correction r2: minidata offer fields (Felyne token, partner, item, quantity) translated in both directions (`4D.3E1-exchange-2`, IPAs in `multiplayer/local/exchange_r2/`). Physical: hall item exchange iPad↔PSP and native↔native PASS; in-quest item exchange PASS with the existing implementation (protocol unidentified; earlier "unsupported" conclusion corrected); Felyne exchange offline-tested, physical deferred (combat Felynes not unlocked); Guild Cards not implemented (4D.3E.2); three-hunter quest shows a communication error, failure point unverified. See §29.** **Stage4D.3E.2A — Guild Card structure mapping (investigation, §30): complete field map; the 108 bytes are 4 bytes of awards alignment padding plus 8 bytes per Felyne snapshot entry (13×); no platform-only fields. Automatic exchange only updates already-registered cards; new cards come from manual send and UI registration. Native→PSP is feasible with whole-card conversion from the sender's own card and one-to-one acks; PSP→native and native→native deadlock at chunk 4 without a bridge-generated ack or a native-layout wire form (decision needed). Not implemented.** **Stage4D.3E.2B — Guild Card relay design (§30): sender reaction to an ack depends only on the index; only the index-5 result is recorded. One relay acknowledgment per direction (PSP chunk 4 for PSP→native, native chunk 1 for native→PSP) resolves the chunk-boundary deadlock with real final results; native→native works as two relays over the PSP wire. Exact sizes: chunk bodies 786/790, ack bodies 46/54. No native card data available yet. Design only.** **Stage4D.3E.2C — Guild Card exchange implemented (`4D.3E2-guildcard-1`, IPAs in `multiplayer/local/guildcard_r1/`; §30): whole-card conversion, PSP-layout wire form both ways, one relay acknowledgment per direction, real final results forwarded unchanged. Offline PASS (focused, regression, sanitizer); physical pending.** **Stage4D health sync — remote hunter health flicker corrected (`4D-health-sync-1`, IPAs in `multiplayer/local/health_sync_r1/`; §31): player subtype 14 tail (area, tame, flag, value, current and red vital) translated both ways in `gameplay_filter`; subtype 1 unchanged. Offline PASS; physical pending.** **Stage4D.3E.2C r2 — Guild Card routing corrected (`4D.3E2-guildcard-2`, IPAs in `multiplayer/local/guildcard_r2/`; §32): guildcard_r1 failed because the native game sends directed records through sendUDPALL and the relay required a directed route; the recipient now comes from the record header. Includes the §31 health fix. Offline PASS; physical pending.** **Physical on `4D.3E2-guildcard-2`: Guild Card exchange PASS (exercised directions only), Felyne Comrade exchange PASS (resolves §29 deferral), health synchronization PASS (flicker resolved). Untested directions, full data fidelity, automatic refresh and healing not verified. False Felyne offer from self after PRO server loss (§33) corrected in `4D-disconnect-fix-1` (IPAs in `multiplayer/local/disconnect_fix_r1/`): an unexpected session loss keeps the local alias in roster entry 0, so hall reentry no longer copies a zero local identity; the game's explicit resets still clear it. Hall exit after PRO server loss (§34) corrected in `4D-disconnect-fix-2` (IPAs in `multiplayer/local/disconnect_fix_r2/`): `4D-disconnect-fix-1` physical: false SELF Felyne offer PASS, but the hunter stayed in the hall. An unexpected loss now keeps matchOnline and reports the original positive 10000 on every `update` until the game's own reset, so the original LobbyNet/hall handlers show the communication error and leave; -10000 stays reserved for the background force path, which now also completes after a loss. Physical acceptance on `4D-disconnect-fix-2`: false SELF Felyne offer PASS, unexpected server loss and hall exit PASS (§34 table). Event Quest crossplay with matching Apollo-injected PSP DLC: PASS for shared quest entry. Earlier acceptances, not retested on `4D-disconnect-fix-2`: item exchange PASS on `4D.3E1-exchange-2` (hall iPad → PSP, PSP → iPad, native-to-native, in-quest); Guild Card, Felyne exchange and health sync PASS on `4D.3E2-guildcard-2`. Unverified scope is listed in the §34 table.** **Stage 4E.1 — restrictions and protocol compatibility audit (investigation, §35):** 18 MHNet restrictions classified as original behaviour, necessary safety checks, or artificial limits. All 15 player subtypes were compared bit by bit; only 2, 10 and 14 differ, and all three are already translated. Three- and four-hunter quests are blocked by three artificial limits: 6704 accepts only two entries, the gameplay filter is fixed at two participants, and the 768-byte lobby cap rejects 4-entry 6605/6704. PTP, PDP, registry and native slots already support four. Family 7 subtypes 3–8 (shared ownership table, purpose inferred) are still dropped. Prioritized corrections are in §35; nothing implemented. **Stage 4E.2 — three- and four-hunter quests implemented (`4E.2-four-hunters-1`, IPAs in `multiplayer/local/four_hunters_r1/`; §35):** 0x6704 accepts 2–4 entries; four-entry 6605/6704 are admitted at their exact sizes (PSP 773/774, native 909/910); the gameplay filter uses the participant count from the translated 0x6704 (two-hunter default before one is seen); the supply box requester must be in the roster. Offline PASS (codec, filter, four-hunter session topology, regression and sanitizers). Physical pending. Family 7 subtypes 3–8, LAN-only, hall selection and unmapped lobby records unchanged.
A native that stays in the hall closes its own PRO session when the other native returns: the peer
removed on DISCONNECT stays in `PeerRegistry::retiring_` (no production `release_retiring`), so the
same-MAC CONNECT returned `retiring_identity`, which `Session` treated as fatal. Fixed: release the
retiring identity (by MAC or IP) on reconnect and evict the oldest when the retiring list is full.
See ORIGINAL_MULTIPLAYER_LOGIC §27. Runtime `4D.3B-auto-network-1` passed automatic configuration,
three-way hall occupancy, natives staying after the PSP leaves, and native-to-native quests (§26).

**Current focus: Stage4D.3B — monster sync implemented and observed working.** Family-8
subtypes 1–5 (enemy state and authority handover) are forwarded unchanged at exact sizes, with
slot < 20 and handover index < participants. Runtime `4D.3B-monster-sync-1`,
`multiplayer/local/stage4d3b/MHFU_mhnet_stage4d3b_monster_sync_uuid_ipad.ipa` (SHA-256
`09db1311d9fd8b656d1e4f0805bf03c3348969de46bb6c869e10201843214e65`). Stage4D.3A supply box:
physically reported fixed. Stage4D.2F visibility fixes: physical PASS. **Next after acceptance:
iPhone 12 compatibility** (reuse shared MHNet; investigate existing iPhone patch profiles first).
[Details](ORIGINAL_MULTIPLAYER_LOGIC.md#24-stage4d3b--large-monster-authority-and-synchronization-investigation).

Physical acceptance (operator): hunter gameplay and area synchronization PASS; PSP-first return
to hall PASS; supply-box synchronization observed working; large monster synchronization
observed working. Full combat, damage, monster death, carving, rewards and monster ownership
transfer: pending verification.

**iPhone 12/13/14 MHNet port (experimental, physical test pending):**
`multiplayer/local/iphone12_13_14/MHFU_mhnet_iphone12_13_14.ipa` (SHA-256
`311e3b49bf91254ea75f6533bd47cf2ae45f9557c6277a5ebcaa0b664d09d20b`), runtime `4D.3B-monster-sync-1`,
same bundle ID and executable UUID as the iPad build. Executable = existing `iphone12-14` profile
(36 base steps) + reused `ipad.online_guild.lobi_view_attachment` (OS-level UIKit background-thread
fix on the Online Guild entry path) + the same 15 MHNet hooks and LC_LOAD_DYLIB. iPad hamburger,
gesture, loading-glyph and safe-area.34 override are not applied. `UIDeviceFamily` = [1]. Built by
`multiplayer/local/iphone12_13_14/prepare_ipa.py` from the 4D.3B iPad IPA (only executable and
Info.plist differ). The iPad build and profile are unchanged.

**Current: Stage4D.2C QuestNet transport — implemented, offline PASS.** TCP/PTP, PDP 20001,
native Tcp* slots and the verified gameplay record filter, opt-in via `"questnet": true`. Next:
first shared quest-area experiment (IPA + physical run need authorization). [Details](ORIGINAL_MULTIPLAYER_LOGIC.md#20-stage4d2c--questnet-transport-implementation-offline-pass).

**Current: Stage4D.2D gameplay record compatibility — research complete.** Player records are
compatible except movement subtype 10 (field move); native must never receive family 0/9/>10.
Next: Stage4D.2C transport with a record-level filter. [Findings and plan](ORIGINAL_MULTIPLAYER_LOGIC.md#19-stage4d2d--gameplay-record-compatibility).

**Current: Stage4D.2C QuestNet transport — BLOCKED before implementation.** Transport logic is
reusable (`PtpTransport`, `reliable_port`, framer), but gameplay content is not cleared: 20001 is
category 3 only and the PTP stream carries unidentified category 2 records. Next: Stage4D.2D
category 2/3 compatibility, then the 4D.2C build. [Assessment](ORIGINAL_MULTIPLAYER_LOGIC.md#18-stage4d2c--questnet-transport-assessment-blocked-before-implementation).

**Current: Stage4D.2B lobby readiness/departure — implemented, offline PASS.** Two-hunter
670x subset (6701, 6702/6703, 6704, 6706, 6707, 6708) and status-4 presence credit; 6705 and
gameplay transport stay disabled. Physical departure acceptance is next, then the section 16
QuestNet transport work. [Details](ORIGINAL_MULTIPLAYER_LOGIC.md#17-stage4d2b-implementation--lobby-readiness-and-departure-offline-pass).

**Current focus: Stage4D.2 quest readiness and departure.**
PSP departure attempt displayed “A communications error has occurred” (operator observation;
packet cause/timing unverified). Departure/loading/gameplay remain unaccepted.
[Stage4D.1.4 limited acceptance](STAGE4D1_4_PHYSICAL_ACCEPTANCE.md).
Stage4D.1.4 has limited physical acceptance: facing agrees for sufficiently large movements;
small movement with large heading changes remains a low-priority visual limitation, deferred.
Retain subtype9. Matched PID37908/native and PSP logs show no identified networking regression:
1986 socket successes match1986 PSP receives, zero presence expirations, graceful teardown.
Subtype9-specific activity is not distinguishable in text logs; optional evidence writers failed. No further threshold/interpolation/turning work.

**Stage4D.1.4 target-pose correction: implemented, offline PASS.**
Existing codec and outbound policy now admit broadcast6402/subtype9, preserving its target
heading and real flag.19 regression suites and4 ASan/UBSan suites PASS. No original turning
or predicate changes or additional Lobi support. Existing IPA preserved; no new experiment. See
[implementation and limits](ORIGINAL_MULTIPLAYER_LOGIC.md#14-stage4d14-implementation--offline-pass-physical-review-completed).


**Current: Stage4D.1.3 sustained quest membership physically PASS for iPad host / PSP member.**
Operator confirms approximately five minutes without dissolution. PID37835 and matching PPSSPP
log reconcile1517 translations,1 policy suppression,1516 successful sends,1515 PSP receives,
1525 native deliveries and graceful teardown; one outbound receive discrepancy is unattributed.
Frequent6402 rejections persist without dissolution. Both optional diagnostic writers failed;
their exact cause remains unresolved. [Acceptance and limits](STAGE4D1_3_PHYSICAL_ACCEPTANCE.md).
Reverse-role physical acceptance, cancellation/rejoin and quest departure are not established
by this run. Earlier PENDING notes below describe historical checkpoints.
The existing codec's header-only6001/6002 records now pass the outbound policy. Both directions
and host/member transport roles pass focused tests;19 regression suites,3 ASan/UBSan suites and
ARM64 compilation PASS. [Scope and evidence](STAGE4D1_3_QUEST_MEMBERSHIP_HEARTBEAT.md).
Stage4D.1.3 IPA is prepared/preserved; its sustained-membership correction now has scoped physical
acceptance, superseding the prior Stage4D.1.2 sustained-membership failure.
**MPA.5 live debugger development/acquisition is SUSPENDED** after an unresumed delay-slot stop;
one explicit resume restored running CPU/ticks.
Retain all tooling/evidence. [Defects, recovery and scope](MPA5_KNOWN_LIMITATIONS.md).
The suspension supersedes earlier live-recorder readiness instructions below.

**Historical Stage4D.1.3A preparation — SUSPENDED:** operator-run [single-command recorder](../tools/mpa5/CONTINUOUS.md)
replaces timed coordination. Incremental JSONL, storage bounds, preserved result events, JIT-aware
site validation and Ctrl+C cleanup are offline-tested. No live recording run for this change;
quest dissolution cause and sustained-membership acceptance remain OPEN.

**MPA.5R.3 executable reference corpus complete:** [local generator](../tools/mpa5r/README.md)
reuses the pinned offline PSP probe and preserves its27 calibration cases. Fourteen controlled
variations and four capture-derived B inputs execute deterministically (36 executions); the latter
match402 existing observations. Thirteen synthetic envelopes replay separately:11 translations,
two retained malformed-record rejections. Six focused tests PASS. Larger cached sender closures
remain unexecuted pending verified builder/game/transaction initialization. No production change;
Stage4D.1.2 physical acceptance remains PENDING.

**MPA.5 offline acquisition tooling complete:** [bounded runtime evidence](MPA5_RUNTIME_ACQUISITION.md)
adds five operator-prepared recipes, verified US profile gates and nine mocked tests PASS.
Historical next-step proposal, now suspended: stationary hall acquisition and US navigation.
No live acquisition is an active milestone. No live experiment, new codec or
production change; Stage4D.1.2 physical acceptance remains PENDING.

**MPA.4 research tooling complete:** [normalized serialization comparison](MPA4_SERIALIZATION_COMPARISON.md)
adds166 function summaries and108 comparisons from cached analysis. Four calibration probes and
ten focused tests PASS;93 comparisons remain partial/unresolved. Next tooling step: bounded
pcode helper-contract exports and explicit CFG/loop joins. No new codec support or production
change; Stage4D.1.2 physical acceptance remains PENDING.

**MPA.3 offline tooling complete:** [automated overlay and serializer discovery](MPA3_STATIC_DISCOVERY.md)
reuses298 executable overlays, ModKit and cached/native Ghidra analysis. All38 dispatch rows
are revalidated on both platforms;32 packet IDs and23 X subtype candidates are indexed,
with no new codec support. Focused tooling checks PASS. Stage4D.1.2 physical acceptance
remains PENDING. Next tooling milestone: cached serializer/decoder structural signatures.

**Stage4D.1.2 corrected, offline PASS:** Stage4D.1.1 details confirmation physically PASSed;
PSP accepted the quest but hunter status stayed stale and the hunter expired. PID37071 evidence
is recovered and verified. Corrected minidata room-byte/owner conversion and admitted status3
presence credit; safeguards and observer retained. Separate unsigned runtime
`4D.1.2-hunter-quest-state-1` IPA prepared; physical panels/member-list acceptance pending.
[Canonical evidence, correction and delivery](<STAGE4D1_2_HUNTER_QUEST_STATE.md>).


**Stage 4D.1.1 correction:** hall/post/PSP discovery passed physically; details confirmation failed.
Original `6605/02` repeat5 was wrongly required to be0. Corrected and focused offline checks PASS;
separate unsigned IPA prepared, physical retest pending. Destination and lifetime safeguards,
observer and configuration preserved. [Canonical correction record](STAGE4D1_1_QUEST_DETAILS_CONFIRMATION.md).


**Stage 4D.1 implemented — offline verified, physical acceptance pending.**
Bounded room advertisement, joining/member lists and cancellation are supported in the existing
codec and outbound eligibility policy. The post carrier is `0x6606`, not an assumed X type;
shared blocks are copied and identity/minidata differences reuse structural converters. Existing
768-byte body limits retain a maximum of three roster entries. Hall functionality and observer
production sources are preserved; notification remains OPEN/low priority and gifting deferred.
No gameplay 20001/PTP activation, IPA, physical experiment, commit or push. See the
[canonical Stage 4D.1 record](STAGE4D1_QUEST_ADVERTISEMENT_JOINING.md) for evidence, checks and the next two-hunter acceptance step.
Earlier checkpoint banners below are historical and superseded by this checkpoint.


**Stage 4C.3D implementation checkpoint:** [bidirectional lobby UDP](STAGE4C3D_BIDIRECTIONAL_LOBBY_UDP.md)
adds atomic outbound identity stamps, frozen recipient routing, consume-once final-send permits,
independent bridge/socket enforcement, one-shot send accounting and native bidirectional mode.
Implementation and affected offline verification await consolidated independent review; no live
networking, device work or IPA was authorized. Restricted transport acceptance and subsequent
mandatory game-level lobby interoperability are separate milestones. The accepted receive-only
path and fidelity diagnostic remain preserved.


**Final physical acceptance (December 3, 2026): PASS.** The original December 2 run and
supplemental receive-fidelity observation satisfy all mandatory Stage 4C.3C requirements.
The original fidelity blocker is closed; another physical experiment is unnecessary.
See the [canonical physical acceptance record](STAGE4C3C_PHYSICAL_ACCEPTANCE.md) for evidence hashes, exact checker
result, accounting, settlement and non-blocking limitations. Receive-only offline functionality
and diagnostic source remain independently accepted. The Stage 4C.3D implementation checkpoint
above supersedes the earlier planning-only status; physical bidirectional activation remains pending.
Earlier pending-review, WIP and physical-blocker statements below preserve historical checkpoints
and are superseded by this final disposition. No outbound activation is implied.


## Stage 4C.3C.1B implementation checkpoint

[Receive accounting and diagnostics](STAGE4C3C1B_RECEIVE_ACCOUNTING.md) are implemented on accepted
1A commit `9e6169c3dc8479025646112c817c03519dc4b730`, pending independent **1C review**. Native
ledger snapshots, closed-poll cardinality and L1 freshness are corrected; diagnostic posts fit
the eight-field ceiling without implying cross-domain coherence. Full offline verification and
authorized TCP loopback results are recorded there. UDP fixtures remain unverified because
`127.0.0.2` cannot bind (errno 49); the hall fixture fails that prerequisite. No IPA or physical
receive-only experiment occurred. Full Stage 4C.3C acceptance remains pending. Earlier
deferred-work/current-checkpoint language below is historical and superseded by this notice.

## Stage 4C.3C.1A accepted checkpoint

[Final independent acceptance](STAGE4C3C1A_UDP_LIFETIME_SYNC.md#final-independent-acceptance): synchronization accepted, M1 fully resolved and no
remaining 1A blockers. The upstream UDP epoch gap, nested-open behavior, lock hierarchy and
exact flush accounting are resolved. Failure linearizes at synchronized Adapter readiness
revocation/inbound flush before failed-endpoint invalidation or cleanup. Independent checks:
owner failure ordering/fresh-session recovery **198**; bridge handoff/consumption/saved faults
**249**; native-host concurrent failure regressions **119** (reported by the independent review).
Transactional snapshots, closed-receive cardinality and L1 diagnostic freshness remain deferred
to 1B. Real-loopback EPERM remains an outstanding offline verification limitation. Full Stage
4C.3C acceptance and physical receive-only validation remain pending. Prior pending-review
notices are historical and superseded by this checkpoint.

**Current checkpoint:** [Stage 4B.4.3 offline lobby schema research](STAGE4B_LOBBY_SCHEMAS.md) is complete for the three observed keys (0x6101, 0x6402, 0x6003); no schema was activated. [Stage 4B.4.2 actual receive-only capture](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) is externally VERIFIED: 16 complete current-member PSP lobby datagrams, 1880 bytes, zero rejections, confirmed TCP/UDP closure. Stage 4B.4.1 receive diagnostics passed the user's manual macOS run (15/15 CTest entries, real TCP and UDP loopback included). [Stage 4B.3](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) control-plane discovery and departure remain VERIFIED. No outbound PDP, real PTP, translation delivery, native integration or gameplay is established. Earlier gates/results below describe their historical checkpoints.

**Historical Stage 4B.3.1 checkpoint: diagnostic implementation and offline verification complete.** Stage 4B.2 actual control-plane validation remains complete; Stage 4B.3.2 shared-peer execution is CONDITIONALLY READY only with separate authorization, independently reconfirmed peer/group and verified isolation. No live shared-peer experiment has run. See the [peer experiment guide](STAGE4B_PEER_EXPERIMENT.md); earlier checkpoint statements and counts below are historical.

All steps below are **INFERRED** proposed work. This documentation task implements none of them.

This original roadmap and the Stage 2 experiment design are retained as history. Stage 2 completed the selected direct-P2P source closure; Stage 3A subsequently completed focused static native discovery. Updated status and remaining gates follow in [Stage 3A outcome and next gate](#stage-3a-outcome-and-next-gate).

1. Complete the pinned source closure with approval. Start with AdhocTransport.h, the external adhocctl/postoffice headers and their implementation/build dependencies. Establish relay wire format, actual peer socket framing, port mapping and revision provenance. [Dependency list](../analysis/ios/INVESTIGATION_TARGETS.md#missing-source-dependencies).
2. Record a reproducible two-PPSSPP MHFU baseline on a controlled network. Save build/configuration, game product/revision/language, server implementation and selected transport. Correlate API events and byte captures from login through room/quest/departure.
3. Observe the native game independently. Establish Game Center authentication and capture actual error details and game-facing buffer/callback boundaries. Preserve source timing and object lifetimes. [Native targets](../analysis/ios/INVESTIGATION_TARGETS.md#native-and-psp-tracing-targets).
4. Compare the actual game-message schemas and session rules. Document which messages map byte for byte and which require translation. A mismatch in simulation/quest authority could require a substantially different approach.
5. Only after these contracts are known, prototype a separate research client for login/scan/join, then peer Matching, then a minimal gameplay exchange. Verify each stage separately before integrating with native code.
6. Test native/PPSSPP interoperability through full session lifecycle, including rejoin, timeout, NAT/shared-IP cases, packet loss, host departure, language/revision variants and UI-thread safety. Record observed outcomes before promoting findings to VERIFIED.

The gating uncertainties are [packet outer framing](../analysis/protocol/TRANSPORT.md), [native ABI](../analysis/ios/INTEGRATION_BOUNDARY.md) and [game payload compatibility](PROTOCOL_COMPARISON.md). No server availability claim or interoperability success is established by the present source study.

## Stage 2 minimum viable local experiment design

**INFERRED.** This is a test design only. Use a private local PRO server and two devices on the same Wi-Fi with client isolation disabled and distinct IPv4 addresses. Record the server build, PPSSPP pin, OS, configuration, emulator speed/pause state and capture location. Explicitly set P2P mode, control UDP/ENet off, UPnP off and portOffset=0 on both peers. Use no public service. The [direct transport specification](../analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification) supplies the source evidence for routing and byte formats.

A controlled PSP test program must expose its received bytes and be able to send a chosen nonce response. It should set the canonical MHFU code ULUS10391 and use a private group MHTEST01 (eight ASCII bytes). Example virtual MACs 02:4D:48:00:00:01 and 02:4D:48:00:00:02 differ in their last five bytes; nicknames are nonempty and bounded. Those test values are proposals, not observed MHFU constants. Run actual MHFU separately for passive API and gameplay traces. Do not interpret arbitrary diagnostic payload injection into the game as a supported protocol exchange.

### Control phase

| Step | Expected trace | Success and failure interpretation |
|---|---|---|
| Start controlled peer | PPSSPP connects to local TCP 27312 and creates MHTEST01 under ULUS10391 | Verify server's group record and PPSSPP control state, not just its room UI |
| Test client login | 144-byte LOGIN: 01,MAC[6],zero-padded nickname[128],ASCII ULUS10391[9] | LOGIN_SENT only; EOF/error means failed registration. No server ACK is expected |
| Scan | Client sends 04; server returns zero or more 15-byte opcode-04 records, then 05 | Complete record parsing plus COMPLETE establishes responsive control path. Missing test group is a separate discovery/configuration failure |
| Join | Client sends 02 followed by ASCII MHTEST01; peers receive 139-byte CONNECT; joiner receives 7-byte BSSID last | Match both identities, IPs and the group BSSID. Timeout is failure, silence after login is insufficient |
| Maintain | Send 00 about every two seconds, update registry on CONNECT/DISCONNECT | Test at least 30 seconds as a chosen experiment duration. Pause/emulation timing must be logged separately from wall heartbeat |
| Leave/rejoin | Client sends 03; other peer receives opcode 03 plus IPv4. Join again through a fresh operation generation | No self leave ACK. Confirm other peer removal; late join records must not restore cancelled local state |

**CONFIRMED.** Control layouts and ordering derive from the imported server; login acknowledgement absence is now also confirmed in the external client. The no-input server timeout is 15 seconds, with a 30-second absolute pre-login deadline. [Server source](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L1239-L1253), [control packet definitions](../references/ppsspp/ext/aemu_postoffice/adhocctl/packets_v1.h#L24-L111), [session constructor](../references/ppsspp/ext/aemu_postoffice/adhocctl/client/adhocctl.c#L132-L175).

### Peer phase

**INFERRED.** After both peers are visible in the PSP peer list, open PDP logical port 30000 on the controlled program and isolated client. Send an agreed binary test record containing a test tag, sequence, nonce and length; use explicit byte order documented by the test program. Expect exactly those bytes as the UDP payload and an independent response containing the nonce. These are test-program bytes, not MHFU gameplay messages. A returned PdpSend success or Matching DATA_ACK is insufficient. Bidirectional peer logs and packet capture must match. Wait on peer-list visibility and socket readiness rather than a guessed fixed sleep.

Optionally exercise PTP on agreed port 30001 using a listener and connector. Expect a normal TCP connection followed by unframed stream bytes; the test record must handle split/coalesced reads and partial writes. Separately test Matching on port 30002 with chosen HELLO/JOIN/ACCEPT option bytes, PING and BULK. Respect control membership and Matching role state. These stages test different services; none implies actual MHFU gameplay compatibility.

```mermaid
sequenceDiagram
    participant T as Proposed isolated client
    participant S as Local PRO server
    participant P as PPSSPP controlled PSP program
    P->>S: LOGIN and CONNECT MHTEST01
    T->>S: LOGIN ULUS10391
    Note over T,S: No LOGIN acknowledgement
    T->>S: SCAN
    S-->>T: Group records and SCAN_COMPLETE
    T->>S: CONNECT MHTEST01
    S-->>P: New test peer
    S-->>T: Existing peer then BSSID
    P->>P: Wait for peer visible and data socket ready
    T->>P: Raw UDP diagnostic nonce
    P-->>T: Independent nonce echo
    Note over T,P: Optional PTP and Matching phases run separately
    T->>S: DISCONNECT
    S-->>P: Peer IPv4 departed
```

### Diagnostics and acceptance levels

**INFERRED.** Log wall monotonic timestamp, emulated timestamp where available, operation/context generation, thread, logical and actual endpoints, virtual MAC, socket handle, packet opcode/size/hex, parser bytes queued, partial write/read counts, errno/PSP status and reason for every transition/drop. Save the exact configurations and capture hashes. Choose and record per-stage diagnostic deadlines; they are experiment policy, not extra wire fields.

Control compatibility passes only with completed scan/join and correct peer notification/departure. Peer transport compatibility passes only with bidirectional independently observed data and correct source addressing, plus loss/duplicate/size handling appropriate to the selected service. Gameplay compatibility requires a later native/PSP MHFU session with correct game semantics. It cannot pass through this generic test program.

Failures must remain localized: transport refusal/permission/bind or unknown-source drops; login rejection; product/group mismatch; malformed/partial framing; timing/cancel race; data callback/ownership mismatch; or application protocol disagreement. An empty scan can be valid, UDP loss is not proof of format mismatch, and a TCP connection is not proof of gameplay compatibility. Test fragmentation, EOF mid-record, duplicate operation, short receive buffer, missing peer, cancellation and retry with fresh generation. No results in this section are VERIFIED.

## Stage 3A outcome and next gate

**CONFIRMED static progress.** The hash-matched common baseline exposes game-facing port/buffer/error facades, a GameCenterSupport layer over GKMatch, a four-byte native envelope and separate Lobi UI/social integration. See the [native function catalog](../analysis/ios/FUNCTIONS.md), [data paths](../analysis/ios/NETWORKING.md) and [GameKit lifecycle](../analysis/ios/GAMEKIT.md). All six supplied historical crash sites were independently checked. The binary stayed unchanged and local; no dependency, adapter or live experiment was added.

**INFERRED next gate: Stage 3B.** Resolve the actual caller ABI and opaque game-message schemas first, then numeric room/group/player mapping and virtual connection states. Complete only the matchmaking state-machine cases and callback ownership needed for those boundaries. Exact priorities and VAs are in [INVESTIGATION_TARGETS.md](../analysis/ios/INVESTIGATION_TARGETS.md#stage-3b-priorities-after-static-discovery).

Before implementation, compare native payload/state evidence with actual PSP MHFU behavior and specify differences in framing, identity, partial reads, queue/drop behavior and completion statuses. Later runtime work would need separate authorization and reproducible authentication/error/thread diagnostics. The existing Stage 2 local control/transport experiment remains a design; no control, peer-data or gameplay compatibility gate has passed. Native/PSP gameplay equivalence and the cause of the production communication error remain UNKNOWN.

## Stage 3B outcome and remaining gates

Focused native static recovery is documented in the [ABI](../analysis/ios/NATIVE_ABI.md), [serialization](../analysis/ios/SERIALIZATION.md), [identity/rooms](../analysis/ios/IDENTITY_AND_ROOMS.md), [connections](../analysis/ios/VIRTUAL_CONNECTIONS.md) and [state-machine](../analysis/ios/STATE_MACHINE.md) reports. The [integration matrix](../analysis/ios/CLIENT_INTERFACE.md#stage-3b-native-integration-contract) defines a conditional native coverage set without implementing it.

Next evidence should compare actual PSP MHFU ports, framing, lobby identifiers/options, peer roles and payload bodies against these native structures. Complete only the additional native handlers/quest schema needed for that comparison. Separately authorized runtime work must confirm caller contracts, identity lengths, error/status progression and callback ownership before selecting hooks or promoting a signature to VERIFIED. The existing transport experiment design remains unexecuted, and neither service availability nor gameplay compatibility is established.

## Stage 3C outcome and remaining gates

Completed static PSP identity/import recovery and bounded native/PSP function, serialization, identity and lifecycle comparison. [Current matrix](COMPATIBILITY_MATRIX.md). The 20-byte PSP versus 30-byte native lobby format establishes a required application codec; shared gameplay framing does not prove complete gameplay compatibility. These are static conclusions, not an implemented adapter or passed runtime gate.

Next work, subject to separate scope authorization:

1. Resolve the native-room relationship to PSP MHP2Q0/MHP2A0 prefix selection and higher-level descriptor selection, using only necessary resident/overlay evidence. Derive native numeric-room/bit30 mapping rather than choose a guessed string/hash/modulo conversion.
2. Compare identity-bearing descriptor/minidata fields in 0x6402/0x6404, their consumers, participant ordering and host authority. Complete only the necessary bounded gameplay message/quest comparisons; decide whether a limited translator suffices or broader reconstruction is needed.
3. Specify native slot/backend handle ownership, exact callback/error/readiness/cancellation transitions, partial send/receive buffering, PTP pressure/status and sequence accounting when record lengths change. Use the observed PDP/PTP/ctl subset; Matching/GameMode/Discover remain conditional, not mandatory by default.
4. With separate runtime authorization, execute the retained local control/transport experiment and independently trace actual MHFU PSP/native API boundaries, payloads, errors and callback threads. Matching service tests are optional diagnostics, not a prerequisite inferred from this title. Record reproducible versions/configurations and independent bidirectional observations.
5. Only after schema/namespace contracts are sufficient, consider an isolated prototype; then validate lobby join/departure, player-index consistency, gameplay/quest synchronization, reconnect/cancel/error and host departure. Transport success and game simulation success remain separate gates.

No new binary hook, MHNet code, dependency import, network experiment or production patch is authorized by this document. Broader device/release compatibility and current service health remain unknown.

## Stage 3D outcome and Stage 4A gate

The [implementation contract](IMPLEMENTATION_PLAN.md) now defines a standalone initial profile: canonical identity/member registry, explicit Q/A room selection,17 allowlisted lobby schemas, common gameplay framing/four anonymous control fixtures, pinned direct-P2P control/PDP/PTP semantics, session generations and bounded diagnostics. The remaining21 lobby rows are rejected, including essential unresolved descriptor/roster flows. This is enough to start offline implementation when requested; it is not evidence of complete hall compatibility.

Prioritize [deterministic Stage 4A tests](TEST_SPECIFICATION.md#deterministic-offline-acceptance) before any live service or native process. Then follow the eight progressive milestones: offline codecs, offline transport/lifecycle, PRO registration, PPSSPP discovery, controlled application exchange, native integration, shared hall, bounded quest/gameplay. Each live/native stage has its own evidence prerequisites and requires separate scope authorization.

The new targeted findings narrow subsequent work: descriptor/minidata field conversion and required roster authority, supplied game-index consistency, native task/descriptor/ABI/callback validation, and actual operation-to-message correlation. Use bounded captures/consumers for those gaps rather than another broad audit. Exact Q/A names/display numbering and HR labels can be resolved through the minimal [room experiment](../analysis/protocol/ROOM_MAPPING.md#minimum-remaining-runtime-experiment). A future PSP-style GUI may choose backend groups directly; no reversible HR/code-to-room conversion is mandatory.

Overall readiness is **CONDITIONALLY READY for standalone Stage 4A**, with complete native hall/quest integration still gated. Stage 3D changed documentation only, preserved input hashes/prior research, and did not implement, launch, network-test, change branches, commit or push.

## Stage 4A.1 foundation completed

[MHNet foundation](../mhnet/README.md) supplies isolated C++17/CMake/CTest, pure canonical identity conversion, bounded single-owner membership/generation registry and exact Q/A group/product formatting. The macOS build passed without compiler warnings and all 3 offline suites passed with synthetic data. Build outputs remain ignored; source was independently authored from the documented contracts.

This is partial progress within milestone 1, not completed lobby translation or interoperability. The next separately requested checkpoint may address the allowlisted lobby codec. No codec, PRO client, PDP/PTP, fake/live transport, worker, native hook, GUI or game launch was added. Schema/authority/lifecycle/runtime gates remain unchanged. No automatic continuation into the codec checkpoint is authorized here.

## Stage 4A.2 allowlisted codec completed

The [C++17 codec](../mhnet/README.md#stage-4a2-codec-interface-and-implemented-policy) implements 17 approved grammars, transactional datagrams and bounded synthetic record fragments. Membership, active routing, explicit retiring-reference permits, exact lengths, sequence preservation and limits are tested offline. All 4 suites pass normal and ASan+UBSan builds, with zero compiler warnings or sanitizer findings. No game/network execution was needed.

Unsupported 21 rows, especially descriptor/minidata and stateful roster messages, remain rejected. These tests establish specified standalone behavior, not a complete hall protocol. The next separately scoped work may address PRO control parsing/session behavior; no control client, sockets, PDP/PTP, generic gameplay path, worker, native hook or GUI exists here. Schema/authority/native runtime gates remain. Stop at this checkpoint.

## Stage 4A.3 offline PRO control completed

The [standalone control checkpoint](../mhnet/README.md#stage-4a3-pro-wire-interface) adds exact direct-LAN control records, bounded incremental parsing and deterministic fake write/clock lifecycle tests. It distinguishes transport establishment, queued/full LOGIN, server responsiveness and backend membership without inventing ACKs or pong. Peer notifications before BSSID are supported through typed events; the existing registry remains the sole membership authority.

**VERIFIED:** all 6 suites pass normally and under ASan+UBSan, **25,062 checks**, zero compiler warnings/sanitizer findings; the four prior suites are unchanged. Limits, scan publication, partial writes, exactly-once outcomes, cancellation/deadlines and conservative close/reset for stale responses are documented as **PROPOSED** client policies, separate from confirmed wire behavior. The old stream must actually be discarded; local generation tags alone cannot disambiguate delayed records.

This completes the requested offline control slice of milestone 2, not live milestone 3 registration or PPSSPP discovery. No networking, proprietary binary loading, socket/PDP/PTP implementation, game launch, native hook, production/GUI/dependency change, branch change, commit or push occurred. Stage 4A.4 transport simulation and Stage 4A.5 coordination are deferred; retain all title-schema/authority/native integration gates. Stop here.

## Stage 4A.4 simulated transports completed

The [standalone PDP/PTP checkpoint](../mhnet/README.md#stage-4a4-simulated-transport-interface) implements bounded datagrams, atomic per-peer broadcast, owned stream queues, explicit reliable-port indices, asynchronous fake connect/accept results, independent listener/accepted handles and deterministic cleanup. A separate diagnostic gameplay framer and test-only native slot model preserve the core/compatibility boundary. Confirmed source/static behavior and proposed queue/deadline/EOF policies are documented separately.

**VERIFIED:** 8/8 suites and 28,982 checks pass normally and under ASan+UBSan with zero compiler warnings/sanitizer findings; all six existing suites remain unchanged. Tests cover resource closure once, admission/allocation failures, fan-out snapshots, partial I/O, stale handles/generations, EOF, peer removal, reset, framing and slot reuse. Build outputs remain ignored. No live networking, game/emulator/server process, proprietary execution/modification, production/GUI/dependency change, branch change, commit or push occurred.

Milestone 2 has transport-simulation coverage; full cross-module session coordination is **not implemented**. Stage 4A.5 may address that only when separately requested. Live milestones 3..8, native ABI/authentication, game participant authority and required unsupported lobby schemas remain gated. Do not promote simulated send/connect success to PPSSPP interoperability. Stop after Stage 4A.4.

## Stage 4A.5 offline session completed

The [coordinator](../mhnet/README.md#stage-4a5-offline-session-coordinator) composes all existing components into one offline lifecycle with validated configuration, provisional-versus-confirmed membership, layered readiness, transport cleanup, explicit 17-schema lobby operations, copied snapshots and bounded diagnostics. Lossless result staging/backpressure is separate from lossy diagnostic history. Explicit control closure attestation is required; generations/tokens never substitute for discarding an old untagged stream. Synthetic framer/transport operations do not authorize title gameplay forwarding.

**VERIFIED:** baseline eight suites/28,982 checks matched; final normal and ASan+UBSan runs pass **9/9 suites and31,921 checks**, including2,939 new session checks, with zero compiler warnings/sanitizer findings. Allocation retry, stale-event, membership conflict/removal, result retention and exact-once resource ownership tests pass. Existing suites/behavior are unchanged except read-only component validation accessors. No live networking, proprietary binary loading/execution, production/GUI/dependency change, branch change, commit or push occurred.

All implemented components can now participate in one offline session. The larger combined harness is **Stage 4A.6**, still deferred. Live milestones3..8, native ABI/authentication/readiness, required unsupported schemas and participant authority remain gated. Stop after Stage 4A.5.

## Stage 4A.6 integration completed and Stage 4B gate

The [bounded virtual-network harness](../mhnet/README.md#stage-4a6-integration-harness) now verifies the documented initial offline scope with independent PRO/PSP wire fixtures, up to four participants, actual Session codec/PDP/PTP paths and explicit lifetime/resource accounting. Seven scenario groups plus targeted boundaries/replays total63 executions across three fixed schedules. All17 schemas work both ways; all21 unsupported rows remain rejected. Diagnostic framing is not gameplay compatibility.

**VERIFIED:** normal and ASan+UBSan pass all10 suites /430,193 checks (prior nine31,921 unchanged; integration398,272), with zero compiler warnings or final sanitizer findings. A sanitizer-discovered queue-reference defect was fixed in the new harness; production core and prior suites remain unchanged. No actual networking, server/game process, proprietary binary load, production/GUI/dependency change, branch change, commit or push occurred.

**Offline Stage 4A is complete for its initial profile.** [STAGE4B_READINESS](STAGE4B_READINESS.md) defines the next gate: CONDITIONALLY READY for separately authorized real-I/O work, beginning with one controlled standalone TCP connection, then registration/scan/join, UDP/TCP diagnostic exchange and only then supported synthetic application records. No server availability is assumed. Native integration, full title lobby/shared hall and quest/gameplay remain BLOCKED by unresolved schemas, authority and native runtime contracts. Stop after Stage 4A.6.


## Stage 4B.1 complete; Stage 4B.2 authorization gate

The bounded nonblocking127.0.0.1 TCP control owner, fail-closed data plane, retained input/write receipts and independent fixture are implemented and **Stage 4B.1 is COMPLETE**. The user reports successful external normal-build macOS validation: scripted19,765 checks /44 descriptors opened/closed /zero live or duplicate closes; real loopback947 checks /15 fixture descriptors opened/closed; both suites pass and all20 repeated loopback executions pass. Initial loopback duration was0.05s. No non-loopback networking occurred.

The prior sandbox ASan+UBSan run passed11 suites /449,958 checks without warnings/findings and skipped real loopback at EPERM bind; sanitized real-loopback execution remains unverified. The original macOS failure was consistent with the independently reproduced timing defect, with no captured historical byte discrepancy.

**Stage 4B.2 is CONDITIONALLY READY**, subject to explicit authorization and identification of an owned local PRO server and its build/configuration/numeric endpoint. No live server availability, PRO registration or interoperability is established. The owner remains127.0.0.1-only; real PDP/PTP, PPSSPP, native/game hooks and title/gameplay gates remain deferred. This documentation update starts no implementation or network experiment; stop after Stage 4B.1.

See [Stage 4B control I/O](STAGE4B_CONTROL_IO.md) for the actual interface, historical and current results, resource accounting and evidence limits.


## Stage 4B.2 client prepared; manual execution gate

The standalone diagnostic client and deterministic tests are implemented around unchanged ControlSocket, preserving exact127.0.0.1 destination validation, fail-closed data resources, retained receipts and actual-close-before-reset. User-identified server: PPSSPP1.20.4, `/Applications/PPSSPPSDL.app`, process `PPSSPPSDL`, IPv4 TCP `*:27312`; intended destination127.0.0.1:27312 and ULUS10391. **Stop before the first actual PRO connection.** Explicit authorization of the experiment and verified server isolation/build/log configuration precede the provided manual command. Normal/ASan+UBSan pass12 suites /450,190 checks (232 new), with real loopback skipped at EPERM and no final warnings/findings. No registration, PPSSPP/native interoperability, data-plane/GUI work, commit or push is claimed; later gates remain unchanged.

See [Stage 4B PRO experiment](STAGE4B_PRO_EXPERIMENT.md) for exact build/dry-run/manual commands, observed server identity, acceptance criteria and evidence limits.


The subsequent [explicit-source follow-up](STAGE4B_PRO_EXPERIMENT.md#explicit-loopback-source-binding-follow-up) records the user's initial PRO reset after local LOGIN/SCAN writes, successful cleanup, existing PPSSPP127.0.0.1 connection and manual alias binds. Duplicate-IP admission rejection remains a hypothesis. The probe can now explicitly bind127.0.0.2 before connecting to127.0.0.1, with exact local-address verification, errno/no-fallback cleanup and updated deterministic coverage. Codex makes no PRO connection or interface/server change; the next actual source-bound experiment remains manual.


## Stage 4B.2 immediate reconnect investigation

Actual single-session PRO control operations succeeded externally. Immediate same-process reconnect reset, while separate processes one second apart succeeded; remote cleanup/admission timing is plausible and retained client state remains a confound. Optional bounded reconnect delay is prepared for a controlled same-process comparison; default0 and two-cycle cap are preserved, no retries/core changes. Request `--cycles 2 --reconnect-delay-ms 1000` for the next manual run. Normal/ASan+UBSan deterministic regressions pass; no Codex PRO connection, commit or push. Native/data-plane/gameplay gates remain unchanged.

See [reconnection evidence and exact manual command](STAGE4B_PRO_EXPERIMENT.md#reconnection-timing-investigation).


## Stage 4B.2 complete; Stage 4B.3 shared-group discovery gate

Stage 4B.2 control-plane validation is COMPLETE: the actual owned PPSSPP1.20.4 server accepted both delayed same-process cycles from127.0.0.2, with valid scan/BSSID/heartbeat/leave,4/4 outcomes per cycle,OK/errno0 and2 opened/closed/confirmed descriptors. Configured/actual wait and observed inter-cycle interval were1000ms; source ports59247/59254 and scan groupMHP2Q023 are recorded in the experiment guide. Immediate reconnect remains a known limitation; the tested1000ms policy strengthens but does not prove server-cleanup timing as the cause and is not a universal protocol requirement. Stage 4B.3 is CONDITIONALLY READY for separately authorized shared-group peer discovery with an identified owned peer and independent observations. No Stage 4B.3 experiment, implementation, networking, commit or push occurs here; native/PDP/PTP/gameplay gates remain unchanged.

See [final manual validation](STAGE4B_PRO_EXPERIMENT.md#completed-control-plane-validation) and the [next experiment gate](STAGE4B_PRO_EXPERIMENT.md#next-experiment-gate); earlier sections retain their historical checkpoint results.

## Stage 4B.3.1 offline diagnostics complete

The opt-in probe now requires exact existing-group evidence and one active nonlocal expected MAC+IPv4 record through the final bounded observation, with full roster diagnostics and preserved failure/departure/cleanup accounting. Existing Session/core ownership is unchanged. [Coverage](TEST_SPECIFICATION.md#stage-4b31-shared-peer-diagnostic-coverage) is offline; it does not establish actual shared-peer discovery. **Stage 4B.3.2 remains CONDITIONALLY READY** only for separately authorized shared-group verification after reconfirmed candidates, independent PPSSPP-side observation and verified server isolation. [Proposed procedure](STAGE4B_PEER_EXPERIMENT.md). No live run, real PDP/PTP, native hook or gameplay work occurred.

## Stage 4B.3 complete; Stage 4B.4.1 receive-only diagnostics

[Stage 4B.3](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) now has independent actual discovery, game-facing enumeration, voluntary departure and cleanup evidence. It does not establish character visibility, game payload delivery or arbitrary reconnect behavior. Stage 4B.4.1 implements/offline-tests bounded UDP receive diagnostics with early exclusive bind, membership safeguards, raw retention/limits and no sends/native delivery. [Stage 4B.4.2 capture](STAGE4B_PDP_EXPERIMENT.md) is CONDITIONALLY READY only after separate authorization and verified installed ports/settings/isolation. PTP, outbound PDP, application/native integration and gameplay remain future gates.

## Stage 4B.4.2 capture and Stage 4B.4.3 schema research complete

[Stage 4B.4.2](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) received real PSP lobby datagrams receive-only from owned PPSSPP. [Stage 4B.4.3](STAGE4B_LOBBY_SCHEMAS.md) validated the 16-packet corpus, confirmed the runtime framing (sequence prefix as a byte offset, shared transaction counter, repeat byte as transmit count, unsequenced 0x6402) and compared the PSP and native code for 0x6101, 0x6402 and 0x6003. No schema was activated.

Recommended next checkpoint, **Stage 4B.4.4 (offline/static):**

1. Trace the native self-descriptor writer (`0x1007558DC`) against PSP `0x088B0B14`.
2. Trace the game consumers of lobby event 9 / X type 10 on both builds.
3. Locate the PSP minidata size limit and the lobby-owned minidata tail writer.

A disabled-by-default 0x6402/type-10 schema is a later, separately approved step that depends on those results. A larger capture that includes lobby actions needs separate authorization. Outbound PDP, real PTP, native integration, shared hall and gameplay gates are unchanged.

## Stage 4B.4.4 semantic research complete

[Stage 4B.4.4](STAGE4B_LOBBY_SCHEMAS.md#stage-4b44-semantic-research) traced `requestEnterLobby`, the descriptor and minidata writers, and the event 9 / 0x12 consumers on both builds. Native type 10 is a 20-frame remote-hunter position/heading/motion update, and its consumer never reads the descriptor.

- **0x6402 type 10, PSP → native:** conditionally ready for a separately authorized, disabled-by-default implementation checkpoint. It has no visible effect until hall-membership flows populate the native LobbyTask table.
- **Native → PSP and 0x6101:** not ready. The PSP game-level producers and consumers are in an overlay module (`0x09AB0000+`) that is absent from the local artifacts, and PSP minidata has a field with no native counterpart.

**Next recommended checkpoint, Stage 4B.4.5 (offline/static):** analyse the PSP overlay containing `0x09AB0C10` from the user's own game dump, if available. A receive-only capture with hall movement and an equipment change is the smallest runtime follow-up, and it needs separate authorization.

## Stage 4B.4.5 PSP overlay acquired offline

The lobby overlay (`0x09A5F300`, `0xC4980` bytes, INFERRED `lobby_task.ovl`) was recovered from the user's existing PPSSPP savestate into ignored `multiplayer/local/stage4b45/`. It contains the type-10 consumer `0x09AB0C10`, the type-10 producer call site and the `requestEnterLobby` callers. DATA.BIN is encrypted, and no plaintext copy exists in the ISO. [Details](STAGE4B_LOBBY_SCHEMAS.md#stage-4b45-psp-overlay-acquisition). **Next: Stage 4B.4.6**, offline static analysis of the overlay.

## Stage 4B.4.6 overlay semantics complete

[Stage 4B.4.6](STAGE4B_LOBBY_SCHEMAS.md#stage-4b46-overlay-semantic-analysis) confirmed that the type-10 producers and consumers behave identically on both builds. Payload bytes 0xA, 0xD and 0xE–0xF are unwritten and unread, so they are zero-filled. Type 10 is conditionally ready in both directions; only the coordinate/heading units still need runtime confirmation.

0x6101 has a full field contract and is conditionally ready:

- Builders mirror each other.
- 0x8C is a PSP hall-seat claim.
- The 64-bit save ID is seeded from the MAC (PSP) or the GameKit identity (native) and must be preserved opaquely.
- The status byte relocates.

**Hall presence requires the unsupported D+B participant rows 4/5 (0x6005/0x6201), so it is not ready.** **Next: Stage 4B.4.7 (offline):** hall-entry rows 4/5 and the PSP name encoding.

## Stage 4B.4.7 hall entry resolved statically

[Stage 4B.4.7](STAGE4B_LOBBY_SCHEMAS.md#stage-4b47-hall-entry-participant-records-and-name-encoding) found that rows 4/5/6 (0x6005/0x6201/0x6202) share one D+B layout with no nested identities: 206 bytes on PSP, 242 on native. The hunter name is 16-bit LE, ASCII-compatible: copy it with NUL and repertoire checks. It also traced the minimum hall lifecycle and message set (rows 2–8 and row 10 type 10).

One static gap remains: how a joiner's game roster learns pre-existing members (event 7 is unregistered). **Next:** Stage 4B.5, a disabled-by-default implementation of the minimum set (separately authorized), plus the authorized two-PPSSPP join-trace and units-check experiments.

## Stage 4B.4.8 two-player reference analysed

[Stage 4B.4.8](STAGE4B_LOBBY_SCHEMAS.md#stage-4b48-two-player-reference-capture) verified the capture statistics and the re-entry sequence. **It resolved the joiner-roster gap:** join completion `0x0889A3D8` / `0x10022BB74` copies the participant table filled by 0x6202. It identified 0x6404 as the unicast X channel and types 14/15 as the state request/reply. Guild-card exchange (types 2/3/16) is shown not to be needed for visibility.

**Next: Stage 4B.5 (separately authorized).** Disabled-by-default schemas for rows 4/5/6/8, row 10 types 10/14 and row 12 type 15, followed by an authorized bridged visibility test.

## Stage 4B.5 experimental codec implemented

[Stage 4B.5](STAGE4B_LOBBY_SCHEMAS.md#stage-4b5-experimental-implementation) implements the minimum Gathering Hall translation behind the disabled-by-default `experimental_hall` gate. It passes a 453-check synthetic suite, local translation of both real corpora, and full normal plus ASan+UBSan regression.

**Next (separately authorized):**
1. Wire the gate into an owned transport bridge: real PDP send and receive for ports 10000/20001, with the bridge handling translation and loopback-safe routing. The bridge must validate local recipient routing independently of codec membership validation.
2. Establish a native endpoint, which requires the native ABI/hook prerequisites.
3. Run the bridged acceptance test in the schemas document.

## Stage 4B.6 owned real PDP bridge implemented

[Stage 4B.6](TRANSPORT_ADAPTATION.md#stage-4b6-owned-real-pdp-bridge) adds real UDP endpoints (10000/20001) under the existing Session/PdpTransport authority, a pump-driven bridge with a native-format lobby interface, the explicit `experimental_hall` configuration opt-in, local-recipient validation and per-destination send reporting. It is verified with scripted and actual-loopback tests.

**Proposed next diagnostic (separately authorized; not executed):** a one-sided bridged receive and transmit test against owned PPSSPP.
1. Join MHP2Q0nn from the bridge (127.0.0.2) using the existing probe control flow.
2. Open the bridge with `experimental_hall` on.
3. Log translated 0x6101/0x6201/0x6402 traffic received from PPSSPP.
4. Send one synthetic native 0x6201 announce plus 0x6101 status 2.
5. Observe in the PPSSPP debug log whether the game sends 0x6202 and a roster event. No native game is involved.

## Stage 4B.6.1 bounded active hall diagnostic implemented

[Stage 4B.6.1](STAGE4B_HALL_DIAGNOSTIC.md) narrows the proposal above and implements it as `mhnet_pro_probe --hall-announce`. Step 4 changed: **no 0x6101 status 2 is sent**. The announcement carries lobby status 1, at most two byte-identical copies are sent, and a single 0x6205 departure follows (3 UDP datagrams at most). The game-owned hunter fields come from a gitignored local template, taken from an observed unarmored status-1 record (identical across both captured hunters); zero values remain available only behind an explicit acknowledgement. Verified offline and on isolated loopback only.

Committed `fc90fc1`.

## Stage 4B.6.2 live announcement result

One authorized live run: actual MHFU in PPSSPP **accepted the translated synthetic 0x6201 and replied with an accepted 0x6202**. MHNet measured 63 ms; the PPSSPP log shows a 206-byte receive followed by a 206-byte send 30 ms later, as the mandatory corroboration. Two outbound datagrams were sent, no status-2 data, and every socket was confirmed closed ([result](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b62-live-result)).

**Unresolved:** PPSSPP kept MHNet listed as a peer after departure. INFERRED: the installed build resurrects a just-removed peer when a datagram (MHNet's 0x6205) is read after OPCODE_DISCONNECT, which the pinned source explicitly prevents ([investigation](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b62-lingering-ppsspp-peer-investigation)).

Committed `a7908a6`.

## Stage 4B.6.3A bounded visibility mode implemented

[Stage 4B.6.3A](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63a-bounded-visibility-mode-implemented-not-run-live) adds `--hall-visibility` behind its own authorization:
- 3 s join hold, then 0x6003 presence every 2 s;
- 0x6101 status 2 from the hunter template, refreshed every 2 s;
- type-15 replies to valid type-14 requests, using an observed entry-spawn pose template;
- a 10 s observation window;
- 0x6205 + 0x6101 status 1, then a 500 ms grace before PRO DISCONNECT.

Exact caps allow 20 datagrams at most. Type 14, type 10 and guild-card messages are never sent. The departure grace also applies to announcement-only mode. Verified offline and on actual loopback sockets only.

Committed `0cbcafa`.

## Stage 4B.6.3B live visibility succeeded

Two live runs rendered a synthetic MHNet hunter in actual MHFU in PPSSPP: an overhead name, a roster entry, entry and leave notices, a separate position, and removal on departure. All eight success criteria were met. The real-hunter criterion is operator-confirmed in run 2. The PPSSPP peer list was clean after both runs ([result](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63b-live-visibility-result)).

Committed `9e89187`.

## Stage 4B.6.4A bounded movement mode implemented

[Stage 4B.6.4A](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b64a-bounded-movement-mode-implemented-not-run-live) adds `--hall-movement` behind its own authorization:
- the observed 4-sample entrance walk from a validated local template;
- one type 10 every 667 ms after a successful type-14/type-15 exchange plus 1 s, then standing updates;
- type-15 replies carry the latest transmitted target;
- exact caps: 15 type-10 updates, 35 datagrams in total.

Verified offline and on actual loopback sockets only.

Committed `98c3ef2`.

## Stage 4B.6.4B live movement succeeded

One recorded run:
- the synthetic hunter walked the observed 4-sample path, then stood;
- 13 type-10 updates were sent, 667–681 ms apart, with 30 datagrams in total;
- departure and PPSSPP removal were clean.

This closes the PSP-side synthetic diagnostic phase ([result](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b64b-live-movement-result)).

## Stage 4C native iOS integration (assessment)

The [read-only assessment](STAGE4C_NATIVE_INTEGRATION.md) proposes:
- **4C.0:** static design;
- **4C.1:** a logging-only injected dylib;
- **4C.2:** MHNet replaces GameKit authentication, matchmaking and roster with PRO;
- **4C.3:** the native lobby is bridged, so a real iOS hunter appears in PPSSPP;
- **4C.4:** movement in both directions.

Each step is separately authorized.

**4C.0 (done):** the [design](STAGE4C_NATIVE_INTEGRATION.md) selects a hybrid `GameCenterSupport` selector-level adapter ([surface inventory](../analysis/ios/GAMECENTERSUPPORT_SURFACE.md)). **4C.1A (done):** the patcher gained opt-in `--inject-dylib` and read-only `macho-check` ([details](STAGE4C1A_DYLIB_INJECTION.md)); no dylib, hook or IPA exists yet. **4C.1B (done):** [logging-only probe dylib](STAGE4C1B_INSTRUMENTATION.md) built and verified offline; the test IPA is generated (not installed). **4C.1C (done, documented):** [runtime validation](STAGE4C1C_RUNTIME_VALIDATION.md) on an iPad: the dylib loads, all 25 hooks install, Game Center authentication succeeds, and original matchmaking fails within 0.4–0.6 s (first flag -2). Room values are confirmed (rank rooms 1000000000–1000000003, Play with Friends number unchanged). No lobby packets were observed. **4C.2 plan accepted** (`f0a2a06`). **4C.2.0 (implemented, uncommitted):** [restricted LAN transport policy](STAGE4C2_0_LAN_TRANSPORT.md), opt-in with loopback-only defaults, plus change-only `setForceDisconnectFlg:` probe logging; offline tests only. 4C.2.0 committed `21aafef` + audit fixes `07ba5f1`. **4C.2.1 (done):** [portable native adapter core](STAGE4C2_1_NATIVE_ADAPTER.md): strict `mhnet.json` config, process-lifetime mode, attempt state machine with generations and a 15 s deadline, session-scoped alias and native roster, and unsupported TCP. Offline only. Committed `ac22b0a`. **4C.2.2 (done, committed after review):** [real PRO backend owner](STAGE4C2_2_BACKEND_OWNER.md). A single serial owner thread drives the existing `ControlSocket`/`Session` in LAN mode for the adapter: one resource-owning session, a fresh socket per generation, revalidation before each start, a departure grace, and an uncertain close that blocks reconnection. Tested against a scripted PRO server only; Linux GCC 14.2 verified independently. Local close is not server-side membership confirmation. **4C.2.3 (implemented, source review checkpoint):** [native integration](STAGE4C2_3_NATIVE_INTEGRATION.md). The `libmhnet_native.dylib` hook layer (37 selectors, transactional) drives the process-lifetime adapter and owner; the arm64 iOS build is inspected. The experimental IPA is generated and verified (unsigned, not installed). Independent audit: PASS WITH NON-BLOCKING FINDINGS (F-1 benign, documentation corrected; F-2 and six hardware unknowns carried to 4C.2.4). **4C.2.4 (first device run):** hooks installed and MHNet selected, but hall entry failed inside `ControlSocket::start()` with no local-network prompt. **4C.2.4A (done, self-reviewed):** [startup diagnostics](STAGE4C2_4A_STARTUP_DIAGNOSTICS.md) record the failing operation and errno, the refusal breakdown and Info.plist flags. Device run of 4C.2.4A: `connect()` fails at once with `EHOSTUNREACH`, no local-network alert. **4C.2.4B (done, self-reviewed):** [opt-in local network permission diagnostic](STAGE4C2_4B_LOCAL_NETWORK_PROBE.md) (TN3179 UDP-connect trigger + bounded `NWConnection` reporting `localNetworkDenied`). Device run: no access (`reason=3`), still no alert. **4C.2.4C (implemented, review):** [executable UUID isolation](STAGE4C2_4C_UUID_PROPOSAL.md): opt-in patcher `--executable-uuid`, experimental IPA whose executable differs from 4C.2.4B only in its 16-byte `LC_UUID`. **Next:** review, then a clean-install device run, needs authorization. **4C.2.4C committed `355d8bf`** (opt-in option unused; experiment suspended after the permission result below). **4C.2.4D (read-only investigation, committed):** [post-permission PRO session investigation](STAGE4C2_4D_PRO_SESSION_INVESTIGATION.md). The operator granted the local-network permission on device (alert shown, Allow, `NWConnection` ready, POSIX connect past its previous `EHOSTUNREACH`), so the UUID experiment is suspended; the PRO session still does not complete, and the two leading candidates are server-side (the concurrent `lnprobe` TCP connection from the same IP, and a loopback-reported PPSSPP peer refused by the LAN policy). **Next:** retrieve the existing run logs and, if authorized, one hall entry without the `lnprobe` marker (PPSSPP connected at 192.168.1.215, already in `MHP2Q000`); an `owner.session_end` diagnostic only if those stay ambiguous. **4C.2.4E (done, device-validated):** [successful native control-plane validation](STAGE4C2_4E_NATIVE_CONTROL_PLANE_VALIDATION.md). With the marker deleted, native MHFU joined `MHP2Q000` on the LAN PRO server, reported matchmaking success (flag 2, roster 2, one admitted remote, `pro_joined=1`), sustained the session ~55 s, and left cleanly (graceful close 544 ms after cancel; permanent shutdown at `WillTerminate`). The PPSSPP server log confirms the native login, shared `MHP2Q000` membership (join 12 ms after login) and a matching 55.6 s membership. Hunters were not visible to each other (UDP bridge disabled, as expected). Run A (marker present) failed all four entries; the duplicate-address hypothesis stays unproven. Lifecycle and reconnect acceptance cases remain open. **Next:** 4C.3 lobby UDP through PdpBridge, needs authorization. **4C.3A (plan approved):** [native lobby UDP architecture](STAGE4C3A_NATIVE_LOBBY_UDP_ARCHITECTURE.md) (decisions D1–D4). **4C.3B (implemented, offline dry run):** the same doc, §10: opt-in `lobby_udp: "dry_run"` translates the game's own outbound lobby datagrams on the owner thread with the shared routing preflight and the strict destination rules — no PDP socket, no send, `data_plane=0`, `receiveUDP` unchanged; opt-in bounded raw capture (4 MiB, eight-file refusal limit, 0700/0600) for the offline corpus. Self-review corrections M1/L1–L5 applied (§10.7); the final self-review found no Critical, High or Medium issue (§10.8); ctest 25/25 normal and ASan/UBSan, TSan and host suites clean. The experimental dry-run IPA is generated (unsigned, not installed). **4C.3B.2 (done, operator-run + offline analysis):** the physical dry run succeeded — two PRO sessions (generations 1 and 2, roster 2 each, flag 2 in ≈166.9/133.5 ms), 1,073 accepted datagrams, 144 translated, 929 rejected, zero overflow/stale/flush, `data_plane=0` throughout, two graceful confirmed closures, same-MAC re-entry working; the corpus is analysed field-by-field in [STAGE4C3B2_NATIVE_LOBBY_CORPUS_ANALYSIS](STAGE4C3B2_NATIVE_LOBBY_CORPUS_ANALYSIS.md) — every translated family matches the 4B model byte-exactly; the three rejected `0x6402` variants are native-only nested types 20 (×869, ~30 Hz), 22 (×58) and 2 (×2, guild-card family, also rejected on the PSP side), all kept rejected with no codec change. Mutual visibility is **not** yet proven (dry run only). The diagnostic retention audit that explained the pre-run failures is recorded separately in [STAGE4C3B2_DIAGNOSTIC_RETENTION_AUDIT](STAGE4C3B2_DIAGNOSTIC_RETENTION_AUDIT.md), and the 4C.3B.3 startup-reliability proposal is pending approval. **4C.3B.3 (done, reviewed and committed):** [diagnostic startup reliability](STAGE4C3B3_DIAGNOSTIC_STARTUP_RELIABILITY.md): the diagnostic log is a capability, never a gate — a refused logger (retention limit, directory or file-creation failure) no longer disables hooks; `MHNetNativeDiagnosticsUnavailable` reports the degraded state; experimental lobby/capture modes and the lnprobe still require diagnostics; the control plane runs normally with no logger (full PRO matchmaking verified offline in that state); no UDP data plane introduced. Independent review: PASS, no Critical/High/Medium findings. **Next:** 4C.3C (needs §9.7 authorization; the corpus-analysis prerequisite is now satisfied for the outbound side). **4C.3B.4 (done, committed):** [lifecycle acceptance closeout](STAGE4C3B4_LIFECYCLE_ACCEPTANCE.md) — the operator-run physical acceptance on the `4C.3B-2` UUID-variant IPA closed every §9.7 prerequisite: seven successful generations (same-MAC re-entries, graceful closes), retention exhaustion with working matchmaking and diagnostic restoration, generation 4's confirmed fail-closed termination on the PSP leave/rejoin with recovery (trigger attribution remains inferred), and generation 7's app-switcher termination during an in-flight leave with a live control socket (settlement logged; the stop path measured at 98 µs). The hall UI remaining visible after a mid-session termination is recorded as a stabilization issue, not a gate item. **The §9.7 gate is closed; 4C.3C (receive-only) is ready for separate authorization.**

**4C.3C WIP checkpoint — implemented, NOT ACCEPTED:** receive-only PDP bind/open, inbound PSP→native translation, bounded queue admission, native `receiveUDP` delivery and UDP close/lifecycle settlement are implemented. The transmit boundary rejects submit attempts, and outbound datagrams remain dry-run. Independent acceptance remains blocked by six findings in [STAGE4C3C_RECEIVE_ONLY.md](STAGE4C3C_RECEIVE_ONLY.md). This recovery checkpoint is not stage acceptance; no physical receive-only test or mutual hunter visibility is claimed.


## Stage 4C.3C.1A synchronization implementation

[Bounded receive barrier and frozen contexts](STAGE4C3C1A_UDP_LIFETIME_SYNC.md) are implemented, awaiting review. Session-scoped sockets remain bound; Adapter state serializes lifetime eligibility and leaf-queue transactions. Provisional limits are eight socket calls per endpoint/step, 256 per attempt and 1,000 ms; request churn cannot reset them. Exact barrier discards and close-flush results are recorded. No full Stage 4C.3C or transactional statistics acceptance is claimed: Stage 4C.3C.1B and its final matrix remain pending. No physical run or IPA was made.

**1A focused follow-up:** synchronization was accepted in principle; the post-activation transport-failure correction is implemented and awaiting independent re-review. Terminal pump failures now revoke/flush and settle; unconsumed API failures are not datagrams. L1 diagnostic change-signature, statistics snapshots and closed-receive cardinality remain deferred to 1B. See [M1 and L1 record](STAGE4C3C1A_UDP_LIFETIME_SYNC.md#post-activation-transport-failure-m1).

**M1 ordering follow-up:** the native-only pump now separates terminal recv detection from cleanup. Adapter readiness revocation/queue flush is the failure linearization point, before failed-endpoint invalidation or close. Concurrent receiving-thread regressions check the failed descriptor itself for both ports and uncertain cleanup. Legacy Stage 4B pump behavior is unchanged. Awaiting focused re-review; see [precise ordering](STAGE4C3C1A_UDP_LIFETIME_SYNC.md#m1-failure-ordering-correction). L1 and the specified 1B items remain deferred.


### Gathering hall physical checkpoint — presence-correction-2

Operator confirms mutual rendered/sustained hunters, movement/animation in both directions,
normal departures/rejoin and native Wi-Fi-loss removal on PSP; eight retained logs no longer
block logging. Offline captures corroborate1514/188 native packets received by PPSSPP in two
separate windows; canonical outgoing fidelity checker PASS. Native presence refresh/retention
and expiry records are reconciled. Missing hunter JSONL/earlier native log and incomplete capture
windows limit attribution; unexpected PSP disconnect on native remains untested.
False native departure history remains OPEN: separate Cockpit producer10022AAA4 precedes
internal removal, but its relationship to the reported retained-timeout message is unproven;
no speculative suppression was implemented. Preserve this functional hall baseline. Quest work
next targets one proven posting/joining exchange, then transition/session and native20001 PDP/PTP
integration; gameplay remains restricted. Full findings and actionable proposal:
[Stage4C.3D](STAGE4C3D_BIDIRECTIONAL_LOBBY_UDP.md#presence-correction-2-physical-gathering-hall-checkpoint-december-3-2026).


False departure-history follow-up (74d11da): exact Cockpit enqueue stores18 name bytes/event
kind but no peer alias. Separate kind3 removal-callback and kind2 status5-exit producers remain
possible; the observed false producer is unproven. No speculative suppression or production
change was made. One bounded extension of the existing hunter observer at10038598C is proposed
to correlate actual caller/kind/full identity and current retention state with a false display
and normal departure. It is not implemented/run. See the Stage4C.3D false-departure follow-up.
Native-to-PSP item gifting is OPEN/deferred; no investigation here. Quest posting/joining remains
next, after notification attribution/correction; no Stage4D implementation began.


Notification attribution diagnostic is now implemented (4C.3D-notification-attribution-1):
existing bounded observer, one verified common enqueue hook, explicit full-identity resolution
and nonblocking current presence snapshot; NO notification suppression. Normal/ASan/UBSan/TSan
focused tests169/config and60 hook machine-state cases pass; arm64 -Werror build and unsigned
IPA audit pass. Existing in-place identity/config retained. Physical attribution is pending;
see Stage4C.3D and local/stage4c3d/notification-attribution-1/OPERATOR_PROTOCOL.md.
Operator confirms equipment rendering on both platforms; native accepted quest is absent on
PSP quest board (OPEN, uninvestigated). Item gifting remains OPEN/deferred. No quest work began.


### Stage4D.0 shared protocol decision

Retain MHNet; reuse shared header/D/B/X/body-grammar translation with explicit schema exceptions,
not universal opaque forwarding. Next Stage4D.1 targets one quest-post/join workflow; native
20001 and real native PTP remain later required integration, not already working transport.
Latest notification experiment is operator-reported **inconclusive**, with no false notification
reproduced despite repeated timeout retention. Notification defect stays OPEN/low priority;
retain the optional uncommitted observer and proceed toward quest posting. Gifting stays deferred.
See [shared protocol assessment](STAGE4D0_SHARED_PROTOCOL.md) for evidence and concrete next steps.

## I6 current acceptance

Scoped manual r3 PASS: socom.cc Hall06, iPad/PPSSPP quest gameplay, completion, rewards and
hall return. See INTERNET_MULTIPLAYER_INVESTIGATION.md acceptance section for log evidence,
configuration discrepancy and unverified scope. No new tests; further gameplay remains manual.

## I8 source checkpoint

Native settings panel implemented; see I8_NATIVE_SETTINGS.md. ARM64 syntax and dylib link PASS;
IPA packaging and manual UI/session acceptance PENDING. No tests/gameplay executed.
Operator reports r3 internet gameplay over Wi-Fi and cellular; transport retained.

## I8 r2 manual acceptance

Operator reports manual I8 r2 PASS for UIKit settings panel, hall selection and seat interaction. This is observed acceptance for the exercised session; all24 halls, every profile operation, occupied-seat contention and all platform/host-role combinations are not individually established. No new diagnostic log was reviewed for this acceptance. No tests or rebuild were performed during checkpoint preparation.

## Browser distribution integration

Optional MHNet integration implemented for iPad Air M2 / iPhone12–14. First-install provisioning
and hash-pinned assets added; ordinary profiles preserved. Compilation/static web build PASS;
manual distribution acceptance PENDING. No tests or IPA built. Japanese development deferred.
See patches/mhnet/README.md.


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
