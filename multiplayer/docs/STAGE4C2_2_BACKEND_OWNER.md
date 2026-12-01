# Stage 4C.2.2: Real PRO Backend Owner

**Status:** implemented, independently re-reviewed (findings A–E accepted) and committed on `experimental/ppsspp-multiplayer` after `ac22b0a`. Not pushed. Not verified on a physical network.

**Scope.** This stage connects the [4C.2.1 native adapter](STAGE4C2_1_NATIVE_ADAPTER.md) to the existing `ControlSocket`, `Session`, `ProControl` and `PeerRegistry` in [4C.2.0 LAN mode](STAGE4C2_0_LAN_TRANSPORT.md). It adds no new networking, registry or protocol code.

Not in this stage:
- physical LAN experiment, external PRO connection or PPSSPP launch;
- native hook activation, UDP/`PdpBridge` or gameplay transport;
- IPA generation or save changes.

The production patch profile and the diagnostic probe IPA are unchanged.

## 1. Components

| File | Content |
|---|---|
| `mhnet/include/mhnet/native_owner.hpp`, `src/native_owner.cpp` | `BackendOwner` (single-threaded core) and `OwnerThread` (one worker thread). Built as `mhnet_native_owner` (POSIX only, links `mhnet_control_socket` and Threads) |
| `native_adapter.hpp/.cpp` | Two additions: `bool join_wanted(gen)`, the revalidation query (section 5), and `attach_backend`/`detach_backend`/`backend_attached`, the one-owner-per-adapter lifecycle (section 6) |
| `tests/native_owner_tests.cpp` | 727 checks: a scripted PRO server behind `ControlSocketSyscalls`, an injected interface list (with a hook inside each listing) and an injected clock |
| `tests/native_adapter_tests.cpp` | +29 checks for `join_wanted` and attachment (1,609 total) |

## 2. Ownership model

- **One owner, one thread.** Only the owner thread calls `BackendOwner::step()`/`shutdown()`. It exclusively owns the `ControlSocket` and with it the `Session`, `ProControl` and `PeerRegistry`.
- **Short adapter calls.** It calls the adapter only through `take_command`, `deliver`, `join_wanted` and `config`. Each takes the adapter's own lock briefly. No adapter lock is held across a socket call: a test re-enters the adapter from inside every simulated syscall.
- **At most one resource-owning PRO session.** The owner creates a fresh `ControlSocket` for each started generation. It destroys that socket only after the descriptor is confirmed closed. A fresh socket per generation isolates generations: no event, token or registry state of generation A can reach generation B.
- **Every taken join is tracked** in exactly one place until its single terminal result:
  - `pending`: extracted, not started (at most one);
  - `active`: holds the socket;
  - `uncertain`: closure unconfirmed, sticky.

| Owner phase | Meaning |
|---|---|
| `idle` | No resources; a pending join may be waiting |
| `connecting` / `logging_in` / `joining` | `ControlSocket` connect and verification, LOGIN, then CONNECT awaiting the BSSID |
| `joined` | Backend joined; membership is forwarded |
| `leaving` | Leave requested: departure grace, DISCONNECT, or a forced close |
| `blocked` | A close was uncertain. No new connection for the process lifetime |
| `shut_down` | `shutdown()` done; `step()` does nothing |

**Session config, built from the adapter's `config()`:**
- local `PeerConfig{mac, lan.local, nickname}`;
- `server = lan.server`, `room = hall.room` (24000 → `MHP2Q000`), `lan = policy`;
- `ControlSocketOptions::source = {lan.local, 0}`.

The 4C.2.0 policy therefore applies unchanged: exact server, explicit bind, an active-interface check at creation and at each start, and the peer allowlist.

## 3. Commands

