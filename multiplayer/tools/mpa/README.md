# MPA.2 — Context-aware atlas, replay and optional acquisition

From the repository root, run:

```bash
python3 multiplayer/tools/mpa/run.py
```

Requires Python 3.10+, CMake and a C++17 compiler (`CXX` overrides `c++`). Atlas/replay need no Python packages, external repository imports, game launches or network access. Begins from the verified
`f16c752` checkpoint (or a descendant). Production sources and physical acceptance status
are never modified. Stage4D.1.2 is offline PASS / physical acceptance PENDING.

Outputs are private research artifacts under `multiplayer/local/mpa2/`:

- `atlas.json`: every one of the 38 existing lobby matrix rows, original producer/consumer
  addresses and grammar, cached export references, current codec declarations and documented
  corrections, observed size/subtype variants, routing/state evidence, replay outcomes and unknowns.
- `replay.json`: packet-level classifications, actual codec results, golden comparisons,
  structural groups with every evidence location, capture format/integrity issues and coverage gaps.
- `contexts.json`: evidence-bound recovered/ambiguous/unavailable identity and membership snapshots.
- `provenance.json`: verified checkpoint, source/binary/corpus SHA-256, reference repository HEADs,
  compiler and build fingerprint. DATA.BIN is hashed only, never extracted.
- `SUMMARY.md`: compact counts; `input-cache.json`, `context-cache.json`, `replay-cache.json`, `build/`: reusable caches.

The atlas also preserves raw table rows (including column headers) from all
`multiplayer/analysis/protocol/*.md` and the compatibility/comparison documents. These retain
source path/line numbers; they are not silently interpreted as recovered packet definitions.
The legacy matrix is retained verbatim. Current documentation/codec annotations supersede its
old conclusions; a key occurrence in source alone is not a claim of supported semantics.
Null/empty subtype lists and unresolved fields do not imply absence from the actual game.

## Actual codec, not a parallel implementation

The command builds the unmodified portable `mhnet` static-library target with `BUILD_TESTING=OFF`.
A small stdin/stdout adapter calls `translate_lobby_datagram`, `inspect_lobby_route`,
`preflight_outbound_lobby_route` and `outbound_lobby_eligible` directly. There are no socket calls.
The Python boundary census only locates records/subtypes for reporting. Its result never grants
support. The 16 paired golden fixtures reuse builders from the existing `hall_codec_tests.cpp`;
the whole regression suite is not run by this command.

Classification distinguishes:

- `verified_translation`: actual codec success under the recorded analysis context; paired
  fixtures additionally require byte-exact expected output. This is not physical game acceptance.
- `unsupported`: actual parser/codec unsupported schema outcome.
- `malformed`: actual parser/codec malformed, truncated or over-limit outcome.
- `policy_rejection`: codec succeeds but actual outbound shape/routing policy refuses it.
- `context_rejection`: registry or other contextual validation refuses translation.
- `unreplayed_missing_context`: actual header/layout inspection succeeds; semantic replay is skipped.
- `golden_mismatch`: actual translated bytes differ from supplied expected bytes.

A missing-context inspection does **not** validate embedded fields. Reports label its result
`header_layout_only`, rather than claiming translation or semantic well-formedness.
Historical native capture statuses are retained separately from current replay results.
Capture and fixture coverage are counted separately. Repeated failures are grouped by direction,
family/kind/ID/subtype, lengths/status/repeat, boundary result and codec/policy result. Raw payload
values are not used to multiply structural failure groups; every occurrence retains its location.

## Existing corpus adapters and identity context

Discovery is bounded to `multiplayer/local/`, recognizing the existing `mhnet-pdp-corpus-v1`
`corpus.json`, decoded PSP `decoded.json`, version1 `MHNLCAP1` native captures and recorder `acquisition.json`. It skips build,
Ghidra settings/projects, temporary and host-test output directories and all marked MPA outputs.
It does not scan arbitrary logs, parse PCAP again, import fidelity binaries, or treat test captures
as physical evidence. Use the existing `multiplayer/tools/extract_pdp_corpus.py` for new raw PDP
logs and `local/stage4b48/pcap_decode.py` for that legacy decoded corpus format when appropriate;
this milestone consumes their cached outputs. No new packet-capture workflow is introduced.

