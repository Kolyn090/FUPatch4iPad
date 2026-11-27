# MHNet standalone foundation and lobby codec — Stage 4A.2

Implemented: dependency-free C++17 values, pure peer identity conversion, a single-owner registry, explicit rooms, and a bidirectional 17-schema lobby codec with a bounded synthetic record-stream harness. CMake builds one static library and four dependency-free CTest executables. This is separate from the Python patcher and TypeScript GUI; no repository-wide build system or package dependency was added.

The [Stage 3D contracts](../docs/IMPLEMENTATION_PLAN.md) remain the baseline. PRO control, PDP/PTP, sockets, workers, callbacks, native hooks, GUI integration and game execution are **not implemented**. Neither library nor tests load proprietary binaries. No PPSSPP implementation was copied, and licensing/notices are unchanged. Standalone codec correctness does not establish Gathering Hall interoperability.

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
│   └── lobby_codec.hpp
├── src/
│   ├── identity.cpp
│   ├── registry.cpp
│   ├── room.cpp
│   └── lobby_codec.cpp
└── tests/
    ├── test_support.hpp
    ├── identity_tests.cpp
    ├── registry_tests.cpp
    ├── room_tests.cpp
    └── lobby_codec_tests.cpp
```

Run from the repository root using existing tools:

```sh
cmake -S multiplayer/mhnet -B multiplayer/local/build/mhnet -DCMAKE_BUILD_TYPE=Debug
cmake --build multiplayer/local/build/mhnet
ctest --test-dir multiplayer/local/build/mhnet --output-on-failure
```

All generated archives, executables, CMake files and test logs stay in already ignored `multiplayer/local/`. CMake minimum is 3.16; there is no download/install step. `BUILD_TESTING=OFF` builds only the library. Clang/GCC warnings are `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion`; MSVC uses `/W4`. C++ extensions are disabled.

Verified on installed macOS tools: CMake/CTest 4.4.4, Apple Clang 17.0.0, host x86_64. Configure/build succeeded with **zero compiler warnings**. Foundation suites remain unchanged: identity **12,689**, registry **264**, room **686** checks. Stage 4A.2 adds **6,379** codec checks: **4/4 suites and 20,018 checks pass**. Checks remain enabled with `NDEBUG`; these are synthetic assertions, not networking results. Other platforms/architectures were not built.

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

Allocation fault injection exists only in the codec test executable, never the library or other suites. No dependency was installed/copied. Full hall compatibility remains blocked by unsupported descriptor/minidata/roster schemas, authority/session semantics and native runtime verification. Stop after Stage 4A.2; PRO control remains deferred.
