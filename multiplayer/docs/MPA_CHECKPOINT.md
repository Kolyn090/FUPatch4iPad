# MPA research infrastructure checkpoint

> **Current disposition:** Stage4D.1.3 sustained quest membership physically PASSes only for
> iPad host / PSP member. Reverse roles, cancellation/rejoin and quest departure remain
> unaccepted by that session. MPA.5 live debugger development/acquisition is **SUSPENDED**;
> retain it as research evidence, not an active milestone. Earlier PENDING/no-IPA/readiness
> statements below are historical snapshots, superseded by
> [physical acceptance](STAGE4D1_3_PHYSICAL_ACCEPTANCE.md) and
> [suspension limits](MPA5_KNOWN_LIMITATIONS.md).


Completed through MPA.5 and MPA.5R.3. Working-tree checkpoint only: no commit or push.
Production networking is unchanged. Stage4D.1.2 is offline PASS / physical acceptance PENDING.
Generated game code, captured/private data and build artifacts remain Git-ignored under
`multiplayer/local/`; preserve those directories alongside the uncommitted source tooling.

## Reusable commands

Run from `/Users/kolynlin/Code/FUPatch4iPad`. These are resume commands, not commands rerun
while preparing this checkpoint. Preserve caches; do not use extraction/refresh switches unless needed.

| Capability | Command |
|---|---|
| MPA.1–2 atlas, context recovery, actual-codec replay | `python3 multiplayer/tools/mpa/run.py` |
| MPA.3 cached discovery/index | `bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa3/discover.py all` |
| MPA.4 cached cross-ISA comparison | `bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa4/compare.py` |
| MPA.5 offline acquisition plan only | `bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5/acquire.py --recipe hall-entry-presence --output multiplayer/local/mpa5/acceptance-plan` |
| MPA.5R.3 cached executable references + codec replay | `bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5r/reference.py --replay` |
| MPA.5R.2 explicit private probe rebuild/calibration, only if necessary | `sh multiplayer/local/mpa5r/run.sh` |

The MPA.5 output must be a new directory. No command here authorizes live acquisition.
The prepared `mpa3/venv` and launcher reuse ModKit0.2.0. Preserve activation/copied-license
setup corrections documented in `tools/mpa3/DEPENDENCIES.md`. Missing caches can trigger work
in MPA.3; inspect availability before resuming. Ordinary atlas replay omits executable references
unless explicitly selected; use the MPA.5R.3 command to retain them.

## Saved results and limitations

- MPA.1–2: all38 matrix rows accounted for, actual production codec replay, bulk context
  reconstruction, explicit ambiguous/unavailable context and reconciled origin/category counts.
  Current `local/mpa2/replay.json`:1924 captured observations,1434 unique;517 recovered contexts,
  493 successful captured translations. Missing historical context is not invented.
- MPA.3:298 cached overlays,32 IDs/38 rows,23 X subtype candidates; eight focused tests PASS.
  Executable identities and module provenance remain pinned. Candidates are not enabled codecs.
- MPA.4:166 normalized functions,108 comparisons; four calibration probes and ten focused tests
  PASS.93 comparisons remain partial/unresolved. Cached-C normalization is conservative, not
  complete instruction semantics; equal sizes never establish compatibility.
- MPA.5:five bounded operator-prepared recipes; nine mocked/offline tests PASS. US profile gates
  are verified; EU navigation is not transplanted. No live experiment performed.
- MPA.5R.1 established the dependency gate. MPA.5R.2 acquired exact MIT recompiler pin
  `015d25901eeef36e69be55b8cad6cf75b27e0d3d` in `local/mpa5r/psprecomp` and executed generated
  I/D/B appenders with original guest memcpy:27 calibration cases PASS, preserved unchanged.
- MPA.5R.3:18 reference cases (14 controlled +4 reconstructed captured B inputs),36 deterministic
  executions. Four B variants match402 existing observations.13 synthetic roster envelopes:
  11 translations,2 retained structural rejections. Six focused tests +two existing integration
  checks PASS. Captures, original16 synthetic fixtures and reference envelopes are counted separately.

Exact evidence: `local/mpa3/verification.json`, `local/mpa4/verification.json`, MPA.5 documentation,
`local/mpa5r/EXECUTION.md`, `local/mpa5r/references/verification.json`, `reference-corpus.json`,
`capture-comparison.json` and `dependencies.json`. No verification was repeated for this checkpoint.

The executable oracle covers bounded controlled objects, not game-state transitions, roster
settlement, iOS equivalence or quest departure. Cached contiguous function ownership remains an
assumption. Room writer has9 cached direct dependencies; hunter resend paths17/19; central X24
with absent resident-range target09C279F0; quest constructor closures10–22. Larger functions remain
unexecuted until builder/global/participant/transaction initialization is verified. No invented
transport state or GPL host integration. No full-game build or additional dependency installation.

## Existing Stage4D.1.2 physical acceptance package

Use the already prepared archive; no rebuild or new archive validation was performed here:

`/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4d1/MHFU_mhnet_stage4d1_2_hunter_quest_state_update_uuid_ipad.ipa`

Runtime `4D.1.2-hunter-quest-state-1`; bundle `local.fupatch.mhfu.mhnet`; display MHFU MHNet.
Recorded size813,177,836 bytes; SHA-256
`2a1aee87f216a39f7d5ae46e56a94f04d079344f88cefab93f309318b4f2a33f`.
Existing compatible configuration needs no replacement; local path
`/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4d1/mhnet.json`, device destination
`Documents/MHNetConfig/mhnet.json`. Observer and gathering hall behavior retained.

Unsigned preparation: authorized operator signing and in-place installation are separate actions.
Do not uninstall; compatible signing identity/entitlements are required for save access, which
is not promised under a different signer. Full delivery record and detailed session protocol:
`local/stage4d1/state-sync-1/IPA_DELIVERY_REPORT.md` and `OPERATOR_PROTOCOL.md`.

One two-hunter session, same LAN/hall, no pause/backgrounding:

1. Confirm mutual hall presence, names, equipment/appearance and movement; record both status panels.
2. Post on iPad; confirm updated poster status on PSP.
3. Verify exact PSP board title/poster and successful details confirmation.
4. Join on PSP; check its status on iPad and compare both member lists and ordering. Observe
   continued presence/movement for at least30 seconds.
5. Cancel PSP membership, verify both panels/lists, rejoin and repeat the30-second presence check.
6. Cancel posting on iPad; verify board removal, settled membership, ordinary statuses and hall movement.

Record each outcome separately. Stop at the first failure, retain native/PPSSPP logs, hunter JSONL
and outgoing fidelity binary, and record step/time/runtime. Do not depart into the quest, enable
20001/PTP, suppress notifications or automatically start another diagnostic session.

## If acceptance fails

Use existing MPA.2 corpus decoding/context manifests to group failures by structure, identity or
policy; a missing context remains unavailable. Text logs/JSONL are supporting evidence, not
implicitly replayable packets. Bind new evidence to its exact session/PID before association.
Compare relevant I/D/B bytes with MPA.5R.3 references (copy correctness is not state correctness).
Use MPA.3 atlas addresses and MPA.4 comparisons to locate the relevant known producer/consumer
and unresolved differences without another broad survey. Distinguish game-owned hunter state
and membership from transport roster/lifetime credit using the Stage4D.1.2 evidence model.
If existing data cannot explain the failure, select one bounded MPA.5 recipe matching the failing
step for a separately authorized capture; do not guess missing identities or globals. The tools
do not automatically prove UI/member-list settlement or watchdog/anti-replay correctness.