Corpus packet SHA-256, complete/truncated flags, recorded lengths and sibling packet bytes are
checked before replay. Native capture headers and record bounds are checked; a damaged tail is
reported and prior complete records retained. Original source hashes embedded in legacy corpus metadata are preserved. Context recovery validates
the archived raw log/PCAP it actually uses; the original_sources_verified field does not claim that
every original source named in the corpus has been independently revalidated.

MPA.2 removes the MPA.1 synthetic local/roster default for captured traffic. It automatically:

- Verifies the archived probe log against its corpus-pinned hash, binds exact packet bytes and
  generation/connection/socket stamps to preceding active peer observations, and recovers both
  reserved local identity and active peers in bulk.
- Verifies the original two-player PCAP hash against PROVENANCE.json and every decoded UDP payload
  and endpoint against its original frame. It follows the observed PRO LOGIN/CONNECT roster and
  CONNECT_BSSID completion on each TCP connection. Disconnects suspend/retire membership. Gaps,
  conflicting retransmission bytes, unsupported control framing or conflicting identity/IP mappings
  fail closed. This context reader handles only the existing fixed PRO control framing; no lobby
  body codec is duplicated. Its fixed sizes/offsets are documented in pro_protocol.cpp/OPCODES.md.
- Preserves ambiguous and unavailable cases, rather than filling identities from payloads or a
  global IP-to-MAC map. There are actual IP/MAC changes in the archived session.
- Inventories existing configuration/fidelity artifacts but leaves them unbound where there is no
  exact historical PID/session/epoch link to the native capture. Matching payload bytes or a nearby
  date cannot establish membership. No synthetic native identity is substituted.

`contexts.json` is the versioned `mhnet-context-v1` manifest, keyed by absolute corpus path,
zero-based record index and exact packet SHA-256. Each entry has `state` (`recovered`, `ambiguous`,
`unavailable`), reason or context, evidence path/hash bindings, and available session fields.
Recovered entries require valid local/source/outer MACs, unique bounded membership including the
source, evidence and a session boundary. Receiver-perspective PSP `outer` names its observed
receiver; it does not assert the sender's original broadcast/fanout intent. Replay uses the codec's
own fresh registry domain per snapshot; original generation/epoch metadata is retained separately.
It does not claim to exercise Adapter anti-replay, UDP permits or receive lifetime enforcement.

To replay an independently reviewed manifest, use:

```bash
python3 multiplayer/tools/mpa/run.py --contexts multiplayer/local/mpa2/contexts.json
```

Legacy MPA.1 corpus-wide dictionaries are rejected. A supplied manifest must bind packet bytes
and evidence file hashes; it is an explicit evidence attestation, not an automatic proof that a
user-authored assertion is historically true. Missing selectors keep automatic recovery results;
ambiguous/unavailable selectors never generate a registry. Moving artifacts requires updating
and reviewing the path bindings. No snapshot is propagated across a join/leave interval by guess.

`replay.json.reconciliation` separates captured observations, exact unique `(encoding direction,
datagram SHA-256)` payloads, repeated observations and synthetic fixtures. All counts reconcile.
`captured_categories` and `context_states` are separate dimensions: a recovered context may still
produce a malformed/unsupported/identity/policy rejection. `failure_scopes` distinguishes full
semantic rejection from header-only findings. `before_after` compares the preserved MPA.1 report
only when the captured multiset is the same; it explicitly labels MPA.1's synthetic context caveat.

`--output multiplayer/local/other-mpa-run` selects another isolated output directory. Output paths
outside `multiplayer/local/`, the local root itself, and unrelated nonempty directories are refused.

## Caching and focused verification

