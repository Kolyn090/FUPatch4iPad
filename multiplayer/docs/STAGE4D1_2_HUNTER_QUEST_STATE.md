# Stage 4D.1.2 — Hunter quest-state synchronization

**Implemented; focused offline checks PASS; separate unsigned IPA prepared. Physical retest pending.**
No experiment, signing, installation, commit or push was performed. Public-reference research is
retained in STAGE4D1_PUBLIC_REFERENCES.md; no new external research was needed.

## Physical acceptance entering this increment

Stage4D.1.1: normal hall synchronization, advertisement/discovery and quest-details confirmation
PASS. PSP accepts the iPad quest, then its hunter disappears from the iPad hall. Individual
hunter quest-status panels do not update in either direction. Quest membership agreement remains
unverified. The previous details-confirmation error is operator-confirmed resolved by repeat5.

## Original evidence, independently checked

Original files were located in Downloads and copied, without modification, into
`local/stage4d1/state-sync-1/`: PID37071 native log, hunter JSONL and outgoing fidelity binary.
Corresponding PPSSPP log: `local/stage4d1/ppsspp-mhnet-quest-details-20261203-211842.txt`.
Hashes, line references and verification results are in `state-sync-1/verification.json`.

| Native timestamp | Verified event |
|---|---|
| 1957115333.371 | 6605 success, 262 → 218 bytes |
| 1957134132.031 | Last presence refresh: 24; retained2 |
| 1957136431.904 | 6603 success, 34 → 24 bytes (join response) |
| 1957145997.858 | Retained3, refreshes still24 |
| 1957154130.628 | Adapter roster2 → 1 |
| 1957154130.629 | Presence expired1 |

Exactly208 logged outgoing6101 rejections have in222/out0/status20 (`malformed_record`).
Final socket accounting is378 attempts/378 successes, zero reported socket errors; incoming
accounting is490 delivered,705 bridge observations and215 bridge rejections. The text logs do
not identify the key or field responsible for each incoming rejection. Do not label all215 as6101.
The outgoing6101 rejections start before the join response; timing alone is not root-cause proof.

Hunter JSONL is complete:38 records, zero collisions/read failures. Events31/33/35 observe the
same remote game record at counter601/status2, followed by original timeout deletion calls32/34/36.
Event37 resolves that identity with presence flags48 (retired + receive-ready), silence601,
generation/incarnation1 and lifetime1/1/4. Event38 records game removal. These support the
watchdog-expiry removal chain, while showing that the original game record retained its old status2.
The existing observer is retained; no notification suppression or unrelated false-notice inquiry.

The outgoing fidelity checker PASSes the original binary: sequence1, native242 → PSP206,
successful syscall to port10000. This is the initial hall participant, not a quest-state payload.
It cannot reveal the bytes of the208 rejected records. PPSSPP's API log likewise records sizes
and calls, not complete game payloads. No new capture was required to correct the independently
proved producer/schema mismatch; the exact field in each rejected runtime packet remains unknown.

## Two verified compatibility defects

1. **Quest-state minidata was rejected by the hall-only schema.** Successful create-room and
   enter-room callbacks on both builds set status3 (`IN_ROOM`), host flag1/0, the room byte and
   room-owner identity, then immediately resend6101. The old converter rejected nonzero room
   fields as padding. The same B converter is used inside participant and roster records.
2. **Admitted quest-state minidata could not refresh compatibility presence.** The Adapter
   credited only status2. Even after correcting serialization, a valid progressing status3
   announcement would clear pending credit and let the unchanged601-update watchdog expire.
   Both corrections are necessary; allowing status3 alone cannot rescue a rejected packet.

The immediate join response6603/02 already translates successfully. No success response is
fabricated. A successful empty response does not establish agreement of the two game member lists.

### Producers, stored state and consumers

| Operation/field | Native iOS | Recovered PSP MHFU |
|---|---|---|
| Successful post callback | 10022BF90 | 0889A630 callback continuation |
| Successful join callback | 10022C2D4 callback continuation | 0889A700 |
| Status setter | 100229268: participant+E1 | 0889CF34: participant+BF |
| Room-byte setter | 10022D254: participant+CB | 0889D008: participant+B3 |
| Room-owner setter | 10022D0CC: participant+D0,16 bytes | 0889D318: participant+B8,6 bytes |
| Current minidata resend | 1002292F4 → 10000F6D8 | 0889D6EC → 088B0C8C |
| Event18 minidata consumer | 10022B814: copy0xBE bytes to participant+28 | 0889C2F0: copy0xA4 bytes to participant+20 |
| Game slot eligibility | 100229F10: status2–4 | 088994AC: status2–4 |
| Room-cache lookup | 10022C650, stride6C/16-byte ID | 0889CE10, stride64/6-byte ID |
| Quest title/detail reader | 100413EDC: cached room+10,42 bytes | 09A8F930: cached room+8,42 bytes |

