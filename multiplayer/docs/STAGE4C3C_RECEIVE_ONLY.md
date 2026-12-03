# Stage 4C.3C: Receive-Only UDP Implementation

**Final offline acceptance (December 2, 2026):** Stage 4C.3C is accepted offline after
independent review with zero Critical, High, Medium or Low findings. Operator-executed normal,
ASan/UBSan and TSan UDP loopback fixtures all passed after configuring the temporary loopback
alias. Earlier pending-review and environmental-blocker statements below are historical.
**Physical receive-only acceptance remains pending.** No bidirectional UDP activation is implied.

**Current fidelity diagnostic source checkpoint:** [Stage 4C.3C.2](STAGE4C3C2_RECEIVE_FIDELITY.md)
(`4C.3C-fidelity-1`) independently accepted after M1 closure: Critical/High/Medium/Low **0**.
The receive-only offline implementation remains accepted; diagnostic source acceptance is
separate from the **pending supplemental physical fidelity observation** and **pending final
Stage 4C.3C physical acceptance**. Earlier pending source-review notices are historical.
Artifact preparation and physical execution require separate authorization.


**Status:** implemented and checkpointed as WIP; **not accepted**. Independent review identified six outstanding findings listed below. This record describes the implementation state, not stage acceptance.
Base: `c5baa5f`. No physical device run, IPA build, codec relaxation, bidirectional UDP activation or mutual visibility is claimed.

