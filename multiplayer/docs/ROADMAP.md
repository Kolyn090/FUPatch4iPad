# Research roadmap

All steps below are **INFERRED** proposed work. This documentation task implements none of them.

This original roadmap and the Stage 2 experiment design are retained as history. Stage 2 completed the selected direct-P2P source closure; Stage 3A subsequently completed focused static native discovery. Updated status and remaining gates follow in [Stage 3A outcome and next gate](#stage-3a-outcome-and-next-gate).

1. Complete the pinned source closure with approval. Start with AdhocTransport.h, the external adhocctl/postoffice headers and their implementation/build dependencies. Establish relay wire format, actual peer socket framing, port mapping and revision provenance. [Dependency list](../analysis/ios/INVESTIGATION_TARGETS.md#missing-source-dependencies).
2. Record a reproducible two-PPSSPP MHFU baseline on a controlled network. Save build/configuration, game product/revision/language, server implementation and selected transport. Correlate API events and byte captures from login through room/quest/departure.
3. Observe the native game independently. Establish Game Center authentication and capture actual error details and game-facing buffer/callback boundaries. Preserve source timing and object lifetimes. [Native targets](../analysis/ios/INVESTIGATION_TARGETS.md#native-and-psp-tracing-targets).
4. Compare the actual game-message schemas and session rules. Document which messages map byte for byte and which require translation. A mismatch in simulation/quest authority could require a substantially different approach.
5. Only after these contracts are known, prototype a separate research client for login/scan/join, then peer Matching, then a minimal gameplay exchange. Verify each stage separately before integrating with native code.
6. Test native/PPSSPP interoperability through full session lifecycle, including rejoin, timeout, NAT/shared-IP cases, packet loss, host departure, language/revision variants and UI-thread safety. Record observed outcomes before promoting findings to VERIFIED.

The gating uncertainties are [packet outer framing](../analysis/protocol/TRANSPORT.md), [native ABI](../analysis/ios/INTEGRATION_BOUNDARY.md) and [game payload compatibility](PROTOCOL_COMPARISON.md). No server availability claim or interoperability success is established by the present source study.

## Stage 2 minimum viable local experiment design

**INFERRED.** This is a test design only. Use a private local PRO server and two devices on the same Wi-Fi with client isolation disabled and distinct IPv4 addresses. Record the server build, PPSSPP pin, OS, configuration, emulator speed/pause state and capture location. Explicitly set P2P mode, control UDP/ENet off, UPnP off and portOffset=0 on both peers. Use no public service. The [direct transport specification](../analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification) supplies the source evidence for routing and byte formats.

A controlled PSP test program must expose its received bytes and be able to send a chosen nonce response. It should set the canonical MHFU code ULUS10391 and use a private group MHTEST01 (eight ASCII bytes). Example virtual MACs 02:4D:48:00:00:01 and 02:4D:48:00:00:02 differ in their last five bytes; nicknames are nonempty and bounded. Those test values are proposals, not observed MHFU constants. Run actual MHFU separately for passive API and gameplay traces. Do not interpret arbitrary diagnostic payload injection into the game as a supported protocol exchange.

### Control phase

| Step | Expected trace | Success and failure interpretation |
|---|---|---|
| Start controlled peer | PPSSPP connects to local TCP 27312 and creates MHTEST01 under ULUS10391 | Verify server's group record and PPSSPP control state, not just its room UI |
| Test client login | 144-byte LOGIN: 01,MAC[6],zero-padded nickname[128],ASCII ULUS10391[9] | LOGIN_SENT only; EOF/error means failed registration. No server ACK is expected |
| Scan | Client sends 04; server returns zero or more 15-byte opcode-04 records, then 05 | Complete record parsing plus COMPLETE establishes responsive control path. Missing test group is a separate discovery/configuration failure |
| Join | Client sends 02 followed by ASCII MHTEST01; peers receive 139-byte CONNECT; joiner receives 7-byte BSSID last | Match both identities, IPs and the group BSSID. Timeout is failure, silence after login is insufficient |
| Maintain | Send 00 about every two seconds, update registry on CONNECT/DISCONNECT | Test at least 30 seconds as a chosen experiment duration. Pause/emulation timing must be logged separately from wall heartbeat |
| Leave/rejoin | Client sends 03; other peer receives opcode 03 plus IPv4. Join again through a fresh operation generation | No self leave ACK. Confirm other peer removal; late join records must not restore cancelled local state |

**CONFIRMED.** Control layouts and ordering derive from the imported server; login acknowledgement absence is now also confirmed in the external client. The no-input server timeout is 15 seconds, with a 30-second absolute pre-login deadline. [Server source](../references/ppsspp/Core/HLE/proAdhocServer.cpp#L1239-L1253), [control packet definitions](../references/ppsspp/ext/aemu_postoffice/adhocctl/packets_v1.h#L24-L111), [session constructor](../references/ppsspp/ext/aemu_postoffice/adhocctl/client/adhocctl.c#L132-L175).

### Peer phase

**INFERRED.** After both peers are visible in the PSP peer list, open PDP logical port 30000 on the controlled program and isolated client. Send an agreed binary test record containing a test tag, sequence, nonce and length; use explicit byte order documented by the test program. Expect exactly those bytes as the UDP payload and an independent response containing the nonce. These are test-program bytes, not MHFU gameplay messages. A returned PdpSend success or Matching DATA_ACK is insufficient. Bidirectional peer logs and packet capture must match. Wait on peer-list visibility and socket readiness rather than a guessed fixed sleep.

Optionally exercise PTP on agreed port 30001 using a listener and connector. Expect a normal TCP connection followed by unframed stream bytes; the test record must handle split/coalesced reads and partial writes. Separately test Matching on port 30002 with chosen HELLO/JOIN/ACCEPT option bytes, PING and BULK. Respect control membership and Matching role state. These stages test different services; none implies actual MHFU gameplay compatibility.

```mermaid
sequenceDiagram
    participant T as Proposed isolated client
    participant S as Local PRO server
    participant P as PPSSPP controlled PSP program
    P->>S: LOGIN and CONNECT MHTEST01
    T->>S: LOGIN ULUS10391
    Note over T,S: No LOGIN acknowledgement
    T->>S: SCAN
    S-->>T: Group records and SCAN_COMPLETE
    T->>S: CONNECT MHTEST01
    S-->>P: New test peer
    S-->>T: Existing peer then BSSID
    P->>P: Wait for peer visible and data socket ready
    T->>P: Raw UDP diagnostic nonce
    P-->>T: Independent nonce echo
    Note over T,P: Optional PTP and Matching phases run separately
    T->>S: DISCONNECT
    S-->>P: Peer IPv4 departed
```

### Diagnostics and acceptance levels

**INFERRED.** Log wall monotonic timestamp, emulated timestamp where available, operation/context generation, thread, logical and actual endpoints, virtual MAC, socket handle, packet opcode/size/hex, parser bytes queued, partial write/read counts, errno/PSP status and reason for every transition/drop. Save the exact configurations and capture hashes. Choose and record per-stage diagnostic deadlines; they are experiment policy, not extra wire fields.

Control compatibility passes only with completed scan/join and correct peer notification/departure. Peer transport compatibility passes only with bidirectional independently observed data and correct source addressing, plus loss/duplicate/size handling appropriate to the selected service. Gameplay compatibility requires a later native/PSP MHFU session with correct game semantics. It cannot pass through this generic test program.

Failures must remain localized: transport refusal/permission/bind or unknown-source drops; login rejection; product/group mismatch; malformed/partial framing; timing/cancel race; data callback/ownership mismatch; or application protocol disagreement. An empty scan can be valid, UDP loss is not proof of format mismatch, and a TCP connection is not proof of gameplay compatibility. Test fragmentation, EOF mid-record, duplicate operation, short receive buffer, missing peer, cancellation and retry with fresh generation. No results in this section are VERIFIED.

## Stage 3A outcome and next gate

**CONFIRMED static progress.** The hash-matched common baseline exposes game-facing port/buffer/error facades, a GameCenterSupport layer over GKMatch, a four-byte native envelope and separate Lobi UI/social integration. See the [native function catalog](../analysis/ios/FUNCTIONS.md), [data paths](../analysis/ios/NETWORKING.md) and [GameKit lifecycle](../analysis/ios/GAMEKIT.md). All six supplied historical crash sites were independently checked. The binary stayed unchanged and local; no dependency, adapter or live experiment was added.

**INFERRED next gate: Stage 3B.** Resolve the actual caller ABI and opaque game-message schemas first, then numeric room/group/player mapping and virtual connection states. Complete only the matchmaking state-machine cases and callback ownership needed for those boundaries. Exact priorities and VAs are in [INVESTIGATION_TARGETS.md](../analysis/ios/INVESTIGATION_TARGETS.md#stage-3b-priorities-after-static-discovery).

Before implementation, compare native payload/state evidence with actual PSP MHFU behavior and specify differences in framing, identity, partial reads, queue/drop behavior and completion statuses. Later runtime work would need separate authorization and reproducible authentication/error/thread diagnostics. The existing Stage 2 local control/transport experiment remains a design; no control, peer-data or gameplay compatibility gate has passed. Native/PSP gameplay equivalence and the cause of the production communication error remain UNKNOWN.

## Stage 3B outcome and remaining gates

Focused native static recovery is documented in the [ABI](../analysis/ios/NATIVE_ABI.md), [serialization](../analysis/ios/SERIALIZATION.md), [identity/rooms](../analysis/ios/IDENTITY_AND_ROOMS.md), [connections](../analysis/ios/VIRTUAL_CONNECTIONS.md) and [state-machine](../analysis/ios/STATE_MACHINE.md) reports. The [integration matrix](../analysis/ios/CLIENT_INTERFACE.md#stage-3b-native-integration-contract) defines a conditional native coverage set without implementing it.

Next evidence should compare actual PSP MHFU ports, framing, lobby identifiers/options, peer roles and payload bodies against these native structures. Complete only the additional native handlers/quest schema needed for that comparison. Separately authorized runtime work must confirm caller contracts, identity lengths, error/status progression and callback ownership before selecting hooks or promoting a signature to VERIFIED. The existing transport experiment design remains unexecuted, and neither service availability nor gameplay compatibility is established.
