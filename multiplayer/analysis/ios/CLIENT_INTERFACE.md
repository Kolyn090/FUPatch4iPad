# Proposed native client interface

**INFERRED.** This is a conceptual C contract derived from the PPSSPP call graph. It describes services a compatibility layer could expose. Names, ABI, handles and status values below are proposed and have no recovered native MHFU address or signature. Mandatory means necessary for the indicated PPSSPP-compatible path, not proof that native MHFU already calls such an API. [Native evidence boundary](INTEGRATION_BOUNDARY.md).

## A. Server-facing contract

The complete legacy binary layouts, offsets and validation requirements are normative within the inspected TCP implementation in [PACKETS](../protocol/PACKETS.md), [OPCODES](../protocol/OPCODES.md) and [SERVER](../psp/SERVER.md). These are **CONFIRMED** at the cited implementations. A native control client must implement the following external behaviors for this legacy path.

| Operation | Preconditions and inputs | Output and state | Failure and ordering | Evidence |
|---|---|---|---|---|
| Connect/login | IPv4 endpoint, virtual MAC[6], nickname[128], product[9]; TCP stream | 144-byte LOGIN; local registered state after successful write, server silence gives no acknowledgement | Reject zero/all-FF identity and invalid code/nickname; buffer partial I/O; close/failure resets registration | [proAdhocServer.cpp, login_user_data, lines 571-663](../../references/ppsspp/Core/HLE/proAdhocServer.cpp#L571-L663) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L571-L663)) [proAdhocServer.cpp, server_loop, lines 1965-1987](../../references/ppsspp/Core/HLE/proAdhocServer.cpp#L1965-L1987) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L1965-L1987)) |
| Heartbeat | Logged in | Send PING opcode 0 at about 2 s wall intervals | No pong expected from this server; retain timer independently of UI pause | [proAdhoc.cpp, AdhocctlKeepalive, lines 1407-1423](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L1407-L1423) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L1407-L1423)) |
| Scan | Registered and outside group | Send opcode 4; accumulate 15-byte results until opcode 5, then publish snapshot | EOF/error cancels scan; joined scan is invalid at server | [proAdhocServer.cpp, send_scan_results, lines 1063-1123](../../references/ppsspp/Core/HLE/proAdhocServer.cpp#L1063-L1123) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L1063-L1123)) |
| Join or create | Registered and outside group; group[8] | Send CONNECT group, collect peer records, then BSSID; publish group-connected event | Late answers after cancellation must not restore abandoned membership | [proAdhocServer.cpp, connect_user, lines 765-908](../../references/ppsspp/Core/HLE/proAdhocServer.cpp#L765-L908) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L765-L908)) [sceNetAdhoc.cpp, AbandonGroupJoin, lines 818-830](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L818-L830) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L818-L830)) |
| Leave | Joined or join in flight | Send DISCONNECT and clear active local session state | Peer disconnect packet identifies an IP; server does not acknowledge leave to sender | [proAdhocServer.cpp, disconnect_user, lines 964-1057](../../references/ppsspp/Core/HLE/proAdhocServer.cpp#L964-L1057) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L964-L1057)) |
| Peer add/remove | Receive CONNECT or DISCONNECT | Registry of virtual MAC, nickname and address; mark departure, invalidate routes | Same-IP ambiguity needs transport investigation; stale packets must not resurrect membership | [proAdhoc.cpp, addFriend, lines 257-318](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L257-L318) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L257-L318)) [proAdhoc.cpp, deleteFriendByIP, lines 505-551](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L505-L551) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L505-L551)) |
| Chat (optional) | Registered; group semantics apply | Fixed-width chat packets | Keep separate from gameplay and native chat assumptions | [proAdhocServer.cpp, spread_message, lines 1128-1231](../../references/ppsspp/Core/HLE/proAdhocServer.cpp#L1128-L1231) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L1128-L1231)) |
| Reconnect | Session EOF/error | Destroy old control handle, report session loss, retry login on explicit demand, require fresh group operation | Reuse identity only intentionally; no implicit restoration of successful matching/game state | [proAdhoc.cpp, killAdhocctlClient, lines 1351-1375](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L1351-L1375) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L1351-L1375)) [proAdhoc.cpp, FinishAdhocctlLogin, lines 1524-1568](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L1524-L1568) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L1524-L1568)) |

