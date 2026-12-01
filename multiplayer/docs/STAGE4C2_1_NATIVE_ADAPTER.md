# Stage 4C.2.1 — portable native adapter core

**Status:** implemented and tested offline; revised after the independent audit (§11).
- There is no live PRO connection, no MHNet owner thread, no UDP or gameplay transport, no Objective-C hook activation, no IPA and no device work.
- It implements [STAGE4C2_BACKEND_PLAN](STAGE4C2_BACKEND_PLAN.md) §1–§5 and §8 as a portable C++17 core.
- Baseline: `07ba5f1` (Stage 4C.2.0 + audit fixes).

## 1. Boundary between 4C.2.1 and 4C.2.2

| 4C.2.1 (this stage) | 4C.2.2 (next) |
|---|---|
| Configuration loader (`native_config`) | Owner thread or serial queue running `ControlSocket` + `Session` in LAN mode |
| Adapter state machine, roster, identity, mode lock (`native_adapter`) | Translating `join`/`leave` commands into PRO login/scan/join/leave, and Session events into `BackendResult`, under the owner contract (§7) |
| Retirement ledger and generation-tagged result API | The Objective-C++ hook layer calling the adapter (planned mapping in §6) |
| Simulated backend, injected clock, concurrency stress | Host integration against an owned loopback PRO server, then a LAN check |

## 2. Files

| File | Content |
|---|---|
| `mhnet/include/mhnet/native_config.hpp`, `src/native_config.cpp` (new) | Strict JSON-subset parser, schema 1 validation, the native descriptor formula |
| `mhnet/include/mhnet/native_adapter.hpp`, `src/native_adapter.cpp` (new) | Adapter core, retirement ledger, `MatchingInfo` layout, game-facing constants |
| `mhnet/tests/native_config_tests.cpp` (new) | 170 checks |
| `mhnet/tests/native_adapter_tests.cpp` (new) | 1,562 checks, including a 4-thread stress test |
| `mhnet/tests/lan_policy_tests.cpp` | Session usability after a nonfatal refusal (§8) |
| `mhnet/CMakeLists.txt` | New sources and suites; `Threads::Threads` and a 120 s timeout for the adapter suite |

## 3. Configuration (`Documents/MHNetConfig/mhnet.json`, schema 1)

```json
{ "schema": 1, "server": "192.168.1.10", "port": 27312, "local": "192.168.1.20",
  "peers": ["192.168.1.10"], "mac": "02:4d:48:00:00:01", "nickname": "Hunter",
  "halls": { "24000": "MHP2Q000" } }
```

