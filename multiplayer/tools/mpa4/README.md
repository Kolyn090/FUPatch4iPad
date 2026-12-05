# MPA.4 — Cached cross-ISA serialization comparison

From the FUPatch4iPad repository root:

```bash
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa4/compare.py
```

Focused verification:

```bash
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa4/test_compare.py
```

The existing MPA.3 Python environment is sufficient. The command reads cached Ghidra C,
the serializer atlas, verified mappings and corrected function bounds. It does not run
an extractor, disassembler, Ghidra, ModKit instruction analysis, codec build or network
acquisition. The 298-overlay inventory and module provenance are reused from MPA.3;
MPA.4 does not claim to recover operations for overlays lacking cached C exports.

All generated files remain under `multiplayer/local/mpa4/`; `--out` permits another
directory beneath `multiplayer/local/`. Existing normalization caches are retained.
`checkpoint-before-resume/` preserves the paused166-function/108-comparison snapshot.

## Method and verified results

1. Select existing exports, preferring corrected, bounded functions over conflicting
   historical fragments. Keep unresolved overlay identities explicit.
2. Normalize a restricted cached-C subset into operations, symbolic addresses, reads,
   values and caller/callee scopes. This is a postprocessor, not a replacement MIPS or
   ARM64 analyzer. Unknown syntax/widths/values remain unresolved.
3. Validate exact recovered operands against existing known schemas before batching.
4. Compare operations and their relationships, rather than instruction similarity or
   total size. Preserve all existing codec and routing annotations separately.

Four reference checks PASS:

| Reference | Recovered from cached code |
| --- | --- |
| Identity container | BE16 prefix and copied identity8 PSP versus16 native |
| Descriptor container | Matching BE16 prefix + variable copy; length source at object+18 |
| Minidata container | Length-source relocation from object+160 (`A0`) to+186 (`BA`) |
| X type10 | 14 PSP written bytes versus16 native, in a16-byte payload slot |

The type10 difference is classified as candidate padding/alignment evidence. Unwritten
bytes are residue or preserved storage, not assumed zero or safe to forward. The
primitive ABI seeds and correspondence addresses are in `normalize.PAIRS`; their
existing sources are `LOBBY_TRANSLATION.md`, `LOBBY_MESSAGE_MATRIX.md` and
`STAGE4B_LOBBY_SCHEMAS.md`. Recovered lengths, offsets and copy ranges come from the
exports, not from the expected calibration values.

Current batch:166 normalized functions,85 mapped function pairs and23 X subtype
pairs,108 comparisons total. All38 matrix rows are attempted; no whole matrix row
is fully resolved. Confidence counts:3 validated reference fragments,12 candidate
structural comparisons and93 partial/unresolved comparisons. Ten comparisons have
an equivalence classification: the known descriptor reference plus9 candidate
fragments. This is not ten newly verified packet schemas. The fourth calibration
checks the selected X10 fragment separately from its candidate batch entry.

Ten focused MPA.4 tests PASS. They cover reference operands, equal-size unequal layouts,
byte order, unknown values/widths, float/bool conversions, conditional cursor invalidation,
memory fills, preserved CONCAT subpieces, nested argument scopes, exact text/JSONL
locations, atlas preservation and deterministic cache reuse. The warm test prohibits
normalization and external commands, checks byte-identical reports and unchanged cache
files. No production regression suites were rerun.

## Normalized representation: `mhnet-serialization-ir-v1`

`normalized.json` stores function summaries and X payload fragments. A function has
`function`, `platform`, `role`, `module_provenance`, `evidence`, `operations`, `reads`,
`unresolved`, `complete` and `scope`. `complete` means only that the supported parser
subset produced no unresolved observation; it does not prove game compatibility.

| Operation | Principal fields |
| --- | --- |
| `scalar_read` | address expression, width in bytes, target-memory byte order, evidence |
| `scalar_write` | wire/stack/memory space, offset, width, byte order, value expression |
| `copy` | destination space/offset, source expression, constant or symbolic length |
| Length prefix | `scalar_write` with `semantic=length_prefix`, linked by its value to the following copy length |
| Identity container | Scoped nested role `I`; observed prefix and copy operations retain actual widths |
| `nested_serializer_call` | role, function, caller arguments, child operations and unresolved observations |
| `conditional` | original predicate and evidence; following operations retain lexical conditions |
| `repeat` | original predicate, unresolved count and evidence; no invented loop bounds |
| `memory_fill` | destination, length, arguments and an unresolved alias/serialization warning |
| `unresolved_call` | function/arguments and evidence; missing ABI arguments are never supplied |

Expressions are tagged JSON arrays, for example `["arg",1]`, `["const",18]`,
`["add",["arg",1],["const",18]]`, or
`["load",["add",["arg",1],["const",18]],2,"little"]`.
`builder` and `stack` identify logical address spaces. `cast`, `slice`, `concat`,
arithmetic, unknown values and symbolic cursors retain relationships without requiring
semantic field names. Nested children keep their own formal parameter scope; caller
arguments are recorded separately and are not silently substituted or equated.

Adjacent, nonoverlapping writes can be coalesced when their source bytes/encoding are
demonstrated and their conditional contexts match. This removes incidental ISA store
packing. Integer narrowing is used as a byte-copy observation only in the restricted
little-endian stack fragment; float/bool conversions remain unresolved. Valid bounded
lengths and the existing nonoverlapping-copy contract are assumptions, not newly proved
runtime safety. Conditional cursor positions are invalidated rather than carried across
unresolved control-flow joins.

Text evidence records the exact source line, function and statement. JSONL evidence keeps
the physical record `line` and a separate one-based `c_line` inside its decoded C string.
All inputs are hashed. Cache identity includes normalizer source, mappings/atlas, native
index, selected export hashes and catalog evidence/boundary bindings. Do not edit a source
artifact in place expecting its previous cached comparison to remain authoritative.

## Outputs and limits

- `comparisons.json`: classifications, operations, mappings, confidence and evidence.
- `atlas.json`: MPA.3 findings retained unchanged, plus `cross_isa_serialization` references
  and a matrix-row comparison index. Production eligibility is unchanged.
- `coverage.json`, `SUMMARY.md`: reconciled totals and subtype results. Classifications
  overlap, while confidence counts partition the108 comparisons.
- `unresolved.json`, `UNRESOLVED.md`: categorized observations and exact evidence locations.
- `validation.json`, `verification.json`, `verification.log`: reference probes and focused tests.
- `provenance.json`, `input-cache.json`, `cache/`: source/input bindings and reusable results.

The comparison categories are structural equivalence, field relocation, width difference,
identity representation difference, padding/alignment difference, additional/omitted fields,
conditional/variable-length difference and unresolved. A reference match validates only
the named fragment. Candidate similarity never grants body, route, identity, membership
or gameplay compatibility. Empty/missing evidence and equal size alone cannot establish
equivalence. Memory reads in argument expressions are retained; unbound values and
unknown return expressions cannot become positive equivalence through assignment-form calls.

The remaining bottlenecks are missing helper contracts/arguments and unresolved CFG/loop
joins, not a need to re-extract overlays. The next useful increment is a bounded pcode
export for those already identified gaps, retaining ModKit/Ghidra as instruction analyzers
and validating against the existing context-aware production-codec corpus replayer.
No new reference investigation or physical capture is needed to reproduce MPA.4.

No third-party implementation was copied, external repository edited, or production codec
changed. Stage4D.1.2 remains offline PASS / physical acceptance PENDING. No IPA, physical
experiment, commit or push accompanies this increment.
