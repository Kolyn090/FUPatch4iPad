# Stage 3D bidirectional lobby codec contract

CONFIRMED layouts come from [PSP/native serialization](../psp/SERIALIZATION.md), with new row evidence in [LOBBY_MESSAGE_MATRIX.md](LOBBY_MESSAGE_MATRIX.md). Everything describing MHNet behavior below is **PROPOSED**, not implemented or runtime VERIFIED. Generic MIPS/EABI, missing overlays and bounded native caller coverage still apply.

## Layers and field conversion

On logical PDP port 10000 the payload is **BE32 sequence prefix + one or more complete lobby records**. Production constructors enqueue one record per datagram; the codec can transactionally parse combined records for testing/robustness. Four local builder-counter bytes, 32 local queue-metadata bytes, PRO control records, and native's four-byte GameKit envelope are separate layers. They must never be mistaken for lobby fields.

### Fixed header

| Field | PSP offset/width | Native offset/width | Bidirectional rule |
|---|---|---|---|
| Family / kind | 0/u8, 1/u8 | Same | Copy; identify schema by family,kind,BE16 key, not constructor index alone |
| Message key | 2/BE16 | Same | Copy; kind1/kind2 can share a key |
| Body length | 4/BE16 | Same | Validate source length, write converted body byte count, excluding fixed header and sequence |
| Transaction-like field | 6/BE16 | Same | Copy exactly; never replace with transport sequence or a local request ID |
| Status/result | 8/BE16 | Same | Copy including high bit; local codec errors are not invented game status records |
| Destination | 10/MAC[6] | 10/peer[16] | Registry/alias conversion; special broadcast mapping |
| Repeat byte | 16/u8 | 26/u8 | Relocate unchanged; it is also used by source enqueue repeat policy |
| Unassigned byte | 17/u8 | 27/u8 | Preserve unchanged as opaque; no claim it is zero initialized |
| Sentinel | 18/two bytes | 28/two bytes | Copy FF FF; initial strict profile rejects other sentinel bytes (a proposed restriction, not a recovered receiver check) |
| Body | 20/variable | 30/variable | Invoke the row's approved schema; never unconditional opaque passthrough |

Destination conversion uses [IDENTITY_MAPPING.md](IDENTITY_MAPPING.md). Outer UDP unicast/broadcast and inner lobby destination are independent: a broadcast transport datagram can contain an explicitly targeted inner record. Received source identity comes from resolved current-member transport metadata, not a nonexistent source field in this header. PRO membership is not cryptographic authentication.

## Row policy and embedded data

The [38-row matrix](LOBBY_MESSAGE_MATRIX.md) is the authoritative allowlist/evidence catalog. HEADER_ONLY means the **entire body** is proved unchanged; empty bodies qualify trivially. HEADER_AND_BODY requires an exact bounded schema. SPECIAL_HANDLING requires its named session/semantic precondition. UNKNOWN is rejected by the initial codec, including valid keys with unsupported family/kind combinations. Unknown data is retained only in local diagnostics with bounded sizes; it is not sent experimentally to a game.

Known identity appenders are PSP **0x088B0240** and native **0x10000E854**: the schema is **`BE16(8)+eight-byte PSP identity container`** versus **`BE16(16)+peer[16]`**. The fixed PSP lobby destination is still six bytes; do not reuse that width for this body helper. PSP decoder **0x088B0318→0x088B040C** copies at most6 bytes, advancing by declared length+2; native **0x10000E9A0** copies at most16. Corresponding identity-only receivers establish that PSP tail2 is ignored in these bounded fields. **PROPOSED canonicalization:** require declared width8/16, map MAC/alias, discard PSP source tail2, synthesize two zero bytes on native→PSP, and recalculate containing lengths. This preserves decoded identity semantics, not original nonzero padding bytes. Nested descriptor/minidata and repeated participant structures require their own matrix schemas; changing just the outer identity field cannot repair them. Known removed-peer references may use current-generation retiring entries; arbitrary newly advertised identities do not create registry membership.

