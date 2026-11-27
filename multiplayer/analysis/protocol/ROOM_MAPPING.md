# Stage 3D room and session mapping

CONFIRMED below means bounded static binary evidence in the [native common baseline](../ios/BINARY_IDENTITY.md) and [PSP ELF](../psp/BINARY_IDENTITY.md). INFERRED labels interpretation; PROPOSED labels new MHNet policy. No room was created and no mapping is runtime VERIFIED. Generic MIPS/EABI, missing PSP overlays, indirect caller coverage and decompiler limitations remain as documented in Stage 3C. This report supersedes the room-mapping unknowns only where new evidence is identified.

## Separate matchmaking namespace from retained game descriptors

The user's research context identifies native HR-based matching and room-code entry versus 24 predefined PSP Gathering Hall rooms. Static inspection now connects the native selection helper, numeric keys and retained eight-byte descriptors. These are distinct representations; no one-to-one native-option/PSP-room mapping is required for a proposed replacement selector.

| Representation | CONFIRMED construction / consumers | Meaning and limit |
|---|---|---|
| Native predefined selection | `0x1003DF5F0` returns **1,000,000,000..1,000,000,003** for four selectable controls | Four matchmaking bucket keys, not PSP room numbers. HR interpretation follows the supplied interface context and progress-based gating; exact localized labels/ranges are not recovered from resource assets |
| Native entered room code | Decimal digits, at most nine stored characters, accepted numeric value **1..999,999,999** | Value is retained, not converted to a 00..23 room number |
| Native standard hall path | `0x10023281C`/`0x100231E10` store selection in GameSys+0x68614, pass it to `0x10022A35C`; also copy it to Cockpit+0x55C | Numeric value affects matchmaking, local descriptor selection and UI state |
| Native alternate hall path | `0x100429C9C` stores selection in GameSys+0x68618 and ORs **0x40000000** before the same request | Applies to both bucket selections and entered codes; bit30 cannot mean code-versus-HR |
| Native GameKit group | `0x10022A398` forwards original uint32 to `0x100456C88`; `0x100452D1C`/`0x1004532C4` copy it into GKMatchRequest | Full value, including bit30, distinguishes GameKit matches |
| Native retained descriptor | `0x10022A3E4..0x10022A410` masks bit30 and chooses descriptor `(group & 0xBFFFFFFF) % count` at LobbyNet+0x100, stride 16 | Count is set to 24 by successful read-hall callback; modulo is a local descriptor alias, not the GameKit namespace |
| PSP actual group name | Prefix **MHP2Q0** or **MHP2A0**, then decimal **00..23** | Eight-byte ctl group name selected through scan/descriptor/task/utility paths; product is ULUS10391 |

## HR and code input evidence

**CONFIRMED:** the chooser at **0x1003DF5F0** calls progress getter **0x1001FB84C** at **0x1003DF644**. Let `r=(getter+1)&0xFF`. The getter returns0..8 by testing game progression bits (0x450, 0x4B1, 0x4C2, 0x848, 0x899, 0xBC1, 0xC1F, 0xC9C) through `0x1001FB91C`. Its role as an HR-derived eligibility value is INFERRED from the supplied UI context; original function names and the exact labels are not recovered.

| Selected control / key | Instruction evidence | Eligibility established statically |
|---|---|---|
| 0x2D2 / 1,000,000,000 (`0x3B9ACA00`) | `mov`/`movk` at 0x1003DF7D8/7DC, hit-test call0x1003DF7E8 | Available in the inspected chooser path |
| 0x2D3 / 1,000,000,001 | Hit-test0x1003DF814, `add w21,w21,#1` at 0x1003DF81C | Available in the inspected chooser path |
| 0x2D4 / 1,000,000,002 | `add`/`and`/`cmp #4` at 0x1003DF824..830; result increment at 0x1003DF860 | Requires r>=4 |
| 0x2D5 / 1,000,000,003 | `cmp w20,#7` at 0x1003DF868; result increment at 0x1003DF89C | Requires r>=7 |