**UNKNOWN.** The external library's control UDP option and relay behavior need additional source. Native interoperability with modern relay clients cannot be promised by implementing only the legacy table. MHFU's PSP regional codes normalize to ULUS10391 at the built-in server, but the actual native title identifier and selected PSP group bytes require observation. [proAdhoc.cpp, AdhocctlLogin, lines 1469-1493](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L1469-L1493) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L1469-L1493)) [proAdhocServer.cpp, MHFU crosslinks, lines 187-189](../../references/ppsspp/Core/HLE/proAdhocServer.cpp#L187-L189) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhocServer.cpp#L187-L189))

## B. Peer-facing contract

**CONFIRMED.** Use the peer MAC registry to address a logical port, and select a backend consistently with the PPSSPP deployment. PDP preserves datagrams and PTP exposes stream counts; Matching adds the byte layouts and role transitions linked below. Actual outer framing for P2P and postoffice remains UNKNOWN because AdhocTransport and the postoffice client are absent. A complete implementation requires that dependency work before interoperable socket code can be written. [sceNetAdhoc.cpp, SetupAdhocRelayMode, lines 1504-1567](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L1504-L1567) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L1504-L1567)) [sceNetAdhoc.cpp, PDP transport call, lines 2255-2298](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L2255-L2298) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L2255-L2298)) [sceNetAdhoc.cpp, PTP transport calls, lines 4450-4591](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L4450-L4591) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L4450-L4591))

