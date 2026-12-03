# Stage 4C.3C.2 — Accepted Receive Fidelity Diagnostic

## Final physical acceptance

**PASS.** The [final independent physical acceptance](STAGE4C3C_PHYSICAL_ACCEPTANCE.md)
closes the original receive-fidelity blocker. Another physical experiment is unnecessary for
Stage 4C.3C. The natural 0x6101 observation validates full actual caller bytes, returned length,
alias, port and original ticket/token/pop correlation, with consistent accounting and graceful
settlement. Binary acquisition completed 90 ms after activation; the distinct sampled
readiness-to-file-completion log interval is 71.172 ms. Non-blocking provenance, registry-mapping,
wire-capture and representative-coverage limitations remain in the linked record.
Stage 4C.3D is ready for separately authorized architecture planning. Bidirectional lobby
transport remains unimplemented. Earlier pending-physical statements below are historical.

## Disposition and checkpoint

**Diagnostic source acceptance: PASS.** The operator reports the independent M1 closure
review accepted `4C.3C-fidelity-1`: Critical 0, High 0, Medium 0, Low 0. The 24-file
implementation is preserved without further source or test changes on parent
`bbedf711b956b1ac503fbd959b017b0496aaed1d`.

| Acceptance boundary | Status |
|---|---|
| Receive-only offline implementation | Accepted at the parent checkpoint |
| Fidelity diagnostic source, including M1 correction | Independently accepted |
| Supplemental physical fidelity observation | Independently accepted; full default-mode checker PASS |
| Final Stage 4C.3C physical acceptance | **PASS**; original blocker closed, no further physical run required |

Earlier WIP, review-pending and loopback-blocker statements in linked historical records
remain historical. This checkpoint authorizes no transmission, gameplay or Stage 4C.3D work.

## Outstanding physical evidence

