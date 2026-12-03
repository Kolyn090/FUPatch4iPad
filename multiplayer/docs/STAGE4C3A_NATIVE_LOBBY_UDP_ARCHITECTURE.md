# Stage 4C.3A: Native Lobby UDP Integration Architecture

**Stage 4C.3D update:** the [bidirectional implementation record](STAGE4C3D_BIDIRECTIONAL_LOBBY_UDP.md)
extends the approved receive lifetime with atomic outbound stamps, frozen routes and one-shot
permits. Its restricted family allowlist deliberately excludes `6202` and departure families.
Initial physical transport acceptance is separate from the original visibility, handshake,
appearance, movement and departure goals below, which remain mandatory for the subsequent
lobby interoperability milestone. No physical bidirectional acceptance is claimed. Where the
historical queue-lock, send-retry or departure proposal differs, the new record defines the
implemented outbound contract; accepted receive behavior remains governed by Stage 4C.3C.


**Status:** plan **approved** (decisions D1–D4 resolved in §9); Stage 4C.3B (offline dry run) implemented, self-review corrections M1 and L1–L5 applied (§10.7), final self-review found no Critical, High or Medium issue (§10.8). No IPA signing, installation, network or device work. Base: `ee8f8a2` plus the uncommitted 4C.3B implementation.

Sections 1–8 are the original investigation. Where §9 differs from them (queue sizes, the inbound overflow policy, the enable mechanism), §9 governs.

**Goal:** mutual hunter visibility in the Gathering Hall using real, game-generated native lobby traffic. That means:
- carrying native MHFU's own lobby datagrams to PPSSPP's PSP MHFU, translated by the existing lobby codec;
- carrying PSP datagrams back, translated, into the native game's own receive path.

No synthetic announcements, fabricated equipment or artificial movement.

## 1. Existing implementation (exact references)

| Component | Where | What it gives 4C.3 |
|---|---|---|
| `PdpSocketIo` | `mhnet/include/mhnet/pdp_socket.hpp`, `src/pdp_socket.cpp` | Real non-blocking IPv4 UDP behind `PdpSocketSyscalls` (test seam). Two datagram sockets at most; the exact bind is confirmed with `getsockname`; no connect, broadcast or reuse options; close accounting (`PdpSocketStats`) |
| `PdpBridge` | same files: `open()`, `submit_lobby()`, `pump()`, `receive_lobby()`, `drain_sends()`, `close()` | Single-threaded driver over `Session`. `open()` acquires logical ports 10000 (lobby) and 20001 (gameplay) **in the joined generation**. `submit_lobby` preflights routing with the codec's own parser and reserves a full fan-out. `pump` flushes sends, then bounded reads (`receive_budget`); the source must be a registered peer's IPv4 and the logical port equal to the physical one (port offset 0); oversized or truncated datagrams are dropped; gameplay (20001) is consumed and dropped. `receive_lobby` returns a translated `NativeLobbyDatagram {generation, source MAC, source_alias, ports, bytes}`. States `closed`/`open`/`degraded`/`closure_uncertain` (never reopens) |
| `PdpTransport` | `include/mhnet/pdp_transport.hpp`, `src/pdp_transport.cpp` | Registry-authoritative datagram plane. `acquire` binds `local.ipv4:port`, which is `lan.local` in LAN mode. `send` fans out to registry peers at `peer.ipv4:port`. `incoming` resolves the source IPv4 to an admitted peer. `synchronize` purges removed peers and old generations. Bounded queues (32 sends, 32 received, 64 outcomes), write timeout 5 s |
| `Session` lobby API | `src/session.cpp`: `send_lobby` (~l.496), `receive_lobby` (~l.507), `lobby_context` (~l.482) | `send_lobby` checks the destination is an active peer, translates native→PSP (`allow_local_source` only for the local MAC) and sends on 10000. `receive_lobby` translates PSP→native and accepts only all-broadcast or all-to-local datagrams. `experimental_hall` comes from `SessionConfiguration` |
| Lobby codec | `include/mhnet/lobby_codec.hpp`, `src/lobby_codec.cpp` | Base allowlist (l.19–27): `0x6001`–`0x6004`, `0x6205`, `0x66xx`/`0x67xx`, `0x6507`, `0x6609`, `0x660b`. With `experimental_hall` (l.44–49): `0x6005`, `0x6201`, `0x6202` (participant 206 B PSP ↔ 242 B native), `0x6101` (minidata), `0x6402` types 10/14, `0x6404` type 15. Identity conversion MAC6 ↔ native peer16 (alias). Anything else, including guild-card types 2/3/16, makes the whole datagram fail |
| `ControlSocket` data-plane opt-in | `include/mhnet/control_socket.hpp`: `create(config, options, out, calls, data_io)`, `data_plane_session()` | Without a data io the Session uses `ClosedDataIo` (fail-closed). That is what the 4C.2 owner uses today (`native_owner.cpp` `start_pending`, `ControlSocket::create(sc, so, created, calls_)`) |
| Adapter UDP stubs | `src/native_adapter.cpp` l.250–257 | `udp_open`/`udp_close` refcount; `send_udp` drops and returns 0; `receive_udp` returns 0; `matching_flg` is true only when matched (l.58) |
| Native hooks | `native/mhnet/mhnet_native.mm`: `h_UdpOpen`, `h_UdpClose`, `h_sendUDP`, `h_sendUDPALL`, `h_didReceiveData`, `h_receiveUDP` | MHNet mode: sends are dropped and counted (UDP disabled); receive returns 0 without writing; GameKit's `didReceiveData` is dropped |
| Owner and generations | `src/native_owner.cpp`: `drive`, `issue_operations` (departure grace l.153), `settle` | One session per generation, a fresh `ControlSocket` per generation; joined/roster/closed results tagged with the adapter generation |