| Enabled bounded body | PSP exact bytes | Native exact bytes | Rule |
|---|---:|---:|---|
| Rows 0/1/2/3/7/13/14/16/18/19/21/29/31/37 | 0 | 0 | Reject any appended byte; status/transaction stay in header |
| Row22,0x6507/kind0x10 | 10 | 18 | Exactly one length-prefixed identity |
| Row24,0x6609/kind0x10 | 20 | 36 | Exactly two length-prefixed identities, preserving order |
| Row27,0x660B/kind0x10 | 11 | 19 | One identity plus u8 participant count; preserve count within title bound0..4 |

These17 schemas support deterministic codec tests, not a sufficient complete hall exchange. Roster rows 20/23/32 require stateful handling plus unresolved descriptor/minidata conversion; the other18 rows remain unsupported. In particular PSP minidata's size at object+0xA0 versus native+0xBA is not solved by the identity width change.

Scalar bodies with matching stores are not automatically safe: a u8/BE16 may represent a participant/session index. Preserve only under the row's established invariant or an explicit synthetic fixture mode. No game participant permutation or byte-order conversion beyond documented fields is guessed.

## Sequence semantics: preserve, do not renumber

New static check: PSP **0x088AD994..0x088AD99C** loads the prior value and uses `sltu` to accept only a strictly larger nonzero sequence; native **0x100218660..0x100218668** loads the prior value, compares unsigned, and `b.ls` rejects old/equal values. Both allow zero without advancing stored progression. Sender helpers **0x088ADA44 / 0x1002186F8** advance their counters by source record length+4, but receivers do **not** require that exact stride.

Therefore the proposed datagram codec **copies the four prefix bytes unchanged in both directions even when a body/header changes size**. Gaps remain legal. Retransmissions keep the same prefix and converted bytes. Zero remains zero; do not deduplicate all zero-prefix records. This refines Stage 3C's open sequence-accounting question: size-driven renumbering is unnecessary for these recovered receivers. The codec does not regenerate retries or change transaction values. Wraparound and sequence reset across reconnect are not solved by unsigned comparison; session generations must reset receive state through the lifecycle bridge, with runtime verification.

## Bounds, buffering and failure behavior

The body field permits a formal uint16 count, but this is not a safe supported maximum. Native constructor0x10000E5CC clears0x3C0 bytes from builder+34; PSP 0x088AFE90 clears0x300 from builder+24. The append helpers inspected do not establish universal bounds enforcement. The receive validator's nominal0x7F00 staging area and native 0x1400 total send-queue cap are different limits, not body-size guarantees.

**PROPOSED initial profile:** source and target body each at most **768 /0x300 bytes**, complete UDP payload at most **8192 /0x2000 bytes**, aggregate parsing with checked arithmetic; exact per-row size limits override downward. A single maximum-sized record is PSP 788/native 798 bytes, or792/802 including the prefix. This is a conservative adapter policy within the observed clear regions, not a recovered original hard capacity or proof that every variable body fits. Unsupported large rows return TOO_LARGE and block that operation; they are never truncated. Output queue admission must reserve the complete converted size before accepting a native send.

For UDP, require prefix>=4 and at least one full header. Detect each record as fixed_header+BE16(bodyLength); ensure the entire record exists before reading fields, allocate/copy only after all validation, and require the datagram to end on a record boundary. Reject the whole datagram on a malformed/unsupported member. Do not carry truncated UDP bytes into another datagram or combine senders; original validated constructors already send complete records. The existing game parser's incomplete-record failure is not a reliable UDP fragmentation protocol.

For a **synthetic stream harness** or future explicitly framed record input, retain an incomplete suffix per `(generation,source,direction)` and parse complete records repeatedly. No timeout/resource limit may permit an unbounded length claim. This harness does not invent an on-wire TCP lobby protocol. Actual PTP carries gameplay framing, whose incomplete/split/coalesced handling is [specified separately](../../docs/TRANSPORT_ADAPTATION.md).

### Pseudocode (specification only)

