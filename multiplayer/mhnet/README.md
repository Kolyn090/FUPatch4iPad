# MHNet standalone core, experimental hall codec, owned real PDP bridge and active hall diagnostic — Stage 4B.6.1

**Current native checkpoint:** [Stage 4C.3C.1A UDP lifetime synchronization](../docs/STAGE4C3C1A_UDP_LIFETIME_SYNC.md) is implemented and awaiting review; 1B accounting and full receive-only acceptance remain pending. No physical receive-only or mutual visibility result is claimed. Earlier stage summaries below are historical.


Implemented: dependency-free C++17 values, identity/room/registry services, a 17-schema lobby codec, offline PRO control, simulated PDP/PTP, diagnostic framing, a single-owner session coordinator and a test-only multi-participant integration harness. CMake builds the platform-neutral static core and ten original test executables; supported POSIX builds also add a separate TCP control library and one test executable with scripted and loopback CTest entries. This is separate from the Python patcher and TypeScript GUI; no repository-wide build system or package dependency was added.

The [Stage 3D contracts](../docs/IMPLEMENTATION_PLAN.md) remain the baseline. The control owner has completed Stage 4B.1 loopback validation, and the diagnostic client has completed Stage 4B.2 actual PRO control-plane validation including delayed same-process reconnect, as manually reported outside the sandbox. Sandbox sanitizer runs skipped real loopback. Real data I/O, workers, callbacks, native hooks, GUI integration and game execution are **not implemented**. Neither library nor tests load proprietary binaries. No PPSSPP implementation was copied, and licensing/notices are unchanged. Offline correctness alone does not establish actual registration. The separately recorded [manual Stage 4B.2 experiments](../docs/STAGE4B_PRO_EXPERIMENT.md#completed-control-plane-validation) do verify restricted PRO control-plane operation, including delayed same-process reconnection; they do not establish native MHFU-to-PPSSPP gameplay interoperability or Gathering Hall readiness.

## Structure and build

```text
multiplayer/mhnet/
├── CMakeLists.txt
├── README.md
├── include/mhnet/
│   ├── types.hpp
│   ├── identity.hpp
│   ├── registry.hpp
│   ├── room.hpp
│   ├── lobby_codec.hpp
│   ├── pro_protocol.hpp
│   ├── control_socket.hpp
│   ├── pro_control.hpp
│   ├── transport_types.hpp
│   ├── pdp_transport.hpp
│   ├── ptp_transport.hpp
│   ├── gameplay_framer.hpp
│   └── session.hpp
├── src/
│   ├── identity.cpp
│   ├── registry.cpp
│   ├── room.cpp
│   ├── lobby_codec.cpp
│   ├── pro_protocol.cpp
│   ├── control_socket.cpp
│   ├── pro_control.cpp
│   ├── transport_types.cpp
│   ├── pdp_transport.cpp
│   ├── ptp_transport.cpp
│   ├── gameplay_framer.cpp
│   └── session.cpp
└── tests/
    ├── test_support.hpp
    ├── identity_tests.cpp
    ├── registry_tests.cpp
    ├── room_tests.cpp
    ├── lobby_codec_tests.cpp
    ├── pro_protocol_tests.cpp
    ├── pro_control_tests.cpp
    ├── fake_transport.hpp
    ├── allocation_failure.hpp
    ├── native_slot_model.hpp
    ├── pdp_transport_tests.cpp
    ├── ptp_transport_tests.cpp
    ├── session_tests.cpp
    ├── control_socket_tests.cpp
    ├── loopback_control_fixture.hpp
    ├── integration_harness.hpp
    └── integration_tests.cpp
```

Run from the repository root using existing tools:

```sh
cmake -S multiplayer/mhnet -B multiplayer/local/build/mhnet -DCMAKE_BUILD_TYPE=Debug
cmake --build multiplayer/local/build/mhnet
ctest --test-dir multiplayer/local/build/mhnet --output-on-failure
```

All generated archives, executables, CMake files and test logs stay in already ignored `multiplayer/local/`. CMake minimum is 3.16; there is no download/install step. `BUILD_TESTING=OFF` builds only the library. Clang/GCC warnings are `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion`; MSVC uses `/W4`. C++ extensions are disabled.

Verified on installed macOS tools: CMake/CTest 4.4.4, Apple Clang 17.0.0, host x86_64. The Stage 4A.2 checkpoint passed with **zero compiler warnings**: identity **12,689**, registry **264**, room **686**, codec **6,379**, totaling **20,018** checks. These four suites remain unchanged; current Stage 4A.3 results are below. Checks remain enabled with `NDEBUG`; these are synthetic assertions, not networking results. Other platforms/architectures were not built.

## Public values and pure operations

`types.hpp` defines MAC6, alias16, group8, product9 and IPv4-address4 as fixed-width byte arrays, a uint64 generation, room family/index, symbolic `Status`, peer config/entry and owned snapshot. These are C++ values, not packed wire/native-game structures or a finalized C ABI. A future C wrapper can copy bounded values; no hook signature is defined here.

`encode_unicast` / `decode_unicast` preserve MAC byte order and require 12 lowercase ASCII hex bytes plus four NULs. Zero, multicast/broadcast-as-unicast, uppercase/nonhex/padding errors and wrong widths reject. `encode_broadcast` / `decode_broadcast` separately convert FF6 and twelve ASCII X bytes plus four NULs. Pure encoding implies no membership. Raw overloads validate widths/nulls; failed conversions leave output unchanged.

`validate_product` accepts only `ULUS10391` (nine bytes). `format_room` / `parse_room` use explicit Q/A and index 0..23 to produce exactly eight bytes without NUL: `MHP2Q000`..`MHP2Q023`, `MHP2A000`..`MHP2A023`. Index is uint32 to reject before narrowing. No HR/code/bit30/modulo conversion, family meaning, displayed numbering or backend join is inferred.

## Registry operations and ownership

`PeerRegistry::create(localConfig, ownedPointer)` validates and copies explicit local MAC/alias/IPv4/nickname. Configuration is immutable for that instance's lifetime; changing it requires a new instance. Nicknames contain 1..127 printable ASCII bytes. IPv4 validation checks first octet 1..223 only: no routing/subnet/reachability claim. Socket ports are not registry identity fields.

| Operation | Contract |
|---|---|
| `begin_membership` | Inactive→active; increment and return generation. Initial generation 0 reserves local only; active begin fails unchanged |
| `connect` | Current active generation; canonical alias and owned metadata, maximum four active peers including self. Exact duplicate **remote** CONNECT is idempotent; local CONNECT always rejects |
| Collision checks | Conflicting full-MAC metadata, last-five MAC collisions and duplicate IPv4 ambiguity reject without replacement. Retiring identities/endpoints remain reserved until release |
| `lookup_active`, `alias_for_unicast`, `mac_for_unicast` | Current active membership required; unknown/retiring/broadcast cannot resolve as a unicast peer |
| `remove` | Active remote→retiring; unicast fails immediately. Local/missing/repeated removal rejects. No game index is assigned or renumbered |
| `lookup_reference` | Current-generation active/retiring identity only; intended future removal references, never transport-send authorization |
| `release_retiring` | Explicitly discard a completed retiring reference; owner must finish associated uses/old operations before reuse. This performs no transport cleanup |
| `leave` | Active→inactive; increment generation and clear remotes/retiring, retaining local config |
| `reset` | Increment generation and clear/deactivate, including an already inactive registry |
| `snapshot` | Owned copies of all values/nicknames, local first with separate retiring entries. Snapshot order is not a game index |

Tokens are scoped to their registry instance. Stale tokens reject on mutations and membership lookups; uint64 wrap rejects rather than reuses. Future context/session owners must scope events to the correct instance as well as generation and serialize calls. There is no concurrent-access guarantee, event dispatcher or background worker.

Explicit bounds: **three active remotes and three retiring references**. Removal at the retiring limit returns `capacity_reached` unchanged; no silent eviction. Release completed references or leave/reset to invalidate the generation. A retiring peer cannot reconnect until release or a new generation. Reuse after release is an explicit caller-authorized membership update; no data packet can create membership. Automatic collision recovery or game reconnect policy is absent.

Internal vectors reserve their limits at creation. Failed validation cannot partially mutate state or outputs; allocating operations report `resource_exhausted` on allocation failure. Snapshots/entries are copied, with no mutable borrowed views. A future owner must separately close connections, drain queues, publish events and prevent late operations before reuse; these services do not exist in this checkpoint.

## Coverage and checkpoint boundary

- Identity: golden bytes, all 256 values in each unconstrained MAC position, all 128 permitted first bytes, invalid multicast/zero/broadcast, case/characters, every nonzero padding byte, widths/nulls, broadcast separation and last-five collision examples.
- Registry: local immutability, duplicates, metadata/MAC/IP conflicts, both caps, membership lookups, removal/release, generation invalidation/stale events, copied output independence and unchanged state on failure.
- Rooms: all 48 selections, four exact boundary names, product/width/family/index/suffix/case/padding failures and rejection of representative legacy HR/code/bit30 values instead of modulo mapping.

Foundation behavior is unchanged. Retirement/release remain registry-local; networking and a native C ABI are absent. The codec tests now inject allocation failures locally; uint64-lifetime exhaustion is not exercised as a runtime scenario. Later schema/runtime blockers remain.

## Stage 4A.2 codec interface and implemented policy

`lobby_codec.hpp` exposes `translate_lobby_record` (one complete record), `translate_lobby_datagram` (prefix plus complete records), `LobbyDirection`, `LobbyContext`, borrowed `LobbyInput`, owned `LobbyBytes`, structured `LobbyResult`, and `SyntheticLobbyRecordStream`. Direction selects PSP→native or native→PSP. Results contain a symbolic status, offset and record count; failures report zero records and leave output unchanged. Stateless offsets are input-relative; stream failures identify the current fragment position at detection.

Only five statuses were appended: `malformed_record`, `unsupported_schema`, `missing_membership`, `truncated`, `too_large`. Foundation status ordinals and implementation/tests remain unchanged. Identity, stale generation, capacity, allocation and argument/state errors use existing statuses. No native numeric mappings are invented.

| Approved rows | Exact body handling |
|---|---|
| 0/1/2/3/7/13/14/16/18/19/21/29/31/37 | Exactly empty; extra bytes reject |
| 22: family 1/kind 0x10/key 0x6507 | One identity, PSP body 10 ↔ native 18 |
| 24: family 1/kind 0x10/key 0x6609 | Two identities in order, PSP 20 ↔ native 36 |
| 27: family 1/kind 0x10/key 0x660B | One identity plus unchanged count 0..4, PSP 11 ↔ native 19 |

Dispatch uses the complete family/kind/key tuple. All 21 other rows reject: SPECIAL_HANDLING20/23/32 and UNKNOWN4/5/6/8/9/10/11/12/15/17/25/26/28/30/33/34/35/36. There is no opaque/scalar/descriptor/minidata fallback. In particular0x6402/0x6404 and ordinary row 28 remain unsupported. The structural row 28 fixture is inspected only in test code; no production bypass exists.

Fixed headers map20↔30 bytes and MAC6↔alias16; nested bodies map `BE16(8)+MAC6+aux2` ↔ `BE16(16)+alias16`. PSP auxiliary bytes are ignored only in these three grammars; reverse emits zeros. Canonical inputs round-trip exactly; nonzero auxiliary inputs round-trip semantically. Body lengths are recalculated while transaction/status (including high bits), supplied repeat, opaque byte and FF FF sentinel are preserved. Constructor repeat defaults are not enforced. Byte-wise BE operations avoid packed structs and unaligned casts.

### Membership and explicit permissions

The codec takes `const PeerRegistry&` and never changes/reorders membership. Context generation and external source MAC must resolve to active membership. Header unicast uses active lookup; broadcast reuses the exact broadcast codec. Outer transport fan-out is outside this API and independent of inner destination. No participant indices or game authority are inferred.

Research does not settle source-self filtering or retiring-field permissions for every game state. Defaults are **remote source and active nested identities only**. Local sources require `allow_local_source=true` for a known outbound/synthetic context. A retiring nested identity requires a caller-attested `LobbyRetiringPermit` naming an approved key, identity slot and MAC. At most two permits are accepted; invalid/duplicate slots reject. Only an exact permit enables `lookup_reference`; it cannot authorize a retiring source/header destination or create an unknown member. These conservative adapter permissions are not recovered removal-message semantics or automatic authorization for future native callers.

### Bounds and transactional publication

Source/target bodies are limited to 768 bytes, overridden downward by exact schemas. UDP payloads are at most8,192 bytes including the prefix. Records require exact consumption; UDP requires a prefix and at least one full record. Reads/arithmetic are bounded before allocation/copy. Whole output is staged; valid+malformed/unsupported input publishes nothing. Truncated UDP has no carry-over.

All four sequence bytes remain unchanged, including zeros, repeats and near-wrap values. There is no deduplication, renumbering, retransmission or receiver progression model. Future transport must reserve the entire converted datagram atomically before send admission; no transport queue is implemented here.

### Synthetic stream behavior

This accepts **record fragments only**, with no sequence-boundary guessing or real TCP protocol. At most eight `(generation,source,direction)` keys are stored; the constructor can lower the cap to 1..8. Each key retains one bounded incomplete source record. Each feed accepts/emits at most8,192 bytes, processes combined records in order and publishes that feed transactionally. Header/schema/length failures cannot accumulate arbitrary advertised sizes.

An error clears pending bytes and poisons only the affected existing key until `reset(context)` or `reset()`. Previous successful feeds cannot be recalled. `finish` rejects partial header/body EOF, closes a complete stream and requires reset before reuse. Permissions are fixed for a key; changing them without reset rejects. Before feed/finish, obsolete-generation or inactive-source state is discarded. Registry lifetime must exceed harness lifetime; owners must reset on identity incarnation changes not represented by a membership generation. No callbacks or concurrent use are supported.

### Codec tests and sanitizers

Tests cover all 17 schemas both ways, all 21 rejections, header fields/high bits, widths/identity order/counts, membership/permits, canonicalization, null/truncated/malformed input, exact aggregate limits, transactional failures, allocation failure, in-place output, every representative split, byte-at-a-time input, EOF/isolation/reset and resource limits. Golden row 22 payloads match **34 and52 bytes**. Row28 fixtures are 27/37 bytes and reject in the ordinary codec. Valid exact8,192-byte source/target boundaries pass; aggregate expansion beyond the cap rejects.

The installed AddressSanitizer+UndefinedBehaviorSanitizer toolchain also passed **4/4 suites**, with zero compiler warnings or sanitizer findings:

```sh
cmake -S multiplayer/mhnet -B multiplayer/local/build/mhnet-sanitize -DCMAKE_BUILD_TYPE=Debug \
  '-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer' \
  '-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address,undefined'
cmake --build multiplayer/local/build/mhnet-sanitize
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir multiplayer/local/build/mhnet-sanitize --output-on-failure
```

Allocation fault injection exists only in the codec test executable, never the library or other suites. No dependency was installed/copied. Full hall compatibility remains blocked by unsupported descriptor/minidata/roster schemas, authority/session semantics and native runtime verification. Stage 4A.2 stopped before PRO control; the separately scoped Stage 4A.3 checkpoint follows.

## Stage 4A.3 PRO wire interface

**CONFIRMED:** packed records and ordering were checked against pinned PPSSPP `454387f4a924164475cdc289d389fe8e4373039f` and aemu_postoffice `5605688fa5b5c8d44934b726a01e0a4cb938bb50`: [packet definitions](../references/ppsspp/ext/aemu_postoffice/adhocctl/packets_v1.h#L24-L111), [PPSSPP definitions](../references/ppsspp/Core/HLE/proAdhoc.h#L676-L749), [peer-before-BSSID ordering](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L849-L908), and the existing [server](../analysis/psp/SERVER.md) / [client](../analysis/psp/CLIENT.md) evidence. No new reference was imported. MHNet code was independently authored from these contracts.

`pro_protocol.hpp` provides pure `encode_pro_command`, `encode_pro_login`, `encode_pro_connect`, `encode_pro_chat`, exact-record `decode_pro_server_record`, and `ProServerParser`. Inputs are borrowed `ProInput`; bytes and variant records are owned outputs. Failed pure operations leave output unchanged. Six statuses were appended after existing values: `unsupported_opcode`, `stale_operation`, `timeout`, `transport_failure`, `cancelled`, `would_block`; no PSP/native numeric error mapping is implied.

| Direction | Opcode / record | Exact size | Fields after opcode: offset/width |
|---|---|---:|---|
| Client→server | 0 PING | 1 | None |
| Client→server | 1 LOGIN | 144 | MAC 1/6, nickname 7/128, product 135/9 |
| Client→server | 2 CONNECT | 9 | Group 1/8 |
| Client→server | 3 DISCONNECT | 1 | None |
| Client→server | 4 SCAN | 1 | None |
| Client→server | 7 CHAT | 65 | Message 1/64 |
| Server→client | 2 peer CONNECT | 139 | Nickname 1/128, MAC 129/6, IPv4 135/4 |
| Server→client | 3 peer DISCONNECT | 5 | IPv4 1/4 |
| Server→client | 4 SCAN result | 15 | Group 1/8, BSSID 9/6 |
| Server→client | 5 SCAN_COMPLETE | 1 | None |
| Server→client | 6 CONNECT_BSSID | 7 | BSSID 1/6 |
| Server→client | 7 CHAT | 193 | Message 1/64, nickname 65/128 |

IPv4 is copied as four network-order bytes, with no host integer casts. There is no generic length prefix or transaction identifier. Server opcodes 0/1 and all values outside 2..7 reject; a client PING is not a server pong.

**PROPOSED MHNet policy:** outbound LOGIN reuses unicast MAC and `ULUS10391` validation and requires 1..127 printable ASCII nickname bytes; CONNECT reuses all 48 explicit Q/A room selections. CHAT accepts 0..63 printable ASCII bytes, avoiding silent loss of a 64th byte in the external client's string handling. Fixed fields are zero padded; oversize, embedded NUL and nonprintable input reject rather than truncate. CHAT encoding is pure and is never queued automatically. Inbound fixed strings stop at the first NUL or field boundary; nonzero padding is ignored and full-width nonterminated fields are bounded. Decoding preserves raw metadata, including unsupported groups and identities that may later fail registry admission. It is not a membership validator.

### Control stream parser

**PROPOSED:** defaults/hard ceilings are 4,096 input bytes and 64 decoded records per feed, configurable downward. A fixed 193-byte scratch array retains at most 192 incomplete bytes between feeds. Combined records and arbitrary fragments preserve order. Successful feeds replace the output vector with owned records, including an empty vector for an incomplete/empty feed. Decode and parser offsets are input-relative; parser failures identify the detection position, not a transaction ID.

Each feed stages output and pending bytes. Failure publishes no new records and leaves the caller's prior output unchanged; the standalone parser discards pending bytes and becomes unusable until `reset()`. Events from earlier successful feeds cannot be recalled. Unknown opcodes have no resynchronization. `finish()` rejects partial EOF (`truncated`), closes an otherwise complete parser, and requires reset before reuse. These client limits are separate from the pinned server's 1,024-byte receive buffer.

## Stage 4A.3 offline control lifecycle

`pro_control.hpp` exposes `ProControl`, copied snapshots, typed `ProControlEvent` values, monotonic connection/operation/write tokens, `ProControlOptions`, and explicit time/write/input seams. Calls are single-owner, synchronous and callback-free. Control owns no socket or registry. `MembershipGeneration` is supplied by the coordinator at join and stamped locally on events; **it is absent from wire records**.

```mermaid
stateDiagram-v2
    [*] --> Disconnected
    Disconnected --> TransportEstablished: transport_established
    TransportEstablished --> LoginQueued: login
    LoginQueued --> LoginSent: all 144 bytes written
    LoginSent --> ScanPending: scan
    ScanPending --> ServerResponsive: SCAN_COMPLETE
    ServerResponsive --> ScanPending: scan
    LoginSent --> JoinPending: join
    ServerResponsive --> JoinPending: join
    JoinPending --> BackendJoined: CONNECT_BSSID
    BackendJoined --> Leaving: leave / invalidate membership
    Leaving --> Disconnected: DISCONNECT fully written
    JoinPending --> Cancelled: cancel
    ScanPending --> Cancelled: cancel
    LoginQueued --> Cancelled: cancel
    LoginQueued --> Failed: timeout or transport loss
    JoinPending --> Failed: timeout or protocol failure
    ScanPending --> Failed: timeout or protocol failure
    Cancelled --> Disconnected: close old transport then reset
    Failed --> Disconnected: close old transport then reset
```

The diagram shows principal transitions; transport loss/reset applies to every live phase. TCP establishment is not registration. LOGIN completion emits a **local write outcome**, not a server acknowledgement. The protocol has no LOGIN ACK, leave ACK or pong. A fully written scan followed by valid SCAN_COMPLETE establishes responsiveness even with zero results. A BSSID is accepted only after the full CONNECT request in join-pending state; it establishes backend group membership, not native authentication, game authority, participant indices or hall readiness. Scans and new joins while joined reject instead of triggering the server's invalid-state logout behavior.

### Fake writes, time and terminal outcomes

`pending_write(connection,out)` returns an owned unsent suffix. `report_write(token,result)` advances only the front record; its token includes connection, record and current offset. Replayed offsets, old connection receipts, excess lengths and inconsistent disposition/error combinations reject unchanged. Partial writes never interleave with the next record. Would-block and zero progress return `would_block`, retain the suffix and do not spin. A complete LOGIN changes phase only after byte 144. Reserved outcome space prevents event backpressure from replaying already reported written bytes. If staging a receipt returns `resource_exhausted`, retry that **same receipt without writing bytes again**, or close/reset; the state has not consumed it. Transport failure preserves the supplied signed diagnostic error and clears queued writes.

`advance_time(now_ms)` supplies all time. The owner advances a nondecreasing uint64 clock before reporting I/O; no sleeps or wall clock are used. Defaults are **2,000 ms heartbeat** and **5,000 ms login/write/scan/join deadlines**, configurable positive values. Login deadline begins at transport establishment; write deadline at record enqueue (partial progress does not extend it); scan/join deadline at request creation. Deadline comparisons use bounded unsigned differences, avoiding addition overflow. One queued PING at most is scheduled after login; cadence restarts on its full write. There is no catch-up burst, pong timeout, generic receive-idle failure or automatic reconnect. These are proposed client deadlines, separate from the pinned server's 15-second no-input and 30-second pre-login limits and native game inactivity units.

Validation failures leave state and outputs unchanged. `transport_failed`, accepted write-failure notifications, `receive_eof`, cancellation and timeout ticks return `ok` when processed; inspect typed outcomes/snapshot for terminal status. Clean EOF means `transport_failure`; partial EOF means `truncated`. `receive` returns protocol/state errors while committing a terminal failure. Each active operation gets at most one terminal `ProOutcome`; an idle loss has no invented operation outcome. A failed/cancelled instance rejects further old-connection I/O.

### Scans, membership and resource ownership

Scan results accumulate provisionally, retaining the last completed publication until SCAN_COMPLETE atomically replaces it. Exact `(raw group,BSSID)` duplicates coalesce in observation order; the same group with different BSSIDs remains distinct. Unsupported groups remain raw observations with no `supported_room`. There are no inferred room labels, populations, HR mappings or Q/A meanings. Cancellation/timeout discards provisional results.

Peer CONNECT/DISCONNECT events can precede BSSID after CONNECT is fully written, and continue while joined. The event boundary carries copied wire metadata plus local connection/join/generation tags. The eventual coordinator must check its own current context and apply admission to `PeerRegistry`. The test-only consumer exercises exact duplicate idempotency, full/last-five MAC conflicts, endpoint ambiguity and four-peer capacity. DISCONNECT is IPv4-only: resolve exactly one active remote or reject unknown/ambiguous input unchanged. BSSID is separate metadata and never adds a participant. No second roster or game-index assignment exists.

| Proposed bound | Default / hard ceiling | Exhaustion behavior |
|---|---|---|
| Outbound owned record storage | 1,024 bytes / 16 records | Reject admission unchanged; full owned buffers count even after partial writes |
| Control events | 128 | Ordinary events use at most 126; two slots reserve terminal outcome + membership invalidation |
| Distinct scan observations | 64 | No eviction or unsupported-group auto-admission |
| Parser feed / output | 4,096 bytes / 64 records | No partial feed publication |

Options may lower these bounds (events minimum 4); invalid options reject transport establishment. Storage is bounded, though C++ containers may reserve allocator capacity beyond their logical element count. Snapshots and drained events are owned values. `drain_events` replaces the caller's vector and removes queued events. State updates stage a bounded candidate, with `resource_exhausted` on allocation failure.

At the control boundary, event-capacity/allocation/parser-output-cap failures accept **none** of the current input; retained fragments and semantic state remain unchanged. Drain events and retry the exact feed, or split an unaccepted feed within parser limits. A scan observation quota cannot be fixed by draining events: cancel and reset the connection rather than skipping unaccepted wire records. Outbound-capacity errors also leave the tick/request unchanged; flush then retry as appropriate. Other malformed/unsupported/invalid-state receive errors fail the connection, discarding the entire current feed's semantic changes, including a preceding SCAN_COMPLETE. Earlier published events remain owned by their consumer.

### Cancellation and stale-response policy

The untagged protocol cannot distinguish delayed replies on the same TCP stream. **PROPOSED conservative rule:** cancellation, timeout, protocol/transport failure, EOF, leave and explicit reset invalidate the old membership and require the owner to close/discard the old transport, unread input and write completions. `reset_connection()` is the owner's attestation that this happened; it performs no I/O. Only then may `transport_established()` create a new connection lifetime. Connection/operation/write counters never rewind or wrap. Old events keep their old tags; reset retains already published events for the owner to drain and reject if stale.

Leave invalidates local membership immediately, queues only DISCONNECT, and reports local completion once that byte is written. It then stays disconnected with reset required; no invented ACK can restore membership. Cancellation clears even a partially written record's suffix, so reusing that stream would be invalid. A local generation increment alone is never presented as a stale-wire-response solution. Full cross-module ownership and cleanup remain Stage 4A.5 work.

### Control coverage and deferred functionality

The two new suites cover golden packed fields, all 48 CONNECT selections, direction-specific opcodes, bounded fixed strings, every split/partial EOF and byte-at-a-time input for every inbound record, combined input, parser limits/reset, and feed publication policy. Lifecycle tests use fake writes/time: partial/no-progress/error receipts, queue order, scans/duplicates, pre-BSSID peers, join/leave, cancellation, deadlines, heartbeat without pong, connection reset, stale tags, exactly-once outcomes, quota/backpressure rollback and the existing registry admission boundary.

**VERIFIED:** all **6/6 suites and 25,062 checks pass**: unchanged foundation/codec 20,018, PRO protocol **4,213**, PRO control **831**. The installed ASan+UBSan build also passes **6/6** with zero compiler warnings or sanitizer findings. Both build directories remain ignored. New control/protocol allocation-failure branches are reviewed but do not have dedicated fault injection; existing codec fault-injection tests remain unchanged.

No live networking, server registration, PPSSPP process, proprietary binary loading or native/GUI/production modification occurred. There are no specification scope deviations; strict text/limit/deadline/close-on-cancel choices above are explicit MHNet policies. PDP/PTP, actual socket I/O, live PRO registration, the full coordinator, native authentication/hooks and missing game schemas remain deferred. Stop after Stage 4A.3.

## Stage 4A.4 simulated transport interface

**CONFIRMED source/static contract:** [direct P2P](../analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification), [adaptation](../docs/TRANSPORT_ADAPTATION.md), [native slots](../analysis/ios/VIRTUAL_CONNECTIONS.md), [gameplay framing](../analysis/protocol/GAMEPLAY_COMPATIBILITY.md), and [participant ordering](../analysis/protocol/PARTICIPANT_ORDERING.md). Targeted local checks reused pinned `AdhocTransportP2P.cpp` and the prior serialization evidence; no dependency/reference was imported or GPL implementation copied. Original timing and actual interoperability remain unverified. All limits, tokens and admission/cleanup choices below are **implemented PROPOSED MHNet policies**.

`transport_types.hpp/.cpp` adds owned `TransportBytes`, borrowed `TransportInput`, symbolic outcomes, generation/incarnation handles, operation/write-position tokens, explicit IPv4/port values, profile validation, unique IPv4 resolution and `reliable_port(gameIndex)`. `Status` appends only `pending`, `too_small`, `refused`, `disconnected`, `unsupported_profile`, `empty_datagram`; all previous values and six previous suites are unchanged. There is no platform numeric status mapping.

`SimulatedTransportIo` is a small synchronous, non-reentrant backend request seam: `create`, `bind`, `listen`, `request_connect`, `request_accept`, `accept`, `close`. The owner reports connect/accept/send results and incoming bytes through PDP/PTP methods. Nothing opens an OS socket. Backend IDs are nonzero opaque values, unique while live; create/accept transfer ownership only on success. A scope guard closes a newly created resource if bind/listen/admission fails. Marking a resource unusable precedes the non-failing close call. Backend and registry lifetimes must exceed the transport objects; destructors reset owned resources. Single-owner calls require no background worker, locks, callbacks or sleeps.

Handles/tokens are scoped to **their transport instance**; do not exchange them between instances or PDP/PTP. Monotonic incarnations and operation IDs never rewind on reset and reject wrap. Membership generation is checked against the sole `PeerRegistry`. `synchronize()` removes old-generation resources and removed-peer queues/connections; ordinary operations also synchronize before I/O/admission. The future owner must call it promptly on registry changes and finish transport cleanup before releasing a retiring identity for same-generation reuse. Transient registry snapshots are not a second authoritative roster.

### PDP endpoints and datagrams

`PdpTransport` exposes `acquire/release`, `send`, `pending_send/report_send`, `incoming/receive`, `cancel`, `transport_failed`, `synchronize`, `advance_time`, `reset`, `stats` and `drain_outcomes`. Logical ports are **10000 and 20001** only. Unique public owner handles share one underlying endpoint per port/current generation, up to 16 owners total. Releasing one owner retains the shared resource; final release invalidates all endpoint ownership, cancels pending sends and purges its receive queue before closing exactly once. Internal reset is idempotent; stale public owners reject. Endpoint failure also closes the resource and preserves its diagnostic error on pending outcomes.

Unicast resolves active MAC→IPv4 using membership; unknown/retiring peers reject. Broadcast FF6 snapshots active remote targets, excludes self and stages identical payload copies for every target before publishing any operation. No subnet broadcast, inner destination inspection, extra wire header or automatic retry exists. New members do not expand an admitted fan-out; removal cancels that target rather than rerouting it. Each target has its own terminal outcome; success is only simulated local write completion. A different target's failure cannot resend an already completed target. Explicit local-MAC send queues to an already acquired destination port without backend I/O or broadcast self echo.

Incoming datagrams provide source IPv4/logical port and destination port. Unique active IPv4 resolution supplies source MAC; unknown/ambiguous addresses, external self spoofing, wrong/closed endpoint, stale generation, invalid port, truncation and oversize reject without publishing partial metadata/payload. Raw zero-byte backend datagrams are distinct from no data. `receive` returns `empty_datagram` without consuming them by default; the owner may explicitly set `allow_empty_backend=true` to consume an empty backend record with `backend_empty=true`, deciding separately whether any game message is valid. Transport never invents a zero-byte game message.

Receive returns one complete owned datagram in FIFO order with both logical ports. Empty queue→`would_block`; insufficient capacity→`too_small` and required size without consuming or modifying output. No UDP fragments are retained or combined. The test-only native short-copy/drop example consumes a full core datagram then truncates its copy; this behavior is not built into ordinary core receive or a deployed ABI shim.

| PDP logical bound | Default | Hard ceiling / accounting |
|---|---:|---|
| Payload | 8,192 bytes | Fixed, including zero backend payloads |
| Endpoint count / owner handles | 2 / 16 | Fixed two ports / configurable 1..16 owners |
| Per-endpoint queued bytes / records | 32,768 / 16 | 32,768 / 32; combined sends and receives |
| Aggregate queued bytes / records | 65,536 / 32 | Same ceilings across both endpoints |
| Terminal credits | 64 | Configurable 1..64; completed outcomes + pending targets reserve credits |

Admission checks full fan-out byte/count budgets before allocation and publication. Exhaustion never evicts prior datagrams. Owned vectors may reserve allocator capacity beyond logical byte counts; all data and table sizes remain bounded. A datagram write is all-or-error; a short positive reported count rejects rather than becoming a UDP fragment. Would-block retains the complete datagram; zero-byte success is explicit progress of exactly zero bytes for a zero-byte send. Per-operation cancellation/deadline affects only that pending target.

### PTP handles, streams and accepted ownership

`PtpTransport` exposes `open/listen`, `connect/accept`, `complete_connect/complete_accept`, `operation_status`, `send`, `pending_write/report_write`, `incoming/receive`, `eof`, `transport_failed`, `cancel/close`, `synchronize/advance_time/reset`, `view/stats`, `drain_outcomes`. `open` explicitly allocates/binds before a separately requested connect; this is a proposed core API, not a literal PSP syscall or final native hook. Both local and remote reliable ports are explicit **20000 + supplied game index 0..3**. The index is never inferred from discovery order, handle number or arrival order. UDP/TCP namespaces are separate.

States are allocated→connecting→connected, listening→separate accepted connected handle, and draining EOF. Connect/listen creation is bounded. Repeated connect/accept calls return the same pending token without duplicate backend requests/resources. No elapsed timer can establish a connection; actual simulated completion is required. The synchronous request seam may report an immediate error: the operation is admitted (`pending` return) but its terminal outcome is already available, so query/drain rather than assuming it remains pending. Refusal, timeout, cancellation and transport failure are distinct.

Accept reserves a table slot before asking the seam to transfer a distinct accepted resource. A full table emits capacity failure without transfer. Unknown/mismatched IPv4/MAC/expected remote port after transfer closes that accepted resource and leaves the listener usable. A successful accepted handle owns its resource independently: closing either handle does not close the other. Wildcard listeners still require an active uniquely resolved remote and the explicit permitted port. Accepted handle/peer/port publish together in the output and outcome; failure leaves output unchanged.

```mermaid
flowchart LR
    L["Core listener handle"] --> O["Pending accept operation"]
    O --> A["Separate accepted handle and resource"]
    L --> R["Listener remains usable"]
    A --> Q["Owned send queue and receive stream"]
    M["Test-only native slot"] -.-> L
    M -.-> A
```

Send copies a complete nonempty request or rejects it unchanged. Full owned request sizes count against the **0x2000-byte per-connection outbound budget**, even after a prefix has been written. `pending_write` returns only the oldest request's owned unsent suffix. Receipts include generation, handle incarnation, operation and offset; excess counts, reordered/replayed receipts and old lifetimes reject. Actual progress advances that offset; would-block/no progress neither spins nor drops bytes. The next request is exposed only after the current one completes. Local admission and full fake write completion are not remote delivery or application ACKs. A cancellation or fatal/timeout write closes the stream and terminates all its pending requests rather than replaying a partial prefix on a replacement connection.

Receive appends owned bytes in order, retains unread suffixes and serves bounded partial caller reads; TCP feed boundaries never become message boundaries. Empty open stream→`would_block`. Positive capacity is required; input of zero bytes is a no-op, **not EOF**. Explicit EOF closes the backend resource, cancels pending sends, and retains received bytes to drain; after drain receive returns `disconnected`. No framing completeness is assumed by raw PTP. Fatal failure, peer removal, close and membership reset purge receive storage. EOF/failure handles remain bounded inert entries until explicit close/reset; only EOF preserves queued receive data.

| PTP logical bound | Default | Hard ceiling |
|---|---:|---|
| Handle table (includes listeners/accepted/inert EOF) | 8 | 16 |
| Full outbound bytes per connection | 8,192 | 8,192, configurable downward |
| Receive bytes per connection | 8,192 | 32,768 |
| Queued writes per connection / globally | 16 / 64 | 16 / 64 |
| Terminal credits | 128 | Completed + pending connect/accept/send operations share configurable 1..128 credits |

Fixed tables bound pending operations and outcomes. Maximum logical receive storage is 16×32,768 bytes; outbound is additionally bounded by 16×8,192 and 64 request slots. No hidden unbounded diagnostic history is retained in production code. Failed output-copy/drain allocation preserves bytes/outcomes for retry. As with PRO control, if receipt processing returns `resource_exhausted` during registry snapshot staging, retry that **receipt without writing the bytes again**, or reset.

### Time, reset and event ownership

All time enters via nondecreasing uint64 `advance_time`; no wall clock or sleep exists. PDP writes and PTP connect/accept/writes default to **5,000 ms** deadlines, configurable positive values. Deadlines begin at request creation/enqueue, and partial writes do not extend them. Difference comparisons avoid timestamp addition overflow. Accept timeout/cancel leaves the listener; connect timeout/cancel releases its resource. No automatic reconnect/retry occurs. These are proposed client deadlines, separate from native game inactivity code-unit values **20/60** and unmeasured OS behavior.

Each admission reserves a fixed terminal slot: completed count + pending operation count cannot exceed the configured limit. Cleanup/outcome emission requires no allocation and emits at most one result per admitted operation. Diagnostic transport errors are retained separately from symbolic statuses. `drain_outcomes` copies transactionally then clears; reset preserves already completed outcomes with old tags until drained. If credits are exhausted, new admission fails rather than discarding old outcomes. Explicit reset/close remain available without registry allocation; objects do not implicitly close backend IDs owned by other modules.

### Gameplay diagnostic and native compatibility test model

`GameplayDiagnosticFramer` is separate from PTP. One instance is bound to a `(membership generation, connection incarnation, source MAC)` key; other keys reject without mixing bytes. A fixed 255-byte scratch buffer retains at most **254** incomplete bytes; feeds/outputs are capped at **8,192 bytes / 64 records**, configurable downward. Byte0 gives total length 6..255. Flag **0x10** at byte1 requires the full **four-byte vector** after the six-byte header, hence total≥10 independent of current participant count. Header fields and fixture bytes are unchanged; inner schemas, game indices, sequence/epoch authority and quest semantics are not validated or rewritten.

Split/coalesced records stage transactionally. Malformed length, limit or allocation failure publishes nothing from that feed and poisons the diagnostic instance until reset; prior successful output cannot be recalled. EOF with an incomplete suffix returns `truncated`, never padding. Header-only length6 is exposed as a diagnostic record, while the original game's negative skip return remains historical parser behavior; this is not an ABI emulation or gameplay forwarding policy. Four anonymous control fixtures are used only for synthetic byte-preservation tests.

`tests/native_slot_model.hpp` is **test-only**: four slots 0..3 with independent slot incarnations and membership tags, mapping to core backend handles. Accept success replaces/closes the listener while retaining the original native slot and publishing canonical peer16/port outputs together. Failure retains its listener. Slot reuse rejects old completions; reset closes mapped resources. No native hook signatures, numeric status mapping, game code loading or final native structure layout is implemented. Core PTP continues to preserve separate listener/accepted ownership.

### Stage 4A.4 verification and boundary

The new PDP/PTP suites cover resource reference counts and exactly-once closure; valid/unknown/retiring/ambiguous routing; one/two/three-peer fan-out, atomic budgets and membership snapshot stability; logical ports, zero/truncated/short-buffer datagrams; connect/accept polling, failure/timeout/cancellation, accepted ownership, stale lifetimes, ordered short writes and receive/EOF behavior. Framer tests cover every split of representative 6..255-byte records, optional vectors, byte-at-a-time/combined input, bounds, EOF and key isolation. Native model tests cover four-slot capacity, same-slot accept, failure retention, replacement and stale reuse.

Simple one-shot allocation countdowns are isolated to the two new test executables: PDP fan-out staging/draining, PTP send/receive staging, registry snapshots and diagnostic framing fail transactionally. Fake create/bind/listen/accept failures test guard cleanup. Other allocation sites are reviewed rather than exhaustively fault-injected; uint64-lifetime exhaustion and every allocator implementation's reserve capacity are not exercised as runtime scenarios. There is no custom allocator framework or new dependency.

**VERIFIED:** normal and installed ASan+UBSan builds pass **8/8 suites and 28,982 checks**: prior six suites **25,062** unchanged, PDP **758**, PTP/framer/native model **3,162**. Both builds have **zero compiler warnings and zero sanitizer findings**. Fake-resource histories verify every created/accepted resource closes once, no duplicates and zero residual live resources after reset/destruction. Tests also exercise the 64-write global ceiling, 65,536-byte PDP aggregate ceiling, reserved completion capacity and allocation failures without partial fan-out publication. Other platforms were not built; these are simulated results, not timing or delivery measurements.

No live networking, PRO server, PPSSPP/native game process, proprietary binary/IPA/ISO loading or modification, production patch/GUI change, dependency/tool installation, branch change, commit or push occurred. Additional shared value/seam and framer files keep ownership and diagnostics separate; there are no scope deviations. Stage 4A.5 coordinator orchestration, live networking, native ABI/authentication/status verification, unsupported lobby descriptor/minidata/roster schemas and game authority remain deferred. Do not infer native/PPSSPP interoperability from simulated transport. Stop after Stage 4A.4.

## Stage 4A.5 offline session coordinator

`session.hpp/.cpp` composes all implemented components in **one offline session lifecycle**. These are implemented **PROPOSED MHNet policies**, constrained by the [architecture](../docs/MHNET_ARCHITECTURE.md), [interface](../docs/MHNET_INTERFACE.md), [transport contract](../docs/TRANSPORT_ADAPTATION.md), [room policy](../analysis/protocol/ROOM_MAPPING.md), [identity policy](../analysis/protocol/IDENTITY_MAPPING.md) and [participant ordering](../analysis/protocol/PARTICIPANT_ORDERING.md). They are not recovered original-game behavior or native/PPSSPP runtime results. The larger combined offline harness remains Stage 4A.6.

`Session::create(configuration, io, out)` validates and copies local MAC/IPv4/nickname, product ULUS10391, explicit numeric server IPv4/ushort port (default 27312), Q/A family/index and component budgets before publishing an object. Server IPv4 has no implicit default; DNS is absent. Only the existing direct IPv4, zero-offset, no relay/ENet/UPnP/NAT profile is accepted. No HR/code mapping, network access or simulated endpoint creation occurs at initialization. Failure leaves `out` unchanged. Three read-only `configuration_status()` accessors expose existing component validation without fabricating a control connection or membership; component behavior and previous tests are unchanged. No statuses were added.

The registry is owned before its reference consumers and destroyed after them. The coordinator owns PRO, PDP/PTP, a synthetic lobby harness, bounded per-handle gameplay diagnostics, resource-token bookkeeping and events. The caller-owned `SimulatedTransportIo` outlives the session. No mutable component/registry references, callbacks, global state, locks or worker threads are exposed. Ordinary destruction closes owned data resources; call `invalidate`, pump and consume required results **before destruction** if those results must remain observable. The external control transport remains the caller's responsibility.

| Public operation group | Implemented interface / boundary |
|---|---|
| Control | `transport_established`, `login`, `scan`, `join`, `leave`, `cancel_control`, `pending_control_write`, `report_control_write`, `receive_control`, `control_eof`, `control_failed`, `reset_control` delegate to PRO |
| Session | `pump`, `advance_time`, `invalidate`, `health`, `snapshot`, `poll_events`, `diagnostics`; explicit copied values and bounded retries |
| PDP | Acquire/release, pending/report/cancel/failure, incoming/receive delegate to PDP; `pdp_send_synthetic` explicitly opts into fixture bytes |
| PTP | Open/listen/connect/accept/completions, pending/report, incoming/receive/EOF/failure/cancel/close delegate to PTP; `ptp_send_synthetic` explicitly opts into fixture bytes |
| Supported lobby | `encode_lobby_record`, `send_lobby`, `receive_lobby` provide explicit record/datagram routing through the unchanged 17-schema codec |
| Synthetic diagnostics | `synthetic_lobby_feed/finish`, `diagnose_gameplay`, `finish_gameplay_diagnostic`; no actual TCP lobby inference or title forwarding permission |

### Join, membership and readiness

Join first checks a prospective registry generation without mutating the registry; only successful allocating PRO admission is followed by the existing nonallocating `begin_membership`. PRO connection/operation tokens, registry generations and data handle incarnations remain distinct. They are instance scoped and cannot be exchanged between sessions or operation domains.

CONNECT-before-BSSID observations are admitted **provisionally into the sole registry**. Public data/codec operations remain blocked; snapshots expose only reserved local identity, and no provisional roster event is published. BSSID is remembered only for the current join token/generation. A matching successful PRO join outcome then publishes a copied confirmed roster and opens the backend-membership gate. `SessionControlResult` preserves the original `ProOutcome` separately from effective coordinator status: a backend-success outcome after an earlier membership conflict is reported as a coordinator failure and cannot establish joining. Conflicting full/last-five MACs, IPv4 identities, invalid metadata or population overflow invalidate conservatively. Exact duplicate CONNECT is idempotent. Unknown DISCONNECT IPv4 is diagnosed and ignored; ambiguous resolution never chooses an arbitrary peer (registry admission already prevents ambiguous active endpoints).

Successful removal updates the registry, synchronizes both transports, clears all synthetic/diagnostic framing contexts conservatively, then publishes the copied roster. Retry stages distinguish an already applied registry mutation from remaining synchronization/publication work; allocation failure cannot cause duplicate removal or publication. Retiring references remain bounded **until membership ends**. The session offers no early retiring release and never creates `LobbyRetiringPermit`; original removal-message semantics remain unresolved. Exceeding a required registry bound fails the membership rather than silently evicting references.

Readiness is layered: configured; PRO transport, queued/full LOGIN, responsiveness, scan and join phases; separately confirmed backend membership; and a synthetic peer-transport summary. A local-only room is `local_only`. `simulated_transports_ready` means at least one remote, both local PDP ports acquired, and at least one explicitly fake-connected PTP handle for every current remote. It proves neither UDP delivery nor game connectivity. Snapshots always report `game_synchronization_unavailable=true`. No participant indices, leader, HR, quest state, login ACK, pong or leave ACK are invented.

### Pumping, bounded results and diagnostics

Successful I/O notifications accept their input/receipt once and return before postprocessing; callers must **pump pending work rather than replay accepted I/O**. Other public operations pump first and reject the new operation if prior work is blocked. On pre-call allocation/capacity failure the new input/receipt was not accepted; retain and retry that receipt, without writing bytes again. A clock tick may already have advanced PRO time before a data-layer allocation failure: `health().clock_pending` exposes this, pump resumes the same tick, and repeating the same timestamp is safe. Clock regression rejects; component deadlines remain unchanged.

`pump` processes control batches in order, then current-time data deadlines, PDP results, PTP results, session invalidation and cleanup completion. This is a documented component processing order, not a global wire timestamp order. Every accepted asynchronous result remains either in its component, an owned pending batch or the reliable event queue. PRO drain transfers a vector without allocation; PDP/PTP drains may fail allocation and retain their component results. Cursors advance only after processing/publication, so retry cannot duplicate prior events. `poll_events(maximum,out)` copies transactionally, then consumes only those events; it deliberately does not pump, so a full queue can always be drained. `snapshot` copies transactionally and may return backpressure until pending membership work finishes. Nonallocating `health` remains available during blockage, with last-settled state and pending-work flags; it is not an authorization to bypass pumping or the public data gates.

| Coordinator bound | Default / ceiling | Behavior |
|---|---|---|
| Reliable events | 128 / 256, minimum 8 | No eviction; block new admission and resume source batches after polling |
| Diagnostics | 64 / 128, minimum 1 | Ring overwrites oldest with visible saturating drop count; no payload capture |
| Data token bookkeeping | 128 fixed | Existing component ceilings allow at most 32 PDP + 80 PTP pending operations; not a second transport or roster |
| Pending source batches | PRO ≤128, PDP ≤64, PTP ≤128 | At most one bounded staged batch per source; original component bounds remain |
| Framing/resource tracking | ≤16 gameplay contexts, ≤8 synthetic lobby keys, ≤16 owners/handles per transport | Original scratch/queue limits apply; all contexts clear on invalidation |

`SessionEvent` has a monotonic sequence and injected timestamp, with typed progress, original/effective control outcomes, confirmed roster changes, chat observations, transport outcomes and lifecycle results. Transport result tags remain unchanged across cleanup. Diagnostics have their own monotonic sequence, timestamp, connection/generation, layer, operation/incarnation, **separate PRO write-record ID**, symbolic status, original error, direction/port/size/observed header key and queue/resource counts. Diagnostic overflow cannot erase terminal events. Idle data failures are diagnosed even without an outstanding operation; they reduce transport readiness without pretending PRO membership was lost. No core status is a PSP/iOS numeric status. Event/counter wrap is guarded; terminal history is retained under failure rather than reused under wrapped IDs.

### Cleanup and closure attestation

Leave, cancellation and failure first close the public membership gate, then invalidate the registry generation, reset data resources/queued bytes, clear codec/framing contexts and retain terminal results. Events subsequently report outcomes, invalidation and cleanup completion. Repeated internal cleanup cannot double-close data resources. `invalidate()` is allocation-free and available even when the event queue is full; stopping the PRO operation and publishing markers can wait for pump/recovery. Registry/counter exhaustion latches a fatal state, keeps the gate closed and releases data resources.

Leave while joined queues the existing DISCONNECT and permits its remaining control write; leave while join is pending cancels that join and returns its token, with a cancellation outcome rather than a fabricated leave ACK. Partial control records require abandoning the stream. `reset_control(false)` rejects without claiming closure. **Only `reset_control(true)` explicitly attests that the owner closed/discarded the old transport, unread bytes and completions.** It never performs real I/O. A fresh control lifetime is admitted only after retained old work can be pumped. Late tokens cannot add peers, restore joining or consume replacement-generation data. End-of-object lifetime does not itself attest anything about an external control queue.

### Codec and gameplay boundaries

`send_lobby` requires a joined port-10000 owner, validates outer destination membership independently of the inner header, translates native→PSP using configured local identity plus explicit local-source permission, then atomically admits the converted datagram. Any codec or transport admission failure leaves outbound queues/output unchanged. The 17 schemas remain exactly supported; 18 UNKNOWN and three SPECIAL_HANDLING rows remain rejected. There are no automatic retiring permissions or opaque fallbacks.

`receive_lobby` explicitly consumes one complete core datagram and translates PSP→native using verified transport source MAC/current generation. Success preserves source/port metadata. **Codec or allocation failure after dequeue discards that datagram**, leaves caller output unchanged and returns `consumed=true`; it does not promise retention or retry. Pre-dequeue failure returns `consumed=false`. Ordinary `pdp_receive` still preserves TOO_SMALL datagrams. No PDP/PTP traffic is automatically treated as lobby data.

Raw synthetic sends and synthetic/diagnostic framing require `synthetic_transport_io=true` (default false). These are offline fixture operations, not a production gameplay forwarding policy. PTP remains a byte stream; gameplay diagnostics use the handle's verified peer and never run implicitly on raw receive. The four anonymous controls alone cannot authorize forwarding from backend joining. Native virtual slots remain test-only, outside `Session`. Descriptor/minidata, quest/movement and participant authority remain unresolved.

### Stage 4A.5 verification

Preflight matched committed Stage 4A.4 `07ae9ea`, a clean branch and **28,982 checks / 8 suites**, without discrepancy. The focused session suite covers validated initialization, layered control/scan/join progression, provisional gating, conflict/removal handling, copied outputs, explicit codecs, both transports, cancellation/EOF/deadlines, reused identities/tokens, bounded events/diagnostics, exact-once closure, and allocation retries during join/removal/publication. **VERIFIED:** normal and installed ASan+UBSan builds pass **9/9 suites / 31,921 checks** (28,982 unchanged + **2,939 session checks**), with **zero compiler warnings or sanitizer findings**. Fake-resource histories verify exactly one close per resource and zero residual live resources after cleanup/destruction. Generated builds remain ignored.

Remaining untested boundaries include exhaustive allocation failure at every container copy, uint64 lifetime/sequence/drop-counter exhaustion and non-macOS platforms; guards are reviewed, and no testing-only counter setter or allocator framework was added. The eight previous suites remain unchanged. The only existing component changes are read-only validation accessors; no production patch, GUI, schema, status ordinal, dependency or license change occurred. All components can now participate in one offline session lifecycle; real networking, native ABI/readiness/authentication and full title interoperability remain gated. Stop after Stage 4A.5; do not start Stage 4A.6 automatically.

## Stage 4A.6 integration harness

The documented initial **offline Stage 4A scope is complete**. The [Stage 4B assessment](../docs/STAGE4B_READINESS.md) is **CONDITIONALLY READY for separately authorized real-I/O implementation and controlled local experiments**; no real adapter, registration or interoperability result exists. Full title/native/hall/quest work remains BLOCKED by the named schemas and runtime gates.

`tests/integration_harness.hpp` and `integration_tests.cpp` use public `Session` operations, existing `FakeTransport` resource histories and one-shot allocation injection. They are excluded from the library. One to three independent MHNet sessions plus an independent synthetic PSP peer give two/three/four-participant cases. A bounded scripted PRO fixture consumes actual reported C2S prefixes and supplies independent S2C bytes. Virtual PDP routes actual `pdp_pending` payloads; virtual PTP captures only the reported `ptp_pending` prefix and delivers it with independently fragmented/coalesced reads. There is no second production coordinator, registry, codec or transport.

Independent fixture builders/literals implement documented packed fields, not MHNet encoders: LOGIN144, CONNECT9, SCAN1, CONNECT139, DISCONNECT5, SCAN15, COMPLETE1, BSSID7, the 34/52-byte row22 goldens, the rejected 27/37-byte row28 vectors, identity rows22/24/27 and four anonymous gameplay control fixtures. All17 schemas execute the real Session codec both directions; all21 other rows reject. Native expected output is independently constructed rather than obtained through the decoder under test. PSP auxiliary bytes canonicalize according to the existing bounded schema, without claiming original byte-for-byte padding preservation.

```mermaid
flowchart LR
    A["Session A"] <--> C["Scripted PRO fixture"]
    B["Session B/C"] <--> C
    A <-->|"Pending PDP / reported PTP prefixes"| V["Bounded virtual delivery"]
    B <--> V
    P["Independent PSP fixture"] <--> V
    V --> E["Byte and resource/result checks"]
    G["Independent golden builders"] --> E
```

| Scenario group | Executed coverage |
|---|---|
| A — control/discovery | Exact fragmented LOGIN/SCAN/CONNECT output, no login ACK, empty/populated/duplicate/unrelated scans, Q0/A23 names, heartbeat without pong |
| B — membership | Provisional gating, pre-BSSID peers, duplicates, copied join roster, post-confirmation notifications, reverse arrival order, collision/ambiguous-endpoint rejection and population limit |
| C — lobby | All17 both directions through actual virtual PDP, independent goldens, row24 order/row27 count, unicast/broadcast and targeted inner destination, combined records/prefixes, all21 rejections and consumed inbound failures |
| D — PDP | Both shared logical ports, unicast/self delivery, no broadcast self echo, snapshot-stable fan-out, per-target failure, metadata, TOO_SMALL, unknown/retiring peers, truncation and final release |
| E — PTP | Explicit participant-index ports, connect/listen/separate accept, independent close, ordered bidirectional prefixes, partial/coalesced reads, EOF draining, diagnostic controls, refusal/deadlines and removal during pending I/O |
| F — lifecycle | Partial data/control failure, genuine discard of old control buffers/deliveries, cancellation, reset attestation, fresh connection/generation/endpoints, stale tokens, new communication, leave without ACK and EOF cleanup |
| G — pressure/faults | Event/diagnostic pressure, retained outcomes, exact unconsumed input retry, atomic broadcast/8,192-byte stream limits, snapshot/control-input allocation failures and saturated cleanup |

Three fixed schedules are `coalesced`, `bytewise` and `staggered_reverse`. Each runs A..G; A/C are replayed with identical captured control/data and event sequence/type transcripts. This gives **27 primary/replay executions**, plus **36 targeted boundary executions** (identity/capacity, parser, active-resource destruction, deadline and allocation/publication variants): **63 executions total** per integration run. Failures name scenario, schedule and step. Only injected time is used; there are no sleeps or random/network timing assumptions.

All harness growth is bounded: ≤3 native sessions plus PSP, 128 pending control/data entries each, ≤4,096 bytes per coalesced control delivery, ≤8,192 C2S and fixture-control history bytes per native, 512 data-wire records/262,144 captured data bytes, 262,144 queued data bytes, 128 PSP datagram/diagnostic records and 8,192 PSP stream bytes. Existing fake-resource history is capped at1,024 entries per actor; event histories cap2,048 and expected/seen terminal sets cap512 per session. Scenario steps cap32,768 with explicit bounded inner loops. Exceeding a bound fails the scenario; nothing silently expands or evicts terminal records.

Every admitted async token is matched to exactly one observed terminal result, scoped by domain/lifetime. Cleanup requires no pending data delivery, zero live resources, one close per creation, no duplicate terminal result and no invalidated framing state. Owner reset explicitly discards old simulated stream input/queued records before attesting closure. Intentional discarded old input is counted. Active-resource destruction is tested separately. These local lifetime guarantees do not recall UDP already sent on a real network.

The PRO/PSP fixtures are scripted subsets, not complete implementations of PPSSPP, a radio or the pinned server. The PSP fixture's independently constructed registration bytes seed membership; actual data exchanges use the captured bytes. Selected notifications are scripted; arbitrary server logout timing and remote reconnection semantics remain live gates. Ambiguous endpoints are rejected at registry admission rather than introduced by private-state corruption. The native slot model remains test-only and game participant indices are scenario supplied, never roster derived. Every checked snapshot retains `game_synchronization_unavailable=true`.

**VERIFIED:** preflight matched committed `b43fe35`, a clean branch and **31,921 checks / nine suites**. Final normal and ASan+UBSan builds pass **10/10 suites /430,193 checks**: the unchanged nine suites31,921 plus **398,272 integration checks**. No compiler warnings or final sanitizer findings remain. ASan exposed a stale reference after a new harness queue erasure; retaining the target ID before erasure fixed it and scenario A covers the regression. **No production-core defect/fix or prior test modification was required.** CMake only adds the test suite.

Run the full commands above, or the focused suite with `ctest --test-dir multiplayer/local/build/mhnet -R mhnet.integration -V`; the sanitizer directory uses the same installed flags shown earlier. Selected fault countdowns cover composed admission, unconsumed input, snapshots and publication retry; this is not exhaustive allocator-site coverage or fuzzing. Real descriptor reuse, OS I/O/backlog/truncation behavior, actual server/PPSSPP scheduling, in-flight UDP epochs, title schema/authority and native ABI/authentication remain unverified. Existing research/hashes are preserved. No live networking, server/emulator/native process, proprietary binary load, production/GUI/dependency/license change, branch change, commit or push occurred. Stop after Stage 4A.6.


## Stage 4B.1 control socket owner

[Control I/O contract and actual results](../docs/STAGE4B_CONTROL_IO.md) document the separate `mhnet_control_socket` target, [public interface](include/mhnet/control_socket.hpp) and independent test fixture. `ControlSocket::create/start/step/shutdown/reset` own actual descriptor progression, bounded reads and retained physical-write receipts. Control commands, copied health/snapshot/events and bounded diagnostics wrap Session; no mutable Session or simulated data descriptor escapes. Single-owner progression uses zero-timeout poll and monotonic timestamps; `view()` exposes incarnation/descriptor identity, readiness interests and immediate work.

Destination/source binding is limited to numeric127.0.0.1. SO_ERROR plus actual peer/local endpoint checks precede Session establishment. macOS uses O_NONBLOCK, FD_CLOEXEC and SO_NOSIGPIPE. One4,096-byte input buffer and one receipt retain unaccepted work; accepted bytes are never resubmitted because publication blocks. Real PDP/PTP and synthetic forwarding remain unavailable. The necessary allocation-free deferred-loss Session handoff preserves original EOF/errno under pressure; existing core gates and ten suites are unchanged.

**Stage 4B.1 COMPLETE. VERIFIED manually outside the sandbox, normal macOS build:** scripted control **19,765 checks** with44 descriptors opened/closed and zero live/duplicate closes; real loopback **947 checks** with15 fixture descriptors opened/closed. Both suites pass; all20 executions of `--repeat until-fail:20` pass. Initial loopback duration was0.05s. No non-loopback networking occurred.

The prior sandbox ASan+UBSan run passes11 suites /449,958 checks (430,193 original +19,765 scripted), with no warnings/findings, but **skips real loopback** at EPERM bind. It is not sanitized real-loopback validation. Earlier448,576-check/43-descriptor results and the fixture timing investigation remain in the [historical report](../docs/STAGE4B_CONTROL_IO.md). The original failed macOS run was consistent with the independently reproduced timing defect; its exact byte discrepancy was not captured.

**Stage 4B.2 CONDITIONALLY READY**, subject to explicit authorization and identification of an owned local PRO server. No actual PRO registration, PPSSPP/native interoperability or real PDP/PTP is verified. The current owner remains127.0.0.1-only. This update changes documentation only; no networking or Stage 4B.2 work was performed.


## Stage 4B.2 standalone diagnostic client

The [`mhnet_pro_probe` executable](tools/pro_probe_main.cpp) wraps the unchanged ControlSocket with explicit `--execute` opt-in, safe help/dry-run, strict127.0.0.1-only configuration and a bounded real-monotonic LOGIN → SCAN → join/BSSID → heartbeat → leave/close/drain sequence. Empty scans are valid; `--cycles 2` explicitly requests one fresh second connection. Signal handlers only set a cancellation flag; actual closure precedes reset and the data plane remains fail-closed. This tool adds no protocol implementation or native/game path.

[Build, complete interface and operator commands](../docs/STAGE4B_PRO_EXPERIMENT.md) record the user-identified PPSSPP1.20.4 server at `/Applications/PPSSPPSDL.app`, process `PPSSPPSDL`, observed IPv4 TCP `*:27312` listener and intended destination127.0.0.1:27312. The wildcard server requires an isolated owned test environment; client loopback restriction does not constrain server exposure. **No actual connection is authorized or executed here.**

**VERIFIED:**232 new deterministic checks; normal and ASan+UBSan pass12 suites /450,190 reported checks, with real loopback skipped at EPERM bind (not sanitized real-loopback success). New tests account for23 scripted descriptors/23 close calls/zero live or duplicate closes, including explicit uncertain-close refusal. Help and the full proposed dry run pass without sockets. Core and all earlier regression sources/exact wire assertions remain unchanged; zero final compiler warnings/sanitizer findings. Client preparation is complete; actual PRO registration remains unverified and pending separately authorized manual execution. No commit or push occurred.


### Stage 4B.2 explicit loopback source

`mhnet_pro_probe --source-ip 127.0.0.2` reuses ControlSocket's existing source bind before connect, using an ephemeral source port. Explicit sources are restricted to127.0.0.1/127.0.0.2; the destination stays exactly127.0.0.1. Omission preserves automatic binding behavior. Existing getsockname verification now checks the requested source; copied `effective_source` and requested/effective diagnostic fields expose the actual local endpoint, including mismatches. Bind failures preserve errno, close once and never fall back. Protocol serialization and the fail-closed data plane are unchanged.

The user-reported first default-source PRO experiment wrote LOGIN/SCAN then reset with macOS ECONNRESET54 before any response; cleanup succeeded. PPSSPP's own127.0.0.1 PRO connection and manual binding to127.0.0.1/127.0.0.2 were verified externally. Duplicate-IP admission rejection is a leading hypothesis, not confirmed cause. [Full evidence and the exact alias-source manual command](../docs/STAGE4B_PRO_EXPERIMENT.md#explicit-loopback-source-binding-follow-up) distinguish those observations from deterministic tests. Current normal/ASan+UBSan:12 passing suites /450,665 checks, no warnings/findings; real loopback still skips at EPERM bind. Codex makes no PRO connection or interface change; no real alias-source success is claimed.


### Stage 4B.2 bounded reconnect timing

`--reconnect-delay-ms 0..30000` (default0) optionally waits only between successful fully cleaned cycles. `--cycles 2 --reconnect-delay-ms 1000` retains the same owner while delaying the second attempt; there are no retries. The wait uses the existing monotonic runtime, no descriptor and at most20ms per poll, observes cancellation and has a finite work ceiling. Output distinguishes actual deliberate wait from observed local-close-to-next-attempt elapsed time; neither proves remote registration removal. Omission preserves immediate reconnect. No networking-core changes were required.

The user reports four successful actual control-registration sessions, an immediate second-cycle reset3ms after same-millisecond close/reconnect, two successful separate processes one second apart, and all13 manual macOS CTests passing including loopback. Server-side removal/admission timing is a leading hypothesis, not confirmed cause; process separation also removes client state. [Exact observations, pinned-source review and manual command](../docs/STAGE4B_PRO_EXPERIMENT.md#reconnection-timing-investigation) keep these results separate from deterministic tests. Current sandbox normal/ASan+UBSan:12 suites /450,800 checks, no warnings/findings; loopback skips at EPERM. No PRO connection, commit or push by Codex.


### Stage 4B.2 control-plane validation complete

**Stage 4B.2 COMPLETE; Stage 4B.3 CONDITIONALLY READY** for separately authorized shared-group peer discovery. The user reports two successful actual same-process cycles against PPSSPP1.20.4, server127.0.0.1:27312/source127.0.0.2, ULUS10391/MHP2Q000, with configured and actual wait1000ms and observed inter-cycle interval1000ms. Ports59247/59254; both receive SCAN_COMPLETE/CONNECT_BSSID, observeMHP2Q023, transmit one heartbeat, collect4/4 outcomes and finishOK/errno0. Final descriptors:2 opened,2 close calls,2 confirmed closes.

Immediate reconnect remains a known failure. The tested `--cycles 2 --reconnect-delay-ms 1000` policy is specific evidence, not a universal protocol requirement; timing is supported but the original rejection mechanism is unconfirmed. [Full final evidence and next gate](../docs/STAGE4B_PRO_EXPERIMENT.md#completed-control-plane-validation) distinguish this manual normal-build PRO result from previous sandbox normal/ASan+UBSan tests (12 suites/450,800 checks, real loopback skipped) and earlier manual all13-suite success. No implementation, networking or tests were run in this documentation update; no commit/push. Data plane remains fail-closed and game synchronization unavailable.

## Stage 4B.3.1 shared-peer verification diagnostics

Offline implementation is complete; actual shared-peer discovery is unverified. Opt in with all three: `--require-existing-group --expect-peer-mac MAC --expect-peer-ip IPv4`, plus positive `--observe-ms`. The exact configured group must have one current scan BSSID before CONNECT; the joined BSSID must agree. One active nonlocal current-generation record must match both expected fields within the bounded deadline and remain active at the final observation. Pre/post-BSSID notifications use existing Session semantics. Initial, updated and final roster diagnostics include full escaped identity and lifetime context; transient loss and primary verification/departure/cleanup outcomes are separate. Legacy mode remains available, with unchanged control records and existing reconnect policy. No networking-core or wire change was needed.

See [test results](../docs/TEST_SPECIFICATION.md#stage-4b31-shared-peer-diagnostic-coverage) and the [proposed manual command/prerequisites](../docs/STAGE4B_PEER_EXPERIMENT.md). **Stage 4B.3.2 requires separate explicit authorization**, reconfirmed owned remote/group, independent PPSSPP-side evidence and verified isolation of the wildcard-bound server. No live PRO connection or group join was performed for 4B.3.1. Real PDP/PTP, native integration, Gathering Hall and gameplay remain unverified; the data plane is disabled.

## Stage 4B.4.1 receive-only PDP diagnostics

[Actual Stage 4B.3 evidence](../docs/STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) verifies reciprocal peer discovery, game-facing enumeration, voluntary departure and cleanup; it does not verify character visibility or game payload delivery. The user also reported all13 manual CTests including TCP loopback passing in0.99 seconds. Preserve this normal-build evidence separately from restricted-environment sanitizer skips.

The probe now offers explicit `--pdp-receive --pdp-port-offset 0` and packet/byte/time limits alongside existing shared verification. A tool-only nonblocking receiver binds127.0.0.2 before CONNECT, preserves raw bytes/source metadata, drains uncertain membership-boundary queues and accepts only complete size-bounded current-member observations. It reuses the existing pure IP resolver and a small read-only codec header/boundary inspector. Core TCP/Session/PDP/PTP ownership remains unchanged; UDP sends, native delivery and PTP stay disabled.

[Capture guide and proposed manual command](../docs/STAGE4B_PDP_EXPERIMENT.md); [offline tests](../docs/TEST_SPECIFICATION.md#stage-4b41-receive-only-pdp-coverage). Stage 4B.4.2 requires separate authorization and verified current installed transport/port settings and isolation. No actual PPSSPP connection or game capture was attempted in this checkpoint.

## Stage 4B.4.1 manual validation, 4B.4.2 capture and 4B.4.3 research

The user's normal macOS build passed all 15 CTest entries (1.12 s), including actual TCP and UDP loopback. The opt-in probe then captured 16 complete PSP lobby datagrams from owned PPSSPP 1.20.4 with confirmed closure ([results](../docs/STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture)). Offline [schema research](../docs/STAGE4B_LOBBY_SCHEMAS.md) changed no code. The codec allowlist (17 schemas), the inspector and every fail-closed data path are unchanged.

## Stage 4B.5 experimental minimum Gathering Hall codec

Set `LobbyContext::experimental_hall = true` to allow, in both directions:
- 0x6005/0x6201/0x6202 participant records;
- 0x6101 minidata;
- 0x6402 nested types 10/14;
- 0x6404 nested type 15.

The default is `false`, which keeps all earlier behaviour. Session never enables it, and no transport, native or gameplay path uses it. All other schemas and nested types, including the guild-card types 2/3/16, stay rejected. Conversion rules, losses and rejections are in [STAGE4B_LOBBY_SCHEMAS.md](../docs/STAGE4B_LOBBY_SCHEMAS.md#stage-4b5-experimental-implementation).

New suite `mhnet.hall_codec` (`tests/hall_codec_tests.cpp`, synthetic fixtures only). **16 CTest entries** pass normally and under ASan+UBSan, with no compiler warnings or sanitizer findings. That includes the real TCP/UDP loopback entries on this macOS host.

## Stage 4B.6 owned real PDP bridge

`mhnet_pdp_socket` (POSIX only) provides two pieces:
- `PdpSocketIo`: real nonblocking UDP resources for the existing transport seam, with exact bind and confirmed close.
- `PdpBridge`: `open()` acquires 10000/20001; `submit_lobby()` accepts native lobby datagrams; `pump()` performs sends and bounded receives; `receive_lobby()` returns translated native lobby datagrams; `drain_sends()` gives per-destination local send results; plus `cancel()` and `close()`.

The opt-in is `SessionConfiguration::experimental_hall`, mirrored in `PdpBridgeOptions`. Gameplay datagrams on 20001 are dropped. Contract: [TRANSPORT_ADAPTATION.md](../docs/TRANSPORT_ADAPTATION.md#stage-4b6-owned-real-pdp-bridge). Tests: `mhnet.pdp_bridge` (scripted) and `mhnet.pdp_bridge_loopback` (actual sockets, skip code 77).

Review refinements (Stage 4B.6):
- validated routing via `inspect_lobby_route`;
- bounded terminal results (`completions`) with admission-time reservation and exactly one result per operation;
- `PdpBridgeState` (`closed`/`open`/`degraded`/`closure_uncertain`) with confirmed-closure reporting and no reopen after an ambiguous close;
- a documented clock ordering, with would-block sends timing out.

## Stage 4B.6.1 active hall diagnostic

`mhnet_pro_probe --hall-announce` is an explicit active mode for a future, separately authorized live test. It joins an existing group, verifies exactly one expected peer, opens a `PdpBridge` with `experimental_hall`, sends a synthetic 0x6201 (at most 2 copies), verifies a 0x6202 from that peer, sends one 0x6205, then leaves and closes everything. It requires `--execute --hall-announce --experimental-hall --allow-hall-announce-transmission --product ULUS10391 --source-ip 127.0.0.2 --pdp-port-offset 0`, the shared-peer options, and exactly one of `--hunter-template <local 113-byte file>` (preferred; produced by `multiplayer/tools/extract_hunter_template.py` into ignored `local/`) or `--accept-unverified-zero-hunter-fields`. `--dry-run` prints the offline construction report without sockets.

- Supporting code: `tools/hall_announce.{hpp,cpp}`, and the explicit data-io factory `ControlSocket::create(..., data_io)` with `data_plane_session()`.
- Tests: `mhnet.pro_probe` (scripted) and `mhnet.hall_probe_loopback` (actual sockets, skip code 77).
- Contract, provenance and the live command template: [STAGE4B_HALL_DIAGNOSTIC.md](../docs/STAGE4B_HALL_DIAGNOSTIC.md).
- Stage 4B.6.2: one live run returned an accepted 0x6202 from actual MHFU in PPSSPP ([result](../docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b62-live-result)).
- Stage 4B.6.3A: `--hall-visibility --allow-status2-transmission --pose-template FILE` (requires `--hunter-template`) adds presence, status 2, type-15 replies and the departure grace, with at most 20 datagrams. The pose template comes from `multiplayer/tools/extract_pose_template.py` into ignored `local/` ([spec](../docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63a-bounded-visibility-mode-implemented-not-run-live)).
- Stage 4B.6.3B: two live runs rendered the synthetic hunter in actual MHFU in PPSSPP ([result](../docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63b-live-visibility-result)).
- Stage 4B.6.4A: `--hall-movement --allow-movement-transmission --movement-template FILE` (requires visibility mode) sends an observed walk as type 10, with at most 35 datagrams. Stage 4B.6.4B ran it live successfully ([result](../docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b64b-live-movement-result)). The template comes from `multiplayer/tools/extract_movement_template.py` into ignored `local/` ([spec](../docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b64a-bounded-movement-mode-implemented-not-run-live)).