**Current follow-up:** [Stage 4C.3C.1A synchronization](STAGE4C3C1A_UDP_LIFETIME_SYNC.md#final-independent-acceptance) is independently accepted at `9e6169c3dc8479025646112c817c03519dc4b730`, including M1 failure ordering. [Stage 4C.3C.1B accounting](STAGE4C3C1B_RECEIVE_ACCOUNTING.md) is implemented and verified within its documented coverage, pending independent 1C review. It corrects transactional snapshots, closed polling and L1 diagnostics. UDP loopback remains unavailable because the required `127.0.0.2` alias cannot bind; full stage and physical acceptance remain pending. The implementation and findings below describe the historical recovery checkpoint, not the current source or remaining blockers.

## Architecture

Receive-only mode creates `PdpSocketIo` and passes it to `ControlSocket::create` as the session data I/O. After the PRO join succeeds, `BackendOwner` opens `PdpBridge` with `PdpBridgeOptions::transmit=false`. The adapter's joined result is published only after the lobby and gameplay PDP endpoints bind.

The data flow is:

1. `PdpSocketIo` receives from the lobby UDP socket on the owner thread.
2. `PdpBridge` performs membership, source-port and packet-size validation.
3. `Session::receive_lobby` translates PSP records to native format under the established experimental hall gate.
4. `BackendOwner::pump_receive` resolves the source MAC and generation/incarnation ticket, then admits the native datagram to `InboundLobbyQueue`.
5. `h_receiveUDP` validates arguments and copies `min(payload_size, maxLength)`, writes the 16-byte native alias and logical port 10000, and returns the copied length.

Outbound native game traffic remains on the existing dry-run queue and owner-thread codec path. It is never submitted to `PdpBridge` in receive-only mode.

## UDP send restriction

`PdpBridge::submit_lobby` checks `PdpBridgeOptions::transmit` before routing, codec reservation or socket operation. Receive-only mode returns `unsupported_profile` and performs no `sendto`.

The iOS dylib imports `_sendto`, `_recvmsg`, `_bind` and `_socket` because receive-only PdpSocketIo is linked. Import presence is not transmission capability: receive-only `PdpBridge::submit_lobby` is a hard transport boundary and the outbound hook stays on the dry-run queue.

## Close and settlement

- Confirmed graceful UDP close occurs before PRO DISCONNECT.
- Forced close closes UDP before control shutdown.
- Server loss and settlement close UDP before socket retirement.
- Bind failure closes or force-closes the session before any joined result is published.
- An ambiguous UDP close is not retried and sets the owner to `blocked`.
- An uncertain UDP close delivers `lost`, not `closed`, and prevents later sessions.
- UDP close flushes inbound entries. UdpClose-to-zero also flushes queued entries.

## Identity and delivery

Every inbound queue entry carries the generation and peer incarnation captured at enqueue. Delivery revalidates the ticket against `Adapter` before copying. The current implementation does not attach a logical UDP epoch at physical receive, so this queue-level identity check does not prevent an upstream-buffered datagram from crossing a close/reopen boundary.

## Accounting

Receive accounting distinguishes:

- `lobby_rx_bridge`: receive_lobby datagram-level outcomes.
- `lobby_rx_enqueued`: admitted native queue entries.
- `lobby_rx_no_peer`: source outside the current matched roster.
- `lobby_rx_udp_closed`: datagram received while the native UDP refcount is zero.
- `lobby_rx_queue_full`: inbound critical/full policy rejection.
- `lobby_rx_rejected`: transport or codec rejection.
- `lobby_in_flushed`: lifecycle/UDP-close queue flushing.
- `rx_delivered`, `rx_truncated`, `rx_empty`, `rx_stale`, `rx_ref_zero_discard`: native hook/queue delivery outcomes.

Truncation remains an attribute of a successful delivery and is not counted as a second terminal disposition.

## Test coverage

The implementation includes:

- normal CMake/CTest receive-only owner and PdpBridge fixtures;
- scripted UDP bind-success and bind-failure owner tests;
- receive-only submit rejection and zero-send PdpBridge test;
- authorized inbound 0x6003 queue-admission test;
- native receive exact length, alias, port and truncation semantics;
- UDP refcount close flushing and stale delivery tests;
- receive-only uncertain-close and reconnection-blocking owner test;
- native-host receive-only hook test with a scripted UDP seam;
- migration of obsolete disabled/receive_only test expectations.

The native-host test also checks malformed, oversized, stranger-source and gameplay-port receives where the fixture is exercised.

## Offline verification

- Previously reported normal CMake/CTest: 25/25 suites passed.
- Previously reported ASan+UBSan CMake/CTest: 25/25 suites passed.
- Previously reported full TSan CTest: 25/25 suites passed; the `mhnet.pro_probe` test completed close to its configured timeout.
- Previously reported native-host ASan/UBSan and TSan: 1,094 native integration checks plus 51 local-network probe checks passed in each run.
- Previously reported iOS arm64 `-Werror` dylib compilation passed.
- These results are historical; they were not rerun for this WIP checkpoint.

## Outstanding independent acceptance findings

The independent review did not accept the implementation. These findings were unresolved at the recovery checkpoint. The linked 1A follow-up addresses synchronization and the required exact flush result; independent re-review and 1B accounting acceptance remain required before Stage 4C.3C acceptance:

1. **Upstream UDP epoch gap:** `InboundLobbyQueue::udp_epoch_` is not captured when the physical datagram is received or carried through Session/PDP receive staging. A datagram buffered upstream before close can reach queue admission after reopen. See `multiplayer/mhnet/src/native_owner.cpp` (`BackendOwner::pump_receive`) and `multiplayer/mhnet/src/native_lobby.cpp` (`push_if_udp_open`).
2. **Non-transactional receive-stat snapshot:** `NativeReceiveStats::snapshot()` independently loads relaxed atomics; counters updated as one logical outcome can be observed at different points. Atomicity prevents data races but does not make the multi-counter snapshot coherent. See `multiplayer/mhnet/src/native_lobby.cpp` (`NativeReceiveStats::snapshot`).
3. **Refcount-zero drain cardinality:** `InboundLobbyQueue::deliver()` loops after each refcount-zero discard, potentially consuming multiple entries in one native hook call. This does not meet the documented one-entry-per-call closed-queue behavior. See `multiplayer/mhnet/src/native_lobby.cpp` (`InboundLobbyQueue::deliver`).
4. **Concurrent close-flush accounting race:** `h_UdpClose` estimates flushed entries from separate queue-depth snapshots around `udp_close`; concurrent admission/delivery can make the delta inaccurate. Flush accounting must come from the synchronized queue operation itself. See `multiplayer/native/mhnet/mhnet_native.mm` (`h_UdpClose`).
5. **Queue lock hierarchy violation:** `push_if_udp_open`, `deliver`, `udp_open`, and `udp_close` hold the inbound queue mutex while calling Adapter methods that take Adapter state locks. This conflicts with the documented queue-leaf lock invariant and requires a safe ordering/design review. See `multiplayer/mhnet/include/mhnet/native_lobby.hpp` (queue lock invariant) and `multiplayer/mhnet/src/native_lobby.cpp`.
6. **Nested-open epoch semantics:** every successful `udp_open` increments `udp_epoch_`, including nested reference-count increments that do not begin a new logical UDP lifetime. Epoch advancement must match the zero-to-one and one-to-zero lifetime transitions. See `multiplayer/mhnet/src/native_lobby.cpp` (`InboundLobbyQueue::udp_open`).

## Remaining limitations

- No physical iOS receive-only run has been performed.
- Mutual hunter visibility is not established.
- Live PSP→native 0x6201/0x6202 handshake behavior remains future 4C.3D work.
- Unsupported lobby schemas remain rejected.
- Gameplay UDP 20001 remains consumed/dropped and PTP remains disabled.
- Physical server-loss, bind and socket-close behavior still requires device acceptance.

The [post-activation M1 correction](STAGE4C3C1A_UDP_LIFETIME_SYNC.md#post-activation-transport-failure-m1) handles terminal bridge failures and preserves consumed-result accounting. Its final pre-cleanup failure ordering is independently accepted in 1A. The formerly deferred L1/accounting corrections are now described in the [1B record](STAGE4C3C1B_RECEIVE_ACCOUNTING.md), pending independent 1C review.
