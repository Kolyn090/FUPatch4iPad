# Stage 4C.2.0 — restricted LAN transport policy and diagnostic refinement

**Status:** implemented and tested offline (scripted OS seams and simulated interfaces only).
- No device, PPSSPP, PRO server or live LAN traffic was used.
- No native adapter, authentication, roster, matchmaking, lobby UDP or gameplay transport exists yet.
- This implements [STAGE4C2_BACKEND_PLAN](STAGE4C2_BACKEND_PLAN.md) §6 and §7 only.

## 1. Activation

**LAN mode exists only when the caller supplies `SessionConfiguration::lan` (a `LanPolicy`).** Without it, every owner behaves exactly as before:
- `ControlSocket` accepts only server `127.0.0.1` and source `127.0.0.1`/`127.0.0.2`;
- `mhnet_pro_probe`, its validation and all existing tests are unchanged and loopback-only;
- no interface listing happens.

`LanPolicy` contains:
- `local`: the exact source IPv4;
- `server`: the single permitted PRO endpoint;
- `peers[1..8]`: the remote peer allowlist.

There is no DNS, hostname, wildcard or automatic substitution anywhere. Addresses enter as `Ipv4Address` values or through the strict `parse_ipv4`.

## 2. Address-validation policy

| Check | Rule (LAN mode) | Where enforced | Failure |
|---|---|---|---|
| Text form | Exactly four decimal octets 0–255, 1–3 digits, no leading zeros, nothing else (no spaces, signs, hex, `/`, `:`, NUL, newline) | `parse_ipv4` | `invalid_endpoint` |
| Usable LAN unicast | Private (10/8, 172.16/12, 192.168/16) or link-local 169.254/16; not 169.254.0.0/24 or 169.254.255.0/24; **not ending in `.0` or `.255`** (conservative experimental restriction, see below) | `lan_unicast_address` | — |
| Rejected classes | Unspecified 0/8, loopback 127/8, multicast 224/4, reserved 240/4, broadcast, public (including CGNAT 100.64/10) | `classify_ipv4` | `invalid_endpoint` |
| Local source | LAN unicast; equals `ControlSocketOptions::source` (required in LAN mode, port 0 or explicit) and `SessionConfiguration::local.ipv4` | `validate_lan_policy`, `ControlSocket::create`, `Session::create` | `invalid_endpoint` |
| Local interface | Assigned to an interface that is **up, running and not loopback**. Checked at creation **and before every `start()`**; on failure no socket is opened | `require_local_interface` (POSIX `getifaddrs` or injected source) | `not_found` (absent), `invalid_state` (down, not running or loopback), `transport_failure` (listing failed, impossible count, or **truncated listing without an active match**) |
| Server | LAN unicast, nonzero port, distinct from local, equal to `SessionConfiguration::server` | create checks | `invalid_endpoint` / `endpoint_conflict` |
| Connected peer endpoint | `getpeername` must equal the configured server exactly | Existing verify stage 1 | `invalid_endpoint`, closed |
| Effective source | `getsockname` must equal the configured source (and the explicit port, if one was given). Never accepted as a fallback | Existing verify stage 2 | `invalid_endpoint`, closed |
| Peer allowlist | 1–8 entries, each LAN unicast, unique, not the local address. The server address may also be listed | `validate_lan_policy` | `invalid_argument` / `invalid_endpoint` / `endpoint_conflict` |
| Peer admission | A PRO `CONNECT` peer is admitted to the registry only if its IPv4 is LAN unicast **and** listed. Loopback is never admitted. A MAC that is already a member (or retiring) is **not** filtered: it reaches the registry, whose conflict check fails membership closed | `Session::process_control` | Not admitted, counted (new MAC); `identity_conflict` (known MAC) |

**The `.0`/`.255` exclusion is a conservative experimental restriction, not a universal IPv4 rule.** Those addresses are valid host addresses on subnets wider than /24. They are refused here because the configuration carries no prefix length, and typical home networks are /24, where those addresses are the network and broadcast addresses. A wider-subnet deployment would need an explicit prefix in a later stage.

