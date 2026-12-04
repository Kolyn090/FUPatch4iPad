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

## Outgoing fidelity preparation — focused review required

The accepted transport checkpoint is `b354eba2d96d2dc3ba1e9c285150a5997a313b23`
(parent `2ccf0ac6d32a90fee128e2718ba368fceacda3de`). Independent transport review,
including M1 closure, passed according to the operator. The new uncommitted diagnostic
below requires focused independent review before its prepared IPA is used.

`lobby_send_fidelity` is a strict optional Boolean, default false, initialized only with
effective bidirectional mode and existing diagnostic availability. Version is
`4C.3D-send-fidelity-1`. No packet eligibility, native selector ABI, queue layout, permit
authorization, transport result or retry policy changes. Accepted receive fidelity is unchanged.

One candidate is selected from the first eligible successfully submitted native parent after
first receive activation; acquisition expires at 30 seconds, with no replacement/rearming.
The original owned admission payload/stamp/queue sequence and registry snapshot are paired
with the first destination operation. Preparation records the runtime PDP translation; the
socket boundary records actual payload/endpoint/resource, consumed committed permit metadata,
and raw syscall result/saved errno before result normalization. Close before observation
invalidates the candidate. Diagnostic failure never changes packet disposition.

Owned fixed arrays are owner-thread acquisition storage. Completion release-publishes immutable
storage to one asynchronous writer; Runtime is process-lifetime, and networking settlement never
waits for it. No file operations occur under Adapter/queue locks or on the networking path.
New directories/files use 0700/0600 and exclusive creation, maximum 32 KiB, eight-file refusal
limit, bounded scanning/writes, no deletion or retry of ambiguous close. Storage completion posts
`lobby.send_fidelity "complete; private binary evidence"` only after write/close succeeds.
Evidence lives in Documents/MHNetCaptureSendFidelity/mhnet-txfidelity-UTC-pid.bin.

The separate `MHNTXF01` version-1 format has a 1,024-byte little-endian header and three bounded
payloads: original native, runtime PSP and actual socket bytes. Scalar fields begin at offset 24
in `SendField` order; registry/identity/endpoint arrays begin at 512; integrity checksum is at
1016. Reserved bytes and exact lengths are checked. Integrity is not authenticity. The accepted
receive evidence format/version is untouched. `mhnet_send_fidelity_check FILE` reconstructs a
fresh registry, applies accepted native-to-PSP routing/codec rules, and compares both payloads,
actual endpoint, admission/permit/operation/ticket/resource correlation, window and exact
successful syscall result. There is no truncated-evidence acceptance option.

Final affected verification in normal, ASan/UBSan and TSan: native-send suite **1,554 checks**
with synthetic fixture export (supersedes the 1,526-check non-export invocation), configuration
**234 checks**, focused native host **184 checks**; the established host runner also executes
51 portable controller checks. Each standalone checker accepts **3 valid** records (registry
sizes 2/3/4) and rejects **25 correctly encoded/checksummed malformed** records semantically.
Final runs: zero failures/skips, compiler warnings or sanitizer findings. An intermediate ASan
finding in the new test's borrowed-recorder destruction order was fixed before final runs;
no material transport defect was identified. Four synthetic passive-helper cases also pass.
The existing iOS arm64 build passes `-Werror`, without test facilities or new game hooks.

Ignored preparation directory: `multiplayer/local/stage4c3d/send-fidelity/`; IPA:
`multiplayer/local/stage4c3d/MHFU_mhnet_bidirectional_uuid_ipad.ipa`.
Its preparation report records hashes, diagnostic source delta, checker and signing limitations.
All 14,205 archive members were compared against the accepted fidelity IPA: only the MHNet
dylib changed; executable/Info.plist, UUID, preparation identity and all 42 production patch
ranges remain preserved. Configuration is separate; lnprobe absent. Nothing was signed,
installed, launched or physically tested. The local operator protocol specifies the review gate,
30-second natural-packet observation, passive pcap and unmodified PPSSPP receive logging.
A pcap establishes host arrival; existing sender/length logs may leave repeated-packet guest
correlation ambiguous. No custom PPSSPP build is prepared. Transport acceptance and observed
hunter visibility/interoperability remain separate and pending.

## December 3 restricted transport acceptance and hunter initialization correction

**Restricted bidirectional physical transport: PASS**, per independent evidence review.
This accepts transport, not complete hall interoperability. Operator observations: reciprocal
names/selection cursors and iPad→PSP movement, neither remote model rendered; iPad reported
PSP departure during continuing PRO membership/traffic, while PSP recognized normal iPad leave.
The original minidata game bytes through 0x70 match the successful rendering template according
to that review. No PSP 6201 or 6205 was observed; missing native 6202 is not an established cause.

Evidence remains at its original locations (no archival operations): Downloads native log
`mhnet-native-20261203T135356Z-36347.log` and `mhnet-txfidelity-20261203T135440Z-36347.bin`;
Desktop `mhnet-bidirectional-20261203-085244.pcap` and
`ppsspp-mhnet-bidirectional-20261203-085312.txt`. SHA-256 respectively:

- Native log: `c1301360ab188d7e686751ff5cdc464ddf3edd9789583dbf4e863f4c26508300`.
- Fidelity: `878aaddea31502df2b94e2be07d3b95dd6407ab4a1edc1715b740580e66265f3`.
- Pcap: `e0cebfd67a3c8a783e952b006f415b4c8cf8d7b04bc25fa99978404ae041b795`.
- PPSSPP log: `7d6f224d409c4081e95cb506644957635511d49afd4cdb686481d60d50fefcac`.

Read-only packet inspection confirms **25 directed 6404/type-14** requests and **one broadcast
6402/type-14** request from PSP. All have family/kind 01/10, repeat/status zero, body 35,
D length 18, X length 13, matching outer/nested destination and a zero residue byte. Directed
requests name MAC 02:4d:48:00:00:01; broadcast names FF×6. PSP status/minidata remains status 2
in all 645 observed 6101 records. Independent review counted 25 corresponding native receive
rejections and a translated, eligibility-suppressed native type-15 reply, absent from the wire.
Sampled native metadata includes that 6404 92→74 translation; sampled logs are not a full census.

### Confirmed game paths (existing exports plus targeted read-only Ghidra)

- Carrier: PSP `088AE718`/`088AE814`, native `10000D328`/`10000D3C8`: directed 6404 constructs
  and dispatches the same D+X channel, event 0xB. PSP `0889BEC0` forwards to `0889B1A4`;
  native event-9 dispatcher is `10022AAF0`. A non-null destination passed to native
  `1002293A0` chooses directed constructor `10000D088`; null chooses broadcast `10000D05C`.
- Type 14 dispatch chooses local player index zero, passing the requester's identity and forced
  reply flag 1 to PSP `09AB1378` / native `1002A8910`. The producer emits type 15 back to that
  requester. Native default X size is 0x15: header20 plus one unwritten residue byte.
