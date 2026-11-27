# Stage 3D representative gameplay compatibility

This is a targeted static comparison, not an exhaustive quest/combat specification. See [Stage 3C framing evidence](../psp/SERIALIZATION.md#gameplay-framing), [participant dependencies](PARTICIPANT_ORDERING.md) and [lobby classifications](LOBBY_MESSAGE_MATRIX.md). CONFIRMED is static; PROPOSED is adapter/test policy; no runtime interoperability is VERIFIED. Missing PSP overlays and generic MIPS/EABI interpretation limit complete handler coverage.

## What is already equal

Both implementations use six-byte gameplay framing: byte 0 total length, byte 1 category/flags, byte 2 sender index, byte 3 epoch-like value, BE16 at+4 and variable subrecords from+6, optionally after a four-byte state vector. PSP 0x088A7860/0x088A812C correspond to native 0x100008270; PSP 0x088A8C78 corresponds to native 0x100009B9C. Complete/incomplete/empty-header behavior matches. Each inner record's first byte is its copy length; queue/dispatch code requires at least four bytes.

These are application records above PDP/PTP. They are not the native GameKit envelope, lobby header or PRO control packets. Equal copies establish the bounded framing, not arbitrary inner payload semantics.

Equal bodies also do not require equal scheduling constants. Native upper config0x1002C1014 supplies float60.0 at config+0x4C, whereas PSP 0x088AB068 supplies20.0. Initializers copy that field to game-state+0x130; native controller0x100008EB8 and PSP 0x088A920C use it in a per-peer inactivity comparison. These are code-level intervals, not observed wall-clock measurements. The same producers supply60.0 at config+0x54. Preserve the caller-facing native lifecycle policy deliberately; do not call timeout equality a prerequisite for bytewise body preservation. PSP's reliable producer also has the PTP-pressure selection difference retained in [Stage 3C](../psp/SERIALIZATION.md#gameplay-framing).

## Confirmed anonymous session-control records

New targeted constructor evidence supports preserving these **inner records** unchanged when the participant and session state agree. Labels describe state effects, not original game message names or quest actions.

| Inner command at+2 | Complete inner bytes | PSP producer | Native producer | Bounded effect / confidence |
|---|---|---|---|---|
| 1 | `04 00 01 ff` | 0x088A868C, called during 0x088A93A4 initial progression | Initial progression in 0x100008EB8 | Readiness/progression exchange; same four stored bytes; CONFIRMED |
| 2 | `05 00 02 ff XX` | 0x088A86BC | 0x100009758 | One extra caller-supplied byte; native local peer state 3→4 and remote handler stores the byte; exact complete bytes CONFIRMED, user-visible meaning UNKNOWN |
| 3 | `04 00 03 ff` | 0x088A86F0 | 0x1000097E4 | Native local peer state 4→3; same four stored bytes; CONFIRMED |
| 4 | `04 00 04 ff` | 0x088A8720 | 0x10000985C | Native participant state 3→5 plus controller state 6; same four stored bytes; departure-like interpretation INFERRED |

PSP tail-sharing can make decompiler bodies overlap queue helper 0x088A85F4. Instructions independently establish bytes: **0x088A8698/A0/AC/B0** write length 4, command 1, zero andFF; **0x088A86C8/D0/D4/E0/E4** write length 5, extra byte, command 2, zero andFF. Native **0x100009794/A0/A8/B0/B4** write the five command 2 bytes. Native command 3 stores are **0x10000981C/820/828/830**; command 4 stores **0x10000988C/898/89C/8A4**. Byte1 remains zero; byte 3 isFF. Neither byte is named a player index on this evidence.

Native category 1 receiver handling within 0x100008EB8 dispatches inner byte 2: command 1 changes compatible remote readiness state 1→2 and queues the same response; command 2 changes state 3→4 and stores byte 4; command 3 changes4→3; command 4 marks state 5 from 3. PSP category 1 route 0x088A8988→**0x088A874C** has matching guarded command 2/3/4 state changes and byte 4 storage; command 1 invokes the readiness state helper, queues 0x088A868C and marks the sender's participant bit. These transitions have guards; replaying a correct byte vector in an arbitrary state does not establish a valid application exchange.

**PROPOSED unchanged-forwarding allowlist:** complete inner commands 1..4 with their exact lengths/byte 1/byte 3, only under the recovered category and a coherent game participant mapping. This is sufficient for deterministic fixture tests and a later bounded control-message experiment. It is not permission to reinterpret a quest command as one of these values. Outer sender index, epoch, BE16 sequence and optional vector remain game-managed; no generic index rewrite is authorized by matching bytes.

## Representative requested operations and limits

| Operation | Connected static evidence | Assessment / next bounded evidence |
|---|---|---|
| Gathering Hall presence / discovery | Lobby participant descriptors and identity-bearing rows in [matrix](LOBBY_MESSAGE_MATRIX.md); gameplay config receives count/local-index/identity array | Lobby identity translation required; complete semantic presence exchange is not proven by gameplay framing |
| Player state synchronization | Optional peer-state vector and anonymous commands 1..4 above | Bounded protocol-state forwarding supported; full hunter/avatar state payload UNKNOWN |
| Quest posting / acceptance | Generic game callback path receives length-prefixed category 2/3 commands; no paired quest-ID/body producer/consumer established in this focused pass | UNKNOWN; capture one post/accept flow and compare identified command bodies/handlers |
| Quest initialization | Common connection setup, readiness command 1 and count/index config are connected | Low-level readiness is established; quest initialization body/state equivalence UNKNOWN |
| Quest departure | Anonymous command 2 changes a protocol wait/state byte; no evidence names it quest departure | UNKNOWN; do not assign quest semantics from state numbers or the extra byte |
| Movement / gameplay synchronization | Native callback 0x1002C1118 dispatches inner byte 3; configured by 0x1002C1014. It routes selected families into game objects/handlers | Complete corresponding PSP field/schema comparison UNKNOWN; no movement record passthrough claim |
| Player departure | Command4 and per-index error/close paths, platform roster removal and ctl membership are separately recovered | Anonymous control body matches; lobby/quest participant removal, authority transfer and reconnect still need runtime correlation |

Native game-level callback **0x1002C1118** reads inner byte 3 at **0x1002C115C**, special-cases value 7, excludes a local game-object index in another branch, then dispatches values 1..10 via table **0x1002C1238**. Values 1..4 call a participant object's virtual handler; other targets include 0x1001EF894,0x1002C1400 and 0x1002C18A0. PSP upper callback **0x088AB35C**, registered by 0x088AB068, has the same bounded role split: special 7, participant virtual dispatch for 1..4, other targets for 8/10. Helper **0x088AB500** explicitly reads bytes 2/3 and returns byte 3 as this dispatch family. Its value 8 target is overlay VA **0x09AB3640**, outside this ELF's file-backed load range. These routing correspondences support a shared architecture but do not establish those bodies/consumers as bytewise equal or assign quest/movement names. The callback's first argument is the already resolved participant index, so transport/game ordering remains material even when the inner body has no visible MAC.

## Prototype gate and runtime questions

**PROPOSED:** Stage 4A can implement/test common framing and the four anonymous control bodies as synthetic fixtures, preserving bytewise fields and validating exact lengths. For actual title payloads, report unsupported schemas rather than silently declaring all category 2/3 bytes compatible. An optional raw capture diagnostic may record unknown bytes in a later authorized experiment; it must not promote them to a supported interoperability path.

Before native shared-hall/gameplay claims, collect paired native/PSP producers and receivers for one hall join, one hunter-state update, one quest post/accept/init/departure, one movement interval and one player leave. Record exact version/product, message boundaries, identities/game indices, lengths, bytes, state changes and error results. Compare one operation at a time; transport send success alone is not semantic acceptance. If a body diverges, recover only that schema and required consumer fields, not every combat command.

A limited lobby translator plus the proven framing/control bodies is therefore **insufficient evidence for complete hall or quest interoperability**. No additional broad static audit is needed to start a standalone codec/identity/transport prototype; actual game acceptance remains conditional on bounded schema and runtime evidence.