| Requirement | Externally observable behavior | Classification and source |
|---|---|---|
| Address/port | Resolve virtual MAC, logical remote port and peer offset. Initial target is htons(port+offset); learn Matching sender logical port for subsequent replies | **CONFIRMED** [proAdhoc.cpp, resolveMAC, lines 2410-2446](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L2410-L2446) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L2410-L2446)) [sceNetAdhocMatching.cpp, matchingHandleInput, lines 1285-1305](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L1285-L1305) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L1285-L1305)) |
| Broadcast | Fan out to active peers in control group; maintain per-peer targets | **CONFIRMED** [sceNetAdhoc.cpp, PdpSend broadcast, lines 2332-2399](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L2332-L2399) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L2332-L2399)) |
| Discovery | Send HELLO with unchanged game option bytes only for eligible host/P2P mode and capacity | **CONFIRMED** [sceNetAdhocMatching.cpp, matchingHandleInput, lines 1237-1244](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L1237-L1244) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L1237-L1244)) |
| Request/decision | JOIN, optional CANCEL, ACCEPT options plus sibling list; validate sender, mode, lengths and active request | **CONFIRMED** [sceNetAdhocMatching.cpp, sendJoinPacket and sendCancelPacket, lines 309-400](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L309-L400) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L309-L400)) [sceNetAdhocMatching.cpp, actOnAcceptPacket, lines 819-908](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L819-L908) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L819-L908)) |
| Session events | Parent queues BIRTH then ACCEPT; joiner callbacks ACCEPT then ESTABLISHED. Handle BIRTH/DEATH/BYE separately | **CONFIRMED** [sceNetAdhocMatching.cpp, SelectTarget, lines 1871-1894](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L1871-L1894) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L1871-L1894)) [sceNetAdhocMatching.cpp, actOnAcceptPacket, lines 887-908](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L887-L908) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L887-L908)) |
| Data | Forward opaque game bytes through observed channel. Matching BULK has 5-byte header; PTP may return partial lengths | **CONFIRMED** [sceNetAdhocMatching.cpp, sendBulkDataPacket, lines 409-459](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L409-L459) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L409-L459)) [sceNetAdhoc.cpp, PtpSend and PtpRecv, lines 4450-4591](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L4450-L4591) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L4450-L4591)) |
| Keepalive | Matching PING timer from context, independent of server heartbeat; expire membership according to role and timeout | **CONFIRMED** [sceNetAdhocMatching.cpp, context timeout, lines 1656-1664](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L1656-L1664) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L1656-L1664)) [proAdhoc.cpp, handleTimeout, lines 1065-1103](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L1065-L1103) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L1065-L1103)) |
| Confirmation | Matching DATA_ACK is local completion, not proof of remote game delivery. No invented ACK packet | **CONFIRMED** [sceNetAdhocMatching.cpp, sendBulkDataPacket, lines 445-459](../../references/ppsspp/Core/HLE/sceNetAdhocMatching.cpp#L445-L459) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhocMatching.cpp#L445-L459)) |
| Failure | Distinguish control loss, matching timeout, transport refusal and application-level error | **INFERRED** from separate handlers [proAdhoc.cpp, killAdhocctlClient, lines 1351-1375](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L1351-L1375) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L1351-L1375)) [proAdhoc.cpp, handleTimeout, lines 1065-1103](../../references/ppsspp/Core/HLE/proAdhoc.cpp#L1065-L1103) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.cpp#L1065-L1103)) [sceNetAdhoc.cpp, NetAdhocPtp_Connect, lines 4155-4303](../../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L4155-L4303) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.cpp#L4155-L4303)) |

See [matching layouts](../protocol/PACKETS.md), [matching state machine](../psp/MATCHING.md), [timing policy](../psp/CLIENT.md#timing-policy) and [transports](../protocol/TRANSPORT.md). Timing constants are PPSSPP behavior to test against; the degree to which a native adapter must reproduce guest timing quirks depends on its integration point.

## C. Game-facing conceptual C API

**INFERRED.** Opaque handles separate control connections, matching contexts and data sockets. Caller-provided byte arrays are copied before asynchronous return. Completion and receive callbacks carry operation IDs so stale results can be dropped. Return 0 means queued/completed as documented; negative values mean immediate local failure. Exact error numbers and native ABI are deliberately unspecified. The design follows the separation of control requests, socket requests and matching contexts. [sceNetAdhoc.h, AdhocctlRequest and AdhocSocketRequest, lines 37-85](../../references/ppsspp/Core/HLE/sceNetAdhoc.h#L37-L85) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/sceNetAdhoc.h#L37-L85)) [proAdhoc.h, SceNetAdhocMatchingContext, lines 444-556](../../references/ppsspp/Core/HLE/proAdhoc.h#L444-L556) ([pinned upstream](https://github.com/hrydgard/ppsspp/blob/454387f4a924164475cdc289d389fe8e4373039f/Core/HLE/proAdhoc.h#L444-L556))

```c
#include <stdint.h>
#include <stddef.h>
typedef struct mhnet mhnet;
typedef uint64_t mhnet_op;
typedef uint32_t mhnet_handle;
typedef struct { uint8_t bytes[6]; } mhnet_mac;
typedef struct { const uint8_t *data; size_t size; } mhnet_bytes;
typedef struct {
    mhnet_mac mac;
    uint8_t nickname[128];
    uint8_t product[9];
} mhnet_identity;
typedef struct {
    mhnet_mac mac;
    uint8_t nickname[128];
    uint32_t ipv4_network_order;
    uint16_t logical_port;
} mhnet_peer;
typedef void (*mhnet_event_fn)(void *user, mhnet_op operation,
    uint32_t event, int status, const mhnet_peer *peer, mhnet_bytes data);

int mhnet_create(mhnet **out, mhnet_event_fn callback, void *user);
int mhnet_login(mhnet *, const char *host, uint16_t server_port,
    const mhnet_identity *, mhnet_op *out);
int mhnet_scan(mhnet *, mhnet_op *out);
int mhnet_join(mhnet *, const uint8_t group[8], mhnet_op *out);
int mhnet_leave(mhnet *, mhnet_op *out);
int mhnet_peers(mhnet *, mhnet_peer *out, size_t *inout_count);
int mhnet_pdp_open(mhnet *, uint16_t port, size_t capacity, mhnet_handle *out);
int mhnet_pdp_send(mhnet *, mhnet_handle, mhnet_mac peer, uint16_t port,
    mhnet_bytes data, uint64_t timeout_us, mhnet_op *out);
int mhnet_pdp_recv(mhnet *, mhnet_handle, mhnet_peer *sender,
    uint8_t *out, size_t *inout_size); /* nonblocking */
int mhnet_ptp_open(mhnet *, uint16_t local_port, mhnet_mac peer,
    uint16_t remote_port, mhnet_handle *out);
int mhnet_ptp_connect(mhnet *, mhnet_handle, uint64_t timeout_us, mhnet_op *out);
int mhnet_ptp_listen(mhnet *, uint16_t port, unsigned backlog, mhnet_handle *out);
int mhnet_ptp_accept(mhnet *, mhnet_handle listener, mhnet_handle *out,
    mhnet_peer *peer); /* nonblocking */
int mhnet_ptp_send(mhnet *, mhnet_handle, mhnet_bytes data,
    size_t *transferred); /* nonblocking stream */
int mhnet_ptp_recv(mhnet *, mhnet_handle, uint8_t *out, size_t *inout_size);
int mhnet_ptp_flush(mhnet *, mhnet_handle, mhnet_op *out);
int mhnet_close(mhnet *, mhnet_handle);
int mhnet_matching_create(mhnet *, unsigned role, unsigned max_members,
    uint16_t port, size_t receive_capacity, uint32_t hello_us,
    uint32_t keepalive_us, uint32_t retry_us, unsigned retries,
    mhnet_handle *out);
int mhnet_matching_start(mhnet *, mhnet_handle, mhnet_bytes hello);
int mhnet_matching_select(mhnet *, mhnet_handle, mhnet_mac, mhnet_bytes options);
int mhnet_matching_cancel(mhnet *, mhnet_handle, mhnet_mac, mhnet_bytes options);
int mhnet_matching_send(mhnet *, mhnet_handle, mhnet_mac, mhnet_bytes data);
int mhnet_matching_stop(mhnet *, mhnet_handle);
int mhnet_cancel(mhnet *, mhnet_op);
void mhnet_destroy(mhnet *);
```

These declarations are documentation only. GameMode and Discover are conditional services described in [API.md](../psp/API.md). Their need should be established before expanding this proposal.

| Proposed functions | Responsibility, preconditions and outputs | State/error and execution contract | Necessity / PSP correspondence |
|---|---|---|---|
| create, destroy | Allocate executor state and callback destination; destroy releases all handles | create returns allocation error synchronously. destroy cancels operations, joins workers and prevents later callbacks; must not be called from its own callback | Infrastructure required for proposed design; NetAdhoc init/term |
| login | Own virtual identity, resolve host and start registration; disconnected prerequisite | Async success/failure event, registered on success; already active is BUSY. A send-complete event cannot assert server acknowledgement | Mandatory control path; adhocctl Init/login |
| scan | Registered outside group; results arrive as immutable snapshot followed by completion | Async; one outstanding scan; invalid state/BUSY, cancel on connection loss | Mandatory for server room discovery; Scan/GetScanInfo |
| join, leave | Group[8], peer/BSSID events, clear group generation on leave | Async; reject illegal state/group. Cancelled join discards late records. Local leave completion is distinct from server ACK | Mandatory group path; Create/Connect/Join/Disconnect |
| peers | Snapshot current identity and routing data; inout count for sizing | Sync, short buffer reports required count. Thread-safe snapshot | Mandatory identity mapping; GetPeerList/GetPeerInfo |
| pdp_open | Allocate logical datagram endpoint, port and bounded queue | Sync handle/error, closed on failure; port conflicts and invalid arguments explicit | Mandatory for matching and PDP games; PdpCreate |
| pdp_send, pdp_recv | MAC+port data, atomic datagram send; preserve source metadata | Send async if waiting needed; recv nonblocking, WOULD_BLOCK or required size without dequeue on undersized buffer | Mandatory when PDP path used; PdpSend/PdpRecv |
| ptp_open/connect/listen/accept | Create connection/listener and report accepted peer | Open/listen sync handle, connect async with timeout, accept nonblocking; refuse/disconnect distinct from BUSY | Conditional on observed title; PtpOpen/Connect/Listen/Accept |
| ptp_send/recv/flush | Partial stream byte counts and flush completion | Nonblocking send/recv; async flush. Caller retains unsent portion; closed/refused/deleted errors | Conditional; PtpSend/Recv/Flush |
| close | Invalidate data or matching handle and release resources | Sync handle invalidation; wake pending I/O as deleted; teardown callback ordering owned by executor | Required cleanup; PdpDelete/PtpClose/MatchingDelete |
| matching_create/start | Validate role, capacity, timers and port; own PDP and hello bytes | Create sync handle, Start transitions idle→running, async HELLO/request events | Conditional on PSP title trace; MatchingCreate/Start |
| matching_select/cancel | Accept requester or request an offer; option bytes copied | Sync enqueue status, async ACCEPT/ESTABLISHED/DENY/LEAVE; state-specific errors | Conditional; SelectTarget/CancelTargetWithOpt |
| matching_send | Established matching peer and positive body | Sync enqueue, DATA_BUSY until local completion/timeout event. No remote-delivery guarantee | Conditional; MatchingSendData |
| matching_stop | Flush pending control messages, send BYE, release PDP, stop hello/ping | Sync local state transition, discard subsequent generation's stale callbacks | Conditional; MatchingStop |
| cancel | Operation ID from an outstanding async request | Async cancellation completion, prevent late success callback; ignore stale network generation | Required lifecycle discipline; AbandonGroupJoin and request cleanup |

**INFERRED.** These host contract details require validation against native callers. The corresponding PSP behaviors are evidenced in [API.md](../psp/API.md) and [MATCHING.md](../psp/MATCHING.md). For an exact native bridge, errors, buffer lifetime and blocking semantics must be adapted to the actual game ABI rather than imposed on it.

**INFERRED.** Network state should be serialized on a dedicated executor; callbacks should execute through a configurable game dispatcher with copied bytes and no state lock held. UI work must go to the appropriate UI thread. The exact native game networking-thread contract is UNKNOWN. The repository's Phase 15-A report documents a background-thread UIKit attachment failure but does not recover the gameplay transport ABI. [Phase 15-A evidence](../../../docs/phases/research-phase15-online-guild-crash.md).

## D. Native integration boundary

A valid native implementation additionally needs the game's multiplayer state machine, player/session identity mapping, gameplay serializer and native callback ownership. None is established by the PPSSPP HLE. **UNKNOWN.** Whether native gameplay bytes can pass unchanged, require translation, or cannot be reconciled. The [boundary](INTEGRATION_BOUNDARY.md) and [investigation targets](INVESTIGATION_TARGETS.md) define the evidence needed before implementation.

## Proposed event and buffer ownership contract

**INFERRED.** The callback event namespace should use named local values for LOGIN_COMPLETE, SCAN_RESULT, SCAN_COMPLETE, PEER_ADDED, PEER_LEFT, GROUP_CONNECTED, GROUP_LEFT, CONTROL_LOST, IO_COMPLETE and MATCHING_EVENT. The operation ID associates results with the initiating request. A SCAN_RESULT body contains group[8] followed by BSSID[6]. GROUP_CONNECTED carries the BSSID[6]. A matching event carries the matching context handle, matching callback number, peer MAC and unmodified option bytes. IO_COMPLETE needs the affected handle and byte count. These are proposed host event payloads to define before implementation, not extra wire packets. Their source behaviors are the server records in [PACKETS.md](../protocol/PACKETS.md) and the [Matching callback contract](../psp/MATCHING.md).

**INFERRED.** Callback data is borrowed until callback return. Queue owners copy bytes and retain them until delivery or cancellation. A control/room generation identifies stale results after leave/reconnect. Peer identity and endpoint metadata must be separate because one peer uses multiple data ports. The logical_port in the proposed mhnet_peer is populated for an I/O sender/accepted endpoint; a registry snapshot may use zero for unknown port. Relay IDs must not be treated as literal IPv4 endpoints until the external adhocctl ID semantics are inspected.

**UNKNOWN.** The native game's use of GameMode or Discover has not been established. If a PSP trace shows GameMode, the conditional host service needs enter(group, ordered_MACs, timeout), create_master(bytes), create_replica(peer, capacity), update_master(bytes), read_replica(peer, bytes, updated, timestamp), delete_area and exit. Enter is asynchronous, area operations are local with later replication, and completion depends on required participants. If Discover is used, it needs start(mode, group, deadline), update/status and stop with distinct peer-found, cancelled, no-peer and aborted outcomes. The corresponding PSP calls and source ranges are listed in [API.md](../psp/API.md).