[Architecture §9.8](STAGE4C3A_NATIVE_LOBBY_UDP_ARCHITECTURE.md#98-receive-only-stage-4c3c-criteria-and-handshake-caveat)
requires correct bytes, returned length, sender alias, port and accounting through native
`receiveUDP`. The December 2 physical run established inbound delivery, receive accounting,
receive-only isolation, synchronization and graceful settlement. The original installed
IPA logged counters, while `lobby_capture` recorded outbound native/translated PSP bytes;
neither exposed actual inbound caller outputs. Offline ABI tests do not replace this physical
fidelity requirement. The original native capture has 1,194 lines.

The independently verified 223 sender submissions and 215 native deliveries remain accepted.
Subtracting six barrier discards leaves an unresolved, non-blocking difference of two: those
discards cover both endpoints, and sender submissions and consumed lobby outcomes have
different scopes. No packet-loss conclusion or perfect cross-device conservation requirement
is introduced. Hunter visibility and gameplay are not acceptance conditions for this stage.

## Configuration and architecture

The schema-1 optional Boolean `lobby_receive_fidelity` defaults to false; wrong types and
duplicate keys are rejected by the existing strict configuration parser. It activates only
with effective `receive_only` and available diagnostics, never changing effective transport
mode. Ordinary `lobby_capture` remains independent; the proposed supplemental run keeps it
false and `lnprobe` absent.

- `Session::receive_lobby` optionally snapshots original PSP bytes before replacement,
  successful runtime translation, source MAC/ports, membership generation and active registry
  identities. IPv4 values are explicitly registry mappings, not raw socket-address captures.
- The owner carries that same successful, locally routed observation to Adapter admission.
- Admission selects one candidate into a previously empty native queue and registers its
  frozen PeerTicket, ReceiveToken and queue-counter baselines while holding Adapter state.
- Delivery requires the exact next pop, unchanged eviction/flush counters, matching original
  ticket/context and all existing caller-copy eligibility checks. Identical payloads are not
  used as identity. First eviction, flush or invalidation loses the proof; forbidden counter
  maxima are refused. Production mutations use Adapter synchronization; standalone direct
  queue fixtures are not a production bypass. Queue layout is unchanged.
- `h_receiveUDP` saves the actual return integer and reads the actual caller payload, all 16
  sender bytes, returned port and maxLength before returning the same integer. It does not
  regenerate outputs from expected metadata. Invalid/empty calls cause no diagnostic output
  reads; overlap, unsafe ranges or incomplete readback become inconclusive. Port observation
  uses an untyped byte view; the original typed-store ABI remains unchanged.

There is one candidate per launch, no replacement/rearming, and a 30-second acquisition window
started inside the first activation acknowledgement transaction. States progress from waiting
through armed/candidate/claimed/complete to writing/written; acquisition and correlation
failures are inconclusive, and storage failures are write-failed. Each payload is capped at
8,192 bytes. Bounded copies add observation overhead; identical timing is not claimed.

## Ownership, publication and storage

Evidence uses owned preallocated byte arrays. No borrowed caller, Session or queue pointer
outlives its valid scope. The selected hook owns output completion; release/acquire publication
hands immutable evidence to one asynchronous writer. Runtime storage is process-lifetime.
Closure/timeout never recycles claimed or completed storage; completed evidence retains its
original delivery context. Networking settlement never waits for diagnostic shutdown.

File operations and writer work occur outside Adapter, queue, lifecycle and networking locks.
Files are created exclusively under `Documents/MHNetCaptureFidelity/` as
`mhnet-rxfidelity-<UTC>-<pid>.bin`, maximum 32 KiB, with an eight-file refusal limit and no
automatic deletion. New directory/file modes are 0700/0600; existing directories are not
chmodded. Scanning and write attempts are bounded. Write failure attempts truncation and
marks evidence unavailable; an ambiguous close is not retried. Process interruption can
leave incomplete evidence, which cannot count as success. Payloads remain private binary
capture data, outside ordinary numeric logs and Git.

## Evidence format and offline comparison

Format version 1 uses magic `MHNRXF01`, a 320-byte little-endian header, and original,
runtime-translated and actual caller payloads. Metadata includes source/registry identities,
ports, timestamps, actual return/capacity, admission and delivery tickets/contexts and queue
counters. Exact lengths, bounds, reserved fields and an integrity checksum are validated;
the checksum is not an authenticity attestation. Malformed, incomplete and oversized files
are rejected.

The CMake target `mhnet_receive_fidelity_check` reads evidence without writing it or opening
network sockets:

```sh
<build-dir>/mhnet_receive_fidelity_check <evidence.bin>
```

It reconstructs the recorded active registry, runs the accepted PSP-to-native codec and
routing checks, and compares runtime translation and actual payload/length/alias/port with
the accepted ABI. Default full-evidence mode requires the complete payload. The optional
`--allow-truncated` mode supports a separate ABI comparison and is not the physical-acceptance
control. Actual output mutation, duplicate payload correlation, closure/publication races,
invalid arguments, overlap, alignment, timeout, eviction/flush and storage failures have
focused regression coverage.

## Verification and independent review

No verification matrix was repeated for this documentation checkpoint. Results below are
retained implementation evidence, not new executions or a physical result.

| Initial affected verification | Normal | ASan/UBSan | TSan |
|---|---:|---:|---:|
| Portable coverage across eight affected suites | 9,083 passed | 9,083 passed | 9,083 passed |
| Native-hook suite | 1,420 passed | 1,420 passed | 1,420 passed |
| Existing native-host real-loopback fixture | SKIPPED, EPERM | SKIPPED, EPERM | SKIPPED, EPERM |

Executed checks passed. Final compiler warnings and sanitizer findings were zero. The
intermediate diagnostic port-read alignment finding was corrected before final verification.
Production arm64 hook/fidelity syntax checks passed with `-Werror`, without an iOS artifact.
Previously accepted real-loopback evidence remains applicable according to independent review;
the skipped native-host fixture is not represented as passed.

The initial independent source review accepted candidate correlation, actual caller-output
observation, pointer safety, publication/writer lifetime and transport/lifecycle preservation,
but returned BLOCKED with one Medium finding (M1), zero Critical/High/Low findings.

**M1:** idempotent registry `connect` could conceal duplicate recorded slots and mismatched
roster cardinality; matching maximum eviction/flush baselines were also incorrectly accepted.
Only the comparator and directly affected tests changed: duplicate recorded MACs/IP mappings
are refused, actual reconstructed cardinality and identities are checked, and all three
selection-counter maximum guards mirror the recorder. Registry registration semantics,
evidence format/version and all live receive behavior remain unchanged.

| Final M1-focused verification | Normal | ASan/UBSan | TSan |
|---|---:|---:|---:|
| Fidelity suite, including encoded-fixture checks | 1,613 passed | 1,613 passed | 1,613 passed |
| Standalone default-mode valid records | 6 accepted | 6 accepted | 6 accepted |
| Standalone checksummed malformed records | 11 semantically rejected | 11 semantically rejected | 11 semantically rejected |

Every fixture passes structural/checksum decoding before semantic comparison. Controls cover
supported roster sizes 2–4 and counter boundaries below forbidden maxima. Negative cases cover
duplicate/inconsistent identities, roster cardinality, MAC collisions and maximum counters.
Focused M1 failures/skips/compiler warnings/sanitizer findings: **0** in every configuration.
The 1,613 fidelity checks supersede that suite's earlier 1,500 checks; do not add both counts
or sum overlapping runs as unique coverage. Standalone outcomes are separate executions of
those fixtures, not additional unique scenarios.

The operator reports final independent M1 closure **PASS**, all severities zero, with only the
two intended correction files changed and the other 22 reviewed files preserved. Accepted
source preserves receive-only enforcement, accounting, lifetime synchronization, barriers,
lock order, failure settlement, LAN policy, gameplay isolation, selector ABI, queue layout and
all 42 production patches. Final physical acceptance remains pending an unambiguously paired
natural supported PSP datagram and actual native caller outputs in an active lifetime.
Independent acceptance of this future physical evidence is still required. No new artifact,
installation, physical run, evidence archival or Stage 4C.3D implementation accompanies this
source checkpoint.

## Reviewed source inventory and SHA-256

The table records current source bytes preserved for this checkpoint. Twenty-two files match
the retained pre-M1 implementation hash manifest; the two intended M1 differences are the
comparator and fidelity tests. A separate final independent-review hash manifest was not
available locally; acceptance of the final two files is the operator-reported closure PASS,
not a claim that these newly recorded hashes were supplied by the reviewer.

| File (relative to multiplayer/) | SHA-256 |
|---|---|
| [mhnet/CMakeLists.txt](../mhnet/CMakeLists.txt) | `18a098bd1f8451ed094ed6301c7eaf4da9c5762ec6d9a9e30cca8d90cf192f87` |
| [mhnet/include/mhnet/lobby_receive_evidence.hpp](../mhnet/include/mhnet/lobby_receive_evidence.hpp) | `ce848b6d87ab77b020b522d09f1a20ed9c0b6f2e9984b8615aab086bd75544c4` |
| [mhnet/include/mhnet/native_adapter.hpp](../mhnet/include/mhnet/native_adapter.hpp) | `b4529f175687caae939cac7082e2c73d5fe2a9511273c043fbf5d03270dde2f1` |
| [mhnet/include/mhnet/native_config.hpp](../mhnet/include/mhnet/native_config.hpp) | `f1edfc0f2bdba6bbcd42aaf5de3e1fb1e845b0f48cafc11e08c0178339b29ebf` |
| [mhnet/include/mhnet/native_owner.hpp](../mhnet/include/mhnet/native_owner.hpp) | `70b19aa42cbdaee47a96370cc83fdca51c2bbe31b2203f40e5c9434d232a26b0` |
| [mhnet/include/mhnet/native_receive_fidelity.hpp](../mhnet/include/mhnet/native_receive_fidelity.hpp) | `27f6ba1cd54c2ba9e367f72d20ee0f2ecaf393298e748a20a642a4216bf706f3` |
| [mhnet/include/mhnet/pdp_socket.hpp](../mhnet/include/mhnet/pdp_socket.hpp) | `1361dcfc9bf07a4f0d937d1c2409a0e8e26b289d2721fd8c6db976598f189a35` |
| [mhnet/include/mhnet/registry.hpp](../mhnet/include/mhnet/registry.hpp) | `413138ce3d4f4b13c31b14db57557bebfbd5983875ff8713dc7e375ad0ca00e2` |
| [mhnet/include/mhnet/session.hpp](../mhnet/include/mhnet/session.hpp) | `75069258ea1cfccbd630334f204a2ecc9120dac2bdb151ae12569e6ebf438a11` |
| [mhnet/src/native_adapter.cpp](../mhnet/src/native_adapter.cpp) | `d6d09274bb1518d437a09bd988b54143f3e727b31bba4f5f94cf824757c36c93` |
| [mhnet/src/native_config.cpp](../mhnet/src/native_config.cpp) | `bd74ad81dcd466d529ffe9bf524b4e0c299f8c942271a2eaefc5a931bda893b6` |
| [mhnet/src/native_owner.cpp](../mhnet/src/native_owner.cpp) | `f0b6611ceae47775e1dd29466e9cd8a14c3d70469fac2daa3182d9cc2ce6f9f7` |
| [mhnet/src/native_receive_fidelity.cpp](../mhnet/src/native_receive_fidelity.cpp) | `e8fb30ab732aca08541e71f65373243b8eed406db8e5e88db031daddc86c0556` |
| [mhnet/src/pdp_socket.cpp](../mhnet/src/pdp_socket.cpp) | `1ab7ac30fcdcc8bd57bafe884a2e6d72235b7378bd16790517ef209ef0745843` |
| [mhnet/src/registry.cpp](../mhnet/src/registry.cpp) | `3bed5defe9d78fd295ce34badc36d8ea22980efa22e007a6d021880949b8da23` |
| [mhnet/src/session.cpp](../mhnet/src/session.cpp) | `a422a62ea13229a980e9df6600cbd9bb91eb9fe77977e6e4bd73251b6944534a` |
| [mhnet/tests/native_config_tests.cpp](../mhnet/tests/native_config_tests.cpp) | `f5a1f0e76802f3b33774b3ab94a737ad3aed5d9698344d7d84e5d8aec562c250` |
| [mhnet/tests/native_receive_fidelity_tests.cpp](../mhnet/tests/native_receive_fidelity_tests.cpp) | `e0068b4fbe1c8e712d10374eb063da716f0a07ad3681c1f6853a343bdc5bee50` |
| [mhnet/tests/registry_tests.cpp](../mhnet/tests/registry_tests.cpp) | `bbc1f0cabd0f5139bec14554f95d298d30b31748a5734948adcbfae6780398b8` |
| [mhnet/tests/session_tests.cpp](../mhnet/tests/session_tests.cpp) | `a8e5b0ed883a8fe6a56f1bd19fe1f197f063895e51958f46f578392705185c10` |
| [mhnet/tools/receive_fidelity_check.cpp](../mhnet/tools/receive_fidelity_check.cpp) | `63edf81d4c5c3c5fccc51a7ac085b7513aa1b7cfea3b13c8524f3aebd4ceadc6` |
| [native/mhnet/mhnet_native.mm](../native/mhnet/mhnet_native.mm) | `3ec7dd6d525ed75610794618b8b466634fbd572def6c915c3fd13014631fb7b7` |
| [native/mhnet/mhnet_native_testing.h](../native/mhnet/mhnet_native_testing.h) | `d04a02b0859b19200c20fbd351ba1015a5f7ade03efca78074f7d9138baf36c2` |
| [native/mhnet/test/native_host_test.mm](../native/mhnet/test/native_host_test.mm) | `b181d8bc88fc5bd0b1347d0a6383d265f9c110d09966b0dd595aa7b2896de0bb` |
