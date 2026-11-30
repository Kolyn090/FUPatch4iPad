# Stage 4C.1B — logging-only GameCenterSupport instrumentation dylib

**Status:** implemented, built with Xcode and verified offline.
- The experimental IPA was generated on 2026-11-30 from the operator-approved original decrypted IPA and verified (section 8). It has not been installed or run.
- Nothing was installed or run on a device.
- No MHNet code, networking, GameKit fabrication or behaviour change is involved.

Context:
- [STAGE4C_NATIVE_INTEGRATION](STAGE4C_NATIVE_INTEGRATION.md)
- [GAMECENTERSUPPORT_SURFACE](../analysis/ios/GAMECENTERSUPPORT_SURFACE.md)
- [STAGE4C1A_DYLIB_INJECTION](STAGE4C1A_DYLIB_INJECTION.md)

## 1. Files

| File | Purpose |
|---|---|
| `multiplayer/native/probe/mhnet_probe.mm` | Selector table, hooks, all-or-nothing installer, dylib constructor (manual reference counting) |
| `multiplayer/native/probe/mhnet_probe.h` | Installer API shared with the host tests |
| `multiplayer/native/probe/probe_log.{h,cpp}` | Bounded asynchronous diagnostic log |
| `multiplayer/native/probe/build_ios.sh` | Xcode build of the iOS device dylib (output gitignored) |
| `multiplayer/native/probe/run_host_tests.sh`, `test/*.{mm,cpp}` | macOS Objective-C runtime fixture tests (ASan + UBSan) |
| `tests/test_native_probe.py` | Runs the host tests and an iOS build check inside the existing suite (skips without Xcode) |
| `mhfu_patch/{engine,package,__main__}.py` | New opt-in `--bundle-id` / `--display-name` (default: unchanged) for a separately identified build |

## 2. Selected selectors and verified signatures

There are 25 of the 99 `GameCenterSupport` instance methods. Every type encoding equals the identified binary's Objective-C metadata; this was checked mechanically, with 0 mismatches. The C hook signature follows the encoding: `B` is C99 `bool`, `q` is `long long`, `r*` is `const char*`, `^S` is `unsigned short*`.

| Selector | Encoding | Needed for | Logged (no identifiers, no payload) |
|---|---|---|---|
| `authenticatePlayer` | `v16@0:8` | Authentication start | begin and end |
| `authenticated` | `B16@0:8` | Stored authentication result (polled) | Value changes only |
| `isAuthenticatePlayer` | `B16@0:8` | Live authentication result (polled) | Value changes only |
| `localPlayerDidChange:` | `v24@0:8@16` | Authentication completion; local identity filled into roster entry 0 | Event plus argument class name |
| `matchMaking:` | `i20@0:8i16` | Matchmaking request (mode 0/1) | Mode and result |
| `matchAdditional` | `v16@0:8` | Additional-player request | Event |
| `setPlayerGroup:` | `v20@0:8I16` | **Selected room value** | Raw group value |
| `setMatchProc:` | `v20@0:8i16` | Lifecycle state set by the wrappers (1/18/29) | Value changes only |
| `setMatchOnline:` | `v20@0:8B16` | Online flag | Value (rate-limited) |
| `update` | `i16@0:8` | **Lifecycle results** (-1, 10000–10002, NSError codes, -10000) | Value changes only, plus counts |
| `isFirstMatchMaking` | `i16@0:8` | Completion flag the hall task polls (0/2/-1/-2) | Value changes only |
| `match:player:didChangeState:` | `v40@0:8@16@24q32` | Roster add/remove | State; whether a player was passed |
| `match:didFailWithError:` | `v32@0:8@16@24` | Connection failure | NSError code and domain |
| `deletePlayer:` | `v24@0:8r*16` | Game-side roster removal | Event only (name not read) |
| `deleteAllPlayerPerson` | `v16@0:8` | Roster cleanup | Event |
| `UdpOpen` / `UdpClose:` | `i16@0:8` / `v20@0:8i16` | Lobby endpoint lifetime (shows that the lobby path started) | Result and handle |
| `sendUDP:playerID:` | `i32@0:8@16@24` | **Lobby send boundary** (unicast) | Packet metadata (section 4) |
| `sendUDPALL:` | `i24@0:8@16` | **Lobby send boundary** (broadcast) | Packet metadata |
| `match:didReceiveData:fromPlayer:` | `v40@0:8@16@24@32` | Framework receive (enqueue) | Packet metadata |
| `receiveUDP:maxLength:sender:recvPort:` | `i44@0:8^v16i24*28^S36` | **Game receive boundary** | Packet metadata, deliveries only; the buffer is inspected only if non-null and both result and capacity are positive, for min(result, capacity) bytes; inconsistent lengths are logged without inspection; the port is read only on delivery |
| `matchEnd` / `matchCancel` / `disconnect` | `v16@0:8` | Leave, cancel, disconnect | Event |
| `setForceDisconnectFlg:` | `v20@0:8B16` | Background forced disconnect | Value |

