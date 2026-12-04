# Stage 4D.1 — Quest advertisement and joining

Current result: hall, advertisement and details confirmation physically PASS; PSP accepts quest.
Hunter status/presence follow-up corrected offline in [Stage4D.1.2](STAGE4D1_2_HUNTER_QUEST_STATE.md);
new unsigned IPA prepared. Member-list and panel physical acceptance remain pending.

**Implemented; focused offline verification PASS; physical acceptance PENDING.** Baseline
`220f2d266ba16a2157f28e467a661d91356304e1`, branch `experimental/ppsspp-multiplayer`.
This increment follows [Stage 4D.0](STAGE4D0_SHARED_PROTOCOL.md). No commit, push, IPA,
game launch or physical experiment was performed. Artifacts are ignored under
`multiplayer/local/stage4d1/`. Existing notification observer production sources are unchanged;
false departure notification stays OPEN/low priority, gifting OPEN/deferred.

## Representative operation and carrier

CONFIRMED static path, reusing the existing native project and recovered PSP hall overlay:

| Operation | Native | PSP |
|---|---|---|
| Quest acceptance caller | `10040DB8C`, call at `10040DDC0` | `09A8A5E8`, call at `09A8A7C8` |
| `requestCreateRoom` | `10022BE44` | `08899BE8` |
| Resident create operation | `100011B30` | `088B3778` |
| Broadcast constructor | `100012BBC` | `088B4B94` |
| Shared room body writer | `100012B18` | `088B63A4` |
| Advertisement receiver / room reader | `100012C2C` / `1000128DC` | `088B4C64` / `088B6458` |
| Event 12 / game room-cache update | `10022B4D8` / `10022D150` | `0889BF08` / `0889CA88` |

The post carrier is **family 1, kind 0x10, key 0x6606**, broadcast, repeat 0.
Room discovery uses empty broadcast `0x6601` and unicast `0x6602`: status 0 carries the
same room body; `0x8000` has no body. The native acceptance caller packs its selected
u16 quest number with GameSys+0x388 in the upper half of a u32. The matching PSP caller
packs those same sources. Preserve this composite value; it is not a newly assigned MHNet ID.

The central `sendBinary` functions `1002293A0` / `0889D8A8` and event-9 dispatchers were
reused to distinguish D/X traffic from this operation. They are **not the representative
post carrier**. No additional X type was enabled. A captured rejected X type is not assigned
quest semantics. Actual device post datagrams were not available in the inspected local
capture set, so the attribution is static, not a captured-runtime root-cause verdict.

**Correction to historical evidence:** rows 14 (`0x6602`) and 21 (`0x6606`) of the Stage 3D
matrix were incorrectly classified HEADER_ONLY. Their inspected constructors call the room
body helper. The old default empty-success fixtures for these rows are now rejected; the
six Stage 4D.1 schemas require `experimental_hall`. The default structural table has 15 rows,
not 17. Existing hall D/B/X schemas and their policies are unchanged.

## Grammar and supported workflow

`I` is BE16(8)+PSP MAC6/residue2 versus BE16(16)+native alias16. `D` is BE16(18)+18
hunter-name bytes. `B` is the existing PSP A0/native BA minidata converter. `X(n)` here
means a BE16 length followed by n bytes, **not** a nested sendBinary message.

| Record | Body / support |
|---|---|
| `6602/10`, `6606/10` | `I + X(66) + BE32 composite + u8 lock + u8 count + u8 maximum + BE16 room token + 8 option/seed bytes`; exact 95 PSP / 103 native bytes |
| `6603/01` join | `BE16 room token + X(0 or 18) password + D + B`; exact 186/204 PSP, 212/230 native |
| `6603/02` result | Existing empty response; transaction and status preserved |
| `6604/01` member exit | Exact BE16 room token; corresponding `/02` result stays empty |
| `6605/01`, `/02` | Empty member-list request; success reply `u8 count + count × (I+D+B+u8 flag)`, error reply empty |
| `6608/10` | Broadcast new-member update `I+D+B` |
| `6507/10`, `6609/10`, `660B/10` | Existing bounded identity removal/change/count grammars; admitted by outbound policy for related room settlement |

