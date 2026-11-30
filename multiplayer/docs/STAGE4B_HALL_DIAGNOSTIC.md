# Stage 4B.6.1 — bounded active Gathering Hall diagnostic

## Status

**Implemented and verified offline and on isolated loopback only.** The diagnostic has **not** been run against PPSSPP, MHFU or a live PRO server. The live experiment is Stage 4B.6.2 and needs separate authorization ([command template](#stage-4b62-live-command-template-not-executed)).

The question it is built to answer: does an actual PPSSPP MHFU game accept a translated **0x6201** hall-entry announcement and answer with **0x6202**?

Evidence labels follow the project convention: CONFIRMED (static), VERIFIED (runtime), INFERRED, UNKNOWN, PROPOSED. Message semantics come from [STAGE4B_LOBBY_SCHEMAS.md](STAGE4B_LOBBY_SCHEMAS.md) (Stages 4B.4.7 and 4B.4.8) and the bridge contract from [TRANSPORT_ADAPTATION.md](TRANSPORT_ADAPTATION.md#stage-4b6-owned-real-pdp-bridge).

## 1. Architecture

The diagnostic is a new, explicit **active mode of the existing `mhnet_pro_probe`** (`--hall-announce`). It adds no transport, registry or game protocol engine.

| Reused component | Role here |
|---|---|
| `ControlSocket` | TCP PRO control owner (LOGIN, SCAN, CONNECT, DISCONNECT, heartbeat), unchanged |
| `Session` + `PeerRegistry` | Membership, generations, routing and translation authority, unchanged |
| Shared-peer verification (`expected_peer_active`) | Existing-group check and current expected peer, unchanged |
| `PdpBridge` + `PdpSocketIo` | Real UDP 10000/20001, codec translation, local send results |
| Experimental lobby codec | 0x6201/0x6202 translation behind `experimental_hall` |

**Minimal extensions.**
- `ControlSocket::create(..., SimulatedTransportIo& data_io)` is a second factory. Only an owner created this way exposes its `Session` through `data_plane_session()`, so a `PdpBridge` can bind to it. The default factory keeps the fail-closed `ClosedDataIo` and returns `nullptr`.
- `tools/hall_announce.{hpp,cpp}` builds the two outbound native records, checks them offline through the real codec, and inspects translated native datagrams read-only.
- `pro_probe.{hpp,cpp}` adds the options, the active flow, the `HallReport` result and the structured report.

**Flow** (`Driver::hall_cycle`):
1. The existing flow runs unchanged: connect, LOGIN, SCAN, require exactly one scan match for the group, CONNECT, expected peer active.
2. Open the bridge (`experimental_hall=true`) on the exact `--source-ip` (127.0.0.2), ports 10000 and 20001.
3. Receive-only verification window (`--observe-ms`): membership must stay current; translated traffic is summarized.
4. Settle: pump until a pump reads nothing new, so a datagram already queued cannot be read after the announcement.
5. Transmission gate: exactly one active nonlocal peer in the current generation, it is the expected MAC and IPv4, the BSSID matches the scanned group, the bridge is open. Otherwise abort with nothing sent.

   **The same restriction is enforced continuously from the gate until departure completes:**
   - in every tick, after control processing and *before* the bridge pumps queued physical sends;
   - before every application submission (announcement copies and departure);
   - in every wait predicate of the announce, response and departure phases.

   If it breaks, every not-yet-completed announcement or departure is cancelled before it can be pumped. The run then fails. The report records `membership_change=before_announcement|after_announcement` (relative to the first local announcement send), the reason, and the number of cancelled sends. Causes and outcomes:
   - an unexpected peer joined or replaced the expected one, or the group changed: verdict `membership_changed`, and the 0x6205 departure is not sent, because a broadcast would reach the new peer (PRO DISCONNECT still removes the joiner);
   - the expected peer left: verdict `peer_lost`;
   - the generation changed: verdict `session_invalidated`.

   No announcement or departure can therefore reach an unexpected peer. The bridge also refuses any submission whose fan-out is not exactly one destination.
6. Submit announcement copy 1 through `PdpBridge::submit_lobby` and wait for its local send result.
7. Response window (`--response-ms`, measured from copy 1's local completion). Copy 2 is sent only under the [repeat policy](#4-sequence-transaction-and-repeat-policy).
8. Bounded application departure (0x6205) when an announcement may have reached the game ([section 7](#7-cleanup-and-terminal-paths)).
9. Close the bridge, then the existing PRO DISCONNECT and socket cleanup.

**Tick ordering** (bridge contract): `ControlSocket::step` (control I/O and `Session::advance_time`) → control event drain → `PdpBridge::pump` → `drain_sends` → `receive_lobby`. Draining send results before reading means a reply read in the same pump as the send counts as after the announcement. Waits are at most 20 ms and poll only the control descriptor, so UDP is serviced at least every ~20 ms and latency figures have that granularity.

## 2. Activation requirements

All of these are required, and validation completes before any socket opens. `--dry-run` prints the configuration and the offline construction report without opening sockets.

| Requirement | Option |
|---|---|
| Socket opt-in | `--execute` |
| Active mode | `--hall-announce` |
| PRO server | `--server 127.0.0.1 --port <port>` (loopback only, as before) |
| Exact local bind (TCP source and both UDP binds) | `--source-ip 127.0.0.2` |
| Product | `--product ULUS10391` (the only supported product) |
| Expected room/group, which must already exist | `--room-family Q --room-index <n> --require-existing-group` |
| Local synthetic participant | `--mac <locally administered unicast>` |
| Expected remote peer | `--expect-peer-mac <MAC> --expect-peer-ip <IPv4>` |
| Direct PDP, zero port offset | `--pdp-port-offset 0` |
| Experimental hall capability | `--experimental-hall` |
| Permission to transmit | `--allow-hall-announce-transmission` |
| Hunter fields: exactly one of a local template (preferred) or the zero acknowledgement ([details](#hunter-data-template)) | `--hunter-template <local file>` **or** `--accept-unverified-zero-hunter-fields` |
| One cycle, no receive-only capture | `--cycles 1`, no `--pdp-receive` |

Bounds: `--hall-name` 1–8 printable ASCII characters (default `MHNet`); `--announce-copies` 1–2 (default 2); `--response-ms` 500–10000 (default 3000); `--overall-ms` 1000–60000 and greater than observe + response (default 30000); `--hall-max-datagrams` 1–1024 (default 128).

Without `--hall-announce`, every hall option is rejected. The existing legacy, shared and `--pdp-receive` modes stay receive-only; tests confirm they open no bridge socket and send no UDP even when a bridge seam is supplied. No peer identity, room or group is inferred.

## 3. Participant construction and field provenance

Both records are built from synthetic data only. No captured packet is replayed, and no real hunter name or save ID is used.

**0x6201 native datagram (242 bytes; 206 bytes after PSP translation).**

| Field | Value | Provenance |
|---|---|---|
| Sequence prefix | BE32 1 | VERIFIED: the joiner's 0x6201 in the 4B.4.8 capture carries prefix 1 after join start. Receivers accept any strictly newer nonzero prefix (CONFIRMED) |
| Family / kind / key | 2 / 0x10 / 0x6201 | CONFIRMED (row 5) |
| Body length | 208 native (182 PSP) | CONFIRMED |
| Transaction | 1 | VERIFIED (same capture) |
| Status | 0 | CONFIRMED (only 0x6202 carries a nonzero status) |
| Destination | Broadcast (twelve `X` + 4 NUL ↔ FF×6) | CONFIRMED |
| Repeat | 2 | CONFIRMED / VERIFIED |
| Descriptor | `BE16(18)` + name as LE16 units, NUL-terminated, zero-padded | CONFIRMED layout. Name is operator-chosen printable ASCII (the codec's native→PSP rule) |
| Minidata length | `BE16(0xBA)` | CONFIRMED |
| Minidata 0x00–0x70 (game-owned hunter fields) | Local template (`--hunter-template`), or zero with the explicit acknowledgement | Template: VERIFIED identical in every observed record of two unarmored hunters and an earlier session ([hunter-data template](#hunter-data-template)). Zero: UNVERIFIED |
| Minidata 0x71–0x73 (save ID bytes 0–2) | Local MAC bytes 3–5 | CONFIRMED generator rule (PSP `0x08853C88`: WLAN MAC bytes 3–5) |
| Minidata 0x74–0x78 (save ID bytes 3–7) | zero | Original value is RTC date/system bits whose encoding is UNKNOWN. No consumer on the 0x6201 → 0x6202 path reads it |
| Minidata 0x79–0x7B | zero | CONFIRMED unwritten (the codec rejects nonzero) |
| PSP seat claim 0x8C | 0 (codec-synthesized) | CONFIRMED (0 = no claim) |
| Lobby flag 0xB8 | 0 | CONFIRMED (0 at enter) |
| Lobby status 0xB9 | **1** | VERIFIED: the joiner's 0x6201 carries status 1. **Never 2**, so no remote slot assignment or hunter spawn is requested |

**0x6205 native datagram (34 bytes; 24 PSP).** Header only, family 2, kind 0x10, broadcast, repeat 0, status 0, prefix 0 (VERIFIED: departures are single-send with prefix 0), transaction 2 (INFERRED: the next value of the shared counter).

**Offline check.** Before any socket opens, both records go through `translate_lobby_datagram` (native→PSP) with a private registry holding the local identity and the expected peer. The PSP sizes must be exactly 206 and 24, and the PSP→native round trip must reproduce identical bytes.

### Participant record blocker

There is **no evidence-backed value** for the game-owned minidata bytes 0x00–0x70. Real hunters carry nonzero save-derived fields there (equipment/appearance-like; layout CONFIRMED, meanings UNKNOWN). Zero was **not** chosen because the codec accepts it. The evidence that bounds the risk:

- **CONFIRMED (static):** the 0x6201 receiver (PSP `0x088AF500`) checks only hall capacity, adds the sender to its low-level table and **always** replies 0x6202. The reply does not depend on minidata contents.
- **CONFIRMED (static):** hunter spawn requires syncSlots to see a minidata status of 2–4. Status 1 never reaches the traced spawn path.
- **UNKNOWN:** the event-5 roster add stores the record. Other game readers of a status-1 record (for example menus or notices) were not traced and could read the zero fields.

Without a template, transmission needs the explicit `--accept-unverified-zero-hunter-fields` acknowledgement; otherwise validation fails with `participant record blocker` before any socket opens. The refinement below removes the need for it.

### Hunter-data template

**Corpus analysis (VERIFIED, Stage 4B.4.8 capture plus the Stage 4B.4.2 corpus; raw data stays in ignored `multiplayer/local/`).**
- Compared region: game-owned minidata 0x00–0x70 in every participant and minidata record. Senders: the two PPSSPP hunters of the two-player capture (separate saves on separate PPSSPP instances, both unarmored per the operator) and the 4B.4.2 peer.
- Records: 2 × 0x6201 (status 1), 2 × 0x6202 (status 2), 394 × 0x6101 (statuses 1 and 2) and 8 × 0x6101 from 4B.4.2.
- **The region is byte-identical across both hunters, all three keys, both statuses, the whole 107 s capture and the earlier session.** Only the save ID (0x71–0x78) differs between hunters, and the descriptor carries the names.
- **Empty armor slots:** each of the five u32 values at 0x05–0x18 is `0xFFFFFF00` (bytes `00 FF FF FF`). INFERRED: these are the five armor slots and `0xFFFFFF00` is the empty value. **Zero is therefore not "no armor"**, which confirms that zero-filling was unsafe.
- **Other fields:** a nonzero equipment-like entry at 0x1C–0x22 (identical for both hunters, plausibly the same weapon) and byte 0x6E = 2 (identical; this refutes the earlier HYPOTHESIS that 0x6E belongs to an identity run). 0x00–0x04, 0x19–0x1B, 0x23–0x6D and 0x6F–0x70 are zero.
- **Unsuitable content:** none found. No embedded identity (the only identity-derived bytes are the save ID, which the template excludes), no PSP RAM pointers (no 0x08/0x09xxxxxx values), no transient state (no change over time, status, key or sender).
- **Cross-platform:** native and PSP builders write the same offsets from the same relative save layout (CONFIRMED offsets, INFERRED value domains). For this diagnostic the question does not arise: the codec copies 0x00–0x78 verbatim, so the receiving PSP game sees exactly bytes a PSP game produced.

**Implementation.**
- `multiplayer/tools/extract_hunter_template.py` (stdlib only, no sockets) selects the first observed **status-1 0x6201** record, checks that every record from that sender carries the identical region, and writes only the 113 bytes 0x00–0x70 to an ignored path (the output and provenance paths are resolved, following symbolic links and `..`, and must lie strictly inside the repository's real `multiplayer/local/` directory; an existing symbolic-link output is rejected; `multiplayer/tools/test_extract_hunter_template.py` covers traversal, outside, root, directory-link, file-link and dangling-link cases) with a provenance file (SHA-256 of source and template). The current template is `multiplayer/local/stage4b61/hunter-template.bin`; 186 records were checked identical.
- `--hunter-template <file>` loads it, reading at most 114 bytes. Validation: exactly 113 bytes, builder gap 0x19–0x1B zero, not all zero (all-zero must use the explicit acknowledgement). The report shows the nonzero count and how many armor slots hold the empty value (5/5 for the current template).
- Only 0x00–0x70 come from the template. Name, save ID, flag, status 1, seat, identities, headers, sequence and transaction are still constructed independently. No packet is replayed.
- `--hunter-template` and `--accept-unverified-zero-hunter-fields` are mutually exclusive, and one is required. All other gates, budgets and cleanup are unchanged.
- The template and its provenance stay gitignored. Tests use an invented template in the same structural form.

**Is the existing capture sufficient?** Yes for Stage 4B.6.2. The diagnostic needs one well-formed status-1 hunter record that a PSP game already accepted, and the template is exactly that region from an accepted 0x6201. A further experiment would not change the 0x6201 → 0x6202 test.

**Optional later experiment (not needed now).** Use the same hunter with exactly one armor piece equipped (for example a head piece), then capture as in Stage 4B.4.8. It would answer:
- which u32 slot corresponds to which armor piece;
- whether `0xFFFFFF00` is the empty sentinel (only that slot should change);
- how an equipped piece is encoded.

That matters later, for native → PSP equipment fidelity and visible hunters, not for this diagnostic.

## 4. Sequence, transaction and repeat policy

- **Application-level repeat** is the native sender queue resubmitting one record repeat-count times, about 250 ms apart (VERIFIED: 250–272 ms), with identical bytes, prefix and transaction. In the capture, two 0x6201 frames produced one 0x6202 record (itself sent twice), consistent with receivers rejecting a non-newer prefix.
- **Policy:** at most 2 copies (= repeat byte), byte-identical. Copy 2 is submitted only if no verified 0x6202 (accepted or hall-full) has arrived 250 ms after copy 1's local completion, and only after copy 1's result is known. `--announce-copies 1` disables copy 2. Copy 2 is loss recovery inside the native envelope, never a new announcement.
- **Transport retries are separate.** A would-block send is retried inside the bridge until its write timeout. That is one physical datagram at most, never a second application copy. The bridge never generates repeats.
- **No automatic retry of the experiment.** There is one cycle and one bridge lifetime per command.
- **Transaction correlation is not required.** In the capture, 0x6202 carries the member's own counter (0x012a against the announcement's 0x0001), so nothing echoes the announcement transaction.

## 5. Response criteria

A **verified acceptance** requires all of the following:
- a datagram received from the bridge after copy 1's local send completed;
- the current membership generation;
- source MAC equal to `--expect-peer-mac` (resolved by the bridge from the expected IPv4);
- PSP→native translation succeeded under the experimental gate;
- key 0x6202;
- native destination equal to the local alias;
- a well-formed participant body (descriptor NUL within 9 units, lobby status ≤ 5);
- header status 0.

**Outcome classes**, in the order they are decided:

| Verdict | Meaning |
|---|---|
| `accepted_response` | Verified 0x6202 status 0, and no conflicting hall-full reply |
| `hall_full` | Verified 0x6202 status 0x8072 (the game declined; it does not add the sender) |
| `no_response` | Response window expired. The report counts translation rejections, rejected sources, wrong recipients and unrelated keys that may explain it |
| `aborted_before_transmission` | Bridge open failed, the receive budget ran out, or the transmission gate failed |
| `send_failed` | Copy 1's local UDP send failed; nothing was transmitted |
| `peer_lost` | The expected peer left the PRO roster after transmission |
| `session_invalidated` | Control loss, membership generation change or bridge degradation |
| `cancelled` | SIGINT/SIGTERM |
| `membership_changed` | An unexpected peer joined or replaced the expected peer, or the group changed, after the gate. Reported as before or after the first announcement was sent |
| `failed` | Anything else, including conflicting replies or the overall deadline |

Unrelated keys (0x6101, 0x6003, type 10 and so on), stale generations, other senders, other recipients, malformed bodies and **any 0x6202 read before transmission** are counted separately and never satisfy the criterion.

**Strength of the conclusion.** A verified reply is **strong evidence, not causal proof**, for two reasons:
- The protocol has no correlation token, and transaction values are not correlated (by design, no such assumption is made).
- **Processing order cannot establish physical arrival order.** "After the announcement" means the datagram was read in a pump after the announcement's local send result was drained. A datagram that physically arrived between the final settle pump and the send is indistinguishable. No kernel timestamps are used.

Statically, a game emits a unicast 0x6202 to a MAC only in response to that MAC's 0x6201 (CONFIRMED receiver), which makes an unrelated match implausible. **For the live experiment, independent PPSSPP SCENET log corroboration is mandatory, not optional**: MHNet's verdict alone does not establish acceptance.

## 6. Maximum outbound traffic

| Message | Max physical datagrams | Destination |
|---|---|---|
| 0x6201 announcement (206 B PSP) | 2 | Broadcast header; bridge fan-out = one datagram to the expected peer's IPv4:10000 |
| 0x6205 departure (24 B PSP) | 1, only after at least one announcement was locally sent | Same |

**Total: at most 3 UDP datagrams.** All submissions go through one guarded function that refuses any other key, any copy over budget and any announcement before the gate. A broadcast fan-out other than exactly one destination is cancelled before transmission.

**Never sent:**
- 0x6101 (in particular status-2 minidata);
- 0x6003, 0x6004, 0x6005 and 0x6202;
- 0x6402/0x6404 of any type (10, 14, 15, guild-card 2/3/16);
- anything on 20001;
- PTP.

The tool never runs an autonomous synthetic hunter.

## 7. Cleanup and terminal paths

**Deadlines.**

| Phase | Bound |
|---|---|
| TCP connect | `--timeout-ms` |
| LOGIN, SCAN, CONNECT and expected peer | `--timeout-ms` each |
| Pre-announcement verification | `--observe-ms` + `--timeout-ms` |
| Announcement local send | `--timeout-ms` |
| Response | `--response-ms` |
| Whole active run (connect attempt → departure) | `--overall-ms` |
| Application departure send | `--timeout-ms` |
| PRO departure | `--timeout-ms` |
| Socket cleanup | `--cleanup-ms` |

**Budgets:**
- `--hall-max-datagrams` translated plus rejected lobby datagrams;
- bridge receive budget 8 per endpoint per pump;
- 16 settle pumps;
- at most 100000 loop iterations per wait;
- 3 outbound datagrams.

**Cancellation.** SIGINT/SIGTERM set a flag only. The next loop iteration stops the run.

**Application departure** (0x6205) is attempted only if all of these hold:
1. at least one announcement was locally sent;
2. the run was not cancelled;
3. the bridge is open in the current generation;
4. the expected peer is still active.

In every other case the report records why it was skipped:
- `stale_generation` when the transport is gone;
- `not_found` when the peer left (it has already dropped the joiner);
- `cancelled`, where PRO socket closure still removes the peer-list entry (CONFIRMED removal path `0x088AEC3C`).

The departure runs with the original failure preserved separately (`hall.primary`).

**Then, on every path:**
1. bridge `close()`;
2. the existing best-effort PRO DISCONNECT (when the control connection is still current and not cancelled);
3. owner shutdown/reset.

An ambiguous UDP close is never retried: the bridge enters `closure_uncertain`, the report shows `physical_closure=unconfirmed`, and the cycle reports `cleanup_complete=0`. Nothing reconnects or repeats unattended.

## 8. Report

The run prints a per-event log plus a final `hall_report.NN_*` block:
1. configuration;
2. PRO connection/group;
3. expected peer, transmission gate and continuous restriction (checks, membership change and phase, reason, cancelled sends);
4. construction;
5. native and PSP lengths;
6. physical send results (submitted, locally sent, failed, first operation, refused, bookkeeping), labelled local transmission only;
7. received-message summary;
8. response;
9. application departure;
10. PRO departure;
11. UDP and TCP resource counts;
12. verdict.

Received datagrams are logged as **key, length, source MAC, status, generation and phase only**. No descriptor (remote hunter name), minidata or payload bytes are printed. Optional local logging uses shell redirection to an untracked file. Logs, MACs, names and payloads must not be added to tracked docs or fixtures.

## 9. Verification (offline / isolated loopback only)

**`mhnet.pro_probe` (scripted ControlSocket and PDP syscall seams, no OS sockets; SYNTHETIC peer fixtures in `tests/hall_probe_fixture.hpp`).** It covers:
- every required opt-in and invalid/incomplete configurations (product, name, bounds, conflicts with `--pdp-receive`, stray hall options in other modes);
- the blocker message;
- data-plane isolation of the default owner and of the existing modes;
- construction (field values, codec translation 242→206 and 34→24, round trip, tampered and invalid inputs);
- 20 end-to-end scenarios:
  - accepted reply;
  - hall full;
  - silence, with two copies 250 ms apart;
  - wrong recipient;
  - unknown source;
  - unrelated traffic;
  - reply before the announcement;
  - acceptance after copy 2;
  - peer removal after transmission;
  - session invalidation;
  - send failure;
  - cancellation;
  - uncertain UDP close;
  - two peers (gate abort);
  - bind failure;
  - single-copy mode;
  - receive-budget exhaustion;
  - conflicting statuses;
  - an unexpected peer arriving after gate approval but before the physical send (cancelled, nothing sent);
  - an unexpected peer arriving during the response window (no departure sent, change reported after the announcement).

Every scenario asserts:
- only 0x6201/0x6205 leave, byte-identical to independently built expected PSP datagrams;
- the counts are bounded;
- departure happens exactly when required;
- UDP and TCP descriptors are all closed;
- terminal counts reconcile;
- the report verdict is printed.

**`mhnet.hall_probe_loopback` (actual sockets).** It drives the complete run:
- real ControlSocket TCP to an in-process fake PRO listener on 127.0.0.1 (ephemeral port);
- real bridge UDP on 127.0.0.2:10000/20001;
- a scripted PSP endpoint on 127.0.0.1:10000 that answers with a synthetic 0x6202.

Result: `accepted_response`, exactly one announcement and one departure received byte-exact, 2/2 UDP and 1/1 TCP confirmed closes. Exit code 77 (skip) if loopback binding is unavailable.

Normal and ASan+UBSan results are in [TEST_SPECIFICATION.md](TEST_SPECIFICATION.md#stage-4b61-active-hall-diagnostic-coverage).

## Stage 4B.6.2 live command template (not executed)

**Do not run until separately authorized.** No PPSSPP setting, interface or firewall change is part of this template.

**Prerequisites (operator-verified on the day):**
1. Owned PPSSPP 1.20.4 SDL (`/Applications/PPSSPPSDL.app`) hosting the built-in PRO server on 127.0.0.1:27312, isolated from unrelated clients.
2. Networking enabled, direct P2P (no relay), **port offset 0**. Confirm in the SCENET log (`custom server without relay`, `AdhocDataMode::P2P`) as in Stage 4B.4.2.
3. The 127.0.0.2 loopback alias exists. No other process binds 127.0.0.2:10000 or :20001, and no wildcard UDP bind conflicts. Check read-only with `lsof -nP -a -p <PPSSPPSDL pid> -iUDP`.
4. MHFU ULUS10391 is in the **Gathering Hall** of group MHP2Q0nn **alone** (exactly one PRO peer). Record the PPSSPP virtual MAC, IPv4 (normally 127.0.0.1) and the room index from the PPSSPP log.
5. A fresh savestate exists so the emulator can be restored if the synthetic participant causes any game misbehaviour.
6. The hunter template exists locally (`multiplayer/local/stage4b61/hunter-template.bin`, 113 bytes). Regenerate it with `python3 -I multiplayer/tools/extract_hunter_template.py multiplayer/local/stage4b48/decoded.json multiplayer/local/stage4b61/hunter-template.bin` (run from the repository root).

**Build:**

```bash
cmake --build /Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/build/mhnet --target mhnet_pro_probe
```

**PPSSPP with debug logging** (SCENET at Debug):

```bash
/Applications/PPSSPPSDL.app/Contents/MacOS/PPSSPPSDL 2>&1 | tee "$HOME/Desktop/ppsspp-hall-diagnostic-debug.txt"
```

**Socket-free review first** (replace the placeholders; `--dry-run` opens nothing):

```bash
/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/build/mhnet/mhnet_pro_probe --dry-run \
  --server 127.0.0.1 --port 27312 --source-ip 127.0.0.2 \
  --mac 02:4D:48:00:00:01 --nickname MHNetProbe \
  --room-family Q --room-index <nn> --require-existing-group \
  --expect-peer-mac <PPSSPP-virtual-MAC> --expect-peer-ip 127.0.0.1 \
  --timeout-ms 5000 --observe-ms 2000 --cleanup-ms 1000 --cycles 1 \
  --pdp-port-offset 0 --product ULUS10391 \
  --hall-announce --experimental-hall --allow-hall-announce-transmission \
  --hunter-template /Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4b61/hunter-template.bin \
  --hall-name MHNet --announce-copies 2 --response-ms 3000 --overall-ms 30000 --hall-max-datagrams 128
```

**Live run:** the same arguments with `--execute` in place of `--dry-run`, output saved locally:

```bash
/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/build/mhnet/mhnet_pro_probe --execute \
  --server 127.0.0.1 --port 27312 --source-ip 127.0.0.2 \
  --mac 02:4D:48:00:00:01 --nickname MHNetProbe \
  --room-family Q --room-index <nn> --require-existing-group \
  --expect-peer-mac <PPSSPP-virtual-MAC> --expect-peer-ip 127.0.0.1 \
  --timeout-ms 5000 --observe-ms 2000 --cleanup-ms 1000 --cycles 1 \
  --pdp-port-offset 0 --product ULUS10391 \
  --hall-announce --experimental-hall --allow-hall-announce-transmission \
  --hunter-template /Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4b61/hunter-template.bin \
  --hall-name MHNet --announce-copies 2 --response-ms 3000 --overall-ms 30000 --hall-max-datagrams 128 \
  2>&1 | tee "$HOME/Desktop/mhnet-hall-diagnostic.txt"
```

**Success** requires all of the following (MHNet's verdict alone is not sufficient):
- exit code 0;
- `hall_report.12_verdict verdict=accepted_response`;
- `hall_report.06` shows 1–2 announcements locally sent;
- `hall_report.09` shows the departure sent;
- `hall_report.11` shows UDP 2/2 and TCP 1/1 confirmed closes;
- **mandatory corroboration:** the PPSSPP log independently shows the received 206-byte datagram and a 206-byte PdpSend shortly after it. The PDP-level destination may be broadcast; the lobby header carries the unicast destination. Optionally the game also shows a roster or leave notice for "MHNet".

**Failure criteria:** any other verdict. Record it with the `07_received` counters. `hall_full` means the hall already holds four participants; `no_response` with translation rejections points at codec/schema mismatch.

**Maximum application transmissions:** 2 × 0x6201 + 1 × 0x6205 (3 UDP datagrams). Nothing else is sent.

**Cleanup:**
- The tool closes the bridge and sends DISCONNECT itself.
- Afterwards, confirm with `lsof` that no MHNet socket remains, and in PPSSPP that the MHNet peer left the group.
- If the game shows a stale "MHNet" participant or misbehaves, restore the savestate.
- Keep both logs local and untracked.
- Do not rerun automatically; each further run needs a new decision.

## Remaining blockers and limits

1. **Participant record:** game-owned 0x00–0x70 now comes from an observed unarmored status-1 record (slot meanings INFERRED). Save-ID bytes 3–7 remain zero because their RTC encoding is UNKNOWN; no traced consumer on this path reads them.
2. A matching 0x6202 is strong evidence, not causal proof; UDP source validation is IP-based.
3. Acceptance of 0x6201 does not establish visibility. That needs 0x6101 status 2, type 14/15 and type 10, which this stage forbids.
4. No native endpoint, ABI shim or GameKit replacement exists. The diagnostic plays a synthetic native joiner from a standalone process.
5. Coordinate/heading unit equivalence and the PSP name repertoire beyond ASCII remain open (not exercised here).