- Type 15 dispatch resolves sender through native `10022E048` (LobbyTask identity slots at
  +0x60, stride16), then PSP `09AB1290` / native `1002A8868`. It sets current/target X/Z,
  heading, flag bit0, conditionally invokes state/motion vtable slot native +0xD8 / PSP +0x6C,
  and sets a 10-tick timer. It does not allocate a player when identity lookup finds none.
- Slots: PSP `088994AC`, native `100229F10` assign first-free identities from suitable
  status-2–4 roster entries. PSP hall updater `09A6DED0` (new-slot branch around `09A6E0FC`)
  and native `100230FC0` queue remote loading from the record's minidata: native
  `100221074` is `requestNewPlayerVisit`, copying 0x7C bytes into its bounded loader queue.
- Native visit worker `100220640` installs minidata, advances model/resource loading through
  `1002A9314` (ObjManager equipment/resource requests) and `1002A966C`, creates/registers the
  player through `1002A906C`, then marks flag bit4, sets timers and broadcasts type 14.
  Existing waiting remote objects trigger directed type-14 retries every 300 update ticks in
  `100230FC0`. This ordering proves allocation/model loading and state exchange are distinct.

Type-15 layout is already correct: payload16, f32 X/Z at 0/4, heading u16 at 8, area at A,
state/motion at B/C, flag at D, unwritten E/F. Preserve defined bytes 0..D, zero E/F and reject
nonfinite coordinates. The state consumer does not read area. Completing 14/15 repairs a real
missing state exchange; it is **not proven universally necessary or sufficient for rendering**:
allocation precedes it, and the state virtual call is conditional. No fabricated spawn or
minidata changes are justified by the current evidence.

### Narrow source correction and validation

- Codec now accepts **directed 6404/type 14 only with payload slot1**: PSP body35 / datagram59
  → native body43 / datagram77, and reverse. D=BE16(18)+descriptor18; X=BE16(13/21)+LE32(14)
  + destination MAC6/pad2 or alias16 + residue1. Residue is canonicalized to zero as for the
  existing broadcast request. Hall opt-in, exact lengths, zero status/repeat, terminators,
  descriptor/identity validation, nested/outer consistency and local receive routing remain.
- Eligibility additionally permits supported 6402/type14 and 6404/type14/type15. Full codec
  validation still precedes sends; 6404/type10, 6402/type15, 6202, 6205, native types20/22,
  guild-card families and malformed/mixed unsupported datagrams remain excluded.
- No lifetime, queue, socket, permit, receive ABI, accounting, timer or outgoing-fidelity source
  changed. The original uncommitted diagnostic work is preserved. The current prepared IPA
  predates this correction and must not be represented as containing it.

Final targeted normal, ASan/UBSan and TSan each pass: lobby codec **6,379**, hall codec **507**,
scripted bridge **840**, native send **1,784** checks (**9,510 per configuration**); zero failures,
skips, compiler warnings or sanitizer findings. Native-send final strengthening supersedes its
initial 1,652-check invocation; counts are not summed across repeated runs. Coverage includes
both codec directions, exact grammar/zeroing/gating and negative recipients/types/lengths,
actual directed native receive routing, and committed sends of request/reply variants under
both directed and broadcast outer fan-out with unchanged inner recipient bytes. One intermediate
new bridge fixture incorrectly expected nonzero residue; the oracle was corrected to the
existing canonical-zero contract before final runs. No accepted transport matrix, IPA build,
installation, live network or physical experiment was repeated.

### Separate unresolved presence finding and next gate

Native `10000D450` ages participant refresh flags every **900 update ticks** (not a wall-clock
promise): absent +0x150 marks +0x151 stale, then refresh flags clear. `10000E288` refreshes a
matching record (sets +0x150, clears +0x151); 6003 receiver `10000D9D4` and generic accepted-message
refresh `10001580C` reach it under peer/table conditions. `10000E2E8` rejects records with the
stale flag. PRO/native peer-list changes also have a separate removal path. Event 6 handler
`10022A9E4` displays Cockpit code3 and removes the game roster entry through `10022D7F0`.
The captured traffic and PRO membership do not observe these game-owned flags, branch decisions
or loader state. They cannot establish which removal path fired. **Premature departure remains
unresolved; no timer change or claim that type14 correction fixes it.**

Ignored analysis/logs: `local/stage4c3d/presence/` (relative to multiplayer), including existing
project read-only Ghidra exports; program changes were discarded. Corrections are ready for
focused independent review. After acceptance, separately authorize artifact preparation and a
new physical observation of directed requests, actual type15 replies, model appearance and
presence persistence. Transport acceptance remains intact; rendering/persistent-presence
acceptance remains pending.

## December 3 state-exchange experiment: reconciliation and runtime blocker

This is the **144159Z / pid 36402 / `4C.3D-state-exchange-1`** experiment, separate from the
135356Z send-fidelity run above. HEAD remains `b354eba2d96d2dc3ba1e9c285150a5997a313b23`;
all 21 files in the ignored state-exchange preparation source manifest matched before this
documentation update. No implementation, allowlist, timer, diagnostic or artifact changed.

Original evidence was read in place, without archival operations:

| Location | File | SHA-256 |
| --- | --- | --- |
| Downloads | `mhnet-native-20261203T144159Z-36402.log` | `0ee5f01bf0a96212dbf2e0734af84374db867556aaa7a36ef75bff67acf5f5de` |
| Downloads | `mhnet-txfidelity-20261203T144236Z-36402.bin` | `2b3bf500a9c1883b06802b9cd67331c23f90a06aed2b55ff1565a4801ce88ef1` |
| Desktop | `ppsspp-mhnet-state-exchange-20261203-094138.txt` | `90831cf12ec796960567a9fab9f7bf73c62b9c8697453842dd6adff7f90c485a` |
| Desktop | `mhnet-state-exchange-20261203-094122.pcap` | `381c18359d917d7febda1c63411ea64bcceb25651360ab7fb9259186b4aad85a` |

The existing `local/stage4c3d/normal/mhnet_send_fidelity_check` (relative to multiplayer;
SHA-256 `9bcaef19bafd058f76cf0e7ed8921fa26638b12c66d78f6c117746cec5b5b6e9`) accepts the
binary in its default full-evidence mode: sequence 1, operation 1, native 242 → PSP 206 bytes,
actual destination 192.168.1.215:10000, successful translation/socket arguments/result.
Independent pcap matching finds **two** byte-identical copies at records 8/12, not a unique
operation-to-arrival pairing. The passive helper exits 1 for this ambiguity; exact payload
arrival is established. No fragmentation, truncation or native gameplay datagrams were found
by that helper. PPSSPP's existing receive logs establish aggregate guest receives, not unique
payload attribution for repeated packets.