## 2. Native ABI of the UDP surface (CONFIRMED from the identified binary)

**Send** (wrapper `0x100456D44`, the GAMECENTERSUPPORT_SURFACE §5 send path):
- The game passes `peer[16]`, `port`, `payload` and `length`. The wrapper checks `matchingFlg`, then builds an `NSMutableData` holding a **4-byte envelope** plus the payload: byte 0 = 0 (type), byte 1 **unwritten**, bytes 2–3 = port little-endian.
- It calls `sendUDPALL:` if the peer equals the twelve-`X` sentinel, otherwise `sendUDP:playerID:` with an `NSString` built from the 16-byte peer (`stringWithCString:` UTF-8). It then releases both objects.
- **The originals return** (`0x1004558DC` / `0x100455994`): `-1` when not matching, `0` on success, `1` on a `GKMatch` error. Any nonzero result becomes `-1` at the game facade.
- **Ownership:** the payload is valid only during the call and the wrapper releases it afterwards, so a hook must copy it before returning.

**Receive** (`0x100453F34`, `receiveUDP:maxLength:sender:recvPort:`). Under `_recvLockUDP` it takes the first record:
- if the record is shorter than 4 bytes it returns 0 but still removes the record;
- otherwise it copies `n = min(length − 4, maxLength)` bytes from `+4`; any **excess is silently truncated**;
- it writes the 16-bit port from envelope bytes 2–3 (a raw copy);
- it **zeroes 16 bytes** of `sender` and `strncpy`s the sender string (at most 16);
- it removes the record and **returns n**; an empty queue returns 0.

The facade maps 0 to WOULD_BLOCK, otherwise `*len = n`. The game's buffer and `sender[16]` belong to the caller and are written only during the call.

**Envelope placement:** the envelope exists only inside `GameCenterSupport`. The game payload never contains it, and `didReceiveData` accepted a record only with length ≥ 4, type 0 and `_handleUDP ≠ 0`. 4C.3 therefore strips the envelope on send, carries no envelope across MHNet, and **never** puts one into the native receive buffer. The port out-parameter is filled from the logical port (10000).

**Sender representation:** native peer identities are the MHNet alias (12 lowercase hex digits + 4 NUL), the same 16 bytes as roster entries (`encode_unicast`). On receive, `sender` gets exactly those 16 bytes; on send, the `NSString` is decoded back to an alias, then to a MAC (`decode_unicast`).

## 3. Outgoing path (native → PSP)

```
game -> wrapper 0x100456D44 -> h_sendUDP / h_sendUDPALL      [game thread]
   1. MHNet mode and matchingFlg (adapter); otherwise return -1, as the original does
   2. Validate the envelope: length >= 4, type 0, port 10000; port 20001 (gameplay) is refused
   3. Destination: sendUDPALL = broadcast; sendUDP = NSString UTF-8 (<= 16 bytes) zero-padded
      to the 16-byte alias, then decode_unicast; it must be an admitted remote in the current roster
   4. Copy the payload (without the envelope) into a bounded outbound queue tagged with the
      adapter generation; wake the owner
   5. Return 0 (accepted locally, the analogue of GKMatch's unreliable mode); 1 if the queue is
      full or the request is invalid (the facade sees -1)
-> owner thread: for the current generation only (stale entries dropped and counted):
      PdpBridge::submit_lobby(dest MAC or broadcast, payload)
        -> Session::send_lobby: active-peer check, codec native->PSP, PdpTransport fan-out
      PdpBridge::pump: physical sendto(lan.local:10000 -> peer.ipv4:10000)
```

- **Return semantics:** a 0 from the hook means only local acceptance, like the original's `GKMatch` unreliable mode. Failures after acceptance (codec rejection, peer gone, socket error) are counted and logged, never reported back to the game.
- **Codec failure:** a datagram the codec does not accept (non-allowlisted key, guild card, malformed) is **dropped whole**. No partial or fabricated substitute is sent.

## 4. Incoming path (PSP → native)

```
owner thread: PdpBridge::pump -> recvfrom on lan.local:10000
   checks: source IPv4 = an admitted peer (LAN allowlist already applied at admission),
           physical source port == 10000 (offset 0), not truncated, <= kMaxPdpDatagram,
           current generation (PdpTransport/Session)
-> PdpBridge::receive_lobby: codec PSP->native; recipient all-broadcast or to-local only
-> bounded inbound queue: {generation, 16-byte source alias, port 10000, native bytes}
game thread: h_receiveUDP(buffer, maxLength, sender, port)
   pops the oldest entry for the current generation while UdpOpen refs > 0;
   n = min(size, maxLength) (truncation mirrors the original), memcpy;
   sender: zero 16 bytes, copy the alias; *port = 10000; return n (0 when empty)
```

**Queue behaviour:**
- **Full inbound queue:** drop the oldest and count it. This mirrors the original 64-entry drop-oldest UDP queue; the proposed capacity is smaller (section 5).
- **Generation change or attempt end:** the queue is flushed.
- **`UdpOpen` refcount 0:** entries are discarded, mirroring `_handleUDP`.

## 5. Lifecycle and safety