**Not instrumented:**
- `getMatchPlayers:` and `matchingFlg` are read for every send and every frame; the roster and connection state are already visible through the events above.
- The Tcp* methods belong to gameplay, not the hall.
- `init`, `sharedManager` and the remaining state-machine internals are not needed.

## 3. Hook installation strategy

**Installation point (evidence).** `-[AppDelegate applicationDidFinishLaunching:]` creates the singleton (CONFIRMED, [surface](../analysis/ios/GAMECENTERSUPPORT_SURFACE.md#1-layering-confirmed)). The dylib constructor runs when dyld initializes the injected dylib, which is:
- before the main executable's initializers and `UIApplicationMain`, so before any instance exists or any hooked method runs;
- after the Objective-C runtime has registered the classes of images loaded at launch. This is INFERRED from the dyld/objc launch order and **must be confirmed by the first device log**: the "install" line records whether the class was found.

No instance is assumed to exist.

**All or nothing:**
1. The class must exist.
2. Every selector must be implemented by the class itself (from `class_copyMethodList`, not inherited), with exactly the expected encoding.
3. Only then are the original IMPs saved, and `method_setImplementation` installs all 25 hooks.
4. The installer re-checks each method. On any discrepancy it restores every original.
5. Any failure (class unavailable, selector unavailable, signature mismatch) installs nothing, leaves behaviour original, and logs the reason.

**A second install call** returns "already installed" and changes nothing.

**No log means no hooks.** If the diagnostic log cannot be created, nothing is hooked, because there would be nothing to observe.

**Forwarding.** Each hook does the following:
- calls the saved original IMP **exactly once** with the unchanged `self`, `_cmd` and arguments;
- returns its result unchanged;
- adds no retain/release, because the code is built with `-fno-objc-arc` and objects are never retained.

**Reentrancy.** A per-thread, per-selector depth counter ensures a recursive call of the same method is still forwarded but only logged once. Calls between different hooked methods (for example `update` → `matchCancel`) are each logged.

## 4. Packet metadata (bounded)

| Hook | Bytes read | When |
|---|---|---|
| `sendUDP:` / `sendUDPALL:` | `[data length]` and `[data bytes]` (envelope + payload) | Before forwarding |
| `match:didReceiveData:` | The same | Before forwarding |
| `receiveUDP:` | `min(result, maxLength)` bytes of the game buffer | After the original returns, inside the call |

No pointer is retained after a hook returns. Logged fields:
- `len` and `result`;
- the GameKit envelope: byte 0 `env` type and bytes 2–3 `port` (LE); byte 1, which the original never writes, is not read;
- for the first record: `family`, `kind` and BE16 `key`;
- the `records` count;
- the layout verdict `native_lobby`, `other` or `short`. `native_lobby` means a BE32 prefix plus complete 30-byte-header records, each ending in FF FF, filling the datagram exactly. That is the codec input layout of [LOBBY_TRANSLATION](../analysis/protocol/LOBBY_TRANSLATION.md).

**Never read or logged:** destination and sender peer IDs, prefix and body bytes, hunter names, and the `deletePlayer:` name.

## 5. Diagnostic log

| Property | Value |
|---|---|
| Location | `<app container>/Documents/MHNetDiagnostics/mhnet-probe-<UTC>-<pid>.log` |
| Save-data separation | The game uses exact files `Documents/savedata` and `Documents/_savedata`. Directory enumeration in the binary is the Nakamap cache directory only (`nakamapCacheDirectory` → `subpathsOfDirectoryAtPath:error:` at `0x100494DF0`); no Documents enumeration was found. INFERRED: a separate subdirectory cannot collide |
| Format | `<uptime ms.µs> tid=<id>[(main)] <event> key=value … "text"`. Monotonic `CLOCK_UPTIME_RAW` timestamps |
| Capacity | 2,048 buffered records between writer passes; overflow increments an explicit `dropped capacity=N` line |
| File cap | 2 MiB per launch, then a single `LOG LIMIT REACHED` line; further records are counted as dropped |
| File count | At most 8 probe logs. With 8 already present, no new log is created (and no hooks are installed); nothing is ever deleted |
| Rate limits | Polled methods log changes only. Send, receive, `setMatchOnline:` and change logs use a token bucket of 32 burst and 8/s per selector; bucket timestamps are taken under the lock and never move backwards. A `summary` line every 10 s gives per-selector calls/suppressed |
| State changes | The last *recorded* value is tracked separately from what was observed. A rate-limited transition leaves it unchanged, so the current value is recorded once the bucket refills, with a `"gap"` marker. Intermediate values during suppression are **not** all recorded. Retries while the bucket is empty count as suppressions |
| Game-thread cost | One `os_unfair_lock` critical section copying a fixed record. **No disk I/O on hooked paths.** Writing happens on a private serial utility queue every 1 s |
| Lifecycle flushing | Observers run on the main thread, separately from hooked methods. Foreground: asynchronous flush. Background/terminate: the writer flush is queued and the main thread waits **at most 250 ms**; startup uses the same bounded wait once, after installation. There is never a synchronous dispatch onto the writer queue itself (on that queue a flush runs inline). The only remaining synchronous disk wait is that bounded main-thread wait. No app lifecycle behaviour changes |
| Failure | If the log cannot be created, the probe stays inert and reports via `os_log` (`MHNetProbe …`, visible in Console.app) |
| Privacy | No tokens, credentials, player IDs, peer IDs, names or payload bytes. Text fields are sanitized to printable ASCII, 39 characters at most |

**Retrieval.** The patch set already enables `UIFileSharingEnabled` and `LSSupportsOpeningDocumentsInPlace`:
1. Connect the device to the Mac.
2. In Finder, select the device, open **Files**, expand the test app, and drag `MHNetDiagnostics` to the Mac.
3. Alternatively, in the device's Files app, go to On My iPad → test app → `MHNetDiagnostics` and share the log.

Background the app first so the last records are flushed.

## 6. Build and binary inspection

```bash
multiplayer/native/probe/build_ios.sh          # -> multiplayer/local/stage4c1b/libmhnet_probe.dylib (gitignored)
```

The script runs `xcrun -sdk iphoneos clang++ -target arm64-apple-ios12.0 -std=c++17 -O2 -fno-objc-arc -fvisibility=hidden -dynamiclib -install_name @executable_path/Frameworks/libmhnet_probe.dylib -framework Foundation`. The local toolchain is Xcode SDK 18.4 with Apple clang 17.

| Check | Result |
|---|---|
| Architecture / type | Thin arm64, `MH_DYLIB` |
| Platform | `LC_BUILD_VERSION` iOS, minos 12.0, SDK 18.4 |
| Dependencies | Foundation, CoreFoundation, libobjc, libc++, libSystem. The app already links all of them; no third-party code |
| Exports | None (`nm -gU` empty) |
| Networking | No socket, connect, send/recv or resolver imports |
| Size / SHA-256 | 94,736 bytes / `4faf3274…` (current build, after the refinements; the earlier `410c2c94…` build is superseded) |
| 4C.1A injector | `validate_dylib` accepts it: iOS device, minos 12.0.0, install name `@executable_path/Frameworks/libmhnet_probe.dylib`. `macho-check --name libmhnet_probe.dylib` on the real executable is eligible (80 bytes at `0x1410`, capacity 11,248). A gitignored local-copy injection changes only the header counts and the new command, and `otool -L` lists the dylib last |

## 7. Tests

**Host fixture tests** (`run_host_tests.sh`, macOS, ASan and UBSan): `log_host_test` and `probe_host_test` both pass. The fixture class named `GameCenterSupport` declares all 25 selectors with the binary's exact encodings; the test asserts this first. The tests cover:
- unavailable class or `nullptr`, a missing selector and a wrong encoding, each installing nothing with IMPs unchanged;
- an unavailable log installing nothing;
- the real initialization path;
- a duplicate install refused;
- every hook forwarding **exactly once** with identical arguments and pointers, and identical return values (int, bool, negative codes);
- reentrancy (same selector logged once, different selectors each logged);
- the expected log lines and packet metadata, including `native_lobby` classification of an envelope + native datagram;
- `receiveUDP` logging deliveries only;
- **refinements:**
  - receive with zero capacity, negative capacity, a null buffer, and a result above capacity, using heap buffers of exactly the capacity so ASan would catch any overread. Arguments and return values are unchanged, and inconsistent-length lines appear;
  - a suppressed `update` transition followed by a stable value is recorded once (with `"gap"`) after the bucket refills, and not again;
  - 8 threads × 20,000 concurrent `allow()` calls grant exactly the burst of 4;
  - the asynchronous and bounded-wait writer flushes;
- sender, peer and name strings absent from the log;
- 5,000-call rate limiting, with fewer than 64 `update` lines and more than 4,000 suppressions;
- 48 truncated datagrams, nil and non-NSData arguments;
- shutdown, with hooks still forwarding after the log closes;
- logger capacity drop counting, the token bucket, text sanitizing, the file cap and the file-count refusal without deleting anything.

Deliberate mutations make the suite fail, confirming it detects each defect:
- double forwarding fails with `calls update = 2`;
- the old receive inspection fails with an ASan heap-buffer-overflow;
- the old out-of-lock timestamp fails the concurrency check in 3 of 3 runs.

The corrected code passed 5 consecutive host runs.

**Patcher:** two new tests cover the identity options (default unchanged, explicit override, invalid values rejected without output).

**Full suite (`.venv`):** 210 tests, **168 passed, 0 failed, 0 errors, 42 skipped** (rerun after the refinements). The 40 golden-binary tests need `../re_mhfu`; the 2 E2E tests need `MHFU_E2E=1`.

## 8. Experimental IPA

### 8.1 Ghidra reference executable vs production runtime build

| Executable | SHA-256 | Origin | Role |
|---|---|---|---|
| Ghidra reference | `25ff0f7e…` | Original decrypted arm64 (`cfd125be…`) + the 36 default (`iphone12-14`) steps; also the executable inside `MHFU-iPad-baseline.ipa` | Basis of every static address, selector and encoding in Stages 3–4C |
| Production iPad | `6d7bab90…` | The same original + the 42 `ipad-air-m2` steps | What runs on the device; the probe build is this executable plus one load command |

**Focused compatibility check.** Both executables have the same length and differ in 321 bytes across 7 ranges. Every range belongs to an iPad-profile step:

| Range | Step | What it changes |
|---|---|---|
| `0x1003545D0` (4 B) | `ipad.gesture.hook` | UI gesture deferral |
| `0x1003A35D0` (4 B) | `ipad.hamburger.hook` | UI button geometry |
| `0x1003DF09C` (4 B) | `ipad.online_guild.lobi_view_attachment` | Phase 15-A: NOPs the `addSubview:` send inside the Lobi view-attachment function `0x1003DEFE0`–`0x1003DF0BC` |
| `0x100441CC5` (2 B) | `ipad.loading.glyph_dimension` | Loading text size |
| `0x10049E62B`, `0x10049E900`, `0x10049EA00` (`__TEXT,__const`) | `safe-area.34` override and the hamburger/gesture caves | UI constants and caves |

**Result: compatible.**
- None of the ranges overlaps any `GameCenterSupport` method (`0x100452588`–`0x100456980`), including the 25 hooked implementations.
- None overlaps the C wrappers, the facades, the game net wrappers, the lobby send/receive queue, `requestEnterHall`, the hall task, the gameplay net routines or the lobby builder area.
- No `__objc_*` section, selector reference, method list or type string changed, so the 25 verified encodings are identical in production.
- The load-command table is identical, so the preflight results are the same (eligible, 11,248 bytes of capacity).

**Lobi note.** The only networking-adjacent difference is Phase 15-A, which skips a UIKit view attachment so that Online Guild room selection is reachable on iPad. The Lobi status accessor (`0x1003DF100`) and all networking code are unchanged. The probe observes the production behaviour, in which Online Guild is reachable.



**Input validation result (2026-11-30, repeated after the refinements).** The operator-named input `MHFU-iPad-baseline.ipa` (SHA-256 `5f833c12…`) is **not** a valid source for the normal iPad profile:
- its executable is the already-patched common build (`25ff0f7e…`);
- with `ipad-air-m2`, 35 steps read as applied, 6 are pending, and `safe-area.34` mismatches;
- `inspect` reports it unsupported, and a `--dry-run` refuses it.

No bypass or double patching was performed. On 2026-11-30 the operator approved using the original decrypted IPA in the same folder (`…v1.00.11_iPhone4_Univ_os60_-Widow.rc334d_902.ipa`, SHA-256 `6d37ab5c…`, arm64 `cfd125be…`), which validates with 42 of 42 steps pending.

### 8.2 Generated IPA (current artifact)

**Output:** `multiplayer/local/stage4c1b/MHFU_probe_ipad.ipa` (gitignored), 813.0 MB, 14,205 members, SHA-256 `b39c32eeeb68cd0fb1b28e6dff825e9275cda333db40b2d66bad793088141a77`. It was produced by the CLI command in this section with the input above.

**Independent verification of the output:**

| Check | Result |
|---|---|
| Archive | `testzip` clean |
| Patch steps | 42 applied, 0 skipped. Removing the single injected command from the packaged executable gives exactly the production iPad executable `6d7bab90…`, on which all 42 steps read as applied |
| Packaged executable | Thin arm64, SHA-256 `f3a17f77…`. `otool -l` differs from production only by "Load command 40" (`LC_LOAD_DYLIB @executable_path/Frameworks/libmhnet_probe.dylib`), and `otool -L` lists it last. Capacity went from 11,248 to 11,168 bytes |
| Embedded dylib | `Payload/MH Unite.app/Frameworks/libmhnet_probe.dylib`, byte-identical to the current build (`4faf3274…`, 94,736 bytes); it is the only `Frameworks/` entry |
| Identity | `CFBundleIdentifier` `local.fupatch.mhfu.mhnetprobe`, `CFBundleDisplayName` `MHFU Probe`, version 1.00.11 / 1.00.11. These two keys are the only Info.plist differences from a normal `ipad-air-m2` build |
| Normal iPad settings | `UIDeviceFamily` [1, 2], `UIFileSharingEnabled` true, `LSSupportsOpeningDocumentsInPlace` true |
| Signing | No provisioning profile, entitlements or `_CodeSignature` in the output (unsigned, as always). The re-signer must sign the app and `Frameworks/libmhnet_probe.dylib` |
| Inputs | The original IPA (`6d37ab5c…`) and `MHFU-iPad-baseline.ipa` (`5f833c12…`) have the same hashes before and after |


**Waiting on one operator input:**
1. **Build identity: approved by the operator** (2026-11-30), with the original version preserved and the normal `ipad-air-m2` iPad profile:
   - bundle identifier `local.fupatch.mhfu.mhnetprobe`;
   - display name `MHFU Probe`;
   - the source version kept.

   A distinct identifier installs beside the working app in its **own container**, so the working app and its saves are untouched. The probe build starts without saves. Copying a save into it is an explicit operator choice.

   Free-account AltStore may append its own suffix to the identifier, and Sideloadly can keep or change it.
2. **The original MHFU 1.00.11 IPA path.** No MHFU IPA was found on this Mac. The default `tests/common.py` location is absent.

**Command once approved** (output stays under the ignored `multiplayer/local/`; `*.ipa` is also ignored globally):

```bash
python3 -m mhfu_patch patch --ipa <original MHFU 1.00.11 IPA> \
  --out multiplayer/local/stage4c1b/MHFU_probe_ipad.ipa --profile ipad-air-m2 \
  --inject-dylib multiplayer/local/stage4c1b/libmhnet_probe.dylib \
  --bundle-id local.fupatch.mhfu.mhnetprobe --display-name "MHFU Probe"
```

**Checks before packaging:**
- run `--dry-run` first;
- the patch-step result SHA must equal the normal `ipad-air-m2` result;
- `dylib.member` must be `Payload/MH Unite.app/Frameworks/libmhnet_probe.dylib`, and `dylib.load_path` must be `@executable_path/Frameworks/libmhnet_probe.dylib`;
- the only plist differences from a normal build are `CFBundleIdentifier` and `CFBundleDisplayName`;
- there are no entitlement, networking-permission or save-format changes.

**Signing:** the IPA is unsigned like every patcher output. The re-signer must sign `Frameworks/libmhnet_probe.dylib` with the app; this is unverified (4C.1A). The Game Center entitlement will most likely be absent, which is the original failure to observe, not to fix.

## 9. Stage 4C.1C manual device procedure (proposed)

| Step | Action | Pass evidence |
|---|---|---|
| 1 | Install `MHFU_probe_ipad.ipa` with the usual Sideloadly/AltStore workflow. Keep the working app installed | App icon "MHFU Probe" appears beside the working app |
| 2 | Launch | Title screen appears |
| 3 | Confirm loading: background the app, then in Finder → device → Files → MHFU Probe, open `MHNetDiagnostics` | The log starts with `loaded … "4C.1B-1"` and `install status=0 hooks=25` |
| 4 | Offline play for about 5 minutes (new hunter, village, a short quest) | No crash or hang; the log shows only startup/auth events |
| 5 | iPad layout: safe area, HUD, analog, map, menus, controller | Same as the production iPad build |
| 6 | Online → Gathering Hall entry attempt. Note the hall number chosen and the time; dismiss the error | `setPlayerGroup group=…`, `setMatchProc`, `update.result`, `isFirstMatchMaking`, `authenticated` and `isAuthenticatePlayer` values; `send.*`/`recv.*` lines only if the original networking gets that far |
| 7 | Background the app and retrieve the log (section 5) | Final `app.lifecycle` lines are present |
| 8 | Quit normally (app switcher) | — |
| 9 | Rollback if anything fails: delete "MHFU Probe" (this removes only its own container). The working app is untouched | Working app still launches with its saves |

**Classifying failures:**

| Symptom | Category |
|---|---|
| Install refused, or the app exits at launch with no log folder (Console: dyld "Library not loaded" / code signature) | **Injection or signing** |
| Log present but `install status≠0` (class unavailable, selector unavailable or signature mismatch), with the app behaving as normal | **Instrumentation** compatibility; behaviour is original by design |
| Crash or hang only with hooks installed (`status=0`) and not in the normal build | **Instrumentation** fault; roll back |
| Hooks installed, offline fine, and hall entry ends in the game's communication error with `authenticated=0`, `match.didFailWithError`, `update.result` or `isFirstMatchMaking -1/-2` | **Original Game Center/Lobi** behaviour; record it, don't fix it |

## 10. Remaining uncertainties

1. Class visibility at constructor time (INFERRED). The first log line answers it.
2. Re-signer handling of the embedded dylib (unverified).
3. Which thread runs the game loop and the framework callbacks. The log records `tid` and main per event.
4. Whether original networking reaches `sendUDP:` without Game Center. If not, framing stays unobserved until 4C.3.
5. That the absence of Documents enumeration also holds at runtime, beyond the static evidence.
6. `setMatchProc:` covers only setter calls. `update` may write `_matchProc` directly, so internal transitions show up as `update.result` and side-effect events rather than as `setMatchProc` lines.
