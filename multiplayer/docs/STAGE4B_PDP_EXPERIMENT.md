# Stage 4B.4.1 — receive-only PDP diagnostics

## Current scope and evidence

**Later stage:** the active (transmitting) hall diagnostic is a separate mode documented in [STAGE4B_HALL_DIAGNOSTIC.md](STAGE4B_HALL_DIAGNOSTIC.md). This receive-only mode is unchanged by it.

**Current checkpoint: Stage 4B.4.1 manual macOS validation and [Stage 4B.4.2 actual capture](#completed-stage-4b42-manual-capture) are complete.** The capture received 16 complete PSP lobby datagrams from the expected PPSSPP peer. Their schemas are analysed in [Stage 4B.4.3](STAGE4B_LOBBY_SCHEMAS.md). The paragraph below and the setup sections are preserved as the pre-capture checkpoint.

**Historical pre-capture checkpoint: Stage 4B.4.1 implements offline-tested receive-only diagnostics. Stage 4B.4.2 actual PPSSPP packet capture requires separate authorization and has not run.** [Stage 4B.3](STAGE4B_PEER_EXPERIMENT.md#completed-external-stage-4b32-validation) externally verified reciprocal control-plane discovery, game-facing enumeration and voluntary departure. It did not capture game datagrams or establish character visibility/gameplay.

CONFIRMED below means inspected pinned source. VERIFIED offline means scripted or explicitly identified local-fixture execution. Actual installed PPSSPP1.20.4 settings/UDP endpoints remain separate facts to verify manually. All capture policy is PROPOSED MHNet diagnostic behavior, not original-game semantics.

## Verified source prerequisites

| Pinned source | CONFIRMED contract |
|---|---|
| [AdhocTransportP2P.cpp, PdpSendTo/PdpTakeDatagram,79–113](../references/ppsspp/Core/HLE/AdhocTransportP2P.cpp#L79-L113) | Direct `sendto` passes the supplied payload unchanged; `recvfrom` preserves one datagram, resolves source IPv4 and subtracts portOffset from the physical source port. No extra direct-PDP transport envelope. |
| [PdpCreate,369–453](../references/ppsspp/Core/HLE/AdhocTransportP2P.cpp#L369-L453) | IPv4 UDP socket; physical bind port derives from logical port+local offset, with wrap/special-case behavior outside this checkpoint. Binding normally uses ANY; the local-server path selects a local address. Source endpoint comes from that UDP socket/routing, not the TCP source port. The upstream zero-byte send workaround is not copied into MHNet. |
| [sceNetAdhoc.cpp,2247–2269](../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L2247-L2269) | Unicast resolves MAC to peer IPv4 and peer port offset; destination is logical dport+resolved offset. |
| [Broadcast,2332–2399](../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L2332-L2399) and [blocking fan-out,1100–1130](../references/ppsspp/Core/HLE/sceNetAdhoc.cpp#L1100-L1130) | Broadcast MAC enumerates eligible peers and sends the same payload individually to each peer's IPv4 and mapped destination port. It does not require IP broadcast reception. |

Pinned revision454387f4a924164475cdc289d389fe8e4373039f is not assumed identical to installed1.20.4. The existing [direct transport contract](TRANSPORT_ADAPTATION.md) supports offset0 only. This diagnostic requires the operator to explicitly confirm `--pdp-port-offset 0`; nonzero offsets are rejected, not inferred or normalized. Thus the selected lobby destination would be127.0.0.2:10000 **only after current settings/routing are verified**. Source physical port is independently recorded and equals source logical port only under the confirmed zero-offset profile; it is not assumed to be10000 or60245.

Two address-specific UDP binds127.0.0.1:PORT and127.0.0.2:PORT can coexist; the separately identified synthetic fixture tests this with an ephemeral port where permitted. An existing wildcard bind may conflict. MHNet enables neither reuse option nor bind fallback: EADDRINUSE is a failure requiring investigation. TCP and UDP port namespaces are distinct. No PPSSPP setting, interface or firewall is changed here.

Actual MHFU API logs show repeated `sceNetAdhocPdpSend(1, ff:ff:ff:ff:ff:ff, 10000, ..., length, 0, 0)` calls with lengths24,74 and186. These are **API send lengths**, not captured datagrams, transport-success proof or decoded message types. They motivate capture without fixing any received size/content expectation.

## Selected architecture and ownership

The [PdpCapture owner](../mhnet/tools/pdp_capture.hpp) is tool-only, alongside the existing TCP owner. Reusing simulated `PdpTransport` as a real socket backend would bypass its simulated-resource contract and open Session data paths prematurely. Instead, this small single-thread POSIX receiver borrows only copied Session/roster observations and reuses `resolve_transport_ipv4`; it owns no second authoritative registry. ControlSocket, Session, simulated PDP/PTP and their fail-closed native/application data plane are unchanged.

A narrow read-only [lobby layout inspector](../mhnet/include/mhnet/lobby_codec.hpp) reuses the existing allowlisted header/length/sentinel checks and walks complete record boundaries after the sequence prefix. It does **not** validate embedded identities, full body grammar, sequence meaning or game semantics, translate messages, or permit forwarding. Unknown schemas stay unsupported/unknown; structural success is not application compatibility.

The UDP syscall seam has open/configure/bind/getsockname/receive/close only: no send/connect/reply operation. Sockets are nonblocking and close-on-exec. Driver opens127.0.0.2 at the confirmed physical lobby port after successful existing-group scan but **before transmitting CONNECT**, eliminating a late-bind window. The receiver polls at bounded work per existing control-loop tick; waits remain cancellation-aware and bounded by20ms. It has no worker, PTP or native delivery.

Before backend membership, packets may be captured but never accepted. At first membership and every copied active-roster change, queued packets are conservatively classified at the membership boundary until EAGAIN establishes an empty queue. This prevents queued pre-membership/previous-roster packets from being promoted merely because control state advanced first. It may discard genuine early member packets; they remain distinguishable raw observations within limits. No old raw capture is later reclassified. UDP delivery/kernel queue retention is not lossless; neither this bounded sampler nor its counters prove that every sent packet was observed.

Acceptance requires a connected current control incarnation/connection, matching healthy backend membership/control/roster generation, one nonlocal active source-IP match with current entry generation, a valid source endpoint, complete capture and lobby-size bounds. Removed identities are reported separately, unknown/ambiguous/stale/local sources do not pass. Header inspection success is not required to retain a member datagram: malformed/unknown payloads remain exact raw diagnostics. A PRO roster is not cryptographic source authentication.

Control failure, generation/incarnation invalidation, cancellation, departure or a capture limit closes the UDP resource. Only one UDP lifetime/cycle is permitted per diagnostic command. All close calls are counted; an ambiguous close is not retried and cleanup fails rather than claiming confirmation. UDP has no wire generation tag: sufficiently delayed traffic from a previous external session using the same IP cannot be authenticated away by local bookkeeping. No real data is queued into Session or delivered to either game.

## Opt-in, limits and output

Use existing shared-peer options plus:

- `--pdp-receive`: explicit UDP receive opt-in; omitted leaves UDP unopened.
- `--pdp-port-offset 0`: mandatory manual zero-offset confirmation; unsupported offsets reject before any socket.
- `--pdp-max-packets 16`:1..256 captured observations, including rejected/early packets.
- `--pdp-max-bytes 65536`:1..1048576 retained raw bytes, excluding bounded diagnostic metadata/hex expansion.
- `--pdp-capture-ms 2000`:100..30000ms from bind, no greater than `--observe-ms`.

Source must explicitly be127.0.0.2, destination control remains exactly127.0.0.1, and shared verification plus one cycle is mandatory. All options/raw configurations are validated before sockets; dry-run opens none. Count, byte or time exhaustion stops and closes capture without automatic retry. Overall diagnostic success additionally requires at least one complete size-bounded current-member datagram, normal shared-peer acceptance, departure and cleanup. Zero accepted packets fails even if control joining worked; this does not identify the cause of missing traffic.

A packet line contains monotonic receive timestamp, packet number, actual datagram length when known, received/captured byte counts, complete/OS-truncated/oversized flags, source IPv4/physical and logical ports, destination endpoint/port, membership generation, UDP socket incarnation, control connection/incarnation, membership-boundary flag, resolution/remote MAC, exact `raw_hex`, and inspection status/offset/record count. Example **field shape only**, not an observed packet:

```text
[<monotonic-ms>] pdp packet=<n> datagram_length=<n|unknown> received_prefix=<n> captured_bytes=<n> raw_complete=<0|1> os_truncated=<0|1> oversized_lobby=<0|1> source=<IPv4>:<port> logical_source=<port> destination=127.0.0.2:10000 logical_destination=10000 port_offset=0 generation=<g> socket_incarnation=<i> connection=<c> control_incarnation=<i> accepted=<0|1> resolution=<status> membership_boundary=<0|1> remote_mac=<hex|unresolved> raw_hex=<exact retained bytes> inspection=<status> application_semantics=unverified native_delivery=disabled
```

Raw bytes are retained/output independently of inspection. The fixed IPv4 receive buffer holds up to65507 payload bytes. MSG_TRUNC/MSG_CTRUNC marks incomplete input and unknown full length; it is never inspected as complete. Payloads exceeding the8192-byte lobby ceiling are retained within budget but rejected as oversized. If the remaining byte budget is smaller than the received datagram, only its explicit incomplete prefix is logged and capture stops. `raw_hex` then represents that prefix, not a claimed complete original datagram. No reply is generated. The OS itself may generate network error traffic; absence of a UDP send API is not a claim about every kernel packet.

## Separate manual Stage 4B.4.2 setup and command

Do not execute until separately authorized. Reconfirm owned PPSSPP1.20.4, ULUS10391/MHP2Q023, peer MAC/IP, existing127.0.0.2 alias, independent SCENET logs and server isolation from unrelated clients. A wildcard TCP listener is not isolated merely because MHNet connects through loopback. Prior Wi-Fi-disabled validation does not establish current isolation. No interface/firewall/PPSSPP changes are authorized by this guide.

Manually inspect installed settings and owned process UDP endpoints before deciding the physical port. Record zero port offset, legacy direct transport, relay/ENet/UPnP/NAT behavior and actual source/bind/destination routing; do not assume a menu label or setting exists in this build. Read-only `lsof -nP -a -p <verified-PPSSPPSDL-pid> -iUDP` can establish owned binds but does not by itself prove the destination or all transport settings. If zero-offset/direct mode or the10000 destination cannot be established, stop. A wildcard conflicting UDP bind or unexpected peer address requires investigation, not reuse/fallback or an automatic PPSSPP setting change.

After the prerequisites, use the existing build instructions and this proposed command; the peer/group values must be reconfirmed:

```sh
/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/build/mhnet/mhnet_pro_probe --execute \
  --server 127.0.0.1 --port 27312 --source-ip 127.0.0.2 \
  --mac 02:4D:48:00:00:01 --nickname MHNetProbe \
  --room-family Q --room-index 23 --require-existing-group \
  --expect-peer-mac F8:3C:60:7E:1B:B7 --expect-peer-ip 127.0.0.1 \
  --timeout-ms 5000 --observe-ms 5000 --cleanup-ms 1000 --cycles 1 \
  --pdp-receive --pdp-port-offset 0 \
  --pdp-max-packets 16 --pdp-max-bytes 65536 --pdp-capture-ms 5000
```

Replace `--execute` with `--dry-run` for socket-free review. Preserve stdout/raw captures locally and untracked; no proprietary asset upload is needed. Exact received sizes/content/timing are observations to collect, not expected values derived from API lengths. Keep PPSSPP and MHNet clock domains separate.

## Acceptance, failures and next gate

Require exact existing-group/current-peer control verification, successful exclusive UDP bind and effective endpoint check, at least one complete current-member datagram with raw payload/source metadata, bounded capture, confirmed UDP/TCP closure and every terminal outcome. Correlate independent PPSSPP-side evidence without claiming synchronized clocks. A structurally unsupported payload is useful capture evidence, not permission to invent its schema.

Abort on invalid options/bind conflict/source mismatch, control failure, membership invalidation, uncertain close or unreconciled terminal/resource counts. Unknown/removed/pre-membership/boundary packets are separately logged, never promoted. Truncated/budget-clipped/oversized packets cannot prove complete supported lobby delivery. No packets may mean wrong ports/routing/settings, early-boundary discard, limits, timing or game behavior; no automatic retry/fallback is performed.

Stage 4B.4.1 stops after [offline verification](TEST_SPECIFICATION.md#stage-4b41-receive-only-pdp-coverage). Actual capture, outbound PDP, real PTP, native hooks/GUI, application delivery, character visibility and gameplay remain outside this checkpoint.

## Changed files for review

The working tree retains the accepted, uncommitted Stage 4B.3.1 changes. The current closure/receive-only work updates the following implementation boundaries and documentation; it does not change production patch code or research assets.

| Area | Files |
|---|---|
| Diagnostic receiver | [pdp_capture.hpp](../mhnet/tools/pdp_capture.hpp), [pdp_capture.cpp](../mhnet/tools/pdp_capture.cpp) |
| Probe opt-in/lifecycle | [pro_probe.hpp](../mhnet/tools/pro_probe.hpp), [pro_probe.cpp](../mhnet/tools/pro_probe.cpp) |
| Pure structural inspection | [lobby_codec.hpp](../mhnet/include/mhnet/lobby_codec.hpp), [lobby_codec.cpp](../mhnet/src/lobby_codec.cpp) |
| Deterministic/local-fixture tests | [pdp_capture_fixture.hpp](../mhnet/tests/pdp_capture_fixture.hpp), [pdp_capture_tests.cpp](../mhnet/tests/pdp_capture_tests.cpp), [pdp_capture_loopback_tests.cpp](../mhnet/tests/pdp_capture_loopback_tests.cpp), [pro_probe_tests.cpp](../mhnet/tests/pro_probe_tests.cpp) |
| Build registration | [CMakeLists.txt](../mhnet/CMakeLists.txt) |
| Evidence and experiment guides | [Peer closure](STAGE4B_PEER_EXPERIMENT.md), this PDP guide, [historical control I/O](STAGE4B_CONTROL_IO.md), [PRO experiment](STAGE4B_PRO_EXPERIMENT.md) |
| Planning and contracts | [Readiness](STAGE4B_READINESS.md), [roadmap](ROADMAP.md), [implementation plan](IMPLEMENTATION_PLAN.md), [compatibility](COMPATIBILITY_MATRIX.md), [tests](TEST_SPECIFICATION.md), [architecture](MHNET_ARCHITECTURE.md), [interface](MHNET_INTERFACE.md), [transport adaptation](TRANSPORT_ADAPTATION.md) |
| Index/build documentation | [Multiplayer README](../README.md), [MHNet README](../mhnet/README.md) |

## Completed Stage 4B.4.1 manual macOS validation

**VERIFIED, user-reported normal macOS build outside the sandbox:** all 15 CTest entries (13 suite executables) passed in 1.12 seconds, including the actual `mhnet.control_socket_loopback` TCP and `mhnet.pdp_capture_loopback` UDP entries. The EPERM skips in `multiplayer/local/build/pdp-ctest.log` and `pdp-sanitize-ctest.log` come from the restricted sandbox, not this run. The sanitizer runs still never exercised real sockets. No executable code has changed since that run.

## Completed Stage 4B.4.2 manual capture

**VERIFIED externally (user-executed manual run) and re-verified offline against the original logs** `~/Desktop/mhnet-pdp-capture.txt` and `~/Desktop/ppsspp-pdp-debug.txt`. Both match the source SHA-256 values pinned in the ignored corpus. Full verification table: [Stage 4B.4.3 report](STAGE4B_LOBBY_SCHEMAS.md#stage-4b42-capture-verification).

| Item | Result |
|---|---|
| Server / product / group | Owned PPSSPP 1.20.4 (version user-reported), 127.0.0.1:27312, ULUS10391, existing MHP2Q023 |
| Transport | PPSSPP log: custom server without relay, `AdhocDataMode::P2P`; port offset 0 |
| UDP endpoints | PPSSPP 127.0.0.1:10000 → MHNet 127.0.0.2:10000 (bound before CONNECT) |
| First datagram | 106 ms after backend join (MHNet monotonic clock) |
| Capture | 16 packets, all complete, current-member and accepted; 1880 captured bytes; zero rejected, incomplete, OS-truncated or oversized |
| Content | 8 × 0x6101 (186 B), 4 × 0x6402 (74 B), 4 × 0x6003 (24 B). Inspector: 0x6003 `ok`; 0x6101/0x6402 `unsupported_schema`, as expected |
| Identity | Every packet resolved to the expected remote MAC f8:3c:60:7e:1b:b7 |
| Closure | UDP 1 opened / 1 close call / 1 confirmed; TCP 1/1/1; 4/4 terminal outcomes; status OK, errno 0; departure confirmed by the PPSSPP server log |
| Stop reason | Configured 16-packet budget (`capture_budget`). PPSSPP logged 52 broadcast sends during the session, and the first 16 match the captured length order |

Raw logs and the extracted corpus stay local and ignored (`multiplayer/local/stage4b43/corpus/`, produced by [`multiplayer/tools/extract_pdp_corpus.py`](../tools/extract_pdp_corpus.py)). This establishes **receive-only** delivery of real PSP lobby datagrams to a standalone process. It does not establish outbound PDP, translation, native delivery, character visibility or gameplay. The 1000 ms reconnect delay remains an observed workaround, not a protocol requirement.