```text
TRANSLATE_DATAGRAM(direction, generation, source_peer, bytes):
    require current membership, source size in [4 + source_header, 8192]
    save sequence_bytes = first four bytes; cursor = 4; staged = empty
    while cursor < input size:
        require full source header before reading body length
        n = checked source_header + read_BE16(header + 4)
        require n fits remaining input and configured source body limit
        schema = approved lookup(family, kind, key, current session prerequisites)
        require supported schema, sentinel and row-specific field/size checks
        body = schema.convert_exact_body(input body, identity registry, session view)
        require complete body consumed and target body/output limits satisfied
        target header = copy bytes 0..9; map destination; relocate bytes 16..19 or26..29
        write_BE16(target header + 4, converted body size)
        append complete target header and converted body to staged output
        advance cursor by n
    require cursor == input size and output fits atomic queue reservation
    return sequence_bytes followed by staged records; no partial publish

TRANSLATE_RECORD_STREAM(direction, source, fragment):
    append within bounded per-source accumulator
    while a complete source header and its complete body are available:
        translate one complete record under the same schema and registry rules
        remove only those source bytes; publish complete converted record
    retain bounded incomplete suffix; EOF with suffix is TRUNCATED
```

Header transformation is pure given a resolved identity mapping and approved body schema. The complete path is **session-aware** because identity membership, participant semantics, request/response handling and stale generations are not properties of isolated byte strings.

## Synthetic hexadecimal fixtures

These bytes are **PROPOSED fixtures**, not packet captures or successful game exchanges. Spaces/newlines are presentation only. Prefixes are shown separately and remain unchanged. `aa` deliberately tests opaque-byte preservation.

Structural row 28 / key 0x6701 fixture: three bytes `00 02 03` represent the observed BE16+u8 shape, without assigning their game meaning. This fixture tests header conversion in a synthetic schema mode only; row 28 remains UNKNOWN and is rejected by the initial supported-message codec.

```text
prefix: 00 00 01 00
PSP record (23 bytes):
01 01 67 01 00 03 12 34 00 00
02 4d 48 00 00 01 05 aa ff ff 00 02 03
native record (33 bytes):
01 01 67 01 00 03 12 34 00 00
30 32 34 64 34 38 30 30 30 30 30 31 00 00 00 00
05 aa ff ff 00 02 03
```

Identity-body row 22 / key 0x6507 **structural** fixture, with broadcast transport/inner destination, transaction1 and sequence zero. Its identity refers to an already known peer. The two PSP container bytes are explicitly zero in this synthetic fixture; using that default for real traffic is conditional on the body-container policy in the matrix. This vector alone does not authorize the row for live forwarding.

```text
prefix: 00 00 00 00
PSP record (30 bytes):
01 10 65 07 00 0a 00 01 00 00
ff ff ff ff ff ff 00 00 ff ff
00 08 02 4d 48 00 00 01 00 00
native record (48 bytes):
01 10 65 07 00 12 00 01 00 00
58 58 58 58 58 58 58 58 58 58 58 58 00 00 00 00
00 00 ff ff
00 10 30 32 34 64 34 38 30 30 30 30 30 31 00 00 00 00
```

Required negative variants: claim body 4 but provide3; identity-container length 6/7/9 on PSP or15/17 on native; mixed-case/nonzero-padded aliases; missing peer; forbidden sentinel; unsupported key; valid record plus truncated second record; size/overflow boundary; EOF with partial header/body. Required invariants: round trip exact for canonical approved fixtures, semantic MAC round trip with canonicalized PSP tail2, byte 4..5 reflect converted body count, opaque byte and transaction/status unchanged, broadcast mapping exact, prefix unaffected by the 10-byte header difference or eight-byte identity-body difference. [Test specification](../../docs/TEST_SPECIFICATION.md) separates document-vector validation from future executable codec tests.

## Stage 4B.5 experimental extension

Beyond the 17-row profile above, the standalone codec implements the minimum Gathering Hall set behind the disabled-by-default `experimental_hall` context flag: rows 4/5/6/8, row 10 types 10/14 and row 12 type 15. The field rules are in [STAGE4B_LOBBY_SCHEMAS.md](../../docs/STAGE4B_LOBBY_SCHEMAS.md#stage-4b5-experimental-implementation). The default profile described here is unchanged.

## Stage 4B.6 routing inspection

`inspect_lobby_route(context, input, route)` reports per-datagram record counts plus broadcast/unicast destinations, from the same validated header and boundary parser as translation (same allowlist and `experimental_hall` gate; no registry checks). The PDP bridge and `Session::receive_lobby` use it for routing and local-recipient checks, so routing cannot disagree with translation. Translation output is unchanged.
