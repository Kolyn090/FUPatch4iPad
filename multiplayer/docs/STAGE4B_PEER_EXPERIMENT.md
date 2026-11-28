# Stage 4B.3 — reciprocal peer discovery and departure

## Current checkpoint and evidence boundary

**Stage 4B.3 COMPLETE within reciprocal control-plane peer discovery, game-facing peer enumeration, voluntary departure and cleanup.** The [completed manual evidence](#completed-external-stage-4b32-validation) below supersedes the original live-experiment gate. [Stage 4B.4.1 receive-only diagnostics](STAGE4B_PDP_EXPERIMENT.md) do not yet establish game-data reception.

Stage 4B.3.1 implemented and offline-tested the diagnostics. The audit, proposed procedure and authorization requirements below are preserved as the pre-experiment checkpoint; statements that Stage 4B.3.2 has not run refer to that historical proposal. The [completed Stage 4B.2 control-plane evidence](STAGE4B_PRO_EXPERIMENT.md#completed-control-plane-validation), including delayed same-process reconnection, remains unchanged. It did not verify an identified remote peer in a shared group.

CONFIRMED refers to inspected source; VERIFIED offline means deterministic execution, not live PPSSPP. The procedure below is PROPOSED. Installed PPSSPP1.20.4 runtime observations and pinned research revision454387f4a924164475cdc289d389fe8e4373039f are distinct evidence sources; no new installed-server source equivalence is assumed.

## Existing implementation audit

| Boundary | CONFIRMED behavior and consequence |
|---|---|
| PRO CONNECT | After the current CONNECT record is fully written, peer notifications carry local connection/join/generation tags. They may precede BSSID. |
| Provisional roster | Session admits those peers into its sole registry, hides provisional remote entries from public snapshots, then publishes the joined roster after matching BSSID and successful join outcome. The initial joined snapshot therefore includes earlier peers. |
| Later CONNECT | A newly admitted remote produces a generation-tagged SessionMembershipChange with an owned roster snapshot. Exact duplicates are idempotent. |
| DISCONNECT | The wire contains only IPv4. Session resolves an unambiguous nonlocal active entry, synchronizes simulated transports and publishes removal with copied retiring identity details. Unknown departures do not invent peers. |
| Stale state | Session rejects stale connection/join/generation observations before mutation. Socket reset discards old input and receipts; a fresh connection gets a new incarnation. These tags are local bookkeeping, not authenticated PRO wire fields. |
| Registry limits | At most four total identities including local; unique IPv4 and MAC/alias constraints; conflicts fail closed. Retiring identities cannot rejoin within that generation. Roster order is not a gameplay participant index. |
| Historical probe | Stage 4B.2 success required BSSID/backend membership, not a specified remote peer. Initial roster was complete; later event lines were MAC/state only. The current opt-in mode and full event/roster output close those diagnostic gaps. |

Evidence: [PRO event application](../mhnet/src/pro_control.cpp), [Session control/registry publication](../mhnet/src/session.cpp), [registry](../mhnet/src/registry.cpp), [socket lifetime](../mhnet/src/control_socket.cpp), [probe](../mhnet/tools/pro_probe.cpp). The pinned [server](../references/ppsspp/Core/HLE/proAdhocServer.cpp) is indexed in the [server analysis](../analysis/psp/SERVER.md); existing peer notifications before BSSID and IPv4-only departure agree with these contracts. No production networking-core defect or change was required.

## Probe options and acceptance rules

`--require-existing-group`, `--expect-peer-mac MAC`, and `--expect-peer-ip IPv4` form one opt-in mode: supply all three and a positive `--observe-ms`. Validation runs before socket creation, including raw Options callers. Expected MAC must be valid unicast and differ from local MAC. Expected IPv4 must be canonical numeric unicast, differ from the reserved local/source IPv4, and fit existing registry admission. It is peer metadata, not an additional socket destination. Destination remains exactly127.0.0.1; optional source remains exactly127.0.0.1/127.0.0.2. Omission preserves legacy control progression, exact transmitted records and immediate reconnect default.

1. Complete the current scan and find the exact configured eight-byte group. Exactly one distinct valid BSSID is required; duplicate identical observations are deduplicated by existing PRO control. Missing or conflicting observations fail **before CONNECT**, with no alternative selection or create fallback.
2. Log the observed BSSID and compare it with the joined BSSID. Scanning cannot make scan-to-CONNECT atomic: a group may disappear or change. Matching BSSID alone is never shared-membership proof.
3. Within `--timeout-ms` after join, require one **active nonlocal record** matching both expected MAC and IPv4. Nickname is reported as received, never used as identity proof. Two different records matching one field each do not qualify.
4. Scope eligibility to current owner connection/incarnation, Session health/control generation and active roster/entry generation. Pre-BSSID peers qualify through the joined snapshot; later peers qualify through subsequent current snapshots. Event history can record a transient addition/removal but cannot substitute for current-state proof.
5. Observe for the full positive `--observe-ms` after first active match, preserving existing heartbeat behavior. At the final snapshot the same expected identity must still be active. Loss/invalidation is reported separately from observed-once. A stale event, local entry, retired peer or prior cycle cannot satisfy this gate.
6. Print the initial complete active roster, bounded full updated identities/rosters on events, and final pre-departure roster. Each peer includes MAC, IPv4, escaped nickname, local classification, membership and generation; connection/incarnation and verification generation identify the observation context. Nonprintable nicknames already fail registry admission; quotes/backslashes are escaped. The roster cap, bounded nickname fields and existing finite pump/work budgets bound each observation.
7. On post-join verification failure, attempt bounded best-effort DISCONNECT while the connection remains usable and cancellation is not pending; then close/drain/reset regardless. Cancellation or an already invalidated socket prioritizes closure. Primary verification, departure and cleanup outcomes remain separate. A departure failure cannot replace the primary mismatch/timeout. Successful intentional leave does not erase the recorded final active observation or masquerade as unexpected removal.

`shared_membership_verified=true evidence=MHNet_only` proves only the probe's current control-plane roster predicate. Overall exit0 additionally requires normal departure, terminal outcomes and cleanup. It does not prove reciprocal PPSSPP visibility, authenticated identity, game synchronization, real PDP/PTP, Gathering Hall or gameplay. No new PRO parser, identity registry, network owner, wire framing, retry or gameplay-index assignment is introduced.

## Manual prerequisites — before separate authorization

- Reconfirm the owned installation/version at `/Applications/PPSSPPSDL.app`, process PPSSPPSDL, product ULUS10391 and actual listener. The previous verified listener was IPv4 TCP `*:27312`. **A wildcard listener is not loopback-only.** Client destination restrictions do not isolate the server. Independently verify that the current environment excludes unrelated clients; if isolation cannot be established, stop. This checkpoint changes no firewall, network interface or PPSSPP setting.
- Reconfirm the user's existing127.0.0.2 alias and that it remains usable. Confirm the PPSSPP control connection uses127.0.0.1 and the synthetic MAC is unique. No alias creation, sudo, automatic fallback or configuration change is part of the command.
- Reconfirm current group **MHP2Q023**, remote MAC **F8:3C:60:7E:1B:B7**, and remote IPv4 **127.0.0.1** belong to the identified owned PPSSPP peer. These are candidates from earlier observations, not current verified facts; group scan alone cannot associate a MAC with a group. Do not execute against stale or unowned expectations.
- Establish an independent PPSSPP-side observation method supported by the installed build. Manually confirm which existing log/server diagnostic or peer-list view exposes product/group, both MAC/IP identities and connect/disconnect events. Record the exact method and baseline before the probe. This guide does not assume a particular menu or logging feature exists. If the installed build cannot provide reciprocal evidence, stop and agree a separately authorized observation method; probe output is not a replacement.
- Capture the owned PPSSPP peer's baseline group/identity and absence of MHNet. Keep raw local logs/captures ignored and untracked. Obtain explicit Stage 4B.3.2 authorization for the identified participants, group, observation method and isolated environment before executing.

## Exact proposed command — not executed here

After all prerequisites and separate authorization, rebuild using the [existing build instructions](../mhnet/README.md#structure-and-build). Run outside the restricted environment, replacing candidate expectations only with independently reconfirmed values:

```sh
/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/build/mhnet/mhnet_pro_probe --execute \
  --server 127.0.0.1 --port 27312 --source-ip 127.0.0.2 \
  --mac 02:4D:48:00:00:01 --nickname MHNetProbe \
  --room-family Q --room-index 23 \
  --require-existing-group \
  --expect-peer-mac F8:3C:60:7E:1B:B7 --expect-peer-ip 127.0.0.1 \
  --timeout-ms 5000 --observe-ms 5000 --cleanup-ms 1000 --cycles 1
```

For socket-free configuration review, substitute `--dry-run` for `--execute`. No candidate group or remote identity is compiled into the client. One cycle avoids the known immediate-reconnect limitation; the previously tested1000ms two-cycle delay remains a configuration-specific policy, not a universal requirement.

## Expected evidence, aborts and removal procedure

Successful MHNet diagnostics should separately report TCP/local source, LOGIN local completion, responsiveness/SCAN_COMPLETE, exact scan group/BSSID, backend membership, expected remote observed/currently active, initial/updated/final roster context, `shared_membership_verified=true`, game synchronization unavailable, departure,4/4 terminal outcomes and one confirmed descriptor close. Source port, timestamps, roster arrival order and nickname are observations, not predetermined expected measurements.

Independently observe MHNet's distinct MAC/IP/name joining and leaving the same group from the PPSSPP/server side. Record whether each fact comes from MHNet, PPSSPP peer or server; server-only admission is not automatically reciprocal PPSSPP-client discovery. Keep the PPSSPP peer's application/game state observation separate from control registration. No game messages may be sent by this probe.

| Failure | Required interpretation / action |
|---|---|
| Invalid options/source bind/connect | Stop; retain actual status/errno and descriptor result. No fallback or retries. |
| Group missing/ambiguous/invalid | CONNECT must not be sent. Reconfirm group ownership and current scan; do not auto-create or choose another. |
| Joined BSSID differs | Fail closed; retain scan/join observations and best-effort departure result. |
| Missing/mismatched peer or deadline | Nonzero result, no shared success. Record observed identities and separate departure/cleanup. |
| Expected peer seen then removed | Report transient loss and require inactive final observation to fail; historical discovery alone cannot pass. |
| Cancellation/EOF/reset | Do not infer remote registration removal from local close. Require terminal and fd cleanup evidence; unresolved cleanup is a failure. |
| MHNet matches but reciprocal evidence absent | Local diagnostic predicate may pass; Stage 4B.3.2 shared-peer acceptance is still incomplete. |

A separately authorized removal subcase should first establish the expected peer, then use only an approved installed-version action to make that owned PPSSPP peer leave during a bounded observation window. Do not guess UI controls or alter unrelated clients. Expect removal identity details, updated roster without that peer, observed-once=true/current-active=false/shared=false, best-effort MHNet departure and confirmed local closure. Independently observe removal/cleanup on PPSSPP/server; delayed remote cleanup remains possible. Reconfirm clean membership before any further authorized attempt; no automatic reconnect loop.

The data plane remains disabled. No PDP/PTP, application lobby records, quest/gameplay messages, native hook or GUI is implemented or exercised by this procedure.

## Offline verification

See the [Stage 4B.3.1 test record](TEST_SPECIFICATION.md#stage-4b31-shared-peer-diagnostic-coverage) for final counts and separate normal/sanitizer/real-socket outcomes. Scripted results do not establish runtime peer discovery. Stage 4B.3.1 stops at implementation and verification; no Stage 4B.3.2 execution is authorized by this guide.

## Completed external Stage 4B.3.2 validation

**VERIFIED externally, user-reported manual macOS execution. Stage 4B.3 is COMPLETE within reciprocal control-plane discovery, game-facing peer enumeration, voluntary departure and cleanup.** Wi-Fi was disabled. The final manual regression run passed all13 CTest suites, including actual TCP loopback, in0.99 seconds. That normal-build result is separate from earlier restricted-environment ASan/UBSan runs that skipped real loopback.

| Configuration | Supplied observation |
|---|---|
| Installation/server | PPSSPP1.20.4;127.0.0.1:27312 |
| Product/group | ULUS10391; existingMHP2Q023 |
| PPSSPP identity | PPSSPP; F8:3C:60:7E:1B:B7;127.0.0.1 |
| MHNet identity | MHNetProbe;02:4D:48:00:00:01; source127.0.0.2; effective TCP port60245 |
| Connection attempt / connected |4428771559ms /4428771560ms, MHNet monotonic clock |
| SCAN complete / CONNECT queued |4428771573ms /4428771573ms |
| Exact existing group / scanned BSSID | Found; F8:3C:60:7E:1B:B7 |
| Backend joined |4428771584ms |
| Initial / final active roster | Two entries each; exact local and expected nonlocal identities |
| Lifetime context | Generation, connection, incarnation and verification generation all1 |
| Heartbeat / final observation | Two transmissions;4428776593ms; observation duration5009ms |
| Peer condition | Active at final observation; no expected-peer removal reported |
| Verification/departure | shared_membership_verified=1; verification_status=ok; departure_attempted=1; departure_status=ok |
| Terminal/cleanup |4/4; opened/close calls/confirmed closes1/1/1; cleanup_complete=1 |
| Final status |ok, errno0; game synchronization unavailable; data plane disabled |

Independent installed-PPSSPP observations established reciprocal discovery and **game-facing peer enumeration**, not character visibility. Before the run, `sceNetAdhocctlGetPeerList` repeatedly showed `PeerList [Active: 0]`. During the run, log labels `sceNetAdhoc.cpp:5947` repeatedly showed `PeerList [Active: 1]`; `sceNetAdhoc.cpp:5983` repeatedly showed `Peer [02:4d:48:00:00:01][127.0.0.2][MHNetProbe]`. These are supplied installed-build log locations, not pinned-revision line citations.

Voluntary MHNet departure was independently observed:

```text
11:06:833 — AdhocServer: MHNetProbe (MAC: 02:4d:48:00:00:01 - IP: 127.0.0.2) left ULUS10391 group MHP2Q023.
11:06:843 — AdhocServer: MHNetProbe stopped playing ULUS10391.
11:06:843 — FriendFinder: OPCODE_DISCONNECT.
11:06:843 — Removing Friend Peer 02:4d:48:00:00:01 [127.0.0.2].
```

Subsequent12:21:808 through12:22:041 observations repeatedly showed `PeerList [Active: 0]`; MHFU continued peer-list polling and PDP send calls. **Do not synchronize or combine these PPSSPP log timestamps with MHNet's monotonic timestamps.** No remote cleanup latency is derived from them.

The user obtained logging by launching the installed application from Terminal, with SCENET set to Debug:

```sh
/Applications/PPSSPPSDL.app/Contents/MacOS/PPSSPPSDL 2>&1 | tee "$HOME/Desktop/ppsspp-debug.txt"
```

This records an already performed manual procedure, not an instruction for Codex to launch the application. Raw logs remain local research assets. Unexpected remote disconnect, arbitrary reconnection behavior, real game-data delivery, native integration, character visibility and gameplay remain **UNVERIFIED**. The immediate-reconnect limitation and its unresolved cause are preserved. The next [receive-only PDP checkpoint](STAGE4B_PDP_EXPERIMENT.md) does not inherit authorization for live packet capture.
