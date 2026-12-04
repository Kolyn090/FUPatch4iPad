# Stage 3D lobby message matrix

**Stage 4D.1 correction:** rows 14 and 21 are not HEADER_ONLY on success. Their constructors
call PSP `088B63A4` / native `100012B18` to append a structured room advertisement. Row 14
has an empty `0x8000` response; row 21 requires the body. The historical classifications, totals
and default 17-row claims below are superseded by the [current bounded quest schemas](../../docs/STAGE4D1_QUEST_ADVERTISEMENT_JOINING.md).
The corrected default table has 15 rows; quest schemas require `experimental_hall`.

All addresses are **virtual addresses**: PSP `0x088...` MIPS; native `0x100...` ARM64. Original symbols were not recovered. CONFIRMED denotes static constructor/decoder/dispatch evidence; interpretation is INFERRED, new adapter policy PROPOSED, missing facts UNKNOWN. No interoperability is VERIFIED. Inputs and processor limits remain those in [PSP identity](../psp/BINARY_IDENTITY.md) and [native identity](../ios/BINARY_IDENTITY.md).

## Scope and classification

The complete 38-row constructor and receiver key/kind tables were compared, not just their three previous examples. Direct ordinary constructors were recovered for **34 rows on each platform**; rows 9/11/25/33 have reached receivers but their ordinary producers were not recovered by this targeted pass. Unknown producers are not absent messages. All 38 receiver pointers resolve into resident code on both platforms. No quest/overlay completeness is claimed.

Classification is required translation scope, separate from confidence and readiness:

- **HEADER_ONLY (14):** complete inspected producers append zero body bytes on both platforms. Safe body preservation is trivial; routing, registry, transaction and game state still matter.
- **HEADER_AND_BODY (3):** complete bounded body grammar has explicit identities requiring conversion; no opaque blobs in these three grammars.
- **SPECIAL_HANDLING (3):** confirmed roster/participant/state handling beyond a header/identity field substitution; opaque descriptor/minidata parts also remain unresolved.
- **UNKNOWN (18):** incomplete producer/schema or insufficient semantic evidence for unchanged scalar/body forwarding. Matching metadata is not used to promote them to HEADER_ONLY.

These are conservative allowlist categories, not proof that the first 17 rows constitute a sufficient Gathering Hall protocol. In particular initial descriptor exchange and roster synchronization still block a complete native/PSP lobby codec. [Codec contract](LOBBY_TRANSLATION.md), [participant policy](PARTICIPANT_ORDERING.md), [readiness gates](../../docs/IMPLEMENTATION_PLAN.md).

## Dispatch and shared fields

PSP keys/kinds are at **0x089B296C / 0x089B2994 / 0x089B29BC**, handlers at **0x089B29E4** (38 little-endian32-bit pointers); native keys/kinds at **0x1004BE2F4 / 0x1004BE31A / 0x1004BE340**, handlers at **0x100619370** (38 little-endian64-bit pointers). Both lookup loops match **BE16 category/subtype plus kind**, then invoke the pointer: PSP **0x088AEB80**, native **0x10000DC78**. The same identifier with different kind is a different row, e.g.0x6603/kind1 versus kind2.

The receive boundary PSP **0x088AE988** / native **0x10000D450** saves the header, reads family/kind/key/body length/transaction/status, and applies current-mode filters. Kind2 additionally checks the transaction/history table through PSP **0x088B6E14** / native **0x1000146F0**. Error status high-bit handling and family restrictions are game state behavior, not bytes to invent in a translator. Those helpers search128 entries by key+transaction; they do not prove that matching entries are safe after reconnect.

