# Stage 4B.6.1 — bounded active Gathering Hall diagnostic

## Status

**Implemented (committed `fc90fc1`) and run once live in Stage 4B.6.2.** The [live result](#stage-4b62-live-result) demonstrates the primary objective with corroborating runtime evidence: actual MHFU in PPSSPP answered the translated 0x6201 with an accepted 0x6202. A separate issue is still unresolved: PPSSPP kept MHNet in its peer list after departure ([investigation](#stage-4b62-lingering-ppsspp-peer-investigation)). **Stage 4B.6.3A** adds a separately authorized [visibility mode](#stage-4b63a-bounded-visibility-mode-implemented-not-run-live) (committed `0cbcafa`), with a 500 ms departure grace in both modes. **Stage 4B.6.3B succeeded:** two live runs rendered a synthetic MHNet hunter inside actual PSP MHFU in PPSSPP and removed it cleanly ([result](#stage-4b63b-live-visibility-result)). **Stage 4B.6.4A** adds a separately authorized [movement mode](#stage-4b64a-bounded-movement-mode-implemented-not-run-live) (committed `98c3ef2`). **Stage 4B.6.4B succeeded:** the synthetic hunter walked from the entrance and stopped inside actual PSP MHFU ([result](#stage-4b64b-live-movement-result)). This closes the PSP-side synthetic hunter diagnostic phase. Next is [Stage 4C, native iOS integration](STAGE4C_NATIVE_INTEGRATION.md).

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

**Total: at most 3 UDP datagrams** in announcement-only mode (visibility mode: [20](#per-message-caps-exact-enforced)). All submissions go through one guarded function that refuses any other key, any copy over budget and any announcement before the gate. A broadcast fan-out other than exactly one destination is cancelled before transmission.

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

**Since Stage 4B.6.3A:** after a departure datagram has been locally sent, a 500 ms grace keeps control processing, time progression, bridge pumping and membership checks running before the bridge closes and DISCONNECT goes out. No application datagram is sent during the grace. It is a proposed mitigation for the 4B.6.2 lingering peer ([4B.6.3A](#stage-4b63a-bounded-visibility-mode-implemented-not-run-live)).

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
3. Acceptance of 0x6201 does not establish visibility. That needs 0x6101 status 2, type 14/15 and type 10, which this stage forbids (see the [4B.6.3 proposal](#stage-4b63-proposed-minimum-visibility-diagnostic-superseded-by-4b63a)).
6. PPSSPP peer removal after MHNet's departure is unresolved ([investigation](#stage-4b62-lingering-ppsspp-peer-investigation)).
4. No native endpoint, ABI shim or GameKit replacement exists. The diagnostic plays a synthetic native joiner from a standalone process.
5. Coordinate/heading unit equivalence and the PSP name repertoire beyond ASCII remain open (not exercised here).

## Stage 4B.6.2 live result

**Run:** one user-executed run of the 4B.6.1 command template, with `--hunter-template`, against owned PPSSPP 1.20.4 (MHFU ULUS10391 in the Gathering Hall of MHP2Q023, alone). Original logs, preserved byte-identical, with copies and derived artifacts in ignored `multiplayer/local/stage4b62/`:

| Log | SHA-256 |
|---|---|
| `~/Desktop/mhnet-hall-announce-live.txt` (MHNet stdout, 65 lines) | `b7f3824f0192afcd1452d033ab1bd68f61145966cfd6c42d26121b6a9f3f3acc` |
| `~/Desktop/ppsspp-hall-announce-debug.txt` (PPSSPP SCENET debug, 48,749 lines) | `2b2261879e8390b50f2aa4df70646dacae8f419d25a569a291e7a6a58c4d58d4` |

**Independently verified from the MHNet log** (MHNet monotonic clock; message identities decoded by MHNet):
- LOGIN, SCAN (one observation of the group), existing-group check and CONNECT succeeded. The roster held exactly the local identity and the expected peer.
- The transmission gate passed with 1 active remote peer. The continuous restriction ran 19 checks with no membership change.
- During the 2 s verification window, 10 translated datagrams arrived before the announcement: 5 × 0x6101, 3 × 0x6402 and 2 × 0x6003.
- One 0x6201 copy was locally sent (242 native → 206 PSP bytes), with no refusal.
- A 0x6202 arrived **63 ms** after copy 1's local completion. It came from the expected MAC, was addressed to the local identity, carried status 0 and the remote lobby status **2**, and translated to 242 native bytes. Copy 2 was not needed.
- One 0x6205 (24 PSP bytes) was locally sent.
- Totals: 2 outbound application datagrams, `status2_minidata_sent=0`, 11 translated inbound datagrams, 0 translation rejections, 0 rejected sources.
- Cleanup: UDP 2 opened / 2 confirmed closes, TCP 1/1, terminal 4/4, verdict `accepted_response`.

**Independently verified from the PPSSPP log** (PPSSPP wall clock; packet lengths and API calls only, no message decoding):
- `AdhocServer` logged that MHNetProbe started playing, requested group information, and joined MHP2Q023 from 127.0.0.2 (20:57:821–20:57:843). FriendFinder logged OPCODE_CONNECT for MHNet's MAC.
- Between the connect and the announcement, PPSSPP sent 10 datagrams to 127.0.0.2:10000: 5 × 186 bytes, 3 × 74 bytes and 2 × 24 bytes. That matches MHNet's 10 pre-announcement receipts in count and PSP lengths.
- `sceNetAdhocPdpRecv` received **206 bytes from 127.0.0.2:10000 at 20:59:881**. `sceNetAdhocPdpSend` sent **206 bytes to 127.0.0.2:10000 at 20:59:911**, 30 ms later on PPSSPP's clock. A second 206-byte send at 21:00:177 is consistent with the game's own repeat-2 resubmission of its reply, which arrived after MHNet had closed.
- `AdhocServer` logged that MHNetProbe left the group at 20:59:919 and stopped playing at 20:59:930. FriendFinder processed OPCODE_DISCONNECT and logged "Removing Friend Peer" for MHNet's MAC at 20:59:930.
- `sceNetAdhocPdpRecv` received **24 bytes from 127.0.0.2 at 20:59:947**, which is MHNet's 0x6205 *after* the removal.

The two clock domains are not aligned. Only intervals inside each clock are compared: the 30 ms PPSSPP receive-to-send interval is consistent with MHNet's 63 ms round trip, which also includes the game's frame polling and MHNet's ≤ 20 ms service granularity.

**User-reported (not in either log):** the actual hunter could still walk normally afterwards.

**Evidence that the game accepted the message.**
1. CONFIRMED static: the only emitter of 0x6202 is the 0x6201 receiver.
2. VERIFIED, MHNet log: a unicast 0x6202 to MHNet's MAC with status 0 arrived 63 ms after the only 0x6201 sent.
3. VERIFIED, PPSSPP log (mandatory corroboration): a 206-byte receive from MHNet's endpoint followed 30 ms later by a 206-byte send to it, with no other 206-byte traffic in between.
4. The game's repeat-2 resend of a 206-byte reply.

Together these establish, with corroborating runtime evidence, that **actual PSP MHFU accepted a translated synthetic 0x6201** and replied with an accepted 0x6202. This is still not cryptographic causal proof (section 5).

It does **not** establish native iOS acceptance, synthetic hunter visibility, equipment rendering or movement synchronization. No status-2 data was sent.

## Stage 4B.6.2 lingering PPSSPP peer investigation

**Observation (VERIFIED, PPSSPP log).** After "Removing Friend Peer" at 20:59:930:
- `sceNetAdhocctlGetPeerList` kept listing MHNetProbe for the rest of the log, 6,139 lines up to 24:24:753 (about 3.5 minutes), with a last-receive timestamp that kept advancing;
- the game's broadcast fan-out kept sending to 127.0.0.2:10000: 1,004 sends of 186, 74, 24 and one 206 bytes. The rates of about 2.4/s, 1.5/s and 1/s match the normal 0x6101/type-10/0x6003 cadence (lengths only; INFERRED identities).

**Pinned FriendFinder behaviour (CONFIRMED, pinned source `454387f4`).**
- OPCODE_DISCONNECT calls `deleteFriendByIP` (`Core/HLE/proAdhoc.cpp`). It does **not** unlink the peer. It sets `last_recv = 0` and `left_at = now`, keeping the entry because "Matching games … may still need the peer data".
- `isPeerVisible` lists a peer with `last_recv == 0` for only about 11 ms after `left_at` (`PEER_GONE_DELAY_US`).
- `GetPeerList` refreshes `last_recv` only when it is nonzero.
- The PDP receive path refreshes `last_recv` only when it is nonzero, with the comment "Reading what a peer sent before it left doesn't bring it back (pspautotests net/adhoc/pair/leftdata)". The PTP receive path has the same rule (`leftptp`).
- Peers are only fully timed out or freed when the local game itself disconnects from or terminates adhocctl (`timeoutFriendsRecursive` / `freeFriendsRecursive`).

**Comparison with earlier experiments (VERIFIED from those logs).**

| Run | Datagram received from the removed peer after "Removing Friend Peer" | Peer listed afterwards | Sends to it afterwards |
|---|---|---|---|
| 4B.4.2 receive-only (MHNet) | none | no | no |
| 4B.4.8 two-player, all 5 removals (two iPad identities) | none | no | no |
| **4B.6.2** | **yes: 24 bytes, 17 ms after removal** | **yes, until end of log** | **yes (1,004)** |

**Findings.**
- **Installed build differs from pinned.** The log's source line numbers differ from the pinned source (for example `proAdhoc.cpp:511` against pinned `:528` for "Removing Friend Peer", and `sceNetAdhoc.cpp:5983` against `:5222` for the peer-list line). The installed 1.20.4 build is therefore not the pinned revision.
- **Pinned source predicts no lingering.** Under the pinned code, a datagram received after removal cannot restore the peer, and it disappears from `GetPeerList` within about 11 ms. The persistence seen here is the behaviour that the pinned `leftdata` guard was written to prevent.
- **INFERRED cause:** the installed build refreshes `last_recv` from zero when a datagram from a just-removed peer is read (it lacks the pinned guard). From then on, its per-call peer-list refresh keeps the entry alive indefinitely. This is consistent with every reference removal staying clean when no late datagram arrived. The installed source was not inspected (no download), so this remains INFERRED.
- **Trigger: MHNet departure ordering.** MHNet sent 0x6205 and then DISCONNECT within the same millisecond. PPSSPP's FriendFinder thread handled the TCP disconnect (20:59:930) before the game's per-frame PDP poll read the already-queued UDP 0x6205 (20:59:947). In the genuine reference, the game-level 0x6205 precedes adhocctl departure by far more than a frame.
- **Not a game-level lifecycle issue.** The abbreviated status-1 lifecycle did not cause it. The entry is in PPSSPP's emulated adhocctl peer list, which the game only reads. The game's later fan-out is a consequence, not a cause.
- **Effect of 0x6205 itself:** game-level removal from the hall roster is expected (CONFIRMED receiver path to event 6). Its arrival as a *PDP datagram* after OPCODE_DISCONNECT is what (INFERRED) resurrected the PPSSPP peer.
- **Would leaving the Gathering Hall clear it?** The pinned source times out or frees every friend when the local game disconnects from adhocctl. That clear-up is INFERRED for the installed build and not observed: the log ends with the game still in the group.

**Classification:** an installed-PPSSPP behaviour (INFERRED; contradicted by the pinned source's documented fix), triggered by MHNet's departure ordering. It is not a protocol or game defect, and it stays **unresolved** until a run with corrected ordering shows a clean removal.

**Mitigation for the next diagnostic (PROPOSED, not implemented):** after the application departure, hold the PRO connection for a bounded linger (for example 500 ms, at least several game frames) before DISCONNECT, so the game reads the departure before FriendFinder removes the peer. Verify in the PPSSPP log: "Removing Friend Peer", then no further `Peer [MHNet]` lines and no sends to 127.0.0.2. **Operator workaround between runs:** leave and re-enter the online group, or restart PPSSPP, and confirm in the log that MHNet is no longer listed.

**Does it block Stage 4B.6.3?** No, provided the departure linger is implemented and the operator confirms a clean peer list before each run. A stale entry from an earlier run with the same MAC and IP would be "updated" on the next OPCODE_CONNECT (pinned `addFriend`), but it would confuse removal evidence.

## Stage 4B.6.3 proposed minimum visibility diagnostic (superseded by 4B.6.3A)

This proposal is kept for context. The implemented design is in [Stage 4B.6.3A](#stage-4b63a-bounded-visibility-mode-implemented-not-run-live), which differs in three ways:
- no type 14 is sent, because the pose comes from an observed template;
- status-2 minidata is refreshed every 2 s;
- the budget is an exact enforced maximum of 20.

**Goal.** Make one synthetic MHNet hunter appear in PPSSPP MHFU's Gathering Hall and confirm it in the PPSSPP log and on screen. This is not a game client: no guild card, no input, no autonomous movement.

**Reference joiner sequence (VERIFIED, 4B.4.8 capture).** It follows the iPad's re-entry after the Mac's 0x6202. Times are relative; prefixes are the PSP byte-offset counter; transactions are the joiner's shared counter.

| Δ from 0x6201 | Joiner | Prefix / txn | Member response |
|---|---|---|---|
| 0 | 0x6201 status 1 (two copies) | 1 / 1 | 0x6202 status 0 after 56 ms (two copies) |
| +1.95 s | 0x6003 (two copies) | 207 / 2 | — |
| +3.0 s | Guild-card type 2/3 exchange; first type 10 at +3.07 s | 0 / 3–0x10 | Type 16/3 (only in reply to the joiner's guild card) |
| +3.83 s | **Type 14** broadcast | 0 / 0x11 | **Type 15** unicast after 61 ms |
| +4.03 s | 0x6003 | 231 / 0x12 | — |
| +5.14 s | **0x6101 status 2** (repeat 5) + type 10 | 255 / 0x14 | **Type 14** broadcast after 0.83 s (member's syncSlots assigned a slot) |
| +6.03 s | **Type 15** unicast reply | 0 / 0x17 | — |
| ongoing | 0x6003 every ~2 s, 0x6101 every ~2 s, type 10 every ~0.67 s | sequenced / single-send | — |

**Relationships (CONFIRMED static unless noted).**
- **0x6201 → 0x6202:** creates the member's roster record (event 5). Verified live in 4B.6.2.
- **0x6101 status 2:** syncSlots gives the record a local slot (status 2–4), and the overlay spawns the hunter from the record's minidata. This is the visibility trigger.
- **Member type 14 after our status 2:** its producer `0x09A6DED0` runs after syncSlots assigns new slots. Receiving it is the strongest MHNet-observable sign of slot assignment.
- **Type 15:** sets current and target position, heading, state and motion, and starts a 10-frame timer. Without it, the hunter starts at default state until type 10.
- **Type 10:** updates position within 20 frames. Whether a hunter needs periodic type 10 to stay visible is UNKNOWN.
- **0x6003:** refreshes the member's low-level entry. An inactivity timeout exists, but its duration is UNKNOWN.
- **Sequence:** receivers accept any strictly newer nonzero prefix. Follow the joiner's PSP progression (1, 207, 231, 255, …). Single-send records (0x6402/0x6404) use 0.
- **Transaction:** one counter incremented per constructed record. It is never correlated.
- **Departure:** 0x6205 immediately followed by 0x6101 status 1 (VERIFIED in the reference), then the departure linger, then PRO DISCONNECT.

**Proposed minimum message sequence** (one cycle, after the 4B.6.1 gate and a verified 0x6202):

| Step | Outbound | Bound | Source of values |
|---|---|---|---|
| 1 | 0x6201 status 1 (unchanged) | ≤ 2 copies | 4B.6.1 |
| 2 | 0x6003 presence | 2 copies at +250 ms, then every 2 s while visible | Header only (existing allowlisted schema) |
| 3 | Type 14 broadcast (optional, recommended) | 1 | Header-only X. The member's type 15 reply gives a live, game-produced position, heading, state, motion, area byte 0xA and flag 0xD |
| 4 | **0x6101 status 2** | ≤ 2 copies (repeat byte 5) | The same validated hunter template. Prefix and transaction continue |
| 5 | Type 15 unicast, once per member type 14 | ≤ 2 | Position and heading from the member's latest type 10 or type 15; state, motion, 0xA and 0xD from the member's type 15. Game-produced values only, no constants. The hunter appears at the member's spot (unit equivalence is irrelevant PSP → PSP) |
| 6 | Type 10 (optional) | 0 at first; at most 3 copies of the stationary type-15 pose if the hunter vanishes | Same pose |
| 7 | 0x6205, then 0x6101 status 1 | 1 + ≤ 1 | Departure |
| 8 | Linger, then PRO DISCONNECT | 500 ms (PROPOSED) | Fixes the 4B.6.2 ordering issue |

**Observation window.** After status 2, observe for up to 10 s (PROPOSED), with 0x6003 at its 2 s cadence.

**Success:**
- the member's type 14 arrives after our status 2;
- the operator sees a hunter named "MHNet" in the hall;
- the PPSSPP log corroborates the datagram lengths (186 receive, 59 send, 74 receive);
- departure then removes the hunter, and the peer list is clean afterwards.

**Outbound budget** (PROPOSED): about 2 + 6 + 1 + 2 + 2 + 3 + 2 ≈ 18 application datagrams. Never sent: guild-card types 2/3/16, other X types, PTP.

**Implementation scope for 4B.6.3 (separately authorized).**
- Extend the 4B.6.1 active mode with explicit opt-ins for status-2 transmission and visibility.
- Add a prefix/transaction progression helper.
- Build 0x6003, type 14, type 15 and status-1/status-2 0x6101 natively. The schemas are already supported or experimental; nothing new is activated.
- Copy type-15 pose fields from the member's own translated datagrams.
- Add the departure linger and the post-run peer-list check.
- Reuse the continuous single-peer restriction, budgets and cleanup.

**Open questions it would answer:**
- whether status 2 plus type 15 suffices to render the hunter with template equipment;
- whether periodic type 10 is required;
- the inactivity timeout;
- whether the corrected departure ordering avoids the lingering peer.

## Stage 4B.6.3A bounded visibility mode (implemented, not run live)

**Status.** Implemented in `mhnet_pro_probe` and verified with scripted seams plus actual loopback sockets only. It has never been run against PPSSPP or MHFU, and no status-2 data has been sent live. Whether the hunter is actually rendered can only be confirmed by the operator watching the game.

### Activation

Visibility is a separate authorization layered on the full 4B.6.1 gate set:
- `--hall-visibility` and `--allow-status2-transmission`;
- an explicit `--hunter-template` (the zero acknowledgement is refused in this mode);
- `--pose-template <local 14-byte file>`;
- optional `--visibility-observe-ms` (1000–10000, default 10000).

`--overall-ms` must exceed observe + response + 3000 + visibility + 500. Visibility options without `--hall-visibility`, or `--hall-visibility` without `--hall-announce`, are rejected before any socket opens.

Announcement-only and receive-only modes keep their allowlists. In announcement-only mode `hall_outbound_permitted` allows only 0x6201 and 0x6205, so status 2 is unreachable.

Every visibility submission still passes the continuous one-expected-peer, group BSSID and generation restriction, before submission and before every pump.

### Lifecycle

The order follows the 4B.4.8 joiner. Timings are policy constants, not captured timings.

| # | Phase | Outbound | Rule |
|---|---|---|---|
| 1 | Announce (unchanged 4B.6.1) | 0x6201 status 1, ≤ 2 copies | Gate, then a verified 0x6202 status 0 from the expected peer |
| 2 | Join hold, 3000 ms | 0x6003 presence at T0 (the verified reply), then every 2000 ms | The joiner's join window (0x5A frames, about 3 s; call order CONFIRMED, duration INFERRED). Presence first, as in the reference |
| 3 | Status 2 | 0x6101 status 2 (template minidata). Copy 2, byte-identical, 250 ms later only if no valid type 14 has arrived | The member's syncSlots gives a status 2–4 record a slot (CONFIRMED) |
| 4 | Observation, 10 s from the status-2 local send | Presence every 2 s; 0x6101 status 2 refreshed as a new record every 2 s (sender-side refresh, INFERRED); one type-15 unicast reply per valid type 14 | Window bounded by `--visibility-observe-ms` |
| 5 | Departure | 0x6205, then 0x6101 status 1 once the 0x6205 is locally sent (VERIFIED pairing) | Any unsent visibility send is cancelled first. Status 1 only if status 2 was sent |
| 6 | Grace, 500 ms | none | Control processing, Session time, bridge pumping and membership checks continue. It stops early if the restriction breaks. **Proposed mitigation, not a confirmed PPSSPP fix** |
| 7 | PRO DISCONNECT, cleanup | — | Unchanged |

**Type 14 is not sent by MHNet.** The joiner's own type 14 only serves the joiner rendering the member, and MHNet takes its initial pose from the template. The member's type 14 *after our status 2* is recorded as **supporting evidence** of game-side participant initialization. The documented producer `0x09A6DED0` runs after syncSlots assigns new slots, but a second producer (`0x09A7D698`) exists, so the type 14 is neither proof of slot assignment nor proof of rendering.

**Type-14 validation:** it must come from the expected MAC in the current generation, the outer destination must be broadcast and the nested destination must be broadcast. The codec already enforces broadcast for 0x6402 and equal nested and outer destinations.
- A request before status 2 is counted `early` and not answered.
- A request during departure is counted `late`.
- Requests from another sender, or unicast-addressed ones, are rejected before they reach the diagnostic.
- At most 3 replies are sent; extra requests are counted `unanswered`.

**Late hall-full.** A valid hall-full 0x6202 from the expected peer *after* an accepted reply is a conflicting response and is never ignored. No transaction correlation is assumed.
- During the response window, it gives the existing conflicting-statuses verdict (`failed`).
- During the join hold (status 2 not yet sent), visibility is aborted, and only the 0x6205 departure follows.
- After status 2, visibility traffic stops, and 0x6205 plus 0x6101 status 1 follow.

In both visibility cases the announcement verdict stays `accepted_response` (an initial hall-full remains verdict `hall_full`). The report records `late_hall_full` and visibility status `refused`.

**Type 10 is not sent.** The static evidence does not show that it is indispensable: type 15 sets the current and target pose. Whether a hunter needs periodic type 10 to stay drawn is an open question for the live run.

### Per-message caps (exact, enforced)

| Message | Cap | Basis |
|---|---|---|
| 0x6201 status 1 | 2 (`--announce-copies`) | 4B.6.1 |
| 0x6003 presence | 7 | Times 0, 2, …, 12 s across the 3 s hold plus 10 s window |
| 0x6101 status 2 | 6 | First record + copy 2 + 4 refreshes (at +2, +4, +6, +8 s; none at the window end) |
| 0x6404 type 15 | 3 | One per valid type 14 |
| 0x6205 | 1 | Departure |
| 0x6101 status 1 | 1 | Departure pairing |
| **Total** | **20** | `kMaxVisibilityOutbound`, also enforced as a total |

Departure and status 1 have their own caps, so earlier traffic can never use up the departure budget. Never sent: type 14, type 10, guild-card types 2/3/16, 0x6004/0x6005/0x6202, anything on 20001, PTP. No acknowledgement is synthesized for unsupported exchanges.

### Sequence and transaction progression

Joiner counters, VERIFIED against 4B.4.8:
- **Sequenced records** (0x6201, 0x6003, 0x6101) take the current prefix, which then advances by the record's **PSP datagram length** (206, 24 or 186).
- **Single-send records** (0x6404, 0x6205) use prefix 0.
- **Transaction:** each constructed record takes the next value. Copies reuse both the prefix and the transaction of their record.

A full run with one type-14 request (the scripted `full` scenario) produces:

| Record | Prefix | Transaction |
|---|---|---|
| 0x6201 | 1 | 1 |
| 0x6003 (T0) | 207 | 2 |
| 0x6003 (+2 s) | 231 | 3 |
| 0x6101 status 2 (+3 s) | 255 | 4 |
| 0x6404 type 15 | 0 | 5 |
| 0x6003 | 441 | 6 |
| 0x6101 status 2 refresh | 465 | 7 |

The same pattern continues; the 0x6205 takes prefix 0 and the next transaction, and the closing 0x6101 status 1 takes the next prefix. The report prints the final prefix and transaction. Receivers only require strictly newer nonzero prefixes (CONFIRMED). The joiner-style progression is used for fidelity.

### Synthetic hunter data and pose

- **Hunter data:** the 0x6101 records carry the same participant minidata as the announcement: template 0x00–0x70, synthetic save ID, flag 0. Only the status byte changes (2, then 1). Name and identity are unchanged. Native → PSP goes through the existing codec contracts; every record type is checked offline (dry-run construction report) and byte-checked in tests.
- **Pose:** `multiplayer/tools/extract_pose_template.py` writes the 14 type-15 payload bytes (0x0–0xD) from the joiner's **first state reply after entering the hall** in the 4B.4.8 capture to ignored `local/stage4b63/pose-template.bin`. It uses the same path containment as the hunter extractor.
  - **Chronology:** it keeps the selected status-1 0x6201's packet index and only accepts a type-15 reply from the same joiner *after* that announcement and before the joiner's next new 0x6201 or 0x6205. A retransmission with the same transaction stays in the lifecycle.
  - **Record check:** the reply must be a complete 74-byte 0x6404 record (family 1, body 50, descriptor 18, X length 28, type 15).
  - **Provenance:** records the announcement and reply indices and times (packets 361 → 435, 6.03 s apart).
  - **Regenerated:** the result is byte-identical; the SHA-256 is unchanged. The capture contains no earlier type-15 from the joiner.
- **Stationary profile:** the diagnostic validator, and the extractor, accept only the observed stationary entrance profile: bytes 0xA–0xD (area, state, motion, flag) all 0. This was re-verified in both 4B.4.8 type-15 replies. X and Z must be finite, and the length is exact. Other values are rejected with `unsupported_profile`. The general lobby codec's accepted repertoire is unchanged, and no coordinate range or scaling is assumed.
  - **Evidence:** that reply, and both hunters' type-10 traffic at the moment of entry, carry the same hall **entry spawn pose**, with state, motion, area and flag all 0 in the reply. So it is a pose the game itself produces for a freshly entered hunter. No coordinate, scaling, enum or offset is invented.
  - **Limitation:** there is no evidence-backed way to derive a *distinguishable* position. In the reference the resident hunter was standing on the same spawn point, so overlap happens in the genuine game too.
  - **Conservative strategy:** the operator walks the real hunter clearly away from the hall entrance before the run, so a hunter appearing at the spawn is distinguishable.
- **Values:** pose values are never printed or tracked. Tests use an invented pose.

### Send failures, outcome and grace health

- **Per-kind failures:** physical-send failures are counted per kind (`presence_failed`, `status2_failed`, `state_reply_failed`, `status1_failed`). Each send's result also appears in the per-operation log.
- **Outcome:** a completed observation window does not imply success. `outcome=complete` requires the window to complete, no failed presence, status-2 or type-15 send, and a reply to every valid state request. Otherwise the result is `partial`: visibility status `transport_failure`, exit code 1, with the departure still sent. An unfinished window is `failed`.
- **Grace health:** the grace counts as completed only if the bridge stays open, the bridge pump does not fail and the membership restriction holds. A degraded bridge, pump failure or control loss ends it early with `completed=0` and its status. Grace outcomes never replace the primary result.

### Report additions

Beyond the 4B.6.1 report:
- **`hall_report.13_visibility`:**
  - the accepted 0x6202;
  - status 2 physically sent;
  - presence sent;
  - state requests (valid, early, late, invalid, unanswered);
  - state replies sent;
  - `initialization_evidence`;
  - observation completed and its duration;
  - status 1 sent;
  - other failures;
  - `rendered_visibility=operator_confirmation_required`.
- **`hall_report.14_departure_grace`:** whether the grace completed, its duration and status, plus the final prefix and transaction.

The application departure, PRO departure and socket closure lines are unchanged. Grace failures are recorded separately and never replace the primary outcome.

**Leave-phase fix (probe only).** After DISCONNECT, the control owner's terminal step reports the Session's most recent *diagnostic* failure, for example an earlier consumed lobby rejection. The probe used to treat that as a departure failure. It now logs it during the leave phase, and the leave outcome plus the confirmed closure decide. This matters because visibility runs can legitimately see rejected traffic (unsupported guild-card messages, for example). No core component changed.

### Verification (synthetic, isolated)

**`mhnet.pro_probe` (2,561 checks)** adds:
- the visibility authorization and option checks;
- allowlist and cap tables (announcement-only rejects status 2; the visibility total is 20);
- sequencer progression;
- pose validation (size, ±inf, NaN, all-zero) and builders;
- visibility scenarios: full lifecycle, silent peer (copy 2 and the status-2 cap), more requests than the reply cap, an early request, foreign requests (unknown source and unicast-addressed), a peer joining during visibility, the peer leaving during visibility, hall full, status-2 send failure (the departure still sent), cancellation, a membership change during the grace, announcement-only mode receiving a type 14, a late hall-full during the join hold, a late hall-full after status 2, a failed presence send, a failed type-15 send, and a control loss during the grace. That makes 17 scenarios. Also tested:
- stationary-profile pose rejection for each of 0xA–0xD;
- the extractor, through `multiplayer/tools/test_extract_pose_template.py` (9 synthetic cases): chronology, retransmission, member reply, lifecycle end, status-2 announcement, incomplete record, non-stationary profile, non-finite values.

Every scenario checks:
- **exact bytes** of every outbound datagram against independently built PSP datagrams, in send order, with prefix and transaction progression including failed attempts;
- per-kind caps and the total;
- destination = expected peer only;
- the presence schedule (2000–2040 ms apart, first within 40 ms of acceptance);
- status 2 at least 3000 ms after acceptance;
- status 1 immediately after 0x6205;
- PRO socket closure at least 500 ms after the last departure datagram (grace);
- confirmed closure of every UDP and TCP descriptor.

The existing 4B.6.1 scenarios pass unchanged, now including the grace.

**`mhnet.hall_probe_loopback` (actual sockets)** runs announcement-only mode and then visibility mode (1 s window) against a fake PRO listener and a scripted PSP endpoint that answers status 2 with a synthetic type 14. The visibility run checks:
- one type-15 reply and initialization evidence;
- the received datagram counts equal the report counts;
- 0x6205 then status 1 last;
- a grace of at least 500 ms;
- 2/2 UDP and 1/1 TCP closures.

Both builds pass 19/19 (normal and ASan+UBSan).

### Stage 4B.6.3B live procedure (not executed)

**Do not run until separately authorized.**

**Prerequisites:** those of the 4B.6.1 template, plus:
1. **Clean PPSSPP peer list:**
   - restart PPSSPP, or leave and re-enter the online group;
   - in the SCENET log, confirm that no `Peer [02:4d:48:00:00:01]` line appears before the run.
2. MHFU is in the Gathering Hall **alone**, and the real hunter has been **walked away from the entrance**.
3. A fresh savestate exists.
4. Both local templates exist:
   - `multiplayer/local/stage4b61/hunter-template.bin` (113 bytes);
   - `multiplayer/local/stage4b63/pose-template.bin` (14 bytes). If it is missing, regenerate it from the repository root:

```bash
python3 -I multiplayer/tools/extract_pose_template.py multiplayer/local/stage4b48/decoded.json multiplayer/local/stage4b63/pose-template.bin
```

**PPSSPP logging** (SCENET at Debug):

```bash
/Applications/PPSSPPSDL.app/Contents/MacOS/PPSSPPSDL 2>&1 | tee "$HOME/Desktop/ppsspp-hall-visibility-debug.txt"
```

**Dry run** (opens no sockets; checks every record through the codec):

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
  --hall-visibility --allow-status2-transmission \
  --pose-template /Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4b63/pose-template.bin \
  --hall-name MHNet --announce-copies 2 --response-ms 3000 --visibility-observe-ms 10000 \
  --overall-ms 30000 --hall-max-datagrams 512
```

**Live run:** the same arguments with `--execute` in place of `--dry-run`, with output saved locally:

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
  --hall-visibility --allow-status2-transmission \
  --pose-template /Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4b63/pose-template.bin \
  --hall-name MHNet --announce-copies 2 --response-ms 3000 --visibility-observe-ms 10000 \
  --overall-ms 30000 --hall-max-datagrams 512 \
  2>&1 | tee "$HOME/Desktop/mhnet-hall-visibility-live.txt"
```

**Manual observation procedure:**
1. Keep the game screen visible from launch until about 2 s after the tool exits. The run takes about 2 s verification, 3 s hold, 10 s window, then departure.
2. Watch the hall entrance. Note whether a hunter named "MHNet" appears, roughly when, and with what appearance (unarmored, template weapon).
3. During the window, move the real hunter briefly and confirm it still walks normally.
4. After the tool reports departure, confirm the MHNet hunter disappears. Note any leave notice.
5. Afterwards, check the PPSSPP log:
   - 186-byte receives (status 2);
   - a 59-byte send (type 14), if any;
   - a 74-byte receive (type 15);
   - "Removing Friend Peer" for MHNet's MAC;
   - and then **no** further `Peer [02:4d:48:00:00:01]` lines and no sends to 127.0.0.2.
6. Keep both logs local and untracked. Restore the savestate if the game misbehaves.

**Full success** requires all of these; report each one independently:
1. an accepted 0x6202;
2. status 2 physically sent (`13_visibility status2_sent ≥ 1`);
3. game-side initialization evidence (`initialization_evidence=1`, member type 14 after status 2, and the matching 59-byte send in the PPSSPP log);
4. the operator visually confirms the MHNet hunter;
5. the real hunter keeps operating normally;
6. the synthetic hunter disappears after departure;
7. clean PPSSPP peer removal (no listing after "Removing Friend Peer");
8. MHNet resource closure confirmed (UDP 2/2, TCP 1/1).

Anything less is a partial success. Record which criteria were met. Typical cases are acceptance without visibility, visibility without a clean peer removal, or rendering without disappearance.

**Maximum application transmissions:** 20 (in practice about 16 with one state request).

### Remaining uncertainties (4B.6.3A)

1. Whether status 2 plus template minidata plus type 15 is enough to draw the hunter, and whether periodic type 10 is needed.
2. The member's inactivity timeout, and whether presence plus status-2 refreshes cover it.
3. Whether the 3 s hold and the status-2 refresh are necessary (both are conservative choices).
4. The pose is the shared entry spawn, so it is distinguishable only by operator procedure.
5. Whether the 500 ms grace fixes the lingering-peer issue (proposed mitigation).
6. Armor-slot meanings stay INFERRED.
7. Native iOS acceptance is untouched.

## Stage 4B.6.3B live visibility result

**Runs:** two user-executed runs of the 4B.6.3A live command (`--hall-visibility`, local hunter and pose templates) against owned PPSSPP 1.20.4, ULUS10391, group MHP2Q000. MHFU was alone in the Gathering Hall each time.

**Evidence** is preserved byte-identical in ignored `multiplayer/local/stage4b63/evidence/` (originals untouched):

| File | SHA-256 |
|---|---|
| `mhnet-hall-visibility-live.txt` (run 1) | `e0d586a6518a64219d39577952d132dfcfed881335827389b5029bb0803fb461` |
| `mhnet-hall-visibility-repeat.txt` (run 2) | `f81c4b2bf193389c4b51c552dfe7a3ea52fa314410419d3e3c08a42ccbfbb0d9` |
| `ppsspp-hall-visibility-debug.txt` (both runs; complete log ending in "Leaving main") | `8349c6a36a8e35f25375245820604f72816f775f2cdf35594e05e4d4c3cb24a5` |
| Screen recording, 21:04:05, 28 s, covering run 1 | `88f67849864c4fd9357e103b02e042a926559a3765702e5374637320e12868eb` |

The two screenshots referenced at about 9:05:09 and 9:05:22 PM were **not found on disk** (no image files from that period, and screenshots are saved to the Desktop by default). The screen recording, which covers run 1, was preserved instead, and stills were extracted to `evidence/frames/`. Visual claims for run 2 are operator-reported only.

### Machine-verified results

From the MHNet logs (MHNet monotonic clock):

| Item | Run 1 | Run 2 |
|---|---|---|
| Product / group | ULUS10391 / MHP2Q000 | same |
| Accepted 0x6202 latency | **41 ms** (status 0, remote lobby status 2) | 63 ms |
| Restriction checks / membership change | **1,962** / none | 1,956 / none |
| 0x6201 / 0x6003 / 0x6101 status 2 | **1 / 7 / 6** | 1 / 7 / 6 |
| Valid type 14 / type-15 replies | **1 / 1** (type 14 arrived 831 ms after status 2) | 1 / 1 (817 ms) |
| Observation window | **10,017 ms**, `outcome=complete` | 10,010 ms, complete |
| Translated inbound / translation rejections | **80 / 0** | 77 / 0 |
| Failed outbound sends | **0** | 0 |
| Departure | 0x6205 + 0x6101 status 1, both sent | same |
| Grace | **519 ms**, completed | 518 ms, completed |
| Outbound total | **17** (final prefix 1491, transaction 17) | 17 |
| Sockets | UDP 2/2, TCP 1/1 confirmed closed | same |

Notes:
- Status-2 copy 2 was sent in both runs, because the type 14 came later than 250 ms. The total stayed 17, within the 20 cap.
- The type-14 delay matches the 0.83 s seen in the 4B.4.8 reference.

**From the PPSSPP log** (PPSSPP wall clock; packet lengths, directions and API events only; the clocks are not aligned):

| Item | Run 1 | Run 2 |
|---|---|---|
| PRO join / OPCODE_CONNECT | 21:04:14.074 / .076 | 21:08:50.651 / .661 |
| Received from 127.0.0.2:10000 | 206 × 1, 24 × 8, 186 × 7, 74 × 1 = **17** | same = 17 |
| Sent to MHNet | includes **one 59-byte** send (the type-14 size) at 21:04:19.967, plus two 206-byte sends (0x6202 and its repeat) | one 59-byte send at 21:08:56.547; two 206-byte |
| Last datagrams received from MHNet | 24 + 186 bytes (0x6205 then status 1) at 21:04:29.177 | at 21:09:05.752 |
| PRO leave / "Removing Friend Peer" | 21:04:29.690 / .691, **about 513 ms after** the departure datagrams were read | 21:09:06.270 / .272, about 518 ms after |
| After removal | **0** `Peer [MHNet]` lines, **0** sends to 127.0.0.2, every `PeerList [Active: 0]` (1,289 samples) | 0 / 0 / Active 0 (1,286 samples) |

The 17 receive lengths match MHNet's 17 outbound datagrams exactly by PSP size:
- 206 = 0x6201;
- 24 = 7 × 0x6003 + 0x6205;
- 186 = 6 × status 2 + status 1;
- 74 = type 15.

### Visual and operator evidence

**Run 1, from the recording stills (`evidence/frames/`; the PPSSPP to recording time mapping is approximate):**
- About 2 s after the PRO join, consistent with the 0x6201 receipt at 21:04:16.097, the game shows **"MHNet has entered the Gathering Hall."** and the hall roster panel lists **MHNet** below the real hunter. This notice comes from the participant record (event 5), before status 2.
- Shortly after the first status-2 datagram (21:04:19.163), **a rendered hunter with the overhead name "MHNet"** stands at the hall entrance, clearly apart from the real hunter. Its appearance is consistent with the template: no armor pieces visible and a sword-and-shield weapon.
- At about 21:04:29 the game shows **"MHNet has left the Gathering Hall."**, the synthetic hunter is gone, and the roster lists only the real hunter.

**Run 2:** the operator reports reproduced visibility, and confirmed that the real hunter moved normally during the run. These points are operator observations, not machine-verified. Run 2's logs independently verify the protocol and cleanup results above.

### Success criteria

| # | Criterion | Run 1 | Run 2 | Evidence type |
|---|---|---|---|---|
| 1 | Accepted 0x6202 | ✓ | ✓ | MHNet log; PPSSPP 206 receive/send |
| 2 | Status 2 physically sent | ✓ (6) | ✓ (6) | MHNet log; PPSSPP 186-byte receives |
| 3 | Game-side initialization evidence | ✓ | ✓ | Member type 14 (MHNet) plus a 59-byte PPSSPP send |
| 4 | Visual confirmation of the MHNet hunter | ✓ | ✓ (operator) | Recording stills (run 1); operator (run 2) |
| 5 | Real hunter operates normally | not exercised (the real hunter stood still in the recording) | ✓ (operator) | Operator, run 2 |
| 6 | Synthetic hunter disappears after departure | ✓ | ✓ (operator) | Recording stills plus leave notice (run 1) |
| 7 | Clean PPSSPP peer removal | ✓ | ✓ | PPSSPP log: no listing or sends after removal, Active 0 |
| 8 | MHNet resource closure | ✓ | ✓ | MHNet log: UDP 2/2, TCP 1/1 |

**Stage 4B.6.3B is successful.** A synthetic MHNet participant, built natively and translated by MHNet, is accepted, rendered, listed and removed by actual PSP MHFU.

### Departure mitigation

The lingering peer seen in 4B.6.2 **did not recur in either run**. In both, PPSSPP read the 0x6205 and the status-1 minidata about 0.5 s *before* processing the PRO disconnect. In 4B.6.2, the 0x6205 was read 17 ms *after* removal.

The improvement **cannot be attributed to the 500 ms grace alone**: the departure sequence also gained the 0x6101 status 1, and the earlier run had no status-2 lifecycle. The ordering explanation stays INFERRED, and the installed-build behaviour behind the 4B.6.2 issue remains unverified at source level.

### Limitations that remain

- No outbound synthetic hunter **movement** (type 10) has been tested; the synthetic hunter stood still.
- No **long-duration** synchronization: each window was 10 s, and inactivity timeouts are unknown.
- No **native iOS** integration: the participant was synthesized by a standalone process.
- No **cross-platform** Gathering Hall session between a native game and PPSSPP.
- No **cooperative quest** synchronization.
- Equipment fidelity beyond the unarmored template and armor-slot meanings stay INFERRED.

## Stage 4B.6.4 proposed minimum movement diagnostic (superseded by 4B.6.4A)

**Goal.** Make the visible synthetic hunter walk one short, deterministic path between observed valid positions, then stand still and depart. The successful 4B.6.3B lifecycle and departure stay unchanged.

**Evidence (CONFIRMED static, 4B.4.4/4B.4.6; VERIFIED capture, 4B.4.8):**
- **Type-10 payload:** f32 X, f32 Z, u16 heading, state 0xB and motion 0xC. Bytes 0xA, 0xD and 0xE–0xF are not written or read, and are zero-filled by the codec. The receiver looks the sender up through its slot identity, so type 10 only takes effect after slot assignment (status 2).
- **Cadence:** the genuine producer sends every 20 frames, about 667 ms (VERIFIED 665–668 ms), unconditionally, even when standing still.
- **Receiver interpolation:** it sets current to target over **20 steps** (per-axis delta / 20), which matches the cadence. It **snaps** when the target is far; the snap threshold is UNKNOWN. Heading is applied only when the Cockpit check for that state and motion passes.
- **State and motion:** state was always 0 in the capture. Motion values seen: 0 (standing), 1 (walking; about 110 units per sample), 2 (faster; 224–366 units per sample, likely running), and 4 once (a transition). The receivers' "normal" motion set is {0, 1, 2, 3, 4, 12}; state 6 and motion changes trigger state transitions.
- **Observed walk from the entrance (VERIFIED):**
  - Both hunters, independently, walked from the hall entrance spawn: two or three motion-1 samples (steps of about 78–114 units, constant heading), then motion 0 at the final position, with a repeated motion-0 sample one cadence later.
  - The iPad joiner's segment starts exactly at the spawn pose used by the 4B.6.3A pose template.

**Proposed design (PROPOSED; implementation separately authorized):**
1. **Path template.** A new offline extractor writes a short *movement template* to ignored `local/`: the joiner's first walk segment starting at the entrance spawn, as consecutive type-10 payloads 0x0–0xD (for example 3 walk samples plus 2 standing samples). It applies the same chronology and containment rules as the pose extractor. Validation:
   - finite X/Z;
   - state 0;
   - motion in {0, 1};
   - the last sample has motion 0;
   - each step no larger than the largest observed walking step;
   - the first sample within one walking step of the pose template.

   Values are game-produced, and nothing is interpolated or invented.
2. **Lifecycle.** The 4B.6.3A sequence runs unchanged up to the first valid type 14 and its type-15 reply, plus a short settle (about 1 s, PROPOSED). Then the template samples are sent **once each at the 667 ms cadence**, followed by the standing sample repeated at that cadence for the rest of the window, to mirror the unconditional genuine producer. Type-15 replies after movement report the **current** template pose, not the spawn.
3. **Budget.** At most 5 path samples, plus standing repeats until the window ends (≤ 15 for a 10 s window). The total cap rises from 20 to about 40 and is fixed exactly at implementation. Everything else is unchanged: presence, the status-2 refresh, departure, grace and continuous restrictions. No autonomous or continuous movement, no running (motion 2) and no state 6.
4. **Observation.** The operator confirms that the MHNet hunter walks a short distance from the entrance, plays a walking animation, stops and faces the template heading. Real-hunter movement and clean departure are checked as in 4B.6.3B. Success needs operator confirmation.
5. **Remaining uncertainties it would answer:**
   - whether the receiver interpolates smoothly with genuine cadence and step sizes;
   - whether the standing repeats are needed;
   - whether heading applies (it depends on the Cockpit check);
   - whether type-15 pose updates matter mid-window.

## Stage 4B.6.4A bounded movement mode (implemented, not run live)

**Status.** Implemented in `mhnet_pro_probe` and verified with scripted seams and actual loopback sockets only. No type-10 datagram has been sent live. Correct visual movement can only be confirmed by the operator watching the game. Protocol-level success is not proof of it.

### Activation

`--hall-movement --allow-movement-transmission --movement-template <local file>` is required on top of every visibility gate (`--hall-visibility`, `--allow-status2-transmission`, `--pose-template`, `--hunter-template` and all 4B.6.1 gates).
- Movement options without `--hall-movement`, or `--hall-movement` without `--hall-visibility`, are rejected before any socket opens.
- `hall_outbound_permitted(HallMode, kind)` allows type 10 (`walk`, `stationary`) **only in movement mode**.
- Announcement-only (cap 3), visibility-only (cap 20) and receive-only modes are unchanged.

### Movement template

`multiplayer/tools/extract_movement_template.py` writes ignored `local/stage4b64/movement-template.bin` plus a provenance file. It uses the path containment shared with the other extractors.

**Format:** 2–6 samples of 12 bytes each, little endian: f32 X, f32 Z, u16 heading, u8 state, u8 motion. No identities, names, headers, prefixes or transactions.

**Selection** (same joiner and hall-entry lifecycle as the pose template):
1. Find the first status-1 0x6201 and its first type-15 reply.
2. After that reply, take the joiner's complete 74-byte 0x6402 type-10 broadcasts in order.
3. Find the first sample that leaves the spawn pose while the preceding sample equals the spawn exactly.
4. Take consecutive walking samples, then standing samples until the standing position repeats.

Gaps over 1.1 s (observed cadence 0.52–1.04 s) are discontinuities, and a lifecycle end (a new 0x6201 or 0x6205) stops the search.

Continuity rules:
- the preceding spawn sample must be standing (state 0, motion 0) and come 0 < gap ≤ 1.1 s before the first walking sample;
- every interval in the trajectory must be positive and ≤ 1.1 s;
- the settling repeat must have the standing profile;
- a walk that never settles inside the lifecycle is rejected.

**Validation** (extractor and probe; diagnostic restrictions derived from the evidence):
- finite X/Z, state 0, motion 1 (walking) then 0 (standing), ending standing, no walking after standing;
- every step, including the first one from the pose template, ≤ 118 units (largest observed walking step: 117.7);
- each walking sample's heading within 45° of the next displacement (a forward walk);
- standing samples keep the previous heading;
- 2–6 samples.

**Real template (local, values not tracked):** the 4B.4.8 joiner's first walk from the entrance, packets 619 → 639 (84.6 s → 86.6 s).
- Samples: 4 (walk, walk, stand, stand).
- Steps from spawn: 78.5, 112.0, 114.0, 1.5 units.
- Walking heading deviation from the next displacement: 12.7° and 0.0°.
- The next sample repeats the final position.
- Regenerated with the continuity rules: the bytes and SHA-256 are unchanged. The spawn sample was standing and 0.67 s before the walk.
- The same walk shape appears independently for the second hunter.

### Lifecycle

The visibility lifecycle stays unchanged; the movement phase sits inside its observation window.
1. Announce, then verify an accepted 0x6202.
2. Run the 3 s join hold with presence.
3. Send status 2.
4. Wait for a valid type 14 and **send the type-15 reply successfully**. Movement never starts without this state exchange.
5. Wait 1 s after that reply.
6. **Feasibility check:** the whole path (samples × 667 ms) must fit in the remaining window. Otherwise movement does not start at all (`not_started_window`); a partial path is never started.
7. Send each template sample once, then the final standing sample repeated until the window ends. The next update becomes due **667 ms after the previous update's successful local send completes** (set when its result is processed). Only one type-10 operation is ever outstanding, so successful transmissions are at least 667 ms apart even if a send was delayed (for example by `would_block`).
8. Then departure (0x6205 + status 1), the 500 ms grace, DISCONNECT and closure, unchanged.

Presence and status-2 refreshes continue throughout.

**Deadline enforcement.** The path-fit check at step 6 is **nominal**: it assumes nominal cadence and cannot guarantee completion against later transport or scheduler delays. Before every physical bridge pump, an unsent type-10 operation whose window has expired is cancelled. Cancellation never advances the pose, is not counted as a send failure and is never retried. No type 10 is physically sent after the deadline. A path cut short this way is reported as `movement_status=incomplete_window` with a `partial` outcome, and departure capacity is unaffected.

**Scheduling.** All waits use monotonic time. After a delayed scheduler tick there is **no catch-up burst**:
- type 10 resumes 667 ms after the late send;
- presence and status-2 refreshes resume one interval after the late tick instead of sending the missed intervals back to back.

### Type-10 construction

Each update is a native 0x6402 type 10, built independently:
- family 1, kind 0x10, outer broadcast alias, nested broadcast alias;
- descriptor = the synthetic name;
- payload X, Z, heading, state and motion; bytes 0xA, 0xD and 0xE–0xF are zero (unwritten and unread);
- **prefix 0 and repeat 0, sent once** (VERIFIED: every captured type 10 has prefix 0, repeat 0, broadcast, 74 bytes);
- the next shared transaction.

Copies are never repeated (unlike minidata). The codec translates each update to 74 PSP bytes; the dry run round-trips every template sample.

**Counter progression** (scripted `full` scenario): presence and minidata keep advancing the prefix (207, 231, 255, 441, …), while type 10 and type 15 use prefix 0. The transaction increases by one per record across every kind; for example, type 15 = 5, then type 10 = 7, 8, 10, 12, and so on, interleaved with presence and refreshes.

### Pose consistency

`current_pose` starts as the spawn pose template. It advances to a sample **only when that sample's type-10 local send succeeds**. Later type-15 replies use `current_pose`: X, Z, heading, state 0, the sample's motion, area and flag 0.

This is the **latest target MHNet transmitted**, not the remote game's interpolated position, which MHNet cannot observe. The report shows `reply_pose=latest_transmitted_target` and counts `replies_after_movement`.

### Budget (exact, enforced)

| Item | Cap |
|---|---|
| Walking updates (template samples) | 6 |
| Stationary updates | 15 |
| Combined type 10 | **15** (= 10,000 / 667), also bounded by the window |
| Visibility messages | Unchanged (0x6201 ×2, 0x6003 ×7, status 2 ×6, type 15 ×3, departure ×1, status 1 ×1) |
| **Total in movement mode** | **35** (visibility-only stays 20) |

The type-15 cap stays at 3. With the real 4-sample path and a type 14 arriving about 0.8 s after status 2, a 10 s window gives about 4 walking and 7–8 stationary updates, so about 29 datagrams in total.

### Failure handling

All earlier safeguards apply to type 10:
- the exact expected peer, BSSID and generation, checked before every submission and pump;
- late hall-full handling;
- per-kind and total caps;
- deadlines;
- separate primary and cleanup outcomes;
- the grace.

Type 10 is never sent after a membership change, a late hall-full, the start of departure, the end of the window or a movement failure.

**Movement send failure:** no further type 10, the pose is not advanced, the failure is preserved (`movement_status=send_failed`, `type10_failed`), and bounded departure follows. An update cancelled because departure started is logged and is not counted as a failure.

**Outcome:** `complete` requires all of the following; otherwise it is `partial` (exit 1):
- every template sample sent;
- no type-10 failure;
- the existing visibility conditions.

**`hall_report.15_movement`** reports:
- status (`completed`, `not_started_no_state_exchange`, `not_started_window`, `incomplete_window`, `send_failed` or `stopped`);
- path samples, whether movement started, and when relative to status 2;
- `trajectory_sent=N/total` (template samples sent), split into `walking_updates` (motion 1) and `trajectory_standing_updates` (the template's motion-0 samples);
- `final_standing_repeats` (repeats after the trajectory), `type10_total` and `type10_failed`;
- whether movement completed;
- replies after movement and the reply pose source;
- `visual_movement=operator_confirmation_required`.

### Verification (synthetic, isolated)

**`mhnet.pro_probe` (3,282 checks)** adds:
- **movement authorization:** each flag required; movement requires visibility; stray options rejected in other modes;
- **mode allowlist:** type 10 forbidden in announcement and visibility modes; caps 6/15/15 with totals 3/20/35;
- **template validation:** sample count, state, running, missing final standing, walking after standing, spawn mismatch, excessive step, heading inconsistency, a turning standing sample, NaN, partial sample, non-stationary pose; plus builder round-trip;
- **seven movement scenarios:** full (exact type-10 bytes, counter progression, movement starting ≥ 1000 ms after the first type 15, 667–700 ms spacing, a second type 14 answered with the latest target), no state exchange, window too short, movement send failure, peer joining during movement, delayed scheduler tick (no burst), and late hall-full during movement;
- **three timing scenarios:**
  - a type-10 send blocked by `would_block` for 400 ms then succeeding, checking that *successful-send* spacing stays ≥ 667 ms;
  - a trajectory send blocked across the observation deadline, which is cancelled without being sent and gives `incomplete_window` and `partial`, with departure still sent;
  - a scheduler delay that stops the path completing.

  Every movement scenario also checks that no successful type 10 is sent after the window.

**`multiplayer/tools/test_extract_movement_template.py` (16 synthetic cases):**
- chronology: walk before the reply, member samples, walk not starting at spawn, walk after departure;
- invalid fields: running, NaN, excessive step, heading, standing turn, walking after stopping, state;
- structure: missing final standing, discontinuity, too many samples, incomplete record;
- continuity: spawn sample not standing, spawn gap too large, non-increasing time, settling repeat not standing, walk that never settles.

**`mhnet.hall_probe_loopback`** now also runs movement mode on actual sockets (5 s window). The scripted endpoint answers with a type 14; MHNet completes the 4-sample walk plus stationary updates, received in template order, then departs, with all sockets closed.

Both builds pass 19/19. The dry run with all three real local templates round-trips every record, including the four type-10 updates, through the codec (`fits_window=1`).

### Stage 4B.6.4B live procedure (not executed)

**Do not run until separately authorized.** Prerequisites are those of 4B.6.3B, plus:
- **Clean peer list:** confirm it in the SCENET log.
- **Positioning:** the real hunter stands away from both the entrance and the walk path. The template walks from the entrance spawn roughly in the direction the joiner walked in the capture.
- **Recording:** **record the whole experiment** from launch until about 3 s after exit.
- **Movement template:** if `multiplayer/local/stage4b64/movement-template.bin` (48 bytes) is missing, regenerate it from the repository root:

```bash
python3 -I multiplayer/tools/extract_movement_template.py multiplayer/local/stage4b48/decoded.json multiplayer/local/stage4b64/movement-template.bin
```

**PPSSPP logging:**

```bash
/Applications/PPSSPPSDL.app/Contents/MacOS/PPSSPPSDL 2>&1 | tee "$HOME/Desktop/ppsspp-hall-movement-debug.txt"
```

**Dry run:**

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
  --hall-visibility --allow-status2-transmission \
  --pose-template /Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4b63/pose-template.bin \
  --hall-movement --allow-movement-transmission \
  --movement-template /Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4b64/movement-template.bin \
  --hall-name MHNet --announce-copies 2 --response-ms 3000 --visibility-observe-ms 10000 \
  --overall-ms 30000 --hall-max-datagrams 512
```

**Live run:** the same arguments with `--execute` in place of `--dry-run`, piped to a log:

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
  --hall-visibility --allow-status2-transmission \
  --pose-template /Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4b63/pose-template.bin \
  --hall-movement --allow-movement-transmission \
  --movement-template /Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4b64/movement-template.bin \
  --hall-name MHNet --announce-copies 2 --response-ms 3000 --visibility-observe-ms 10000 \
  --overall-ms 30000 --hall-max-datagrams 512 \
  2>&1 | tee "$HOME/Desktop/mhnet-hall-movement-live.txt"
```

**Manual confirmation required (each one independently):**
1. the synthetic hunter appears at the entrance;
2. an actual **walking animation** plays;
3. the **position changes** along a short path;
4. the final **facing direction** matches the walk;
5. the movement is **smooth**, not jumping or teleporting;
6. the hunter **transitions to standing** and stays put;
7. the real hunter can still be **controlled normally**;
8. the synthetic hunter **disappears cleanly** after departure;
9. **clean PPSSPP peer removal** in the log.

The tool's `hall_report.15_movement status=completed` shows only that every update was locally sent.

**Maximum application transmissions:** 35 (about 29 expected).

### Remaining uncertainties (4B.6.4A)

1. Whether the receiver interpolates our updates smoothly. The snap threshold is UNKNOWN; template steps stay within observed walking steps.
2. Whether heading is applied (it depends on the receiver's Cockpit check for that state and motion).
3. Whether the standing repeats are needed (the genuine producer sends unconditionally).
4. Whether type-15 replies after movement are consistent with the remote game's own interpolated state.
5. Whether the walk direction relative to the real hunter's position keeps the two distinguishable (operator positioning).
6. Unchanged: long-duration sync, native iOS, cross-platform sessions, quests, equipment beyond the template.
7. **Known limitation (observed in a scripted test, root cause not established):** after a scheduler stall longer than the 5 s PDP write timeout, the first datagram queued right after the stall can be finalized locally as `timeout` instead of being sent. This is INFERRED to relate to the Session clock at queue time. It appears as a reported send failure, never as an unauthorized or late transmission. The scripted tests use stalls shorter than the write timeout.

## Stage 4B.6.4B live movement result

**Run:** one user-executed run of the 4B.6.4A live command against owned PPSSPP 1.20.4, ULUS10391, group MHP2Q000, with the hunter, pose and movement templates.

**Evidence** is preserved byte-identical in ignored `multiplayer/local/stage4b64/evidence/` (originals untouched), with stills in `frames/`:

| File | SHA-256 |
|---|---|
| `mhnet-hall-movement-live.txt` | `ac3e6d92aa55033c745f06658daeaa560475b6459dc02255d13ffabc74594601` |
| `ppsspp-hall-movement-debug.txt` (complete log) | `47ca925d12da65b1f8fbea4de3161260938d28f6a45eeccbbc16a377db9dfdfe` |
| Screen recording, 22:00:38, 32.7 s | `abaae8c8d5af23503b91d6e27ea8c7b435052476c064a8447bc95956615ac7e3` |

### Machine-verified results

**MHNet log** (MHNet clock):

| Item | Result |
|---|---|
| Product / group | ULUS10391 / MHP2Q000 |
| Accepted 0x6202 | **50 ms**, status 0, remote lobby status 2 |
| Restriction checks | **1,837**, no membership change |
| State exchange | 1 valid type 14 (830 ms after status 2), 1 type-15 reply sent |
| Movement start | **1,848 ms** after status 2, about 1,020 ms after the type-15 completion |
| Trajectory | **4/4** samples sent: **2** walking and **2** standing updates |
| Final standing repeats | **9** |
| Type 10 total | **13**, 0 failures |
| Successful type-10 send intervals | **min 667 ms, max 681 ms** (12 intervals) |
| Last type-10 send | 9,935 ms after status 2 (inside the window) |
| Outbound total | **30** sent: 1 announce, 7 presence, 6 status 2, 1 type 15, 13 type 10, 1 departure, 1 status 1. Final transaction 30 = 29 records + 1 status-2 copy |
| Failed sends | 0 |
| Inbound | **81** translated, 0 rejected |
| Observation | **10,018 ms**, `outcome=complete`, movement `completed` |
| Departure | 0x6205 + status 1 sent; grace **519 ms**, completed |
| Sockets | UDP 2/2, TCP 1/1 confirmed closed |
| Post-movement type 15 | none requested (`replies_after_movement=0`) |

**PPSSPP log** (PPSSPP clock; lengths and directions only):
- Received **30** datagrams from 127.0.0.2:10000: 206 × 1, 24 × 8, 186 × 7, **74 × 14**. The 74-byte ones are 1 type 15 plus 13 type 10, matching MHNet's sends by size.
- One 59-byte send (type-14 size) at 22:01:00.198, followed by the first 74-byte receive (the type-15 reply) at 22:01:00.230.
- The 13 following 74-byte receives are spaced 664–702 ms on PPSSPP's clock (the first gap of 1,035 ms is the settle delay after the type 15).
- Departure datagrams (24 + 186) were read at 22:01:09.439, and PRO leave / "Removing Friend Peer" followed at 22:01:09.941 / .953, about 0.5 s later.
- After removal: no MHNet peer listing, no sends to 127.0.0.2, and `PeerList [Active: 0]` in all 3,995 samples.

### Visual evidence

**Recording-verified** (stills at 0.4 s spacing):
- the MHNet hunter is present at the entrance;
- it moves through several intermediate positions with alternating stride poses (a walking animation), with no visible jump between consecutive stills;
- it ends standing with its back toward the counter area, consistent with the direction of travel; the exact heading cannot be judged at this resolution;
- after departure it is gone from the scene and the roster lists only the real hunter.

Late in the run the recording also shows the real hunter changing position, with the camera rotating and on-screen controls visible. That is the real player moving during this run.

**Operator-reported:** MHNet walks naturally from the Gathering Hall entrance toward the quest counter.

**Stage 4B.6.4B is successful.**

### Reporting discrepancy: `outbound_total`

`hall_report.12_verdict outbound_total=17` while 30 datagrams were sent.
- **Cause: a reporting omission, not a design choice or an enforcement gap.** The report formula adds only the 4B.6.3A kinds (announce, departure, presence, status 2, type 15, status 1); it was written before movement existed and never gained `walk_sent + stationary_sent`.
- **Enforcement is correct:** `submit_kind` checks the sum of *all* submitted kinds (`total_submitted()`), including walking and stationary type 10, against `hall_outbound_total_cap(movement) = 35`.
- **Proposed fix** (separate executable change): add `walk_sent + stationary_sent` to `outbound_total`, and assert in the scripted movement scenarios that `outbound_total == datagrams actually sent`.

### Synthetic hunter phase closed

The PSP-side synthetic participant lifecycle is demonstrated end to end in actual MHFU:
- hall entry: 0x6201 → 0x6202;
- presence;
- visibility: status 2, type 14/15, rendered name and roster entry;
- movement: walk, then stand;
- departure: 0x6205 + status 1, leave notice, clean PPSSPP removal.

The synthetic hunter stays a bounded diagnostic and is not developed into a game client.

**Limitations that remain:**
- no native iOS endpoint tested;
- no actual mixed-platform session;
- no long-duration synchronization;
- no equipment beyond the captured unarmored template;
- no live post-movement type-15 request observed;
- no cooperative gameplay synchronization;
- the prolonged scheduler-stall timeout remains unresolved.
