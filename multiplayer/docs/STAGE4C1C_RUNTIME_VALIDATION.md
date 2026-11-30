# Stage 4C.1C — native runtime validation closeout

**Status:** the operator ran the logging-only probe build manually on a physical iPad. This document records that run.
- The build was `MHFU_probe_ipad.ipa` (production `ipad-air-m2` executable `6d7bab90…` + `libmhnet_probe.dylib` `4faf3274…`); see [STAGE4C1B_INSTRUMENTATION](STAGE4C1B_INSTRUMENTATION.md).
- The analysis here is read-only.
- Evidence labels: OBSERVED (in the log or screenshot), CONFIRMED (static instruction evidence), INFERRED, UNKNOWN.

## 1. Evidence (gitignored, `multiplayer/local/stage4c1c/evidence/`)

| File | SHA-256 | Content |
|---|---|---|
| `mhnet-probe-20261130T211010Z-33570.log` | `eda92794b8e61ae0b9cf6260d5072c4ef6846675d6232926edd3381dc0c61ac5` | 3,505 lines, 204,905 bytes, one launch, about 11 minutes |
| `2065aa95-79c9-4291-9bee-7b2786af9c78.jpg` | `db5c00e6784fd4ff5f49b3607bc15c59a3f6f49cc2130f8bdf50eeb725d86ea1` | "Please select an Online Gathering Hall" screen |

The raw files stay local. The log contains no player IDs, peer IDs or payload bytes, by design.

## 2. Operator-confirmed results

- Embedded dylib signing and installation succeeded.
- The game launches, and ordinary play works.
- The constructor found `GameCenterSupport`, and all 25 hooks installed (`install status=0 hooks=25`, 0.18 s after `loaded`, main thread). This resolves the 4C.1B open question: **the class is visible at constructor time**.
- Native method interception is demonstrated.
- Game Center authentication reports success.
- Original matchmaking still fails.
- The logs were retrieved through Finder.

## 3. Clock review

Timestamps come from `clock_gettime_nsec_np(CLOCK_UPTIME_RAW)`, documented in nanoseconds, and are printed as `ns / 10⁶` ms plus a 3-digit microsecond fraction. **The conversion is correct:**
- The log spans 662.213 s from `loaded` to the final background notification.
- The file is named for 21:10:10Z and was last written at 21:21:12Z, which is 662 s.
- The 10 s summary cadence (10.2–11.0 s) agrees.

**Caveat:** the values are device uptime excluding sleep, not wall-clock time. Elapsed times are valid only while the device stays awake. Below, times are given as seconds since `loaded`.

## 4. Room selection (OBSERVED + CONFIRMED)

| UI choice | `setPlayerGroup` | Evidence |
|---|---|---|
| No Preferences | 1000000000 | OBSERVED (t = 245.259 s) |
| HR 1–3 Low Rank | 1000000001 | OBSERVED (t = 633.038 s) |
| HR 4–6 High Rank | **1000000002** | CONFIRMED statically, not exercised |
| HR 7–9 G-Level | **1000000003** | CONFIRMED statically, not exercised |
| Play with Friends, 12345 | 12345 | OBSERVED (t = 498.979 s) |
| Inactive / reset | 0 | OBSERVED (`initMatchMaking` reset after each attempt and on auth start) |

**Static proof.** The selection screen function `0x1003DF5F0` hit-tests the buttons in screen order and returns:
1. button `0x2D2` → `1000000000`;
2. button `0x2D3` → `+1`;
3. button `0x2D4` → `+2`, offered only when the rank value `(0x1001FB84C()+1) & 0xFF` is ≥ 4;
4. button `0x2D5` → `+3`, offered only when that value is ≥ 7;
5. `0x2DA` with an entered number → `-1` (Play with Friends);
6. other controls → `-2` or `-3`.

