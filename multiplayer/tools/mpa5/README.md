> **Archived research instructions only.** Live debugger development and acquisition remain
> suspended; commands below are retained for reference and are not current operator instructions.

> **SUSPENDED — do not run live acquisition.** A delay-slot stop was left unresumed despite
> FINALIZED/cleanup_confirmed. Retain the tools for future work. See
> [known limitations and recovery](../../docs/MPA5_KNOWN_LIMITATIONS.md).

# Operator-controlled continuous recording

For Stage4D.1.3A use [the continuous command and protocol](CONTINUOUS.md). It streams evidence
until operator Ctrl+C or a storage/error limit, with no mandatory acquisition window. The timed
recipes below remain available for bounded research checks.

# MPA.5 — Bounded PSP runtime evidence acquisition

Generate an offline plan (no debugger connection or game launch):

```bash
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5/acquire.py \
  --recipe hall-entry-presence --output multiplayer/local/mpa5/plan
```

Outputs must be new directories under `multiplayer/local/`; existing captures are never
overwritten. The prepared MPA.3 venv supplies ModKit0.2.0. No new dependencies or builds.

## Supported profile and reused tools

| Component | Support / exact source |
| --- | --- |
| ULUS10391 | Existing MPA.2 pinned ELF SHA, PDP NIDs/call sites and own-MAC getter; runtime resident `.text` hash and explicitly expected disc version must match |
| ULES01213 | ModKit's `mhfu/addresses.py` and `addresses.toml` baseline; not accepted by this US runner |
| Other regions/modifications | Rejected; no guessed regional offset adjustment |
| Debugger/memory | ModKit `ppsspp_debug.AsyncClient`, scoped breakpoints, `paused`, `read`, registers and threads; `mhfu.eboot.Eboot`, `mhfu.overlay.Overlay` |
| Tracing | ModKit `AsyncClient.trace`; nonstopping markers are not atomic memory snapshots |
| Isolation | ModKit `Lane.prepare`, `Lane.emulator`, `Lane.debuggers`, `Lane.stop`; root fixed beneath `multiplayer/local/mpa5/lanes/` |
| Gameplay navigation | `mhfu_live/navigation.py`, `hall.py`, `dialog.py` depend on EU addresses. Audited, not executed or transplanted to US |
| PDP/corpus | Existing `multiplayer/tools/mpa/recorder.py` and `run.load_corpus`; no replacement debugger or production codec |

`profile-audit.json` records source hashes and reuse boundaries. The ELF's module version1.1
is not a verified disc version. `--live` requires `--game-version` from independently
checked disc metadata; PPSSPP's `GameInfo.id/version` must agree. Runtime text hashing
also rejects a different or patched resident executable. HLE import stubs are outside
`.text`; their local NID/caller mapping comes from the existing verified profile.

## Recipes

| `--recipe` | Operator-prepared actions | Captured evidence / MPA.4 gaps |
| --- | --- | --- |
| `hall-entry-presence` | Enter hall, then wait | B input/output, minidata size/state, PDP and roster observations |
| `hunter-state` | Change a hall state, then restore | B; X10/14/15 inputs and nested PDP correlation; unwritten/residue bytes |
| `quest-advertisement` | Post, wait, cancel | Room input/object snapshots, I/B appended outputs,6606 and room-cache markers |
| `quest-details` | Open board entry, confirm, close | I/D/B,6601/6602/6605 discovery/details/roster evidence |
| `quest-membership-cancellation` | Join, cancel membership, rejoin, cancel posting on peer | Join/leave/list packets, participant bytes, cancellation status |

Capture and cleanup are automated. Menu navigation remains operator-prepared until US
UI/camera/navigation mappings are verified. The runner never presses buttons, writes
game memory, saves state, or calls quest departure. Recipes describe observations;
seeing an ID does not prove the action or member-list agreement succeeded.

Target I/D/B capture verified input-object extents and the exact bytes appended between
entry/exit builder cursors, capped at768. Room captures its100-byte object and X10/15
their16-byte input slot; X14 does not read an unused argument. Room/X wire output is
the separately captured PDP datagram, not a fabricated stack reconstruction. Dynamic
returns are keyed by PSP thread/LIFO call, validated code/module address and restored SP.
PDP nesting is recorded as `serializer_stack`; deferred packets may have no causal link.

Optional `--overlay SHA256:0xFUNCTION` selects an existing ModKit-indexed MPA.3 candidate.
It is register-only because its ABI is unresolved. The loaded MWo3 header and full text
hash must match exactly one cached overlay at each resolution. Same-address overlay
variants are never treated as interchangeable. No overlay extraction/analysis is repeated.

## Structured output and replay

- `acquisition.json`: existing `mhnet-acquisition-v1`, successful port10000 API records,
  raw payload/hash, API arguments, identities, game roster/state, attachment ID and
  existing MPA boundary census. This is directly discoverable by the MPA replay command.
- `serializers.json`: `mhnet-serializer-capture-v1`, entry input/register/context,
  validated return output/register/context and explicit pending/incomplete calls.
