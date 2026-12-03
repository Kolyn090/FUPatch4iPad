# Stage 4C.3C — Final Independent Physical Acceptance

## Disposition and authority

**PASS — All mandatory Stage 4C.3C physical acceptance requirements are satisfied.**
The original receive-fidelity blocker is closed. **Another physical experiment is unnecessary
for Stage 4C.3C.** Stage 4C.3D is ready for separately authorized architecture planning;
bidirectional lobby transport remains unimplemented and is not authorized by this acceptance.

This closeout records the completed independent acceptance report in the current session.
It is not a new technical review. No checker execution, implementation test matrix, build or
physical experiment was repeated during archival/documentation closeout. The earlier report
is the authoritative acceptance evidence; the tables below transcribe its accepted findings.

## Source, artifacts and session provenance

Accepted branch: `experimental/ppsspp-multiplayer`.
Source: `60efa41d2ecaf327ba823d655846b03f49815500`,
`feat(multiplayer): add accepted native receive fidelity diagnostic`.
Parent: `bbedf711b956b1ac503fbd959b017b0496aaed1d`.
The independent review verified a clean index/tree and all 24 documented implementation hashes.

| Artifact | Bytes | SHA-256 |
|---|---:|---|
| `MHFU_mhnet_receive_fidelity_uuid_ipad.ipa` | 813151380 | `786fdbdf9e51c716e4d6caa38fd8ab48cc8107b2a7a1dd2543a642de9fbad609` |
| Embedded and standalone `libmhnet_native.dylib` | 393688 | `783716bc73a873bd5a873063b31e815e1349915fa7bd35f779940485a1c3eb56` |
| `mhnet_receive_fidelity_check` | 62168 | `b3ce07c64b3aedbd3d8dbb1237d4c4e4790c18dd2d1beae63e3fc720edd467b2` |

The independent review compared all 14,205 IPA members: only the MHNet dylib changed from the
previous receive-only IPA. Executable and Info.plist were byte-identical; all 42 production
patch ranges matched `ipad-air-m2`. Preparation identity: bundle `local.fupatch.mhfu.mhnet`,
display name `MHFU MHNet`, UUID `CCC8302E-3FAC-5C3F-A2BE-E23DD4ED324A`.
Diagnostic version: `4C.3C-fidelity-1`. Preparation records and checker build provenance matched.
Unsigned preparation hashes do not attest the installed/re-signed app.

## Evidence inventory and separate archives

Paths below are relative to `multiplayer/local/stage4c3c/` and are Git-ignored.
Original filenames and source files are preserved. SHA-256 values are full-file hashes.

Supplemental archive: `fidelity/evidence/20261203T050033Z-pid36127/`.

| File | Bytes | Lines | SHA-256 |
|---|---:|---:|---|
| `mhnet-rxfidelity-20261203T050146Z-36127.bin` | 950 | — | `1c586ca67d34f24497c4895421051be694d755483807c318b547a4429ec7c2d1` |
| `mhnet-native-20261203T050033Z-36127.log` | 171373 | 1740 | `f3d9309d20f68fb4a09c12fa53a0317af26a0ce4fd6751c215b348aa0242d434` |
| `ppsspp-mhnet-fidelity-20261203-000002.txt` | 3137765 | 29200 | `8d63d65fc79ba5af559e2c1a0624ec5855e8455056c68851f1b898da1a6b234c` |

Original December 2 archive: `evidence/20261202T214703Z-pid35859/`.

| File | Bytes | Lines | SHA-256 |
|---|---:|---:|---|
| `mhnet-native-20261202T214703Z-35859.log` | 118061 | 1194 | `b65a3334fa15378b756778ffd2aa12e3789d95eed701d2370de67e6538a27325` |
| `ppsspp-mhnet-receive-only-20261202-164652.txt` | 1140215 | 10693 | `5c67bd1f4dc118f2e329840a5cc9fa4fee71b20519d7c129f6ade4e169ba25e5` |