| Observation | Verified count |
| --- | ---: |
| Native successful socket sends / native→Mac lobby pcap datagrams / PPSSPP receives | 970 / 970 / 970 |
| Mac→native lobby pcap datagrams / native caller deliveries | 992 / 985 |
| Native receive rejections / truncations / stale deliveries | 0 / 0 / 0 |
| Native outbound codec rejections / stale-peer dispositions | 995 / 47 |
| Native socket errors / policy expiry / eligibility refusals | 0 / 0 / 0 |

The barrier reports seven socket discards across both endpoints; the numerical 992−985
agreement is not individual packet attribution. Native queue accounting closes as
2012 = 970 translated + 995 rejected + 47 stale-peer. Final closure counters are local_closes=1,
terminal=1, uncertain=0, graceful=0, forced=0; do not import the earlier experiment's settlement.

Each direction has **one broadcast 6402/type 14 request and one directed 6404/type 15 reply**;
there are no directed type 14 retries in this run. Native sends two 6005 and two 6201 announcements;
PSP responds with two 6202. Native 6101 count 473 and PSP 6101 count 488 continue the minidata path.
There is no PSP 6201, so absent native 6202 remains unestablished as a cause. Unlike the earlier
run, PSP does send one 6205 at the end (pcap epoch 1796309156.050597), long after native roster
reduction. The accepted 59↔77 type 14 and 74↔92 type 15 transformations agree with these handlers.

### Initialization and rendering limits

Native announcement/join completion `10022BB74` imports participants through `10000F884`;
PSP equivalents are `0889A3D8` / `088B0E2C`. Slot assignment `100229F10` / `088994AC` selects
status 2–4 entries. Native `100230FC0` queues `100221074`, copying 0x7C minidata bytes. Visit
worker `100220640` installs GameSys slot presence/minidata, waits on resource phases
`1002A9314` / `1002A966C`, calls `1002A906C` to allocate/register the object and model data,
then sets object flag bit 4/timers and broadcasts type14. Model-data binding in `1002A906C`
depends on the DataManager ready bit and non-null resource address before virtual initialization.
Names/cursors or a state reply alone do not observe those actual resource and draw states.

Builders `1001FDCCC` / `08852A60` and current codec `convert_minidata` preserve game bytes
0..0x78, including save ID 0x71..0x78; platform lobby flags/status are separately mapped.
Both hunters' first 0x71 game bytes have identical SHA-256
`e65652d3e792cc68e61e92e79d4fbb25dbc530a37202f96ee9a2416a965ed7f8`; their save IDs differ.
No concrete offset, endian, appearance-ID or duplicate-save-ID defect was established.
This does not certify that the game actually loaded/bound the corresponding assets.
Type 15 consumers `1002A8868` / `09AB1290` update an already resolved player; they do not
allocate a missing object. Completing 14/15 therefore does not establish rendering acceptance.

### Newly identified game-roster removal mechanism

The native adapter first reports roster 2 at log line 49 and roster 1 at line 673, **24498.868 ms**
apart; matching/PRO membership remain active. Log line 733 records one `deletePlayer:` call.
Those snapshots bound observed state changes, not the exact deletion instruction timestamp.

Native LobbyNet update `100228AF8` has a separate removal condition from the 900-tick
low-level refresh flags described above: each nonlocal status 1–4 record (stride 0x130,
base LobbyNet+0x740) increments signed 16-bit counter at +0x12C; at 601 it resets that counter and
calls `100457120` at **`100228EE0`**. Event 9 dispatcher `10022AAF0`, nested **type 22**, copies
a 0x42-byte roster-ack block to record+0xEA and resets +0x12C. The block contains four
16-byte identities plus sender index/count; `1002293A0` produces it every 15 update ticks
from the update path. Inspected 6101 handler `10022B814` only copies the minidata region;
ordinary movement/state handlers do not provide this roster-ack reset. The inspected PSP
dispatcher `0889B1A4` has no corresponding type 22 case, and this pcap contains none.

This is a concrete native-only roster-ack timeout mechanism and the strongest presence lead,
but the actual firing path is **not proven**: other `deletePlayer:` callsites include
`100008018` (connection state transition) and `1002C1E54`. Existing selector totals identify
neither caller nor counter/identity. Enabling native type 22, inventing acknowledgements, resetting
the timer on arbitrary UDP or changing deletion semantics would not be an evidence-supported fix.

### Exact missing observation and minimal next diagnostic

No safe production correction is established by these captures. Before another functional
experiment, a focused diagnostic should observe one remote identity for at most 30 seconds,
default off, with fixed bounded storage (for example 64 transition/snapshot records), copied
values and asynchronous writing. Exhaustion/failure must only stop observation. It should record:

- Actual game-roster status, +0x12C counter and +0xEA roster-ack index/count, with the actual
  deletion callsite/reason. Observe the timer branch before its reset at `100228ED8`, or use
  a separately reviewed equivalent game-level observation point. The existing Objective-C
  hook's immediate caller is the `100457120` facade, so a plain return-address log is insufficient;
  do not rely on unchecked stack walking.
- Remote slot/identity, loader phase at `100220640`, actual resource completion results,
  PlayerManager object availability, DataManager ready/address state and post-initialization
  object flags/state at `1002A906C`. Record phase transitions and bounded snapshots rather than
  per-frame payloads; never alter resource, timeout or render predicates.

Correlate both observations to the same session/remote identity and existing packet timestamps.
These observations distinguish failed slot/resource/model initialization from a later visibility
condition, and distinguish the 601-update path from another game-owned deletion path. They are a
proposal only; no new hook, probe or diagnostic was implemented or run. Analysis outputs are
Git-ignored in `local/stage4c3d/render-presence/`; Ghidra used read-only existing projects.
Validation this task was the canonical checker and independent capture/log reconciliation;
no source-dependent test suite or historical normal/sanitizer matrix was repeated. Transport
acceptance is preserved; rendering and persistent-presence acceptance remain unresolved.

## Hunter runtime diagnostic preparation (`4C.3D-hunter-diagnostic-1`)

Implemented the bounded observation, including the independent review's explicit model-binding
coverage correction. **Prepared only; focused independent source/artifact review must PASS before
the IPA is used.** No protocol, allowlist, timeout, acknowledgment, render flag or transport
correction accompanies it. Existing receive/send fidelity formats and accepted source remain.

`hunter_diagnostic` is a strict optional Boolean, default false. It is armed only after successful
MHNet startup with effective bidirectional mode and diagnostic availability. Activation also
requires the exact executable UUID, all static observation branches, trampoline hash and verified
writable padding cell. Failure disables only this diagnostic. The first matched session starts
one 30-second window; one remote identity/slot is selected without rearming. Records own copied
values; frequent phase/result observations are deduplicated with at most one unchanged snapshot
per second. The fixed 256-record buffer stops on window/session end, capacity or null allocation.
Try-lock contention and failed reads are explicit evidence-loss counters; no wait or file I/O
occurs in an observation. Completed storage is release-published immutably to one asynchronous
writer. New directories/files use 0700/0600, exclusive creation, a 256 KiB file bound, eight-file
refusal limit and bounded scans/writes. Failures never change game returns or packet dispositions.