Content hashes are cached against size, nanosecond mtime and ctime. Unchanged binary inputs are
not rehashed. Replay results are content-addressed by exact input bytes, direction, analysis
context, golden bytes and codec/build fingerprint. Unchanged sources reuse helper binaries; no
compiler or Ghidra analysis runs are repeated. Evidence-bound recovered contexts are cached by source/provenance hashes, accepted packet hashes
and recovery code fingerprint. Cached exports/matrices are reparsed cheaply;
no function discovery is executed. Reports have sorted keys/order and no wall-clock timestamps.
Input changes invalidate the relevant hash/replay entries. Remove an output cache to force a
fresh hash/replay if filesystem metadata integrity is in doubt.

Run only the new focused tests after generating reports:

```bash
python3 multiplayer/tools/mpa/test_mpa.py
```

They check matrix accounting, real-codec positive/unsupported/malformed/truncated/policy outcomes,
paired existing fixture consistency, capture integrity rejection and deterministic cached reruns.
Generated test inputs remain under the MPA output. This is separate from MHNet regression suites.

## Optional bounded PPSSPP acquisition

`recorder.py` selectively uses modkit's MIT `ppsspp-debug` AsyncClient APIs (no copied or vendored
implementation). It attaches only to an already running debugger; it never starts PPSSPP or a
multiplayer session. The optional package/dependencies must already be available in the selected
Python environment; no install/fetch is performed by this command.

```bash
python3 multiplayer/tools/mpa/recorder.py --live \
  --output multiplayer/local/acquisition-001/acquisition.json \
  --packets 128 --bytes 65536 --seconds 30
```

Do not execute this during an offline-only task. This milestone ran only mocks and profile
verification, with no debugger connection. Default limits are128 completed packets,64KiB,30s;
hard limits1024 packets/1MiB/60s,512 diagnostic events and16 pending calls. New output only.
Scoped breakpoints are removed and a paused hit resumed on exit. Read errors terminate acquisition
with an incomplete event; API failures/unmatched completions are never serialized as successful
packets. A failed pre-attachment verification produces no recording. Instrumentation pauses can
perturb timing; an API-success record does not prove peer receipt.

The ULUS10391 profile pins the exact local EBOOT.ELF SHA-256 and verifies import NIDs
ABED3790/DFE53E03 at0890E550/0890E560, game JAL+delay slots at088AAFF4/088AAF4C,
completion sites088AAFFC/088AAF54, and the own-MAC getter0889C518 ->09A289BC. It uses PSP
EABI arguments a0-a3,t0-t2, not guessed EU addresses or stack lanes. Before recording, the running
game ID and runtime call/getter bytes must also match. No generic address relocation is attempted.

Outgoing payloads are copied at API entry, then kept only on success at the profiled return.
Receive pointers/capacity are saved at entry and payload/peer/port read only after successful
completion, bounded by that capacity. Pending calls are keyed by the current PSP thread. Other
callers are skipped explicitly. Both directions use PSP wire encoding; direction is not inferred
from byte patterns. Records include socket/thread, API args/result, local/peer identities, payload
hash, direction, port and observed game roster/status.

The game-owned roster is **not** transport membership authority. Acquisition records retain
`context_state=unavailable` until joined with verified PRO/control context or an independently
reviewed context manifest. `acquisition.json` is automatically discovered by atlas/replay. The
recorder supplies API identity/session evidence; it does not fabricate missing transport epochs.

Focused verification:

```bash
python3 multiplayer/tools/mpa/test_mpa.py
python3 multiplayer/tools/mpa/test_context.py
```

No third-party implementation is copied. External repositories remain unchanged. No complete
DATA.BIN extraction, new packet support, production behavior changes or physical acceptance claims.
Next milestone: capture native-side identity/roster/epoch metadata atomically beside existing
capture records, and correlate PRO transport transitions with the optional PSP acquisition file.
That is the specific missing evidence for native semantic replay; unrelated captures should not
be joined merely because identities, dates or payload bytes happen to match.

MPA.5R.3 optionally adds private executable PSP references with `--reference-corpus PATH`.
These are reported separately from captured traffic and the original synthetic fixtures; only
explicit synthetic envelopes enter codec replay. See [reference generation](../mpa5r/README.md)
for the local command, integrity checks and limits. No production codec behavior changes.
