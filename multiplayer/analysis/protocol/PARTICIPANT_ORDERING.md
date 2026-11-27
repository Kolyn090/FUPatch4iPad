# Stage 3D participant ordering and authority

CONFIRMED means bounded static evidence in the [native common baseline](../ios/BINARY_IDENTITY.md) and [PSP ELF](../psp/BINARY_IDENTITY.md). PROPOSED is MHNet policy. No multiplayer execution or ordering invariant is runtime VERIFIED. Generic MIPS/EABI decompiler limitations and missing PSP overlays still apply.

## Three different orders

Do not conflate the platform peer list, the lobby's participant descriptors and the gameplay participant indices. Existing [native roster evidence](../ios/IDENTITY_AND_ROOMS.md#identity-and-roster-layout) establishes local GameKit entry 0, append-on-peer-callback ordering, duplicate checks, removal/compaction and minimum-string matchmaking leader. PSP ctl peer queries copy six-byte MACs from a linked list; they do not establish authoritative gameplay order.

New CONFIRMED gameplay initialization evidence:

| Layer | PSP MIPS | Native ARM64 | Invariant |
|---|---|---|---|
| Gameplay config initialization | 0x088A9914 | 0x100007D44 | Input byte 1 count is capped at 4; input byte 2 is the local index; identities start at input+3 at 16-byte stride |
| Stored game state | base 0x09A1D710, count+0x22, local+0x23, identities+0x24 | base 0x10074C9C0, same three offsets | The local game index is explicitly supplied; it is not forced to zero by these functions |
| Connection-role initialization | 0x088A73B8 | case1 of 0x100008EB8 | Entry equal to local index is connected state 6; lower indices start connector state 1, higher indices listener state 4 |
| Reliable endpoints | 0x088A748C | case2 of 0x100008EB8 | Connector remote port 20000+local index; listener local port 20000+peer index |
| Gameplay sender identity | 0x088A7860 / 0x088A812C | 0x100008270 | Outer header byte 2 is the configured local game index |

PSP instructions **0x088A9BD8** store count to 0x09A1D732; **0x088A9BE0/0x088A9BF0** read config+2 and store local index to 0x09A1D733. Native **0x100007ED0** stores count at base+0x22; **0x100007ED4/ED8** load config+2 and store at+0x23; **0x100007EEC/EF0** copy 16-byte identity entries. The initialized peer arrays therefore preserve the caller's order rather than sorting themselves.

Native upper caller **0x1002C1014** receives another session descriptor: byte 0 local index, byte 1 participant count, identity at+4 in each **0xEC-byte** participant entry. It copies these identities into the compact gameplay config and calls 0x100007D44 at **0x1002C10D4**. PSP equivalent **0x088AB068** takes the same leading count/index roles, copies six identity bytes from input+4 with **0xC8-byte** participant stride into the compact config's 16-byte address slots, and calls 0x088A9914 at **0x088AB13C**. The native producer copies 16 bytes instead. These differing upper structures cannot be copied as equal-sized opaque structs; their exact relation to a wire descriptor must be established per message.

This establishes a separate game-level assignment boundary. It does not establish which earlier operation assigns the descriptor's order or who has quest authority. The compact config's unused PSP address bytes do not turn its six-byte MAC into a 16-byte wire identity. Native/PSP pointer widths also differ in callback/user-data portions of that config; those are local ABI fields, not network fields.

## Receive checks and synchronization consequences

PSP **0x088A7BDC** resolves the datagram source against the configured peer identities, compares six bytes in Adhoc mode and four in infrastructure mode, and excludes its own index. PSP **0x088A7AF0** and the corresponding native receive paths index epoch/BE16 sequence state by header byte 2, require it below participant count, and reject stale/inconsistent progression. Native **0x100008634** resolves 16-byte peers. Reliable handling also indexes per-peer stream queues, counters and connection handles. A shared six-byte header does not remove these dependencies.

The optional four-byte peer-state vector is indexed by participant position; the game uses it to mark per-peer failures (native 0x1000099AC; PSP queue/driver paths in [serialization](../psp/SERIALIZATION.md)). A permutation would affect header byte 2, vector positions, sequence/epoch arrays, indexed reliable ports, callback participant arguments and any embedded indices in command bodies. Rewriting only byte 2 would create inconsistent state.

**INFERRED failure modes:** different membership order can make both endpoints connect or listen incorrectly, associate a MAC with the wrong game participant, drop packets as stale/self, or credit a control/command to the wrong participant. Minimum-string GameKit leadership can also change if aliases reorder names. This is why deterministic aliasing is not itself proof of consistent game authority.

## Join, departure and reconnect

CONFIRMED native GameKit removal compacts only its platform roster. Gameplay state uses a fixed configured participant table and per-index connection/status arrays during the recovered session. Internal control command 4 and connection-loss paths mark a participant state rather than proving a universal mid-quest renumbering operation. Native 0x1000098D8 closes each configured handle and the datagram resource; PSP 0x088AA0BC performs corresponding bounded teardown. Full lobby roster reconciliation, late join, reconnect and host-transfer assignment are UNKNOWN beyond the [lobby message matrix](LOBBY_MESSAGE_MATRIX.md).

The minimum-string `isLeader` decision at native 0x100453758 gates GameKit additional-player requests. It is **not** established as simulation host, quest poster, RNG authority, PRO group BSSID or PSP ctl founder. Nor does control-server peer-notification order establish any of those roles. Full cross-platform leader/authority equivalence is UNKNOWN.

## Proposed prototype policy

**PROPOSED:** preserve the game's supplied participant order and indices. The registry maps identities; it must not silently sort/reindex the upper game roster because a peer arrived or departed. Keep explicit separate fields for transport identity, platform roster position and game participant index. A stable entry's identity cannot change during an active game-index assignment. Removed/reconnected peers receive a new operation/session generation; a registry update alone cannot reuse a live game index.

No general gameplay-index translator is specified. Before mixed native/PSP game integration, observe the actual participant descriptors on both sides at lobby synchronization and gameplay-config initialization. If a permutation is necessary, recover every consumed index-bearing field for that supported message set and define an atomic session-wide mapping; until then fail the mixed-session readiness gate rather than rewrite a subset.

```mermaid
flowchart LR
    T["Transport MAC and discovery order"] --> R["Proposed identity registry"]
    R --> L["Lobby descriptors and assignment"]
    L --> G["Game roster: count, local index, identities"]
    G --> C["Indexed ports, handles, counters and vectors"]
    P["Platform roster / matchmaking leader"] -.-> L
```

The dashed assignment edge is unresolved, not a proved authority relationship. Required runtime evidence is bounded: two peers then a third, both join orders, a middle-peer departure and rejoin; record each identity/order/local-index transition and constructor/handler values without inventing a fixed canonical ordering. Quest-host departure requires a separate later scenario. These are future test designs, not Stage 3D executions.