The exact-target preparation tool `native/mhnet/hunter/prepare_hooks.py` (relative to multiplayer)
requires executable SHA-256 `a42486b238836f14de2d449268b2c75cee66ef93a916c3d83a768288d9b5d9d9`.
It verifies each original instruction, uses 5,440 zero bytes of RX header padding at `100001800`,
and places the initially-null callback cell at `10074C990`, in verified __DATA alignment padding
between __bss end `10074C988` and __common start `10074C9C0`. No segment, section, load command,
UUID, live game-owned storage or runtime executable-memory protection changes are required.
Each displaced non-PC-relative instruction executes once, followed by a checked branch back.
Trampolines preserve x0–x30, SP, q0–q31, NZCV, FPCR/FPSR, stack alignment and the Apple 128-byte
red zone; the C++ callback also preserves errno. The callback is published/cleared atomically;
when absent, the trampoline forwards directly. No debugger, stack walking or runtime text patching.

| Event | Exact instruction point | Actual observation |
| --- | --- | --- |
| 1/2 | `100220640` / `1002207C8` | Visit slot/identity, entry/end loader phase |
| 3/4 | `1002A9480` / `1002A96F0` | Resource/equipment return value and resource phase |
| 5 | `1002A9110` | Actual constructor result in x0, including null |
| 6 | `1002A91DC` | Actual DataManager entry, readiness flags and resource address |
| 7 | `1002A91F4` | Actual x8 source immediately before original object+0x240 store |
| 8 | `1002A923C` | Actual object+0x240 after initialization, object flags and store correlation |
| 9 | `100228ED8` | Actual signed timeout counter before reset |
| 10/12 | `100457120` / `100457164` | Delete-player/delete-all entry and original caller LR |
| 11/13 | `10022B320` / `10022B168` | Matched acknowledgment before reset / incoming type-22 block and source |
| 14 | `10022D7F0` | Separate game-roster removal call and caller/identity |

Model binding is established only from observed post-initialization +0x240 readback and the
same object's actual store source, not the expected DataManager pointer. The record separates
resource pending/ready, null allocation, missing binding, matching binding, changed binding and
unattributed binding; validity bits distinguish unreadable fields from observed zero values.
A full window without resource completion establishes loading not completed within that window,
not a permanent loader failure. If actual binding succeeds but the hunter stays invisible,
the remaining defect is an **unresolved downstream rendering condition**.

Timeout attribution pairs event 9 with event 10's actual caller return address `100228EE4`,
proving the `100228EE0` call path, with an explicit preceding-timeout sequence reference.
Other caller addresses and events 12/14 distinguish other removal call paths. Entry observations
are call attempts; actual roster outcomes remain separate. A clarification to the earlier proposal:
the inspected facade restores LR before its final tail branch to Objective-C dispatch; recording
LR at facade entry directly preserves the game caller without depending on dispatch stack shape.
Type-22 records observe the incoming block and actual matched-record reset point; none are
synthesized. No observed reset alone proves neither absence at lower ingress nor a timer cause.

Evidence: `Documents/MHNetCaptureHunter/mhnet-hunter-<UTC>-<pid>.jsonl`. The header records
generation, start, finish reason and loss counts; sequence records have private identity/address
values and read-validity bits; a final footer confirms serialized record count. The native
`hunter.diagnostic "complete; private hunter evidence"` marker is posted only after successful
write/close. It attests file completion, not functional acceptance. Abrupt termination can lose
in-memory or pending async evidence, including a null allocation immediately followed by a game
crash. No synchronous crash-writing or new failure-settlement behavior is introduced.

Final affected normal, ASan/UBSan and TSan each pass: hunter observer **80**, configuration
**251**, isolated native observer/writer **18** checks (**349 per configuration**), zero failures,
skips, compiler warnings or sanitizer findings. These are final counts, not sums of intermediate
runs. The independent A64 instruction model passes **28 enabled/disabled machine-state cases**
across all 14 generated hooks, including adversarial callback register/flag clobber and red-zone
preservation. This is offline instruction validation, not physical execution. Production arm64
iOS12 compilation passes `-Werror` with Apple clang17 / iPhoneOS18.4, without test-only facilities.
An initial unavailable `mach_vm_*` header attempt was replaced by the public 64-bit same-task
`vm_read_overwrite` API before final verification. Accepted transport matrices were not repeated.

Ignored preparation directory: `local/stage4c3d/hunter-diagnostic/`; output IPA:
`local/stage4c3d/MHFU_mhnet_hunter_diagnostic_uuid_ipad.ipa`. The local preparation report contains
artifact hashes, exact source hashes and archive/member audit. The executable differs only in
the authorized cave/14 branches; the dylib is replaced. Info.plist, UUID, preparation identity,
all 42 `ipad-air-m2` production patch ranges and other archive members remain preserved.
The unsigned executable's existing signature blob is retained but invalidated by diagnostic
text changes; the whole app requires separately authorized signing later. No installed-artifact
provenance is claimed. The previous state-exchange IPA remains intact for rollback.

`hunter-diagnostic/mhnet.json` adds only `hunter_diagnostic:true` to the previous bidirectional
configuration (send fidelity true, receive fidelity/capture false, lnprobe absent); deployment
is separate to Documents/MHNetConfig/mhnet.json. `OPERATOR_PROTOCOL.md` in that ignored directory
specifies review/installation/save-preservation gates, fresh passive captures, natural hall
traffic, the full 30-second window, visibility observations, write completion, normal departure,
retrieval and stop conditions. No signing, installation, game/server launch, device operation
or physical observation was performed. Rendering/persistent-presence acceptance remains pending.

### Hunter diagnostic H1 correction (`4C.3D-hunter-diagnostic-2`)

Independent review found that revocation between the trampoline's two callback loads could
produce a null `blr x16`. The second acquire load now has its own `cbz`, branching directly
to full frame restoration. The displaced instruction and original continuation execute once
whether the callback runs or is skipped; ABI, registers, flags and red-zone preservation remain.
Revocation after the second load is also safe: callback code and published Writer state remain
process-lifetime; a late invocation observes completed acquisition and leaves evidence unchanged.
No rendering/presence coverage, bounds, transport, timeout or packet policy changed.

The deterministic between-loads regression reproduces H1 on the v1 executable. Corrected hooks
pass **56 machine-state cases**: disabled, enabled, revoked between loads and revoked immediately
before invocation, for each of the 14 hooks. The isolated native runtime suite passes **19 checks**
in normal, ASan/UBSan and TSan, including late-callback lifetime/state/errno preservation; zero
failures, skips, warnings or sanitizer findings. Production arm64 iOS compilation passes `-Werror`.
Unaffected observer/configuration suites and accepted transport matrices were not repeated.

