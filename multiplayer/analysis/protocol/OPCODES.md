# Opcode namespaces

**CONFIRMED.** The control protocol and peer matching protocol reuse numeric values with different meanings. The opcode is one byte. Callback event numbers form a third namespace and are never a substitute for packet opcodes. [proAdhoc.h, OPCODE_* and PSP_ADHOC_MATCHING_*, lines 559-674](../../references/ppsspp/Core/HLE/proAdhoc.h#L559-L674) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.h#L559-L674))

| Control value | Client → server | Server → client | Fixed byte length |
|---|---|---|---|
| 0 | PING | No response implemented | 1 C2S |
| 1 | LOGIN | No LOGIN reply implemented | 144 C2S |
| 2 | CONNECT group | CONNECT peer information | 9 C2S, 139 S2C |
| 3 | DISCONNECT group | DISCONNECT peer IP | 1 C2S, 5 S2C |
| 4 | SCAN request | SCAN group result | 1 C2S, 15 S2C |
| 5 | Unsupported | SCAN_COMPLETE | 1 S2C |
| 6 | Unsupported | CONNECT_BSSID | 7 S2C |
| 7 | CHAT | CHAT with sender nickname | 65 C2S, 193 S2C |

**CONFIRMED.** Sizes derive from packed definitions and dispatch, not the commented duplicate definitions in proAdhocServer.h. PING is consumed without sending a pong. Waiting clients may send only LOGIN. Logged-in invalid opcodes terminate the connection. [proAdhoc.h, control packet structs, lines 676-757](../../references/ppsspp/Core/HLE/proAdhoc.h#L676-L757) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.h#L676-L757)) [proAdhocServer.cpp, server_loop, lines 1954-2077](../../references/ppsspp/Core/HLE/proAdhocServer.cpp#L1954-L2077) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L1954-L2077))

| Matching opcode | Message | Required application action |
|---|---|---|
| 0 | PING | Refresh known matching peer heartbeat |
| 1 | HELLO | Offer announcement |
| 2 | JOIN | Request host/P2P acceptance |
| 3 | ACCEPT | Confirm and enumerate siblings |
| 4 | CANCEL | Deny, cancel request, leave or kick according to state |
| 5 | BULK | Application data |
| 6 | BULK_ABORT | Defined, absent from input dispatch |
| 7 | BIRTH | Add sibling |
| 8 | DEATH | Remove sibling |
| 9 | BYE | Peer stopped |

**CONFIRMED.** The input switch handles 0–5 and 7–9. It silently ignores other opcodes, including 6. No wire DATA_ACK exists in this switch. Matching callback events include HELLO 1, REQUEST 2, LEAVE 3, DENY 4, CANCEL 5, ACCEPT 6, ESTABLISHED 7, TIMEOUT 8, ERROR 9, BYE 10, DATA 11, DATA_ACK 12 and DATA_TIMEOUT 13. [sceNetAdhocMatching.cpp, matchingHandleInput, lines 1307-1320](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L1307-L1320) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L1307-L1320)) [proAdhoc.h, matching event and packet constants, lines 609-661](../../references/ppsspp/Core/HLE/proAdhoc.h#L609-L661) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.h#L609-L661))

See [packet layouts](PACKETS.md) and [matching behavior](../psp/MATCHING.md).
