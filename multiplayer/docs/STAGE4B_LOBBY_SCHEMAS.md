# Stage 4B.4.3–4B.5 — runtime-driven lobby schema research and experimental translation

**Current checkpoint (Stage 4B.5):** the minimum Gathering Hall set is implemented in the standalone codec behind the **disabled-by-default** `LobbyContext::experimental_hall` gate; see [Stage 4B.5 experimental implementation](#stage-4b5-experimental-implementation). It is verified offline only (synthetic fixtures plus local real-corpus translation). **Nothing is runtime-verified against either game.** No transport, native delivery or Session path enables it.

**Stage 4B.4.8 checkpoint:** a user-executed two-device PPSSPP capture was analysed; see [Stage 4B.4.8 two-player reference](#stage-4b48-two-player-reference-capture). **The joiner-roster gap is resolved:** join completion copies the low-level participant table, filled from 0x6202 replies, into the game roster on both builds. 0x6404 is the unicast form of the 0x6402 game-message channel. The minimum hall set adds 0x6402 type 14 and 0x6404 type 15 (initial state sync) as conditionally required. Guild-card exchange (types 2/3/16) is observed but not needed for visibility. No schema is activated.

**Stage 4B.4.7 checkpoint:** the hall-entry participant records are resolved statically; see [Stage 4B.4.7 hall entry](#stage-4b47-hall-entry-participant-records-and-name-encoding). Rows 4/5/6 (0x6005/0x6201/0x6202) are the same D+B record and carry no nested identities or indices. The hunter name is 16-bit little-endian, ASCII-compatible code units. The minimum Gathering Hall message set is identified, and every member is either already supported or conditionally ready. **One lifecycle path, how a joiner's game roster learns members that were already present, is not explained by static evidence and needs a runtime trace.** No schema is activated.

**Stage 4B.4.6 checkpoint:** the recovered PSP lobby overlay has been analysed; see [Stage 4B.4.6 overlay semantic analysis](#stage-4b46-overlay-semantic-analysis). **Type 10 is fully characterized on both builds, and the PSP payload bytes 0xA, 0xD and 0xE–0xF are unwritten residue that no consumer reads.** The contract is conditionally ready in both directions, subject to one runtime units check. 0x6101 has a complete structural contract and is conditionally ready. Visible hall presence is **not ready**: it requires the unsupported D+B participant rows 4/5. No translator is implemented and no schema is activated.

**Stage 4B.4.5 checkpoint:** the missing PSP lobby overlay code was recovered offline, into ignored local storage, from an existing PPSSPP savestate. Details are in [Stage 4B.4.5 overlay acquisition](#stage-4b45-psp-overlay-acquisition). Semantic analysis of it has not started.

**Stage 4B.4.4 checkpoint:** offline semantic research for 0x6402/type 10 and 0x6101 is complete. Results are in [Stage 4B.4.4 semantic research](#stage-4b44-semantic-research). **0x6402 type 10 is conditionally ready, for the PSP-to-native direction only. Native-to-PSP and 0x6101 are not ready.** No translator was implemented and no schema was activated.

**Stage 4B.4.3 checkpoint (preserved):** Stage 4B.4.2 actual receive-only capture is complete (user-executed, logs re-verified offline). Stage 4B.4.3 offline schema research for the three observed message keys is complete within the limits below. No translation was implemented or enabled. The 21 unsupported lobby rows remain unsupported.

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

## Stage 4B.4.4 semantic research

**Scope and method.** Offline static analysis only, reusing the existing projects read-only: native `local/stage3a/ghidra-project` (Focused) and PSP `local/stage3c/project`, Ghidra 12.2 headless with `-readOnly`. Native xrefs were scanned over the existing otool listing `local/stage3a/disassembly.txt`. PSP `.text` was scanned with a small offline MIPS decoder (`local/stage4b43/mips_scan.py`), because the installed LLVM has no MIPS target. New decompilation exports are `local/stage4b43/{native,psp}-4b44*.txt`, and the helper scripts are `arm_xref.py` and `mips_scan.py`. All of these are ignored. No binary was modified, executed or networked.

**Key structural finding (CONFIRMED).** PSP `0x08899954` and native `0x10022A668` are the same `requestEnterLobby` routine. The native copy carries assertion strings `requestEnterLobby` / `lobby_net.cpp`. Both build the same 0xBC/0xD8-byte enter-lobby block, call the lobby init (`0x088B0B14` / `0x10000F560`), and register the same 17 event callbacks in the same order (PSP registrar `0x088B0C3C`, native `0x10000F688`). The callbacks are event 9 → `0x0889B1A4` / `0x10022AAF0` and event 0x12 → `0x0889C2F0` / `0x10022B814`.

**PSP overlay limit (CONFIRMED).** An exhaustive scan of resident PSP `.text` (direct `jal`/`j` plus raw pointer words) found **no caller** of `requestEnterLobby` `0x08899954` or the minidata sender `0x0889D0E0`, and **no resident call to `0x0889D8A8` with type 10**. Its 17 direct call sites pass types 0, 1, 2, 3, 4, 5, 7, 8, 0x10, 0x11 and 0x12, or a computed type from the request-retry queue. The PSP type-10 consumer is `0x09AB0C10`, called from the event-9 handler, and it lies outside the file-backed EBOOT image, which ends at VA `0x089CBBB0` ([PSP identity](../analysis/psp/BINARY_IDENTITY.md)). The PSP game-level producers and consumer for these paths therefore live in an **overlay module that is not among the local artifacts**. Native equivalents are resident and were traced fully.

### A. Descriptor D (0x6402 row 10)

| Property | PSP | Native | Status |
|---|---|---|---|
| Lobby copies | Self record `0x09A289BC`: identity 8 @0, descriptor @8 (`0x09A289C4`), minidata @0x20. A second copy is at `0x09A20330`. Both are written by `0x088B0B14` (0x16 bytes from the argument, then minidata from argument+0x18) | Self record `0x1007558CC`: identity 16 @0, descriptor @0x10 (`0x1007558DC`), minidata @0x28. A second copy is at `0x10074D0C0`. Both are written by `0x10000F560` (`str q0` at `0x10000F648` plus `str x9` at `0x10000F63C` = 0x16 bytes) | CONFIRMED; earlier locations verified |
| Descriptor object | 0x12 data bytes + BE16-source count at +0x12; count forced to 0x12 by `requestEnterLobby` (+0x32) | Same: 0x12 data + count at +0x12, forced to 0x12 (+0x3A) | CONFIRMED identical container; serialized as BE16(18) + 18 bytes |
| Caller source | `requestEnterLobby` argument 2; **caller in absent overlay** | `requestEnterLobby` argument 2 = **GameSys+0x4A4** at all three call sites (`0x10022EBD4`, `0x10022F84C`, `0x10042A038`) | Native CONFIRMED, PSP UNKNOWN |
| Meaning | X type 0x12 copies 0x12 bytes from **GameSys+0x4A0** (`0x0889D8A8` case 0x12) | X type 0x12 copies 16 + 2 bytes from **GameSys+0x4A4/+0x4B4** (`0x1002295DC`–`0x10022963C`). GameSys+0x4A4 is the start of the save block (bzero at `0x1001FB590`). It is also passed to the Lobi account-name wrapper `0x1003DF170`, which counts NUL-terminated 16-bit units (`0x10000CEA4`) and builds an NSString from them | **INFERRED: player (hunter) name, NUL-terminated 16-bit character units, 18-byte field.** The PSP field mapping to GameSys+0x4A0 is INFERRED from the parallel type-0x12 copy |
| Endianness / encoding | Observed: 16-bit little-endian units, two nonzero units followed by zeros | Native: UTF-16 code units (NSString characters) | **PSP character encoding UNKNOWN**; equality with UTF-16 is not established |
| Update timing | Only at lobby init (`requestEnterLobby` → `0x088B0B14`). No other resident writer of `0x09A289C4` was found | Only at `0x10000F560`; the xref scan found no other writer of `0x1007558DC` | CONFIRMED (resident code) |
| Identity-bearing | Contains no MAC or peer identity | Same | INFERRED from structure |
| Receiver use | Row-10 receiver `0x088AE610` stores D in the temporary receive record `0x09A29FA0`. The type-10 path passes only the sender MAC and the X pointer to its consumer | Row-10 receiver `0x10000D214` stores D at `0x1007574B8`. The event-9 handler copies the 0x32C-byte record (`0x10000D060`); the type-10 path uses only the sender identity (`0x10022E048` compares 16 bytes) and the X pointer | **CONFIRMED native: type 10 never reads D.** PSP type-10 consumer is in the overlay; it receives only the X pointer |

**Descriptor conclusion.**
- **Copy unchanged (18 bytes, BE16 count 0x12) is sufficient for type-10 semantics on native**, because no native type-10 path reads D.
- Whether a PSP name is displayed correctly anywhere else depends on the unresolved PSP character encoding. That is outside type 10, and it blocks reusing D for any message whose consumer reads the name.

### B. Type 10 producer and consumer

| Item | Native (resident, CONFIRMED) | PSP |
|---|---|---|
| Game producer | `0x1002A2194` (player object): skips when obj+0x2DA ≠ 0. Decrements `LbManager+0x3A` and sends when it reaches 0, then resets it to **0x14 (20 frames)**. Broadcast (`x1 = 0`), type 10 | Not in resident EBOOT (overlay). Generic copier `0x0889D8A8` case 9/10/15 copies u32 @0, u32 @4, u32 @8, u8 @0xC, u8 @0xD |
| Send cadence | 20-frame countdown | Observed 665–668 ms between type-10 sends (VERIFIED). This matches 20 frames at about 30 fps, which is INFERRED as the same cadence |
| Consumer | Event-9 handler `0x10022AAF0`. Accepts only when GameSys+0x68624 & 0x81, X destination == self identity or the twelve-X sentinel, and type ≤ 0x17. It then looks up the sender in LobbyTask+0x60 (4 × 16-byte identities, `0x10022E048`) → PlayerManager player and calls **`0x1002A8590(player, X)`** | Event-9 handler `0x0889B1A4`: equivalent gates (GameSys+0x6AF14 & 0x81, destination == self MAC or FF×6), then looks up the sender in a 4 × 8-byte table (6-byte compare) and calls **`0x09AB0C10(player, X)` in the absent overlay** |

**Native type-10 payload (the producer `0x1002A2194` and consumer `0x1002A8590` agree; offsets are within the 16-byte payload, i.e. X+0x14).**

| Offset | Width / order | Producer source | Consumer effect | Semantics |
|---|---|---|---|---|
| 0x0 | f32 LE | obj+0x2F0 | target → obj+0x770 | **World X position** (INFERRED: the consumer interpolates position) |
| 0x4 | f32 LE | obj+0x2F8 | target → obj+0x778 | **World Z position** (INFERRED; obj+0x2F4, likely Y, is not sent) |
| 0x8 | u16 LE | obj+0x2E4 | → obj+0x420, only if Cockpit check `0x100380124` passes | **Heading/angle** (INFERRED) |
| 0xA | 1 byte | **not written** (stack residue) | **not read** | Don't-care on native |
| 0xB | u8 | obj+0x388 | compared with obj+0x388; values 0 and 6 have defined paths | Movement/state category (CONFIRMED use; name INFERRED) |
| 0xC | u8 | obj+0x389 | compared with obj+0x389; mask 0xFE0 (values 5–11) selects transitions via `0x1002A2B24` | Motion/action id (CONFIRMED use; name INFERRED) |
| 0xD | 1 byte | **not written** | **not read** | Don't-care on native |
| 0xE–0xF | 2 bytes | **not written** | **not read** | Don't-care on native |

Effect: when the remote player is far from the target, the consumer snaps position. Otherwise it sets a 20-step interpolation (obj+0x790 = 0x14, per-axis delta / 20.0). **Proven purpose (native): periodic remote-hunter position, heading and motion-state update in the lobby/hall.**

**PSP correspondence.** The copier shape (u32 @0, @4, @8; u8 @0xC, @0xD) has the same offsets as the native fields. The observed PSP values are consistent with the native layout: finite floats at 0x0/0x4, a plausible angle at 0x8, state 0 at 0xB, and a motion id outside the 5–11 transition mask at 0xC. This is **INFERRED, not proven**. Unlike native, PSP explicitly writes bytes 0xA (as part of the u32 at 8) and **0xD**, and both were nonzero in the capture. Whether the PSP overlay consumer reads them is UNKNOWN. Nothing found contains a player index or platform identity in the payload; the sender is identified only by the transport/header identity. Coordinates are platform-independent only if both builds use the same hall coordinate frame, which is INFERRED from the shared code lineage and not proven.

**Final two bytes (0xE–0xF).** The PSP copier never writes them (stack residue; observed 00 00). The native producer never writes them, and the native consumer never reads them. They are **padding with no defined value in either direction**. The required treatment is to **zero-fill them** in both directions rather than forward residue. Native bytes 0xA and 0xD are equally undefined, which matters for native → PSP below.

### C. 0x6402 / type 10 translation contract

**Size prediction validated:** 74 bytes PSP ↔ **92 bytes** native canonical, excluding the native 4-byte GameKit envelope.

| Region | PSP (offset, bytes) | Native (offset, bytes) | PSP → native | Native → PSP |
|---|---|---|---|---|
| Sequence prefix | 0, 4 (BE32 = 0) | 0, 4 (BE32 = 0) | Preserve. Row 10 is single-send on both builds (`0x088B012C` / `0x1002186F8`) | Preserve |
| Family / kind / key | 4, 4 | 4, 4 | Copy (1 / 0x10 / 0x6402) | Copy |
| Body length | 8, 2 = 50 | 8, 2 = **58** | Rewrite | Rewrite 58 → 50 |
| Transaction | 10, 2 | 10, 2 | Copy exactly | Copy exactly |
| Status | 12, 2 | 12, 2 | Copy | Copy |
| Header destination | 14, 6 (FF×6) | 14, 16 (twelve-X sentinel) | Existing broadcast rule; unicast rows are out of scope | Reverse |
| Repeat / unassigned / sentinel | 20, 1 / 21, 1 / 22, 2 | 30 / 31 / 32–33 | Relocate (repeat 0) | Relocate |
| D | 24, 2 + 18 | 34, 2 + 18 | Copy unchanged; require count = 18 | Copy unchanged; require count = 18 |
| X length | 44, 2 = 28 | 54, 2 = **36** | 28 → 36 | 36 → 28 |
| X type | 46, 4 (LE 10) | 56, 4 (LE 10) | Copy; require exactly 10 | Copy; require exactly 10 |
| X destination | 50, 6 + 2 pad | 60, 16 | FF×6 → sentinel; a unicast MAC → registry alias (existing identity policy); drop the 2 pad bytes | Sentinel → FF×6, alias → MAC; synthesize 2 zero pad bytes |
| Payload 0x0–0x9 (f32, f32, u16) | 58, 10 | 76, 10 | Copy verbatim (LE on both builds; no byte swap) | Copy verbatim |
| Payload 0xA | 68, 1 | 86, 1 | Copy (native ignores it) | **Unresolved**: native leaves it undefined; the PSP consumer's use is unknown |
| Payload 0xB–0xC | 69, 2 | 87, 2 | Copy | Copy |
| Payload 0xD | 71, 1 | 89, 1 | Copy (native ignores it) | **Unresolved**: same as 0xA |
| Payload 0xE–0xF | 72, 2 | 90, 2 | Zero-fill | Zero-fill |

Reject when any of these holds:
- the datagram is not exactly 74 (PSP) or 92 (native) bytes;
- the prefix is nonzero, or the family/kind/key differ;
- the D count is not 18, or the X length is not 28/36;
- the X type is not 10;
- the X destination is neither broadcast nor a current registry member;
- the sender is not the current active member;
- the repeat byte is not 0, or the sentinel is not FF FF.

### D. 0x6101 minidata ownership

| Property | PSP | Native | Status |
|---|---|---|---|
| Buffer capacity | 0xA0 data + size (+0xA0) | 0xBA data + size (+0xBA) | CONFIRMED |
| Serialized size | 0xA0 whenever the caller supplies any minidata (`0x08899954` writes +0xD8 = 0xA0; observed n = 0xA0) | 0xBA whenever minidata is supplied (`0x10022A668` writes +0xFA = 0xBA) | CONFIRMED: the full capacity is always sent |
| Caller limit | No check in `0x08899954` or `0x0889D0E0`; both callers are in the absent overlay | `assert(size ≤ 0x82)` in both `requestEnterLobby` and `sendMiniData` | Native CONFIRMED; PSP UNKNOWN |
| Actual game data | Unknown producer (overlay). Captured nonzero bytes extend to **0x8C** | All four call sites pass **GameSys+0x40, length 0x7C** (124). Builder `0x1001FDCCC` writes offsets 0x00–0x78 only | Native CONFIRMED |
| Lobby-owned bytes | 0x9E = LobbyNet+0x12D6 (0 at enter); **0x9F = lobby status** (+0x12D5) | 0xB8 = 0; **0xB9 = lobby status** (+0x187C, also rewritten by setStatus `0x100229268`) | CONFIRMED; both receivers compare this status byte (status 5 triggers a Cockpit notice) |
| Zero-filled gap | Between the game data and 0x9E (memset at enter) | 0x7C–0xB7 (memset 0xD8 at enter) | CONFIRMED |
| Event 0x12 consumer | `0x0889C2F0`: find the sender record (6-byte compare, stride 200), compare the old/new status byte, copy 0xA4 bytes to record+0x20 | `0x10022B814`: same with a 16-byte compare, stride 0x130, copy 0xBE bytes to record+0x28 | CONFIRMED equivalent. Later game readers of the stored minidata were not traced |

**Native game-minidata layout (`0x1001FDCCC`, CONFIRMED offsets; field meanings UNKNOWN).**

| Offsets | Source in GameSys |
|---|---|
| 0x00–0x04 | 5 bytes from the save block at +0x4B7 (immediately after the 18-byte name) |
| 0x05–0x18 | 5 × u32 from +0x6834A |
| 0x1C | u32 from +0x4C0 |
| 0x20 | u64 from +0x4C4 |
| 0x28 | u32 from +0x4CC |
| 0x2C–0x67 | 5 × (u64 + u32) from +0x4D0, stride 12 |
| 0x68 | u8 from +0x44C0 |
| 0x69–0x6D | 5 bytes from +0x67056 |
| 0x6E, 0x6F, 0x70 | u8 each from +0x64F72, +0x64F74, +0x64F76 |
| 0x71–0x78 | **u64 from +0x6511C** |

**Comparison with the PSP capture.** The captured PSP bytes follow the same boundaries for 0x00–0x78, notably a repeated 4-byte pattern exactly at 0x05–0x18 and fields starting at 0x1C/0x20. That is INFERRED layout agreement for the first 0x79 bytes. The PSP capture also has a nonzero byte at **0x8C**, a position the native build always leaves zero, so **the PSP game structure is larger than or different from the native 0x7C-byte structure**.

**Identity-like run.** It spans 0x6E–0x76 and maps onto native fields 0x6E–0x70 (three bytes) plus the u64 at 0x71. The bytes resembling the peer MAC are the first three bytes of that u64. **HYPOTHESIS:** this is a persistent player/guild ID stored in save data, possibly seeded from the console MAC on PSP. Its native seeding is unknown, so it is a potential platform-dependent field. It is not a transport identity, and it must not be rewritten through the MAC registry.

**Stage 4B.6.1 update.** Two unarmored hunters with separate saves carry an identical 0x00–0x70 region, including 0x6E = 2, and only the save ID differs. So 0x6E–0x70 is not identity-derived; the identity-like bytes are the save ID alone. Details: [hunter-data template](STAGE4B_HALL_DIAGNOSTIC.md#hunter-data-template).

**Conversion assessment.** A mechanical rule (copy 0x00–0x7B, zero-fill the rest, move the status byte 0x9F ↔ 0xB9) is not established as valid. Resizing or zero-padding could silently drop PSP data at 0x8C, and native → PSP would omit whatever PSP expects there.

### F. Translation readiness

| Schema | Classification | Basis / exact remaining prerequisites |
|---|---|---|
| **0x6402 type 10, PSP → native** | **Conditionally ready** for a separately authorized, disabled-by-default implementation checkpoint | Native producer, consumer and every payload byte are characterized. D is unread on the native type-10 path. The contract above is complete for this direction. Prerequisites: (1) accept that the PSP field layout equals native is INFERRED from copier shape and observed values, not proven; (2) zero-fill 0xE–0xF; (3) **visible effect needs the PSP sender to already be in native LobbyTask+0x60** (filled by hall-entry flows that remain unsupported), so translated type-10 packets are dropped until those flows exist; (4) coordinate-frame equivalence remains INFERRED |
| 0x6402 type 10, native → PSP | **Not ready** | The PSP consumer `0x09AB0C10` and producer are in the absent overlay. Native leaves payload bytes 0xA and 0xD undefined, while PSP writes both (observed nonzero), and their PSP meaning is unknown |
| 0x6402, other X types | Not assessed | Restricted to type 10 as instructed |
| 0x6101 | **Not ready** | (1) PSP game-structure size/layout: an extra field near 0x8C has no native counterpart; (2) PSP caller limit and producer are in the overlay; (3) the u64 ID at 0x71 may be platform-dependent; (4) later consumers of the stored minidata were not traced |

### Exact blockers and smallest follow-ups

1. **PSP overlay module (static, highest value).** Load the PSP overlay that maps `0x09AB0000+` from the user's own game dump into a separate ignored Ghidra project. This would resolve the PSP type-10 consumer (`0x09AB0C10`) and producer, the `requestEnterLobby` / `sendMiniData` callers (descriptor source, minidata structure and size limit), and the meaning of payload bytes 0xA/0xD. No runtime is needed.
2. **PSP name encoding.** Identify the PSP character table for the 16-bit name units, which the same overlay work may reveal. This is needed only for messages whose consumers read D.
3. **Smallest runtime check (separately authorized).** Repeat the receive-only capture while moving and turning the PSP hunter in the hall, plus one equipment change. Expected: payload 0x0/0x4 vary as positions, 0x8 as heading and 0xB/0xC with actions, and 0x6101 bytes change only in fields the native builder also writes.

**Recommended next checkpoint: Stage 4B.4.5 (offline, static).** Import and analyse the PSP overlay containing `0x09AB0C10`, if the user can supply it. A disabled-by-default PSP → native type-10 schema remains a separately authorized implementation step, and it delivers no visible effect until hall membership flows are supported.

## Stage 4B.4.5 PSP overlay acquisition

**Outcome: offline acquisition succeeded.** It used no PPSSPP execution, no memory-dump session and no download. Semantic analysis of the recovered code is deferred to the next checkpoint.

**Loading mechanism (CONFIRMED static).**
- The ISO's `PSP_GAME/SYSDIR/EBOOT.BIN` is a plain ELF, byte-identical in size to `local/psp/EBOOT.ELF`. It declares 298 named overlay sections (`demo_task.ovl`, `lobby_task.ovl`, `game_task.ovl`, `game_sub.ovl`, `emNN.ovl`, `stageNNN.ovl`, …). Every one has zero file size and an empty `.rel*.ovl` companion. Matching PT_NULL program headers give each overlay its fixed load address and memory size.
- **Task overlays** share the base **`0x09A5F300`**. In section order, `lobby_task.ovl` maps to program header 7 with size **`0xC4980`**, covering `0x09A5F300`–`0x09B23C80`, which contains `0x09AB0C10`.
- Because there are no relocations, overlays are **position-fixed**: their code runs at link addresses with no relocation step. Overlay bytes are not stored in the EBOOT.
- The resident file module opens `disc0:/PSP_GAME/USRDIR/DATA.BIN` at `0x0884F874` (function `0x0884F5F4`). It also has raw-sector access via `disc0:/sce_lbn0x%x_size0x%x` at `0x0884F360` (function `0x0884F2E0`) and an installed-data path `ms0:…ULUS10391DAT\%08d` at `0x0884DF34`.

**Candidate sources.**

| Source | Result |
|---|---|
| ISO `PSP_GAME/USRDIR/DATA.BIN` (772,732,928 B) | Header entropy 7.997 bits/byte. A 32-byte code signature from the recovered overlay does **not** occur in plaintext anywhere in the ISO, so DATA.BIN is encrypted/obfuscated. The decryption routine was not reverse-engineered |
| ISO `SYSDIR/UPDATE/*` | System-update data, not game overlays |
| PPSSPP savedata `ULUS10391/MHP2NDG.BIN` | Game save, not code |
| **PPSSPP savestates `~/.config/ppsspp/PSP/PPSSPP_STATE/ULUS10391_1.01_0{,.undo}.ppst`** | **Usable.** Each holds one zstd frame at offset 0xB0. Decompressed, PSP RAM `0x08000000` starts at raw offset 0x48 |

**Recovered module (ignored):** `multiplayer/local/stage4b45/lobby_task_candidate_0x09a5f300.bin`, VA `0x09A5F300`, size `0xC4980`, SHA-256 `6477ebc9…f469c0`. Provenance is recorded in `local/stage4b45/PROVENANCE.json`. Source savestate SHA-256 is `4b2a8683…3b4cbc`; ISO SHA-256 is `4f5687a1…74a05e`.

**Evidence that this region is the lobby overlay, and why it is trustworthy:**
- **Same build.** In the decompressed state, all 272,342 resident `.text` words are identical to `EBOOT.ELF`, so the savestate comes from exactly this executable.
- **Call targets land on function entries.** `0x09AB0C10` (type-10 consumer called from resident event-9 handler `0x0889B1A4`) and `0x09AB0A28` (type-9 consumer) both begin with the standard prologue `addiu sp,sp,-16; sw ra,12(sp)`.
- **Producers are present.** Overlay code calls the resident X producer `0x0889D8A8` with types 2, 0xE, 9, **0xA (at `0x09AB0BF8`)**, 0xB, 0xC, 0xD and 0xF. It calls resident `requestEnterLobby` `0x08899954` from `0x09A6CC48` and `0x09A6D784`. These are exactly the callers the resident scan in 4B.4.4 could not find.
- **Size matches `lobby_task.ovl`.** The last nonzero word is at `0x09B23C20`, inside that overlay's declared end `0x09B23C80`, and nothing is nonzero beyond it. This is INFERRED identification as `lobby_task.ovl`, from the size fit plus the lobby-specific call targets. No embedded name was checked.
- **Code is stable across sessions.** The two savestates (11:45 and 15:56) differ in only 30 words, all at or above `0x09B100C0` (overlay data/bss). Code below that is identical.

**Limitations.**
- The image is a runtime memory snapshot, not the pristine file. Data and bss contents reflect game state. The code/data boundary inside the overlay has not been determined yet.
- The savestate screenshot shows the village rather than the hall. The same overlay is evidently resident there, which is consistent with lobby_task hosting both.
- No other task overlay was recovered, and none is needed for the type-10, minidata and requestEnterLobby questions.

**Smallest manual fallback (only if a pristine or alternative image is ever required; needs separate authorization).**
1. In PPSSPP 1.20.4, load MHFU and enter the Online Gathering Hall without connecting.
2. Save a state into a new slot.
3. Run the same offline zstd/RAM extraction.

An alternative is PPSSPP's Debug → Memory View "Dump" of `0x09A5F300` length `0xC4980` to a file under `multiplayer/local/`. Both are read-only with respect to the game image.

**Next checkpoint: Stage 4B.4.6 (offline/static).** Import the recovered overlay into a separate ignored Ghidra program at `0x09A5F300` (MIPS LE, resident EBOOT symbols as a reference). Analyse `0x09AB0C10` and the type-10 producer at `0x09AB0BF8`, the requestEnterLobby callers (descriptor and minidata source/size), and payload bytes 0xA/0xD.

## Stage 4B.4.6 overlay semantic analysis

**Method and provenance.**
- I verified the SHA-256 of `local/stage4b45/lobby_task_candidate_0x09a5f300.bin` against `PROVENANCE.json` (`6477ebc9…f469c0`).
- From the same decompressed savestate I built a combined RAM image, `local/stage4b46/ram_08804000_09b23c80.bin`, covering resident EBOOT plus overlay over `0x08804000`–`0x09B23C80`. Its overlay slice is asserted byte-identical to the recovered artifact.
- I imported it into a **new** ignored Ghidra project `local/stage4b46/ghidra/Ovl46` (MIPS LE 32, base `0x08804000`, no auto-analysis). The existing Stage 3C/3A projects were not touched.
- In this image, overlay→resident calls resolve directly. Helpers are `img.py` (prologue finding, call scans) and `OvlFocus.java`, and the decompilation exports are `local/stage4b46/d*.txt`. All of these are ignored.
- **Code vs data.** Only instructions and call/branch targets are relied on. Global and object *values* in the image are snapshot state (for example pointers such as `0x09A0FF04`). They are used only to identify which object a code path addresses, never as initial values.
- **Tool limit.** Allegrex VFPU instructions are not supported by generic MIPS. In particular the PSP interpolation helper `0x088D64E0` decompiles only partially. Its inputs (current position obj+0x200, target obj+0x650, 20 steps) are still visible.

### B. Type 10 (PSP overlay vs native)

| Role | PSP | Native |
|---|---|---|
| Producer | `0x09AB0B58`: skip if obj+0x1E6 ≠ 0; countdown `LbMgr+0x2A`, reset to **0x14**; `0x09AB0D50` always returns 1; then `0x0889D8A8(…, 0, 10, &buf)` at `0x09AB0BF8` | `0x1002A2194`: skip if obj+0x2DA ≠ 0; countdown `LbManager+0x3A`, reset to **0x14**; unconditional send |
| Payload 0x0 (f32) | obj+0x200 (position X) | obj+0x2F0 |
| Payload 0x4 (f32) | obj+0x208 (position Z; Y at +0x204 not sent) | obj+0x2F8 (Y at +0x2F4 not sent) |
| Payload 0x8 (u16) | low half of u32 obj+0x1F4 | u16 obj+0x2E4 |
| Payload 0xA | **not written** (`uStack_8` is 16-bit) | not written |
| Payload 0xB (u8) | obj+0x298 (state category) | obj+0x388 |
| Payload 0xC (u8) | obj+0x299 (motion id) | obj+0x389 |
| Payload 0xD | **not written** (the generic copier reads a stack residue byte) | not written |
| Payload 0xE–0xF | not written | not written |
| Consumer | `0x09AB0C10(player, X)` reads X+0xC → obj+0x650, X+0x10 → obj+0x658, X+0x14 (u16) → obj+0x320 if `0x08838AB4(Cockpit, st, mo)` passes, X+0x17 state, X+0x18 motion. Then `0x088D64E0(obj, 0x14)` interpolates | `0x1002A8590(player, X)` reads X+0x14 → +0x770, X+0x18 → +0x778, X+0x1C → +0x420 if `0x100380124` passes, X+0x1F state, X+0x20 motion. 20-step interpolation or snap |
| State/motion logic | state 6 or motion change → `0x09AAEFA8` (setState); "normal" motion set {0, 1, 2, 3, 4, 12} via `0x09AB1AA8` | Same transitions via `0x1002A2B24`; same set {0–4, 12} via mask 0xFE0 |
| Player selection | Event-9 handler: sender MAC in LobbyTask+0x50 (4 × 8-byte slots) → `0x088DCEBC(PlayerMgr, slot)` | Sender identity in LobbyTask+0x60 (4 × 16-byte slots) → PlayerManager slot |

All field offsets above are CONFIRMED from the instructions.

**Unresolved bytes resolved (CONFIRMED).** Payload bytes **0xA, 0xD, 0xE and 0xF are written by neither producer and read by neither consumer**. The nonzero 0xA/0xD values in the capture were stack residue. Required treatment: zero-fill all four in both directions. There is no player index or identity in the payload; the sender is identified only by its transport identity.

**Semantics.** Native and PSP agree on the producer source fields (position X/Z, heading, state, motion), the 20-frame cadence, the 20-step interpolation, the state-transition logic and the motion classification set. This is **behavioural equivalence of code**, not just matching layouts.

**Remaining INFERRED item.** That world units (f32 coordinates) and the heading unit are numerically identical across builds. Both read the same object position fields and feed identical interpolation, but no shared constant was compared because the VFPU code is opaque. This is the one assumption a runtime check should confirm.

**Contract.** The 74 ↔ 92-byte table in [Stage 4B.4.4 §C](#c-0x6402--type-10-translation-contract) stands, with payload bytes 0xA and 0xD now **zero-filled in both directions** instead of "unresolved".

### C. Descriptor

| Item | PSP | Native | Status |
|---|---|---|---|
| Source | Overlay callers `0x09A6CC48` (in `0x09A6C768`) and `0x09A6D784` (in `0x09A6D640`) call `requestEnterLobby(LobbyNet, GameSys+0x4A0, GameSys+0x40, 0x7C)` | `requestEnterLobby(LobbyNet, GameSys+0x4A4, GameSys+0x40, 0x7C)` | CONFIRMED |
| Field | 0x12 bytes at the start of the save block. The save-ID generator `0x08853C88` copies the same 0x12 bytes to GameSys+0x67758 | 0x12 bytes at the save-block start (`0x1001FF3BC` copies them to GameSys+0x64ED8/+0x64EE8) | CONFIRMED; same relative position. The builders read minidata bytes from name+0x13 on both builds |
| Meaning / encoding | 16-bit units, NUL-terminated (INFERRED from the native counterpart) | UTF-16 code units, passed to NSString (Lobi account name) | **PSP encoding still UNKNOWN** |
| Update | Copied only at `requestEnterLobby` | Same | CONFIRMED |
| Consumers | Type 10: **not read** (PSP consumer reads only X). Roster records store it at record+8 (participant add `0x0889C914`), and it is shown through Cockpit notices (`0x0883D184`, record+8) | Record+0x10, Cockpit `0x10038598C` | CONFIRMED |

Unchanged copy is valid for type 10. **Hall-entry rows that carry D (rows 4/5, below) need a decided name conversion**, which depends on the PSP character encoding.

### D. 0x6101 minidata

**Builders mirror each other.** PSP `0x08852A60` and native `0x1001FDCCC` write the same 0x79 bytes (offsets 0x00–0x78) from save fields at identical positions relative to the name. PSP copies some groups as u8/u16 where native uses u32/u64; the resulting little-endian bytes are identical. Both callers pass **0x7C bytes** (CONFIRMED on both). The PSP side has no 0x82 check, but its only callers pass 0x7C.

| Offset (PSP / native) | Owner | Content | PSP → native | Native → PSP |
|---|---|---|---|---|
| 0x00–0x78 | Game (builder) | Save-derived hunter fields (layout above) | Copy verbatim | Copy verbatim |
| 0x71–0x78 (inside the above) | Game | **64-bit save ID.** PSP `0x08853C88`: bytes 0–2 = WLAN MAC bytes 3–5 (`sceWlanGetEtherAddr`), bytes 3–7 = RTC date/time and system bits. Native `0x1001FF3BC`: bytes 0–2 = bytes 3–5 of the 16-byte local GameKit identity string, the rest RTC-derived. Generated once at save creation | Preserve opaquely; **never** rewrite through the transport registry | Preserve |
| 0x79–0x7B | Caller copy of GameSys+0xB9..BB (not written by builder) | Undefined | Zero-fill | Zero-fill |
| **0x8C** / native none found | **Lobby overlay** | **Hall spot/seat claim = index + 1** (`0x09AAF970` writes it after checking that no other roster record holds the same value; `0x09AAA788`, `0x09AAC0A8` and `0x09AB0FF8` clear it to 0; each is followed by a resend via `0x0889D6EC`) | Drop (no native field located) | Synthesize 0 (= no claim) |
| other gap bytes | — | Zero (memset at enter) | Zero | Zero |
| 0x9E / 0xB8 | Lobby | 0 at enter (PSP LobbyNet+0x12D6) | Copy | Copy |
| **0x9F / 0xB9** | Lobby | **Lobby status**, same enum on both builds (syncSlots accepts 2–4, 5 conditionally; 5 triggers the quest notice) | Relocate | Relocate |
| size field | — | PSP 0xA0, native 0xBA, always full capacity | Body 162 → 188; datagram 186 → **222** | Reverse |

The value domains of the game fields (equipment and appearance IDs) are INFERRED identical, because both builders read the same relative save layout.

### E. Hall-entry dependency map (resident code CONFIRMED on PSP; the native counterparts traced are mirrored)

```mermaid
flowchart TD
    A["PRO join + peer CONNECT"] --> B["Rows 4 (0x6005) / 5 (0x6201): D + B participant record"]
    B -->|"receivers 0x088AF454 / 0x088AF500 → 0x088B1350 / 0x088B12E8 → event 5"| C["Roster record add 0x0889C914: identity8, descriptor, minidata"]
    C --> D["0x6101 updates the record (event 0x12, existing records only)"]
    C --> E["syncSlots PSP 0x088994AC / native 0x100229F10: assign first free LobbyTask slot when minidata status ∈ {2,3,4}"]
    D --> E
    E --> F["Overlay spawns a hunter for new slot bits (caller 0x09A6E0FC) using record minidata"]
    F --> G["Type 10 (event 9) moves it via slot-table lookup"]
```

- **Peer to participant.** A PRO peer becomes a lobby participant only through an event-5 record add, delivered by rows **4 (0x6005)** or **5 (0x6201)**. Both are D+B and both are UNKNOWN/unsupported. 0x6101 alone cannot create a record.
- **Slot assignment.** Slots are assigned **locally**, first-free, on each receiver. There is no network-assigned hall index and no authority dependency for movement. Local slot 0 is self (`0x0889942C` / `0x100229EE8`).

### F. Readiness (Stage 4B.4.6)

| Item | Classification | Prerequisites / blockers |
|---|---|---|
| 0x6402 type 10, PSP → native | **Conditionally ready** for a separately authorized implementation | Contract complete (zero-fill 0xA, 0xD, 0xE–0xF). Remaining: one runtime confirmation of coordinate/heading unit equivalence. Any visible effect needs hall entry (rows 4/5) |
| 0x6402 type 10, native → PSP | **Conditionally ready** (newly) | Same as above; PSP consumer now CONFIRMED to ignore the undefined bytes |
| 0x6101, PSP → native | **Conditionally ready** | Field contract above. Native seat counterpart not located, so 0x8C is dropped. Requires existing roster records (rows 4/5). Value-domain equality INFERRED |
| 0x6101, native → PSP | **Conditionally ready** | 0x8C synthesized as 0. Same record prerequisite |
| Minimum hall entry (rows 4 0x6005, 5 0x6201) | **Not ready** | D+B body schemas not yet compared (the record buffer is 0xC8 bytes including 4 trailing bytes at 0xC4–0xC7); PSP name encoding for D; row selection and response sequencing |

### Exact remaining blockers

1. Static: rows 4/5 receivers and producers (PSP `0x088AF454`/`0x088AF500`, native `0x10000DBA4`/`0x10000DCEC`) and their D+B plus trailing-field layout.
2. Static: PSP name character encoding.
3. Static: whether native has any minidata seat field.
4. Runtime (separately authorized, receive-only): move and turn the PSP hunter to confirm coordinate/heading units.

**Recommended next checkpoint: Stage 4B.4.7 (offline/static).** Analyse hall-entry rows 4/5 (0x6005/0x6201) on both builds and the PSP name encoding. Implementation of type 10 and 0x6101 contracts, disabled by default, remains a separately authorized step.

## Stage 4B.4.7 hall-entry participant records and name encoding

**Method.** Static analysis only. It used the Stage 4B.4.6 combined RAM project (`local/stage4b46/ghidra/Ovl46`), the existing native Focused project and the Stage 3D exports. New exports are `local/stage4b46/e*.txt` (ignored).

### A. Participant records: rows 4, 5 and 6

| Row / key | PSP producer → caller | Native producer | Destination | Body | Receiver (PSP / native) |
|---|---|---|---|---|---|
| 5 / **0x6201** "join announce" | `0x088B1204` ← `0x088B0FF8` (join start, lobby state 1: clear table, add self, send) | `0x10000FBC4` | Broadcast | D (self record `0x09A289C4` / `0x1007558DC`) + B (`0x09A289DC` / `0x1007558F4`) | `0x088AF500` / `0x10000DCEC` |
| 6 / **0x6202** "join reply" | `0x088AF5E4`, always sent by the 0x6201 receiver | Called from `0x10000DCEC` | Unicast to the joiner | D + B (second self copy `0x09A20338/0x09A20350` / `0x10074D0D0/0x10074D0E8`); **header status** 0 = accepted, **0x8072 = hall full** (≥ 4 entries, `0x088AFBC0`) | `0x088B13B8` / `0x10000FD00` |
| 4 / **0x6005** "identify reply" | `0x088AF364` ← `0x088AF32C` (the row-3 0x6004 receiver) | `0x10000DB0C` | Unicast to the 0x6004 sender | D + B (second self copy) | `0x088AF454` / `0x10000DBA4` |

All CONFIRMED. The native receivers mirror the PSP ones call for call, including event codes 0x14/7.

**Note on the earlier matrix.** [LOBBY_MESSAGE_MATRIX](../analysis/protocol/LOBBY_MESSAGE_MATRIX.md) lists `0x10000DCEC` as both the row-5 receiver and the row-6 constructor. It is the row-5 receiver, which emits row 6.

**Serialized layout (identical for all three rows; CONFIRMED).**
- Body = `BE16(0x12) + 18-byte descriptor` + `BE16(n) + n minidata bytes`.
- PSP n = 0xA0, so the body is **182** bytes and the datagram **206** bytes.
- Native n = 0xBA, so the body is **208** bytes and the datagram **242** bytes.
- **No nested identity, participant count or index is serialized.**
- The receiver builds a 0xC8-byte local record: sender identity (8 bytes from the lobby-header source, `0x088AEF64`), descriptor at +8, minidata at +0x20. Bytes +0xC6/+0xC7 are local refresh flags set by `0x088AFAD0` and are not serialized.
- The minidata is the **same object and encoder as 0x6101** (`0x088B02C8` / `0x10000E928`), so the Stage 4B.4.6 field contract applies unchanged.
- The two 206-byte PDP broadcasts in the 4B.4.2 PPSSPP log match 0x6201 sent with its repeat count of 2. This is INFERRED from length and repeat; those payloads were not captured.

**Receiver behaviour (PSP; native mirrors it).**
- **0x6201:** if the hall is full, reply 0x6202 with status 0x8072. Otherwise add or update the sender in the low-level table (`0x088AF848`, 4 × 200 bytes at `0x09A1FFD8`). If the sender is new and lobby state ≠ 2, raise **event 5**, which makes the game add a roster record (`0x0889C914`). Always reply 0x6202.
- **0x6202:** add to the low-level table. A new entry raises **event 7, which no build registers a handler for** (CONFIRMED on both builds), so no game roster record is created.
- **0x6005:** add the sender. If it is new, the add succeeds and state ≠ 2, raise event 5.
- **Discovery gate:** the 0x6003 receiver (`0x088AF1D4`) sends 0x6004 only when the sender is in the **PRO/adhocctl peer list** (`0x09A1FF48`, 18 × 8, filled via `0x088B0604`) and *not* in the low-level table. Otherwise it refreshes the entry.

### B. Hunter-name encoding

| Item | Finding | Status |
|---|---|---|
| Field | 18 bytes = 9 little-endian 16-bit units; PSP GameSys+0x4A0, native GameSys+0x4A4 | CONFIRMED |
| Runtime identity | The name in the savestate (`GameSys = *0x089CC558`, +0x4A0) is **byte-identical** to the captured 0x6402 descriptor | VERIFIED (snapshot plus capture) |
| PSP character set | The PSP's runtime UI text buffers hold UTF-16LE strings (for example the "Offline Gathering Hall" menu text at RAM `0x09994116`). The captured name units are ASCII-range values | INFERRED: UCS-2/UTF-16LE with ASCII-compatible code points for Latin text |
| Native | NUL-terminated 16-bit units passed to `NSString` (`0x10000CEA4` counts them) | CONFIRMED (UTF-16) |
| Terminator / length | NUL-terminated within 9 units, so at most **8 characters** | INFERRED. The name-entry code is in the absent `edit_task.ovl` |
| Repertoire | PSP name-entry and font repertoire not recovered | UNKNOWN |

**Conversion contract.**
- Copy all 18 bytes unchanged in both directions.
- **Reject** (do not forward) any descriptor without a NUL in its first 9 units.
- Native → PSP: accept only units 0x0020–0x007E. Anything else would need a repertoire policy, so reject it (or, if later approved, substitute a placeholder). PSP → native is safe for any unit, because NSString accepts all UTF-16 code units.

### C. Minimum hall-entry lifecycle (from an established PRO group and an active peer)

1. **Joiner** (lobby state 1) adds itself to its table and broadcasts **0x6201** (D+B), repeated.
2. **Each member** adds the joiner (event 5 → game roster record, with descriptor and minidata) and replies **0x6202** (status 0 or 0x8072).
3. **Joiner** records the members in its low-level table from 0x6202. **No game roster event results (event 7 is unregistered).** Through 0x6003 polling, the identify exchange 0x6004 → **0x6005**, which raises event 5, happens only for PRO peers *not* in the table. *How the joiner's game roster gets members who were present before it joined is therefore not explained by static evidence. This is the open item.*
4. On enter completion (`0x0889A290`), the joiner sets status 2 (`0x0889CF34`) and **re-broadcasts 0x6101**. Members already hold its record, so event 0x12 updates the status byte.
5. **syncSlots** (`0x088994AC` / `0x100229F10`) runs when the local status is 2–5. It gives each record whose minidata status is 2–4 (5 conditionally) the first free LobbyTask slot. This is local and first-free, with no network index.
6. The **overlay spawns** the hunter for the new slot bits (caller `0x09A6E0FC`), using the record's minidata.
7. **Type 10** (event 9) finds the hunter through the slot's identity (LobbyTask+0x50 / +0x60).
8. **Leave:** **0x6205** (row 7, supported) removes the participant from the table → `0x088B7350` → **event 6** → `0x0889AFAC` shows a Cockpit leave notice (code 3, name) and removes the roster record (`0x0889CC34`). Disappearance from the PRO peer list has the same effect (`0x088AEC3C`), and so does an inactivity timeout via the refresh flags.
9. **Authority and ordering:** none beyond the above. Acknowledgement is limited to the 0x6202 status and the repeat counts.

### D. Remaining minidata findings

- **Native seat claim:** no native code accesses roster minidata offset 0x8C (record+0xB4 / LobbyNet+0x7F4) through a constant offset. PSP accesses it at `0x09AAF970` and elsewhere. **INFERRED: native has no equivalent**, so keep the 4B.4.6 rule (drop PSP → native; 0 native → PSP).
- **Lobby-owned bytes:** 0x9E/0xB8 (0 at enter) and 0x9F/0xB9 (status). Their treatment is unchanged.
- **Embedding:** the participant records embed the identical minidata representation as 0x6101.
- **Save ID:** the 64-bit save ID at 0x71 is preserved opaquely.
- **Unused bytes:** 0x79–0x7B and the zero gap.

### E. Minimum two-participant Gathering Hall message set

| Purpose | Messages | Status |
|---|---|---|
| Participant creation | 0x6201 (row 5), 0x6202 (row 6), 0x6004 (row 3), 0x6005 (row 4) | Rows 4/5/6 conditionally ready (below); row 3 supported |
| Presence / discovery | 0x6003 (row 2) | Supported, VERIFIED at runtime |
| Participant updates | 0x6101 (row 8) | Conditionally ready |
| Movement | 0x6402 type 10 (row 10) | Conditionally ready |
| Voluntary removal | 0x6205 (row 7), plus PRO DISCONNECT | Supported |
| Optional / unknown | Other 0x6402 X types; the 810-byte pre-join broadcast (**HYPOTHESIS:** 0x6402 with a 0x2FC-byte X, since 4+20+2+18+2+0x2FC = 810, uncaptured); 0x6001/0x6002 | Not required by the traced path |

Assuming the joiner-roster item is resolved by the same messages, no further unsupported schema appears on the traced creation/update/movement/removal path. Because both builds run the identical lobby state machine, translating this whole set should reproduce the PSP↔PSP behaviour.

### F. Readiness (Stage 4B.4.7; static translation, separate from runtime compatibility)

| Schema | PSP → native | Native → PSP | Contract |
|---|---|---|---|
| 0x6201 / 0x6005 / 0x6202 | **Conditionally ready** | **Conditionally ready** | Header per the existing rules (0x6201 broadcast; 0x6005/0x6202 unicast via registry). Copy transaction; copy status (0x0000 / 0x8072). D: 18-byte copy with the NUL and repertoire rules (§B). B: the 0x6101 contract (§4B.4.6 D). Size 206 ↔ 242. Reject on D count ≠ 18, wrong B size, or a non-current sender |
| 0x6101 | Conditionally ready | Conditionally ready | Unchanged (4B.4.6) |
| 0x6402 type 10 | Conditionally ready | Conditionally ready | Unchanged (4B.4.4 §C with 4B.4.6 zero-fill) |
| Hall entry as a whole | **Conditionally ready statically** | Same | Prerequisite: resolve the joiner-roster item (§C step 3) |

**Smallest runtime experiments** (each needs separate authorization):

1. **Join trace.** Run two owned PPSSPP instances on loopback with SCENET debug logs, MHNet as a passive receive-only observer. Have the second instance enter a hall the first already occupies. Record the full message sequence on both sides. This resolves §C step 3 and confirms the 206-byte 0x6201.
2. **Units check.** Receive-only type-10 capture while moving and turning the PSP hunter along a known hall path, compared with native hall geometry. A static alternative is comparing hall spawn/collision constants in both binaries.

**Recommended next checkpoint:**
- **Stage 4B.5 (separately authorized):** implement the minimum hall message set as disabled-by-default schemas with corpus and synthetic golden fixtures. The covered set is rows 4/5/6/8/10-type-10 plus the already supported 2/3/7.
- **In parallel (runtime, authorized):** the join-trace experiment.

## Stage 4B.4.8 two-player reference capture

**Provenance (VERIFIED).**

| File | Size | SHA-256 |
|---|---|---|
| `~/Desktop/mhfu-two-player.pcap` | 165,930 B | `ccd42d91…254c2e` |
| `~/Desktop/ppsspp-two-player-debug.txt` | 7,347,080 B | `6d13f070…2bdba4` |

- Both originals are preserved. Decoding used the stdlib-only `local/stage4b48/pcap_decode.py`, which writes `decoded.json` with raw bytes kept local. Hashes are recorded in `local/stage4b48/PROVENANCE.json`.
- **User-supplied configuration (not independently established):** a Mac (PRO host) and an iPad on one private LAN (addresses kept in the local provenance); both run PPSSPP, direct P2P, offset 0; MHNet not running.
- Device MAC identities and hunter names appear in the raw data. They are deliberately omitted here.

**Reproduced statistics (VERIFIED; all preliminary figures match).**
- 958 frames over 107.138 s; the UDP span is **106.604 s**.
- **835 UDP**, all port 10000 → 10000: Mac→iPad **442**, iPad→Mac **393**. **123 TCP.**
- Every UDP payload holds exactly one complete record: no concatenation, no trailing bytes, no truncation. **Record counts therefore equal datagram counts.**

| Key | Records | Lengths |
|---|---|---|
| 0x6101 | 394 | 186 |
| 0x6402 | 248 | 74 (type 10) × 245, 810 (type 2) × 1, 59 (type 14) × 2 |
| 0x6003 | 162 | 24 |
| 0x6404 | 25 | 70 (type 3) × 12, 810 (type 2 × 10, type 16 × 1), 74 (type 15) × 2 |
| 0x6201 / 0x6202 / 0x6205 | 2 / 2 / 2 | 206 / 206 / 24 |

**Re-entry sequence (VERIFIED from the capture; capture-relative times).** The preliminary timeline is confirmed, with these additions:

| Time (s) | Direction | Message | Notes |
|---|---|---|---|
| 0.0–33.3 | both | 0x6101, 0x6003, type 10 | Both participants already in the hall; both minidata statuses are 2 |
| 33.268 | iPad → Mac | 0x6205 | Departure. **Same instant:** 0x6101 with status **1** (the setStatus resend) |
| 59.901, 60.115 | iPad → Mac | 0x6201 | Join announce; one record transmitted twice (repeat 2, same sequence/transaction). Embedded status 1 |
| 59.957, 60.227 | Mac → iPad | 0x6202 | Join reply, status 0 (accepted); one record sent twice; embedded Mac status 2 |
| 62.899 | iPad → Mac | 0x6402 type 2 | Guild-card chunk 0, broadcast; **2.998 s after the first 0x6201** |
| 62.963–63.734 | both | 0x6404 types 3/16/2 | Alternating chunk/ack exchange: iPad sends chunks 1–5 as type 2; Mac sends type 16 then type 2, each acknowledged with type 3 |
| 63.734 / 63.795 | iPad → / Mac → | 0x6402 type 14 / 0x6404 type 15 | iPad requests state; Mac replies unicast |
| 65.039 | iPad → Mac | 0x6101 | Status **2** |
| 65.864 / 65.935 | Mac → / iPad → | type 14 / type 15 | Mac requests state; iPad replies |
| 106.604 | iPad → Mac | 0x6205 + 0x6101 status 1 | Departure |

The capture shows only **one** departure, rejoin and departure cycle; it does not establish the initial joint entry. The debug log, which spans a longer period and multiple PRO join/leave cycles, uses an independent clock. It is only aggregated here (broadcast PdpSend lengths 186/74/24/810/70/206/59), not aligned.

### Joiner-roster gap: resolved (CONFIRMED static, consistent with runtime)

The overlay hall-entry state machine `0x09A6D640` runs these steps:
1. Build minidata (`0x08852A60`) → `requestEnterLobby`.
2. Wait for the enter-busy flag (bit 8).
3. Join request `0x08899BB0` (sets bit 0x20 and registers completion **`0x0889A3D8`**). This triggers `0x088B0FF8`, which clears the table, adds self, broadcasts 0x6201 and sets a **0x5A-frame join window**.
4. Wait for bit 0x20.
5. Start the guild-card exchange (type 2, broadcast).

**`0x0889A3D8` clears the game roster and copies the entire low-level participant table into it** (`0x088B0E2C`: count plus 0xC8-byte records). During the join window, that table received self plus every member's **0x6202**. The native equivalent at `0x10022BB74` clears the same busy bit, zeroes the roster at LobbyNet+0x740 and calls `0x10000F884`.

Runtime agrees: 0x6202 arrives 0.056 s after 0x6201, and the guild-card start follows 2.998 s later. That is consistent with a 90-frame window at about 30 fps; the window timing is INFERRED, the call order is CONFIRMED. **0x6004/0x6005 are not needed for this path; they occur only for PRO peers missing from the low-level table.**

### 0x6404 (row 12)

- **What it is (CONFIRMED).** Constructor PSP `0x088AE718` / native `0x10000D328`, with an explicit destination. Receiver `0x088AE814` / `0x10000D3C8` raises event 0xB, whose handler `0x0889BEC0` simply calls the event-9 handler `0x0889B1A4`. So 0x6404 is the **unicast form of the same D+X game-message channel** as 0x6402, with identical D and X handling.
- **Wire layout.** Lobby header destination = the peer's MAC; X header destination = the same peer. Both use the existing registry conversion.
- **Delivery.** At PDP level PPSSPP still sends it via broadcast PdpSend; the lobby header destination does the filtering.
- **Why the lengths differ.** The X length varies by type: 70 = type 3 (X 0x18), 74 = type 15 (X 0x1C), 810 = types 2/16 (X 0x2FC).

### Nested types seen (PSP producer/consumer = native counterpart)

| Type | Carrier | Purpose (CONFIRMED path) | PSP / native payload | Readiness |
|---|---|---|---|---|
| 10 | 0x6402 | Movement (4B.4.6) | Unchanged. Runtime: bytes 0xA/0xD constant on both senders, 0xE–0xF zero, consistent with unwritten residue; 20-frame cadence (0.667 s median); headings span the 16-bit range | Conditionally ready |
| **14** | 0x6402 broadcast | **State request.** Producers `0x09A6DED0` (after syncSlots assigns new slots) and `0x09A7D698`. Consumer: local player → `0x09AB1378` / native `0x1002A8910`, which replies type 15 to the requester | No payload (X 0xD / 0x15) | Conditionally ready (header-only X) |
| **15** | 0x6404 unicast | **Current state reply.** Producer `0x09AB1378` / `0x1002A8910`. Consumer `0x09AB1290` / `0x1002A8868` sets current *and* target position and heading, applies state/motion via the vtable, and sets a 10-frame timer | 0x0 f32 X, 0x4 f32 Z, 0x8 u16 heading, **0xA u8 area/seat byte** (LbMgr+0x20 / +0x30, or seat pointer; written, not read by either consumer), 0xB state, 0xC motion, **0xD flag** (obj+0x10F8 / +0x1594 bit 0; read by both), 0xE–0xF unwritten | Conditionally ready: copy 0x0–0xD; zero 0xE–0xF |
| 2 / 16 | 0x6402 broadcast (chunk 0) / 0x6404 | **Guild-card exchange.** Event-9 cases 2/0x10 → GuildCard (`0x088FC934` / `0x1003D1E24`) → type-3 ack; chunks indexed 0–5 | PSP: 8-byte save ID + chunk of **0x2E0** (index 5: 0x218) from GameSys+0x67758 (total 0x1078). Native: chunk of **0x2DC** (index 5: 0x1C0) from GameSys+0x64ED8 (total 0x100C) plus a 2 × u32 trailer. **Layouts differ** | **Not ready.** Would need full guild-card structure mapping |
| 3 | 0x6404 | Guild-card chunk ack / next-index request | 3 × u32 (equal size) | Not needed without guild-card support |

**Visibility does not depend on the guild card.** The guild-card path stores into the GuildCard singleton and is started *after* join completion. No gating from the guild card into roster, slots or spawn was found (INFERRED absence). If the guild card is dropped, its own chunk/ack exchange stalls and nothing else is affected.

### Validated earlier schemas (runtime, PSP-only)

- **0x6201/0x6202:** the announce/reply pair has repeat 2 with the same sequence and transaction, the reply is unicast with status 0, and the D+B size is 206.
- **0x6101:** status 2 in the hall, 1 after leaving; the 0x8C seat byte was 0 throughout.
- **0x6205:** the departure is always followed at the same instant by 0x6101 status 1.
- **Type 10:** the fields vary as predicted.

PSP/native unit equivalence is still not established, because this traffic is PSP-only.

### Updated minimum two-participant hall set

| Stage | Messages | Classification |
|---|---|---|
| PRO membership | PRO CONNECT/BSSID | Required (existing) |
| Game roster (joiner and members) | 0x6201 → 0x6202 (members add the joiner via event 5; the joiner copies its table at join completion) | **Required** (VERIFIED runtime + CONFIRMED static) |
| Discovery of PRO peers missing from the table | 0x6003 → 0x6004 → 0x6005 | Conditionally required (not observed here) |
| Presence / keepalive | 0x6003 | Required (refresh flags; inactivity removal) |
| Visibility | 0x6101 status 2 (needed for slot assignment) | **Required** (CONFIRMED; runtime status transitions) |
| Initial placement | 0x6402 type 14 → 0x6404 type 15 | Conditionally required. Without it, type 10 updates position within 20 frames, but state/heading start from defaults |
| Movement | 0x6402 type 10 | Required |
| Departure | 0x6205 (+ 0x6101 status 1), PRO DISCONNECT | Required |
| Guild card | 0x6402/0x6404 types 2, 3, 16 | Observed; optional for the minimum prototype; not ready |

### Readiness (both directions unless noted)

- **0x6201 / 0x6202 / 0x6005:** conditionally ready (4B.4.7 contract).
- **0x6101:** conditionally ready.
- **0x6402 type 10:** conditionally ready.
- **0x6402 type 14:** conditionally ready. X header conversion only: 13 ↔ 21-byte X; datagram 59 ↔ 77.
- **0x6404 type 15:** conditionally ready. 0x6404 header with unicast destination via registry; X 0x1C ↔ 0x24; datagram 74 ↔ 92; payload copy 0x0–0xD, zero 0xE–0xF.
- **Guild-card types:** not ready (excluded).
- **Shared remaining runtime assumptions:** coordinate/heading units, and the PSP name repertoire beyond ASCII.

**Recommended Stage 4B.5 scope (separately authorized).** Add disabled-by-default schemas for:
- rows 4/5/6 (0x6005/0x6201/0x6202) and row 8 (0x6101);
- row 10 (0x6402) types 10 and 14;
- row 12 (0x6404) type 15.

All other X types stay rejected. Use golden fixtures from both local corpora. Then run a separately authorized bridged runtime test. Its first success criterion is the remote hunter appearing; its secondary check is coordinate/heading units.

## Stage 4B.5 experimental implementation

**Capability gate.**
- `LobbyContext::experimental_hall` (default `false`, [lobby_codec.hpp](../mhnet/include/mhnet/lobby_codec.hpp)) is consulted only when a record misses the existing 17-schema allowlist.
- With the gate off, every behaviour is unchanged, including `inspect_lobby_datagram_layout` (which never enables it). Session never sets it.
- `SyntheticLobbyRecordStream` treats the flag as part of its stream policy, so changing it mid-stream yields `invalid_state`.
- The gate is codec-only: it enables no PDP/PTP send, native delivery or game synchronization.

**Supported variants (exact).**

| Key | Family / kind | Repeat | Destination | Status allowed | PSP ↔ native body | Datagram |
|---|---|---|---|---|---|---|
| 0x6005 | 2 / 0x10 | 2 | unicast | 0 | 182 ↔ 208 (D+B) | 206 ↔ 242 |
| 0x6201 | 2 / 0x10 | 2 | broadcast | 0 | 182 ↔ 208 | 206 ↔ 242 |
| 0x6202 | 2 / 0x10 | 2 | unicast | 0 or 0x8072 (hall full) | 182 ↔ 208 | 206 ↔ 242 |
| 0x6101 | 2 / 0x10 | 5 | broadcast | 0 | 162 ↔ 188 (B) | 186 ↔ 222 |
| 0x6402 type 10 | 1 / 0x10 | 0 | broadcast | 0 | 50 ↔ 58 (D+X) | 74 ↔ 92 |
| 0x6402 type 14 | 1 / 0x10 | 0 | broadcast | 0 | 35 ↔ 43 | 59 ↔ 77 |
| 0x6404 type 15 | 1 / 0x10 | 0 | unicast | 0 | 50 ↔ 58 | 74 ↔ 92 |

**Field-level behaviour.**
- **Header:** the existing conversion applies. Family/kind/key/transaction/status are copied; the destination goes through the registry (broadcast FF×6 ↔ twelve-X sentinel); repeat, unassigned and sentinel bytes are relocated. The sequence prefix is preserved.
- **Descriptor:** BE16 must be 18. All 18 bytes are copied unchanged after validation: a NUL is required within the 9 LE16 units. PSP → native also requires well-formed UTF-16 before the NUL: every high surrogate must be followed by a low surrogate, and lone or unpaired surrogates are rejected. Native → PSP accepts only units 0x20–0x7E before the NUL. Nothing is ever substituted.
- **Minidata (shared by 0x6101 and the participant records):**
  - The length must be exactly 0xA0 (PSP) or 0xBA (native).
  - Bytes 0x00–0x78, including the 64-bit save ID at 0x71, are copied verbatim.
  - 0x79–0x7B are zero-filled.
  - PSP 0x8C (seat claim) is dropped toward native and synthesized as 0 toward PSP.
  - Flag 0x9E ↔ 0xB8 and status 0x9F ↔ 0xB9 are relocated.
  - Status must be ≤ 5.
  - Stage4D.1.2 identifies the room byte0x93 ↔ 0xA3 and room-owner MAC0x98–0x9D ↔
    registered alias0xA8–0xB7. These are converted by the common B codec; unset identity stays
    zero, broadcast/unknown owner fails. All remaining unknown gap bytes are **rejected**.
    See [hunter quest-state correction](STAGE4D1_2_HUNTER_QUEST_STATE.md).
- **Nested X:**
  - The BE16 length must match the type: PSP 12+payload, native 20+payload.
  - The type is little-endian 32-bit: 10 or 14 in 0x6402, 15 in 0x6404.
  - The nested destination must byte-equal the outer destination and is converted with it.
  - The PSP X pad (2 bytes) is dropped, or synthesized as 0.
  - Type 10 copies payload 0x0–0x9, 0xB and 0xC, and zero-fills 0xA, 0xD, 0xE and 0xF.
  - Type 15 copies 0x0–0xD and zero-fills 0xE–0xF.
  - Type 14 zero-fills its single residue byte.
- **Numerical values:** types 10 and 15 reject a NaN or infinite X/Z (exponent bits all ones), in both directions. Every finite value, including denormals and ±FLT_MAX, is copied bit-exactly; no range is assumed. f32 coordinates and the u16 heading are copied **unchanged**. That is a provisional, experimental assumption; no scaling is applied.

**Rejections.**
- `unsupported_schema`: gate off; wrong nested type for a correctly sized message (for example 0x6402 type 15, or 0x6404 type 10).
- `malformed_record`: wrong body/D/B/X length; repeat or status mismatch; broadcast/unicast mismatch; nested/outer destination mismatch; no name terminator; malformed UTF-16 toward native; non-ASCII name toward PSP; non-finite X/Z; status > 5; nonzero unknown minidata bytes; trailing bytes.
- `too_large`: the guild-card types 2/16 (body above the existing 768-byte cap).
- Type 3 is rejected for size.
- Identity failures reuse the existing results (`missing_membership`, `stale_generation`, `local_identity`).
- Datagrams stay atomic: any rejected record discards the whole datagram output.

**Intentional information loss.** PSP seat claim; PSP X pad bytes; unwritten payload bytes (type 10: 0xA, 0xD, 0xE–0xF; type 15: 0xE–0xF; type 14: residue byte); minidata 0x79–0x7B.

**Guild card.** Types 2, 3 and 16 stay unsupported. No acknowledgements are synthesized.

**Verification (offline).**
- **New suite `mhnet.hall_codec`: 453 checks.** It covers both directions for all variants, the gate being off by default, name validation, accept/full status, status values 0–5 and rejection of 6, save-ID preservation, seat-loss round trip, residue zeroing, type 14 in both directions, the type-15 reply, UTF-16 surrogate validation, non-finite coordinate rejection, broadcast/unicast and nested-destination validation, lengths and truncation, guild-card rejection, mixed-datagram atomicity, stale/local/missing/removed identities, and stream policy.
- **Local-only real corpora** (gitignored `local/stage4b5/`; both captures, 851 datagrams):
  - Every authorized variant translates PSP → native → PSP: 402 × 0x6101, 249 × type 10, 2 each of 0x6201/0x6202/type 14/type 15, plus the existing 0x6003/0x6205.
  - Exact round trips everywhere except the documented losses. Differing bytes occur only at minidata 0x8C (8 records, the 4B.4.2 capture), the X pad, and payload 0xA/0xD.
  - Guild-card datagrams (24) are rejected.
  - This shows codec consistency on real PSP bytes. **It is not native game acceptance.**

**Requirement for the PDP bridge (implemented in Stage 4B.6 as the `receive_lobby` local-recipient check and the bridge's unicast destination check).** Codec membership checks validate that the source and destination identities are current registry members. They do **not** establish that a translated datagram should be delivered to a particular local recipient. The bridge must validate local recipient routing independently: whether the converted destination identity is the locally bridged endpoint, broadcast fan-out targets, and that nothing is echoed back to its own source. Only then may it deliver.

**Remaining runtime assumptions.**
- Coordinate and heading units are identical on both builds.
- The PSP name repertoire beyond ASCII is unknown.
- The native game accepts these records in the traced lifecycle.
- Hall slotting follows minidata status 2.

**Proposed bridged-runtime acceptance criteria (future, separately authorized).**
1. Bridge one PSP (PPSSPP) and one native participant in MHP2Q0nn.
2. Each side shows the other's hunter, with the correct name, after 0x6201/0x6202 and 0x6101 status 2.
3. Movement and turning stay consistent, with no snapping drift attributable to units.
4. A voluntary 0x6205 removes the hunter on the other side.
5. No unsupported record is forwarded, and the guild-card exchange is observably dropped without breaking the hall.

## Stage 4B.6.2 live runtime evidence

- **0x6201 → 0x6202 (rows 5/6), PSP game behaviour (VERIFIED, one live run):** actual MHFU in PPSSPP accepted a translated synthetic 0x6201. It carried lobby status 1 and the hunter template, and was sent as a single copy with prefix 1 and transaction 1. The game answered with a unicast 0x6202 status 0 carrying its own lobby status 2, and resubmitted that reply (repeat 2) about 266 ms later. This confirms at runtime the static contract that the 0x6201 receiver always replies, and that a native-built record passes the PSP game's receiver after translation. Details: [STAGE4B_HALL_DIAGNOSTIC.md](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b62-live-result).
- **Live PSP → native translation:** 0x6101, 0x6402 type 10, 0x6003 and 0x6202 from the live game all translated with zero rejections.
- **0x6205 (row 7):** a native 0x6205 reached the game as a 24-byte datagram. Its game-level effect was not observed. Read after PPSSPP processed the PRO disconnect, it is the INFERRED trigger of a lingering emulator peer entry. That entry belongs to PPSSPP, not the game protocol.
- **Visibility path:** the 4B.4.8 joiner sequence (0x6003 → type 14/15 → 0x6101 status 2 → member type 14 → joiner type 15) is the basis of the [Stage 4B.6.3 proposal](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63-proposed-minimum-visibility-diagnostic-superseded-by-4b63a).

## Stage 4B.6.3B live runtime evidence

- **Visibility path (VERIFIED, two live runs):** a native-built 0x6201 status 1, then 0x6003 presence, then 0x6101 status 2 (hunter template), translated to PSP, made actual PSP MHFU render and list a synthetic hunter.
- **Game responses:** the member sent a type-14 state request 0.82–0.83 s after the first status 2, the same delay as the 4B.4.8 reference. MHNet's type-15 reply (the observed entry-spawn pose) was accepted.
- **Entry notice:** "has entered the Gathering Hall" appeared at the 0x6201 receipt, before status 2. That is consistent with event 5 (participant record) driving the notice and status 2 driving rendering (INFERRED from timing).
- **Departure:** 0x6205 followed by 0x6101 status 1 produced "has left the Gathering Hall" and removed the hunter.

Details: [STAGE4B_HALL_DIAGNOSTIC.md](STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63b-live-visibility-result).

## Current seat field correction (I8 r2)

The historical no-native-seat inference above is superseded: PSP minidata0x8C maps to native
0x92, one-byte index+1; zero clears. Native1002A8B04 writes participant+0xBA, and occupancy
reads LobbyNet+0x7FA. Both directions now preserve the field, including embedded participants.
See ORIGINAL_MULTIPLAYER_LOGIC.md seat-reservation correction for X11/12/13 routing/fields.
No other minidata padding validation is relaxed. Physical acceptance pending; no tests run.
