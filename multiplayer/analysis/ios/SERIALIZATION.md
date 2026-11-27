# Stage 3B payload construction and dispatch

This is a **bounded static recovery**, not a complete MHFU wire specification. Addresses refer to the [unchanged native image](BINARY_IDENTITY.md). CONFIRMED facts below come from actual buffer writes/reads and connected call chains; semantic names not present in metadata/assertions are descriptive or INFERRED. No PSP payload comparison or runtime capture occurred.

## Layer separation

The previously recovered **four-byte GameKit envelope** remains outside all structures below. Its type/port is native transport metadata. Two additional application families reach the game-facing facades:

```mermaid
flowchart LR
    A["Gameplay record queues"] --> B["0x100008270: six-byte record framing"]
    B --> D["PDP broadcast port 20001 or per-peer reliable send"]
    L["Lobby constructors and 30-byte record header"] --> Q["0x1002186F8: BE32 sequence prefix and local send queue"]
    Q --> P["0x100218814: PDP send, logical port 10000"]
    D --> F["Native C facades"]
    P --> F
    F --> G["Separate four-byte GameKit envelope"]
```

A replacement below these constructors must preserve their payload bytes unless later PSP evidence establishes a translation. Removing the GameKit envelope does not remove these application-level headers.

## Gameplay framing: small fixed header and variable records

Send routine **`0x100008270`** builds a packet at `0x100734B20`. It copies variable records from outgoing queues until the one-byte total fits (remaining budgets 0xF9 after a six-byte header or 0xF5 after an extra four bytes). Each source record's **first byte is its copy length**, and the producer advances by that length. Some paths prepend a four-byte peer-state vector and set flag bit 0x10. The main controller at `0x100008EB8` invokes this routine; the meanings of every outgoing queue's command records were not expanded.

| Payload offset | Width | Observed producer / consumer behavior |
|---|---|---|
| +0 | uint8 | Total record byte length, including six-byte header; <=255 by construction |
| +1 | uint8 | Low-nibble category from sender argument; an inspected datagram path writes **3**; bit **0x10** marks an additional peer-state vector in another path |
| +2 | uint8 | Sender/player index from game state |
| +3 | uint8 | Per-sender counter/epoch-like value, incremented in send paths; receiver compares with stored byte. Exact lifecycle meaning INFERRED |
| +4..+5 | uint16 **big-endian** | Per-sender sequence-like value; explicit byte-swap helpers `0x10021835C` / `0x100218368`; receiver checks/updates per-peer counters |
| +6 onward | variable | Length-prefixed outgoing records, or four-byte peer-state vector followed by records according to flags |

At `0x1000083D4`, a call to `0x100217C4C` uses sentinel peer and logical port **`0x4E21 = 20001`**. Reliable sends call `0x100217A44` at `0x100008588` with per-peer handles. Both use this application framing; the four-byte GameKit type is not its message identifier.

Receive routine **`0x100008634`** polls `0x100217BC4` for datagrams and `0x1002179A4` for reliable data. It rejects/ignores datagrams on other logical ports, resolves sender against the game peer table, checks sequence/index fields and appends accepted bytes into bounded queues. Reliable reads accumulate in per-peer buffers; **`0x100009B9C`** identifies complete records and the caller retains an incomplete suffix with memmove. Thus the game parser supports split/coalesced reliable input above a backend that currently delivers GameKit records.

`0x100009B9C` requires six available bytes before reading the header, reads total from byte0, then compares remaining availability against total-6. An incomplete record returns 0. Total==6 returns **-6** (the caller treats a negative parse result as bytes to skip); total<6 resets receive queues and records an internal framing error. Positive return is the complete record length and optionally copies exactly six header bytes. It is not a gameplay-command dispatcher by itself.

**UNKNOWN:** concrete quest/movement command IDs inside the variable records, their full bodies and connection to game simulation. No quest authority, RNG or compression format is claimed from the framing alone.

## Lobby/control datagrams: sequence prefix

The lobby path is independent of the six-byte gameplay framing. **`0x1002186F8`** queues a datagram as:

| Wire payload offset, before GameKit | Width | Meaning established by code |
|---|---|---|
| +0..+3 | uint32 **big-endian** | Zero for the single-send mode; otherwise a global counter converted by byte swaps, then advanced by record length+4 |
| +4 onward | variable | Unmodified lobby/control record supplied by caller |

Its local queue entry has **32 bytes of metadata**: timestamp at +0, peer[16] at +8, ushort port +24, ushort datagram length +26, repeat count +28, followed at +32 by the wire sequence and record. Those 32 metadata bytes are **not sent**. Queue growth is checked against configured capacity and **0x1400 bytes**; failure returns -12.

**`0x100218814`** sends queued records via `0x100217C4C`; a static 250000-microsecond threshold and repeat counter decide resubmission/removal. **`0x100218584`** polls the receive wrapper, requires port **10000**, resolves sender in three remote entries, accepts sequence zero, otherwise tracks progression by peer/state, strips four bytes and copies the remaining record. A too-small caller buffer returns -12 rather than preserving that datagram. The prefix is application-level sequencing, not PRO control traffic or the GameKit envelope.