Replacement preparation: `local/stage4c3d/hunter-diagnostic-2/` and
`local/stage4c3d/MHFU_mhnet_hunter_diagnostic_2_uuid_ipad.ipa`. The previous hunter IPA and its
preparation directory remain unchanged for comparison; **v1 is H1-affected and must not be used**.
The replacement audit accounts for the regenerated 5,652-byte cave/14 observation branches and
new dylib, preserves all 42 production patch ranges, UUID, load commands, Info.plist and identity,
and verifies all archive members. Configuration/physical procedure are unchanged. Exact hashes,
source preservation and audit results are in the replacement preparation report. The unsigned
replacement remains unused pending focused independent re-review; no signing or physical steps.

## Persistent hunter presence compatibility — December 3 physical confirmation

The operator confirms **mutual hunter model rendering** with hunter-diagnostic-2. The remaining
observed failure is native removal during continuing PRO membership and UDP traffic; no rendering
correction or renewed rendering investigation accompanies this change. The supplied captures
cover **two native sessions**; the one-shot hunter diagnostic belongs to generation 1 only.
Original files were read in place, without evidence archival:

| Location/file | SHA-256 |
| --- | --- |
| Downloads/`mhnet-native-20261203T190037Z-36580.log` | `78ad57453ac7a4097d9896bb74b417c4f61eaba657d00a723c97ed50c444b2c5` |
| Downloads/`mhnet-txfidelity-20261203T190154Z-36580.bin` | `46eaa4f6e70b653cb255943cfa147b25bf7fc5183149d5b1920250ee426700b9` |
| Downloads/`mhnet-hunter-20261203T190222Z-36580.jsonl` | `d80b71503c56e97d27dd99d2876f1cc03739f2197f0ad2db6adc052ae5d10e1a` |
| Desktop/`ppsspp-mhnet-hunter-diagnostic-20261203-140119.txt` | `af8c47858ba360181e838a2835ce5baa8c37e63c1debbe1ab43fc63503e4ed5c` |
| Desktop/`mhnet-hunter-diagnostic-20261203-140052.pcap` | `889c54d9b19131764469a0e4045a82959310e26ba82c003efded63e6edffc255` |

The canonical outgoing checker passes default full-evidence comparison: sequence1/operation1,
242 native → 206 PSP bytes, actual destination192.168.1.215:10000. The exact announcement appears
four times across the two sessions; host arrival is proven, unique operation/arrival attribution
is not. Wire sends **849**, PPSSPP receives **849**, native socket successes **620+229=849**.
Native caller deliveries **879**; bridge consumed881, including two unsupported type9 rejections.
Inbound pcap896 and aggregate barrier socket discards11 have different observation scopes; do
not force packet-level conservation. Both sessions settled with graceful2/local_closes2,
uncertain0. No PSP6205 was captured in this run; native normal departure was observed separately
from its premature remote timeout, and normal departure remains a required regression case.

The hunter JSONL has a valid 33-record footer, zero read failures/collisions and a full window.
Records31–32, same identity/slot/generation, show counter601 at `100228ED8`, then caller
`100228EE4` and explicit reference to record31: the `100228EE0` timeout call is now proven.
Record33 shows the resulting game-roster removal through `10022D7F0`. No acknowledgment dispatch
or reset event13/11 occurred. Native roster2→1 happened about24.5 seconds after each match;
PRO membership and UDP communication continued after both reductions.

### Acknowledgment semantics and correction

Native `1002293A0`, case22, emits a 0x42-byte body: four16-byte identity slots at0..0x3F,
sender's roster index at0x40 and roster count at0x41. Only occupied slots are populated; unused
slots must not be invented. `100228AF8` requests it every15 updates (`100228C50`). Consumer
`10022AAF0`, case22 (`10022B168`), locates the record using the indexed identity, copies the
block to record+0xEA and clears +0x12C at `10022B320`. Thus sender index/count occupy record
+0x12A/+0x12B. The update also compares the identity lists and accumulates roster agreement at
+0x12E; disagreement can lead to native type23. This is richer than transport liveness.

The inspected PSP hall producer/dispatcher (`0889D8A8` / `0889B1A4`) and observed packet families
provide no equivalent roster-list acknowledgment. PSP6003 keepalive and6101 participant minidata
do not attest which other players the sender has acknowledged. PRO membership cannot fabricate
that information either. No type22/23 translation or synthetic acknowledgment is introduced.

The compatibility rule is confined to effective bidirectional mode and the exact target UUID:

- Only already validated, successfully admitted **6101/status2 participant minidata** earns
  liveness credit, bound to the current generation, peer incarnation and receive token. Movement,
  keepalives, malformed/unsupported/rejected packets and other ports earn none. Credit is consumed
  once, within1000 ms of admission; it is not an indefinitely renewable timestamp lease.
- Only the original LobbyNet update return site `100228B20` ages compatibility silence. A bounded
  read-only snapshot restricts aging to the same active hall states and status1–4 remote entries
  as the original timer. Paused/ineligible states do not age it; read failure revokes protection.
- Only deletion positively attributed to return site `100228EE4` may be retained while that
  current peer has credit and fewer than **601 eligible updates without fresh minidata**. Once
  such an original timeout is retained, the compatibility watchdog enforces the same601-update
  silence budget, even between subsequent checks of the unchanged original timer.
- Silence expires through the existing Adapter roster-erasure semantics. Other deletion callers
  and delete-all remain unconditional. Validated6205 cancels protection even if its queue is full;
  its departure tombstone cannot be revived by later traffic in the same incarnation. Membership
  retirement, barriers, UDP closure and teardown revoke credit; reconnection must earn new credit.

No game-memory writes, new hooks, queue-layout changes or acknowledgment-field mutations are
needed. The original timer still increments, resets and calls its original facade. The existing
selector integration supplies exact caller attribution; both facade tail branches and original
BL targets were checked against the unchanged target executable. Game reads and clock calls
occur outside Adapter locks; liveness/expiry/removal decisions use its existing state mutex,
without callbacks or I/O. Existing receive copy, accounting, barriers, permit/routing/lifetime,
codec allowlist and gameplay-drop paths are unchanged. `lobby.presence` reports cumulative
refresh/retained/expired decisions; the accepted hunter diagnostic remains intact and continues
to distinguish call attempts from actual subsequent roster removal.

Final affected normal, ASan/UBSan and TSan each pass: presence **12,688**, Adapter **1,629**,
native lobby **252** checks (**14,569 per configuration**); zero final failures/skips, compiler
warnings or sanitizer findings. Coverage includes continuing active peers, exact silence boundary,
ordinary/normal departure (including queue pressure), stale identity, reconnection, UDP lifetimes,
teardown, paused game states, read failure, callsite/UUID guards and concurrent admission/retirement.
Only these affected suites ran. Production arm64 native integration passed `-Werror` syntax
checking against iPhoneOS18.4; no dylib or IPA was built. Offline reconciliation metadata/logs
are ignored under `local/stage4c3d/presence-compatibility/`.

