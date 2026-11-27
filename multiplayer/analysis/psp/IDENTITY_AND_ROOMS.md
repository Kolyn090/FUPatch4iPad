# Stage 3C PSP identity and rooms

CONFIRMED resident binary behavior is distinguished from INFERRED cross-platform policy. No real device MAC, group creation or multiplayer roster was observed. [Input identity](BINARY_IDENTITY.md), [native comparison](../ios/IDENTITY_AND_ROOMS.md).

## Identity and broadcast

The game calls `sceNetGetLocalEtherAddr` and `sceWlanGetEtherAddr` through the stubs/callers cataloged in [IMPORTS.md](IMPORTS.md). Adhoc peer comparisons and copies use **six bytes**; the separate infrastructure branch uses four-byte addresses. Generic game address/config records can occupy **16 bytes**, which does not make all sixteen bytes a PSP wire identity.

PSP lobby broadcast literals at **0x089B2B44**, **0x089B2B4C**, **0x089B2B54** are exactly **FF FF FF FF FF FF**, followed by alignment zeros. `0x088B012C` copies six bytes into its broadcast send destination; `0x088B01BC` selects those six bytes or an explicit peer for the inner lobby destination field. `0x088AFC34` compares six-byte destination/broadcast values independently from the transport sender. Native uses twelve ASCII X bytes plus four zeros and a 16-byte inner field. Both outer fan-out and inner destination filtering must be translated.

The local native GameKit roster places self at entry 0; PSP participant identity comes from local MAC plus peer-list/game-object state. PSP game object +0x22 is participant count, +0x23 is local index, and entries at +0x24 have a 16-byte generic address stride; Adhoc equality compares six bytes. Do not assume the PSP local index is zero or that its ordering equals GameKit callback arrival order.

`0x088B0604` performs size/query/fetch of the SDK ctl peer linked list, caps temporary storage at 0xAB0, counts entries with **0x088B059C** and copies MACs using **0x088B05B8 / 0x088B0534** at eight-byte output stride. A later task at **0x088AE2C0** rejects more than three remote peers with game error 0x8052. This is distinct from the low-level sequence registry's 15-remote-entry capacity. Complete sorting/leader and authoritative host assignment were not recovered; the native minimum-name leader rule cannot be declared equal to PSP behavior.

## Eight-byte group discovery and membership

**0x088B0724** constructs **24 candidate group descriptors**. Each group name consists of **six bytes copied from runtime prefix 0x09A28668** followed by decimal candidate index **00..23**. The format literal at **0x089B2B5C** is `%d`; single-digit results are explicitly prefixed with ASCII `0`. Descriptors have 16-byte stride. The function calls GetScanInfo, follows its linked list and compares **eight bytes** of each returned group name, setting the corresponding descriptor's availability byte.

The prefix initializer is connected: **0x08899874** copies `ULUS10391` into caller-object+5 and, according to its second argument, **`MHP2Q0`** (argument zero, literal **0x089B17EC**) or **`MHP2A0`** (nonzero, literal **0x089B17F4**) into object+0x11. The NUL-terminated copy helper **0x0880ED70** was inspected. It then passes object+5 to **0x088B0A58**, which copies 24 bytes to **0x09A2865C**; prefix bytes at source+12 therefore land at **0x09A28668**. Thus the candidate names in this path are **MHP2Q000..MHP2Q023** or **MHP2A000..MHP2A023**. Their Q/A mode semantics and complete higher-level selection are not assigned from the letters alone. Product **ULUS10391** is independently copied into the ctl initialization structure as established in [BINARY_IDENTITY.md](BINARY_IDENTITY.md).

Game request wrapper **0x088B089C** queues task 2 and copies a 12-byte descriptor into **0x09A28A84**. Task **0x088AE1D4** copies its first **eight bytes** to group buffer **0x09A1DC40** via the same operation as **0x088ACCE8**. The platform networking utility setup at **0x088AC308** passes that group-buffer address in its configuration structure. Direct ctl Create/Connect/Join imports are absent; the recovered lifecycle delegates this portion through utility calls, whose exact NID names remain unresolved. This is not absence of group membership behavior.

The ctl callback **0x088AC0E8** records event 1/2 as flag bits 2/4 and forwards event 0/3 through its callback registry. Disconnect, scan completion, task errors and peer refresh have separate paths. See [SESSION.md](SESSION.md).

```mermaid
flowchart LR
    P["Initializer selects MHP2Q0 or MHP2A0"] --> G["Prefix plus ASCII 00 to 23"]
    G --> S["Eight-byte GetScanInfo comparison"]
    S --> D["Selected descriptor / queued membership task"]
    D --> U["Group buffer and utility configuration"]
    U --> R["Ctl events and six-byte MAC peer registry"]
    N["Native numeric group including bit 30"] -.-> M["Mapping unresolved"]
    M -.-> G
```

Dashed edges are hypothetical mappings. Native hall entry passes a full numeric group to GameKit but masks bit 30 for local descriptor indexing. No equivalent bit-30 operation was established in the recovered PSP eight-byte name path. Mapping arbitrary native numeric groups to these two sets of 24 names is **not yet deterministic from the available evidence**; the native-room relationship, Q/A selector meaning and complete higher-level selection/namespace policy remain unresolved, including potential overlay code. A native modulo operation alone does not prove a compatible group policy.

## Where identity is embedded

PSP MAC is used by socket addressing, roster comparisons, sequence peer resolution and **lobby header bytes 10..15**. Native uses peer strings and header bytes 10..25. Descriptor/minidata bodies are copied by serializer helpers and may contain further identity/index data; their full schemas are unresolved. The complete gameplay framing carries a participant index rather than a MAC, making consistent participant ordering another adaptation requirement.

A backend-owned bijection between known PSP virtual MACs and native aliases appears feasible for a bounded roster, but is INFERRED. Alias sort order, local/remote indexing, duplicate/truncated GameKit IDs, reconnect lifetime and host authority must be specified and validated. No final MAC/string encoding, numeric-room conversion or cross-platform leader policy is selected here.
