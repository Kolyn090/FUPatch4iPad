# Stage 4C.2.4D: Post-permission PRO Session Investigation

**Status:** read-only investigation (no code, build, UUID or permission change; no new device experiment). Base: `0e9d6de`.

## 1. Milestone: local network permission granted

On the iPad (iPadOS 18.7.3), with the 4C.2.4B diagnostic build and the `lnprobe` marker, the following happened (reported by the operator):
1. iPadOS displayed the **local network permission alert**, and **Allow** was selected.
2. The opt-in `NWConnection` probe then reached **ready**.
3. The POSIX transport progressed **past its previous immediate `EHOSTUNREACH`**.

So the permission flow works for this app with its current, shared executable UUID. The UUID isolation experiment (4C.2.4C) is suspended: by the operator's closeout decision its verified, opt-in patcher option is committed (committed `355d8bf`, unused), and its experimental IPA stays unused.

The PRO session still does not complete. Section 2 lists where it can fail; section 4 argues the two most likely causes are both server-side.

## 2. Owner lifecycle after a successful `ControlSocket::start()`

| Phase (owner `phase` code) | What happens | Bound | Failure paths |
|---|---|---|---|
| connecting (1) | Non-blocking connect completes, then `SO_ERROR`, peer-address and local-address checks (`control_socket.cpp` establishing stages) | `connect_timeout_ms` 5 s | Timeout; `SO_ERROR` refused or unreachable; peer not the configured server or local address not exactly `lan.local` with a nonzero port (`invalid_endpoint`) |
| logging_in (2) | LOGIN (144 bytes: MAC, nickname, product `ULUS10391`) queued and written; the login result arrives when the write completes | `login_timeout_ms` / `write_timeout_ms` 5 s | Write failure; server reset or EOF (`disconnected`); timeout |
| joining (3) | CONNECT `MHP2Q000` (9 bytes); waits for peer records and `CONNECT_BSSID` | `join_timeout_ms` 5 s | EOF or reset (the server logs the user out on an invalid group or state); a parser error on unexpected bytes; timeout without a BSSID |
| joined (4) | `joined{gen, remotes}` delivered; membership updates follow | Adapter deadline 15 s from hall entry | Success needs at least one **admitted** remote. Peers whose server-reported IPv4 is not in the allowlist (loopback included) are refused without failing (`rejected_peers`). An identity conflict (same MAC at another IP) is terminal |
| After joined | Heartbeat every 2 s (the server's idle timeout is 15 s) | — | Server loss is reported as -10000 to the game |

Through all of this, the game-side deadline is 15 s. Expiry before flag 2 issues a leave: a forced close if the session isn't joined, a graceful DISCONNECT if it is.

## 3. What existing diagnostics can tell apart

**Distinguishable from the 4C.2.4B log:**
- the highest phase reached (`owner phase=…`, `pro_joined`);
- whether the join completed (`owner.joins joined`, `roster`);
- refused peers (`owner … rejected_peers`);
- the attempt states (`adapter attempt=2` pending, `3` joined alone, `4` matched, `5` failed), with timestamps;
- how the session ended (`owner.closes graceful`/`forced`/`local_closes`/`terminal`).

From these, deadline expiry (about 15 s after entry, `forced=1` if not joined) can be told apart from a session failure. The 5-second internal timeouts also show up through timing.

**Not distinguishable:**
- the **reason** a started session failed: timeout, EOF/reset, `invalid_endpoint` or a parser error;
- the errno and the Session `last_failure`/layer.

The socket is retired without recording them (4C.2.4A only covers failures before start). Also, the monitor is change-only and driven by `update`, so short-lived phases between two passes may not appear.

## 4. Can the concurrent diagnostic connection affect the PRO server?

**Yes, probably on the installed server.**
- On hall entry, the probe's `NWConnection` and the POSIX `ControlSocket` both open TCP connections from the iPad's single address (192.168.1.181) to the server, at nearly the same time.
- **Pinned PPSSPP source** (`multiplayer/references/ppsspp/Core/HLE/proAdhocServer.cpp`, `login_user_stream`): several connections per IP are allowed up to `SERVER_USER_MAXIMUM_PER_IP` (16), logged as "Another user from IP". A connection that closes before logging in is just logged out.
- **Installed PPSSPP 1.20.4:** in Stage 4B a second connection from an already-connected IP (127.0.0.1) was reset (`ECONNRESET`) right after LOGIN, and only a different source address (127.0.0.2) worked ([STAGE4B_PRO_EXPERIMENT](STAGE4B_PRO_EXPERIMENT.md), source-binding follow-up). Based on the operator's reading of the 1.20.4 source, the hypothesis was duplicate-IP rejection at admission. INFERRED, not confirmed.
- **If 1.20.4 rejects a second connection from the same IP**, whichever of the two iPad connections arrives second is closed by the server. The probe reaching *ready* suggests the probe won and the POSIX session was the one rejected. That would show as a session failure in `logging_in` or `joining` with an EOF or reset.
- This happens on every probed hall entry, up to 8 per launch.

## 5. Second leading candidate: loopback peer address

- The pinned server does not rewrite 127.0.0.1. The "Replacing IP" code is commented out, so a client connecting through `localhost` is reported to other peers as 127.0.0.1.
- In Stage 4B, PPSSPP's own PRO connection came **from 127.0.0.1**.
- The MHNet LAN policy refuses loopback peers by design (they are counted in `rejected_peers`). If PPSSPP still connects to its built-in server through `localhost`, MHNet joins `MHP2Q000` alone, never reaches flag 2, and fails at the 15-second deadline. The game shows its matchmaking error.
- The configuration's single allowed peer (192.168.1.215) is only correct if PPSSPP is configured to use the server at **192.168.1.215**.

## 6. Server-side evidence available now

The PPSSPP log (sceNet at INFO; in Stage 4B it was saved as a debug log file) records, per connection:
- `AdhocServer: New Connection from <ip>`, and `Another user from IP <ip>` (pinned source);
- `<name> (MAC … - IP …) started playing <product>` (login accepted), or `Invalid Login Packet Contents from <ip>`;
- `Already Existing MAC …`;
- `… joined <product> group MHP2Q000`, or `attempted to join invalid … group`;
- `Dropped Connection to <ip>`, `stopped playing`, `left … group`.

PPSSPP's own `joined … group` line shows which IP the server recorded for the PSP side (127.0.0.1 or 192.168.1.215).

## 7. Smallest next step (for approval)

1. **No new experiment.** Retrieve the existing logs from the successful-permission run:
   - the iPad `mhnet-native-*.log` lines from hall entry to failure (`owner`, `owner.joins`, `owner.closes`, `owner.refusals`, `adapter`, `lnprobe.*`, with timestamps);
   - the matching PPSSPP `AdhocServer:` lines.

   These alone may separate §4 from §5. Two connections from 192.168.1.181 with one dropped points to §4. `pro_joined=1` with `rejected_peers>0` and PPSSPP at 127.0.0.1 points to §5.
2. **If a run is authorized:** one hall entry with the `lnprobe` marker **removed**. The permission is already granted, and the code is unchanged, so this needs no rebuild. That way only the POSIX connection reaches the server. Before the run, PPSSPP should connect to the server at 192.168.1.215 (not `localhost`) and already be in `MHP2Q000`.
3. **Only if 1–2 remain ambiguous:** a 4C.2.4A-style diagnostic `owner.session_end` that records, before retiring a started session:
   - the phase reached;
   - the `ControlSocket` status and errno;
   - the Session `last_failure` and layer;
   - `rejected_peers`.

   Values only, needing a rebuild and review.

## 8. Closeout (4C.2.4E)

The §7 experiment was performed by the operator and **succeeded**: with the `lnprobe` marker
deleted and PPSSPP already in `MHP2Q000` from its LAN address, the native build joined the
same group, reported matchmaking success with the real remote present, sustained the session
and left cleanly — [STAGE4C2_4E_NATIVE_CONTROL_PLANE_VALIDATION](STAGE4C2_4E_NATIVE_CONTROL_PLANE_VALIDATION.md).
§5 (loopback peer) did not apply in the successful run. §4 remains an **unproven hypothesis**:
the earlier marker-present run failed all four entries, but no server-side record covers it,
so the mechanism — including whether those connections reached the server — is unresolved.
The §3 gap (reason of a started-session failure) stands: it is why run A's gens 2–4 cannot be
classified beyond "session failed".