The correction is ready for focused independent source review. It is not yet physically accepted:
the next separately authorized build/experiment must confirm persistent rendered hunters during
active traffic, genuine silence expiry and normal departure. The rule intentionally supports only
the established status2 hall presence; it neither supplies native roster-agreement semantics nor
enables gameplay or additional packet families. No IPA preparation, networking, signing, device
operation, staging, commit or push was performed for this correction.

### Presence review H1/M1 corrections

**H1:** inspected the existing PSP constructor chain, without repeating the physical analysis.
`088B158C` builds6101 through `088AFE90` (index8); `088AFF68..088AFF90` increments/stores the
16-bit counter and writes it BE at record+6. `088B012C` queues through `088ADA44`, whose BE32
datagram prefix advances by source record length+4. Retries retain both fields. A bounded check
of the supplied PSP6101/status2 records found438 records,88 distinct sequence/transaction pairs
and350 identical retries; all had the **same minidata body**. New batches progressed in both
fields despite unchanged minidata. Neither a changing payload nor a fixed counter stride
is therefore an appropriate freshness test.

Presence credit now requires forward progress of both the preserved BE32 prefix and BE16
transaction within the current peer incarnation/receive lifetime. Each uses unsigned serial
half-range ordering: natural wrap is allowed, equal/older and exactly half-range values cannot
renew credit. The first eligible record establishes that lifetime's baseline/initial credit;
retries cannot retime pending credit. Coalesced minidata selects its newest transaction without
allowing an older trailing record to replace it; genuine departure still wins even when other
coalesced records have ambiguous ordering. Retirement/new incarnation and lifetime barriers
reset the freshness domain; snapshot failure does not. This is a compatibility credit policy,
not a change or claim about the original game's receive ordering. **Packet admission, delivery,
caller bytes and receive accounting remain unchanged for records denied liveness credit.**

**M1:** failed snapshots revoke pending/new suppression credit but preserve `watching` and the
elapsed silence of an already suppressed deletion. The next valid eligible update continues
that same601-update budget; known paused states still do not age it. No identity or roster slot
is inferred from a failed read. Expiry revalidates the original ticket/lifetime and removes only
its current alias. If observation remains unavailable, credit stays revoked, so the next
unchanged original timeout settles removal unconditionally within its original check cycle.
Retirement/teardown ends the old identity's obligation rather than transferring it to a reused
slot. The exact regression is covered: suppress at compatibility silence100, age500 to600,
fail a snapshot, then expire on the next eligible update rather than waiting for the offset
original timer at701.

The active-peer fixture now emits progressing sequence fields with unchanged stationary minidata.
New cases cover identical retransmissions beyond601 updates (while still delivered), older and
reordered records, independent/combined16/32-bit wrap including zero, ambiguous half-range jumps,
pending-credit replay age, offset timers, snapshot failure before expiry, persistent read loss,
paused states, peer retirement, reconnect/slot reuse and teardown. Final targeted verification
in normal, ASan/UBSan and TSan each passed: presence **30,108**, Adapter **1,629**, native lobby
**252** checks (**31,989 per configuration**), zero failures/skips, compiler warnings or sanitizer
findings. ARM64 iOS12 syntax checks of the changed core and native integration passed `-Werror`;
`git diff --check` passed. Only affected suites ran; no artifact build or hook matrix repetition.
Verification metadata/logs are ignored under `local/stage4c3d/presence-review-fixes/`.
Existing diagnostics, transport and packet families are unchanged; no IPA preparation or physical experiment is included. Half-range ambiguity is
deliberately fail-closed for credit; sequence checks do not authenticate traffic or solve other
layers' sequencing behavior. Physical validation of the compatibility correction remains pending.


### Remaining M1 closure: safe settlement on observation loss

This supersedes the failed-snapshot behavior in the preceding M1 paragraph. H1 is unchanged.
The existing update callback returns to `0x100228B20`, before the original eligibility checks
at `0x100228E94..0x100228EBC`; a failed snapshot cannot establish an eligible game update.
It is therefore unsafe to age an inferred update counter. Instead, the first failed snapshot
immediately settles an **already suppressed original timeout deletion**. `watching` is established
only by the positively attributed original 601-update timeout call at `0x100228EE0` (return
`0x100228EE4`). This restores that deferred native decision, rather than starting a shorter timer
or waiting for a second original timeout cycle.

Settlement under the existing Adapter mutex revalidates the current peer ticket/incarnation,
receive lifetime and exact 16-byte alias in the current remote roster; it never uses a cached
slot index. Peers without a suppressed deletion are untouched. Retirement, receive barriers and
teardown invalidate the obligation; a replacement or reconnected incarnation cannot inherit it.
Settlement is counted once in `presence_expired`. Pending/new protection credit is revoked on
observation failure. Consequently even fresh traffic cannot authorize continued suppression
without observation; successful observations still permit fresh traffic to reset the unchanged
601 eligible-update silence budget. Known valid paused snapshots do not age it. No wall-clock
expiry, new hook or native timer mutation is introduced.

Targeted regressions cover silence600 with the offset original timer500 followed by prolonged
failed observations, intermittent failure around expiry, recovery after settlement, retirement,
slot reuse, a returning same-alias incarnation, teardown, absence of an original timeout witness,
and fresh progressing traffic during an outstanding obligation. Normal, ASan/UBSan and TSan each
passed presence **33,792**, Adapter **1,629**, and native lobby **252** checks (**35,673 per
configuration**), with zero failures, skips, compiler warnings or sanitizer findings. These are
the final M1 results, superseding the previous M1 attempt's counts; they are not additional
physical acceptance. ARM64 iOS12 `-Werror` syntax checking passed for the core and native integration.
Logs and incremental source hashes are ignored under `local/stage4c3d/presence-m1-settlement/`.
No H1 implementation, transport, diagnostic or artifact changes are included.


### Best-effort diagnostics: permanent transport independence

Native startup logging no longer scans/counts historical files or refuses after eight logs.
Existing evidence is never automatically deleted; no replacement file-count limit or manual
cleanup prerequisite is introduced. Per-launch queue, rate and byte bounds remain diagnostic
resource limits only. Missing directories, create/write failures and exhausted diagnostic
buffers cannot downgrade valid lobby transport. The Bootstrap diagnostic-availability gate is
removed for all functional modes; networking authorization, LAN policy, lifetimes, permits,
queues, identity and presence rules remain unchanged. Log-dependent optional diagnostics may
still be unavailable; that is distinct from multiplayer activation. Reserved legacy status
ordinals remain stable. Future builds must preserve this policy: diagnostic infrastructure
must never silently disable functional multiplayer. Historical eight-file/manual-clear records
are superseded for current operation.

Focused verification: `run_host_tests.sh {normal|asan|tsan} --diagnostics` passes385 checks
per configuration (startup8/16/100 files with preserved contents, unavailable directory,
injected creation failure, receive-only/bidirectional activation without logging,
bidirectional activation during injected write failure, and mid-session write failure/recovery).
The standalone logger suite passes in all three configurations, including100 retained files,
normal recording, bounded queue/byte-cap drops and rate limiting. Zero final failures, skips,
compiler warnings or sanitizer findings. No accepted transport/presence matrix rerun.
Logs reside in ignored `local/diagnostic-independence/`; no IPA prepared.


