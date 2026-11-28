# Stage 4B.4.3 — runtime-driven lobby schema research

**Current checkpoint:** Stage 4B.4.2 actual receive-only capture is complete (user-executed, logs re-verified offline). Stage 4B.4.3 offline schema research for the three observed message keys is complete within the limits below. No translation was implemented or enabled. The 21 unsupported lobby rows remain unsupported.

Evidence labels follow the [multiplayer README](../README.md#evidence-conventions-and-limits): **CONFIRMED** is static binary evidence; **VERIFIED** is independently observed runtime evidence; **INFERRED** is an evidence-supported interpretation; **UNKNOWN** is insufficient evidence. This report additionally uses **HYPOTHESIS** for a plausible reading that the evidence does not yet support well enough to rely on.

Raw payload bytes stay in the ignored local corpus (`multiplayer/local/stage4b43/corpus/`). This document records structure, lengths, offsets, header metadata and hashes only.

## Inherited work and what this stage completed

| Item | Inherited state (previous session) | This stage |
|---|---|---|
| `multiplayer/tools/extract_pdp_corpus.py` | Untracked, undocumented extractor. Refuses unignored output and differing overwrites | Reviewed, not re-run. The existing corpus validates against the original log byte for byte |
| `local/stage4b43/corpus/` | 16 `.bin` files plus `corpus.json`, sources pinned by SHA-256 | Every byte, length, order and timestamp re-verified against `~/Desktop/mhnet-pdp-capture.txt` |
| `local/stage4b43/implementation-before.json` | SHA-256 of 52 implementation/test files, taken before planned work | All 52 still match. Neither session changed any implementation |
| `local/stage4b43/{psp,native}-focus.txt(.asm)`, `CaptureNativeFocus.java` | Headless Ghidra 12.2 decompilation of minidata/descriptor helpers, game-level senders and dispatch, run read-only against the existing Stage 3A/3C projects | Reused. No new Ghidra run was needed |
| `local/stage4b43/6101/capture-metadata.json`, `6402/observations.json`, `6402/native-{producer,helpers}.asm` | Per-packet field extraction and native disassembly of the game-level 0x6402 producer `0x1002293A0` | Reused and extended: the jump table was decoded and compared with the PSP switch |
| Stage 3D exports `local/stage3d/lobby-{psp,native}{,-receivers}.txt` | Constructor and receiver decompilation for all 38 rows | Reused for rows 2, 8 and 10 |
| Documentation | None for 4B.4.2/4B.4.3 | This report, plus checkpoint updates listed in [changed files](#changed-files) |

New local artifacts (ignored): `local/stage4b43/verify_corpus.py` and its output `corpus-validation.txt`.

## Stage 4B.4.2 capture verification

**VERIFIED against the original logs.** `mhnet-pdp-capture.txt` (16,883 B, SHA-256 `9dd3a3e5…ba24270`) and `ppsspp-pdp-debug.txt` (1,903,637 B, SHA-256 `013ecdc4…d0333af`) both equal the source hashes pinned in `corpus.json`.

| Supplied result | Log evidence |
|---|---|
| Direct P2P, no relay | PPSSPP: `server 127.0.0.1 is in custom list without relay, using data mode AdhocDataMode::P2P` |
| Port offset 0 | MHNet configuration `pdp_port_offset=0`. PPSSPP `sceNetAdhocPdpCreate(f8:3c:60:7e:1b:b7, 10000, 8192, 0)`, and the observed physical source port is 10000 |
| ULUS10391 / MHP2Q023 | MHNet configuration and scan. PPSSPP server `joined ULUS10391 group MHP2Q023` |
| Endpoints 127.0.0.1:10000 → 127.0.0.2:10000 | Every packet line has `source=127.0.0.1:10000 destination=127.0.0.2:10000` |
| First datagram 106 ms after backend join | Backend joined at 4430755603 ms, packet 1 at 4430755709 ms (MHNet monotonic clock) |
| 16 accepted, 1880 bytes, zero rejected/incomplete/truncated/oversized | `pdp close reason=capture_budget ... packets=16 captured_bytes=1880 accepted=16 rejected=0 incomplete=0 oversized=0` |
| Expected remote identity | Every packet `resolution=ok remote_mac=f83c607e1bb7`. The roster held exactly the local probe and the PPSSPP peer |
| TCP and UDP closure, status OK | UDP opened/close calls/confirmed 1/1/1; TCP `cleanup complete opened=1 close_calls=1 confirmed_closes=1`; summary `status=ok errno=0` |
| PPSSPP 1.20.4 | Not printed in the debug log. Remains user-reported |

The PPSSPP log shows 52 broadcast `sceNetAdhocPdpSend` calls between the MHNet join and leave events. The first 16 have the length sequence 186, 186, 24, 74, 186, 24, 186, 74, 186, 74, 186, 186, 24, 74, 186, 24, identical to the 16 captured datagrams. Capture stopped at the configured 16-packet budget. PPSSPP and MHNet timestamps are separate clock domains and are not combined.

Over the whole PPSSPP log, game broadcasts on port 10000 have lengths 186 (581), 74 (361), 24 (238), 206 (2) and 810 (1). The 206 and 810 sends happen before MHNet joined and were not captured.

## Packet corpus integrity

All 16 records match: raw bytes equal the logged `raw_hex`, the `.bin` files and the `corpus.json` SHA-256, with contiguous order and nondecreasing timestamps. Every record is `raw_complete=1 os_truncated=0 oversized_lobby=0 membership_boundary=0 generation=1 connection=1`.

| Key | Count | Length | Packets | Distinct payloads | Inspector outcome |
|---|---:|---:|---|---|---|
| 0x6101 | 8 | 186 | 1, 2, 5, 7, 9, 11, 12, 15 | 2: {1, 2, 5, 7, 9} and {11, 12, 15} | `unsupported_schema` at offset 4 (expected; row 8 not allowlisted) |
| 0x6402 | 4 | 74 | 4, 8, 10, 14 | 4 (all unique) | `unsupported_schema` at offset 4 (expected; row 10 not allowlisted) |
| 0x6003 | 4 | 24 | 3, 6, 13, 16 | 2: {3, 6} and {13, 16} | `ok`, 1 record, offset 24 (supported HEADER_ONLY row 2) |

The distribution matches the expected 8/4/4. Within each key, the body bytes are identical across all captured packets. The only bytes that differ are the sequence prefix (datagram offsets 2–3) and the header transaction low byte (datagram offset 11).

## Runtime framing findings

**VERIFIED framing.** Each datagram is a BE32 sequence prefix plus exactly one PSP lobby record with a 20-byte header. This matches [LOBBY_TRANSLATION.md](../analysis/protocol/LOBBY_TRANSLATION.md#fixed-header) and the extractor's PSP boundary rule (`BE16 body length == datagram length − 24`).

| Header field (record offset) | 0x6101 | 0x6402 | 0x6003 | [Matrix](../analysis/protocol/LOBBY_MESSAGE_MATRIX.md) prediction |
|---|---|---|---|---|
| family / kind (0, 1) | 2 / 0x10 | 1 / 0x10 | 2 / 0x10 | Row 8: 2, row 10: 1, row 2: 2. All kind 0x10 |
| body length (4) | 162 | 50 | 0 | B; D+X; ∅ |
| status (8) | 0 | 0 | 0 | — |
| destination MAC (10) | `ff…ff` | `ff…ff` | `ff…ff` | Broadcast producers |
| repeat byte (16) | 5 | 0 | 2 | Row 8: 5, row 10: 0, row 2: 2 |
| unassigned byte (17) | 0 | 0 | 0 | Opaque |
| sentinel (18) | FF FF | FF FF | FF FF | FF FF |

These runtime behaviours were observed and agree with the static model:

- **INFERRED: shared transaction counter.** In capture order, the values are 0x161 (6101), 0x162 (6003), 0x163/0x164/0x165 (6402), 0x166 (6101), 0x167 (6003), 0x168 (6402). One counter is incremented per constructed record across all three keys. Retransmissions keep their transaction value.
- **INFERRED: sequence prefix is a byte offset.** The sequenced records use 14535 → 14721 (+186) → 14745 (+24) → 14931 (+186), so each step adds the previous record length plus 4. This matches the native static description in [SERIALIZATION.md](../analysis/ios/SERIALIZATION.md) and the existing "preserve, do not renumber" policy.
- **VERIFIED: repeat byte as retransmission count.** 0x6101 (repeat 5) was transmitted exactly 5 times with identical bytes, 252–272 ms apart. 0x6003 (repeat 2) was transmitted twice, 250–271 ms apart. This is consistent with the 250000 µs resubmission threshold already documented natively. The second 0x6101 batch has only 3 packets because the capture budget ended.
- **VERIFIED: 0x6402 is unsequenced.** It uses prefix 0 and repeat 0, and each send carries a new transaction, 665–668 ms apart. Statically, both producers (PSP `0x088AE598` → `0x088B012C`, native `0x10000D1A8` → `0x1002186F8` with port 10000 and the sentinel) send directly instead of through the repeat queue.
- **INFERRED: periodic refresh.** New 0x6101 and 0x6003 batches recur about 2.0 s apart (2061 ms and 2020 ms). Both PSP `0x0889D0E0`/`0x0889D6EC` and native `0x10022DA98`/`0x1002292F4` reset a 0x3C countdown after sending minidata. The exact tick rate is UNKNOWN.

## 0x6101 (row 8) — participant minidata broadcast

**PSP/native field correspondence**

| Layer | PSP (MIPS) | Native (ARM64) | Evidence / status |
|---|---|---|---|
| Body grammar | `B = BE16(n) + n bytes` | Same | CONFIRMED (matrix). VERIFIED PSP n = 160 |
| Encoder | `0x088B02C8`: n from object+0xA0 | `0x10000E928`: n from object+0xBA | CONFIRMED |
| Decoder cap | `0x088B0370`: store n at +0xA0, copy min(n, 0xA0) | `0x10000EA9C`: store n at +0xBA, copy min(n, 0xBA) | CONFIRMED |
| Minidata object | 0xA4 bytes: 0xA0 data + u16 size + 2 | 0xBE bytes: 0xBA data + u16 size + 2 | CONFIRMED (copy sizes 0xA4 at `0x088B0C8C`, 0xBE at `0x10000F6D8`/`0x10000E118`) |
| Observed size field | n = 0xA0 (full capacity) | Not observed | VERIFIED PSP. Native runtime value UNKNOWN |
| Constructor | `0x088B158C`: broadcast destination, index 8, append B | `0x10000FE7C`: same sequence | CONFIRMED |
| Sender path | `0x0889D0E0` finds own record (6-byte MAC compare, stride 200), copies caller bytes to record+0x20, calls `0x088B0C8C` | `0x10022DA98` (`sendMiniData`, `lobby_net.cpp`) finds own record (16-byte compare, stride 0x130), copies caller bytes to record+0x28, calls `0x10000F6D8` | CONFIRMED |
| Caller size limit | No check visible in `0x0889D0E0` | Asserts `miniDataSize <= CNET_SIZE_USER_MINIDATA - LOBBY_NET_MINIDATA`, compiled as size ≤ 0x82 (130) | CONFIRMED native. PSP limit UNKNOWN |
| Lobby participant record | 8-byte identity @0, descriptor @8, minidata @0x20; stride 0xC8 (4 entries) | 16-byte identity @0, descriptor @0x10, minidata @0x28; stride 0x130 (4 entries) | CONFIRMED (`0x088AFA2C`/`0x088AF7E0`; `0x10000E118`, self record `0x1007558CC`/`+0x10`/`+0x28`) |
| Receiver | `0x088AF75C`: decode into zeroed object, take 8-byte sender identity, store in matching entry, then deliver as event 0x12 via `0x088B1668` unless lobby state is 2 | `0x10000E118`: same with 16-byte identity, delivery via `0x10000FF00` unless state is 2 | CONFIRMED |
| Endianness | Length prefix BE16. Object interior is whatever the game wrote | Same | Length CONFIRMED. Interior UNKNOWN |

**Payload observations (VERIFIED, without semantics).** Both PSP batches carry identical 160-byte minidata. Most bytes are zero. There is a structured region at the start and isolated nonzero bytes, including two (offsets 0x8C and 0x9F) beyond the native 0x82 game-data limit. A 6-byte run at 0x6E–0x73 shares its last three bytes with the PPSSPP peer MAC. **HYPOTHESIS:** this may be an identity-derived field. It is not proven: a coincidental match is possible, and no static writer has been traced.

**Interpretation (INFERRED).** Both games keep game-owned minidata at the start of the object, at most 0x82 bytes natively, followed by a lobby-owned region. The native assertion names both parts. The lobby-owned region is 0xA0 − 0x82 = 30 bytes on PSP if the PSP game limit is also 0x82, and 0xBA − 0x82 = 56 bytes natively. Who writes that region, and with what layout, is UNKNOWN.

## 0x6402 (row 10) — descriptor plus game-message block

**Outer body (CONFIRMED static, VERIFIED PSP runtime).** `D + X`: BE16(18) + 18-byte descriptor, then BE16(28) + 28-byte X block. Total 50 bytes.

| Component | PSP | Native | Status |
|---|---|---|---|
| D source | Self descriptor at `0x09A289C4`, appended by `0x088B0284` from object+0x12 | Self descriptor at `0x1007558DC`, appended by `0x10000E8AC` from object+0x12 | CONFIRMED |
| D cap / receiver | `0x088B0324`, cap 0x12 | `0x10000EA2C`, cap 0x12 | CONFIRMED: identical 18-byte container |
| D content | Observed 18 bytes, identical in all four packets | Not observed | Semantics UNKNOWN. The PSP writer is the init path `0x088B0B14`, which copies 0x16 bytes from its argument |
| X cap / receiver | `0x088AE610`: X length into `0x09A2A2B8`, copy ≤0x300 into `0x09A29FB8`, sender identity (8), event 9 | `0x10000D214`: same with 16-byte sender identity, ≤0x300, event 9 | CONFIRMED |
| X producer | `0x0889D8A8(state, destMAC\|0, type, args)`; broadcast via `0x088B099C` → `0x088AE598`, unicast via `0x088B09D0` (row 12, 0x6404) | `0x1002293A0(state, destPeer\|0, type, args)`; broadcast via `0x10000D05C` → `0x10000D1A8`, unicast via `0x10000D088` | CONFIRMED |
| Producer gating | Returns when state +0x12D5 ∈ {0, 1, 5} | Returns when state +0x187C ∈ {0, 1, 5} (mask 0x23) | CONFIRMED equivalent |

**X block header**

| Offset | PSP | Native | Conversion |
|---|---|---|---|
| 0 | u32 type, host LE | u32 type, host LE | Copy |
| 4 | destination MAC[6]; FF×6 for broadcast | destination peer[16]; broadcast = twelve-X sentinel at `0x1005C7950` | Identity/alias conversion, same policy as the fixed header |
| 10 | 2 bytes, never written (stack contents; observed 00 00) | — | Drop / synthesize |
| 12 / 20 | Type-specific payload | Type-specific payload | Per-type |
| length | u16 at block+0x300 | u16 at block+0x300 | Native = PSP + 8 for matching types |

**Type table (CONFIRMED by decoding the native jump table at `0x100229804` and comparing it with the PSP switch in `0x0889D8A8`).**

| Type(s) | PSP payload → X length | Native payload → X length | Correspondence |
|---|---|---|---|
| 1, 3 | 3 × u32 → 0x18 | 3 × u32 → 0x20 | Equal payload (+8 header) |
| 4 | u32 → 0x10 | u32 → 0x18 | Equal |
| 6, 7 | u32 from game obj+0x5CA → 0x10 | 2 × u16 from obj+0x6E6/+0x6E8 → 0x18 | Equal size, different source fields; equivalence INFERRED only |
| 8 | 2 × u32 → 0x14 | 2 × u16 + u32 → 0x1C | Equal size |
| **9, 10, 15** | 3 × u32 + 2 × u8 (14 B, 2 unwritten) → **0x1C** | 16 bytes copied from caller → **0x24** | **Equal 16-byte slot; type 10 VERIFIED at runtime** |
| 11, 12, 13 | u16 → 0x0E | u16 → 0x16 | Equal |
| 14 | none → 0x0D | none (default 0x15) → 0x15 | Equal |
| 17 | 16 bytes from obj+0x5DC → 0x1C | 16 bytes from obj+0x700 → 0x24 | Equal size |
| 18 | 0x94 composite record | 0x9C composite record | Equal size (+8). Internal fields differ (PSP 18-byte copy vs native 16 + u16) |
| 0, 2, 16 | 8 + 0x2E0 (or 0x218 for index 5) → 0x2FC | 0x2DC (or 0x1C0) + 2 × u32 trailer → 0x300 | **Different layout and sizes** |
| 5 | caller-sized copy → 0x2FC | caller-sized copy → 0x2FC | Variable; unresolved |
| 19, 22 | not handled by the PSP switch | 0x81-byte copy → 0x95; 16-byte identity roster → 0x56 | **Native-only** |
| 20, 21 | not handled by the PSP switch | default → 0x15 | Native-only |

**Observed type 10 (VERIFIED PSP).** All four 0x6402 packets are X type 10, broadcast, length 0x1C. Their 14 written payload bytes are identical across the packets. Only the header transaction changes. **HYPOTHESIS:** the first two u32 values decode as plausible IEEE-754 floats, so they might be coordinates. Nothing static or runtime establishes their meaning, units or whether the game consumes them identically.

## 0x6003 (row 2) — supported reference case

**VERIFIED** to match the existing HEADER_ONLY grammar: family 2, kind 0x10, empty body, broadcast, repeat 2, sequenced. The runtime inspector accepted all four packets as 1 complete record each. Translating it needs only the existing fixed-header conversion: 20 → 30 bytes, FF×6 → twelve-X sentinel, relocated repeat/unassigned/sentinel bytes, and the prefix preserved. Receivers are PSP `0x088AF1D4` / native `0x10000D9D4`. This is the first runtime confirmation that a supported row arrives exactly as the static model predicts. The codec was not run against the captured bytes, because no harness exists and executable changes were out of scope.

## Translation readiness

| Schema | Assessment | Exact blockers |
|---|---|---|
| 0x6003 | Already supported; runtime framing confirmed | None for structural translation. Game acceptance on native remains a native-integration gate |
| 0x6402 type 10 (and the other equal-size types 1/3/4/8/9/11–15/17) | **Future implementation candidate, conditionally.** Outer `D + X` containers have identical caps on both sides. The X header conversion is mechanical. The type-10 payload occupies an identical 16-byte slot with no identity or endianness change | (1) Descriptor D content equivalence: who writes the native descriptor and whether its 18 bytes match the PSP layout. (2) Game consumer of event 9 / type 10 on both sides, to confirm identical interpretation. (3) Policy for the 2 unwritten PSP pad bytes. (4) An X-internal destination conversion rule (reuse the fixed-header policy). (5) Types 0/2/16/5/18/19–22 must stay rejected |
| 0x6101 | **Not ready** | (1) PSP caller size limit (no 0x82 check found). (2) Layout and writer of the lobby-owned tail (30 vs 56 bytes). (3) Whether the game-owned prefix uses the same structure on both builds: the game minidata builders were not compared. (4) The identity-like run at 0x6E is unexplained. (5) Native runtime size field never observed |

No schema was activated. The [lobby codec allowlist](../mhnet/README.md#stage-4a2-codec-interface-and-implemented-policy) and `inspect_lobby_datagram_layout` are unchanged.

## Remaining unknowns

- Descriptor (18-byte D) semantics and the native writer of `0x1007558DC`.
- Game-level builders of minidata (callers of `0x0889D0E0` / `0x10022DA98`) and of X type 10 (callers of `0x0889D8A8` / `0x1002293A0`). Several are reached only through data references or function pointers.
- Event 0x12 and event 9 consumers in the game layer, and what the game does with type 10.
- Native-only X types 19–22 and the differing type 0/2/16 records.
- The 206- and 810-byte PSP broadcasts seen before MHNet joined. Their keys are unknown because they were not captured.
- Documentation note: the earlier "participant strides 0xC8/0xEC" wording ([FINDINGS.md](FINDINGS.md)) pairs the PSP lobby record stride with the native *gameplay session* entry stride ([PARTICIPANT_ORDERING.md](../analysis/protocol/PARTICIPANT_ORDERING.md)). The native lobby/minidata participant stride confirmed here is **0x130**.

## Recommended next checkpoint

Stage 4B.4.4, offline and static:

1. Trace the native writer of the self descriptor and compare its 18 bytes with the PSP init path `0x088B0B14`.
2. Trace the game-level consumers of event 9 / type 10 on both builds.
3. Locate the PSP minidata size limit and the lobby-tail writer.

If the descriptor and type-10 consumer match, a later separately approved stage could add a **disabled-by-default** 0x6402/type-10 schema with golden fixtures built from the local corpus. A second capture with a larger budget, and ideally a lobby action (for example moving in the hall), would add type and value variety. That capture needs separate authorization.

## Changed files

Documentation only: this report; [STAGE4B_PDP_EXPERIMENT.md](STAGE4B_PDP_EXPERIMENT.md); checkpoint banners in the multiplayer README and design docs; [ROADMAP.md](ROADMAP.md); [TEST_SPECIFICATION.md](TEST_SPECIFICATION.md); [FINDINGS.md](FINDINGS.md); [LOBBY_MESSAGE_MATRIX.md](../analysis/protocol/LOBBY_MESSAGE_MATRIX.md); [mhnet/README.md](../mhnet/README.md); and the repository [PROJECT_HANDOFF.md](../../docs/PROJECT_HANDOFF.md). No executable code, test, build file or production patch changed.
