# Stage 4C.3D — Bidirectional lobby UDP

**Status: implementation awaiting consolidated independent review.** Base branch
`experimental/ppsspp-multiplayer`, clean HEAD `2ccf0ac6d32a90fee128e2718ba368fceacda3de`.
The task authorizes implementation and affected offline verification only. No live PRO server,
PPSSPP, device, IPA preparation or installation is part of this work. Stage 4C.3C remains
[physically accepted](STAGE4C3C_PHYSICAL_ACCEPTANCE.md); no physical bidirectional acceptance
or game-level interoperability is claimed.

## Checkpoints and configuration

1. Atomic Adapter admission copies payload and bounded native generation/UDP epoch/roster
   revision, original directed ticket or frozen broadcast tickets, core generation/routing
   revision, exact peer IPv4 endpoints and socket resource incarnation into the 32-entry FIFO.
   Eligibility is separate from codec support in `native_lobby.cpp`.
2. `SendPermit` binds one pending operation, original stamp/ticket, exact destination/resource
   and an immutable copy of its translated bytes. Bridge submission and native socket policy
   independently enforce permission. Initial checkpoint verification passed seven existing
   affected suites and then 847 new native-send checks before runtime activation was added.
3. The native runtime enables explicit `bidirectional` after the existing diagnostics/queue
   gates. The owner retains the accepted native receive pump and barrier. Control/cancellation
   and receive service precede outbound work. Later verification also covers native hooks,
   terminal faults, accounting and settlement.

| Mode | Effective native behavior | Socket send policy |
|---|---|---|
| `disabled` (default) | Existing accepted-and-dropped stub behavior; no PDP data plane | No native PDP sockets |
| `dry_run` | Bounded queue and translation; no PDP data plane | No native PDP sockets |
| `receive_only` | Accepted receive path and outbound dry run | `blocked`; bridge submission also disabled |
| `bidirectional` | Accepted receive path plus eligible outbound UDP | `native_permit`; legacy socket/bridge send entry points refused |

Configuration parsing/validation and mode names are unchanged. Experimental activation still
requires diagnostics; allocation failure downgrades it to disabled. A bidirectional owner also
requires the configured mode to be bidirectional and both queues. Receive fidelity remains
restricted to its accepted receive-only configuration; a bidirectional owner refuses a supplied
fidelity recorder. Ordinary raw capture stays opt-in/default-off. No outgoing fidelity recorder
is implemented.

## Transmission eligibility

Every record must qualify; one excluded record suppresses the entire datagram. Complete codec,
identity/body and routing validation still apply. Sequence prefixes and record sequence fields
are preserved. The ceiling remains 8,192 bytes, without a GameKit envelope on the wire.

| Native family | Single-record native → PSP datagram |
|---|---|
| `02/10:6003`, `02/10:6004` | 34 → 24 bytes |
| `02/10:6005`, `02/10:6201` | 242 → 206 bytes |
| `02/10:6101` | 222 → 186 bytes |
| `01/10:6402`, nested type 10 | 92 → 74 bytes |

Other codec-supported families, including `6202`, `6205`, type 14 and `6404` type 15,
continue to translate in dry run but cannot transmit. Unsupported families remain rejected;
no new codec schema or invented response is added. Suppressing `6202` may prevent announcement
handshake completion. Suppressing departure `6205` removes explicit game-level departure
notification; the existing PRO departure still settles membership. Visibility, appearance,
movement smoothness and remote hunter removal therefore cannot be inferred from transport
success. Native types 20/22 and guild-card families remain unsupported as recorded in the
[corpus analysis](STAGE4C3B2_NATIVE_LOBBY_CORPUS_ANALYSIS.md).

## Routing and lifetime

Registry routing revision is a checked monotonic counter covering membership, connect, removal
and retirement release. It is exported in snapshots, independently of native generation and
peer incarnation. Owner roster publications carry bounded peer endpoints, core revision and
lobby resource identity to the Adapter. Duplicate/local identities still fail registry admission;
Adapter peer incarnation and socket-resource counters refuse wrap.