**Threads.** Only the owner thread touches `Session`, `PdpBridge`, `PdpSocketIo` and sockets. Game and main threads touch only:
- the adapter (its short lock);
- two new bounded queues, each with its own leaf mutex, never held while calling the adapter, the bridge or Objective-C.

**Lock order:** adapter → (none). A queue lock is never held across another lock.

**Bounded queues (preallocated, no allocation on the game thread):**
- outbound: 32 entries × ≤ 1,280 B (largest observed native lobby datagram, to be confirmed in 4C.3B; hard cap `kMaxPdpDatagram`);
- inbound: 32 entries × ≤ 8,192 B.

Drops are counted per reason.

**Data-plane lifetime (per generation, owner-owned):**
- **Create:** `PdpSocketIo` + `ControlSocket::create(..., data_io)` with `SessionConfiguration::experimental_hall` set.
- **Open:** `PdpBridge::open()` **after** `joined` (it needs the joined generation).
- **Close:** at leave, after the departure grace, before PRO DISCONNECT, so the game's own `0x6205` departure is still flushed during the existing 500 ms grace; and at failure or shutdown.
- **Uncertain close:** a UDP close that is uncertain blocks the owner, like an uncertain control close.

**Membership:** `PdpTransport::synchronize` already purges removed peers. Inbound entries from a peer removed from the roster are flushed; outbound to a non-member is refused at the hook (roster check) and again in `Session::send_lobby`.

**Stale traffic:** every queue entry carries the generation. The owner drops outbound entries of other generations; the hook drops inbound entries of other generations.

**LAN restrictions:** unchanged. Only admitted peers (LAN allowlist), exact local bind, port offset 0, no broadcast socket option (broadcast = per-peer unicast fan-out, so no multicast entitlement is needed).

**Pass-through:** in pass-through mode every UDP hook still forwards to the original unchanged.

**Opt-in:** UDP stays off unless explicitly enabled. Options are a marker file (like `lnprobe`) or a schema field; decision D2.

**4C.2 acceptance cases.** Still open from the 4C.2.4 ledger, and recommended to be closed (control plane only) before the first live UDP run, because UDP adds sockets to the same lifecycle:
- backgrounding during a session;
- termination `stop()`;
- immediate same-MAC reconnect and remote cleanup;
- cancel during each phase on the device.

Also keep the `lnprobe` marker **off**, since the duplicate-address hypothesis is unproven.

## 6. Packet compatibility

| Family | Codec | Evidence | 4C.3 status |
|---|---|---|---|
| `0x6201` announce / `0x6202` response (participant) | Hall gate | 4B.6.2: PPSSPP accepted a translated 0x6201 and replied 0x6202 | Needed for presence. Built from the **real** native participant record (242 B), not a template |
| `0x6005` | Hall gate | Static model | Needed (participant family) |
| `0x6003` keepalive | Base allowlist | 4B.4.2 corpus: 2 s periodic | Needed |
| `0x6101` status / minidata | Hall gate | 4B.4.6 / 4B.6.3 | Needed. Minidata 0x00–0x70 (equipment) and 0x71–0x78 (persistent save ID) are copied **verbatim** |
| `0x6402` type 10 (movement) / type 14 | Hall gate | 4B.6.4B (synthetic movement worked) | Needed for movement |
| `0x6404` type 15 | Hall gate | 4B.6.3 | Needed (state reply) |
| `0x6205` departure | Base allowlist | 4B.6.x | Needed. The game sends its own |
| Guild card (`0x6402`/`0x6404` types 2/3/16), unknown keys, the 206/810-byte pre-join PSP broadcasts | **Rejected** | Layouts differ (4B.4.8) / uncaptured | Dropped whole and counted. Guild cards won't work |
| Gameplay (port 20001) | — | Not established | Consumed and dropped; quests stay unavailable |

**Synthetic results don't establish compatibility.** The 4B results used a synthetic MHNet hunter built from captured PSP templates. Real native traffic is still unverified: the actual native datagram layout (BE32 prefix plus records with peer16 destinations is INFERRED from the static model; 4C.1C saw no lobby packets), batching, record sizes, timing, and whether iOS equipment and item IDs mean the same thing to PSP MHFU. The real save ID and hunter name of the iPad's hunter **will be sent to the PSP peer**, which is inherent to visibility. Use a disposable hunter.

## 7. Staged implementation proposal

Each stage is separately reviewable and gated.

| Stage | Content | Network | Tests | Device check |
|---|---|---|---|---|
| **4C.3B Outbound observation (dry run)** | New `native/mhnet/lobby_channel.{hpp,cpp}` (portable): `OutboundLobbyQueue`/`InboundLobbyQueue` (bounded rings, generation tags, drop counters). Hooks: envelope validation, alias decode, copy, enqueue, return 0/1/-1. Owner: dequeue and run **codec translation only** (`translate_lobby_datagram` native→PSP against the session registry); **no socket, no send**. Logs: key, records, sizes, translation status (values only). Optional raw capture to a gitignored local file (decision D1) | **None** | Queue bounds and concurrency (TSan); hook ABI against the fixture class (envelope, `NSString` alias, return codes, payload copy outlives the caller); codec on the 4B native/PSP corpora; pass-through unchanged | One hall session with PPSSPP present: does the game send, with which keys and sizes, and does the codec accept real native records? |
| **4C.3C Owner data plane, receive-only** | Owner creates `PdpSocketIo` + `ControlSocket::create(..., data_io)`, opens `PdpBridge` after joined, pumps each step, closes before DISCONNECT, blocks on an uncertain UDP close. Inbound: `receive_lobby` → `InboundLobbyQueue` → `h_receiveUDP` (exact ABI in §2). Outbound stays dry-run | UDP bind `lan.local:10000/20001`, **receive only** | `pdp_bridge` scripted syscalls + loopback fixtures reused; owner tests for open/close/uncertain/generation; host test of `receiveUDP` bytes, sender, port, truncation and empty queue; ASan/UBSan/TSan | Does the PSP hunter appear on the iPad? (PSP → native only) |
| **4C.3D Outbound transmission** | Owner `submit_lobby` from the outbound queue; send outcomes counted | UDP send to admitted peers | Fan-out, backpressure, failure accounting, stale generation | Mutual visibility and movement both ways; departure removes the hunter on both sides |
| **4C.3E Lifecycle and negative cases** | Background/foreground, cancel in each phase, reconnect, peer leave/rejoin, server loss, malformed and foreign datagrams | — | Fault injection | The open acceptance ledger |