The thresholds match the "HR 4–6" and "HR 7–9" labels. The screenshot shows exactly those two buttons dimmed for the test hunter. The caller stores the value in `GameSys+0x68614` (`0x100232454`). It accepts `1000000000…1000000003`, and for `-1` it validates the entered number as `1…999,999,999` (`0x100232480`) before `requestEnterHall` passes it unchanged to `setPlayerGroup:`.

**Label-to-band correspondence:** INFERRED with high confidence, from button order, gating thresholds and the screenshot.

**Relationship to PRO groups** (added in the 4C.2 review). The number is a GameKit matchmaking key, not a PRO group.
- Separately, the game derives a local hall descriptor `MHP2Q0` + `(number & 0xBFFFFFFF) % 24` (2 digits) on the standard path (CONFIRMED, `0x10022A3E4`, `0x10000ED10`).
- So 12345 gives `MHP2Q009`, and the rank keys give descriptors 16–19.
- The mapping is many-to-one: n and n + 24k collide.
- PRO group names are these exact 8-byte strings (`MHP2Q000`–`MHP2Q023`, `MHP2A000`–`MHP2A023`).
- The [4C.2 plan](STAGE4C2_BACKEND_PLAN.md#3-room-mapping-review-point-3) maps only explicitly listed numbers whose group equals this descriptor.

## 5. Reconstructed timeline (OBSERVED)

**Threads:**
- `16359684`: main;
- `16359715`: game thread;
- `16362342`: a third thread, seen only around one backgrounding.

| t (s) | Thread | Events | Static interpretation |
|---|---|---|---|
| 0.000–0.028 | main | `loaded`, `install`; `setMatchOnline 0`, `setMatchProc 0`, `setPlayerGroup 0` | `GameCenterSupport init` during `applicationDidFinishLaunching:` |
| 232.394 | game | `update.result -1`; `update` polled at about 30 Hz from here on | `matchOnline` false → -1 (CONFIRMED gate) |
| 232.427–232.440 | game | `initMatchMaking` reset (online 0, proc 0, group 0); `authenticatePlayer` begin/end (13 ms, asynchronous) | Auth task `0x100217CE8` |
| 233.242 | main | `localPlayerDidChange` ×2, argument class `NSKVONotifying_GKLocalPlayer` | GameKit authentication callback via KVO on the main thread |
| 233.260 | game | `authenticated 0→1`, `isAuthenticatePlayer 1` | **Authentication succeeded** about 0.8 s after the request |
| 245.259 | game | **Attempt 1, No Preferences:** group 1000000000, `setMatchOnline 1`, `setMatchProc 1`, `matchMaking mode=0 result=0`, `setMatchProc 3`, `update 0` | Wrapper `0x100456A58` → state 1 → state 2 request → state 3 (CONFIRMED sequence) |
| 245.826 | game | `setMatchProc 0`, `isFirstMatchMaking 0→-2` (0.567 s after the request) | State 3 with nonzero `errorStatus`: clear error, first flag -2, state 0 (CONFIRMED branch) |
| 245.926–245.992 | game | `matchEnd`, `setMatchOnline 1`, `setMatchProc 29 → 31`, reset (online 0, proc 0, group 0), `update -1` | The hall task reacts to -2 with `matchEnd` → state 29 (request inactive) → 31 → `initMatchMaking` (CONFIRMED) |
| 254–423 | main | Background/foreground cycles; `localPlayerDidChange` on each foreground; auth task rerun at 362.6 | — |
| 423.621 | **main** | `setMatchProc 29`, `matchCancel` ×2, `setForceDisconnectFlg 0` ×2, then `app.lifecycle DidEnterBackground` | `applicationDidEnterBackground:` cancel wrapper `0x100456BC4`; a second caller of the same wrapper is likely (`AudioSessionDelegate beginSuspend:`) (INFERRED) |
| 423.750 | game | `matchEnd`, `setMatchOnline 1`, `setMatchProc 31`, `update 0` | — |
| 423.764 | **16362342** | Reset (online 0, proc 0, group 0); this thread then polls `update` about every 34 ms until 437.969, interleaved with the game thread | **Cross-thread cleanup and polling** during backgrounding. The thread's origin is INFERRED as the `BackGroundGCDisconnectTimer:` / AppDelegate background path |
| 498.979–499.645 | game | **Attempt 2, Play with Friends 12345:** the same sequence; failure 0.500 s after the request | Same as attempt 1 |
| 633.038–633.605 | game | **Attempt 3, HR 1–3:** the same sequence; failure 0.400 s after the request | Same as attempt 1 |

**Not observed** in any attempt:
- `match:player:didChangeState:` or `match:didFailWithError:`;
- `UdpOpen`/`UdpClose`;
- any `send.*`/`recv.*` lobby packet.

That is expected: matchmaking fails before a `GKMatch` exists, so the lobby endpoint is never opened. **The native packet framing remains unobserved**, which defers it to 4C.3 as planned.

**Failure cause.** `findMatchForRequest` completes with an error in 0.4–0.6 s; the code is stored in `errorStatus` by the completion handler, which is not hooked. It is a code other than 2, because code 2 skips the stored-error branch (CONFIRMED). The exact code is UNKNOWN.
- INFERRED: GameKit matchmaking is unavailable for a re-signed build with a non-App-Store bundle identifier, even though authentication succeeds.
- **This revises the 4C.0 inference** that authentication itself would fail without the Game Center entitlement.

## 6. Probe findings to carry forward

1. **`setForceDisconnectFlg:` is logged on every `update` poll.** `update`'s `matchOnline`-false gate calls `setForceDisconnectFlg:NO` (CONFIRMED at `0x10045475C`), and `update` runs at about 30 Hz. That accounts for 3,370 of 3,505 lines, all value 0 and not rate-limited. The log stayed within limits (205 KB), but a later probe revision should make this setter change-only. **Planned fix (4C.2.0):** bounded change-only logging through the existing recorded-versus-observed state tracking, keeping YES/NO transitions and suppression counts ([plan §7](STAGE4C2_BACKEND_PLAN.md#7-diagnostics-review-point-7)).
2. **Polling rate:** `update` about 330 calls per 10 s and `isFirstMatchMaking` 10–15 per attempt, both from the game thread.
3. **The `errorStatus` code is not captured.** Hooking the completion path or `setErrorStatus:` would name it, if ever needed.
4. **No dropped records:** no capacity or limit lines appear.

## 7. Observed versus inferred semantics

| Item | Status |
|---|---|
| Call order, values, threads and the timing of every logged event | OBSERVED |
| State numbers 1/3/0/29/31 and the -2/-1 return gates matching the static table | CONFIRMED (static) and consistent with the log |
| `-2` meaning "matchmaking request failed with a stored error" | CONFIRMED branch; the error code is UNKNOWN |
| The third thread's identity | INFERRED |
| GameKit refusing matchmaking because of the sideload identity | INFERRED |
| Roster entry 0 (filled by the Game Center callback) also feeds endpoint creation, save-ID minting at new hunter creation only (`0x1001FF3BC`, single call path) and kitchen Felyne record IDs (`0x100201034`) | CONFIRMED (static); identity lifetime is in [plan §1.1](STAGE4C2_BACKEND_PLAN.md#11-persistent-identity-dependency-on-roster-entry-0-checkpoint-review) |
| Game Center authentication starts only at Online Guild entry (about 232 s after launch here) | OBSERVED: entry 0 is zero for title-screen hunter creation in the original too |
| HR 4–6 / 7–9 values | CONFIRMED statically, not exercised at runtime |

The probe IPA `b39c32ee…` is kept unchanged as the diagnostic reference. Next is the [Stage 4C.2 backend plan](STAGE4C2_BACKEND_PLAN.md).
