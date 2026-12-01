# Stage 4C.2.4E: Successful Native Control-Plane Validation

**Status:** done (physical device, both sides observed). The 4C.2.4D-proposed experiment was
performed by the operator and succeeded: native MHFU on the iPad joined the same PRO group as
PPSSPP on the LAN, native matchmaking reported success with a real remote peer present, the
session was sustained, and departure was clean. UDP bridging stays disabled, so the hunters
were not visible to each other, as expected. Documentation only; no code, build or IPA change.
Base: `75ecbe0`.

This closes the 4C.2 plan's **first experiment goal**: (1) join the corresponding PRO group on
a controlled local PRO server over the LAN, (2) report matchmaking success only once a real
remote PRO peer is present, (3) leave cleanly ([plan §0](STAGE4C2_BACKEND_PLAN.md)).

## 1. Operator actions

1. The local-network permission was granted on device in the 4C.2.4B build (4C.2.4D §1).
2. The `lnprobe` marker file was deleted.
3. The existing 4C.2.4B IPA (unchanged build `4C.2.4B-1`, re-signed and installed) was
   relaunched.
4. PPSSPP entered Gathering Hall 01 (server group `MHP2Q000`).
5. The native game entered custom Gathering Hall 24000.

## 2. Evidence

| File (gitignored `multiplayer/local/stage4c2_4e/evidence/`) | Size | SHA-256 |
|---|---:|---|
| `mhnet-native-20261201T173107Z-34388.log` | 8,103 B | `89a9137f672c4f111105399b52f7732aa81b6b621c8e317a00d02a18a2604b50` |
| `mhnet-native-20261201T174756Z-34397.log` | 26,576 B | `ef5bf944eef48a002b1afa6c0e19cecaf6ba713b5950cc306ed32983c366a8c9` |
| `ppsspp-mhnet-session.txt` | 2,064,841 B | `e9fd231be8992b6f8bd4bff097b4f7acaabc298619856f71944ebbfc8c828ee3` |

**Timestamp convention (verified):** the native logs use `CLOCK_UPTIME_RAW` **milliseconds**
since boot. The two logs' `loaded` entries are 1,009,083 ms apart, which equals the 16 m 49 s
between their filenames (17:31:07Z → 17:47:56Z), confirming the unit. Deltas below are
uptime-ms. The PPSSPP log's timestamps are `mm:ss:msc` from PPSSPP process start; its capture
window begins at 47:18 and covers only the successful run, not the earlier one.

## 3. Run A (pid 34388, `lnprobe` marker still present)

Recorded to separate the successful run from the preceding state; permission was working
(all four probes reached `ready`, e.g. `lnprobe.end probe=1 … "ready"`, `errno=0` on the
`udp_connect` triggers), and the backend was MHNet (`lnprobe.enabled value=1`,
`backend.selected mode=2 "mhnet"`, `config status=0 hall=24000 peers=1 "ok"`).

Four hall entries, all failed (first flag -1 each time):

| Gen | Observation |
|---|---|
| 1 | `owner.start_failure gen=1 op=7 status=28 errno=65 records=1 missed=0 "connect"` — connect-level failure (errno 65 = `EHOSTUNREACH` on Darwin); no join started |
| 2 | reached `owner phase=2 active=2` (logging_in), then `attempt=5 … first=-1` 67 ms after entry |
| 3 | `attempt=5 … first=-1` 33 ms after entry |
| 4 | `attempt=5 … first=-1` 33 ms after entry |

Cumulative: `owner.closes … local_closes=4 uncertain=0 terminal=4 lost=0`. Only gen 1's failure
has a recorded operation/errno (4C.2.4A covers failures before start); the reason for gens 2–4
is **not distinguishable in the log** (4C.2.4D §3). The PPSSPP capture does not cover this run,
so there is no server-side record of whether these connections reached the PRO server at all.

## 4. Run B (pid 34397, marker deleted): full native success

`lnprobe.enabled value=0`. Single hall entry, complete control-plane sequence:

| Event | Log line (quoted) | Time from entry |
|---|---|---:|
| Entry | `setPlayerGroup group=24000` → `setMatchProc value=1` | 0 ms |
| Connecting | `owner phase=1 active=1` | +33.3 ms |
| PRO login | `owner phase=2 active=1` | +100.0 ms |
| Joining | `owner phase=3 active=1` | +133.3 ms |
| **Matched** | `adapter attempt=4 gen=1 roster=2 matching=1 first=2 outstanding=1`; `owner phase=4 … pro_joined=1 rejected_peers=0 blocked=0`; `owner.joins started=1 … joined=1`; `isFirstMatchMaking value=2 previous=0` | **+166.7 ms** |