Each `step()` runs three things in order:
1. take up to 8 adapter commands (owed leaves come before joins, and the adapter's deadline is applied first);
2. drive the active session;
3. start a pending join once nothing holds resources.

| Command | Owner state | Action |
|---|---|---|
| `join{g}` | blocked | `failed{g}` immediately (nothing acquired) |
| `join{g}` | otherwise | becomes `pending` (a second pending join is unreachable with the adapter's ordering; it is handled boundedly, never dropped) |
| `leave{g}` | `g` pending | drop it; `closed{g}` (never started, nothing held) |
| `leave{g}` | `g` active | request leave (section 4) |
| `leave{g}` | `g` uncertain | no action; never `closed` |
| `leave{g}` | any other `g` | **fail closed**: no terminal result, the ledger slot stays owed, `leaves_unknown` and `unknown_generation` record it, and the owner becomes `blocked`. Absence from this owner's records does not prove retirement (another consumer may hold `g`) |

## 4. Session drive and result translation

**Sequence:** `start` (connect, `SO_ERROR`, peer and local verification) → LOGIN → wait for the login result → CONNECT → BSSID.

| Session observation | Result to the adapter |
|---|---|
| `SessionControlResult` join ok with `joined_roster` | `joined{g, remotes}` (suppressed if a leave was already requested: late success after cancel) |
| `SessionMembershipChange` for the current membership generation while joined | `roster{g, remotes}` |
| Confirmed close, never joined and no leave requested (connect refused or timed out, login/join failure, PRO timeout, EOF) | `failed{g}` |
| Confirmed close after joined, or after a leave request | `closed{g}` (the adapter applies -10000 if `g` was the matched current session). See *What `closed` confirms* below |
| `closure_uncertain` (at start, failure or leave) | `lost{g}`; the owner becomes `blocked` |

**Roster translation:**
- `remotes` are the registry's `active`, non-local entries, in registry (join) order. Removal keeps the relative order.
- The adapter enforces the actual-remote-peer rule (success only with ≥ 1 remote), the session-scoped alias and duplicate/local rejection.
- More than three remotes would be a protocol error (forced close). The registry cannot produce that.

**Rules preserved from the Session:**
- Unlisted LAN peers are refused nonfatally (`rejected_peers`; never in the roster).
- A known MAC re-advertised elsewhere is a terminal `identity_conflict`: the Session blocks control, `ControlSocket` closes, and the owner reports `closed` with -10000.
- `last_failure` is diagnostic only. An unknown disconnect leaves the session joined (tested).

**Leave:**
- **Joined session:** a 500 ms departure grace (the [§7 contract](STAGE4C2_1_NATIVE_ADAPTER.md#7-owner-contract-for-4c22-and-concurrency); control, time and membership keep running and nothing is published). Then `ControlSocket::leave` sends DISCONNECT and closes once it is written. A pending heartbeat receipt is settled first: `would_block` is retried. If the socket is still open 500 ms + 2000 ms after the request, the owner forces a close.
- **Session not joined:** an immediate forced close (`ControlSocket::shutdown`), since there is no PRO membership to announce.
- **Bounds:** connect, login and join progress is bounded by the `ControlSocket` connect deadline (5 s) and the PRO login/join/write timeouts (5 s), plus the adapter's 15 s matchmaking deadline, which arrives as a `leave`.

**What `closed` confirms (audit E).** `closed{g}` means the **local** resources are confirmed released: the descriptor had exactly one successful `close()`, and for a joined session the DISCONNECT record was written first. It does **not** mean the PRO server (or a PPSSPP peer) has removed the membership. PRO sends no DISCONNECT acknowledgment, and nothing on the wire confirms removal. The owner does not invent an acknowledgment and adds no reconnect delay. The next attempt may present the same virtual MAC immediately after a confirmed local close. Two cases are therefore **mandatory physical-network acceptance cases** for the first LAN check (4C.2.3 or later):
1. **Immediate same-MAC reconnect:** leave, then re-enter at once. Verify the server accepts the new connection with the same MAC and nickname and that the roster contains no stale duplicate.
2. **Delayed remote cleanup:** verify, from the server log and the PPSSPP peer list, how long the old membership persists after DISCONNECT or a TCP close, including a close without DISCONNECT (forced close or session loss).

If either case fails, a correction must be justified by that evidence: for example, waiting for an observable roster removal.

## 5. Single real backend rules (4C.2.1 §7), as implemented

1. **One resource-owning session:** `active` is exclusive, and a `ControlSocket` exists only for it (or retained for an uncertain close).
2. **No new connection before confirmed retirement:** a pending join is started only when `active` is empty, which happens only after `ControlSocket` reports `closed` (one confirmed `close()`).
3. **No reuse while closure is uncertain:**
   - `closure_uncertain` is never reset and never cleared.
   - The socket object is retained without a retry close, so a reused descriptor number is never closed.
   - Every later join gets `failed` without a socket. The virtual MAC is never presented to PRO again in this process.
   - The adapter slot stays owed (`outstanding() == 1`), which is visible.
4. **Revalidation and the final authorization boundary (audit A):** `start_pending` calls `Adapter::join_wanted(g)` twice.
   - An early check skips preparation for a join that is already dead.
   - The **final authorization** runs after the configuration copy and after `ControlSocket::create` (including its LAN interface check). It immediately precedes `ControlSocket::start(now())`, which is the first call that can acquire a resource, and which uses a fresh monotonic time for its connect deadline.
   - `join_wanted` returns true only while `g` is the current pending attempt, taken and unexpired. The deadline is applied first, and the clock is read outside the lock. A false answer gives `failed{g}`; no descriptor exists at that point.
   - **The query and `start()` are separate calls, not an atomic operation.** A cancel or expiry applied by the adapter before `join_wanted` returns prevents the start. One applied after it is an ordinary cancel of a started join: its `leave{g}` arrives on the next step and gets the guaranteed cleanup.
   - **Tests:** expiry and cancel while the previous close completes; cancel and expiry during the interface check inside `create` (no socket opened); cancel during the interface check inside `start` (one socket, one close, one result); and the connect deadline measured from the fresh start time.
5. **No fabricated terminal results:**
   - `closed`/`failed` follow only a confirmed close, or a join that never acquired anything.
   - An uncertain close gives `lost` and never `closed`.
   - Unaccounted obligations (a leave for an unknown generation, or slots already handed out when the owner attached) are never answered. The owner blocks instead (section 3).
   - Exactly-once delivery is checked in every scenario: accepted terminal results equal taken joins minus uncertain ones, and `outstanding()` returns to 0 (or to 1 with an uncertain close).

## 6. Thread lifecycle and shutdown contract

**`OwnerThread` lifecycle:**
- `OwnerThread::create` builds the `BackendOwner`; no thread exists yet.
- `start()` spawns exactly one worker. It returns `invalid_state` if already started or stopped, and `resource_exhausted` if no thread can be created.
- **Waits:** the worker waits on a condition variable with a bounded cadence: 10 ms while a join or session is in progress, 100 ms idle.
- **Wakeups:** `wake()` (non-blocking, coalescing) ends the wait at once. The native hook layer should call it after hall entry, cancel and end.
- **Why a cadence:** `ControlSocket` readiness is non-blocking by design (`poll` with a zero timeout), so the cadence is the readiness check. There is no busy loop and no unbounded wait.

**`stop()`:**
- Idempotent.
- It sets the stop flag, notifies, and joins the worker. The worker finishes its current step, then runs `BackendOwner::shutdown()` on its own thread, so the socket never changes threads.
- **Bound (audit D):** `std::thread::join` has no timeout. `stop()` returns after one owner iteration plus shutdown, each a bounded number of seam calls (zero-timeout `poll`, nonblocking `send`/`recv`, `close`, `getifaddrs`). The wall-clock duration is therefore short **only as long as those OS calls return promptly**. It is not an unconditional wall-clock bound.
- Concurrent `stop()` callers are serialized.
- A `stop()` from the worker itself returns `invalid_state` instead of deadlocking.
- `stop()` before `start()` shuts the owner down on the caller's thread.
- The destructor calls `stop()`. The thread is never detached, so it cannot outlive the owner, adapter, clock or seams it borrows. Those must outlive the `OwnerThread`.

**`BackendOwner::shutdown()`:**
- Bounded; no graceful DISCONNECT and no grace.
- A pending join gets `failed`.
- The active session is force-closed, then gets `closed`/`failed` on a confirmed close, or `lost` if uncertain.
- Afterwards `step()` is inert. Queued joins left in the adapter expire by its deadline (the game sees -1).

**Process-lifetime ownership (audit B).** Blocking after an uncertain close must outlive any single `BackendOwner`. The narrow anchor is the adapter, which already is the process-lifetime object (its mode is decided once per process):
- `Adapter::attach_backend` accepts **one owner per adapter, ever**. A concurrent second owner and any replacement after the first owner is destroyed are both refused (`invalid_state`), so no replacement can bypass an uncertain close or a permanent shutdown.
- The uncertain generation also stays visibly owed in the adapter's ledger.
- Slots already handed out when the owner attaches (taken by another consumer) are reported as `inherited_unretired`, and the owner starts blocked.
- No global networking state is introduced.

**Mandatory 4C.2.3 lifecycle requirements:**
1. **Process lifetime:** one `Adapter` and one `OwnerThread` for the process lifetime, created once in MHNet mode. Never a second adapter for the same process (the mode is process-lifetime anyway).
2. **Backgrounding:** app background or interruption and game cancellation do not destroy or stop the owner. Cancellation goes through the adapter (leave), and the owner keeps running.
3. **Permanent shutdown:** shutdown happens only at process termination or an explicit permanent disable. After it no backend attempt is possible: the owner is not restarted, and the adapter refuses a new one.
4. **Borrowed dependencies:** the adapter, clock, config source, syscall seam and interface source are process-lifetime (or at least outlive the `OwnerThread`).
5. **Threads:** `stop()` and the `OwnerThread` destructor never run on the worker. Hooks call only adapter methods and `wake()`.
6. **No bypass:** no replacement owner, and no direct `ControlSocket` use outside the owner, may bypass an uncertain close. This is enforced by the adapter for owners, and is a code-review rule for the dylib.

**Locks:**
- `OwnerThread::mutex_` guards only flags and published snapshots. It is never held during `step()`.
- `join_mutex_` → `mutex_` is the only nesting.
- The worker never takes `join_mutex_`.
- Native game threads never block on network work. They call the adapter (its short lock) and `wake()`.

## 7. Verification

The tests are deterministic (scripted server bytes and injected time), plus two threaded tests that use real time only for the worker cadence. Mandatory coverage:

| Requirement | Test |
|---|---|
| Success with a remote peer (exact LOGIN/CONNECT bytes, bind address, `MHP2Q000`) | `success_with_remote_peer` |
| Success without a remote peer, membership updates, ordering, departure | `success_without_remote_peer_and_membership` |
| Unauthorized rejection (nonfatal, never published) | `unauthorized_peer_rejection` |
| Terminal identity conflict | `identity_conflict_is_terminal` |
| Connection failures (refused, `SO_ERROR`, `open`, interface down, EOF before and after join) | `connection_failures` |
| Deadline expiry (adapter 15 s, PRO join 5 s, TCP connect 5 s) | `deadline_expiry` |
| Cancellation in every phase (queued, connecting, logging in, joining, joined, leaving) | `cancellation_in_every_phase`, `pending_join_revalidation` |
| Departure grace | `departure_grace` |
| Late success after cancel (buffered, and racing inside the read) | `late_success_after_cancel` |
| Slow closure delays the next connection (graceful and timeout) | `slow_closure_delays_next_connection` |
| Extracted-but-expired or cancelled joins never connect | `pending_join_revalidation` |
| Uncertain closure blocks reconnection (leave, session loss, failed start) | `uncertain_closure_blocks_reconnection` |
| Ledger saturation | `ledger_saturation` |
| Exactly-once retirement, resource accounting, repeated cycles (40), adapter re-entry from syscalls | every scenario (`exactly_once`), `repeated_cycles_and_accounting` |
| Owner shutdown in each phase | `owner_shutdown` |
| Thread start/wake/stop/self-stop | `thread_lifecycle` |
| Concurrent adapter operations plus owner shutdown | `concurrent_operations_and_shutdown` (4 game threads, 2 concurrent stops, 3 rounds) |

Audit additions: `final_authorization`, `process_lifetime_ownership`, `unaccounted_obligations`, and a revised `ledger_saturation` (sole consumer: an uncertain close holds one slot, and churn never saturates).

**Independent results, Linux GCC 14.2 Debug:**
- Pre-correction archive `d7b1c9a5…`: build succeeded without source changes; ctest 24/24 in 18.58 s; native owner 655 checks; native adapter 1,599 checks; PDP bridge loopback 47 checks on actual UDP sockets (2 opened, 2 confirmed closes).
- Final archive `a8c2221b…` (accepted): complete build without source modifications; ctest 24/24 in 19.26 s with zero reported skips; native owner 727 checks; native adapter 1,609 checks.

**Earlier independent results (pre-correction archive, for reference):** build succeeded without source changes; ctest 24/24 in 18.58 s; native owner 655 checks; native adapter 1,599 checks; `pdp_bridge_loopback` 47 checks on actual UDP sockets (2 opened, 2 confirmed closes).

**My results after the corrections (macOS, Apple clang):**
- **Normal:** ctest 24/24 (`pdp_bridge_loopback` is skipped in this sandbox, as before).
- **ASan/UBSan:** 24/24 (same skip), no runtime errors.
- **TSan:** owner suite 3× and adapter suite clean.
- **Others:** probe host tests OK; Python 210 tests OK (42 skipped). The probe IPA SHA-256 is unchanged.
- Linux GCC results for the corrected sources are listed above.

## 8. Risks and unspecified decisions

- **Blocked until relaunch.** After an uncertain close, MHNet mode stays blocked until the app relaunches. There is no recovery API by design (rule 3). The game sees -1 for each later entry.
- **CPU wakeups.** The 10 ms busy cadence means about 100 wakeups/s during a session. Waiting on the socket descriptor with a wake pipe would remove this, but needs a new OS seam. Deferred.
- **Grace without departure.** The 500 ms grace is applied without an application departure datagram, because there is no UDP yet. Whether PPSSPP needs it here is untested.
- **Leave budget.** The 2000 ms leave budget and the 10/100 ms cadences are owner choices, not game-derived values.
- **Fail-closed blocking.** An unaccounted obligation blocks the owner for the process lifetime, like an uncertain close. With the owner as the adapter's sole consumer this never occurs.
- **Remote membership.** Server-side removal is unconfirmed (section 4). Same-MAC reconnect and remote cleanup timing are open physical-network acceptance cases.
- **No shutdown deadline.** `stop()` has no wall-clock deadline of its own (section 6).
- **Timeout budget.** No scan is sent before CONNECT (the legacy direct join; the probe's `require_existing_group` scan check is a diagnostic, not used). The PRO join timeout (5 s) stays inside the adapter's 15 s deadline.
- **No loopback fixture.** The plan's "owned loopback PRO server" check is not used. The owner always runs in LAN mode, and the 4C.2.0 policy refuses loopback servers, sources and peers, so a loopback fixture cannot exercise it without weakening the policy. The real `ControlSocket`, `Session`, `ProControl` and `PeerRegistry` run unmodified behind the scripted OS seam instead.
- **Not yet done.** Not run against a real PRO server, a LAN or PPSSPP. Not connected to the native hooks.

## 9. Next

Stage 4C.2.3 is implemented separately: [STAGE4C2_3_NATIVE_INTEGRATION](STAGE4C2_3_NATIVE_INTEGRATION.md).

## 10. Next (historical)

**4C.2.3 (needs authorization):** link the owner into the native dylib with `wake()` calls from the hooks. Then, separately authorized, a Mac LAN check against an owned PRO server.