The original native hash was verified in the independent session review. The original PPSSPP
hash above was calculated during archival; a separately supplied previously accepted hash was
not available, so it is not represented as a match against such a manifest. Its original bytes
and archival copy match. The original run's accepted findings remain 223 sender submissions,
215 native deliveries, six barrier discards, receive-only isolation and graceful settlement.
Only physical caller-output fidelity remained blocking; the supplemental observation closes it.

Each archive retains its own preparation report, protocol, prepared configuration and dylib audit.
The supplemental archive also retains build/compiler/SDK records, the checker execution record,
a session-report closeout transcription and operator/signing notes. Prepared configurations are
not independently retrieved device configuration files. No signed IPA hash, installed-binary
measurement, separately retrieved deployed configuration, device/OS note or screen recording
was available in the reviewed inventory; these items were not reconstructed or substituted.
Raw evidence and proprietary IPA/dylib artifacts remain excluded from Git.

## Accepted canonical checker execution

This is the exact execution recorded by the independent review, not a closeout rerun:

```sh
/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4c3c/fidelity/checker-build/mhnet_receive_fidelity_check /Users/kolynlin/Downloads/mhnet-rxfidelity-20261203T050146Z-36127.bin
```

Standard output:

```text
format=1 observation=1 membership=1 generation=1 epoch=1 revision=4
original=186 translated=222 returned=222 capacity=5120 port=10000 source_mapping=registry sender=66383363363037653162623700000000
registry[0]=024d48000001@192.168.1.181 local
registry[1]=f83c607e1bb7@192.168.1.215
PASS: full codec and actual caller outputs
```

Standard error: empty. Exit status: **0**. Default full-evidence mode; no `--allow-truncated`.
Checker SHA-256 is recorded in the artifact table. Source/build provenance was accepted without
rebuilding the executable.

## Complete physical fidelity observation

Magic `MHNRXF01`, format 1, 320-byte header, exact total 950 bytes. Independently computed
integrity checksum and stored checksum both `0xf667791f4a104685`; reserved fields were zero.
The checksum detects corruption, not authenticity.

The original 186-byte datagram contains one supported broadcast `0x6101` minidata record,
family/kind `02/10`, repeat 5, record sequence 203, status 0 and 160-byte PSP minidata.
Sequence prefix `00002043` is preserved; broadcast MAC FF×6 maps to the native broadcast alias.
The admitted source is `f8:3c:60:7e:1b:b7`; source, destination, queue-entry and actual returned
logical ports are all 10000. Experimental hall translation is enabled.

The checker reconstructs the two-peer registry and runs the accepted codec and routing checks.
The reviewer also independently applied the accepted specific `0x6101` transformation:
**offline translation = runtime translation = actual recorded caller payload**, all 222 bytes.
The actual return is 222, recorded caller capacity 5120, with no truncation. Full 16-byte actual
sender alias is ASCII `f83c607e1bb7` plus four NULs:
`66383363363037653162623700000000`.
Actual caller outputs were recorded directly; expected outputs were not substituted for them.

Original payload SHA-256: `5c7f43b9ced1ea2a0bfe416db572ff49807faa9c8f971a0e1f61ba8b255c7386`.
Runtime and actual caller payload SHA-256:
`60f2dfa67d3d11dfff27f31eff3491da38a626ae652358e836801ab53ea050f4`.

The registry contains distinct local `02:4d:48:00:00:01` → `192.168.1.181` and remote
`f8:3c:60:7e:1b:b7` → `192.168.1.215`. Core membership is 1. Admission and delivery
ReceiveToken are both generation 1 / epoch 1 / revision 4. Original and delivered PeerTicket
both contain generation 1, incarnation 1 and the same admitted source MAC. Selection popped
baseline is 0; delivered ordinal is exactly 1. Selection/delivery eviction and flush counters
are all zero and below forbidden maxima. These are the accepted candidate/next-pop proof,
not payload-equality-based packet identity.

