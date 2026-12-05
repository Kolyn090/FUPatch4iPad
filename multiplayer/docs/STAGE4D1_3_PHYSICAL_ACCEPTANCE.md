# Stage4D.1.3 physical acceptance

**PASS for sustained two-hunter quest membership with iPad poster and PSP member.**
Operator confirms approximately five minutes without dissolution. Runtime independently matches
`4D.1.3-quest-membership-heartbeat-1`, PID37835. This closes the previously observed sustained
membership failure for this tested configuration; reverse host role, cancellation/rejoin and
quest departure are not newly accepted by this session.

## Evidence and independent reconciliation

Native original: `/Users/kolynlin/Downloads/mhnet-native-20261205T000509Z-37835.log`.
Matching PPSSPP console: `multiplayer/local/stage4d1/ppsspp-mhnet-quest-heartbeat-20261204-190420.txt`.
Native copy and exact sizes/SHA-256 for both originals are recorded under
`local/stage4d1/heartbeat-correction/physical-acceptance/` (`evidence.json`). No new tooling,
regression, acquisition, debugger, production edit or experiment was used for this review.

| Native final observation (lines7055–7064) | Reconciliation |
|---|---|
| Outbound queue10817 pushed,10816 popped,1 flushed,0 depth | 10817=10816+1; no queue overflow |
| Dequeued10816,translated1517,rejected9299 | 10816=1517+9299 |
| Submitted1516,eligibility-suppressed1 | 1517=1516+1; mode/routing/expiry suppression0 |
| Socket attempts1516,success1516 | would-block/EINTR/destination/short/terminal errors0 |
| Operations1516 parents/destinations/committed/success | pending/in-flight/failed0; one destination per submission |
| Incoming bridge1525,enqueued1525,delivered1525 | Owner receive rejection0; truncation/stale/ref-zero/closed-flush0 |
| Presence142 refreshes,14 retentions,0 expirations | Final presence line7034; no compatibility-presence expiry |

Incoming bridge/enqueue counters refer to the owner's returned lobby records, not an independently
enumerated count of every raw socket datagram or every lower-level rejection. Empty receive
polls8810 are not lost packets. Activation discarded7 raw datagrams; these are explicitly outside
normal delivery. Do not merge activation discards with the native outbound/PSP inbound difference.

PPSSPP independently records **1515 receives from192.168.1.181:10000**:703×186 bytes,
437×74,360×24,5×218,4×206,2×119, and one each59/216/35/34. This is one below native socket
success1516. No packet capture/fidelity permits identification of the missing observation or its
cause; socket success does not guarantee remote receipt. No unsupported zero-loss claim is made.

## Heartbeat, clocks and duration

There are **25 sampled outgoing6001 translations**, each status0/native34→PSP24, first native
timestamp1996981478.084 (line1226), last1997225732.363 (line6983):244.254 seconds apart.
There are no sampled outgoing6002 records; iPad is the host, so its member sends6002 incoming.
The console's360 received24-byte datagrams include multiple header-only families and cannot
individually be labeled6001. Neither log exposes incoming nested packet IDs sufficiently to
count individual6002 acknowledgments.

The single aggregate eligibility suppression cannot be attributed to a particular sampled ID.
Consequently at least24 of the25 distinct sampled successful6001 datagrams passed policy and,
given final operation settlement and zero send errors, completed socket sends. The logs do not
identify which individual sample, if any, was the suppressed one. They do not establish25 unique
heartbeat cycles: retries are separate records. Their outer broadcast flag is not proof of an
inner broadcast recipient. No individual translation is presented as its own transmission receipt.

Clock reconciliation uses relative intervals and distinctive roster sizes, not equal clock origins:
native6605 samples1996964478.906/1996964745.527 are266.621 ms apart; PSP218-byte receives
06:12.891/06:13.158 are267 ms apart. Their relative alignment differs by less than1 ms, but size
and timing do not prove unique payload identity. Native6603 result samples start1996966845.429;
PSP's admission-associated216/35-byte receives occur06:15.293. The last sampled native6001 is
258.887 seconds after that native result (about4m19s). This is a conservative observed interval,
not an exact timestamped five-minute membership measurement or proof of the exact join instant.

Native receive activation→matchEnd spans293.685 seconds; PPSSPP first→last iPad receive spans
293.529 seconds (05:43.660→10:37.189). The similar intervals, roster exchanges, peer identity
and coordinated normal departure identify the matching session. Native loaded→background spans
343.125 seconds. These are different intervals and must not all be labeled quest membership.
The operator's approximate five-minute stable-membership report supplies the game-level outcome.

## Shutdown and persistent rejections

Native matchEnd occurs1997228365.516; subsequent background snapshot shows idle owner,
no active/pending/uncertain session, PRO unjoined, roster0 and outstanding0. Final closes:
graceful1,forced0,local-close1,uncertain0,terminal1,lost0. Here terminal1 is a settled close
counter, not a socket terminal error (which is0). PPSSPP lines57075–57080 record MHNet leaving
groupMHP2Q000, OPCODE_DISCONNECT and peer removal. PSP keeps running afterward; this is graceful
native session teardown, not proof both applications terminated.

**1929 sampled77-byte6402/status21 rejections** persist from1996937713.312 to1997228232.288,
beginning before roster/details/join. Status21 is unsupported_schema. Membership nevertheless
remained stable. This refutes treating their mere frequency as sufficient evidence of the earlier
dissolution cause; it does not prove all unknown X traffic is optional or safe to ignore. No new
6402 type is enabled and no rejected subtype is guessed from length.

## Existing diagnostic write failures

Outgoing fidelity fails at native line77; hunter JSONL fails at line2921, about120 seconds after
acquisition starts. Neither produces usable private payload/state evidence in this review.
The log's failure message contains no errno or stage, so the exact cause is **unresolved**.

Existing `mhnet_native.mm::SendFidelityWriter::write_file` and
`hunter/hunter_runtime.mm::Writer::write_file` both refuse writing at8 matching existing files
or over256 scanned entries, and can also fail mkdir/open/encode/write/close. The retained8-file
caps are concrete possible explanations, not confirmed directory contents. General text logging
continued and counters/networking settled normally: these optional failures are diagnostic gaps,
not observed networking failures. Preserve/export existing files before any later authorized
housekeeping; no cleanup, writer modification or new tooling was performed.

## Disposition

Stage4D.1.3 sustained membership: **physical PASS, scoped to the tested two-hunter roles and
observed duration**. Both-direction/role offline tests remain prior evidence; this one physical
session does not replace reverse-role acceptance. Preserve the successful IPA and evidence.
Quest departure/gameplay20001/nativePTP, four-member roster support and unrelated unsupported
families remain restricted. Live debugger development remains suspended. No commit or push.