Admission resolves identity and copies payload under Adapter → outbound queue synchronization.
No Objective-C operation, allocation, clock callback, logging or socket operation occurs under
these locks. Dry-run and receive-only retain their established hook results. Bidirectional
admission additionally requires native UDP open and an available bound-resource stamp. Readiness
is required at service/commit; pre-activation entries can be discarded by bounded owner service.

Broadcast recipients are frozen at hook admission. `PdpFrozenRoute` submits exactly those peers
and endpoints atomically, with the original routing revision and resource. A roster/routing
change conservatively invalidates the old datagram, including broadcasts; it never expands to
new peers. Removed/re-admitted peers and reused IPs cannot retarget old work. The original outer
routing and inner record recipients remain distinct; fan-out never rewrites an inner recipient.

Only the existing bound lobby socket sends, from port 10000 to destination port 10000. The
pinned [PPSSPP reference](../references/ppsspp/UPSTREAM.md), commit
`454387f4a924164475cdc289d389fe8e4373039f`, uses the existing PDP descriptor in
`AdhocTransportP2P.cpp::PdpSendTo`; `sceNetAdhoc.cpp` resolves per-peer destinations. No framing,
temporary source socket, broadcast socket option, relay or NAT mechanism is introduced.
Port 20001 is still receive-and-drop; PTP and quest transport remain unavailable.

## Permit and cancellation contract

The single owner prepares a permit outside Adapter synchronization, checking Session health,
current routing revision, operation identity, immutable payload and live socket resource. It
rechecks health after preparation because Session may publish pending completion/control events;
uncommitted work waits for those events to drain without being retargeted or retransmitted.

Adapter commitment checks the original lifetime, readiness, ticket, peer endpoint, core revision
and resource under its state lock. Only one permit may be committed per Adapter/owner. The
socket consumes that permit once, checks its exact owning I/O instance and resource incarnation,
and issues one nonblocking syscall. Physical ownership settles under Adapter synchronization
immediately after the syscall, before Session bookkeeping can invalidate or close resources.

- Revocation linearized before commitment prevents the syscall.
- A commitment preceding revocation may complete afterward. Already submitted OS datagrams
  cannot be recalled; EINTR does not trigger an automatic retry.
- No new permit commits after revocation. UDP close/reopen, roster changes, cancellation,
  generation retirement and backend disablement invalidate old work; reactivation cannot revive it.
- Physical socket lifecycle stays owner-only, after in-flight settlement. Terminal send faults
  are latched for owner revocation/flush before endpoint cleanup, like accepted receive faults.
- UDP closes before PRO departure/shutdown; ambiguous close is never retried and blocks later
  sessions. The existing graceful departure interval is retained, without allowing new permits
  after native lifetime revocation. Explicit game-level departure packets are excluded by policy.

The owner performs at most eight send syscalls per step. Parent admission/service and fan-out
remain FIFO, including reused pending slots. No automatic syscall retry occurs for EAGAIN,
EWOULDBLOCK, EINTR or destination errors. Exact success, short/unexpected length, destination
failure and terminal resource faults have separate counters. Successful destinations remain
successful during partial broadcast failure and are never resent.

## Accounting boundaries

Hook results remain `-1` unmatched, `1` invalid/local admission failure, `0` copied into the local
FIFO. Acceptance proves neither socket success nor remote delivery. Hook observations/outcomes,
queue statistics, owner translation/policy decisions, bridge operations and socket results are
separate domains. Native diagnostic posts contain at most eight numeric fields each.

At a quiescent/coherent boundary:

- Queue: `pushed = popped + flushed + depth`. Queue `flushed` includes Adapter transactions;
  owner `lobby_flushed` measures only flushes explicitly requested by the owner.