**Proposed physical acceptance (4C.3D):**
1. PSP hunter visible in the native hall, and the native hunter visible in PPSSPP.
2. Movement visible both ways.
3. Departure removes the hunter on both sides.
4. No crash or hang, and no GameKit call.
5. Bounded drop counters, with no codec rejections of core families (`0x6201`/`02`/`03`/`6101`/`6402`/`6404`/`6205`).
6. Sockets closed (local) after leaving.

## 8. Risks and decisions

**Decisions:**
- **D1 Raw capture.** Raw native payloads contain the hunter's name and save ID. Capture them to the gitignored `multiplayer/local/` for offline corpus work, as in 4B, or log metadata only?
- **D2 Enable mechanism.** A marker file (no schema change) or a schema 2 field for lobby UDP and `experimental_hall`?
- **D3 Pre-UDP lifecycle runs.** Run the open 4C.2 lifecycle and reconnect cases first? (Recommended.)
- **D4 Receive-only first.** Is 4C.3C, receive-only, acceptable as the first live UDP step? (Recommended: it sends nothing from the iPad.)

**Risks:**
- the native datagram format is INFERRED, so 4C.3B may find codec gaps;
- equipment and item ID semantics across platforms are unverified;
- guild cards are unsupported;
- the iPad's save identity is exposed to LAN peers;
- an iOS background suspension mid-session can leave UDP sockets until resume;
- the `_handleUDP` toggle semantics are mirrored by refcount (INFERRED);
- inbound truncation is silent, by design, matching the original.

## 9. Approved decisions and resolved semantics (4C.3A approval)

### 9.1 Decisions

- **D1 Raw capture: approved, opt-in.** Disabled by default. Bounded in file size, number of files and logging overhead. Local only and excluded from Git (device: app `Documents/MHNetCapture/`; retrieved copies go only to `multiplayer/local/`). Payloads are treated as containing hunter names, persistent save IDs and character data. Disposable hunters only.
  **Retention and permissions (4C.3B.1 L3):** the eight-file bound is a **refusal limit, not automatic rotation** — existing captures are never deleted or rewritten, and an existing capture directory's permissions are never changed (creation is `mkdir` only). Newly created capture directories use mode `0700` and capture files mode `0600` (exclusive create). On a capture **write failure** the writer attempts to truncate the file back to the last complete record before disabling capture for the launch; if that truncation also fails the failure is logged and the file may end with an **incomplete final record**, which readers must tolerate (stop at the first record whose declared size exceeds the remaining bytes).
- **D2 Enable mechanism: an optional configuration field, not a marker.** Two optional keys in the schema-1 `mhnet.json`:
  - `"lobby_udp"`: `"disabled"`, `"dry_run"`, `"receive_only"` or `"bidirectional"`;
  - `"lobby_capture"`: `true` or `false`.

  An absent field preserves 4C.2 behaviour exactly. An invalid value (unknown string, wrong type, duplicate key) refuses the whole configuration, so MHNet stays in pass-through and no network path is enabled. A *valid* mode that the running build does not implement runs as `disabled`: a 4C.3B build implements only `dry_run`, so `receive_only` and `bidirectional` are logged (`lobby_udp requested=2|3 effective=0`) and never open anything.
- **D3 Lifecycle.** Offline 4C.3B may proceed. A mandatory acceptance gate precedes any live UDP (§9.7); no outstanding case is silently waived.
- **D4 Receive-only** is a separate, later stage (4C.3C). Its mandatory criterion is correct PSP→native reception and delivery, not visible hunters (§9.8).
- **`lnprobe` stays disabled** (the duplicate-address hypothesis is unproven).

### 9.2 Native send: exact return semantics (`sendUDP:playerID:`, `sendUDPALL:`)

The values mirror the originals (`0x1004558DC` / `0x100455994`: -1 not matching, 0 success, 1 error); the game facade maps any nonzero result to -1.

| Situation | Result | Notes |
|---|---|---|
| Pass-through (no MHNet) | original | Unchanged |
| MHNet, lobby UDP effective `disabled` (field absent, `disabled`, or an unimplemented mode) | 0 | 4C.2 behaviour: dropped and counted (`udp.dropped`) |
| `dry_run`, not matched (`matchingFlg` false, including after shutdown) | -1 | Like the original's "not matching" |
| `dry_run`, data not `NSData`, length < 4, envelope only (no payload) | 1 | `malformed` |
| `dry_run`, envelope type ≠ 0 | 1 | `unsupported_type` |
| `dry_run`, envelope port ≠ 10000 (gameplay 20001 included) | 1 | `unsupported_port` |
| `dry_run`, payload > 8,192 bytes | 1 | `too_large` |
| `dry_run`, `sendUDP` destination nil, not an `NSString`, not exactly 12 UTF-8 bytes, not a valid alias, the twelve-`X` sentinel, the local alias, or not an admitted remote of the current matched session | 1 | `bad_destination` |
| `dry_run`, outbound queue full | 1 | `full`; no eviction, so already accepted datagrams keep their order |
| `dry_run`, queue closed (shutdown) | 1 | `closed` |
| `dry_run`, accepted | 0 | Payload (envelope stripped) **copied** into the queue before return |
| Failure after acceptance (codec rejection, peer departed, generation ended) | — | Already returned 0; counted on the owner thread only, like `GKMatch` unreliable mode |

