# MHNet standalone foundation, lobby codec and PRO control — Stage 4A.3

Implemented: dependency-free C++17 values, pure peer identity conversion, a single-owner registry, explicit rooms, a bidirectional 17-schema lobby codec, and offline PRO control serialization/parsing and lifecycle simulation. CMake builds one static library and six dependency-free CTest executables. This is separate from the Python patcher and TypeScript GUI; no repository-wide build system or package dependency was added.

The [Stage 3D contracts](../docs/IMPLEMENTATION_PLAN.md) remain the baseline. PDP/PTP, live control I/O, sockets, workers, callbacks, native hooks, GUI integration and game execution are **not implemented**. Neither library nor tests load proprietary binaries. No PPSSPP implementation was copied, and licensing/notices are unchanged. Offline correctness does not establish actual registration, PPSSPP interoperability or Gathering Hall readiness.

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
│   └── pro_control.hpp
├── src/
│   ├── identity.cpp
│   ├── registry.cpp
│   ├── room.cpp
│   ├── lobby_codec.cpp
│   ├── pro_protocol.cpp
│   └── pro_control.cpp
└── tests/
    ├── test_support.hpp
    ├── identity_tests.cpp
    ├── registry_tests.cpp
    ├── room_tests.cpp
    ├── lobby_codec_tests.cpp
    ├── pro_protocol_tests.cpp
    └── pro_control_tests.cpp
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
