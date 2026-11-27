# Stage 3D peer identity contract

**PROPOSED**, constrained by CONFIRMED static consumers below. This is a design for the replacement boundary, not an original game encoding or a VERIFIED runtime ABI. [Participant ordering](PARTICIPANT_ORDERING.md) and [room policy](ROOM_MAPPING.md) are separate contracts.

## Recovered constraints

| Consumer | CONFIRMED constraint | Design consequence |
|---|---|---|
| Native local aliases 0x10035F0C8 / 0x10035F100 and roster 0x1004570DC | Identity output is exactly 16 bytes; roster is four entries plus uint32 count | Initialize all 16 bytes, local roster entry0; never expose a pointer into mutable registry storage |
| Native 0x100452C5C / 0x100453824 | strncpy/strncmp bounded to 16, NUL-aware string behavior | Arbitrary binary identities are unsuitable; terminate and use canonical text |
| Native 0x100453758 | Minimum nonempty string elects GameKit matchmaking leader | Encoding can affect legacy leader election; this is not proof of simulation authority |
| Virtual connections and lobby filter 0x10000E3AC | memcmp16 equality, including bytes after NUL | Zero-fill all padding; equivalent text with different trailing bytes is not equivalent |
| Native send wrappers 0x100456D44 and related GameKit methods | Convert C strings to NSString for peer targeting | Do not feed synthetic aliases to an unreplaced GameKit send path |
| PSP 0x088AFC34 / socket wrappers | MAC[6], six-byte equality; generic address containers may occupy16 | Copy exactly six identity bytes; do not serialize the container padding as identity |
| Broadcast | PSP FF FF FF FF FF FF; native ASCII X twelve times plus four zeros | Broadcast is a distinguished value, not a peer registry entry |

Supporting static evidence: [native identity](../ios/IDENTITY_AND_ROOMS.md), [ABI](../ios/NATIVE_ABI.md), [PSP identity](../psp/IDENTITY_AND_ROOMS.md). PPSSPP additionally compares only the last five MAC bytes in [isMacMatch, proAdhoc.cpp:156–161](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L156-L161); a six-byte bijection alone cannot prevent those backend collisions.

## Proposed canonical representation

For a valid unicast MAC, encode its six bytes in original byte order as **12 lowercase ASCII hexadecimal characters followed by four NUL bytes**. No colons, prefix, spaces, locale transformation or endianness reversal. Decode requires exactly that canonical16-byte representation. This encoding is injective over six bytes and its fixed-width ASCII lexicographic order equals bytewise MAC order. That useful property does not establish the PSP game's authority policy.

| Value | Proposed native alias / rule |
|---|---|
| MAC 02:4D:48:00:00:01 | text `024d48000001`, bytes `30 32 34 64 34 38 30 30 30 30 30 31 00 00 00 00` |
| MAC 02:4D:48:00:00:02 | text `024d48000002` plus four NULs |
| Broadcast FF:FF:FF:FF:FF:FF | Native `58` repeated12, then `00` repeated4; never ordinary `ffffffffffff` |
| All-zero, multicast, broadcast-as-unicast | Reject as peer configuration in the initial profile |
| Uppercase, trailing garbage, missing NUL padding, arbitrary GameKit string | Reject as noncanonical at MHNet boundary; do not silently truncate, hash or reinterpret |

The local virtual MAC is explicit configuration, stable across reconnects and selected before registration. Initial tests use distinct locally administered unicast values. Automatic allocation/persistence is a future platform responsibility; it must check local configuration and discovered peer collisions, not derive an identity from hardware MAC access or an account name. Two native clients must use distinct MACs **and distinct last-five-byte keys**. No cryptographic ownership/authentication is implied by PRO registration.

## Registry state and invariants

The deterministic alias codec is pure; the **registry is still required** for membership, IPv4 endpoints, generations and peer authorization. A parseable alias is not evidence that a peer joined. Every entry owns full MAC, canonical alias, control-provided nickname/IPv4, membership status and generation. Ports belong to sockets/endpoints, not one global peer port. Keep transport roster order distinct from game participant assignment.

1. Before join, reserve local identity; membership generation changes on every join/leave/reset. All async events and handles carry that generation.
2. Control CONNECT may add a remote entry only after checking six-byte identity, last-five-byte collisions, duplicate endpoint ambiguity and maximum population (initial title profile: four including self). A duplicate identical notification is idempotent; conflicting active identities fail the operation with diagnostics rather than overwrite a live mapping.
3. A same-MAC endpoint change is applied only through current-generation control membership processing; data packets alone cannot update registry endpoints. Initial direct-P2P tests require distinct IPv4 addresses because PPSSPP resolves senders by IPv4.
4. Broadcast maps before ordinary alias decoding. Unicast conversion requires an active registry entry in the selected room. Inner lobby destination and outer UDP fan-out remain independent.
5. Removal first marks peer unavailable, rejects new sends, closes its PTP connections, removes queued data and publishes a roster-change event. Retain a bounded current-generation retiring identity for explicitly supported removal-message references, never for new transport sends; purge it at generation end. No numeric game index is reassigned by this registry itself.
6. Leave/reset invalidates all room entries, handles and callbacks before reuse. Stable MAC→alias encoding survives reconnect; old sequence/queue/participant state does not. Reuse of a MAC cannot resurrect a prior generation.
7. Snapshots are owned immutable copies; callbacks run after releasing internal locks. All registry mutations occur on the proposed serialized networking executor.

## Why deterministic encoding plus an explicit registry

| Alternative | Assessment |
|---|---|
| Reuse GameKit playerID / hash/truncate into MAC | Reject for initial design: reversal, collisions, account lifecycle and PSP-side knowledge are undefined |
| Allocate arbitrary short aliases in a table | Feasible but adds ordering and persistence policy; reverse mapping fails without retained state |
| Deterministic hex alias plus membership registry | Recommended **PROPOSED** initial contract: reversible, printable, terminated and compatible with both comparison styles; registry supplies endpoint/lifetime checks |

This recommendation is conditional on replacing all reached identity/roster/data/lifecycle boundaries, not just two sends. Runtime checks must detect any remaining consumer expecting authentic GameKit IDs, verify copied widths and compare participant/leader assignments across peers. Duplicate MAC or IP identities, shared-IP/NAT and automatic collision recovery remain outside the first direct-LAN profile. [Acceptance tests](../../docs/TEST_SPECIFICATION.md) specify deterministic round trips and membership races without launching either game.