The broadcast sentinel is only meaningful to `sendUDPALL:` (the wrapper routes it there); `sendUDP:` treats it as an invalid destination.

**Confidence note (4C.3B.1 L4):** the `-1`/`0`/`1` values themselves are CONFIRMED from the original implementations; which of the original's error paths an **invalid destination** actually takes is **INFERRED** (the original validates the destination on its GameKit path, which MHNet mode never executes; no additional binary analysis was done for this low-severity item). The dry-run hook's `1` (`bad_destination`) mirrors the original's generic error value.

### 9.3 Inbound queue overflow policy (for 4C.3C; implemented and tested offline)

Plain drop-oldest could discard an announcement or departure. The approved policy:
- capacity 64 entries (the original GameKit queue size), preallocated;
- each entry carries a `critical` flag, set by the producer when the datagram contains a participant-family or departure record (`0x6201`, `0x6202`, `0x6005`, `0x6205`);
- when full, the **oldest non-critical** entry is evicted, preserving the order of the rest;
- if every queued entry is critical, the **incoming** datagram is dropped (counted as `dropped_critical`), so a queued announcement or departure is never displaced;
- evictions and drops are counted separately.

Residual risk, documented rather than hidden: a burst of more than 64 critical datagrams before the game polls would lose the newest ones. The game polls every frame, so this is not expected.

### 9.4 Queue entry lifetime and validation

- Every entry carries a `PeerTicket {generation, incarnation, MAC, broadcast}` taken from the Adapter at enqueue time.
- The Adapter assigns a new **incarnation** each time a MAC enters the backend roster (it keeps it while the MAC stays), so a departed and re-admitted peer never receives, or is credited with, a datagram queued for its previous incarnation.
- Consumers revalidate: the owner drops outbound entries whose generation is not the active session (`lobby_stale_generation`) or whose ticket the Adapter no longer accepts (`lobby_stale_peer`). The receive path discards stale inbound entries before delivering (`stale`).
- Both queues are **flushed** whenever there is no joined dry-run session (generation end, failure, cancel) and on owner shutdown; `mhnet_native_shutdown` **closes** the outbound queue permanently. **The close runs inside the lifecycle critical section, immediately after the backend is disabled** (4C.3B.1 L1): no datagram can be accepted after permanent shutdown, and entries already accepted at that moment are accounted — entries already dequeued by the owner complete on the owner thread (translated or rejected, still counted), while entries still queued are discarded by the close and counted as flushed. Lock order: lifecycle → Adapter state lock (released) → queue leaf lock; the queue lock is never held across another lock, so this cannot invert.
- Today a MAC re-advertised by the PRO server within one generation ends the session fail-closed (`retiring_identity`, 4C.2 behaviour, now covered by an owner test), so in-generation re-admission is reachable only at the Adapter level; the incarnation check is the defence if that rule is ever relaxed.

### 9.5 UDP shutdown ordering vs PRO departure (binding for 4C.3C/D)

1. Graceful leave: keep the data plane open through the existing 500 ms departure grace so the game's own `0x6205` is still flushed; stop accepting new outbound entries for that generation; drain or flush the outbound queue; close the UDP sockets (`PdpBridge::close`); **then** send PRO DISCONNECT and close the control socket.
2. Forced close (failure, deadline, shutdown, server loss): close UDP immediately, no grace, then the control socket.
3. An uncertain UDP close blocks the owner exactly like an uncertain control close (no new session until resolved).
4. Inbound entries are flushed when the data plane closes.

4C.3B opens no data plane, so only the flushing part applies today.

### 9.6 Native receive ABI and buffer validation (`receiveUDP:maxLength:sender:recvPort:`)

Implemented as `deliver_native_receive` (`mhnet/include/mhnet/native_lobby.hpp`), tested offline; **not wired** in 4C.3B (the hook still returns 0, writing nothing):
- empty queue: returns 0 (WOULD_BLOCK), nothing written;
- otherwise `n = min(size, maxLength)` bytes are copied and the excess silently dropped (truncation counted), as the original does;
- `sender` receives exactly 16 bytes: the source alias, 12 lowercase hex digits + 4 NUL, equivalent to the original's zero-16-then-`strncpy`. Bytes after the 16th are not touched;
- `*port` receives the logical source port (10000 for lobby traffic); no envelope is ever written into the buffer;
- returns `n`;
- **defensive deviation:** a null buffer, sender or port, or `maxLength ≤ 0`, returns 0 **without consuming** the entry (the original would write through the pointers);
- an empty payload is never queued by the producer. If one were, it would be consumed and return 0, matching the original's "record shorter than 4 bytes" case.

Delivery while the game's `UdpOpen` refcount is 0 is not implemented yet: 4C.3C must discard inbound entries in that state, mirroring `_handleUDP`.

### 9.7 Mandatory acceptance gate before any live UDP (4C.3C)