**Entry points.** LAN addresses currently enter only as `Ipv4Address` values in `LanPolicy`, `SessionConfiguration` and `ControlSocketOptions`.
- They are validated in `Session::create` (policy and consistency) and in `ControlSocket::create` (policy, consistency, explicit source, interface).
- The interface is re-checked in every `start()`.
- `parse_ipv4` is the only text parser, intended for the future adapter configuration (4C.2.1). There is no other text-to-address path.

An invalid policy is an error from both `create` calls. It never falls back to loopback mode, and a loopback address inside a policy is rejected.

## 3. Socket behaviour (unchanged guarantees)

- **One TCP control socket:** `open` → nonblocking / close-on-exec / no-SIGPIPE → **explicit `bind` to the policy source** → nonblocking `connect`.
- The existing bounded connect deadline, `work_per_step` limit, confirmed-close accounting, incarnation tokens (stale tokens rejected) and `reset()` rules apply unchanged.
- No listener, no UDP, no discovery, no broadcast.
- `PdpSocketIo` / `PdpBridge` are unchanged: still not constructed by any LAN path, still an exact bind to the Session local IPv4. PTP is unchanged.

## 4. Diagnostic refinement (probe)

`setForceDisconnectFlg:` is now logged **change-only**:
- It uses the existing recorded-versus-observed `StateTrack`: the first value is marked `"first"`, transitions log `value`/`previous`, and a `"gap"` marker follows suppression.
- Per-selector call counts still appear in the 10 s summaries.
- Arguments, return behaviour (void), single forwarding and the 25-hook set are unchanged, as is the `CLOCK_UPTIME_RAW` ns→ms conversion.
- The probe version string is now `4C.2.0-1`.
- **The validated probe IPA (`b39c32ee…`, dylib `4faf3274…`, version `4C.1B-1`) was not rebuilt or modified.**

## 5. Tests

| Suite | Checks (normal = ASan/UBSan) | Coverage |
|---|---|---|
| `mhnet.lan_policy` (new) | 625 | Strict parsing (valid forms; 25 malformed forms including leading zeros, whitespace, newline, embedded NUL, CIDR/port, hostname); every address class; LAN-unicast edges; policy validation (each rejected class, port 0, conflicts, duplicates, empty/oversized allowlist); `Session::create` consistency (server, port, local mismatch); **peer admission** (allowed peers admitted; unlisted, loopback and public peers refused, counted and traced; their later disconnects are harmless; allowed removal still works). **Registry integrity:** an unauthorized peer followed by a valid admission; rejected peers publish no membership event and leave the generation unchanged; duplicate allowed and rejected notifications; a rejected address's disconnect cannot remove a valid member; an existing MAC re-advertised with an unauthorized or another allowed IP fails closed (`identity_conflict`); a different MAC claiming a member's address fails closed (`endpoint_conflict`); address reuse while the old identity is retiring fails closed, and the same MAC cannot rejoin until its retirement is released (`retiring_identity`); a nonfatal refusal sets `last_failure` without making the session terminal |
| `mhnet.control_socket_lan` (new) | 359 | **Default unchanged** (LAN server/source refused without a policy, loopback accepted, interface source never consulted). LAN creation (exact/missing source, server mismatch, disallowed addresses, interface absent/down/not-running/loopback/listing error, no socket at creation). Connection (explicit bind, exact connect target, peer and effective-source mismatches, explicit source port, bind error, refused, asynchronous `EHOSTUNREACH`, deadline, cancellation). The interface re-check fails closed with no socket. **Stale-generation** token rejection. **Cleanup** (`opened == closes`, `live == 0`, confirmed closes). **Errno independence:** 10 immediate and 8 asynchronous errnos (EPERM, EACCES, ENETUNREACH, EHOSTUNREACH, ETIMEDOUT and unknown values, among others) all fail with exactly one confirmed close. Also covered: open and configure failures; an unconfirmed close (`closure_uncertain`, never retried or reset); cancellation after establishment. **Interface limits:** truncated listings and impossible counts fail closed; duplicate addresses are handled |
| All 19 existing ctest suites | Unchanged counts (for example session 2,939, control_socket 20,171) | Regression |
| Probe host tests (`run_host_tests.sh`, ASan + UBSan; 3 consecutive runs) | OK | 1,000 repeated YES → 1 line (the initial observation); NO/YES/NO transitions → exactly the transitions; 4 threads × 2,000 concurrent NO calls → 8,000 forwards and no extra lines; a 400-call alternation → every call forwarded, at most burst + 1 lines, at least 150 counted suppressions, then the current value recorded with the `"gap"` marker; all earlier probe checks |