### Presence-correction-2 physical gathering-hall checkpoint (December 3, 2026)

**Operator-confirmed:** mutual discovery/rendering, sustained remote presence, bidirectional
movement/animations, PSP normal leave/rejoin, native normal leave, and disappearance of the
native hunter on PPSSPP after native Wi-Fi loss. Native logging worked with eight historical
logs retained. Unexpected PSP disconnection as seen by native is **untested**. The current
working hall is the baseline for quest development; it is not unrestricted gameplay acceptance.
The false native hall-history departure message remains OPEN despite continued visible motion.

**Offline reconciliation:** native `mhnet-native-20261203T211041Z-36695.log` and
`mhnet-txfidelity-20261203T211117Z-36695.bin` were found in Downloads; both named PPSSPP logs
and the named late PCAP were found on Desktop. The hunter JSONL211315/36695 and earlier native
log210819/36687 were not found there or in project local evidence. Missing records are coverage
limits, not failed physical tests. An additional existing early PCAP
`mhnet-presence2-20261203-161005.pcap` was located and analyzed separately.

The early PCAP spans21:11:16.306606–21:17:52.263723 UTC (395.957s):1947 PSP-to-native and1514
native-to-PSP UDP records. The supplied late PCAP spans21:21:21.540316–21:22:29.622171 UTC
(68.082s):338 and188 respectively. They cover different sessions. Respective PPSSPP
`PdpRecv[1:10000]` logs independently report1514 and188 native datagrams. This is aggregate
host/PPSSPP receive corroboration, not individual payload proof for every packet. Native final
successful sends are1516 in generation1 and190 in generation2; capture windows are incomplete,
so the two-count differences do not establish loss. Generation2 also records259 destination
errors, consistent with a disrupted session but insufficient to assign the Wi-Fi action's exact
boundary without an operator timestamp. It is not evidence of a codec defect.

The accepted standalone `mhnet_send_fidelity_check` passes in default full-evidence mode:
242-byte native input ->206-byte PSP/socket payload, destination192.168.1.215:10000.
The existing pcap_match tool finds two exact early payload arrivals at21:11:17.342651/.664492
UTC, corroborated by PPSSPP206-byte receives beginning21:11:17.373. Repeated bytes prevent
unique syscall-to-arrival attribution. The late PCAP also contains two matching bytestrings;
these are a later session and must not be attributed to the recorded earlier send. No native
port20001 datagrams, relevant fragments or truncated records were reported by that matcher.
Native totals:2012 delivered, zero truncation,176 fresh presence credits,19 retained original
timeouts and2 compatibility expirations. Roster2->1 occurs in both generations; these are
observed outcomes, not proof of the history-message source or of unexpected PSP disconnect.
Generation1 has graceful close1; final counts have local_closes2/terminal2, uncertain0.
The native log identifies versionpresence-correction-2,37 installed selectors, effective mode3,
verified hunter hook activation and120-second completion/write-success breadcrumb. JSONL
contents themselves remain unavailable. Log text alone cannot reprove eight retained files;
that retention fact is operator-confirmed.

**Notification investigation / correction BLOCKED:** the verified601-update branch increments
at100228EC0..ECC, compares601 atED0, resets atED8 and calls the deletion facade at100228EE0.
The facade100457120 obtains sharedManager then invokes deletePlayer:; no history enqueue is
in that wrapper. Existing native code/independent executable disassembly identifies a separate
history producer:10022A9E4 obtains an identity through10000F930, searches the internal roster,
and calls Cockpit10038598C with name=record+0x10 and event-kind3 at10022AAA4, before game
removal10022D7F0 at10022AAB0. Other history calls exist at10022B8B8/B8D8 for status transitions
(kinds1/2). The observed false message has not been attributed to one of these producers;
there is no demonstrated direct timeout->history call edge. Do not globally suppress messages
or infer that kind3 always denotes this retained-timeout case. The exact missing observation is
the history producer's caller/kind/peer identity at the false message, correlated with the current
retained ticket and actual removal outcome. The absent hunter file might narrow removal timing
but does not directly instrument Cockpit. No speculative hook, production change or new runtime
diagnostic was added. A narrowly bounded extension at the identified history producer would
require separate implementation/review if existing records cannot establish that attribution.

**Verification:** canonical outgoing checker PASS; accepted offline PCAP decoder and payload
matcher reused. No code changed, so no transport/presence regression suites were rerun. Existing
normal/ASan/TSan results remain applicable to unchanged production code. This checkpoint does
not claim notification closure or a physical PASS for untested silence/disconnection cases.
Local reconciliation output and hashes: `local/stage4c3d/presence2-final/` (ignored).

**Next quest increment (not implemented):** select one fixed two-player quest-post/join path
from existing handlers/schemas and map its exact native/PSP fields and transition messages before
enabling families. Implement only that proven posting/joining exchange first, with an offline
fixture that reaches matching quest selection on both ABIs. Then map transition/session authority
and port20001 packet grammar before replacing its consume/drop path with narrowly permitted
native PDP delivery using the existing PdpTransport/PdpBridge lifetime/routing machinery.
Native TCP selectors currently remain unsupported (mhnet_native.mm gameplay TCP block);
reuse portable ptp_transport.cpp behind a native ABI adapter only after the game's required
open/listen/connect/accept/send/receive/close sequence and buffer ownership are established.
Do not conflate working hall UDP with working quest transport. The smallest eventual physical
goal is one fixed quest, two hunters joining and entering it; no quest implementation or broader
family enablement is authorized by this checkpoint. Preserve the current hall as baseline.


### False departure-history follow-up — committed baseline74d11da

Baseline verified:74d11dac841f337ed98dfe66a72ea45e3aa31490; clean working tree before
this follow-up. Production correction remains BLOCKED on notification attribution, not on
transport or presence validity. No production source, hook, timer or codec was changed.

A bounded additional disassembly of the exact presence-correction-2 executable establishes:
Cockpit10038598C is a five-entry queue;100385A04..A10 copies18 name bytes from actual x1,
100385A14 stores the actual w2 event kind, and100385A18..A20 sets the pending flag0x80.
It does not store the participant's16-byte alias, inspect Adapter presence or decide whether
removal was retained. Thus name-only matching in that queue would be unsafe for reincarnation
or slot reuse. This confirms an enqueue mechanism, not which event produced the operator's
reported text or its exact localized wording.

-10022AAA4 calls it with kind3, name=matched internal roster record+0x10; the callback obtains
 its16-byte identity through10000F930 (a copy from100755B44), searches the current internal
 roster, enqueues only if found, then calls10022D7F0. Its Cockpit return site is10022AAA8.