**Safety-critical prerequisites.** All must pass on the device, with the control plane only, before the first UDP socket is enabled:
1. The 4C.3B physical dry run (§10.6) passed. **M1 (shared route validation, §10.7) must be resolved before that validation runs.**
2. Backgrounding during a joined session: the attempt is cancelled through the game's wrapper, local sockets close, the owner survives, and the next hall entry works.
3. Termination during a session: `mhnet_native_shutdown` completes within its bound, with no hang.
4. Cancel in every phase (connecting, logging in, joining, joined, leaving).
5. Immediate re-entry after leaving (new generation, same MAC), and the PSP side leaving and rejoining while the iPad stays (expected: fail-closed session end per §9.4, no crash or hang).
6. Uncertain close: cannot be forced on a device; it remains covered by host tests only. That is recorded here, not waived.
7. **Offline analysis of actual native packet captures (4C.3B.1 amendment):** before 4C.3C is implemented, the captures from the §10.6 dry run (if capture was enabled) must be analysed offline — record layout, sizes, keys and translation status against the codec — so that 4C.3C's receive path is built against measured native traffic, not the INFERRED static model. If capture was not enabled, the dry-run log's `lobby.out` metadata is the minimum substitute.
8. **No waiver:** every pre-existing item above (1–6) remains mandatory for any live-UDP stage; the stabilization list below stays tracked and is not a substitute for items 1–6.

**Stabilization, not blocking live UDP.** Each stays open in the ledger and is tracked:
- remote-side cleanup timing in PPSSPP after a native leave;
- the reason of a started-session failure (the 4C.2.4D §3 diagnostics gap);
- the duplicate-address hypothesis (§4 of 4C.2.4D) and the deferred UUID experiment;
- server-loss behaviour as seen by the player.

### 9.8 Receive-only stage (4C.3C) criteria and handshake caveat

