# MPA.3 — Overlay indexing and seeded packet discovery

Run from the FUPatch4iPad repository root, using the prepared Python environment:

```bash
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa3/discover.py all
```

This is the repeatable local command for overlay indexing, PSP/native discovery,
atlas extension and coverage reports. No AI involvement, game launch or network
connection is required. [Dependency setup](DEPENDENCIES.md) includes the working
venv activation and copied-license corrections. `MPA_PYTHON` and `MODKIT_ROOT`
override the interpreter and ModKit source root.

Separate entry points:

```bash
# Recover executable overlays only if the extraction cache is absent; otherwise index it.
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa3/discover.py extract
# Discover with the same extraction/index cache and analysis caches.
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa3/discover.py discover
# Focused tooling checks, including a warm-run test that forbids re-analysis.
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa3/test_discovery.py
```

All generated files stay under `multiplayer/local/mpa3/`. The default existing298
overlays are reused. A missing cache invokes FreedomUniteRecomp's external
`tools/re/databin.py ... overlays ...` command, which probes file headers and extracts
MWo3 code modules only. The ULUS10391 EBOOT and DATA.BIN hashes are pinned; other
regional profiles fail explicitly. Native executable identity is pinned separately.
A partial extraction or conflicting filename alias fails without overwriting it.

## Analysis and caches

- `mips_backend.py` delegates instruction decoding, function discovery, references,
  constants and switch tables to ModKit's MIT `mhfu.mips.Code`, `Overlay`, `Eboot`
  and `Space`. It contains no replacement MIPS decoder or constant tracker.
- All299 PSP modules (EBOOT plus298 overlays) receive function/direct-call indexing.
  Deeper constant/indirect-call/switch analysis is restricted to functions referencing
  the established constructors, consumers or shared builders, plus one caller hop.
  Each overlay is a separate address space with the resident EBOOT; equal addresses
  in different modules are never merged into one executable identity.
- Saved Ghidra C exports are parsed in bulk. Function signatures are excluded from
  call counts. Explicit outer `sendBinary` cases are distinguished from generic
  switches and ModKit jump-table slots, which can include default/hole aliases.
- Native function starts use saved Mach-O metadata plus the existing explicit
  Stage4D.1 function-bound corrections. Conflicting historical exports are retained
  as unresolved evidence and excluded from discovery counts.
- The complete saved native disassembly supplies direct references. Each indexed
  branch is checked against the current executable bytes. This is validation of
  cached disassembly, not another ARM64 analyzer. Existing project instruction xrefs
  were sparse; these cached references supply the missing discovery worklist.
- `AtlasExport.java` runs once for uncached native inputs with `-readOnly -noanalysis`.
  It reuses cached function exports and decompiles only previously unexported caller
  functions, recording constant pcode arguments. Prepared body corrections are applied
  in memory and discarded. Ghidra warnings remain visible, not semantic proof.
- Fixed, previously verified receive tables are reread from both executables. All76
  entries must agree with the38-row matrix. This validates the seed tables; it does
  not search arbitrary data for packet-shaped integers.

Source/binary SHA-256, reference repository HEADs, dependency versions and cache bindings
are recorded. File hashes reuse size/mtime/ctime stamps. ModKit module caches include
module/EBOOT hashes, analyzer source/version and seed identities. Native caches include
the executable, metadata, corrected bounds, worklist, exporter, Ghidra utility/JDK and
read-only project database hashes. Parser format versions are part of cached export
and assembly keys; increment them when changing those parser semantics.

The MIPS adapter was split out after its first pass. `backend-refactor.json` records
the identical function-source hash and checked input bindings used to retain all299
existing analysis results without running them again. Old cache artifacts remain intact.

## Outputs and interpretation

| File | Contents |
| --- | --- |
| `overlays.json` | TOC index, US slot/load/text/data/BSS, constructors, module name, SHA-256 and external extractor provenance |
| `psp-index.json`, `mips-cache/` | Per-module functions, direct references, seeded constants, indirect calls, switches and LUI/low pairs |
| `native-references.json` | Byte-checked cached branch references and bounded native worklist |
| `native-index.json`, `native-cache/` | Project export provenance, corrected bounds, reused/new functions, pcode constants and raw decompiler diagnostics |
| `dispatch.json` | Binary-revalidated receive table entries on both platforms |
| `atlas.json` | Unmodified MPA.2 verified/legacy rows and annotations, plus separate `automated_discovery` candidates |
| `discovery.json` | Candidate producers/callers/consumers, IDs/kinds/subtypes, module provenance, sites, evidence confidence and unresolved items |
| `coverage.json`, `CANDIDATES.md`, `SUMMARY.md` | Exact counts,38-row coverage, additional producer locations and unresolved-schema groups |
| `provenance.json`, `input-cache.json` | Input hashes and reusable hashing metadata |

The matrix has38 rows but32 unique IDs because kind distinguishes several rows.
Counts of subtype values do not multiply the two possible X carriers. A caller of
the shared X writer does not by itself establish which carrier or destination it uses.
Packet IDs are derived from validated tables/constant builder selectors, never from
unrelated immediate constants. Candidate observations can repeat across saved exports;
the report also counts unique locations with overlay provenance retained.

Current codec annotations and routing/state requirements come from the existing MPA.2
atlas. The production X type allowlist is reported separately (10,14,15); its identity,
carrier, length and policy gates still apply. No candidate is promoted to a verified
translation. Existing MPA.2 supported-fixture/replay results are reused, not rebuilt.

## Limits and next milestone

This is seeded, bounded discovery, not a whole-game protocol inventory. The fixed
receive-table span is38 known entries. Generic switches remain uninterpreted, heuristic
function boundaries can be imperfect, indirect function-pointer targets can remain unknown,
and Ghidra warnings or historical export conflicts require review before any codec work.
Ordinary producers for rows9/11/25/33 remain unresolved. No new outer packet ID was established.
No field layouts, route authority, participant semantics or gameplay compatibility are
inferred from matching numeric subtypes.

The next small automation milestone is a cached structural-signature pass over the
already indexed builder/decoder neighborhoods: collect ordered read/write widths,
constant lengths and nested identity operations, then group PSP/native candidates
by signature. Keep unknown control/data-flow explicit and use the production corpus
replayer to validate candidate schemas. That would prioritize future work without
adding codecs or requesting repeated physical experiments.

## Source and licensing boundaries

FreedomUniteRecomp's GPLv3 extraction utility executes as a separate external command;
its implementation is not copied into this repository. ModKit's reused analysis,
memory and debugger packages are MIT; their original license files accompany the
isolated installed copies. GPL format/recompiler/GUI packages are not imported.
Ghidra and local proprietary game evidence remain external/private inputs. Nothing
here grants redistribution rights to decrypted overlays/executables. Generated
artifacts and dependency packages remain ignored local research data.

Production MHNet files are unchanged. Stage4D.1.2 remains offline PASS / physical
acceptance PENDING. No IPA, live capture, physical experiment, commit or push accompanies MPA.3.
