# MPA.4 — Automated cross-ISA serialization comparison

Research tooling complete; production behavior and codec eligibility are unchanged.
Stage4D.1.2 physical acceptance remains **PENDING**.

```bash
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa4/compare.py
```

[Usage, IR format, provenance and limits](../tools/mpa4/README.md).
Generated reports and preserved checkpoint: `multiplayer/local/mpa4/`.

Four exact-operand reference probes PASS: identity8→16 bytes, matching descriptor
container grammar, minidata length-source relocation A0→BA, and X10's14 versus16
written bytes in a16-byte slot. Unwritten bytes are not assumed safe padding.

The preserved batch contains166 normalized functions and108 comparisons:85 mapped
function pairs and23 candidate X subtypes. All38 matrix rows are attempted; zero
whole rows are fully resolved. Confidence totals reconcile as3 validated reference
fragments +12 candidate comparisons +93 partial/unresolved comparisons. Only the
known descriptor reference is validated equivalence;9 other equivalent fragments
remain candidates. No new packet support or semantic equivalence is implied.

Ten focused tests PASS, including conservative widths/values and numeric conversions,
conditional cursor isolation, memory fills, CONCAT subpieces, nested arguments, source
locations and byte-deterministic warm execution with normalization/external commands
prohibited. Cold/warm unresolved-report ordering was corrected. Native JSONL locations
retain the physical record line separately from the C statement line. Cache identity
includes atlas/mappings and corrected catalog bindings. Existing analysis, overlays,
production codec verification and historical comparisons were reused and preserved.

Exact classifications, source evidence and confidence are in `comparisons.json`;
`normalized.json` defines the operation data, `atlas.json` adds a comparison index,
and `unresolved.json` preserves the missing operations/contracts. Repeated-field counts
and control-flow joins stay unresolved rather than receiving guessed semantics.

Next: bounded pcode exports for the already identified missing helper contracts and
complete call arguments, then explicit CFG/loop joins. No broad packet investigation,
new extraction, physical experiment, IPA, production change, commit or push was performed.
