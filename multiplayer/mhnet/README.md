# MHNet standalone foundation — Stage 4A.1

Implemented: dependency-free C++17 values, pure peer identity conversion, a synchronous single-owner membership registry, and explicit room formatting/parsing. CMake builds one static library and three dependency-free CTest executables. This is separate from the repository's Python patcher and TypeScript GUI; no repository-wide build system or package dependency was added.

The [Stage 3D contracts](../docs/IMPLEMENTATION_PLAN.md) remain the baseline. Lobby translation, PRO control, PDP/PTP, sockets, worker threads, callbacks, native hooks, GUI integration and game execution are **not implemented**. Neither library nor tests load proprietary binaries. The source was independently written from documented behavior; no PPSSPP implementation was copied, and licensing/notices are unchanged.

## Structure and build

```text
multiplayer/mhnet/
├── CMakeLists.txt
├── README.md
├── include/mhnet/
│   ├── types.hpp
│   ├── identity.hpp
│   ├── registry.hpp
│   └── room.hpp
├── src/
│   ├── identity.cpp
│   ├── registry.cpp
│   └── room.cpp
└── tests/
    ├── test_support.hpp
    ├── identity_tests.cpp
    ├── registry_tests.cpp
    └── room_tests.cpp
```

Run from the repository root using existing tools:

```sh
cmake -S multiplayer/mhnet -B multiplayer/local/build/mhnet -DCMAKE_BUILD_TYPE=Debug
cmake --build multiplayer/local/build/mhnet
ctest --test-dir multiplayer/local/build/mhnet --output-on-failure
```

All generated archives, executables, CMake files and test logs stay in already ignored `multiplayer/local/`. CMake minimum is 3.16; there is no download/install step. `BUILD_TESTING=OFF` builds only the library. Clang/GCC warnings are `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion`; MSVC uses `/W4`. C++ extensions are disabled.

Verified on installed macOS tools: CMake/CTest 4.4.4, Apple Clang 17.0.0, host x86_64. Configure/build succeeded with **zero compiler warnings**. CTest passed **3/3 suites**: identity **12,689**, registry **264**, room **686** checks (**13,639 total**). Checks remain enabled with `NDEBUG`; these are synthetic assertions, not networking results. Other platforms/architectures were not built.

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

No material scope deviation was needed. Retirement capacity/release and membership transitions make proposed boundaries concrete without implementing networking. Allocation-failure injection, uint64-lifetime exhaustion and a native C ABI are not exercised runtime scenarios. Later schema/runtime blockers remain; stop here before the separately scoped lobby codec checkpoint.
