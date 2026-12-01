# Stage 4C.3B.2: Native Lobby Packet Corpus Analysis (Physical Dry Run)

**Status:** done (read-only offline analysis of the approved physical dry run; approved and
committed). No codec changes, no live UDP, no IPA work. Base: `0816530`.

The dry run itself was operator-executed with the 4C.3B dry-run IPA (`4C.3B-1`). This document
analyses the original evidence only. **It does not establish mutual hunter visibility** — the
dry run translates outbound datagrams offline and receives nothing; visibility is 4C.3C/4C.3D
work.

## 1. Evidence and integrity

| File (gitignored `multiplayer/local/stage4c3b2/evidence/`) | Size | SHA-256 |
|---|---:|---|
| `mhnet-lobby-20261201T222825Z-34671.cap` | 157,199 B | `6a749c8f3a3c5ba84e7f034d23ba42e3512d6eaa36b691bd3f508a04ecfb4744` |
| `mhnet-native-20261201T222743Z-34671.log` | 81,737 B | `f3d3a85c68dcb54918271a6f1c07f4412ee70822ed5e2d20b5153d3c43843177` |

Capture parsed with the exact `LobbyCapture` writer format (`MHNLCAP1` v1 header; 40-byte
little-endian record headers). **1,073 records; the last record ends exactly at EOF; every
record's declared size equals 40 + native + psp; sequences strictly monotonic 1 → 1073; no
partial tail.** No hunter names, persistent save IDs or raw payload bytes appear in this
document; the raw evidence stays local and excluded from Git.

## 2. Diagnostic log correlation — CONFIRMED

`loaded "4C.3B-1"`; `install status=0 hooks=37`; `config status=0 hall=24000 peers=1`;
`lobby_udp requested=1 effective=1 capture=1 "dry_run"`; `lnprobe.enabled value=0`;
`backend.selected mode=2 "mhnet"`. Two joined generations, both `roster=2`, flag 2,
`pro_joined=1`, `rejected_peers=0`; matchmaking ≈ 166.9 ms and 133.5 ms (consistent with the
4C.2.4E 166.7 ms). Zero `owner.start_failure`; zero `udp.dropped` — every game send in both
sessions was a well-formed port-10000 lobby datagram. Final owner counters match the capture
exactly: `dequeued=1073 translated=144 rejected=929 stale_gen=0 stale_peer=0 flushed=0
high_water=3 data_plane=0`. Two graceful confirmed local closures (`graceful=2,
local_closes=2, terminal=2, uncertain=0, lost=0`). `data_plane=0` throughout (the §10.6
absence-of-transport evidence, supported by the build-level audit of `4C.3B-1`: no
`PdpSocketIo`/`PdpBridge` linked, no datagram syscalls imported).

## 3. Packet census and rejection reasons — CONFIRMED

| Key | Translated | Rejected | Rejection detail |
|---|---:|---:|---|
| `0x6003` keepalive | 32 (34→24 B) | 0 | — |
| `0x6005` participant | 4 (242→206 B) | 0 | — |
| `0x6201` announce | 4 (242→206 B) | 0 | — |
| `0x6101` status/minidata | 61 (222→186 B) | 0 | — |
| `0x6402` message | 43 (92→74 B, all nested type 10) | 929 | three variants below |
| Total | **144** | **929** | |

Status resolution against `lobby_codec.cpp`: **24 `too_large`** — body > `kMaxLobbyBodyBytes`
(768) at the first gate (l. 172); **20 `malformed_record`** — a `0x6402` body matching neither
the type-10 slot (58) nor the type-14 slot (43) (l. 155); **21 `unsupported_schema`** — valid
body shape but nested LE32 type not 10/14 (l. 342).

## 4. Field-by-field validation of the 144 translated datagrams — CONFIRMED, 144/144

Every translated record matches the codec contract exactly: BE32 datagram sequence preserved;
family/kind/key preserved; trailer/repeat relocated; broadcast alias → `FF×6` + zero pad;
`0x6005/0x6201` D descriptor (18 B, the local hunter's identity block — content verified
equal, never printed) with minidata `0x00..0x78` verbatim and flag/status relocated to
`0x9E/0x9F` (≤ 5); `0x6101` minidata 186→160 with `0x00..0x78` verbatim (including the
persistent save-ID bytes, copied per contract and not reproduced here), native `0x7C..0xB7`
zero, PSP tail zero-filled; `0x6402` type 10 with X lengths 36/28, nested destination
repeating the outer, finite f32 X/Z, payload `0..9` and `0xB..0xC` verbatim and the unwritten
`0xA, 0xD..0xF` zero-filled. This is the first live confirmation, at native scale, that every
family the 4B static model predicted arrives exactly as modeled.

## 5. Resolved: the reported 0x6101 translated length (202 vs 186)

