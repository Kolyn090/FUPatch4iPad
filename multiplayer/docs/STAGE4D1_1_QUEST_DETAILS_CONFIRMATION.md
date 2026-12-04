# Stage 4D.1.1 — quest-details confirmation correction

Implemented and offline verified; corrected IPA prepared, physical retest PENDING. Public research
is complete and `STAGE4D1_PUBLIC_REFERENCES.md` is retained. No additional external research,
notification/gifting investigation, gameplay activation, commit, push, signing, installation or
physical experiment occurred. Artifacts: `multiplayer/local/stage4d1/correction-1/`.

## Physical result and independently checked observations

Operator result for `4D.1-quest-advertisement-joining-1`: hall synchronization, iPad posting and
PSP board discovery PASS. PSP quest-details confirmation FAIL with “This Quest has either been
dissolved, or has already begun.” Joining remains blocked; join/cancel physical acceptance OPEN.

The original native log was found in Downloads and copied under correction-1. Lines1530,1942,
1948,3675 independently confirm sequences2112,2762,2773,5482: key26117 (`0x6605`), in262,
out0, status20, records0, bcast1. Runtime label/PID37022 also match. The existing PPSSPP log is
retained; it does not contain a complete decoded body for these rejected native datagrams.
The previous missing-log/blocker note in Stage4D.1 is superseded.

Status20 is MHNet `Status::malformed_record`, not a PSP/game error code. A single-member success
roster is228 native body bytes: count1 + I18 + D20 + B188 + flag1; with prefix4/header30 it is262.
This establishes a matching producer shape, not a raw-payload decoding of the four log entries.

## Verified defect: repeat metadata, not a proved broadcast-body mismatch

Native constructor `100013BF0` selects constructor index20 (`0x6605`, kind2). Original native
repeat table `1004BE3FE + 20` contains5. Original PSP table `089B2AF4 + 20` also contains5;
PSP constructor `088B5AC8` selects the same row. These were read independently from the local
executable/RAM bytes; the saved Stage3D matrix agrees. Stage4D.1 incorrectly declared repeat0
and its synthetic fixtures reproduced that mistake. The codec therefore rejected original
repeat5 responses at the header check, before destination/body validation.

The native producer emits count followed by I/D/B/flag entries; PSP consumer `088B5968` reads
that exact grammar, using existing identity and minidata ABI conversions. The262-byte observed
shape is consistent with the poster-only list needed before joining. Corrected output is218 bytes
for this shape, with transaction/status/prefix retained and repeat5 unchanged.

`bcast1` in the native diagnostic comes from `entry.destination.broadcast` (native_owner.cpp),
not the inner header. Native reply handler `100013B78` obtains the sender with `10000D938`;
producer `100013BF0` selects explicit addressing through `10000E82C(1, recipient)`.
That helper copies the provided identity; selector0 alone chooses the broadcast sentinel.
Thus sendUDPALL/outer broadcast is compatible with an explicitly addressed application reply.
The log alone does not prove the runtime inner destination, and no broadcast exception was added.
A genuinely broadcast inner `6605/02` remains rejected.

## PSP details-confirmation failure path

Recovered PSP board state machine `09A8E288` requests member details through `08899E80`, then
checks completion in `09A8F420`. `08899E80` calls `088B3DE4` with callback `0889A828`.
The resident operation sends `6605/01` using `088B5898` and waits for its matching response;
`088B5968` decodes a successful `6605/02`, populates the member list and completes the operation.
The callback clears the pending bit and stores success/error. The board waits while busy;
on failure it displays the message selected by the token at `09B053DA` and returns failure.
The same token is used for missing room/zero owner validation. This explains how a missing roster
can reach the dissolved/begun-style failure path; it is not proof that the quest actually dissolved.
The localized resource string itself was not independently extracted in this correction.

CONFIRMED: incorrect repeat validation blocks the original producer's roster response; the four
runtime rejections corroborate the affected key/size/status. INFERRED: this missing response caused
the operator's specific displayed failure. Raw inner headers and callback state were not captured,
so physical retest must establish end-to-end closure and rule out a subsequent availability issue.
No quest-ID, room-state, password or availability checks were bypassed. Board title/poster discovery
already passed physically; further metadata transformations are not justified by current evidence.

## Correction, regression and delivery

Production change is one schema value (roster repeat0 →5), plus runtime version
`4D.1.1-quest-details-confirmation-1`. Existing destination, membership, uniqueness, sender presence,
length, transaction, routing, generation/incarnation/lifetime and consume-once permit checks remain.
Notification observer and hall production sources remain preserved.

Fixtures now use the original constructor repeat5 in both layouts, including a one-member roster.
They reject the former repeat0 and a broadcast inner destination. Native hook integration sends
one-member262-byte and two-member replies through sendUDPALL with explicit inner recipient,
checks converted bytes, and exercises normal/failing diagnostic writers. These are synthetic
producer-shaped fixtures, not claimed captured byte-for-byte payloads.

Verification: focused normal6/6; ASan+UBSan6/6; TSan transport/send/owner3/3; native host
ASan+UBSan1,593 checks plus51 probe-controller checks; ARM64 iOS -Werror build PASS.
Optional host real-loopback test skips with EPERM; scripted transport is verified. No new physical
result is claimed. Exact source/evidence/log hashes are in correction-1/verification.json.

The corrected IPA is a separate in-place-update artifact; previous IPAs and preparation reports
are preserved. Archive CRC/decompression and every entry/ZIP metadata compared; only the dylib
changed. Executable, plist,42 iPad patch ranges and15 observer hook sites remain identical/verified.
Full mandatory delivery report and six-step operator protocol are under correction-1. Existing
configuration remains compatible and needs no replacement. Same-team/application-identifier
whole-app re-signing is needed before an in-place install; no uninstall. Back up saves. Device
save access under a different signer is not guaranteed by the bundle identifier alone.

Next separately authorized physical session must confirm hall → post → correct PSP board title/
poster → details confirmation → PSP join/member agreement → cancel/rejoin → poster cancellation.
Do not depart into the quest. Gameplay20001/nativePTP/combat and four-member roster restrictions
remain in place. If details still fail, retain the existing diagnostic window for the single
request/reply and callback; do not broaden protocol forwarding or start a packet survey.