Join request/result, list, member update and cancellation constructor/consumer evidence comes
from the existing Stage 3D exports, including PSP `088B4E54/4FAC`, `088B5478/5568`,
`088B5AC8/5968`, `088B5C30/5D3C` and native `100012E60/12F4C`, `100013554/135E4`,
`100013BF0/13A68`, `100013410/13D18`. Room entry wrappers use the discovered owner and
room token; the receiver compares that token and password before admitting a member. The
original games retain these checks and generate their own replies. MHNet invents no success,
quest authority, participant index, room token, seed, or roster ordering.

The room writer/readers explicitly serialize the same 66-byte block, composite u32, scalar
widths/order and eight individual option bytes. These bounded shared blocks are copied;
only the demonstrated identity width and existing B layout differences are transformed.
No local structure padding, pointer or native-only wrapper is forwarded. Detailed meanings
of every option byte and a complete quest-ID catalog are outside this increment.

## Validation and transport boundaries

A bounded schema table supplies family/kind/key/repeat, direction of destination and exact
body sizes to both codec inspection and the new outbound shape gate. Registry and semantic
checks still run independently in the full codec, before submission/final send. Unicast
routing and mixed-record rules remain enforced by the existing transport preflight.

- Advertisement owner must be a current member and equal the external transport source.
  Lock is 0/1; membership is 1..maximum, maximum <=4. The room body length is exactly 66.
- Each roster identity must be current and unique, with the sender present. Roster order,
  per-member flag and game participant state are preserved. New member advertisements never
  borrow retiring-identity permits. Existing removal permits retain their previous rules.
- Existing name, minidata gap/seat/status validation and canonicalization are reused. Inputs
  outside that proved hall/participant profile fail closed; no speculative relaxation.
- The **unchanged 768-byte body limit** admits one to three roster entries. Four entries are
  773 PSP / 909 native bytes and remain rejected. The immediate two-hunter objective fits;
  four-hunter quest-roster support is explicitly outside this increment.
- Exact source/target sizes, complete-record checks and transactional multi-record output
  apply before delivery. Unknown bodies, extra/truncated bytes and other matching/gameplay
  families stay rejected. Shared grammar is not blanket opaque forwarding.

No change to native hooks, owner scheduling, UDP resources, consume-once permits, routing
revision/incarnation checks, receive lifetime, watchdog credit/anti-replay, equipment/appearance
or native pass-through production paths. UDP 20001, native TCP/PTP selectors and quest combat
are not enabled. Networking authorization does not depend on diagnostic logging.

## Verification

Saved commands/results are under `multiplayer/local/stage4d1/`:

| Check | Result |
|---|---|
| Focused normal CTest | 12/12 PASS (`focused-tests.log`) |
| Same codec/eligibility/transport/lifecycle matrix, ASan+UBSan | 12/12 PASS (`asan-tests.log`) |
| TSan: native send, owner, adapter, presence and bridge | 5/5 PASS (`tsan-tests.log`) |
| Native hook/owner integration, normal | 1,583 checks PASS; probe controller 51 PASS (`host-normal.log`) |
| Native hook integration, ASan+UBSan / TSan | 1,583 + 51 checks PASS in each mode (`host-asan.log`, `host-tsan.log`) |
| ARM64 iOS dylib compilation, `-Wall -Wextra -Werror` | PASS (`ios-build.log`); no IPA |

Synthetic fixtures independently assemble each wire layout. Tests cover the representative
post, password/no-password join, result, ordered two/three-member roster, new member, exit,
removal and count updates; all truncation boundaries; malformed lengths/counts/metadata;
unknown/retiring/spoofed/duplicate identities; default gate; mixed opaque X rejection; fragmented
record parsing; actual bridge conversion and final-send permit revocation. The native host test
runs post → PSP join delivery → result/roster → poster cancellation through the actual hook,
owner and scripted socket boundary, with normal and failing diagnostic writers. These are
byte/transport regressions, **not emulated game-state or quest-board acceptance**.