- **Mandatory:** PSP datagrams received on `lan.local:10000` from an admitted peer are translated and delivered through `receiveUDP` with correct bytes, length, sender alias and port; counters account for every datagram (delivered, truncated, evicted, dropped, stale, rejected).
- **Not required:** visible hunters. PSP `0x6201` announcements expect a native `0x6202` response, which in receive-only mode the iPad does not transmit (the native game's outbound traffic continues through the dry-run path: translated and counted, never sent). The PSP side may therefore never register the iPad hunter, and the native game may or may not display the PSP hunter without a completed exchange. The dry-run counters show whether the native game *attempts* the response, which is evidence for 4C.3D.

## 10. Stage 4C.3B implementation (offline dry run)

### 10.1 What was built

| Area | Change |
|---|---|
| Configuration | `native_config.{hpp,cpp}`: `LobbyUdpMode` (`disabled`, `dry_run`, `receive_only`, `bidirectional`), `lobby_udp` and `lobby_capture` fields, `ConfigStatus::invalid_lobby_udp` |
| Queues and receive | New `mhnet/include/mhnet/native_lobby.hpp`, `src/native_lobby.cpp` (portable core): `OutboundLobbyQueue` (32 × 8,192 B, no eviction, copy on push), `InboundLobbyQueue` (64 × 8,192 B, §9.3 policy), `deliver_native_receive` (§9.6), leaf mutexes, no allocation after construction. Kept in the core library, not the planned `native/mhnet/lobby_channel`, so the portable tests and sanitizer builds cover it |
| Peer validation | `native_adapter.{hpp,cpp}`: `PeerTicket`, per-MAC incarnations, `resolve_peer`, `broadcast_ticket`, `ticket_valid` (matched session, same generation, same incarnation) |
| Translation | `Session::translate_outbound_lobby` (active-peer check + `translate_lobby_datagram` native→PSP with the session registry; no transport), forwarded by `ControlSocket`. `ControlSocket::has_data_plane()` reports whether a PDP data io exists |
| Owner | `native_owner.{hpp,cpp}`: optional queues and a `LobbyTap` in `OwnerEnvironment`; `experimental_hall` set only for `dry_run` with a queue; `process_lobby` (up to `lobby_per_step`, default 16, per step) translates with stale-generation/peer checks; `flush_lobby` when no joined dry-run session and at shutdown; counters `lobby_dequeued/translated/rejected/stale_generation/stale_peer/flushed`; view `lobby_dry_run`, `udp_data_plane` |
| Native hooks | `mhnet_native.mm` (`kVersion` `4C.3B-1`): effective mode decided once at configuration acceptance; in `dry_run` the queues are created once (≈768 KiB preallocated) and `sendUDP`/`sendUDPALL` follow §9.2. `receiveUDP` is unchanged (0, nothing written). Shutdown closes the outbound queue |
| Diagnostics | Values only: `lobby_udp requested= effective= capture=`; `lobby.send` (hook result counters); `lobby.owner` (owner counters, queue flushes and high-water, `data_plane`); per-datagram `lobby.out gen seq key records in out status bcast` on the rate-limited send channel. No alias, address, name or payload is ever logged |
| Raw capture | Opt-in (`lobby_capture: true` **and** effective `dry_run`). Written on the owner thread to `Documents/MHNetCapture/mhnet-lobby-<UTC stamp>-<pid>.cap`: directory 0700, file 0600, `O_EXCL`. Header `MHNLCAP1`; each record holds sizes, time, generation, sequence, key, status, then the native and translated PSP bytes. At most 4 MiB per launch (later records are dropped and counted, one log line); the eight-file bound is a refusal limit, not rotation — existing captures are never deleted and existing directory permissions are never changed. On a write failure the file is truncated back to the last complete record (a failed truncation is logged; readers must then tolerate an incomplete final record). Any I/O failure disables capture for the launch, never the session |

### 10.2 What dry run does not do

- No `PdpSocketIo`, no UDP socket, bind or send: the owner never passes a data io (`udp_data_plane` is false and logged as `data_plane=0`), and `pdp_socket.cpp` is not linked into the dylib.
- No inbound delivery: nothing is pushed to the inbound queue and `receiveUDP` returns 0.
- No change to the PRO control plane, pass-through, or the 4C.2 behaviour when the field is absent.

### 10.3 Tests

| Suite | Checks | Covers |
|---|---|---|
| `native_lobby` (new) | 134 | Outbound FIFO, capacity, overflow, size limits, copy ownership, flush, close, stats; inbound §9.3 eviction incl. wrap-around and all-critical drop; tickets and incarnations (growth, departure, re-admission, forged, generation end, matched-only); `deliver_native_receive` (empty, invalid arguments without consumption, exact bytes/sender/port, truncation, stale discard); concurrent producers/consumer/close and producer/receive (TSan) |
| `native_config` | 214 | Field absent → disabled; all four modes; invalid strings, wrong types, duplicates refused; capture flag |
| `native_owner` | 941 | Dry-run translation of unicast and broadcast (PSP layout and destination verified), unsupported family, malformed, unknown record destination; routing preflight (M1: valid unicast/broadcast still translate; outer/record mismatch, conflicting unicast, mixed broadcast/unicast rejected with `invalid_endpoint` and never counted as translated); no PRO side effects; stale peer; flush on leave with exact accounting (L5); same-MAC fail-closed with exact entry disposition; stale generation; shutdown flush; disabled/receive_only/bidirectional and missing queue → no dry run, 4C.2 join unchanged; `lobby_per_step` bound and validation |
| `session` | 2,978 | Existing session contract plus `outbound_lobby_route_preflight` (4C.3B.1 M1): all six routing-preflight cases against `Session::translate_outbound_lobby` directly — valid unicast, valid broadcast, outer/record mismatch, conflicting unicast, mixed records, invalid destination alias (`invalid_mac`) |
| `native_host_test` (host, real hooks) | 1,012 | Absent field, `disabled`, `receive_only`, `bidirectional`, capture-without-mode → 4C.2 results; invalid modes → pass-through; every §9.2 row through the real hooks; overflow at exactly 32 while the owner is held; caller buffers mutated and released right after send, translations intact; capture off by default; capture bounded, the actual default 4 MiB limit (348 of 360 large records captured, 12 dropped) and the file-count limit; injected capture storage failures (partial write → truncate to the last complete record; first-record failure → header only; failed truncation → incomplete final record kept, capture disabled); cancel → -1 and flush; shutdown → closed; concurrent senders vs cancel, re-entry and shutdown with full accounting; concurrent senders across permanent shutdown: no new entry accepted after shutdown (raw push refused, hook answers -1), every accepted entry accounted (L1); log contains no alias or address |

### 10.4 Runs (after the 4C.3B.1 corrections)

- Normal ctest: 25/25 passed (`pdp_bridge_loopback` skipped, as before).
- ASan + UBSan ctest: 25/25 passed.
- TSan (core): `native_lobby`, `native_owner`, `native_adapter`, `session`: passed, no reports.
- Host tests: ASan+UBSan and TSan: 1,012 checks passed, no reports (plus the local-network probe host suite).
- Python suite (`.venv`): not affected by 4C.3B.1 (no patcher change); the 4C.3B run stands at 220 tests OK (42 skipped).
- iOS arm64 dylib compile check (no IPA, not signed, not installed): `-Werror` clean. Undefined socket imports are identical to the 4C.2.3 and 4C.2.4B dylibs (`socket`, `connect`, `bind`, `send`, `recv`, `setsockopt`: TCP control plane and the disabled `lnprobe`), with **no** `sendto`, `recvfrom`, `sendmsg` or `recvmsg`, and no `PdpSocketIo`/`PdpBridge` symbols.

### 10.5 Risks

- The real native datagram layout is still INFERRED. The dry run exists to measure it. Rejections of core families would be codec gaps for 4C.3D, not dry-run failures.
- `receive_only` and `bidirectional` are accepted values that do nothing in this build. An operator could believe UDP is active; the log line `effective=0` is the guard.
- Capture files hold the hunter's name, save ID and character data on the device until deleted.
- About 768 KiB is preallocated in dry run (the inbound queue is allocated but unused until 4C.3C).
- The owner translates on its own thread, allocating the translated PSP vector there (never on a game thread).
- Capture writes are synchronous on the owner thread (small records, at most 4 MiB per launch). Slow storage would delay owner steps, though not past the 2 s heartbeat in any realistic case. Capture stays opt-in.
- The PRO re-advertisement rule (§9.4) means a PSP player leaving and rejoining ends the iPad's session. That is pre-existing behaviour, now explicitly tested.

### 10.6 Proposed physical dry-run acceptance criteria (for approval; not run)

Preconditions: disposable hunter on both sides; the 4C.2.4E setup (PPSSPP in `MHP2Q000` from its LAN address); `lnprobe` marker absent; `"lobby_udp": "dry_run"`; `"lobby_capture"` set explicitly (true only if a corpus is wanted); a new experimental IPA built only after approval; **the M1 shared route validation resolved (§10.7) before this validation runs**.

1. The log shows `lobby_udp requested=1 effective=1` and `lobby.owner … data_plane=0` throughout.
2. The control plane behaves as in 4C.2.4E: matchmaking success, roster 2, graceful leave, no `owner.start_failure`.
3. The native game sends lobby traffic while matched: `lobby.send accepted>0`. Every rejection reason is counted, and `full` stays 0 or bounded.
4. `lobby.out` records the real keys, record counts and sizes, and translated vs rejected per key. Translation success is an **observation, not a pass criterion**, and **does not guarantee successful physical transmission**: it means only that the shared routing preflight and the codec accepted the datagram.
5. Accounting is consistent at the end: `dequeued = translated + rejected + stale_gen + stale_peer`, and the queue is empty after leaving.
6. **Absence of UDP transport is established by build-level evidence and `data_plane=0`**: this build links no `PdpSocketIo`/`PdpBridge` and imports no datagram syscalls (§10.4), and the owner never creates a data io — that, with `data_plane=0` throughout the log, is the primary evidence that nothing is transmitted or delivered. **Passive network capture (for example on the PPSSPP host) remains optional and requires separate authorization**; a capture may corroborate, but is not required to establish, absence.
7. No crash, hang or GameKit call. Background and termination during the session behave as in 4C.2.
8. If capture is enabled: one file ≤ 4 MiB in `Documents/MHNetCapture`, retrieved only to `multiplayer/local/`, never committed. It feeds the offline codec corpus required by §9.7 item 7 before 4C.3C.

### 10.7 Review corrections (4C.3B.1)

The self-review verdict was **APPROVE WITH CONDITIONS**; corrections M1 and L1–L5 are resolved here as part of the 4C.3B implementation. Documentation and tests only except where noted; no IPA, device or network work.

| Finding | Resolution |
|---|---|
| **M1** Shared route validation | `lobby_codec.hpp/cpp` gains `preflight_outbound_lobby_route`, the exact routing checks `PdpBridge::submit_lobby` applies (codec route inspection, conflicting or mixed broadcast/unicast rejection, outer-vs-record destination match, unicast-alias validity). `submit_lobby` now calls it (behaviour unchanged; `pdp_bridge` suite passes), and `Session::translate_outbound_lobby` applies it before the active-peer check and translation, so a datagram the bridge would refuse is rejected here too. Dry-run `lobby_translated` counters therefore cannot include preflight-rejected datagrams. Tests: session suite (all six cases, incl. the hook-unreachable invalid-alias branch) and owner suite (mismatch, conflicting, mixed rejected with `invalid_endpoint`; valid unicast/broadcast still translate) |
| **L1** Shutdown race | `mhnet_native_shutdown` closes the outbound lobby queue **inside the lifecycle critical section, immediately after `disable_backend`** (lock order verified: lifecycle → Adapter state lock → queue leaf lock; the queue lock is never held across another lock). No new entry is accepted after permanent shutdown (the hook answers -1; raw pushes see `closed`). Entries already dequeued by the owner complete on the owner thread and stay counted; entries still queued are discarded and counted as flushed. Regression: `test_lobby_shutdown_race` (four concurrent senders across shutdown; full accounting asserted). The test seam `stop_runtime` matches production |
| **L2** Partial capture writes | On a capture write failure the writer truncates the file back to the last complete record (`written` advances only on complete records); a failed truncation is logged explicitly and the file may end with an **incomplete final record**, which readers must tolerate (documented in §9.1 and the record-format comment). Header-write failure truncates to zero. Tests: injected partial-write (file cut back to 114 bytes), write-failure (header only) and truncation-failure (155-byte file with a 41-byte incomplete tail; record 1 still readable) via the new `mhnet_native_test_inject_capture_write/truncate` seams |
| **L3** Capture retention and permissions | Documented (§9.1, §10.1): the eight-file bound is a refusal limit, not rotation; existing captures are never deleted; existing directory permissions are never changed; new directories 0700, new files 0600 |
| **L4** Native return semantics | The §9.2 invalid-destination row is now marked **INFERRED** (which original error path an invalid destination takes is unobserved; no new binary analysis for this low-severity item) |
| **L5** Test improvements | The default 4 MiB capture limit is exercised for real (348 of 360 large multi-record datagrams captured, 12 dropped, exact file size and 0600 mode); injected storage-failure coverage added (L2); the two non-exact owner assertions replaced with exact deterministic assertions (the popped-during-grace entry becomes `stale_peer`, never translated; the re-advertisement window pops both entries with the broadcast entry rejected and the re-admitted peer's ticket stale); routing-preflight regression tests added (M1) |

### 10.8 Final review disposition (4C.3B)

The final self-review found **no Critical, High or Medium issue**. Accepted decisions and residual limitations:

- **L1 accepted, as a limitation:** a failed capture **header** write may leave an empty `mhnet-lobby-*.cap` file that still consumes one of the eight retention slots. The refusal limit is not rotation, so recovering that slot requires the operator to delete the stale file manually. Records after the header are always cut back to the last complete record (§10.1).
- **L2 accepted for this experimental stage:** capture directory ownership and symlink safety rely on the **application sandbox** (`Documents/MHNetCapture` inside the app container, reachable only through Finder file sharing). No permission hardening beyond creation modes 0700/0600 is attempted.
- **L3:** no changes required (§9.1 documents the retention and permission rules).
- **L4:** the invalid-destination return semantics remain **INFERRED** (§9.2).

All pre-live-UDP lifecycle prerequisites (§9.7 items 1–6) remain open and mandatory; nothing is waived by this stage.
