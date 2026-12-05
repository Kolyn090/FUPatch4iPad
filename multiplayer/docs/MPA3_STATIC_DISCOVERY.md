# MPA.3 — Automated overlay indexing and packet discovery

Completed offline tooling; production networking and codec support are unchanged.
Stage4D.1.2 remains **offline PASS / physical acceptance PENDING**.

From the repository root:

```bash
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa3/discover.py all
```

[Usage, scope, caches and licensing](../tools/mpa3/README.md).
[Working dependency setup](../tools/mpa3/DEPENDENCIES.md).
All generated research evidence is under `multiplayer/local/mpa3/` and remains excluded
from source checkpoints. The prepared Python3.13 venv imports ModKit successfully;
its pinned dependency inventory and installed package list were refreshed.

## Results

| Measure | Result |
| --- | --- |
| Existing executable overlays reused | 298; no repeated extraction |
| PSP modules indexed | 299 including EBOOT |
| PSP function candidates / direct references | 14,306 / 95,323 |
| PSP functions receiving deeper seeded analysis | 139 |
| Native function boundaries / byte-checked direct references | 16,085 / 86,277 |
| Cached native branches rejected against executable bytes | 0 |
| Native function exports reused / newly exported | 93 / 113 |
| Receive matrix entries revalidated | 76: all38 rows on both platforms |
| Distinct packet IDs indexed | 32; no new outer ID beyond the matrix |
| Ordinary producer rows recovered | 34/38 on each platform |
| Additional producer locations for existing IDs | 5: four native, one PSP |
| Candidate X subtype values | 23:0–19,21–23; no20 retained |
| Current production X type allowlist | 10,14,15, with all existing shape/state/identity gates |

The five additional indexed locations are native `10000D05C` (6402), `10000F94C`
(6201), `1000101E8` (6701), `1000125AC` (6601), and PSP `088B099C` (6402).
They are candidates relative to the matrix's producer address lists, not new packet
schemas or newly enabled support. Exact call sites, source lines, module hashes and
confidence are retained in `discovery.json`, `CANDIDATES.md` and the per-platform indexes.

PSP X candidates cover0–18; native candidates cover0–19,21–23. Counts combine explicit
outer dispatch cases and resolved producer arguments, without multiplying possible
carriers. Some values occur only in producer references and are not proven consumer support.

`atlas.json` retains every MPA.2 row, grammar, routing/state annotation and existing codec
evidence unchanged. New producer/caller/consumer and subtype evidence is stored separately
under `automated_discovery`. Matrix row identity includes kind;38 rows represent32 IDs.

## Verification and uncertainty

Eight focused offline tooling checks PASS, including actual ModKit analysis of a
synthetic JAL delay-slot argument, binary dispatch/matrix agreement and mismatch
rejection, corrected native boundaries, report preservation and warm-run determinism.
Export parsing also excludes function declarations and nested unrelated switch labels.
The full warm command produced byte-identical reports while a guard prohibited
extraction, ModKit re-analysis and Ghidra execution. Analysis cache files were unchanged.
See `verification.json` and `verification.log`. Existing production codec fixture/replay
results from MPA.2 were reused; no production suites or IPA builds were repeated.

Ordinary producers for rows9/11/25/33 remain unresolved. Ten historical exports conflict
with current prepared function boundaries; they are retained but excluded from discovery
counts. Ten X producer observations have unresolved subtype arguments. Seventy new
native decompilations contain warnings; matching call bytes do not verify their inferred
data flow or body layout. These90 observations are categorized with evidence locations.
Another677 unrelated pcode calls lack matching cached direct branches and are counted
separately, not presented as unresolved packet schemas. Generic switch candidates and
default/hole table slots do not establish nested message semantics.

The scope is seeded discovery across all recovered executable modules, with deeper
analysis bounded to known multiplayer neighborhoods and one caller hop. It is not a
complete game protocol survey. The native project is read-only; prepared function-bound
corrections are applied only in memory. ModKit supplies the MIPS analyzer and the external
FreedomUniteRecomp command supplies extraction; neither is reimplemented here.

Next milestone: cached structural signatures for already indexed serializer/decoder
neighborhoods, grouped by read/write widths, constant lengths and identity operations.
Correlate those candidates with the existing context-aware production-codec replay before
proposing support. No new physical acquisition is required to generate this index again.

No new codec, opaque forwarding, gameplay transport, live experiment, IPA, commit or push.
