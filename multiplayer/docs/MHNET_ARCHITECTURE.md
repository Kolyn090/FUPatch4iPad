# Stage 3D MHNet architecture and ownership

**Current checkpoint:** [Stage 4B.4.3 offline lobby schema research](STAGE4B_LOBBY_SCHEMAS.md) is complete for the three observed keys (0x6101, 0x6402, 0x6003); no schema was activated. [Stage 4B.4.2 actual receive-only capture](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) is externally VERIFIED: 16 complete current-member PSP lobby datagrams, 1880 bytes, zero rejections, confirmed TCP/UDP closure. Stage 4B.4.1 receive diagnostics passed the user's manual macOS run (15/15 CTest entries, real TCP and UDP loopback included). [Stage 4B.3](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) control-plane discovery and departure remain VERIFIED. No outbound PDP, real PTP, translation delivery, native integration or gameplay is established. Earlier gates/results below describe their historical checkpoints.

**Historical Stage 4B.3.1 implementation note:** The Stage 3D design below is historical. The [standalone core and control owner](../mhnet/README.md) are implemented, and Stage 4B.2 restricted control-plane operation has external manual validation. Stage 4B.3.1 adds probe-only expected-peer checks and complete roster diagnostics; it changes no core ownership or transport interface. [Live shared-peer verification](STAGE4B_PEER_EXPERIMENT.md) remains separately gated and unexecuted.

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

## Stage 4B.3.1 diagnostic ownership

The CLI owns only validated Options, a bounded cycle result and immutable copied observations. Existing ControlSocket remains the sole real TCP descriptor owner; Session and its registry remain the sole membership authority. A tool-only read-only predicate checks copied health/control/roster state against current connection, generation and incarnation. Event snapshots support complete diagnostics and transient-history reporting; they do not replace current-state acceptance. No second registry, parser, transport or participant assignment is added. All calls run on the existing single-thread probe loop, with bounded cancellation-aware runtime waits.

The probe owns group eligibility and expected-peer experiment policy, including the non-atomic scan/join safeguard, final active observation and best-effort departure after verification failure. These are diagnostic policies, not original game or universal PRO behavior. Errors preserve primary verification independently of departure and cleanup. Core APIs, data-plane gating and dependency boundaries are unchanged; [manual runtime acceptance](STAGE4B_PEER_EXPERIMENT.md) remains unverified.

## Stage 4B.4.1 receive-only diagnostic boundary

The tool-only `PdpCapture` is the sole diagnostic UDP descriptor owner; ControlSocket remains the sole TCP owner and Session's PeerRegistry remains membership authority. The probe passes immutable current snapshots to the existing pure IPv4 resolver, with additional connection/generation/incarnation/local/active checks. No second registry or simulated-to-real backend is introduced. The small pure lobby layout inspector reuses codec checks but neither translates nor validates body semantics or delivers data.

Capture opens before CONNECT, flushes uncertain queued datagrams on membership/active-roster changes, and closes on explicit budgets, invalidation, departure or cancellation. Raw observations are separate from member acceptance and structural inspection. The POSIX seam has no send operation; Session/native/data sends and PTP remain disabled. [Ownership, packet format and limits](STAGE4B_PDP_EXPERIMENT.md); no new dependency or worker.

## Stage 4B.6 real PDP bridge

The real data plane reuses `Session`/`PdpTransport` unchanged in authority. A POSIX-only `PdpSocketIo` supplies real UDP resources, and `PdpBridge` pumps sends and receives, exposing a native-format lobby interface. Session gained one configuration flag (`experimental_hall`) and a local-recipient check in `receive_lobby`. The full contract is in [TRANSPORT_ADAPTATION.md](TRANSPORT_ADAPTATION.md#stage-4b6-owned-real-pdp-bridge).

**Stage 4B.6.1.** The probe's opt-in `--hall-announce` mode binds a `PdpBridge` to a `ControlSocket` created with an explicit data io. It is the only path where the control owner exposes its Session. See [STAGE4B_HALL_DIAGNOSTIC.md](STAGE4B_HALL_DIAGNOSTIC.md).
