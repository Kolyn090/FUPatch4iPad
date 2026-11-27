# Stage 3C PSP/native application serialization

Scope: connected resident PSP constructors, send/receive wrappers and parsers in the [hash-identified ELF](BINARY_IDENTITY.md), compared with [native Stage 3B](../ios/SERIALIZATION.md). All PSP addresses below are MIPS VAs; native addresses have the separate `0x100...` ARM64 namespace. Structural equivalence is CONFIRMED statically where supported; no runtime compatibility is VERIFIED.

## Gameplay framing

PSP **0x088A7860** constructs the datagram/bulk path; **0x088A812C** constructs reliable records and optional peer-state vectors. The native **0x100008270** combines corresponding operations. PSP **0x088A7BDC** receives datagrams, **0x088A8E3C** accumulates reliable input, and **0x088A8C78** tests complete records. These correspond behaviorally to native **0x100008634** and **0x100009B9C**, not by instruction similarity.

| Offset | PSP behavior | Native behavior / relationship |
|---|---|---|
| 0, u8 | Total length including six-byte header; sender budgets 0xF9 body bytes or 0xF5 after vector | Same field, budgets and <=255-byte framing |
| 1, u8 | Category low nibble; datagram path writes 3; bit 0x10 adds peer-state vector | Same recovered framing bits |
| 2, u8 | Sender index from network object +0x23 | Same role; actual participant-index mapping still needed |
| 3, u8 | Per-peer counter-like byte, incremented/compared with stored state | Same mechanism in bounded paths; full lifecycle meaning remains INFERRED |
| 4..5, BE16 | Sequence-like value through PSP byte-swap helper 0x088AD0D4 and receiver counterpart | Same width/endian role; native helpers 0x10021835C / 0x100218368 |
| 6 onward | Records copied using each source record's first-byte length, optionally after four peer-state bytes | Same outer gameplay framing; command bodies not exhaustively matched |

PSP sender **0x088A79E4** calls PDP wrapper 0x088AAFA4 with logical port **0x4E21 / 20001** in the delay slot at **0x088A79E8**. The reliable constructor calls 0x088AAD58 with per-peer handles. Receiver identity checks use six bytes in Adhoc mode, four bytes in the separate infrastructure branch; native uses 16-byte identities.

Parser **0x088A8C78** copies six header bytes, requires available >=6, reads total byte0, and waits until total-6 body bytes are available. Total==6 returns **-6**; incomplete returns 0; total<6 invokes the framing-error path. Native 0x100009B9C has matching complete/incomplete/empty-header behavior. PSP 0x088A8E3C accumulates per-peer stream bytes, skips negative parse lengths, routes category 2 versus other records into different queues, and retains incomplete tails with memmove. PSP port-specific datagram receive goes through 0x088AAF28. Thus framing is IDENTICAL in the recovered fields, while complete gameplay-command semantics remain UNKNOWN.

One confirmed implementation difference: PSP reliable constructor **0x088A812C** consults PTP status/buffer availability and can skip a source record whose second byte equals 1 under its pressure condition. The native constructor's inspected loop does not contain that same PTP-status branch. Equal header formats are not a proof of identical scheduling or command selection.

## Lobby/control sequence layer

PSP **0x088ADA44** and native **0x1002186F8** both enqueue a **BE32 sequence prefix followed by a supplied record**. Zero-mode emits sequence zero once; repeated mode emits/advances a counter by record length+4. Local 32-byte queue metadata is not transmitted. PSP peer addressing uses six meaningful MAC bytes inside that metadata; native stores 16 peer-string bytes. PSP **0x088ADBA4** and native **0x100218814** pump these queues using a nominal 250000-us code threshold and repeat count.

PSP **0x088AD87C** / native **0x100218584** filter peer/sequence state, strip the prefix and deliver records; PSP callers use logical port **10000**. PSP sequence registration covers up to 15 remote entries in the inspected helper, versus three in the native helper. The prefix mechanism is similar but queue capacity/membership limits are not globally identical.

## Confirmed lobby header difference

PSP constructor **0x088AFE90** copies **six destination bytes** to builder+14, writes trailing sentinels at builder+22/+23, and starts appended body at builder+24. Sender **0x088B012C** passes **builder+4**, length **body+0x14** to 0x088ADA44. This establishes a **20-byte PSP wire header**, independently of the original hypothesis. Native **0x10000E5CC / 0x10000E7E4** use **30 bytes** and a 16-byte destination.