Offsets below are inside B data, excluding its two-byte length prefix. Game-owned caller bytes
00–78, including save identity/equipment/appearance, were already preserved; no quest-status value
is synthesized. The hunter's stored lobby state and advertised room cache are distinct sources:
6101 updates the former,6606/6602 the latter. No additional X message is enabled. UI rendering and
member-list agreement still require the next physical acceptance; the offline tests establish the
state delivery, not a completed screen-level acceptance.

| Verified B field | PSP | Native | Conversion |
|---|---|---|---|
| Room metadata byte | 93 | A3 | Copy one byte |
| Room-owner identity | 98–9D | A8–B7 | Six-byte MAC ↔ registered16-byte alias |
| Host flag | 9E | B8 | Existing relocation |
| Lobby status | 9F | B9 | Existing relocation, limit5 retained |

An all-zero room reference remains unset. A nonzero reference must name a current registered
unicast member; broadcast and unknown references fail. All other unknown gap bytes remain zero-only;
PSP seat and unwritten caller-tail handling are unchanged. Successful exit-room sets status2 and
flag0 and resends minidata; it need not clear the last room reference, so cancellation preserves
producer-owned residue rather than inventing clearing.

### Why a hunter disappeared while the transport remained available

The native type22 acknowledgment is unavailable from PSP. Existing compatibility presence retains
a positively attributed original timeout only while fresh admitted6101 credit continues. Rejected
quest minidata supplies no credit, and the previous status2-only rule also excluded status3.
At601 eligible updates the watchdog calls `erase_player_locked`: it compacts the Adapter's
**game-facing** roster. It does not remove the PRO peer, registry membership or UDP endpoint.
The original game subsequently observes the missing game-facing hunter and removes its state.
This is distinct from a transport disconnect; successful socket sends do not prove game admission.

Only already-admitted6101 status2 or3 now earns credit. Status0/1/4/5, movement, keepalive and room
responses earn none. Source incarnation, receive lifetime, sequence AND transaction half-range
ordering, credit age, deferred-original-timeout attribution and601-update expiry are unchanged.
Explicit6205, backend removal and silence still settle departure; retired incarnations cannot revive.

## Verification and delivery

- Normal focused checks:10 suites PASS initially; the old B7-padding assertion was moved to the
  still-unknown A7 field and hall codec then PASSed. No unrelated suites were rerun.
- ASan/UBSan:7/7 focused codec/bridge/send/presence/Adapter/owner suites PASS.
- TSan:3/3 presence/Adapter/owner suites PASS.
- Native integration ASan/UBSan:1655 checks plus51 controller checks PASS. Scripted transport,
  installed hooks, two-way quest-state minidata, status3 rosters and writer-failure mode exercised.
  Optional real loopback skipped because bind was denied (EPERM).
- ARM64 device dylib:PASS with-Werror. IPA CRC/decompression, all member bytes/ZIP metadata,
  target executable compatibility,42 patch ranges,15 observer hooks and included dylib verified.
- Regressions cover post/participate/cancel, sustained quest presence, genuine departure,
  replay/stale/lifetime rejection, unknown/broadcast nested owner and unknown padding.

Only production codec, presence qualification and runtime-version string changed in this increment.
Observer, owner, routing and transport production files were preserved against the saved start hashes.
Existing6101 outbound eligibility already permits its bounded native B body; no policy expansion
was needed. Prior Stage4D.1/4D.1.1 IPAs and public-reference document remain intact.

Runtime: `4D.1.2-hunter-quest-state-1`. Complete delivery report and operator protocol:
`local/stage4d1/state-sync-1/IPA_DELIVERY_REPORT.md` and `OPERATOR_PROTOCOL.md`.
Physical membership/panel acceptance remains OPEN. Gameplay20001, native TCP/PTP and combat remain
disabled; gifting deferred; false departure notification remains OPEN/low priority.