The original capture record settles it: all 61 translated `0x6101` records carry
`native_size=222, psp_size=186`. The distinction is **body length vs total datagram length**:
the PSP body is 2 + 160 = **162** bytes; the PSP record is 20 + 162 = **182**; the total PSP
**datagram** — including the retained 4-byte BE32 prefix — is **186** bytes. A figure of 202
that appeared in one working summary was an arithmetic error; the codec implementation
(`hall_body(minidata) = 2 + kPspMinidata`, 20-byte PSP header) and the capture agree on 186,
matching the 4B-documented PSP `0x6101` datagram size.

## 6. The rejected 0x6402 variants — types 20, 22 and 2

All three carry family/kind `1/0x10` exactly as the hall schema expects and a single distinct
D descriptor (the local hunter's own), so they are the game's own broadcasts, not foreign data.

| Variant | Count | Body | Nested type | Status | Structure |
|---|---:|---:|---|---|---|
| 77 B | 869 | 43 (the type-14 slot shape) | **20** | 21 (type gate) | D(2+18) + X(2+4+16+**1-byte payload**); ~30 Hz burst cadence; mostly broadcast, some unicast; payload byte sweeps smoothly across 0–255 with dense bands — position/fraction-like |
| 142 B | 58 | 108 (no modeled shape) | **22** | 20 (body-size gate) | D + X with a ~66-byte payload |
| 824 B | 2 | 790 (> 768) | **2** | 24 (size cap) | D + X with a ~748-byte payload |

**Cross-platform comparison (CONFIRMED by re-parsing the 4B.4.8 two-player PSP reference,
`stage4b48/decoded.json`, 835 packets):** the PSP sent `0x6101`×394, `0x6402`×248 — nested
types **10 ×245, 14 ×2, 2 ×1** (body 786) — `0x6003`×162, `0x6404`×25,
`0x6201/0x6202/0x6205`×2 each. The native game's outbound mix is **93% type-20 traffic never
present in the PSP reference**; its periodic refresh is type 20 at ~30 Hz, whereas the PSP's
is `0x6101`@~2 s + `0x6003` + type-10 movement@0.67 s, and the native's `0x6101`/`0x6003`
counts are far sparser (61/32). Type 14 is never sent by the native build. Type 2 appears on
**both** platforms (bodies 790/786) and is rejected by the same 768-byte cap in both directions
— the guild-card family. The 4B static ruling stands: types `0/2/16/5/18/19–22` stay rejected
because their handlers live in the overlay absent from local artifacts
([4B.4.4 research](STAGE4B_LOBBY_SCHEMAS.md#stage-4b44-semantic-research)); the native
consumer accepts types ≤ 0x17, so types 20/22/2 are legitimate protocol messages with
unproven layout equivalence. **No codec change is authorized or made; all unsupported
families remain rejected.**

## 7. Semantics confidence

- **CONFIRMED:** capture integrity; log correlation; census; rejection statuses and their
  code locations; nested types 20/22/2 by direct byte read; all field-level transforms
  (§4); the `0x6101` 186-byte total; the PSP reference type census.
- **INFERRED:** type 20 is the native's high-frequency position/animation micro-update
  (from the ~30 Hz cadence and the sweeping single payload byte) — its meaning is unproven;
  movement smoothness in 4C.3D would otherwise ride on the 0.67 s type-10 cadence (which
  4B.6.4B already demonstrated visually).
- **UNKNOWN:** the cross-platform semantics and layout equivalence of types 20 and 22; how a
  PSP consumes them (overlay absent); whether the native game emits `0x6202` replies upon
  receiving real announcements (only observable in 4C.3C).

## 8. What this does and does not establish

The corpus proves the native game emits the full 4B-established minimum visibility set —
`0x6201`, `0x6005`, `0x6101`, `0x6003`, type-10 movement — and that the codec translates
every one of them byte-exactly. It does **not** prove mutual hunter visibility: nothing was
transmitted or received. The rejected families are outside the minimum set per the working
two-player PSP reference. Visibility, the `0x6202` reply path, and the PSP-side consumption of
types 20/22 remain open for 4C.3C/4C.3D.

## 9. Lifecycle evidence and outstanding prerequisites

**Gained (live):** immediate re-entry after leaving with the same MAC — generation 1 closed
gracefully (~11.4 s), background/foreground cycle, generation 2 re-entered and joined in
133.5 ms, sustained ~26 s; two graceful confirmed local closures; sustained-session
accounting with zero overflow, zero stale and zero flushed entries at high-water 3 of 32;
`data_plane=0` throughout.

**Still outstanding (the §9.7 gate, unchanged and mandatory before any live UDP):** the
PSP side leaving and rejoining while the iPad stays; cancel in every phase (only
joined-phase cancels observed); uncertain close (host-test-only by nature); termination
shutdown (absent from this log); plus the stabilization ledger items. The diagnostics
incident that preceded this successful run is recorded separately in
[STAGE4C3B2_DIAGNOSTIC_RETENTION_AUDIT](STAGE4C3B2_DIAGNOSTIC_RETENTION_AUDIT.md).