| Field | PSP record offset / size | Native record offset / size | Confirmed comparison |
|---|---|---|---|
| Family | 0 / 1 | 0 / 1 | Same compared table values |
| Message kind | 1 / 1 | 1 / 1 | Same compared table values |
| Category/subtype | 2 / BE16 | 2 / BE16 | Same compared table values |
| Body length | 4 / BE16 | 4 / BE16 | Same position/encoding; values must change if translated bodies change |
| Transaction-like field | 6 / BE16 | 6 / BE16 | Same position; PSP kind-2 rows equal the native mask rows 16,18,20,26,29,34 across the compared 38-row range |
| Status/result | 8 / BE16 | 8 / BE16 | Same position/encoding |
| Destination | 10..15 / **MAC[6]** | 10..25 / **peer[16]** | Confirmed incompatible representation/width |
| Repeat-related byte | 16 / 1 | 26 / 1 | Same compared values; shifted by 10 |
| Unassigned byte | 17 / 1 | 27 / 1 | Meaning/complete initialization UNKNOWN |
| FF FF sentinel | 18..19 / 2 | 28..29 / 2 | Same stored bytes; shifted by 10 |
| Appended body | **20** onward | **30** onward | Confirmed shift; bodies require separate schema analysis |

The four host-endian builder bytes preceding each wire header are not transmitted. With the shared sequence prefix, the PSP body begins at datagram offset **24**, native at **34**, before native's additional GameKit envelope. PSP receive validator **0x088AFC34** reads BE body length at record+4, requires length+20, compares destination at +10 for six bytes, and filters self/sender separately. Native **0x10000E3AC** uses length+30 and 16-byte comparisons. The source identity is supplied by the receive transport argument in these paths; no separate source-identity field was established in this fixed header.

## Message identifiers and representative bodies

All **38 compared constructor rows across five fields** match: PSP category table 0x089B2A7C, subtype 0x089B2AA4, kind 0x089B2B1C, family 0x089B2ACC and repeat 0x089B2AF4 versus the five native tables documented in Stage 3B. This is table/ID equivalence, not a blanket packet-body equivalence claim.

| Identifier / index | PSP producer | Native producer | Bounded body comparison |
|---|---|---|---|
| **0x6402 / 10** | 0x088AE598 | 0x10000D1A8 | Both append a BE16-length-prefixed descriptor, then BE16-length-prefixed caller bytes using size at caller+0x300. Descriptor contents/embedded identities need translation review |
| **0x6404 / 12** | 0x088AE718 | 0x10000D328 | Same two components, explicit destination, copied return header; PSP copies 20 header bytes, native 30 |
| **0x6701 / 28** | 0x088B1CA8 | 0x100010410 | Both append one BE16 argument and one u8 argument: fixed **three-byte body**. PSP record 23 bytes / prefixed datagram 27; native record 33 / prefixed datagram 37, before GameKit |

PSP scalar appenders include **0x088B0010** (BE16) and **0x088B00DC** (BE16 length plus bytes); **0x088AFFD0** writes the BE body length. PSP **0x088B0284** appends a descriptor using its size at +0x12, like native 0x10000E8AC. Such descriptors are copied objects, so identical length-wrapper code cannot establish that their identity-bearing contents match.

PSP lobby dispatcher **0x088AE894** receives through 0x088AFC34 on port 10000. Representative constructors connect directly to 0x088B012C→0x088ADA44→0x088ADBA4→PDP send. Its complete handler semantics and every quest/combat record were intentionally not reconstructed. The IDs are structural keys, not invented original message names.

```mermaid
flowchart TB
    N["Native lobby: sequence4 + header 30 + body"] --> T["Required application translator: identity, lengths, schema"]
    T --> P["PSP lobby: sequence4 + header 20 + body"]
    G["Shared six-byte gameplay framing"] -.-> U["Gameplay bodies / participant indices still need comparison"]
    M["Native GameKit envelope4"] --> A["Transport adapter removes platform envelope"]
    A --> N
```

The translator box is a **required architectural responsibility**, not implemented code. Its full body policy is UNKNOWN. It must translate destination identity and all shifted header/body boundaries, update serialized lengths and repeated-prefix sequencing when record sizes change, preserve transaction/status/repeat behavior, and inspect embedded descriptors/identity references. A ten-byte deletion alone is insufficiently justified. The central conclusion is therefore **application-level lobby translation is required**; transport/lifecycle adaptation alone cannot make the compared lobby records compatible. Full gameplay interoperability remains unproven.
