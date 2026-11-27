# Stage 3D MHNet architecture and ownership

All modules and policies here are **PROPOSED**. CONFIRMED binary/source contracts are linked rather than duplicated. No networking core, codec, hook or GUI is implemented. [Interface](MHNET_INTERFACE.md), [transport invariants](TRANSPORT_ADAPTATION.md), [implementation gates](IMPLEMENTATION_PLAN.md).

```mermaid
flowchart TD
    G["Future native ABI bridge"] --> S["Session coordinator / error mapping"]
    U["Future platform-neutral room UI"] --> S
    S --> C["PRO control client"]
    C --> R["Identity and peer registry"]
    S --> M["Room selection and native descriptor context"]
    G --> L["Allowlisted lobby codec"]
    G --> Q["Gameplay path / bounded framer"]
    R --> L
    R --> Q
    L --> D["PDP transport"]
    Q --> D
    Q --> T["PTP transport"]
    C --> E["Socket / clock / event adapters"]
    D --> E
    T --> E
    E --> X["Bounded diagnostics"]
    B["Unknown schemas / authority / runtime ABI"] -.-> S
```

Dashed edge marks unresolved gates; arrows do not depict original game architecture. PRO control traffic is separate from lobby messages. No monolithic PSP emulator/HLE or generic service framework is needed for this subset.

## Module contracts

| Module | Responsibility; inputs → outputs | State/resource ownership, dependencies and failure/test boundary |
|---|---|---|
| Native ABI bridge | Consumed ARM64 values, buffers and polls → core commands/results and native-compatible outputs | Platform-only four-slot map, lifecycle shadow and copied buffers; depends on session/core, never exports ObjC objects. Incorrect pointer/status assumptions block native milestone; mock callers/canaries test widths and side effects first |
| PRO control client | Endpoint/product/MAC/group → parsed scan/membership/progress events | Owns TCP socket, framing accumulator, heartbeat and pending operation. Uses pinned packet layouts; EOF/truncation/unknown opcode terminates operation coherently. Fake byte-stream/clock tests before live server |
| PDP transport | Logical binding/member datagram → raw UDP and received source-tagged datagrams | Owns UDP descriptors, binding users and bounded queues; depends on registry/endpoints, no GameKit envelopes. Reject unknown sender/short capacity per core contract; fake datagram tests |
| PTP transport | Open/listen/connect/accept/send/recv/close → core handles and stream progress | Owns independent listener/accepted descriptors, write offsets and receive buffers. Native slot reuse stays in bridge. Socket failures cancel generation-specific operations; scripted partial-I/O tests |
| Peer identity registry | Control membership + MAC6 → canonical aliases, endpoint lookup and copied roster | Owns membership/generations/tombstones; deterministic encoding plus active checks, collision errors rather than silent merge. No game-index reassignment. Pure encoding and event-trace tests |
| Room mapping | Explicit family/suffix/group + native selection context → validated backend group/native descriptor view | Owns selected room metadata, not control sockets. HR/code conversion is not required for new24selector; unsupported/incoherent native state blocks native integration. Pure mapping and fake descriptor tests |
| Lobby codec | Complete supported records + registry/session view → converted complete records or schema error | Owns bounded temporary output only; no automatic peer creation, retries or fabricated responses. Pure header/body functions plus contextual preconditions; golden/negative fixtures and row allowlist |
| Gameplay path | Observed records + existing game indices → validated forwarding under approved profile | Owns stream diagnostic/framing accumulators where needed, no arbitrary quest-body transformation. Unknown commands remain diagnostic/unsupported according to milestone profile; never claim framing proves full gameplay equivalence |
| Session coordinator | User/core commands and events → layered status, ordered membership and cleanup | Single owner of operation/membership generations, readiness and cancellation. Composes modules, not GameKit/Lobi states directly. No false READY after schema failure; deterministic event interleaving tests |
| Error mapping | Core failures + context → symbolic status and optional platform numeric compatibility | Pure mapping tables; retain original errno/PSP code separately. Unknown higher-level native mapping remains blocked; table/caller-contract tests |
| Diagnostics | Immutable operation/packet metadata → bounded local trace/snapshot | No sockets or state mutation; generation, peer, port, direction, key/size, queue/partial progress and failure layer. Raw payload output opt-in and local; size/redaction/drop tests |

## Execution, ownership and dependencies

One serialized networking executor owns all mutable core state. Platform event delivery uses immutable queued copies; no callback runs under an internal lock, and no network wait runs on a game/UI caller thread. If an initial standalone prototype uses an explicit `pump` instead of a worker thread, the same single-owner contract applies. Clock, transport and event scheduling are small injected seams, not new dependencies/frameworks.

Every send copies bytes before success, every output poll writes only into the caller's bounded buffer, every accepted socket has exactly one owner. Generation invalidation precedes cancellation/freeing so a late OS completion cannot resurrect a room, populate a reused slot or consume another participant's packet. Destroy completes only after resources are released and event delivery detached.

Dependency direction is platform bridge/UI→session/core→socket/clock abstractions. Pure codec/identity/room values depend on no native library. Direct backend packet conventions are implemented to the pinned source contract; GPL-derived code reuse/licensing must be reviewed at any future implementation step rather than silently copying upstream into production. No dependency import is needed to write the initial standalone tests.

## Readiness and runtime boundary

Stage 4A can implement offline identity/approved codec/room/control parser and fake transport/session tests. A live PRO/PPSSPP experiment is a separately authorized later gate. A native build remains gated on unsupported lobby schemas, native readiness/error mapping, game participant/authority evidence and platform ABI/callback/capacity verification.

The production Lobi attachment workaround addresses a historical UIKit background-thread crash and made room selection accessible; it did not restore multiplayer. The research common baseline still has the original attachment call. Native tests must use an explicitly identified safe experimental/production-derived input and preserve prior patches; this stage neither creates nor runs one. GameKit authentication0x100456980/69B4 is separate from networking facades and from Lobi status. Replacing it requires a deliberate backend-availability contract and observed caller transitions, not unconditional success.

Candidate integration is the higher C data/identity/roster/lifecycle coverage set, with an allowlisted application codec and coherent native room/session descriptor context. Exact hook locations, installation path, signing, runtime platform permissions, complete social gates and thread affinity remain later verification. No claim about current GameKit/Lobi service shutdown or an adequate full Gathering Hall translator follows from this architecture.