All rows share the [20↔30-byte header mapping](LOBBY_TRANSLATION.md#fixed-header). No separate fixed-header source identity was recovered; transport sender context is external. BE16 body length counts only appended bytes, not header or BE32 sequence prefix. Transaction is copied on kind2 constructor rows 16/18/20/26/29/34, incremented otherwise in the shared builder. Repeat values below drive sender-local retries. Received nonzero prefixes must be unsigned strictly newer, not an exact byte-stride increment; preserve prefix and duplicate identity when resizing records, as specified in the codec.

The builders append byte-packed data without new alignment between typed fields. `D`/`B`/`X` copied bytes may contain internal host-endian fields/padding; that part is UNKNOWN. The fixed destination changes6→16 bytes; nested identity containers differ **8→16** bytes. These are distinct layouts.

## Address and metadata matrix

`—` means ordinary constructor not recovered, not a proved absence. Multiple known producers are separated by `/`. The confidence of table values and receiver addresses is CONFIRMED for every row; classification limits are described in the body matrix.

| Row | ID / kind | Family / repeat | PSP constructor | PSP receiver | Native constructor | Native receiver | Classification |
|---:|---|---|---|---|---|---|---|
| 0 | 0x6001 / 0x10 | 2 / 2 | `0x088B75B8` | `0x088b7728` | `0x100014D2C` | `0x1000153a0` | HEADER_ONLY |
| 1 | 0x6002 / 0x10 | 2 / 2 | `0x088B7790` | `0x088b7688` | `0x10001542C` | `0x100015308` | HEADER_ONLY |
| 2 | 0x6003 / 0x10 | 2 / 2 | `0x088AF110` | `0x088af1d4` | `0x10000D450` | `0x10000d9d4` | HEADER_ONLY |
| 3 | 0x6004 / 0x10 | 2 / 2 | `0x088AF25C` | `0x088af32c` | `0x10000D450` / `0x10000D9D4` | `0x10000daac` | HEADER_ONLY |
| 4 | 0x6005 / 0x10 | 2 / 2 | `0x088AF364` | `0x088af454` | `0x10000DB0C` | `0x10000dba4` | UNKNOWN |
| 5 | 0x6201 / 0x10 | 2 / 2 | `0x088B1204` | `0x088af500` | `0x10000FBC4` | `0x10000dcec` | UNKNOWN |
| 6 | 0x6202 / 0x10 | 2 / 2 | `0x088AF5E4` | `0x088b13b8` | `0x10000DCEC` | `0x10000fd00` | UNKNOWN |
| 7 | 0x6205 / 0x10 | 2 / 0 | `0x088B14C0` | `0x088af6ec` | `0x10000FE0C` | `0x10000dff0` | HEADER_ONLY |
| 8 | 0x6101 / 0x10 | 2 / 5 | `0x088B158C` | `0x088af75c` | `0x10000FE7C` | `0x10000e118` | UNKNOWN |
| 9 | 0x6401 / 0x10 | 1 / 0 | — | `0x088ae514` | — | `0x10000d11c` | UNKNOWN |
| 10 | 0x6402 / 0x10 | 1 / 0 | `0x088AE598` | `0x088ae610` | `0x10000D1A8` | `0x10000d214` | UNKNOWN |
| 11 | 0x6403 / 0x10 | 1 / 0 | — | `0x088ae694` | — | `0x10000d29c` | UNKNOWN |
| 12 | 0x6404 / 0x10 | 1 / 0 | `0x088AE718` | `0x088ae814` | `0x10000D328` | `0x10000d3c8` | UNKNOWN |
| 13 | 0x6601 / 0x10 | 1 / 0 | `0x088B4950` | `0x088b4a6c` | `0x1000127F8` | `0x100012a28` | HEADER_ONLY |
| 14 | 0x6602 / 0x10 | 1 / 0 | `0x088B4A94` | `0x088b4a14` | `0x100012A7C` | `0x100012864` | HEADER_ONLY |
| 15 | 0x6603 / 0x1 | 1 / 5 | `0x088B4E54` | `0x088b4fac` | `0x100012E60` | `0x100012f4c` | UNKNOWN |
| 16 | 0x6603 / 0x2 | 1 / 5 | `0x088B5380` | `0x088b4fa4` | `0x100013264` | `0x100012f44` | HEADER_ONLY |
| 17 | 0x6604 / 0x1 | 1 / 5 | `0x088B5478` | `0x088b5568` | `0x100013554` | `0x1000135e4` | UNKNOWN |
| 18 | 0x6604 / 0x2 | 1 / 5 | `0x088B57A0` | `0x088b5560` | `0x100013908` | `0x1000135dc` | HEADER_ONLY |
| 19 | 0x6605 / 0x1 | 1 / 5 | `0x088B5898` | `0x088b5a70` | `0x1000139F0` | `0x100013b78` | HEADER_ONLY |
| 20 | 0x6605 / 0x2 | 1 / 5 | `0x088B5AC8` | `0x088b5968` | `0x100013BF0` | `0x100013a68` | SPECIAL_HANDLING |
| 21 | 0x6606 / 0x10 | 1 / 0 | `0x088B4B94` | `0x088b4c64` | `0x100012BBC` | `0x100012c2c` | HEADER_ONLY |
| 22 | 0x6507 / 0x10 | 1 / 0 | `0x088B4CA4` | `0x088b4d78` | `0x100012C70` | `0x100012cf0` | HEADER_AND_BODY |
| 23 | 0x6608 / 0x10 | 1 / 0 | `0x088B5C30` | `0x088b5d3c` | `0x100013410` | `0x100013d18` | SPECIAL_HANDLING |
| 24 | 0x6609 / 0x10 | 1 / 0 | `0x088B5EDC` | `0x088b5fc8` | `0x100013870` | `0x100013dd4` | HEADER_AND_BODY |
| 25 | 0x660A / 0x1 | 1 / 0 | — | `0x088b60e8` | — | `0x100013ec0` | UNKNOWN |
| 26 | 0x660A / 0x2 | 1 / 0 | `0x088B614C` | `0x088b608c` | `0x100013F78` | `0x100013e74` | UNKNOWN |
| 27 | 0x660B / 0x10 | 1 / 0 | `0x088B624C` | `0x088b6338` | `0x1000134BC` | `0x100014018` | HEADER_AND_BODY |
| 28 | 0x6701 / 0x1 | 1 / 5 | `0x088B1CA8` | `0x088b1db0` | `0x100010410` | `0x1000104b8` | UNKNOWN |
| 29 | 0x6701 / 0x2 | 1 / 5 | `0x088B1F2C` | `0x088b1da8` | `0x1000107EC` | `0x1000104b0` | HEADER_ONLY |
| 30 | 0x6702 / 0x10 | 1 / 5 | `0x088B2300` | `0x088b2424` | `0x100010AA0` | `0x100010be8` | UNKNOWN |
| 31 | 0x6703 / 0x10 | 1 / 5 | `0x088B24E4` | `0x088b23e8` | `0x100010C9C` | `0x100010b28` | HEADER_ONLY |
| 32 | 0x6704 / 0x10 | 1 / 0 | `0x088B2854` | `0x088b29a4` | `0x100010F0C` | `0x100010ffc` | SPECIAL_HANDLING |
| 33 | 0x6705 / 0x1 | 1 / 5 | — | `0x088b2058` | — | `0x100010904` | UNKNOWN |
| 34 | 0x6705 / 0x2 | 1 / 5 | `0x088B20C4` | `0x088b2024` | `0x100010988` | `0x1000108d4` | UNKNOWN |
| 35 | 0x6706 / 0x10 | 1 / 0 | `0x088B21D0` | `0x088b22ac` | `0x100010768` | `0x100010a24` | UNKNOWN |
| 36 | 0x6707 / 0x10 | 1 / 2 | `0x088B25B4` | `0x088b269c` | `0x100010D14` | `0x100010d9c` | UNKNOWN |
| 37 | 0x6708 / 0x10 | 1 / 2 | `0x088B2704` | `0x088b27c8` | `0x100010E20` | `0x100010e8c` | HEADER_ONLY |

## Body grammars, lengths and remaining fields

Notation: `D=BE16(d)+d descriptor bytes`; `B=BE16(b)+b minidata bytes`; `X=BE16(x)+x caller bytes`; `I_P=BE16(8)+8-byte PSP identity container`, `I_N=BE16(16)+native peer[16]`. `len(I)` includes its length prefix (10/18). `∅` means no body. All explicit scalar and length-prefix fields here are BE16 or u8; no byte-order difference was found for those fields. No original message names or complete room/session identifier schema is assigned from a numeric key.

| Row | PSP/native bounded body grammar | Body length in bytes | Translation / uncertainty |
|---:|---|---|---|
| 0 | ∅ | 0 | Transport-sender identity is external; no appended fields. |
| 1 | ∅ | 0 | Transport-sender identity is external; no appended fields. |
| 2 | ∅ | 0 | Periodic poll path and peer response have no body. |
| 3 | ∅ | 0 | Broadcast and explicit-peer producers share empty grammar. |
| 4 | D + B | 4+d+b | Descriptor and minidata schemas/padding not matched. |
| 5 | D + B | 4+d+b | Descriptor and minidata schemas/padding not matched. |
| 6 | D + B | 4+d+b | Status is in header, not body; descriptor/minidata remain opaque. |
| 7 | ∅ | 0 | No appended fields. |
| 8 | B | 2+b | Minidata length source differs; do not call this empty. |
| 9 | Receiver: D + X | 4+d+x (receive grammar) | Receiver caps X copy at 0x42; ordinary producer not recovered. |
| 10 | D + X | 4+d+x | X count from caller+0x300, receive cap 0x300; schema equivalence unknown. |
| 11 | Receiver: D + X | 4+d+x (receive grammar) | Receiver caps X copy at 0x42; ordinary producer not recovered. |
| 12 | D + X | 4+d+x | Same bounded components as10 with explicit destination; opaque content unknown. |
| 13 | ∅ | 0 | No appended fields. |
| 14 | ∅ | 0 | Conditional0x8000 status only changes header. |
| 15 | BE16(v) + X + D + B | 8+x+d+b | Variable option bytes plus descriptor/minidata; semantic field roles unresolved. |
| 16 | ∅ | 0 | Status/result is in header; transaction copied for kind2. |
| 17 | BE16(v) | 2 | Same scalar encoding, but v meaning/index/session role not sufficiently proved. |
| 18 | ∅ | 0 | Status/result is in header; transaction copied for kind2. |
| 19 | ∅ | 0 | No appended fields. |
| 20 | On status0: u8 count + count×[I,D,B,u8 flag]; otherwise∅ | 1+Σ(len(I)+d+b+5), or0 | Roster enumeration and membership/flag state; known identity conversion plus unknown blobs. |
| 21 | ∅ | 0 | No appended fields. |
| 22 | I | PSP 10 / native 18 | Convert BE16(8)+PSP identity container to BE16(16)+native alias; reached identity decoders ignore PSP tail2. |
| 23 | I + D + B | len(I)+4+d+b | Participant update checks source/authority, then stores roster record; opaque schemas unresolved. |
| 24 | I + I | PSP 20 / native 36 | Convert both identities; receiver decodes two using shared identity decoder. |
| 25 | Receiver: BE16(v) | 2 required by inspected read; full producer unknown | Request handler reads scalar and replies with participant count; producer not recovered. |
| 26 | u8 count | 1 | Count getter/response path recovered; full state/ordering integration remains gated. |
| 27 | I + u8 count | PSP 11 / native 19 | Convert identity and retain count byte; count is not an identity width. |
| 28 | BE16(v) + u8 flag | 3 | Both widths match; flag stored in peer record, full role/context not settled. |
| 29 | ∅ | 0 | Status/result is in header; transaction copied for kind2. |
| 30 | BE16(v) | 2 | Receiver validates scalar against state through native 100015550 / corresponding PSP path; role incomplete. |
| 31 | ∅ | 0 | No appended fields. |
| 32 | u8 local + u8 count + count×[u8 index,I,D,B] | 2+Σ(len(I)+d+b+5) | Explicit participant index selects destination roster slot; requires index and roster authority policy. |
| 33 | Receiver does not read body | UNKNOWN | No ordinary producer recovered; absence of body reads does not prove empty producer. |
| 34 | On status0:u8 value; otherwise∅ | 1 or0 | Getter-based state value; semantic equivalence not sufficiently proved. |
| 35 | u8 value | 1 | Receiver stores shared state; not asserted to be a player index or unchanged-safe semantic. |
| 36 | BE16(v) | 2 | Receiver validates scalar against session/state helper; role incomplete. |
| 37 | ∅ | 0 | No appended fields. |

## New body evidence and exact limits

**CONFIRMED identity appender difference:** PSP **0x088B0240** calls BE16 writer **0x088B0010** with 8, then raw append **0x088B0084** with 8. Instructions **0x088B0258/0x088B025C** (`jal` / delay-slot `li a1,8`) and **0x088B0268/0x088B026C** (`jal` / delay-slot `li a2,8`) independently establish both the prefix and copied width. Native **0x10000E854** writes00 10 and copies16 bytes. Therefore converting a nested identity as00 06+MAC6 is incorrect even though the fixed PSP header uses MAC6.

PSP identity reader **0x088B0318** tail-jumps to generic bounded copy **0x088B040C** with maximum6 in its delay slot at **0x088B0320**; it advances by declared length+2. Native **0x10000E9A0** clamps copy to 16 and also advances by declared length+2. Row22 receiver PSP **0x088B4D78** clears an8-byte temporary, then calls this reader; rows 24/27 also use the same identity reader for the corresponding fields. Thus only six identity bytes affect those parsed PSP identities. The codec can PROPOSE canonical zero tail2 when synthesizing an8-byte PSP field; this is semantic conversion, not byte-exact roundtrip for an original nonzero tail. Malformed length validation must precede these permissive game readers.

**CONFIRMED opaque minidata difference:** PSP **0x088B02C8**, instruction **0x088B02DC `lhu s0,0xA0(a1)`**, obtains its byte count from object+0xA0. Native **0x10000E928** obtains it from object+0xBA. Both emit BE16 length and copy that many object bytes. Descriptor helpers **0x088B0284 / 0x10000E8AC** instead use object+0x12. The changed minidata size-field location and surrounding roster strides preclude an unsupported claim of identical object bytes. Full `D` and `B` field meanings, embedded identities, room/session fields, padding and conversion remain UNKNOWN. They must not be passed through just because outer prefixes match.

Rows 20/23/32 compose `I,D,B` participant records and thus require at least identity/length rewriting plus a validated roster/schema policy. Row32 receiver PSP **0x088B29A4** / native **0x100010FFC** reads an explicit u8 index before each record and indexes the roster with it (native stride 0xEC). The leading local/count bytes and those indices cannot be remapped independently of gameplay sender indices and reliable-port assignment. Row20 enumerates valid peer records and adds a trailing per-peer flag; row 23 validates sender/participant authority before applying an update. The [participant report](PARTICIPANT_ORDERING.md) separates known game assignment from transport roster order.

Rows 0/1/2/3/7/13/14/16/18/19/21/29/31/37 have CONFIRMED empty body production; the status-only setters modify header+8, not body. Scalar-bearing rows 17/26/28/30/34/35/36 have matched writer/read widths, but that alone does not establish portable semantic values or every state prerequisite. They remain UNKNOWN for the initial unchanged-body allowlist. Recovered original readers may copy a bounded prefix or ignore a body; neither behavior authorizes arbitrary padding/trailing data in the PROPOSED codec.

## Implementation gate and validation

PROPOSED initial deterministic codec support: the 14 empty-body rows and exact bounded identity grammars22/24/27, using a prevalidated registry and explicit canonical PSP identity tail. Reject other rows with a structured unsupported-schema result; do not send an untranslated application record or synthesize a game success reply. Unknown rows can be preserved in diagnostics for a later schema fixture, not silently delivered. This supports standalone tests, not a claim of complete room entry/discovery/participant synchronization/departure.

Every enabled row needs exact body-length checks and complete-record boundaries before game dispatch. Counted records additionally need count/index bounds, unique identities/indices, aggregate-length overflow checks and participant authority policy. Status-dependent bodies require an explicit branch schema rather than a minimum-length-only check. [Stage 4A test specification](../../docs/TEST_SPECIFICATION.md) defines deterministic versus later live gates.

Analysis used existing projects in read-only processing and targeted exports of the 34 constructors, shared lookup/helpers and38 receivers on each architecture. Shared epilogues/tail calls can make decompiler bodies span callback code; only connected constructor/reader operations are used above. Generic MIPS/EABI, missing PSP overlays and absent runtime captures remain limitations. Raw listings and scripts are ignored locally; no implementation or binary change was made.

Independent raw-byte checks passed for all 38 receiver keys/kinds/pointers, all 34 PSP and34 native ordinary-constructor call/index sets, the four unrecovered producer rows, PSP 8/native 16 identity appender instructions, PSP 6/native 16 decoder caps, minidata A0/BA size-field offsets, the 14/3/3/18 classification totals and Markdown address-table column structure. These checks inspect original bytes; they are not a codec implementation or runtime result.

## Stage 4B.4.3 runtime addendum

Actual PPSSPP traffic confirmed rows **2 (0x6003)**, **8 (0x6101)** and **10 (0x6402)** at runtime. Their family, kind, repeat byte, broadcast destination and body grammar (∅, B, D+X) match the tables above. Row classifications are unchanged: row 2 stays HEADER_ONLY and supported; rows 8 and 10 stay UNKNOWN and unsupported. The evidence-backed field correspondence and blockers are in [STAGE4B_LOBBY_SCHEMAS.md](../../docs/STAGE4B_LOBBY_SCHEMAS.md).

## Stage 4B.4.7–4B.4.8 runtime addendum

The two-player PPSSPP capture observed rows **2, 5 (0x6201), 6 (0x6202), 7 (0x6205), 8, 10 and 12 (0x6404)**, each with one record per datagram. Rows 4/5/6 share the D+B record. Row 12 is the unicast form of row 10, and its receiver forwards to the same event-9 handler.

The native constructor/receiver columns for rows 5/6 were mis-assigned above: `0x10000DCEC` is the row-5 *receiver*, which emits row 6. Classifications above are unchanged; translation status is tracked in [STAGE4B_LOBBY_SCHEMAS.md](../../docs/STAGE4B_LOBBY_SCHEMAS.md#stage-4b48-two-player-reference-capture).

## Stage 4B.5 implementation status

Rows **4, 5, 6, 8**, row **10** (nested types 10/14 only) and row **12** (nested type 15 only) are implemented as experimental, disabled-by-default codec schemas. Their classifications above are unchanged, and none is runtime-verified against a game.