**0x1003DFA1C** supplies keyboard/controller cycling across the same values, applying the same r>=4/r>=7 availability gates. Do not infer that the first bucket means every rank or that GameKit enforces a particular HR interval merely from these keys. The inspected code proves bucket separation and local eligibility, not server-side rank policy.

Code input is requested with limit 9 in the task paths. **0x1003DFCB8**, especially0x1003DFCE4..CFC, rejects nondigits by subtracting ASCII0 and requiring the result<10. A nonempty input is converted with `atoi`; task branches accept unsigned `(value-1)<999999999`. The standard copy helper **0x1003DFBF0** rejects length>9, copies to object+0xAC and appends NUL at 0x1003DFC3C. Thus leading zeros are accepted by the digit/parser path but collapse to the same numeric group. Empty/cancel/input-selection sentinel values -1/-2/-3 are task control results, not valid room groups.

## Prefix families, descriptors and bit30

Stage 3C recovered PSP **0x08899874→0x088B0A58**: second argument zero selects literal MHP2Q0, nonzero selects MHP2A0; the 24-byte initialization record copies the six-byte prefix to 0x09A28668. PSP **0x088B0724** constructs 24 names and compares them to GetScanInfo results. Selected descriptor bytes pass through **0x088B089C→0x088AE1D4→0x088ACCE8** into the utility group buffer. [PSP field evidence](../psp/IDENTITY_AND_ROOMS.md#eight-byte-group-discovery-and-membership).

**New CONFIRMED native evidence:** **0x10022A1D0** contains the descriptive assertion string `requestReadHall`. At0x10022A210 it tests w1 bit0;0x10022A218/224 choose little-endian `A0`/`Q0`, and0x10022A22C..234 store `MHP2` immediately before them. It supplies ULUS10391 and the six-byte prefix to **0x10000F4AC**, which copies the 24-byte initializer into retained lobby storage. The read-hall callback **0x10022A2BC** branches to **0x10000ECB0** on success, passing count pointer LobbyNet+0x1474 and descriptors LobbyNet+0x100. **0x10000ECE0/CE4** set count 24. **0x10000ED10..D68** copy prefix6, format decimal index, explicitly add leading0 for single digits, and advance16 bytes, stopping at 24. Native therefore retains the same two name families even though GameKit does not discover peers by those names.

| Caller context | Read-hall prefix argument | Numeric-group treatment | Bounded conclusion |
|---|---:|---|---|
| Standard tasks0x10023281C / 0x100231E10 | 0 | Pass chosen bucket/code unchanged | Q family and bit30-clear group in the inspected paths |
| Alternate task0x100429C9C | 1 | OR bit30 before every recovered successful hall-entry request | A family and bit30-set group in these paths |

For the alternate path, the decisive ORs are **0x10042A43C**, **0x10042A72C**, **0x10042A778**, **0x10042A81C**, with calls at+4 to `requestEnterHall`. The first accepts the four predefined bucket keys; the others include code/selected-value branches. Prefix choice happens earlier and independently. Therefore bit30 correlates with this Q/A caller distinction, but **no direct bit30→prefix conversion is recovered**, and the global semantic names of those modes remain UNKNOWN. Do not label Q/A as quest/arena solely from the letters or claim all callers obey this relationship. PSP callers selecting the prefix are not present in the recovered direct-call inventory, which may reflect missing overlays/indirection.

With confirmed count 24, native bucket keys select local descriptor suffixes **16,17,18,19**, respectively, since1,000,000,000%24=16. Code n selects suffix `n%24`. Distinct codes 1 and25 select the same descriptor01 while retaining different GameKit groups. This is evidence against treating modulo selection as a reversible room conversion.

## What is application state and what is matchmaking state?

The full number is **not exclusively consumed by GameKit**: it also selects a retained descriptor and is copied to UI state. Conversely, no fixed lobby-header or gameplay-header field carrying the full numeric room or bit30 has been identified. The header fields recovered in [serialization](../psp/SERIALIZATION.md) carry message keys, lengths, transaction/status, identity and repeat/sentinel data. This bounded absence does not prove that no copied descriptor/minidata or later gameplay record ever embeds such state.

Native **0x10000EDAC** copies the selected descriptor's first 12 bytes into retained task storage at 0x10000EE04..E14. Higher-level lobby/session transitions consume that task and its callbacks; a backend join cannot bypass those transitions merely because a PRO group has members. A replacement must supply coherent descriptor/count, operation completion/error, participant registry and subsequent game synchronization. [Lifecycle contract](../../docs/TRANSPORT_ADAPTATION.md).

There is no recovered reversible mapping from the original billion-scale HR/code namespace to 48 possible prefix/suffix names. There is a reversible **syntactic** mapping `(family,index 0..23)↔group[8]` within these two families. Existing PSP displayed room-number offset and exact Q/A UI meanings remain UNKNOWN from the supplied executable alone; user-facing 24-room context is external evidence, not a recovered numbering formula.

## Proposed 24-room integration strategy

**PROPOSED:** replace native matchmaking selection eventually with an explicit session configuration `{product=ULUS10391, family, roomIndex0..23}`. The core formats the exact eight bytes; a future GUI may label indices 1..24 as its own display convention. It does not hash a legacy code, use modulo to claim a backend match, or require a one-to-one original-option mapping. Only the selected group is submitted to PRO control membership. HR gating/filtering is a future policy choice, not a required wire field established by this study.

Keep the legacy numeric GameKit value separate from `BackendGroup` and `NativeDescriptorIndex`. A native bridge must select the correct retained family/index and preserve required task/lifecycle state while replacing the group/status/roster services. If it continues to enter through `requestEnterHall`, its compatibility token must select the intended descriptor under the recovered modulo rule; which token and UI fields to retain is deferred to bounded native runtime verification. No new token encoding or binary hook is selected here. A standalone Stage 4A core can use explicit family/index now without launching the native game.

```mermaid
flowchart LR
    O["Original native HR bucket or room code"] --> K["Full GameKit numeric group"]
    O --> D["Mask bit30, modulo24: retained descriptor"]
    F["Proposed future24-room selection"] -.-> B["Explicit family and index"]
    B -.-> P["PRO group MHP2Q0/A0 plus00..23"]
    B -.-> N["Native bridge supplies coherent descriptor and task state"]
```

Dashed edges are PROPOSED. No GUI, backend, task or executable change was made.

## Minimum remaining runtime experiment

**PROPOSED, not executed:** separately authorize a bounded native trace of one standard and one alternate hall entry, each using one predefined HR option and one valid room code. Record the UI's literal label, progress getter result, GameSys+0x68614/+0x68618, `requestReadHall` argument/prefix, `requestEnterHall` group including bit30, selected descriptor8, task states/errors and outbound lobby descriptor/minidata bytes. Compare two codes with equal modulo24 to separate matchmaking namespace from application state. Do not require successful public GameKit matching to observe input derivation.

Separately record one PSP/PPSSPP room selection in each exposed mode: displayed label, selected group 8/product 9 and generated lobby descriptor. This establishes numbering offset and family meaning without guessing them. Only after that, test a future native bridge selecting a known backend group while preserving descriptor/task state and confirming peer discovery followed by application synchronization. Shared hall presence is a later acceptance gate; PRO registration alone is insufficient.

Implementation readiness is **CONDITIONALLY READY** for explicit standalone room configuration and deterministic group formatting. A native 24-room selector and native runtime join are not ready solely from static mapping; complete mode meaning, descriptor/session-body coupling and lifecycle traces remain gates. No broad unrelated static audit is necessary to start standalone formatting tests.
