# Stage 4C.3B.4: Pre-Live-UDP Lifecycle Acceptance Closeout

**Status:** done (read-only reconciliation of the operator-run physical acceptance using the
`4C.3B-2` UUID-variant IPA; final review corrections applied). Base: `a773440`. The §9.7 gate
of [STAGE4C3A](STAGE4C3A_NATIVE_LOBBY_UDP_ARCHITECTURE.md) is closed; 4C.3C is ready for
separate authorization.

## 1. Evidence

`multiplayer/local/stage4c3b4/evidence/mhnet-native-20261201T234407Z-34716.log` — 1,718
lines, SHA-256 `2c7556e3a123ea0d777bb6b8bf5ffd2e584bd20ce5fe42534e1f5d2f86970de1`
(gitignored; raw evidence stays local). First records: `loaded "4C.3B-2"`,
`info … bundle_id=1 bundle_id_prefix=1` (the same re-signer suffix as the successful PID
34671 run), `install status=0 hooks=37`, `config status=0 hall=24000 peers=1`,
`lobby_udp requested=1 effective=1 capture=1 "dry_run"`, `lnprobe.enabled value=0`. The
config retained `lobby_capture: true` (a harmless deviation from the prepared procedure:
bounded, on-device, not retrieved). **Zero `owner.start_failure`; `data_plane=0` on every
lobby record; final lobby accounting 1,397 dequeued = 314 translated + 1,083 rejected, zero
stale, zero flushed, high-water 3/32.**

**Timestamp format:** log records are `<total-milliseconds>.<microseconds-within-the-millisecond>`
(`probe_log.cpp` `format_record` prints `ms` and the sub-millisecond `us`). Two previously
reported figures are corrected from this: generation 4's automatic-to-manual interval, and
generation 7's breadcrumb-to-settlement interval.

## 2. Diagnostic retention and restoration validation

- **Retention exhaustion with working matchmaking (operator-confirmed; log-absent by
  construction):** the degraded launch with eight existing diagnostic files produced **no
  log file** — exactly the 4C.3B.3 design — while hall-entry matchmaking succeeded. The
  os_log breadcrumb was optional evidence and was not captured; the working control plane
  under a refused logger is the acceptance fact, confirmed by the operator.
- **Restoration (directly evidenced):** after archiving and clearing the old files and
  relaunching, this fresh log exists and opens with `loaded "4C.3B-2"` — full diagnostics
  restored without data loss.

## 3. Seven successful session generations — CONFIRMED

| Gen | Joined (flag 2) | End | Closure accounting (cumulative) |
|---|---|---|---|
| 1 | 1856960049 (100 ms after entry) | manual `matchEnd` → background | graceful=1, local_closes=1, terminal=1, uncertain=0 |
| 2 | 1857033345 | manual `matchEnd` | graceful=2, local_closes=2, terminal=2 |
| 3 | 1857057177 | manual `matchEnd` → background | graceful=3, local_closes=3, terminal=3 |
| 4 | 1857186738 | **automatic fail-closed termination** (§4) | graceful unchanged, local_closes=4, terminal=4, lost=0, uncertain=0 — a confirmed **forced** close |
| 5 | 1857388394 (recovery re-entry) | manual `matchEnd` | graceful=4, local_closes=5, terminal=5 |
| 6 | 1857401760 | manual `matchEnd` → background | graceful=5, local_closes=6, terminal=6 |
| 7 | 1857479323 (lobby traffic to 1857488222) | **app-switcher termination** (§5) | settled inside the shutdown: `phase=7, active=0, pending=0, uncertain=0, outstanding=0` |

All seven joined with roster 2 and `pro_joined=1`; every closure left zero uncertain state;
generations 2–7 are same-MAC re-entries, including the recovery after the fail-closed end.

## 4. Generation 4 — confirmed fail-closed termination and recovery

- The PSP left: the adapter republished to `attempt=4 gen=4 roster=1 matching=1`
  (1857194737) — the matched state correctly degraded to local-only (the documented 4C.2.1
  §10.2 semantics); lobby traffic continued.
- At the PSP rejoin (1857221469), with **no game-side or host-side trigger in the window**
  (no `matchCancel`, no `setMatchProc 29`, no `owner.start_failure`): `update.result
  value=-10000` delivered **once**, then `-1`; the owner went fully idle; a confirmed forced
  close (local_closes without a graceful increment; `lost=0`, `uncertain=0`) freed the slot
  at once (`outstanding=0`). **No crash, no hang.**
- **Corrected interval:** the automatic termination (1857221469.733) preceded the manual
  `matchEnd` (1857256134.452) by **34.665 seconds** (34,664.719 ms), not 15 seconds.
- Recovery: generation 5 re-entered and joined 165 s later.
- **Trigger attribution remains INFERRED:** the log records the session end, not the
  server event. The same-MAC re-advertisement (`retiring_identity`, §9.4) is inferred from
  the operator-confirmed rejoin, the absence of any other trigger, and the clean
  confirmed-close accounting — the only implemented path matching this signature. The
  4C.2.4D §3 session-failure-reason diagnostics gap persists on the stabilization ledger.

