# Stage 3D proposed MHNet interface

**Current checkpoint:** [Stage 4B.4.3 offline lobby schema research](STAGE4B_LOBBY_SCHEMAS.md) is complete for the three observed keys (0x6101, 0x6402, 0x6003); no schema was activated. [Stage 4B.4.2 actual receive-only capture](STAGE4B_PDP_EXPERIMENT.md#completed-stage-4b42-manual-capture) is externally VERIFIED: 16 complete current-member PSP lobby datagrams, 1880 bytes, zero rejections, confirmed TCP/UDP closure. Stage 4B.4.1 receive diagnostics passed the user's manual macOS run (15/15 CTest entries, real TCP and UDP loopback included). [Stage 4B.3](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) control-plane discovery and departure remain VERIFIED. No outbound PDP, real PTP, translation delivery, native integration or gameplay is established. Earlier gates/results below describe their historical checkpoints.

**Historical Stage 4B.3.1 implementation note:** The Stage 3D proposed native/GUI surface below remains a design contract. Stage 4B.3.1 extends only the [standalone diagnostic CLI](STAGE4B_PEER_EXPERIMENT.md#probe-options-and-acceptance-rules), using existing copied Session/ControlSocket state. It adds no native ABI, GUI or production-core API.

This document is a **PROPOSED declarative contract**, not implementation code, original game signatures or a numeric ABI. It narrows the historical [client proposal](../analysis/ios/CLIENT_INTERFACE.md) to confirmed resident PSP requirements. [Transport rules](TRANSPORT_ADAPTATION.md), [identity](../analysis/protocol/IDENTITY_MAPPING.md), [rooms](../analysis/protocol/ROOM_MAPPING.md) and [codec schemas](../analysis/protocol/LOBBY_MESSAGE_MATRIX.md) define its semantics.

## Values and common rules

| Value | Contract |
|---|---|
| Context / Handle / Operation | Opaque value with generation; never native pointer, OS descriptor or PSP guest address |
| ServerConfiguration | Server host/port, nickname, explicit virtualMAC, product 9, selected direct-P2P profile; initial offset 0/relayoff only |
| RoomSelection | Product9 + exact group 8 + family/suffix metadata; native descriptor selection is companion platform state, not part of PRO packets |
| PeerSnapshot | Immutable list of MAC6, alias16, nickname, endpoint/membership/generation; no imposed game player index |
| NativeSessionView | Separate adapter-owned shadow of group/descriptor context and readiness stages; no raw UIKit/GameKit object in core |
| Buffer / ReceivedDatagram | Owned byte sequence plus length/sourceMAC/logical port/generation; source endpoint never inferred from body identity |
| Status / ErrorDetail | Symbolic core status; optional original errno/PSP code and failure layer. No conflation of queued, connected, joined or game synchronized |
| Event | Sequence number, context/membership generation, operation ID, event kind, immutable payload; no borrowed data surviving callback return |

Synchronous operations validate and enqueue/copy atomically, returning immediate status/operation ID. Async operations emit one terminal result plus progress as defined; cancellation is idempotent but not permission to deliver stale success. One worker owns mutation; callers consume copied snapshots/events. Buffers passed for output are borrowed only during a bounded polling call. Platform code must marshal callbacks to its own required executor; core cannot assume UIKit's main thread.

Initial configuration limits are PROPOSED: explicit IPv4 control endpoint and port 1..65535 (default 27312), nickname 1..127 printable ASCII bytes padded with NULs to 128, exact product 9 `ULUS10391`, exact group 8 from the selected family/index, and a configured valid virtual MAC. No UTF/locale conversion, packed host-struct serialization or arbitrary legacy room-number conversion is implicit. Resource limits are explicit configuration: body 768/datagram8192 bytes, four title peers including self, four native-shim slots, bounded control/receive/event queues. Queue admission failure returns NO_SPACE; diagnostics may drop old previews with a drop count, but operation terminal status remains queryable rather than disappearing with a trace entry.

## Required operation families

| Operation family | Inputs → outputs | Preconditions / completion invariant |
|---|---|---|
| create / destroy / reset | Configuration, resource budgets, event sink → context/status | Validate identities/profile; destroy/reset invalidates generations and drains owned resources before terminal completion |
| connect_control / login | Context → operation/progress | Complete TCP/login writes are not acknowledged registration; preserve LOGIN_SENT until responsive operation |
| scan_rooms | Context/product → operation and room snapshot | Parse complete SCAN records then SCAN_COMPLETE; empty completed scan is valid; one outstanding scan initially |
| join_room / leave_room / cancel | Explicit selection / operation → membership events | Generation-scoped; BSSID proves processed join only. No invented leave ACK; stale join completion cannot restore membership |
| peers / local_identity / status | Context → immutable snapshot/value | Identity encoding stable; roster order distinct from game participant assignment; status exposes layers separately |
| pdp_open / pdp_close | MAC/port/capacity / handle → handle/status | Own logical bindings/refcounts; final close drains resource ownership |
| pdp_send / pdp_receive | Handle, MAC, port, bytes / output capacity → accepted count or full datagram/required size | Preserve datagrams, source membership and supported codec; TOO_SMALL does not consume in core |
| ptp_open / ptp_listen | Local/remote MAC+ports, buffer/retry/backlog → handle | Allocate owned core handle; native ignored args remain native-shim concerns |
| ptp_connect / ptp_accept | Handle, deadline/nonblocking policy → pending/completion; accept yields separate core handle/peer/port | No duplicate socket per poll; native shim handles consumed-listener slot contract |
| ptp_send / ptp_receive / ptp_close | Handle, bytes or capacity → queue admission/stream count/status | Atomic full-buffer admission; partial OS progress internal; receive stream boundaries independent of read calls |
| connection_status | Handle → state, queued/free byte counts, error | Real core state, with native synthetic-status compatibility isolated and tested |
| poll_events / diagnostics | Cursor/filter → immutable events / bounded trace | No user callbacks under locks, no reentrancy into mutation, redacted/export-controlled by owning platform |

No mandatory Matching, GameMode, Discover, flush, chat, relay or ENet API is added. These can only enter a later version on new title evidence and explicit scope. Diagnostics may exercise a synthetic record codec without any socket or game process.

## Native ABI bridge responsibilities

The [25-address coverage set](../analysis/ios/CLIENT_INTERFACE.md#smallest-complete-candidate-surface) comprises eleven data facades, two local identity aliases, one roster wrapper and eleven lifecycle/group/status entries. It is a candidate coverage boundary, not25 patches or a deployable hook signature. The bridge converts consumed ARM64 lanes/length side effects, four virtual slots, synchronous polling and lifecycle status into the core contract. It also supplies current-generation identity and native descriptor context to the application path.

Replacing only send/receive leaves GameKit authentication, group membership and peer lists active. Supplying a synthetic alias to unreplaced GameKit send code is invalid. A future integration must account for all reached companion services and prove no stale callbacks can mutate the replacement roster. No binary hook or native object layout modification is selected here.

## Future platform-neutral GUI surface

| Request/view | Allowed data and behavior |
|---|---|
| configure_server | Edit server endpoint, nickname and profile; identity collision/status visible without game-private pointers |
| discover_rooms | Request refresh; show explicit family/suffix/group and occupancy evidence, not guessed successful game synchronization |
| select_room | Choose a stable RoomSelection from 24 entries in the selected family; no required HR/code bijection |
| join / leave | Operation ID and progress/cancel/error; buttons reflect pending state |
| connection_status | Distinct control responsiveness, PRO membership, peer readiness and game synchronization stages |
| participants | Copied peer snapshot and any separately confirmed game participant assignment; do not fabricate leader/HR values |
| diagnostics | Bounded events, failure layer, optional local capture export controlled by platform |

The future PSP-inspired GUI is a consumer of these values/events. Core depends on no GameKit, Lobi, UIKit, GUI toolkit or current patcher engine. Server configuration and room selection can be tested with a mock UI. This stage changes no GUI or production code.

## Stage 4B.3.1 diagnostic CLI additions

The tool-only [Options and CycleResult](../mhnet/tools/pro_probe.hpp) add grouped `--require-existing-group`, `--expect-peer-mac` and `--expect-peer-ip` policy. Supply all three with positive observation time; omission retains legacy behavior. The read-only `expected_peer_active` predicate requires both fields in one active nonlocal current-generation entry and matching owner connection/incarnation. No nickname/BSSID-only or split-record match qualifies. Result fields distinguish requested verification, observed-once, active at final observation, transient removal, shared predicate, verification status, departure attempt/status and existing cleanup/terminal results. Activity is the recorded pre-departure observation, not post-close membership.

All arguments are checked before sockets, including direct Options callers. Existing server/source restrictions, validated group formatter, timeout/observation/cleanup bounds, cycles and reconnect policy are retained. Full identity diagnostics are escaped and bounded by the existing registry/wire limits. [Exact semantics and manual gate](STAGE4B_PEER_EXPERIMENT.md#probe-options-and-acceptance-rules). This extends no public native/GUI ABI or production networking interface.

## Stage 4B.4.1 receive-only diagnostic options

The tool adds `--pdp-receive`, mandatory `--pdp-port-offset 0`, and packet/byte/capture-time limits. It requires existing shared-peer verification, explicit source127.0.0.2, one cycle and capture time no greater than observation time. All settings validate before socket creation; omission opens no UDP socket. CycleResult adds copied UDP endpoint/lifetime, packet/acceptance and descriptor accounting. See [exact ranges, output and proposed command](STAGE4B_PDP_EXPERIMENT.md#opt-in-limits-and-output).

The pure `inspect_lobby_datagram_layout` API reports existing allowlisted header/length/sentinel and complete-record boundaries only. It has no registry, translation output or forwarding permission; unknown schema/body semantics remain unknown. No native ABI, GUI, ControlSocket or Session API change is made.