The host suite's optional real-loopback subtest skips with bind EPERM; scripted tests pass.
No real socket or device interoperability result is inferred from that skip.

## Next acceptance step

After separate authorization to prepare an IPA and run a physical experiment, perform **one
bounded two-hunter experiment**: confirm the established hall/appearance baseline, accept one
ordinary quest on iPad, check the PSP board/title/poster, join on PSP, compare both member lists,
cancel the PSP membership, rejoin, then cancel posting on iPad and confirm both board/roster
settle. Stay in the hall; do not depart into the quest. Stop on a crash, wrong quest, stale
entry, roster disagreement or communication error. Record the selected quest/title and action
times using existing diagnostics; if it fails, retain only the corresponding room exchange for
one targeted comparison. No exhaustive packet survey, notification investigation or gifting
work is proposed. Physical post/join/cancel success remains OPEN until that observation.

## Authorized physical-acceptance IPA preparation

A separate unsigned in-place-update IPA is prepared under `local/stage4d1/`; exact paths,
hashes, signing/save caveats and archive/executable/dylib checks are in
`local/stage4d1/IPA_DELIVERY_REPORT.md` and `preparation-report.json`. Runtime label is
`4D.1-quest-advertisement-joining-1`; the observer retains its existing evidence-format version.
Only the runtime label changed beyond the verified implementation. Existing configuration needs
no replacement. Previous IPAs are preserved. `local/stage4d1/OPERATOR_PROTOCOL.md` covers the
single two-hunter hall/post/join/cancel session without quest departure. No signing, installation,
physical experiment, commit or push occurred; physical acceptance remains pending.

## Stage 4D.1.1 — physical partial acceptance and pending correction

Operator reports runtime `4D.1-quest-advertisement-joining-1`: hall synchronization, iPad
posting and PSP board discovery PASS; PSP quest-details confirmation FAIL with
“This Quest has either been dissolved, or has already begun.” Actual joining is blocked.
This supersedes any implication that physical post/discovery remain wholly unobserved;
join/cancel acceptance remains OPEN. Public-reference research is complete; retain
`STAGE4D1_PUBLIC_REFERENCES.md`. No additional external investigation is required.

Independent source checks: Status ordinal20 is `Status::malformed_record` (types.hpp),
not an original game status. A one-member success roster is228 native body bytes
(1 + 18-byte I + 20-byte D + 188-byte B + 1 flag), hence262 bytes with30-byte header
and4-byte sequence prefix. This is size compatibility, not proof of the actual record contents.
The current `6605/02` schema requires unicast and returns malformed_record on an encoded
broadcast destination. Other malformed fields can produce the same status. An outer
transport broadcast flag alone does not establish the inner header destination.

The named PPSSPP log is available under `local/stage4d1/`. The named native log
`mhnet-native-20261204T015317Z-37022.log` was not found in the workspace, Desktop/Downloads
filename lookup or two Library title searches. Therefore the preliminary four rejection events
(sequences2112/2762/2773/5482,262 input bytes,0 translated,status20,broadcast1) remain
operator-supplied and NOT independently verified. Existing native producer/PSP consumer exports
confirm I+D+B+flag roster serialization, but do not identify these runtime headers or prove
the PSP error's causal path.

Next required evidence is the existing named native log, not a new physical experiment.
Do not relax destination validation, claim a root cause, or prepare a corrected IPA from
these preliminary values alone. No production correction, new test/build, IPA preparation,
commit, push, installation or physical experiment was performed in this blocked increment.

## Stage 4D.1.1 correction supersedes the missing-log blocker

Native log found and four rejection events independently verified. Original constructor repeat5
was incorrectly rejected as repeat0; corrected with unchanged destination/body safeguards.
See [correction and partial physical acceptance](STAGE4D1_1_QUEST_DETAILS_CONFIRMATION.md).
Corrected IPA prepared; physical details/join/cancel retest pending.