| Rule | Detail |
|---|---|
| Size | At most 4,096 bytes; the loader reads at most 4,097 bytes |
| Syntax | Objects, arrays, strings, non-negative integers and `true`/`false`/`null` only. Depth ≤ 4; strings are printable ASCII with only `\"`, `\\` and `\/` escapes. No `\u`, comments, BOM, signs, fractions, exponents, leading zeros or trailing data |
| Keys | Exactly the 8 keys above; unknown, duplicate and missing keys are rejected |
| Types | `schema` and `port` numbers; addresses, `mac` and `nickname` strings; `peers` array; `halls` object with a string value |
| Schema | Must be `1` |
| Addresses | Strict `parse_ipv4` and `validate_lan_policy` from 4C.2.0 (private/link-local, distinct, 1–8 peers, port 1–65535) |
| MAC | `xx:xx:xx:xx:xx:xx` hex (either case); unicast, nonzero, **locally administered** |
| Nickname | 1–32 printable ASCII bytes |
| Hall | **Exactly one** entry. The key is decimal 1–999,999,999 with no leading zero. The value is an 8-byte group that parses as `MHP2Q0nn` with **nn = key % 24** (the game's own descriptor formula). The A family, rank keys and mismatching indices are rejected |
| Atomicity | Any failure leaves the output untouched, and the adapter selects pass-through |

## 4. Adapter state machine

**Mode** is decided exactly once per adapter, at the first `authenticatePlayer`:
- `undecided` becomes `mhnet` with a valid configuration, or `pass_through` otherwise.
- **The configuration is loaded once** under a dedicated initialization mutex, never under the state mutex.
- A concurrent `authenticatePlayer` waits for that decision and returns.
- `forward_to_original()` returns the original behaviour *before* the first `authenticatePlayer`. A call that observes the load in progress (`resolving_`) waits for the decision; a call that races ahead of that flag forwards as if it preceded the decision (see the note below and [4C.2.3 §10](STAGE4C2_3_NATIVE_INTEGRATION.md#10-independent-audit-closeout)).

**Pre-decision forwarding window (independent audit F-1, documentation correction).** `forward_to_original()` waits only when it observes `resolving_ == true`. A call can still forward to the original concurrently with the first `authenticatePlayer`, in two cases: when it runs after that call took `init_mutex_` but before it set `resolving_`, or between its own `mode()` and `resolving_` reads. Such a call is linearized *before* the decision, which the contract allows: before the decision, behaviour is original. The guarantee is therefore: a call that observes the load in progress waits; no call forwards after the mode is published as MHNet; and the decision itself is single-flight. The earlier wording ("a call that arrives while the load is in flight waits … no temporary pass-through") overstated this.
- A loader exception counts as `io_error`, which means pass-through.
- The decision never changes.

**Attempt states (MHNet mode):**

| From | Event | To | Game-visible effect | Ledger effect |
|---|---|---|---|---|
| any | `setMatchProc:1`, group == configured hall, free slot | `pending` | first flag 0; 15 s deadline starts; any older forced notification cleared | Previous attempt retired (below); new slot `queued` |
| any | `setMatchProc:1`, any other group (other number, rank key, bit-30 value, 0) | `refused` | first flag **-1** | Previous attempt retired |
| any | `setMatchProc:1`, all 4 slots still awaiting retirement | `refused` | first flag -1 (`ledger_full`) | No join; nothing dropped |
| any | `setMatchProc:18` (restart path) | `refused` | first flag -1 | Previous attempt retired |
| `pending` | `joined`, 0 remotes | `joined_waiting` | first flag 0; **alias written to entry 0**, count 1 | — |
| `pending` / `joined_waiting` | `joined` / `roster` with ≥ 1 admitted remote | `matched` | first flag **2**; roster = alias + remotes; `matchingFlg` YES | — |
| `matched` | `roster` (0–3 remotes) | `matched` | Roster republished; count = 1 + remotes | — |
| `pending` / `joined_waiting` | `now − start ≥ 15,000 ms` (checked in `update`, in `take_command` and before each result) | `failed` | first flag -1; roster cleared | Retired |
| `pending` / `joined_waiting` | `lost` | `failed` | first flag -1; roster cleared | `taken` becomes `retire_requested` (leave owed) |
| `pending` / `joined_waiting` | `failed` / `closed` | `failed` | first flag -1; roster cleared | Slot freed (confirmed retirement) |
| `matched` | `lost` / `failed` / `closed` | `idle` | `update` **-10000 once** for this generation, then -1; online 0, proc 0, group 0; roster cleared | `lost`: leave owed; `failed`/`closed`: freed |
| any active | Inconsistent roster (duplicate, local or invalid MAC, more than 3 remotes) | `failed` (or `idle` with -10000 if matched) | first flag -1; roster cleared | Retired |
| any | `matchEnd` / `initMatchMaking` | `idle` | **online 0, proc 0, first flag 0, group 0** (CONFIRMED `initMatchMaking`); roster cleared; pending forced notification cleared | Retired |
| any | Cancel wrapper with `setForceDisconnectFlg:NO` | `idle` | Roster cleared; the game's -2 and `matchOnline` remain until its `matchEnd` (OBSERVED sequence) | Retired |
| any | Cancel wrapper with `setForceDisconnectFlg:YES`, or YES while active | `idle` | `update` -10000 once, then -1; online 0, proc 0, group 0; roster cleared | Retired |
| any | Result for another, retired or unknown generation | unchanged | — | `joined`/`roster`: slot stays owed; terminal results retire their own slot |

"Retired" means: a `queued` join is **withdrawn** (it is never handed out and no connection starts), and a `taken` join becomes `retire_requested`, so a leave is owed.

**`update`** checks the deadline, and so does `take_command` before extraction, so an expired queued join is withdrawn and never issued even if `update` was not called. It returns -10000 if a forced notification is owed **to the current generation** (once), -1 if not online, and 0 otherwise.

**Success** requires a `joined` backend **and** a consistent roster with at least one admitted remote.

## 5. Identity and roster ownership

**Three domains:**
1. **Native 16-byte identity:** roster entry 0.
2. **MHNet MAC and nickname:** from the configuration.
3. **Persistent save identity:** never touched; no save, Felyne or save-routine code is involved.

**Alias rules:**
- The local alias is `encode_unicast(mac)`: 12 lowercase hex + 4 NUL, never the twelve-`X` broadcast alias.
- It is written to entry 0 **only at the `joined` result** and cleared on **every** reset path.
- Outside a session entry 0 is 16 zero bytes. `roster_reads_outside_session` counts reads made then.

**`MatchingInfo`** = `gcMatchingInfo`: 68 bytes, count at offset 64, checked with `static_assert`.
- **Ordering:** entry 0 local, then admitted remotes in join order.
- **Capacity:** 3 remotes. Invalid snapshots are rejected whole, and a peer is never fabricated.

**Native roster edits mirror the original:**
- `deletePlayer:`: remote entries only, 16-byte memcmp, compact, decrement (CONFIRMED `0x100455B3C`).
- `deleteAllPlayerPerson`: **count = 1 unconditionally, entries kept** (CONFIRMED `0x100455C68`). Outside a session this yields count 1 with a zero entry 0, exactly what the original produces before any Game Center login. This is the only exception to "count 0 outside a session", and it is kept because it is confirmed native behaviour.

## 6. Game-facing method contracts (MHNet mode) and planned hook mapping

| Selector (encoding) | Adapter behaviour | Evidence |
|---|---|---|
| `authenticatePlayer` (`v16@0:8`) | Decide mode once (single-flight); no GameKit | Plan §4 |
| `authenticated`, `isAuthenticatePlayer` (`B16@0:8`) | YES in MHNet mode | Wrapper `0x1004569B4` |
| `localPlayerDidChange:` | Not forwarded in MHNet mode | Plan §1 |
| `setPlayerGroup:` (`v20@0:8I16`) | Store | `0x10022A398` |
| `setMatchOnline:` / `matchOnline` | Store / return | Wrappers |
| `setMatchProc:` (`v20@0:8i16`) | 1 start, 18 refuse, 29 cancel; other values stored | Wrappers, state table |
| `setFirstMatchMakingFlg:` / `isFirstMatchMaking` | Store / return (0, 2, -1, -2) | Hall task `0x10000F128` |
| `update` (`i16@0:8`) | 0 / -1 / -10000 (generation-scoped) | State table gates |
| `matchMaking:`, `matchAdditional`, `disconnect` | Inert: reached only from the original state machine | Not in the 27 wrappers |
| `initMatchMaking`, `matchEnd` | Reset to online 0, proc 0, first flag 0, group 0 + retire | `0x100452AC8` (CONFIRMED setter arguments) |
| `matchCancel`, `setForceDisconnectFlg:` | Cancel / force disconnect | Wrapper `0x100456BC4`, AppDelegate |
| `getMatchPlayers:`, `deletePlayer:`, `deleteAllPlayerPerson` | §5 | `0x100455AD0`, `0x100455B3C`, `0x100455C68` |
| `matchingFlg` | YES only while matched | UDP wrapper gate `0x100456D44` |
| `UdpOpen` / `UdpClose:` | Refcount; returns the new count | `0x100455860` / `0x1004558AC` |
| `sendUDP:…` / `sendUDPALL:` | 0, data dropped and counted (UDP inactive) | Plan §8 |
| `receiveUDP:…` | 0 (WOULD_BLOCK at the facade) | Facade `0x10035F154` |
| Tcp\* (7) | Open/Listen -1, Connect/Accept -2, Send/Recv -1, Close no-op; out-parameters untouched | Plan §2 |

## 7. Owner contract (for 4C.2.2) and concurrency

**Retirement ledger.** There are 4 slots: one active attempt plus up to three awaiting confirmed retirement. A slot moves through `queued` → `taken` → `retire_requested` → `leave_sent` → free.

**Commands:**
- `take_command()` hands out every owed `leave{gen}` before any `join{gen}`.
- Each join and each leave is handed out **at most once**.
- A join cancelled while `queued` is withdrawn and never handed out.
- Cleanup does not use a droppable queue. It is slot state, so it can never be lost to capacity. When all slots are occupied, the *next hall entry* is refused instead.

**Results the owner must produce:**

| Result | Meaning required from the producer | Adapter action |
|---|---|---|
| `joined{gen, remotes}` | PRO join completed for `gen`; `remotes` are Session-admitted members | Publish alias and roster; success if ≥ 1 remote |
| `roster{gen, remotes}` | Membership changed for `gen` | Republish |
| `lost{gen}` | `gen` failed (connect, login, join or established session) **but sockets or PRO membership are still held** | Game-visible failure; leave owed |
| `failed{gen}` | The join for `gen` did not complete **and every resource for `gen` is already released** | Confirmed retirement: slot freed; game-visible failure if current |
| `closed{gen}` | **Every resource for `gen` is confirmed released**: `ControlSocket` confirmed close, PRO DISCONNECT handled. These are local resources; server-side membership removal is not acknowledged by PRO (see [4C.2.2 §4](STAGE4C2_2_BACKEND_OWNER.md#4-session-drive-and-result-translation)) | Confirmed retirement: slot freed; -10000 if it was the matched current session |

**Owner obligations:**
- For **every join it takes**, the owner delivers exactly **one terminal result** (`failed` or `closed`). Only that frees the slot.
- On a `leave{gen}` it must stop and release everything for `gen` (500 ms departure grace, then DISCONNECT, then confirmed close) and deliver `closed{gen}`.
- `joined`/`roster` for a no-longer-current generation are ignored for the game, but the slot remains owed, so a late success cannot leak resources.
- A result for a join that was never taken is rejected (`invalid_state`).

**Single real backend ownership: mandatory 4C.2.2 implementation and acceptance requirement.** The ledger may hand out a new `join{gen B}` while an earlier `leave{gen A}` is still awaiting `closed{gen A}`. That is intentional (the adapter stays non-blocking), so serialization is the owner's duty. The 4C.2.2 owner **must** guarantee:
1. **At most one resource-owning PRO session at a time.** One `ControlSocket`/`Session`, one virtual-MAC membership.
2. **No new PRO connection** (no `ControlSocket::start` for gen B) until gen A is **confirmed retired**: its socket has a confirmed close and PRO DISCONNECT is handled or the connection is closed.
3. **No reuse of socket ownership or of the virtual MAC membership while closure is uncertain.** A `closure_uncertain` owner is never reset, and no new session starts until a confirmed close.
4. **Joins that expire while waiting for earlier cleanup are handled correctly.** A join extracted but not yet started is re-checked against the adapter before starting. If it has expired or been cancelled (its slot became `retire_requested`), it is not started. The owner then answers its leave with `closed`, or reports `failed` for the never-started join, which releases nothing because nothing was acquired. Queued joins that expire before extraction are withdrawn by the adapter and never reach the owner.
5. **No fabricated `closed`** to unblock a later attempt. `closed`/`failed` are sent only when their release conditions (table above) actually hold.

Implemented in [Stage 4C.2.2](STAGE4C2_2_BACKEND_OWNER.md#5-single-real-backend-rules-4c21-7-as-implemented), with `Adapter::join_wanted(gen)` as the rule-4 revalidation query. Acceptance for 4C.2.2 must include deterministic tests for each point. Examples: a slow close of gen A must delay gen B's connect; closure-uncertain must block reconnect; an expired, extracted join must not connect.

**Locking:**
- `state_mutex_` guards all adapter state.
- **No callback runs under it:** the configuration load runs under `init_mutex_` only, and **every clock read happens before the state lock is taken**. A test uses a clock that re-enters the adapter.
- The backend is a pull model with no adapter callbacks. There are no network operations on calling threads and no GameKit calls in MHNet mode.

**Verification:** a 4-thread stress test (game polling and roster reads, main cancel/force, background update/reset, and an owner that answers joins with results and leaves with `closed`) passes under ASan/UBSan and ThreadSanitizer (3 runs). Afterwards `joins_issued == retirements` and `outstanding() == 0`.

## 8. Session diagnostic contract

`last_failure`/`failure_layer` stay diagnostic. `lan_policy_tests` shows that after an unauthorized peer is refused:
- the joined session still converts a lobby record toward an admitted peer;
- it still accepts a leave.

The adapter reads membership only from `joined`/`roster` results.

## 9. Test results

| Suite | Normal | ASan/UBSan |
|---|---|---|
| `mhnet.native_config` | 170 | 170 |
| `mhnet.native_adapter` | 1,580 | 1,580; ThreadSanitizer clean, 3 runs |
| `mhnet.lan_policy` | 628 | 628 |
| ctest overall | **23/23** | **23/23** |
| Probe host tests | OK | ASan/UBSan OK |
| Python suite (`.venv`) | 168 passed, 0 failed, 0 errors, 42 skipped | — |

The probe IPA `b39c32ee…` is unchanged. The new files include their standard headers directly.

**Independent verification (operator).** The final source archive, SHA-256 `0ab29de7ad3ef6c0db3c7376962c76c8a66ef4bc8c38937423d61dc7cbe66d5b`, was built and run with **Linux GCC 14.2** (Debug). The complete build succeeded without source modifications, and all audit findings A–H were accepted. The archive predates only this documentation paragraph.

| Check | Result |
|---|---|
| ctest | 23/23 passed (14.04 s) |
| `native_adapter` | 1,580 checks |
| `native_config` | 170 checks |

## 10. Remaining uncertainties

1. **Roster republication:** a later backend `roster` republishes full membership over the game's own `deletePlayer:` edits. Original GameKit `didChangeState` additions behave similarly (INFERRED).
2. **Matched with zero remotes stays matched** (count 1), like a GameKit match whose players left. The hall task's reaction is unobserved.
3. **Deadline operator:** the boundary is `elapsed ≥ 15,000 ms`, but the original operator on its low-32-bit microsecond difference is not confirmed.
4. **Reset timing:** the adapter applies `matchEnd`'s eventual `initMatchMaking` reset immediately, while the original takes about one `update` tick (states 29 → 31). INFERRED harmless, because the hall task has left its polling state.
5. **Background force path:** the original's forced path (state 31 → 32 → 18) would *restart* matchmaking after 5 s. The adapter delivers -10000 once and stays offline; restart is unsupported in 4C.2.
6. **`UdpOpen` returns the refcount** as the original does; the facade treats it as a handle (INFERRED harmless).
7. **Ledger capacity 4** is a design bound; with a responsive owner it is never reached.

## 11. Independent audit findings and resolutions

| # | Finding | Severity | Resolution | Reproduction / coverage |
|---|---|---|---|---|
| A | Leave commands could be dropped by a full 64-entry queue while the attempt was still retired | High | Replaced the droppable queue with a 4-slot retirement ledger: cleanup is slot state; queued joins are withdrawn; a taken join is owed a leave until `failed`/`closed`; full ledger → refuse the next entry | Saturation for pending, joined-waiting and matched attempts with an unresponsive owner (every accepted join gets exactly its leave; the fifth entry is refused; capacity returns after `closed`); a queued join withdrawn on cancel and on deadline; late `joined`/`roster` after cancellation keep the slot owed; leaves before joins |
| B | `forced_pending_` could survive a reset into the next generation | Medium | Notification is `forced_generation_`. Delivered only while that generation is current; cleared by reset, new entry, restart or refusal | The audit's 5-step reproduction; restart, refusal, cancel (force NO is not a forced disconnect), repeated force events, duplicate terminal results |
| C | Concurrent first `authenticatePlayer` calls could load the configuration twice; test counter not atomic | Medium | Single-flight under `init_mutex_`; `forward_to_original()` waits while the load is in flight; loader exceptions → pass-through; atomic test counters | A gated loader holds the first call; a second call and a hook query both wait, then exactly one load and MHNet mode (20 rounds); 16 concurrent callers; TSan |
| D1 | The cancel wrapper retires the attempt before `setForceDisconnectFlg:YES` runs | — | YES applies to the attempt the cancel wrapper just retired: -10000 once, online 0, proc 0, group 0, roster 0 | Cancellation matrix for force YES and NO |
| D2 | `matchEnd`/`initMatchMaking` kept the old first flag | Low | `initMatchMaking` sets first flag 0 (CONFIRMED setter arguments at `0x100452AC8`); `matchEnd` leads there | `reset_flag_semantics` |
| D3 | `deleteAllPlayerPerson` sets count 1 outside a session | — | Kept: CONFIRMED native behaviour; documented (§5) | `native_roster_contract` |
| D4 | The virtual clock was called under the state lock | Low | All clock reads moved before locking | A re-entrant clock test (would deadlock otherwise) |
| E | `failed`/`closed` assumed backend cleanup | — | Producer contract defined (§7); `lost` added for failures that still hold resources | `terminal_results` |
| G (re-review) | `take_command()` could issue an expired queued join when `update()` had not run | Medium | The deadline is enforced at extraction (clock sampled before the lock): an expired queued join is withdrawn; an expired taken join becomes an owed leave | `deadline_at_extraction`: 1 ms before (join issued), exactly at and after the deadline without `update` (nothing issued, flag -1, no slot), the audit's 16,000 ms reproduction, a taken join expiring at extraction (leave owed until `closed`), an earlier owed leave still issued |
| H (re-review) | A new join can be issued before an earlier leave is confirmed retired | Design | Kept in the ledger (non-blocking adapter). Single real backend ownership documented as a **mandatory 4C.2.2 owner requirement** (§7) | To be tested in 4C.2.2 acceptance |