**Totals:** ctest **21/21 passed in the normal build and in the ASan/UBSan build**. Python suite (`.venv`): 210 tests, 168 passed, 0 failed, 0 errors, 42 skipped (golden binaries and E2E unavailable, as before).

## 6. Focused review (2026-11-30): findings and corrections

| # | Finding | Severity | Correction |
|---|---|---|---|
| 1 | A truncated interface listing (more than 32 IPv4 entries) without the local address returned `not_found`/`invalid_state` from incomplete data | Low (already failed closed, with the wrong reason) | Truncated without an active match now returns `transport_failure`; an impossible count is rejected |
| 2 | The LAN filter ran before the registry. **An existing member's MAC re-advertised with an unauthorized IP was silently ignored**, leaving a stale binding active where loopback mode reports `identity_conflict` | **Medium** (masked an integrity conflict) | The filter applies only to MACs that are not already active or retiring. Known MACs reach the registry, which fails membership closed |
| — | Rejected peers affecting roster counts, membership events or generations, or removing valid members | None found | Covered by new tests |
| — | Failure handling depending on a specific errno | None found | Covered by the new errno matrix |
| — | Change-only force-disconnect logging losing observations or accounting | None found | Suppression and gap test added |

**Existing registry semantics are kept and are LAN-independent.** An endpoint or identity conflict among *allowed* peers fails membership closed, and a removed member's address stays reserved while it is retiring. Both are deliberate fail-closed behaviour from Stages 4A/4B, documented here because a LAN deployment can trigger them.

## 7. Implementation decisions beyond the approved plan

1. **Unlisted peers are refused individually** (not admitted, counted in `SessionHealth::rejected_peers`, traced as membership/`invalid_endpoint`) while the session continues. Failing the whole session would let any unlisted PRO client deny service. `SessionHealth::last_failure` then shows `invalid_endpoint` (membership layer). That follows the existing contract: `last_failure` is the most recent non-ok diagnostic, like `not_found` for an unknown disconnect, and is **not** a terminal indicator. Terminal state is `requires_control_closure` (and `backend_joined` for membership). The future adapter must use those and `rejected_peers`, never `last_failure` alone. The contract is documented in `session.hpp` and asserted in `lan_policy_tests`.
2. The **allowlist is capped at 8** entries, and the server address may also appear as a peer, since the PRO host may run PPSSPP.
3. **Strict parsing rejects leading zeros** to avoid octal ambiguity.
4. The interface check requires `IFF_UP` and `IFF_RUNNING` and excludes `IFF_LOOPBACK`. The status distinguishes absent from inactive.
5. The interface list is capped at 32 IPv4 entries. A truncated listing without an active matching address returns `transport_failure` (fails closed); an active match within the listed entries still passes.
6. **LAN mode requires an explicit source** (the kernel never chooses the local address). Port 0 lets the kernel choose only the port.

## 8. Independent Linux verification (audit)

The operator independently built and ran the source archive with **Linux GCC 14.2**. After two direct-include fixes found by that build, both included in the audit follow-up commit:
- `<algorithm>` in `tests/pdp_bridge_tests.cpp`;
- `<algorithm>` in `tests/hall_probe_fixture.hpp`.

Results: the complete build succeeded, ctest **21/21 passed with zero failures and zero skips**, `lan_policy` **625** checks and `control_socket_lan` **359** checks. Archive SHA-256 `f5ddfb06…` plus the `hall_probe_fixture.hpp` include.

## 9. Remaining platform-specific verification

- iOS `getifaddrs` flags for the Wi-Fi interface, and behaviour while associated, roaming or asleep.
- How iOS presents local-network permission denial. Handling is errno-independent (any immediate or asynchronous error fails closed), so only the prompt timing and user experience remain to observe.
- Real LAN routing and PRO server behaviour with a LAN-reported PPSSPP address: Stage 4C.2.4, separately authorized.
