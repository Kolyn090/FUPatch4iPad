> **Archived research instructions only.** Live debugger development and acquisition remain
> suspended; commands below are retained for reference and are not current operator instructions.

> **SUSPENDED — do not run live acquisition.** A delay-slot stop was left unresumed despite
> FINALIZED/cleanup_confirmed. Retain the tools for future work. See
> [known limitations and recovery](../../docs/MPA5_KNOWN_LIMITATIONS.md).

# Operator-controlled quest diagnostic recording

Load the existing US ULUS10391 / disc1.01 game in PPSSPP and enable its remote debugger.
Use the installed Stage4D.1.2 iPad app and existing compatible configuration. Start at the PSP
village if convenient; no quest preparation, coordinated join or timed countdown is required.
Do not have another debugger client or pre-existing breakpoints/watchpoints active.

From the repository root, run this single command yourself:

```sh
bash multiplayer/tools/mpa5/record_quest.sh
```

The wrapper uses ModKit's existing local debugger discovery and requires exactly one endpoint.
It does not launch PPSSPP, change emulator settings or navigate either game. If discovery is
ambiguous or unavailable, supply the actual confirmed port explicitly:

```sh
bash multiplayer/tools/mpa5/record_quest.sh 54622
```

The port may change when PPSSPP restarts;54622 is an explicit example, not an assumed default.
Optional second argument sets storage in MiB (default256; range32–8192):

```sh
bash multiplayer/tools/mpa5/record_quest.sh 54622 512
```

## Terminal signals and normal use

- `Validating executable; output: ...` means startup only. No readiness is claimed yet.
- **`RECORDING READY — play normally; Ctrl+C once to stop and clean up.`** appears only after
  pinned executable/original-instruction validation and scoped instrumentation are active.
- After that, enter the hall, post on iPad, discover/accept on PSP and wait for the unexpected
  dissolution at your own pace. Record the popup wording/time and what each screen shows.
  Avoid quest departure/combat; its transport remains unsupported. Normal cancellation is also
  observable. The tool does not decide when you should join or ask Codex to coordinate timing.
- Press **Ctrl+C once** when finished. Wait for `STOPPING`, `RECORDING STOPPED` and **`FINALIZED .../manifest.json`**.
  Do not close the Terminal forcefully or send repeated interrupts during cleanup.
- On storage exhaustion, profile/code mismatch, debugger error or disconnection, recording stops
  rather than loosening validation. Check the stop reason and cleanup status before reusing it.
  `cleanup NOT CONFIRMED` means inspect the debugger/CPU manually; no automatic emulator kill.

The program has no acquisition deadline or total hit-count cutoff in this mode. It stops on
Ctrl+C, storage limit, explicit error, or a separately requested event trigger. Legacy timed
recipes retain their previous defaults. Continuous `--seconds` is represented as null in plans;
legacy duration/hit fields do not secretly stop this mode. Memory-read budgets apply per stopped
hit (4MiB default; reads<=8192 bytes,2-second request timeout); cumulative reads are still reported.
Queue, pending-call, breakpoint and memory-window bounds remain enforced.

## Files and storage

Each invocation creates a new private directory:

`multiplayer/local/stage4d1/continuous-XXXXXX/session/`

The Terminal prints its absolute path. Existing experiments/IPAs are never overwritten.

- `events.jsonl`: room/result entry observations, completed snapshots, startup identity and PDP
  diagnostic events. These are streamed separately from frequent observations and never rotated away.
- `observations.jsonl`: completed PDP payloads in both directions, capture identity/thread/context,
  and nonstopping room-cache trace observations. JSONL records are globally sequenced across both files.
- `plan.json`: configuration/provenance, written before attachment and retained during finalization.
- `manifest.json`: final stop/cleanup result, journal counts/hashes, bounded recent event tail and limits.
- Existing `acquisition.json`, `serializers.json`, `trace.json`, `contexts.json`: bounded-tail exports
  for existing MPA adapters. **They are not the complete session**; the JSONL journals are the full
  streamed history. Existing corpus replay currently consumes the tail acquisition export.

Every complete JSONL record is flushed immediately, even before Ctrl+C; files are not fsynced
on every hit, so this is not a power-loss durability guarantee. Interrupted/disk-error recordings
can have an incomplete last line: retain preceding complete records. Storage is capped over
logical file bytes including finalization output, with8MiB reserved for metadata/decisive event
tails. Physical filesystem fullness or permission errors can still prevent finalization; journals
already written remain available. In-memory packet/event/trace buffers stay bounded; dropping
older memory entries does not delete their streamed records. The wrapper retains128 packets,
64KiB payload,32 recent events and64 trace markers in memory. Event entry registers are streamed
before further memory reads, so a later snapshot failure does not erase the entry observation.

## Validation and interruption cost

The pinned ELF hash and .text extent remain unchanged. At startup and resident observation/return
addresses, raw bytes are compared first. JIT changes require fresh debugger original encodings
that match the ELF exactly, including macro words. Only the three verified library replacement
sites may request their independent original words; unknown or incorrect evidence rejects.
Overlay identities use cached module/header provenance plus the same original-instruction-aware
text check, so JIT markers are not mistaken for different modules. Unknown replacements still fail.
There is no marker-prefix whitelist or expected-byte substitution.

The command explicitly approves brief recorder-owned pauses/resumes and temporary PPSSPP original
instruction restoration. Prepaused CPUs are rejected untouched. Scoped instrumentation is removed
before restoring a recorder-owned stop, including Ctrl+C, storage failure and cancellation paths.
No persistent guest writes or automatic gameplay actions are performed.

To reduce interruptions, continuous mode omits I/D/B entry/return breakpoints and keeps the PDP
boundaries plus rare room/result observation points. Participant context uses one bounded block
read instead of many small calls; it is read once per completed packet. It remains debugger-based
and can affect game timing; zero-interruption gameplay is not promised.

Preserved event points:0889A88C result continuation,0889A8F8 candidate result branch and registered
callbacks0889C144/0889C1AC/0889C214, with registers, stack, available owner/member/cache bytes.
The popup's exact causal branch and timeout counter are still unresolved. These points are
candidates, not proof of dissolution. Village/absent-hall context is explicitly unavailable; no
roster, owner, state value or transport incarnation is fabricated. Executable matching does not
prove packet/game-state/multiplayer compatibility. Sustained quest membership remains OPEN.

## Offline checks

```sh
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5/test_continuous.py
MPA5_TEST_OUTPUT=multiplayer/local/stage4d1/dissolution-acq/mock-verification bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5/test_acquire.py
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5/test_original_gate.py
```

Tests use only mocked debugger responses. They include an actual SIGINT to a mock-only Python
subprocess, journal storage/error paths, event preservation, cleanup uncertainty, JIT-aware resident
and overlay validation and original recipe regressions. No live recording was run for implementation.