- Owner: `dequeued = translated + rejected + stale_generation + stale_peer + expired`.
- Translated parents: `translated = mode_suppressed + eligibility_suppressed + routing_refused
  + submitted` after service completes. A submission failure includes bounded reservation or
  Session/routing revalidation failure; it is not a syscall failure.
- Native bridge: `native_destinations = sends_completed + sends_failed + sends_finalized + pending`.
  Every accepted destination has exactly one retained terminal completion, including stale,
  expired, refused, would-block and flushed work. Parent counts are distinct from destination counts.
- Socket: `send_attempts = send_success + send_would_block + send_interrupted +
  send_destination_error + send_short + send_terminal`. Refused calls are not syscall attempts.
  `permits_committed` and sampled `in_flight` describe authorization separately from pending work.

Actual syscall success is retained even if later Session reporting fails; the completion's
`bookkeeping` field records that separate failure. Completion capacity is reserved before
submission. A failed drain retains completions/backpressure. Resource-attempt bridge/socket
snapshots, including final settlement, are retained in `OwnerView::receive_accounting` for both
receive-only and bidirectional modes. The existing name is preserved for compatibility; its
native generation identifies the resource attempt. Separate log posts and Adapter/owner samples
are not a global transaction and must not be summed as independent intervals.

## Changed files

Paths below are relative to `multiplayer/`, except the project handoff.

| Files | Change |
|---|---|
| `mhnet/include/mhnet/native_adapter.hpp`, `mhnet/src/native_adapter.cpp` | Atomic admission, stamps and permit commitment/settlement |
| `mhnet/include/mhnet/native_lobby.hpp`, `mhnet/src/native_lobby.cpp` | FIFO metadata and independent eligibility policy |
| `mhnet/include/mhnet/native_owner.hpp`, `mhnet/src/native_owner.cpp` | Native permit service, mode integration and policy counters |
| `mhnet/include/mhnet/pdp_socket.hpp`, `mhnet/src/pdp_socket.cpp` | Independent socket gate, one-shot service and operation/syscall accounting |
| `mhnet/include/mhnet/pdp_transport.hpp`, `mhnet/src/pdp_transport.cpp`, `mhnet/include/mhnet/session.hpp`, `mhnet/src/session.cpp` | Frozen route submission |
| `mhnet/include/mhnet/types.hpp`, `mhnet/include/mhnet/registry.hpp`, `mhnet/src/registry.cpp` | Checked routing revisions and snapshots |
| `mhnet/include/mhnet/native_config.hpp`, `native/mhnet/mhnet_native.mm` | Effective bidirectional mode, hooks and bounded diagnostics |
| `mhnet/tests/native_send_tests.cpp` (new), `mhnet/tests/native_owner_tests.cpp`, `native/mhnet/test/native_host_test.mm` | Deterministic regression coverage |
| `mhnet/CMakeLists.txt`, `native/mhnet/run_host_tests.sh`, `native/mhnet/build_ios.sh` | New suite, normal host mode/scoped host option and current build description |
| `docs/STAGE4C3D_BIDIRECTIONAL_LOBBY_UDP.md` (new), `docs/STAGE4C3A_NATIVE_LOBBY_UDP_ARCHITECTURE.md`, `docs/ROADMAP.md`, repository `docs/PROJECT_HANDOFF.md` | Implementation contract, acceptance separation and handoff |

## Verification and remaining work

| Configuration | Affected portable/owner suites | Native host | Result |
|---|---|---|---|
| Normal | 13 suites; final native-send suite 1,121 checks | 1,274 integration + 51 controller checks | PASS |
| ASan/UBSan | Same 13 suites; final native-send suite 1,121 checks | 1,274 integration + 51 controller checks | PASS; no sanitizer findings |
| TSan | Same 13 suites; final native-send suite 1,121 checks | 1,274 integration + 51 controller checks | PASS; no sanitizer findings |
| iOS arm64 compilation | Existing `build_ios.sh`, `-Werror`; no packaging | Not a device run | PASS |

