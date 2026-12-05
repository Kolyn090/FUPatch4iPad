# Executable PSP reference corpus (MPA.5R.3)

From the repository root, using the already prepared MPA.5R.2 private probe:

```sh
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5r/reference.py --replay
```

This generates or verifies cached reference fixtures and adds them explicitly to the ordinary
MPA replay report in `multiplayer/local/mpa2/`. Without `--replay`, only reference generation and
bounded capture comparison run. `--refresh` forces repeated guest execution and regenerates the
same deterministic references. Missing or changed calibrated dependencies fail closed; there is
no automatic fetch, installation, extraction, analysis or build. If a deliberate probe rebuild is
needed, the separately documented private `multiplayer/local/mpa5r/run.sh` remains available.

Outputs under `multiplayer/local/mpa5r/references/`:

- `reference-corpus.json`: exact guest-object inputs, actual serialized bytes, SHA-256 provenance,
  original 27-case calibration binding and per-case origin.
- `*.execution.json`: before/after registers, memory changes, input/output and runtime counters.
- `capture-comparison.json`: exact complete B comparisons at known 6101 offsets, with capture
  locations. Reconstructed guest objects are labeled explicitly; no session context is inferred.
- `dependencies.json`: cached direct-call closures and explicit initialization gates for room,
  hunter resend, X and quest membership/roster producers. No additional functions are executed.

The corpus has 14 controlled variations and four unique capture-derived B inputs, each executed
twice. Controlled variations cover identities/residue, descriptor contents and ordinary hall,
posted, joined and cancelled-residue minidata. The original 27 calibration cases and files are
preserved and hash-validated without rerunning them. The four captured B variants account for
402 existing 6101 observations; this is serializer-output matching, not new physical evidence.

Thirteen controlled outputs are placed into the existing two-member quest-roster fixture by
replacing one same-size primitive. These envelopes and their registry are explicitly synthetic.
They exercise actual MHNet codecs; they are not original game-generated complete packets.
Eleven translate and two retain existing malformed-record rejection (`identity.peer3` in this
specific envelope and the nonterminated nine-unit descriptor). Broadcast I and capture-derived
objects stay primitive-only. Rejection does not invalidate raw appender execution or authorize a
codec relaxation. No codec is implemented here.

`mpa/reference.py` validates the manifest, executable/source hashes and execution evidence before
loading it. MPA counts captured observations, its 16 original synthetic fixtures and executable
reference envelopes separately. Default replay without `--reference-corpus` retains its previous
behavior. Reference fixtures are not auto-discovered as physically captured traffic.

Focused verification:

```sh
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5r/test_reference.py
```

Six focused tests pass: deterministic regeneration/cache reuse, preserved calibration/captured
input coverage, integrity and source separation, runtime-failure rejection, actual codec replay
accounting and cached dependency scope. Two existing replay checks also pass after adapting
their accounting and deterministic rerun to retain the optional reference manifest. Saved
results are in `multiplayer/local/mpa5r/references/verification.json`. Generated game C, fixture bytes and capture-derived
data remain private under Git-ignored `multiplayer/local/`. The source tooling imports no GPL
host code; the private recompiler/runtime retains its MIT license.

Limits: valid bounded objects and selected byte patterns only; contiguous cached function ranges
remain an emitter assumption. Serializer output does not prove game-owned state transitions,
participant agreement, lifetime/transport authorization, quest departure or iOS compatibility.
Stage 4D.1.2 physical acceptance remains **PENDING**.

Next useful execution target: establish the real builder singleton initialization for the
nine-function room-body closure before generating it. Higher-level sender functions need verified
game/transaction state; central X also has an absent resident-range target at `0x09C279F0`. Do not
substitute invented globals or transport stubs to make those functions execute.

## Private reproduction dependencies (not committed)

A clean Git checkout alone cannot reproduce these executions. Preserve the existing private
`/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/mpa5r/` directory separately:

- `probe`, `probe.c`, `run_probe.py`: calibrated executable, minimal runtime harness and runner.
- `emit_cached`, `emit_cached.c`, `ranges.txt`: upstream emission adapter and verified six-function ranges.
- `run.sh`, `build/`: existing bounded rebuild procedure and runtime/build dependencies.
- `psprecomp/`: isolated MIT recompiler revision `015d25901eeef36e69be55b8cad6cf75b27e0d3d`.
- `generated/`: private original-game-derived C/registration files; do not publish or stage.
- `execution.json`, `EXECUTION.md`, primitive `*.input.bin` / `*.golden.bin` / `*.cursor*.json`:
  original calibration bytes, hashes, results and assumptions.
- `references/`: cached controlled/capture-derived results, dependency manifest and corpus.

The pinned ELF, cached function mappings and other exact dependency paths/hashes are recorded in
`execution.json`, `FEASIBILITY.md`, and `references/dependencies.json`; preserve their referenced
private inputs under `multiplayer/local/`, including the MPA.3 index/cache and MPA.2 fixture evidence.
The US ELF SHA-256 is `106f796cb72e5c092a70c0a505839b5a55205c9ccb1cdd54db231f76e2a5b12e`.
External references remain `/Users/kolynlin/Code/FreedomUniteRecomp` and
`/Users/kolynlin/Code/modkit`; the prepared Python environment is
`multiplayer/local/mpa3/venv`, selected by `multiplayer/tools/mpa3/python.sh`.
Missing dependencies must remain explicit failures; no automatic fetch/build is authorized by
these instructions. GPL host code is not integrated into MHNet. Generated game code/captures
remain private regardless of the recompiler's MIT license.