Binary activation/selection/output-observation timestamps are 5735914355 / 5735914441 /
5735914445 ms: **86 ms to selection, authoritative 90 ms activation-to-observation**, within
30 seconds. This is distinct from **71.172 ms sampled readiness-to-file-completion** in the
native log. Readiness is sampled after activation; the logger and recorder use different
monotonic clock sources. Do not equate or subtract their absolute timestamps.

## Native accounting, completion and settlement

PID 36127 loads `4C.3C-fidelity-1`; installation status 0, hooks 37. Effective receive-only
mode, ordinary capture disabled, lnprobe disabled and MHNet/no-GameKit selection are logged.
Generation 1 reaches roster 2; group-selection-to-matched snapshot latency is 100.217 ms.
First activation succeeds: attempts 1, activated 1, failed 0, restarts 0; 11 barrier socket
calls, nine raw discards, zero staged discards. Active token matches the binary (1/1/4).

Line 57 posts `lobby.fidelity "complete; private binary evidence"` after successful writer
write/close. PID, filename timing, context and first admission/delivery sequence correlate the
record. Retrieved complete binary plus checker PASS establish successful writing beyond merely
in-memory acquisition or file existence.

| Final cumulative metric | Value |
|---|---:|
| Consumed lobby bridge outcomes / admissions / native deliveries | 326 / 326 / 326 |
| Native owner receive rejections | 0 |
| Truncations / stale / ref-zero discards | 0 / 0 / 0 |
| Lifetime flushes / closed flushes | 0 / 0 |
| Empty receive polls | 2000 |
| Outbound dry-run dequeued / translated / rejected | 2416 / 381 / 2035 |
| Outbound stale-generation / stale-peer / flushed | 0 / 0 / 0 |
| Graceful / forced / uncertain / lost | 1 / 0 / 0 / 0 |
| Local closes / terminal results | 1 / 1 |

Counters are cumulative, not intervals; repeated snapshots are not summed. Rate-limited
`lobby.out` records cannot substitute for cumulative totals. Split owner/Adapter records are
not a global transaction. The accepted accounting identities remain applicable; no mandatory
accounting violation was demonstrated. Final outstanding obligations, active/pending owner,
readiness, bridge and data plane are cleared. Diagnostics span loading through settled background
state, not process termination; exact close latency is not measured by the final snapshot.

## PPSSPP reconciliation and operator procedure

PPSSPP 1.20.4, PRO TCP 27312, expected MAC/IP identities, product ULUS10391, group MHP2Q000.
Exactly 337 explicit successful endpoint-send records target `192.168.1.181:10000`:
68 × 24 bytes, 103 × 74 bytes, 166 × 186 bytes. Every record uses socket label `1:10000`,
marker B; no exact duplicate send-log or timestamp/size records. Generic broadcast API calls
are excluded. All counted sends lie inside the single native membership interval.

| Event | PPSSPP time | Line |
|---|---|---:|
| Native join | 01:44:630 | 6069 |
| First successful endpoint send | 01:44:664 | 6075 |
| Last successful endpoint send | 02:53:330 | 17709 |
| Native departure | 02:53:356 | 17717 |
| PRO shutdown complete | 05:51:990 | 29197 |
| Leaving main | — | 29200 |

Membership lasted 68.726 seconds. The operator reported signing/installing the audited IPA,
transferring configuration, entering PSP Hall 01 first then native room 24000, intentionally
allowing approximately 30 seconds, no visible PSP hunter on iPad, normal native departure and
subsequent normal PPSSPP exit. Actual observation completed after 90 ms; total membership is
not the acquisition deadline. Both logs corroborate identity/membership/departure without
assuming synchronized device monotonic clocks. No extra experiment is required.

## Final acceptance matrix