## Lobby record header and endian helpers

Constructor **`0x10000E5CC`** initializes a local record builder. The first **four bytes of its in-memory builder are host-endian length counters and are not transmitted**. `0x10000E7E4` queues `builder+4`, length `builder.total+30`, port 10000, through the sequencing layer. The serialized header is therefore **30 bytes**, followed by appended data:

| Lobby record offset | Width | Confirmed field evidence |
|---|---|---|
| +0 | uint8 | Table-initialized family byte, 1 or 2 in inspected rows |
| +1 | uint8 | Table-initialized message-kind byte, including 1, 2 and 0x10; `0x10000D450` branches on these values |
| +2..+3 | uint16 BE | Two table bytes identifying category/subtype; receiver forms the same BE16 key |
| +4..+5 | uint16 BE | Appended data length, written by `0x10000E6C0` from builder's second host counter; `0x10000E3AC` requires this length+30 |
| +6..+7 | uint16 BE | Incremented transaction-like value or copied received value for selected constructor indices; precise transaction semantics INFERRED |
| +8..+9 | uint16 BE | Status/result field written by `0x10000E6B0`; receiver also tests its high bit |
| +10..+25 | peer[16] | Destination/filter value copied from globals selected by `0x10000E82C`; may be the twelve-X sentinel |
| +26 | uint8 | Table value also passed as the local repeat-count argument when enqueuing |
| +27 | uint8 | No explicit initialization identified in this constructor; reserved meaning UNKNOWN |
| +28..+29 | two bytes | Constructor writes **FF FF**; meaning UNKNOWN |
| +30 onward | variable | Appended typed fields and/or length-prefixed opaque data |

Independent helpers append u8 (`0x10000E6D4`), **BE16** (`0x10000E6FC`), **BE32** (`0x10000E72C`) and **BE16 length followed by bytes** (`0x10000E76C`). `0x10000E8AC` appends a BE16 size from descriptor+0x12 followed by that many descriptor bytes. These explicit stores establish big-endian fields even though ARM64 and the outer GameKit port are little-endian.

Short evidence for the BE16 writer:

```asm
0x10000E8CC  lsr w11, w8, #8
0x10000E8D0  strb w11, [x9]
0x10000E8D4  strb w8, [x9, #1]
```

## Three bounded constructor examples

These IDs are obtained from the actual five constructor tables at `0x1004BE366`, `0x1004BE38C`, `0x1004BE3B2`, `0x1004BE3D8`, `0x1004BE3FE` and the immediate constructor index at each call. Labels are structural; no unsupported original message name is assigned.

| Constructor VA / index | Serialized header identifiers | Appended body / length |
|---|---|---|
| `0x10000D1A8` / **10** | family 1, kind 0x10, category/subtype **0x6402**, repeat 0 | BE16 descriptor size + descriptor bytes, then BE16 size from caller block+0x300 + that block's bytes. Sentinel destination. Variable body |
| `0x10000D328` / **12** | family 1, kind 0x10, category/subtype **0x6404**, repeat 0 | Same two length-prefixed components, with explicit peer destination selected before construction; returns a copied 30-byte header to caller after enqueue success |
| `0x100010410` / **28** | family 1, kind 1, category/subtype **0x6701**, repeat 5 | One BE16 argument then one u8 argument: **3-byte body**, 33-byte lobby record; with sequencing prefix, 37 bytes before GameKit envelope |

`0x10000D450` is the bounded lobby dispatcher. It receives through `0x10000E3AC`, extracts header fields and routes kind 1 and 0x10 through **`0x10000DC78`** using the category/subtype key; kind 2 first consults **`0x1000146F0`**, then may use the same dispatch path. Another branch constructs a result record with status `0x8006`. The complete handler-key table and the game semantics of these three sample messages remain UNKNOWN; the connection to lobby/control polling is established, but names such as “quest start” would be premature.

The hall-entry routine carries the assertion label `requestEnterHall`; it passes a selected local descriptor into `0x10000EDAC`. This is distinct from both GameKit matching and the above wire identifiers. Numeric room/group behavior is in [IDENTITY_AND_ROOMS.md](IDENTITY_AND_ROOMS.md).

## Limits for interoperability

CONFIRMED: two logical ports, both framing families, concrete builders/parsers, widths/endian stores, bounded sample IDs, variable-length components and receive accumulation. INFERRED: counter/session roles and descriptive protocol names. UNKNOWN: a global session identifier, exhaustive lobby/quest command schema, PSP/native payload equivalence and required simulation state.

PSP MHFU analysis or separately approved runtime traces must establish the actual PDP/PTP ports, same message IDs/fields, framing and peer/session rules before choosing passthrough versus translation. Generic PPSSPP source exposes opaque transport payloads and cannot supply those title-specific answers. The native four-byte type/port envelope and type-2 virtual handshake must remain separate from the recovered application records.