- `trace.json`: bounded nonstopping markers, never called atomic snapshots.
- `plan.json`: recipe, target contracts, MPA.3/4 hashes and comparison names.
- `contexts.json`: valid `mhnet-context-v1`; context stays **unavailable** without
  independently verified transport membership/incarnation evidence.
- `manifest.json`: `mhnet-runtime-acquisition-v1`, status, artifact hashes, limits,
  errors, read counts, requested/observed/missing packet IDs and physical status PENDING.

Each stopped-hit snapshot includes own MAC, LobbyNet pointer, count/status and up to
four raw200-byte game participant records. API entry identity and completion-time context
are distinguished. An attachment ID is not a transport epoch. Game-owned roster/state
never grants identity enrollment or semantic replay authority. Pair existing PRO/control
evidence with MPA.2 context reconstruction when faithful semantic replay requires it.

Later offline replay, after an authorized capture:

```bash
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa/run.py \
  --output multiplayer/local/mpa5/replay-first
```

This reuses production codecs and cached helpers; it may build a helper on a source/cache
miss. It was not run during MPA.5. Missing transport context remains missing. Unit-test
captures are isolated beneath a `.mpa-output` marker to avoid counting synthetic evidence
as real corpus observations.

## Limits and failure recovery

Default:30s,128 packets,64KiB packet payload,256 stopped hits,64 serializer samples,
4MiB total debugger reads,16 pending serializers,4 nested calls per thread,64 scoped
breakpoints and64 trace events. Reads are at most8192 bytes and bounded to the profiled
PSP user RAM range. CLI hard limits:180s,1024 retained packets,1MiB retained payload. Optional `--hits` (1–16384),
`--samples` (1–2048), `--read-bytes` (4–64MiB) and `--rolling` preserve the old defaults
unless explicitly selected. Rolling payload/sample/trace retention reports evictions; event
snapshots remain separate and stop at capacity. `--port` selects an existing localhost endpoint.
All live commands require `--allow-owned-resume`; prepaused sessions are still rejected unchanged. Calls/reads have their
own timeouts; cleanup has a3s close budget plus bounded status/resume requests.

Wrong identity/version/code and existing instrumentation are rejected before arming.
A prepaused CPU is left paused. On failure/cancellation, completed evidence and pending
calls are saved; scoped breakpoints/traces are removed before resuming an owned stop.
If debugger cleanup/disconnection makes that uncertain, the manifest directs the operator
to stop/check the dedicated lane. No tool can guarantee remote cleanup after disconnect.
Breakpoint pauses and full-text validation perturb timing; API success does not prove
peer receipt. Budgets can stop a run midway through a recipe, explicitly marked incomplete.

## First controlled experiment — instructions only, not executed

Use a later explicitly authorized session. Start with stationary hall presence, not quest
departure. Clone an owned, verified US image and save stick through ModKit isolation:

```python
from pathlib import Path
from ppsspp_debug import Lane
lane = Lane(0, Path('/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/mpa5/lanes'))
lane.prepare('/ABS/PATH/OWNED_US_IMAGE.iso', stick='/ABS/PATH/ORIGINAL_PSP_STICK')
emulator = lane.emulator('/ABS/PATH/PPSSPP_EXECUTABLE')
emulator.start()  # future operator action only
```

Run that with `multiplayer/tools/mpa3/python.sh`; originals remain untouched. Position
the hunter in an ordinary hall with one known peer, close other debugger clients, keep
the game running, then capture from Terminal:

```bash
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5/acquire.py \
  --live --allow-owned-resume --lane 0 --game-version YOUR_VERIFIED_DISC_VERSION \
  --recipe hall-entry-presence --seconds 30 --packets 64 \
  --output multiplayer/local/mpa5/first-hall-capture
```

Inspect `manifest.json`: expect valid profile/text identity, successful6101 records,
B samples, ordinary game roster/status and no cleanup error.6201 can be absent if entry
preceded recording; the report must retain that gap. Do not interpret this as physical
quest acceptance. Stop only this isolated instance afterward with `lane.stop()`.
The runner attaches only to the designated lane port and never launches an emulator itself.

## Offline verification

```bash
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5/test_acquire.py
```

Nine focused tests PASS: deterministic mock acquisition, existing corpus/context adapters,
profile/version/code rejection, prepaused state, read/stack failures, cancellation cleanup,
memory/deadline limits, runtime overlay identity, ModKit trace scopes and isolated planning.
No debugger socket, emulator, live game, IPA, production modification, commit or push was
used. ModKit MIT modules are imported, not copied; external repositories are unchanged.
Stage4D.1.2 physical acceptance remains PENDING.

Stage4D.1.3A adds a `quest-dissolution` observation recipe. Its result/branch and registered
callback points are candidates, not a proven notification trigger. Exact commands and evidence
limits are in `multiplayer/local/stage4d1/dissolution-acq/PREPARATION.md`. No live attachment
was performed during preparation; loaded executable identity must pass the runtime gate.