-10022B814 handles a participant update. After identity matching, it compares existing status
 at record+0xE1 with the incoming status at stack+0xD1. New status5 emits kind1 at10022B8B8;
 old status5 changing to another value emits kind2 at10022B8D8. Equal status emits neither.
 These paths retain the matched record in x19 and then copy the incoming participant state.
-The join producer10022A9B0 emits kind0. These sites are not interchangeable with the
601-update deletion facade100228EE0/returnEE4. No direct static timeout-to-history edge has
been established. The exact false producer, localized event meaning and relationship to the
retention decision remain unconfirmed; none is silently promoted from candidate to root cause.

Evidence locations were rechecked: the native36695 log and fidelity binary are now under
`local/archive/native-diagnostics/`. Only the earlier36580 hunter JSONLs were found there;
211315/36695 was not found in archive, stage4c3d, Desktop or Downloads. Existing runtime
records do not observe the Cockpit enqueue arguments, so re-running their analyzers cannot
resolve this missing attribution. No historical evidence was deleted or overwritten.

**One proposed diagnostic experiment (not implemented or run):** extend the existing default-off
hunter observer at the common enqueue entry10038598C, using the established exact-target static
trampoline/complete register-preservation approach. Observe without filtering or suppressing
messages: actual caller LR, w2 kind,18 name bytes from x1, generation and timestamp. For the
verified callers recover the actual16-byte alias from x21 at return10022AAA8 and x19 at
10022B8BC/B8DC; unknown callers stay unattributed. Capture the corresponding native status,
slot and current identity-bound ticket/incarnation/receive lifetime, credited/watching/departed/
retired flags and silence count through a bounded nonblocking Adapter observation. An unavailable
read/lock must mark attribution incomplete, never change notification or networking behavior.
Use the existing120-second/1024-record immutable capture/writer; preserve existing hooks and
accepted diagnostic infrastructure rather than add a second logger. Verify the new site's
instruction/ABI and machine-state cases before any separately authorized artifact preparation.
In one natural hall session record the false message's visual time while peers remain active,
then one normal PSP departure within the same window. Accept attribution only when the actual
enqueue caller/kind/name/full identity and retention state correlate with the false display;
compare the genuine departure event. Missing critical reads, collisions or early completion make
that observation inconclusive. This could accompany a separately authorized later build; no
repeat of the accepted transport experiment or request for a standalone IPA is made here.

**Verification/status:** focused static analysis only; production code is unchanged, so no
regression suite or ARM64 compilation was justified. Hook/ABI/sanitizer verification becomes
necessary if the proposed observer or a proven correction is implemented. Physical notification
acceptance remains pending. Existing gathering-hall/presence functionality is preserved.
**OPEN, deferred:** an item gifted from native iPad cannot be received by PSP; recorded only,
not investigated. Quest posting/joining remains the next major stage; no Stage4D work started.


### Implemented notification attribution observer — physical observation pending

The previously proposed common-enqueue observer is implemented, without suppression, as
`4C.3D-notification-attribution-1`. It adds event15 at10038598C, displacing only verified
`mov x8,#0`. Actual LR/kind/raw18-byte name and monotonic time are captured. Caller/kind
and x1==record+16 must match verified producer context, an exact current LobbyNet roster
address and a unique16-byte identity; no display-name matching occurs. Unmapped, unavailable
and duplicate-identity events are explicitly recorded. Notification events bypass the loader's
one-identity filter so an unresolved/other-identity message is not lost.

A diagnostic-only Adapter try-lock snapshot records current peer generation/incarnation,
receive generation/epoch/revision, silence and pending/credited/watching/departed/retired/
receive-eligibility flags. It never mutates presence or networking state; busy/stale contexts
are explicit. Producer/current Adapter observations do not establish the original incarnation
of a previously queued game callback. No expiration reason is fabricated from a retired flag.
The existing120-second/1024-event window covers a false event followed by normal PSP leave
at60–90s; capacity/session/error completion can shorten it. There is no automatic rearm.
The async writer adds a supplemental object keyed by notification_sequence, preserving the
existing event record and exposing raw name bytes as hex. Header/footer counts exclude
supplemental objects. Fixed writer heap bound4,202,496 bytes; no allocation/I/O/wait is added
to the observer. Capture-lock -> Adapter try-lock cannot wait for Adapter state; no inverse
Adapter -> capture path is introduced. Existing process-lifetime callback/Writer publication,
errno preservation and callback-revocation protection remain intact.

Focused normal, ASan/UBSan and TSan each pass96 hunter observer +50 diagnostic presence
snapshot +23 writer checks (169/config), zero final failures/skips/compiler warnings/sanitizer
findings. Covers same-name distinct identities, duplicate alias ambiguity, unknown callers,
wrong producer pointers, unavailable name reads, post-window immutability, current/retired/
reincarnated peers, lifetime/session invalidation, concurrent retirement and full-capacity
supplemental serialization. The15-hook machine-state model passes60 disabled/enabled/revocation
cases. Production arm64 iOS12 build passes -Werror. Accepted transport/presence matrices were
not repeated; original logic is unchanged except the additive read-only diagnostic snapshot.

Unsigned IPA/config/report/protocol/hashes are under ignored `local/stage4c3d/notification-attribution-1/`;
the IPA itself is `local/stage4c3d/MHFU_mhnet_notification_attribution_1_update_uuid_ipad.ipa`.
Info.plist/app identity and load commands/UUID remain unchanged; all42 production patches
and original14 hook instructions/trampoline bodies are preserved. The added400-byte RX cave
extent, hook-count metadata14->15 and new notification branch account for every executable
difference. Only executable and MHNet dylib archive members change; all CRCs/member comparisons
pass. Previous accepted presence-correction-2 artifact is preserved. Existing configuration is
byte-identical and needs no replacement. Native logging/UDP independence is unchanged; optional
evidence storage can fail without affecting gameplay. No signing/installation/physical test done.

**Operator-confirmed additions:** equipment renders correctly on both iPad and PSP. Native
hunter can accept a quest, but PSP quest board does not show it (OPEN; not investigated).
Native-to-PSP item gifting remains OPEN/deferred. No individual quest packets were investigated
and no quest implementation began. False-notification root cause and any suppression remain
OPEN until the bounded observation correlates actual producer/kind/identity/retention state
with the displayed false message and a subsequent legitimate departure.


### Stage4D.0 shared protocol decision

Retain MHNet; reuse shared header/D/B/X/body-grammar translation with explicit schema exceptions,
not universal opaque forwarding. Next Stage4D.1 targets one quest-post/join workflow; native
20001 and real native PTP remain later required integration, not already working transport.
Latest notification experiment is operator-reported **inconclusive**, with no false notification
reproduced despite repeated timeout retention. Notification defect stays OPEN/low priority;
retain the optional uncommitted observer and proceed toward quest posting. Gifting stays deferred.
See [shared protocol assessment](STAGE4D0_SHARED_PROTOCOL.md) for evidence and concrete next steps.