`first=2` is the matchmaking-success flag; `roster=2` is the local alias plus **one admitted
remote**; `rejected_peers=0` (the peer's server-reported IPv4 was in the one-entry allowlist).
`authenticated value=1` preceded the entry; `update.result value=0` (online) held from entry
until departure.

**Sustained session (OBSERVED ~55.1 s):** from matched (+166.7 ms) to the background cancel at
+55,052.65 ms, the log records continuous game-side activity answered by the adapter with no
owner failure: lobby `sendUDP` packets (`udp.dropped len=` 38/81/96/146/226/246/828, first at
+1,466 ms), `receiveUDP` returning nothing, and the per-period summaries
`getMatchPlayers:=600/0 … matchingFlg=276/0 … sendUDP=276/183 … receiveUDP=300/0` (calls per
period; the second number is rate-suppressed log records). No heartbeat lines are logged; the
session outlasting the server's 15 s idle timeout while staying `pro_joined=1` is consistent
with the 2 s heartbeat (INFERRED, not separately logged).

**Departure (OBSERVED):** backgrounding at matched+53,139 ms, then the game's own cancel
wrapper on the main thread: `setMatchProc value=29`, `matchCancel`,
`setForceDisconnectFlg value=0`, `owner phase=5` (leaving). `matchEnd` on the game thread
(+55,464 ms) → `update.result value=-1`. **Graceful close confirmed 544 ms after cancel**:
`owner.closes graceful=1 … local_closes=1 terminal=1 lost=0 uncertain=0`, `owner phase=0`,
`adapter … roster=0 … first=0 outstanding=0` — the 500 ms departure grace, PRO DISCONNECT and
confirmed close, roster cleared, no slot owed.

**Termination:** `UIApplicationWillTerminateNotification` → `backend.shutdown "permanent"` →
`owner phase=7` (shut_down). Foreground re-entry earlier in the log produced no re-selection
(the mode stays process-lifetime).

## 5. Server-side record (PPSSPP 1.20.4 built-in AdhocServer, same file)

- `AdhocServer: Listening for Connections on TCP Port 27312`.
- PPSSPP first: `New Connection from 192.168.1.215`; `MacUser (MAC: f8:3c:60:7e:1b:b7 - IP:
  192.168.1.215) started playing ULUS10391`; `joined ULUS10391 group MHP2Q000` (47:31:886).
- Native login and join: `New Connection from 192.168.1.181`; **`MHNet (MAC:
  02:4d:48:00:00:01 - IP: 192.168.1.181) started playing ULUS10391`** (48:36:998); **`joined
  ULUS10391 group MHP2Q000`** (48:37:010, 12 ms after login).
- The server delivered the native peer to the PSP side:
  `FriendFinder: Incoming OPCODE_CONNECT [02:4d:48:00:00:01][192.168.1.181][MHNet]`.
- Departure: `MHNet … left ULUS10391 group MHP2Q000` (49:32:631) and `stopped playing`
  (49:32:643) — **55.62 s after joining**, matching the native-side 55.1 s session plus the
  departure grace/close. `MacUser … left` and `Shutdown complete` follow at 50:50:851.
- **Zero** `Another user from IP`, `Invalid Login`, `Already Existing MAC` or `Dropped
  Connection` lines in the whole capture.

**Visibility gap (expected):** the PSP side attempted lobby delivery toward the native peer —
275 `sceNetAdhocPdpSend … to 192.168.1.181:10000` lines (74/186-byte packets) — and the native
side dropped its own outgoing lobby UDP (`udp.dropped`, UDP disabled in 4C.2). Hunters were
therefore not visible to each other, as expected with the bridge disabled; this is 4C.3 work.

## 6. Disposition of the 4C.2.4D candidates

- **§5 (loopback-reported peer): did not apply in this run.** PPSSPP's PRO connection came
  from `192.168.1.215` (its LAN address), was admitted (`rejected_peers=0`), and the group join
  succeeded. The case is not excluded for other setups (PPSSPP connecting via `localhost`).
- **§4 (concurrent probe connection / duplicate-address): remains an unproven hypothesis.**
  Run A failed in all four entries with the `lnprobe` marker present; run B succeeded
  immediately after the marker was deleted. This is a correlation between the marker's
  presence and failure, **not** a demonstrated mechanism: the PPSSPP capture does not cover
  run A, so it is unknown whether run A's connections reached the server, and gen 1 failed at
  `connect` (`EHOSTUNREACH`) before any session existed. No duplicate-address rejection was
  observed server-side at any point.
- §7 items 1–2 (log retrieval; one entry without the marker) were thereby performed; item 3
  (`owner.session_end` diagnostic) was not needed.

## 7. Acceptance-case ledger

Directly evidenced by this run (previously open 4C.2.3/4C.2.4 carried items):

| Item | Result |
|---|---|
| Re-signed embedded dylib loads and runs (4C.2.4B build, re-signed install) | ✓ observed |
| Runtime installation of the 12 statically verified selectors (`install status=0 hooks=37`) | ✓ observed on device |
| Constructor initialization (`loaded "4C.2.4B-1"` then `install` line) | ✓ observed |
| Observer registration incl. `WillTerminate` and permanent shutdown (`app.lifecycle`, `backend.shutdown "permanent"`, `phase=7`) | ✓ observed |
| Granted local-network permission persists; POSIX transport to the LAN server works | ✓ observed |
| Graceful departure in background (close confirmed 544 ms after cancel, while backgrounded) | ✓ observed once |

**Still open (acceptance cases, unchanged):** same-MAC immediate reconnect and remote
membership-cleanup timing; uncertain close blocking reconnection; mid-session server loss
delivered as `update` -10000; local-network **denial** behavior; suspension before departure
completion as a general case (one favourable observation here); the bounded
`stop()` join at termination under adverse socket conditions; run A's failure mechanism.

## 8. Next

4C.3 (lobby UDP through `PdpBridge`, making the hunters visible to each other) needs separate
authorization. No gameplay transport, quest or save change is part of this stage.