| Requirement | Canonical reference | Accepted evidence | Status | Limitation |
|---|---|---|---|---|
| Lifecycle prerequisite gate | [Architecture §9.7](STAGE4C3A_NATIVE_LOBBY_UDP_ARCHITECTURE.md#97-mandatory-acceptance-gate-before-any-live-udp-4c3c) | Previously accepted lifecycle closeout | PASS | Historical acceptance retained |
| Physical supported-packet delivery | [Architecture §9.8](STAGE4C3A_NATIVE_LOBBY_UDP_ARCHITECTURE.md#98-receive-only-stage-4c3c-criteria-and-handshake-caveat) | Natural original 0x6101 and actual caller bytes | PASS | Representative observation |
| Correct bytes, length, alias, port | Architecture §9.6–9.8; [fidelity comparison](STAGE4C3C2_RECEIVE_FIDELITY.md#evidence-format-and-offline-comparison) | Full-mode checker and independent byte comparison | PASS | Installed bytes not independently attested |
| Identity/lifetime correlation | Architecture §9.4; [synchronization](STAGE4C3C1A_UDP_LIFETIME_SYNC.md#lifetime-and-packet-guarantee) | Registry, original tickets, tokens, next-pop and counters | PASS | Registry mapping is not raw socket capture |
| Acquisition deadline | Fidelity configuration/architecture; archived protocol §3–4 | 90 ms activation-to-observation | PASS | Longer total session |
| Receive disposition accounting | Architecture §9.8; [accounting identities](STAGE4C3C1B_RECEIVE_ACCOUNTING.md#authoritative-accounting-identities) | Original accepted 215 deliveries; supplemental 326 admissions/deliveries, terminal counters | PASS | No wire-level conservation claim |
| Receive-only isolation | [Send restriction](STAGE4C3C_RECEIVE_ONLY.md#udp-send-restriction); architecture §9.8 | Accepted enforcement plus effective mode/dry-run diagnostics | PASS | No independent passive wire capture |
| Graceful settlement | Architecture §9.5; synchronization settlement | Native terminal state and PPSSPP departure | PASS | Settlement, not process termination |
| Evidence write completion | Fidelity storage; archived protocol §4–5 | Completion post, full binary and checker exit 0 | PASS | Integrity is not authenticity |
| Mutual visibility/gameplay | Architecture §9.8 | Outside mandatory acceptance | NOT APPLICABLE | Not established |

## Non-blocking limitations and next boundary

No blocking findings remain. Preserve all of the following:

- Unsigned local artifact provenance does not establish installed/re-signed binary identity.
- Running bundle identifier differed from preparation identifier; installation and configuration
  deployment were operator-reported, not independently measured installed bytes/configuration.
- Recorded source IPv4 values are registry mappings, not independently captured raw socket endpoints.
- No independent passive wire capture established zero outbound UDP transmissions. Accepted
  receive-only enforcement plus runtime diagnostics support isolation within this stage's criteria.
- Representative physical codec coverage is not exhaustive physical coverage.
- Zero native owner rejection does not imply zero physical transport rejection.
- `337 − 326 − 9 = 2` is not a measured packet-loss count. Barrier discards cover both endpoints;
  device observation scopes differ. No particular datagram is assigned to those discards.
- Mutual hunter visibility and gameplay were outside acceptance scope.
- Native diagnostics establish graceful settlement, not process termination.

None was classified as blocking by the independent reviewer. The original physical fidelity
blocker is closed; another physical experiment is unnecessary for Stage 4C.3C. Stage 4C.3D is
ready only for separately authorized architecture planning. Bidirectional transport remains
unimplemented; this record authorizes no transmission or implementation.

## Closeout checkpoint scope

Proposed documentation-only commit: `docs(multiplayer): record Stage 4C.3C physical acceptance`.
Scope: this record plus STAGE4C3C2_RECEIVE_FIDELITY.md, STAGE4C3C_RECEIVE_ONLY.md, ROADMAP.md and
../../docs/PROJECT_HANDOFF.md. Evidence stays ignored. No staging, commit, push or branch change
is part of closeout. Baseline source HEAD remains 60efa41d2ecaf327ba823d655846b03f49815500.
