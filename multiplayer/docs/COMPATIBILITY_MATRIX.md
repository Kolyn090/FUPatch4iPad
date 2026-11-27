# Stage 3C PSP/native compatibility matrix

This is a **static** comparison of the [hash-identified PSP ELF](../analysis/psp/BINARY_IDENTITY.md) with the [native common baseline](../analysis/ios/BINARY_IDENTITY.md). It does not establish runtime interoperability. IDENTICAL means the **bounded feature named in the row** matches; ADAPTABLE means a defined semantic adapter appears possible; DIFFERENT means confirmed incompatible representation/behavior; UNKNOWN means insufficient evidence. Confidence is separate: CONFIRMED static evidence, INFERRED interpretation, VERIFIED runtime observation, UNKNOWN absent evidence. No row is runtime VERIFIED.

| Subsystem | Classification | Confidence / evidence | Consequence or remaining gate |
|---|---|---|---|
| Gameplay record framing | IDENTICAL | CONFIRMED: six-byte layout, length byte, flags, BE16 field, optional vector and parser cases in [serialization](../analysis/psp/SERIALIZATION.md#gameplay-framing) | Compare participant mapping and command bodies before forwarding gameplay blindly |
| Complete gameplay payload semantics | UNKNOWN | UNKNOWN: representative outer copies, not full quest/combat/authority schemas | More bounded schema/handler comparisons and eventual synchronized gameplay tests |
| Lobby message framing | DIFFERENT | CONFIRMED: PSP 20/MAC[6], native 30/peer[16]; constructor, send and receive paths agree | Application translator required; shift fields/body and validate lengths, identities, embedded bodies and sequencing |
| Lobby identifiers / constructor tables | IDENTICAL | CONFIRMED: all 38 compared rows across five fields; IDs 0x6402/0x6404/6701 connected to producers | Equal keys do not prove equal handler meaning or complete bodies |
| Sample6701 scalar body | IDENTICAL | CONFIRMED: BE16 plus u8 on both sides | Whole record still incompatible because fixed header differs |
| Peer identity | DIFFERENT | CONFIRMED: PSP MAC[6] versus native peer[16]; both embedded in lobby | Bijection appears feasible, but alias collision/lifetime/ordering policy unresolved |
| Broadcast behavior | ADAPTABLE | INFERRED adapter over CONFIRMED FF6 versus native twelve-X sentinel and inner filtering | Translate transport fan-out and application destination together |
| Logical ports | IDENTICAL | CONFIRMED bounded paths: lobby10000, bulk20001, per-peer reliable20000+participant index | Physical endpoints and participant permutation still need adaptation |
| Group names / numeric rooms / bit30 | UNKNOWN | UNKNOWN mapping: PSP MHP2Q0/MHP2A0+ASCII00..23 versus native numeric group/bit30 | Connect Q/A prefix selection to native room values and higher-level selection; no arbitrary stringify/modulo rule |
| Player ordering / leader authority | UNKNOWN | UNKNOWN PSP ordering/leader compared with native self0/minimum-name rule | Prevent incorrect sender/vector/host indexing; overlays may contain relevant logic |
| PDP semantics | ADAPTABLE | INFERRED over CONFIRMED game wrappers and [source transport](../analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification) | Bind ports, translate handles/identity/status, preserve datagrams, select short-buffer policy |
| PTP semantics | ADAPTABLE | INFERRED over CONFIRMED separate PSP accept handle versus native slot reuse; partial counts/status differ | Listener ownership, stream accumulation, complete native sends, backpressure and cancellation |
| AdhocMatching | UNKNOWN | No library/import/direct call recovered in resident PSP scope; no native matching-option ABI | Exclude from evidence-based minimum; cannot prove universal non-use across missing overlays |
| GameMode | UNKNOWN | No import/direct call recovered in resident scope | No observed mandatory implementation; other modes/indirect coverage incomplete |
| Session lifecycle | ADAPTABLE | INFERRED: PSP Net/Adhoc/ctl/utility tasks versus native auth/32-target loop; [session evidence](../analysis/psp/SESSION.md) | Define readiness, scan/join, disconnect/retry/cancel and event generations explicitly |
| Error handling | ADAPTABLE | INFERRED adapter over CONFIRMED normalization/pending/short-send differences | Preserve caller-visible results and side effects; no real failure trace measured here |
| Callback scheduling | UNKNOWN | Static event forwarding recovered, actual threads/order/timing absent | Authorized runtime tracing required; no fabricated executor equivalence |

## Integration conclusion and minimum scope

**Application-level lobby translation is required.** Removing native's GameKit envelope and replacing its transport/lifecycle alone leaves a demonstrably incompatible lobby record. Shared gameplay framing and matching lobby IDs make further work plausible, but neither full body compatibility nor an adequate complete translator has been established. Evidence does not yet justify either a transport-only solution or a claim that full protocol reconstruction is unavoidable.

The minimum expected MHNet responsibilities are local direct control login/scan/join/leave/peer events, product/group and identity registry, PDP datagrams, PTP open/connect/listen/accept/send/receive/close plus game-required status, native lifecycle/roster/handle/error bridging, and an application codec for lobby headers and any differing embedded fields. The [25 native entry addresses](../analysis/ios/CLIENT_INTERFACE.md#smallest-complete-candidate-surface) are coverage boundaries, not 25 mandatory backend APIs or approved hooks. Matching, GameMode, Discover, relay and chat are not established requirements of the observed resident game path.

```mermaid
flowchart TD
    G["Native game serializers and task callers"] --> C["Required lobby codec / participant mapping"]
    G --> L["Lifecycle, roster, handle and error bridge"]
    C --> T["PDP datagrams / PTP streams"]
    L --> T
    T --> P["PPSSPP direct backend / actual PSP title"]
    U["Unresolved bodies, group mapping, ordering, timing"] -.-> C
    U -.-> L
```

All adapter boxes are proposals, not implementation. Dashed edges are unresolved constraints. Next gates are [listed in the roadmap](ROADMAP.md#stage-3c-outcome-and-remaining-gates); none authorizes live networking or production changes.
