# Stage 3B identity, rooms and roster

Static observations use [this image](BINARY_IDENTITY.md). CONFIRMED denotes stored bytes and inspected code; proposed PPSSPP/MHNet mappings remain INFERRED. No real player IDs, room membership or session lifetime was observed at runtime.

## Exact broadcast destination

At VA **`0x1005C7950`**, file offset **`0x5C7950`**, the 16 bytes are:

```text
58 58 58 58 58 58 58 58 58 58 58 58 00 00 00 00
```

This is twelve ASCII `X` characters followed by four zero bytes. `0x10035F1A8` performs **memcmp(...,16)**; equality converts destination to null in `0x100456D44`, which chooses `sendUDPALL:`. Other byte sequences are converted to NSString and target one GameKit peer. Neither all-FF MAC nor a null pointer is the public facade's broadcast input.

Confirmed callers include `0x100008270` sending the shared gameplay packet to this sentinel on logical port **20001**, and `0x10000E7E4` enqueueing lobby/control data to it on port **10000**. `0x10000E82C` also writes this sentinel into the **inner lobby record's destination field** when its first argument is zero. That inner destination filter is separate from transport fan-out: the sender can broadcast a datagram whose lobby header names one recipient, and `0x10000E3AC` filters by local peer or sentinel. Do not remove that distinction in an adapter.

## Identity and roster layout

| Object / offset | CONFIRMED representation and operation |
|---|---|
| `GameCenterSupport +296` | `_playerID` NSString; authentication change obtains `GKLocalPlayer playerID` |
| self +8..+71 | Four `gcPersonInfo` entries, exactly char[16] each |
| self +72..+75 | uint32 current-person count; complete roster record is **68 / 0x44 bytes** |
| `localPlayerDidChange:` `0x100452C5C` | Copies playerID UTF8String into **entry 0**, at most 16 bytes via strncpy; count becomes at least 1 |
| Peer callback `0x100453824` | State 0 returns. State 1 checks duplicates with strncmp(...,16), then zeroes/copies new entry at current count if count<4. State 2 searches remote entries starting at index 1, removes a matching entry, compacts following entries and zeros final slot |
| `getMatchPlayers:` `0x100455AD0` | Locks `_pInfoLock`, memcpy 0x44 bytes to caller, unlocks |
| `0x1004570DC` | Forwards roster output pointer. Used by game/lobby code as well as the local-identity aliases |
| `0x10035F0C8`, `0x10035F100` | Copy only first 16-byte roster entry and return status 0; local-address helpers |

`isLeader` at `0x100453758` starts with entry/index 0, compares nonempty subsequent entries with **strncmp(...,16)**, and replaces the selected index only for a strictly smaller name. It returns that index. The matchmaking update's `0x18` branch permits additional-player requests only when this result is **0**. Thus local GameKit roster index 0 is the local matchmaking leader exactly when its stored name is the selected minimum. This is CONFIRMED leader-selection usage, not proof of gameplay simulation/quest authority or of local index 0 in every higher-level game roster.

The virtual connection layer copies and compares full 16-byte peer records with memcmp; other roster paths use strncmp and can stop at NUL. The GameKit delegate still supplies an NSString, and sends convert the stored peer to a C-string-based NSString. A source ID of length >=16 can fill the entire field without a NUL and can collide after truncation. Actual legacy IDs and their validity/uniqueness in this game are UNKNOWN. Static buffer width is not a guarantee that an account's full stable ID fits.

Initialization resets roster count to 1, while disconnect/departure and authentication changes alter membership. IDs have no observed native MAC mapping, cryptographic authentication binding to a replacement server, or cross-launch persistence contract. Separate full backend identities from game-visible 16-byte aliases in any proposed design.

## Numeric room selection and GameKit group

The function at **`0x10022A35C`** has the assertion string **`requestEnterHall`** in `lobby_net.cpp`; this is a recovered descriptive string, not an original function symbol. Its consumed inputs are object x0 and numeric selection in low 32 bits of x1.

1. Requires object status byte +0x187C ==0 and ENTER_HALL busy bit at +0x1854 clear; violations call the assertion routine. Sets that busy bit.
2. At `0x10022A398`, passes the **original numeric value unchanged** to `0x100456C88`, which calls `setPlayerGroup:`. The setter stores uint32 `_playerGroup` at self +216.
3. Calls `0x100456A58` to set matchOnline=1, firstMatchMakingFlg=0 and matchProc=1.
4. Tests bit **30** to control a dialog branch. For local descriptor selection only, masks with **`0xBFFFFFFF`**, computes remainder by the object's signed-byte field +0x1474, and selects a 16-byte descriptor at object +0x100 +16*remainder for `0x10000EDAC`.

Therefore **bit 30 is retained in the GameKit playerGroup even though masked out of the local descriptor index**. It is not safe to normalize it away globally.

| Caller evidence | Numeric source |
|---|---|
| `0x100232040`, `0x100232C60` | Load uint32 from `GameSys +0x68614`, then requestEnterHall; related UI writes it to Cockpit +0x55C |
| `0x10042A444`, `0x10042A730`, `0x10042A77C`, `0x10042A820` | OR selected integer with **0x40000000** before requestEnterHall |
| Inspected selection branches in `0x100231E10` / `0x10023281C` | Include a default value **1,000,000,000** and a branch accepting user numeric values **1..999,999,999**; other input/derivation paths exist |

The exact complete room list, display names and all transformations of the user-entered integer were not reconstructed. No group was created, and those code constants are not observations of accepted live GameKit groups.

`matchMaking:` `0x100452D1C` copies the uint32 playerGroup into GKMatchRequest. It sets default/min players=2 and max=4; argument 0 sets playerAttributes **0x0000FFFF**, other arguments **0xFFFF0000**. `matchAdditional` `0x1004532C4` uses min/default=current count+1, max=4, same group and attributes **0xFFFF0000**. The [state machine](STATE_MACHINE.md) explains how these paths are selected. Attribute masks are not a recovered PSP Matching HELLO/JOIN option format.

```mermaid
flowchart LR
    U["Selected numeric value / GameSys field"] --> H["requestEnterHall 0x10022A35C"]
    H --> G["Original uint32 including bit 30: GK playerGroup"]
    H --> D["Mask bit 30, modulo local descriptor count"]
    G --> R["GKMatchRequest plus attributes and player limits"]
    R --> P["GKMatch callbacks: peer NSStrings"]
    P --> T["Native roster: four char16 identities"]
    T -.-> M["Proposed validated alias to virtual-MAC registry"]
```

The dashed registry edge is hypothetical.

## Feasibility and unresolved mapping

**INFERRED.** With four peers, a backend-owned registry could assign unique 16-byte game aliases to six-byte virtual MACs and preserve local roster ordering. A 12-hex-character MAC encoding could fit the stored width, but is only an example to investigate, not a selected mapping. It must avoid the broadcast sentinel, inconsistent NUL padding, truncated-ID collisions, duplicate MAC treatment and reconnect/alias lifetime errors.

**UNKNOWN.** PSP MHFU's actual group[8]/product[9], native numeric-room equivalence, Matching roles/options, authoritative host identity, and game payload ID fields. Arbitrary hashing of GameKit IDs or the decimal room does not establish a reversible or compatible namespace. No stable mapping is finalized. See [CLIENT_INTERFACE.md](CLIENT_INTERFACE.md) for the conditional integration proposal.