Selected suites: registry, lobby codec, hall codec, PDP transport, PTP transport, Session,
integration, native config, Adapter, native lobby, scripted PDP bridge, native send and owner.
The final 13-suite runs passed the 12 existing/owner suites. A test-only correction then allowed
an existing fail-closed Session invalidation on IP reuse; the updated native-send suite passed
separately in all three configurations. Production source did not change after those full
selected runs. These results replace earlier intermediate failures, not additional coverage.
The native host uses `--lobby-transport` to omit accepted fidelity-format fixtures. Its embedded
real TCP loopback prerequisite was skipped at bind `EPERM` in all configurations; scripted
coverage passed. No UDP loopback, live server or device check was attempted.

Regressions cover exact eligibility/batch suppression and existing codec preservation; directed
and frozen broadcast routes; preserved inner recipients; admission copies, pressure and queue
partitions; UDP lifetime and roster/generation changes; revocation before commitment and a
threaded rendezvous during the send syscall; exclusion of a second simultaneous commitment;
consume-once replay refusal; descriptor reuse and uncertain closure; zero-send gates outside
bidirectional; EAGAIN, EINTR, destination/resource errors and unexpected length; partial fan-out,
FIFO slot reuse, expiry and success retained across failed bookkeeping. Owner/native-host
coverage also verifies inbound payloads/aliases/port, failure-before-cleanup receive regressions,
mode gating, native return semantics, terminal send settlement and sticky uncertain closure.

Build/test logs and compile-only dylib are ignored under `multiplayer/local/stage4c3d/` (with
the selected-run logs retaining their intermediate failure and separate final test-only correction). All transport tests use
injected seams and synthetic data; concurrency tests use explicit rendezvous barriers. The
native host's `--lobby-transport` option omits previously accepted fidelity-format fixtures.
No unrelated patcher, historical full matrix or physical experiment is required for this task.

Transport acceptance is a subsequent, separately authorized physical milestone: correlated
native outbound bytes, correct translation, actual transmission, PPSSPP reception, preserved
inbound delivery and graceful settlement. Outgoing physical fidelity instrumentation is deferred
until after consolidated implementation review.

The older [architecture proposal](STAGE4C3A_NATIVE_LOBBY_UDP_ARCHITECTURE.md) visibility,
announcement handshake, hunter appearance, movement and departure criteria are retained as
mandatory goals of a subsequent **lobby interoperability** milestone. Restricted transport
acceptance does not waive them. Representative physical family/batch coverage, restricted
handshake/departure consequences and behavior under real scheduling/socket pressure remain
unverified. No source/lifecycle blocker is known at this implementation checkpoint; independent
review remains required before physical activation.

### M1 correction — sampled Session time versus admission time

Both native bridge expiry branches now use a checked elapsed comparison:
`now >= queued && now - queued >= timeout`. The adjacent legacy bridge timeout
classification uses the same helper. Admission timestamps remain unchanged; a newer
admission is not expired, and the genuine deadline remains inclusive.

Deterministic native-send regressions cover Session 1000/admission 1001, the last
millisecond before the admission deadline, exact expiration, and a generic PDP
operation expiring before the later admission deadline without being misclassified
as native admission expiry. Adjacent owner expiry uses a fresh monotonic owner clock
after admission; generic PDP expiry uses its own nondecreasing Session clock and
Session-time enqueue baseline. Neither shares the sampled-time/admission-time defect.

Focused verification only: normal, ASan/UBSan and TSan each passed
`mhnet.native_send` (1,271 checks) and scripted `mhnet.pdp_bridge` (806 checks):
2/2 suites, 2,077 checks per configuration, zero failures/skips, compiler warnings
or sanitizer findings. Logs: `multiplayer/local/stage4c3d/logs/m1-*-{build,test}.log`.
These targeted results supersede the earlier native-send count for the corrected
source; they are not additional unique coverage. `git diff --check` passed.
No artifact preparation, live networking or unaffected matrix repetition occurred.
