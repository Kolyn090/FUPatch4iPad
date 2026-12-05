# MPA.4 resumable checkpoint — historical

**Completion update:** MPA.4 has resumed and completed. Four calibration probes and ten
focused tests PASS; the166-function/108-comparison batch is preserved. Latest usage and
limitations are in [README.md](README.md). The prior output snapshot is preserved under
`multiplayer/local/mpa4/checkpoint-before-resume/`. The remainder below records the pause
state and is superseded by the completed reports and verification results.

Paused at the user's credit-saving request. Preserve all source and generated caches.
No production changes, external repository changes, extraction, new Ghidra analysis,
IPA, physical experiment, commit or push occurred in MPA.4.
Stage4D.1.2 physical acceptance remains PENDING.

## Completed

- `ir.py`: restricted cached-C expression/statement normalization; typed reads/writes,
  offsets, byte order, copy fragments, length prefixes and explicit unknown syntax.
- `normalize.py`: verified primitive ABI seeds, nested serializer summaries,
  conditional/repeated-operation markers, selected X-case extraction and conservative
  unknown propagation. No replacement instruction/MIPS analyzer.
- `compare.py`: cached cross-ISA comparison, calibration gate, batch processing,
  atlas integration, coverage and grouped unresolved reports.
- Reused MPA.3 exports, corrected native boundaries, existing function mappings,
  overlay/index provenance and the installed Python3.13 environment. Did not re-extract
  the298 overlays or run ModKit/Ghidra analysis again.

Generated artifacts: `/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/mpa4/`.
Retain `cache/`, `input-cache.json`, `provenance.json`, `normalized.json`,
`comparisons.json`, `validation.json`, `atlas.json`, `coverage.json`, `unresolved.json`,
`SUMMARY.md`, `UNRESOLVED.md` and `run.log`.

## Saved verification snapshot

The last completed command exited successfully. Four exact-operand reference probes PASS:

1. Identity payload/prefix8 bytes PSP versus16 native.
2. Descriptor BE16 length + variable copy, size field at object+18 on both sides.
3. Minidata size-field relocation160 (`0xA0`) versus186 (`0xBA`).
4. Type10:14 PSP written bytes versus16 native bytes in the same16-byte slot;
   classified as a candidate padding/residue difference, never assumed safe zero padding.

Saved batch:166 normalized functions;85 function pairs +23 X subtype pairs =108 comparisons.
All38 matrix rows attempted, **zero whole rows fully resolved**. Confidence totals:
3 validated reference fragments,12 candidate structural comparisons,93 partial/unresolved.
Ten comparisons have an equivalence classification; only the known descriptor reference
is validated equivalence. Classifications overlap and do not authorize packet support.
Calibration source-line evidence was spot-checked automatically: zero mismatches.

**Latest edits have NOT been rerun.** The saved reports precede changes to `compare.py`
and `normalize.py` adding correct JSONL-record/C-line evidence, reads inside call arguments,
unbound-overlay warnings, conservative memory-fill handling and invalidated conditional
cursor positions. Regenerate reports before treating them as results for current source.
No MPA.4 focused unit suite or deterministic warm-run test has been written/run yet.
The earlier MPA.3 eight-test PASS belongs to MPA.3, not MPA.4.

## Working tree

New MPA.4 source: `multiplayer/tools/mpa4/{ir.py,normalize.py,compare.py,RESUME.md}`.
Generated MPA.4 artifacts are ignored under `multiplayer/local/mpa4/`.
Inherited, preserved work: modified `docs/PROJECT_HANDOFF.md` and
`multiplayer/docs/ROADMAP.md`; untracked `multiplayer/docs/MPA3_STATIC_DISCOVERY.md`,
`multiplayer/tools/mpa/` and `multiplayer/tools/mpa3/`. These predate MPA.4.
MPA.4 canonical documentation updates are not yet completed.

## Resume

```bash
cd /Users/kolynlin/Code/FUPatch4iPad
git status --short
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa4/compare.py \
  > multiplayer/local/mpa4/resume.log 2>&1
cat multiplayer/local/mpa4/coverage.json
cat multiplayer/local/mpa4/validation.json
```

This command consumes cached C/analysis only. It does not invoke an extractor,
disassembler, Ghidra, ModKit analysis, codec build or network acquisition.
Retain existing outputs/caches; source hashes select a new normalization cache when needed.
Do not rerun MPA.1–MPA.3 pipelines or production suites to resume MPA.4.

Remaining work:

- Confirm the latest edits preserve all four calibration probes; inspect actual failures
  before changing rules. Do not weaken calibration to make the batch pass.
- Add focused tests for equal-size unequal layouts, byte-order differences, unknown
  pointer widths/values, float/bool conversions, CONCAT preserved subpieces, conditional
  isolation, exact text/JSONL evidence and cache determinism. Ensure unknowns cannot
  become verified equivalence and no external analysis runs on warm execution.
- Review normalized representation/report consistency, especially nested-call argument
  scope and unresolved loop/control-flow handling. Repeated counts remain unknown;
  raw conditional predicates are retained rather than semantically matched.
- Document the IR format, command, primitive seed provenance, assumptions/limitations
  and final verified counts; update canonical handoff/roadmap and finish the delivery report.
- Recommended subsequent increment: bounded pcode exports for missing helper contracts,
  complete ABI arguments and CFG/loop joins, rather than manual packet investigations.

Keep this research-only: no production codec changes, automatic enablement, physical
experiments, IPA, commit or push.