## 5. Generation 7 — termination callback and terminal resource settlement

Sequence (1857488313–324): the game's own backgrounding wrapper cancelled the matched
attempt (`setMatchProc 29`, `matchCancel` ×2) → `DidEnterBackground` → the owner entered
**phase 5 (leaving) with `active=7` and the live TCP control socket still held** → ~10 s
later the app-switcher kill → `WillTerminate` delivered → `backend.shutdown "permanent"` →
terminal settlement records.

- **Breadcrumb placement (verified against the committed source):** `mhnet_native_shutdown`
  posts `backend.shutdown` **after** the lifecycle critical section and **before**
  `probe->shutdown()` and `owner->stop()`; the settlement records (`adapter attempt=0 …
  outstanding=0`, `owner phase=7 …`) are posted by `monitor()` **after `owner->stop()`
  returns**.
- **Corrected measurement:** the breadcrumb (1857488323.995) and the settlement records
  (1857488324.093) differ by **98 µs (0.098 ms)**, not 98 ms.
- **Logged settlement vs measured execution — distinct facts:** the terminal settlement is
  *logged* (completion proven: `phase=7`, zero active/pending/uncertain, the owed slot
  freed, records flushed to disk before the process died). The 98 µs is the *measured*
  execution time of the stop path in this instance — immediate cv wake, worker join,
  `BackendOwner::shutdown` force-closing the in-flight leave's live socket, settle, terminal
  delivery, monitor read. It is an instance measurement consistent with, and not a
  redefinition of, the general bound ("one owner iteration plus shutdown", 4C.2.2 §6).
- **Scope, recorded not waived:** termination-while-*matched* is unreachable via the app
  switcher because iOS delivers backgrounding first and the game's wrapper always cancels.
  Generation 7 caught the owner **mid-leave with a live control socket** — the live-resource
  case the item targets, and the strongest obtainable form. `WillTerminate` delivery is
  best-effort on iOS; a missing notification would have been inconclusive, not a failure —
  here it was delivered, so both callback and completion are evidenced.

## 6. Native hall UI remaining visible after network termination

The iPad remained visually inside the gathering hall after generation 4's fail-closed
session end, until the player manually departed. §9.7 item 5 requires "fail-closed session
end per §9.4, no crash or hang" — all directly satisfied by the log; the item does not
require the game UI to exit or surface an error. The observed behaviour is a **stabilization
issue** (the §9.7 non-blocking ledger), consistent with the documented 4C.2.1 §10.2
uncertainty ("matched with zero remotes stays matched; the hall task's reaction is
unobserved"): the hall task does not proactively reset on a mid-session −10000 in this
path. Classification: session-end semantics **directly logged**; visual state
**operator-observed**; the UI interpretation **inferred from this single observation**. A
UX consideration for 4C.3C/D; not a gate violation; no acceptance criterion reinterpreted.

## 7. Final §9.7 acceptance matrix (criteria preserved verbatim)

| Item | Status | Evidence class |
|---|---|---|
| 1. Dry run + M1 | Satisfied | Physical (4C.3B.2) + committed M1 resolution |
| 2. Backgrounding during a joined session | Satisfied | Physical, repeated (4C.2.4E; this log: gens 1, 3, 6, 7) |
| 3. Termination during a session | Satisfied | Physical: gen 7 — mid-leave, live socket; settlement logged; stop path measured at 98 µs; scope note recorded |
| 4. Cancel in every phase | Satisfied per approved option (a) | Offline deterministic phase matrix (host suite) + physical joined-phase wrapper path (×4 here) |
| 5a. Immediate re-entry, same MAC | Satisfied | Physical (six re-entries incl. post-fail-close recovery) |
| 5b. PSP leave/rejoin while the iPad stays | Satisfied | Physical: fail-closed confirmed close, −10000 once, no crash/hang, recovery; trigger attribution inferred |
| 6. Uncertain close | As specified (host-test-only) | Offline; this run adds `uncertain=0` across all seven closures |
| 7. Offline capture analysis | Satisfied | Offline (4C.3B.2, committed) |
| 8. No waiver | Held | Nothing waived; scope notes recorded, criteria untouched |

Operator-confirmed: degraded-launch matchmaking (log-absent by construction). Directly
logged: everything in §§2–5. Inferred: gen-4 trigger attribution; the hall-UI interpretation.
Stabilization ledger (non-blocking): remote cleanup timing; session-failure-reason gap
(sharpened by gen 4); duplicate-address hypothesis; server-loss behaviour; **the hall-UI
reset behaviour** (new).

**Verdict: the §9.7 pre-live-UDP gate is closed. Stage 4C.3C (receive-only) is ready for
separate authorization.**
