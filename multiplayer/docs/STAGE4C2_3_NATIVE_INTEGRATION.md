# Stage 4C.2.3: Native Integration and Experimental IPA

**Status:** implemented and verified on the host; experimental IPA generated and verified; independent source audit corrections A–C applied; **independent audit verdict: PASS WITH NON-BLOCKING FINDINGS** (§10). Uncommitted, awaiting commit approval. Base: `be8c230`.

**Built:**
- The arm64 iOS dylib is built and inspected.
- The experimental IPA is generated with the operator's approval (section 6).

**Not done:** no signing, installation, launch, physical network test or 4C.2.4 work.

**Scope:** control plane only.
- UDP stays disabled; `PdpBridge` is not linked.
- No lobby, movement or gameplay packets are sent.
- No save, Felyne or persistent-identity change.
- A successful PRO connection does **not** establish cross-platform hunter visibility.

## 1. Components

| File | Content |
|---|---|
| `multiplayer/native/mhnet/mhnet_native.mm`, `mhnet_native.h` (new) | Objective-C++ hook layer and process-lifetime runtime |
| `multiplayer/native/mhnet/mhnet_native_testing.h` (new) | Host-test seams, compiled only with `-DMHNET_NATIVE_TESTING` |
| `multiplayer/native/mhnet/build_ios.sh`, `run_host_tests.sh` (new) | arm64 iOS build; host tests with ASan/UBSan or TSan |
| `multiplayer/native/mhnet/test/native_host_test.mm` (new) | 379 checks |
| `multiplayer/native/mhnet/mhnet.example.json` (new) | Placeholder configuration. It is deliberately invalid as is (refused: pass-through) |
| `mhnet/include/mhnet/native_adapter.hpp`, `src/native_adapter.cpp` | `roster_count()` diagnostic getter (not counted as a game roster read); `disable_backend()`/`backend_disabled()` for permanent shutdown |
| `mhnet/tests/native_adapter_tests.cpp` | `permanent_disable` (1,629 checks in total) |
| `mhfu_patch/engine.py`, `__main__.py`, `tests/test_dylib.py` | Opt-in `--local-network-usage TEXT` (`NSLocalNetworkUsageDescription`). Default unchanged, never set by a profile |

The dylib reuses the probe's bounded logger (`multiplayer/native/probe/probe_log.cpp`, unchanged) and links the MHNet core sources, except `pdp_socket.cpp`.

## 2. Hooks and ABI evidence

**37 selectors** are installed transactionally on `GameCenterSupport`:
- **Verify phase:** each selector must be the class's own method with exactly the encoding from the identified binary's `__objc_methlist`. The Stage 3A metadata (`multiplayer/local/stage3a/metadata.json`, ignored) was re-read for this stage.
- **Swap phase:** every original IMP is saved first, then the IMPs are swapped and each is re-read.
- **Rollback:** any failure restores every swapped IMP.
- **Idempotent:** a second install returns "already installed".

| Group | Selectors (encoding) | Runtime evidence |
|---|---|---|
| Probe set (25) | as in the 4C.1B probe | Installed on device in 4C.1C (`install status=0 hooks=25`) |
| `initMatchMaking` | `v16@0:8` (IMP `0x100452AC8`) | Metadata; called by `-init` and wrapper `0x100456A24` |
| `setFirstMatchMakingFlg:` | `v20@0:8i16` (`0x1004568D4`) | Metadata; wrappers `0x100456A58`/`0x100456BC4` |
| `matchOnline` | `B16@0:8` (`0x100456650`) | Metadata; wrapper `0x100456C50` |
| `getMatchPlayers:` | `v24@0:8^{gcMatchingInfo=[4{gcPersonInfo=[16c]}]I}16` (`0x100455AD0`) | Metadata; 68-byte copy |
| `matchingFlg` | `B16@0:8` (`0x100456824`) | Metadata; UDP send gate `0x100456D44` |
| Tcp\* (7) | `TcpOpen:port:` `i28@0:8r*16S24`, `TcpClose:` `v20@0:8i16`, `TcpConnect:` `i20@0:8i16`, `TcpListen:` `i20@0:8S16`, `TcpAccept:sender:port:` `i36@0:8i16*20^S28`, `TcpSend:senddata:sendlen:` `i32@0:8i16r^v20i28`, `TcpRecv:recvdata:recvlen:` `i32@0:8i16^v20i28` | Metadata; plan §2 |

**ABI notes:**
- The C signatures follow the encodings. `B` is C99 `bool` (arm64), and `S` is `unsigned short`.
- `getMatchPlayers:` passes the native `MatchingInfo*`, which is 68 bytes (`static_assert`).
- The dylib is built with `-fno-objc-arc`, so no retain or release is added around forwarded objects.
- The **12 additional selectors are verified statically only**. Their runtime installation on device is part of the 4C.2.4 check (`install … hooks=37`).

**Hook count (approved):**
- The plan's §8 installation sentence originally counted 35 selectors (25 + 3 + 7), while its table also routes `matchOnline` and `matchingFlg` to the adapter.
- Without hooking them, the originals would read GameKit-era ivars that MHNet mode never writes.
- Both are hooked (37); the plan is corrected.

## 3. Dispatch

**Pass-through and undecided.**
- Before the first `authenticatePlayer`, and for the whole process in pass-through mode, every hook calls the saved original once, with unchanged arguments and result.
- The singleton's `-init` calls `initMatchMaking` before authentication; that call reaches the original.

**Mode selection.**
- The first `authenticatePlayer` calls `Adapter::authenticate_player()`. Its single-flight load reads `Documents/MHNetConfig/mhnet.json`, using the strict schema and LAN rules from 4C.2.1/4C.2.0.
- A missing or invalid configuration selects pass-through, and the original `authenticatePlayer` (GameKit) runs.
- A concurrent caller that observes the load in progress waits for the decision. A caller that races ahead of the in-progress flag forwards as if it preceded the decision; this is benign (§10, F-1).

**MHNet mode.**
- No original implementation is ever called again, and there is no GameKit and no fallback.

| Selector | MHNet behaviour |
|---|---|
| `authenticatePlayer` | No GameKit; `authenticated`/`isAuthenticatePlayer` return YES |
| Lifecycle setters, `update`, `isFirstMatchMaking`, `matchOnline`, `matchingFlg` | Adapter (4C.2.1 semantics). The owner is woken after `setMatchProc:`, `matchCancel`, `matchEnd`, `initMatchMaking` and `setForceDisconnectFlg:YES` |
| `getMatchPlayers:`, `deletePlayer:`, `deleteAllPlayerPerson` | Adapter roster: alias in entry 0 only during a session, exactly 68 bytes written, NULL ignored |
| `matchMaking:`, `matchAdditional`, `disconnect` | Inert (reached only from the original state machine) |
| `localPlayerDidChange:`, `match:player:didChangeState:`, `match:didFailWithError:`, `match:didReceiveData:fromPlayer:` | Dropped and counted (GameKit callbacks; GameKit is never started) |
| `UdpOpen`/`UdpClose:` | Refcount |
| `sendUDP:…`/`sendUDPALL:` | Return 0; the data is dropped (UDP disabled). The `NSData` length is read before the adapter call, outside its lock |
| `receiveUDP:…` | 0; nothing written |
| Tcp\* | Open/Listen -1, Connect/Accept -2, Send/Recv -1, Close no-op; out-parameters untouched |

**Locks and threads.**
- Hooks take only the adapter's short lock. No Objective-C call or socket operation happens under it.
- Sockets exist only on the owner's worker thread.
- A host test asserts that no socket call happens on the calling (game/main) thread.

## 4. Process-lifetime ownership (4C.2.2 §6 requirements)

| Requirement | Implementation |
|---|---|
| Exactly one adapter and owner | One `Runtime`, allocated in the constructor and **never destroyed**. It owns the clock, configuration source and `Adapter`, plus the `OwnerThread` created once. `Adapter::attach_backend` refuses any second or replacement owner (host test) |
| No partial activation | The owner is created **and started** inside the configuration acceptance (the adapter's single-flight load, under its init mutex, not its state lock). If creation or start fails, the configuration is refused and the mode is pass-through for the process (host test) |
| Startup versus shutdown (audit A) | A runtime **lifecycle mutex** (never the adapter's state lock; never held across a socket operation or a worker join) makes the shutdown check, owner creation, start and publication one step. `mhnet_native_shutdown()` takes the same mutex to set `shut_down`, read the owner and disable the adapter, then stops the owner outside it. So a shutdown either completes first (no owner is ever created; the configuration is refused, which is the original pass-through behaviour, since MHNet was never selected) or waits for publication and stops that owner. Lock order: adapter init mutex → lifecycle (load); shutdown takes lifecycle and only the adapter's short state lock. Host test: a shutdown issued from inside the startup critical section blocks until publication, then the owner is stopped; MHNet stays selected with no GameKit call |
| Borrowed dependencies outlive the owner | Everything the owner borrows is in the leaked `Runtime`, or in process-lifetime POSIX seams |
| Backgrounding cancels without destroying | The game's own cancel wrapper `0x100456BC4` (called by `-[AppDelegate applicationDidEnterBackground:]`, CONFIRMED) cancels the attempt through the hooks. The background observer only wakes the owner and flushes the log (host test: cancel, the same owner is kept, then re-entry) |
| Permanent shutdown (audit B) | `UIApplicationWillTerminateNotification` calls `mhnet_native_shutdown()`, which disables the adapter's backend and stops the owner (joining the worker, on the main thread). Afterwards every hall entry (`setMatchProc:1`/`18`) fails immediately with first flag -1 and no join is queued or issued (`refusals_disabled`); a pending attempt fails, and a taken slot stays owed (never fabricated). The adapter refuses a new owner. Repeated and concurrent shutdowns return only after the worker stopped. Host tests: post-shutdown entry, repeated shutdown, concurrent entries with two concurrent shutdowns (no socket opened after shutdown returns, no slot left taken or queued) |
| No worker-thread self-destruction | The runtime is never destroyed. `stop()` is called only from observer threads; `OwnerThread` refuses a self-stop |
| No socket operations on game or main threads | Socket calls happen only in `step()` on the worker |
| Uncertain closure | It blocks every later connection for the process lifetime (host test: `lost`, then a refused entry with no new socket) |

**Initialization failure:**
- No log, or no runtime: nothing is installed and the game is untouched.
- Missing class, selector or encoding: nothing is installed.

## 5. Configuration and diagnostics

**Configuration:**
- Path: `Documents/MHNetConfig/mhnet.json` (Finder file sharing), schema 1, unchanged.
- `mhnet.example.json` uses placeholders (`<PRO-SERVER-LAN-IPV4>` …) and is refused as is (`invalid_address`, tested).

**Diagnostics:**
- The log is `Documents/MHNetDiagnostics/mhnet-native-<UTC>-<pid>.log`, using the probe's bounded asynchronous logger, rate limits and summaries.

| Verify | Records |
|---|---|
| Hook installation, backend selection | `loaded "4C.2.3-1"`, `install status hooks=37`, `backend.selected mode`, `backend.owner_started` / `backend.init_failed` |
| Configuration | `config status hall room peers` (status name only; no address, MAC or nickname) |
| Authentication, hall entry | `authenticatePlayer`, `authenticated`, `setPlayerGroup group`, `setMatchProc`, `isFirstMatchMaking`, `update.result` (change-only) |
| Join authorization, generations | `adapter attempt gen roster matching first outstanding`; `owner.joins started withdrawn refused joined roster` |
| PRO connection and membership | `owner phase active pending uncertain pro_joined rejected_peers blocked` |
| Matching result, roster count | `adapter …`, `isFirstMatchMaking` |
| Cancellation, departure, local close | `matchCancel`, `matchEnd`, `owner.closes graceful forced local_closes terminal` |
| Uncertain closure, blocked reconnect | `owner … uncertain blocked`, `owner.closes uncertain lost` |

**Privacy:**
- No save data, hunter records, peer names, aliases, MACs or addresses are logged.
- A host test scans the log for the test addresses, MAC, alias and nickname.

## 6. Experimental IPA (generated)

**Approved by the operator (2026-12-01):** all 37 hooks, the opt-in `--local-network-usage` flag, the exact description text below, and IPA generation. The IPA is unsigned, not installed and not launched.

**Command** (output under the ignored `multiplayer/local/`):

```bash
python3 -m mhfu_patch patch \
  --ipa "$HOME/Files/MHFU/MONSTER_HUNTER_FREEDOM_UNITE_for_iOS__CAPCOM___v1.00.11_iPhone4_Univ_os60_-Widow.rc334d_902.ipa" \
  --out multiplayer/local/stage4c2_3/MHFU_mhnet_ipad.ipa --profile ipad-air-m2 \
  --inject-dylib multiplayer/local/stage4c2_3/libmhnet_native.dylib \
  --bundle-id local.fupatch.mhfu.mhnet --display-name "MHFU MHNet" \
  --local-network-usage "MHFU MHNet connects to the PRO server you configured on your local network."
```

| Item | Value |
|---|---|
| Output | `multiplayer/local/stage4c2_3/MHFU_mhnet_ipad.ipa`, 813,105,109 bytes, 14,205 members (regenerated after the audit corrections with the same approved command) |
| IPA SHA-256 | `c4dd42d74e871245ee5cc15f02e723631b456388f8fff8c0afea51e7420ce998` |
| Executable SHA-256 | `04e9499ebdd59ebb09f6fe65bdb1aefb1c34b0005d1447f3e7801aea81e98c1d` (8,593,744 bytes; unchanged, since the load command is the same) |
| Dylib SHA-256 | `62050e78d8ea42ea84ad97f3e01ee801da31a76731c1e8d2d3527a100fdb3c90` (286,400 bytes), byte-identical to the build |
| Input SHA-256 | `6d37ab5c36515106b4e1d66c5c510a010924d60a08e7d916f7cd83bdb91bb392` |

**Verification** against a normal `ipad-air-m2` build of the same input, generated to a temporary directory:

| Check | Result |
|---|---|
| Archive | `testzip` clean, no duplicate members |
| Patch steps | 42 applied, 0 skipped. The reference executable `6d7bab90…` inspects as 42 of 42 applied |
| Executable | 58 differing bytes, all in `ncmds` (40 → 41), `sizeofcmds` (5,104 → 5,184) and the new 80-byte `LC_LOAD_DYLIB` written into zero padding. Reverting them gives exactly `6d7bab90…`. `inspect` reports the injected executable as an unknown binary, as expected |
| Members | Added: `Payload/MH Unite.app/Frameworks/libmhnet_native.dylib`. Changed: `Info.plist` and the executable. Nothing removed; no permission-bit changes |
| `Info.plist` | `CFBundleIdentifier` `jp.co.capcom.mhp2gwd` → `local.fupatch.mhfu.mhnet`; `CFBundleDisplayName` `MH Unite` → `MHFU MHNet`; `NSLocalNetworkUsageDescription` added with the approved text. No other difference |
| Unchanged settings | `UIDeviceFamily` [1, 2], `UIFileSharingEnabled`, `LSSupportsOpeningDocumentsInPlace`, version 1.00.11; no `NSBonjourServices` or `UIBackgroundModes` |
| Entitlements | None added. The executable's signature blob (stale, inherited from the input) is byte-identical to production, and `archived-expanded-entitlements.xcent` is the input's own unchanged file. No `_CodeSignature` or provisioning profile |
| Other IPAs | The original, baseline, phase 15-A, `ipad-air-11` and diagnostic probe (`b39c32ee…`) IPA hashes are unchanged |

**Differences from the original IPA** are the production ones (11 members removed, `LaunchScreen.storyboard` added, executable and `Info.plist` changed) plus the dylib member.

**Note:** the added dylib member carries zero Unix permission bits, the same as the probe IPA's dylib (which installed and loaded in 4C.1C) and the production `LaunchScreen.storyboard`. The re-signer must sign the app and `Frameworks/libmhnet_native.dylib`.

## 7. Verification

**Host tests (`run_host_tests.sh`), 379 checks, on the real Adapter, BackendOwner, OwnerThread, ControlSocket and Session with a scripted PRO server:**
- encoding table versus a fixture;
- missing selector, wrong encoding and unknown class;
- rollback after 20 swapped hooks;
- forwarding of all 37 selectors with arguments and results:
  - before the decision;
  - with a missing, malformed, incomplete or example configuration;
  - when the owner fails to start;
- MHNet mode:
  - no original call;
  - hall entry to flag 2 with one remote;
  - roster exactly 68 bytes;
  - UDP and Tcp\* values with untouched out-parameters;
  - dropped GameKit callbacks;
  - cancel through the game wrapper with the owner kept;
  - re-entry;
  - force-disconnect -10000 once;
  - permanent shutdown;
  - no replacement owner;
- uncertain close blocking reconnection;
- permanent shutdown overlapping owner startup, shutdown before selection, repeated shutdown, and concurrent entries during two concurrent shutdowns;
- 8-thread concurrent selection (one load, one owner) and concurrent roster reads (count ≤ 4);
- no socket call on the calling thread;
- log content and privacy.

**Results (macOS):**
- Host tests: clean under ASan/UBSan and under TSan (3 runs).
- MHNet ctest: 24/24 in both the normal and ASan/UBSan builds (`pdp_bridge_loopback` skipped in this sandbox).
- Probe host tests OK.
- Python: 211 tests OK (42 skipped), including the new `--local-network-usage` test.
- Adapter suite 1,629 checks; adapter TSan clean.

**Review archive (audit C).** The archive is self-contained: it holds the complete tracked MHNet tree (sources, tools, tests, `CMakeLists.txt`), the native probe and integration, the multiplayer tools and their tests, the patcher package, its manifest (`patches/`), the Python tests and helper `tools/`, plus `ARCHIVE_README.md`, which lists the build commands and the tests that need proprietary game binaries or Apple frameworks. It was verified by extracting it into an empty directory and configuring, building and testing from there.

**iOS build (`build_ios.sh`, Xcode SDK 18.4):**

| Check | Result |
|---|---|
| Architecture | Thin arm64, `MH_DYLIB`, `LC_BUILD_VERSION` platform iOS, minos 12.0 (the probe's established target) |
| Install name | `@executable_path/Frameworks/libmhnet_native.dylib` |
| Dependencies | Foundation, CoreFoundation, libobjc, libc++, libSystem. No GameKit, UIKit or Network.framework |
| Exported symbols | None (`-fvisibility=hidden`); the constructor runs at load |
| Size, SHA-256 | 286,400 bytes, `62050e78…` (unsigned build output, ignored) |

**Host tests do not establish iOS runtime compatibility.**

## 8. Remaining uncertainties and decisions

1. The IPA has not been signed or installed, so re-signing of the embedded dylib is unverified for this build.
2. Runtime installation of the 12 statically verified selectors, and the class visibility on device, are untested until the 4C.2.4 run.
3. The local-network prompt appears on the first connect. Until it is granted, connects fail, which gives flag -1 (plan §6). Behaviour after denial is unobserved.
4. iOS may suspend the app shortly after backgrounding. The game's cancel wrapper starts the leave (500 ms grace, then DISCONNECT), but completion before suspension is not guaranteed. No background task is requested, since that needs UIKit linkage.
5. Static C++ destructors registered with `atexit` (POSIX seams, mutexes) would run at a normal `exit()`. iOS apps are normally terminated without `exit()`, and `willTerminate` stops the owner first. That stop joins the worker on the main thread, and `std::thread::join` has no timeout: the join is bounded only while the OS seams return promptly (4C.2.2 §6), so termination-time shutdown duration with real sockets is an unobserved device case.
6. A hunter or Felyne created *during* an MHNet session would get identity bytes from the alias in roster entry 0. This is the same INFERRED-unreachable path as in plan §1.1; **use a disposable hunter**.
7. Same-MAC immediate reconnect and remote cleanup timing remain physical-network acceptance cases (4C.2.2 §4).
8. Server-side membership removal is never acknowledged. `local_closes` counts local closes only.

## 9. Next

**4C.2.4 (needs authorization):**
1. Sign and install the IPA.
2. Run the device check with a disposable hunter: hall 24000 with PPSSPP in `MHP2Q000` from a LAN address, plus the physical acceptance cases above.

## 10. Independent audit closeout

**Verdict:** PASS WITH NON-BLOCKING FINDINGS (independent auditor, baseline `be8c230`, archive `b34cbaf2…`).

**Independently reproduced** (auditor's results, distinct from the author's results in §7):
- native host tests: 379 checks under ASan/UBSan and TSan;
- MHNet: 24/24 suites in the normal and ASan/UBSan builds, including the PDP bridge loopback test;
- native adapter: 1,629 checks, including two clean TSan runs;
- Python patcher: 211 tests, 42 skipped, no failures;
- all 37 selector encodings match the binary metadata;
- the embedded dylib is byte-identical to the compiled artifact;
- IPA and executable metadata verified;
- working tree and artifacts unchanged by the audit.

**F-1, pre-decision forwarding window (`native_adapter.cpp` `authenticate_player` / `forward_to_original`): benign; documentation corrected, implementation unchanged.**
- *Window.* `forward_to_original()` waits only when it observes `resolving_`. A hook call can forward to its original if it runs after the first `authenticatePlayer` took `init_mutex_` but before `resolving_` is set, or between its own `mode()` and `resolving_` reads.
- *Consistent with the contract.* Such a call is linearized before the decision, and the mode contract is "original before the decision". No call forwards once the mode is published as MHNet (`mode_` is stored after the configuration, alias and owner are in place), and the decision remains single-flight. A concurrent `authenticatePlayer` cannot run its original during the load: it blocks on `init_mutex_` and then sees the published mode.
- *No conflicting externally observable side effect:*
  1. **Ivar writes.** Originals only write `GameCenterSupport` ivars. In MHNet mode every game-visible getter (`update`, `isFirstMatchMaking`, `matchOnline`, `matchingFlg`, `authenticated`, `isAuthenticatePlayer`, `getMatchPlayers:`) is answered by the adapter, so stale ivars are never read.
  2. **GameKit reach.** GameKit is reached only from the original `authenticatePlayer` (serialized as above), the original `matchMaking:` (GKMatchmaker) and GameKit-object messages in `update` states ≥ 1. Those states need an earlier original `setMatchProc:1/18` and `matchOnline` true. The hall-entry wrappers that set them run only after authentication succeeded (OBSERVED 4C.1C flow; INFERRED in general), and `initMatchMaking` (called by `-init`) leaves `matchOnline` 0, so `update` returns -1 at its first check (CONFIRMED `0x100454684`).
  3. **Nested sends.** An original already in flight when MHNet activates sends its nested selectors through `objc_msgSend`, so they reach the hooks and therefore the adapter. This covers `matchOnline`, `setForceDisconnectFlg:`, `matchMaking:`, `setMatchProc:`, `setFirstMatchMakingFlg:` and `matchCancel`. `matchMaking:` is answered inertly, so GKMatchmaker is not reached. The remaining non-hooked sends (`wifiReachability`, timers, `myMatch`, a nil `GKMatch` before any matchmaking) have no network effect.
- *Residual (INFERRED):* the hall-entry ordering in point 2. A device log showing `backend.selected` before the first `setMatchProc` is a 4C.2.4 check.
- *Source comments:* `native_adapter.hpp` and `mhnet_native.mm` still use the shorthand "never a temporary pass-through". They are left untouched so that this closeout stays documentation-only; correct them with the next code change.

**F-2, constructor-time behaviour: recorded as 4C.2.4 device acceptance requirements.**
1. **Constructor initialization:** the log exists in `Documents/MHNetDiagnostics` and starts with `loaded "4C.2.3-1"`, then `install status=0 hooks=37`.
2. **Observer registration:** `app.lifecycle` records for background, foreground and terminate (where iOS delivers it). Backgrounding during a session shows `matchCancel`/`setForceDisconnectFlg` via the game wrapper, then `owner.closes`, with the owner kept.
3. **Initialization failure handling:** (a) with no configuration: `config status=missing`, `backend.selected mode=pass_through` and original behaviour; (b) with the placeholder example: `invalid_address` and pass-through; (c) if the log directory cannot be created, the dylib installs nothing and the game behaves as the production build. This is optional and is checked only if it can be arranged without modifying the app.

**F-3, constructor-time installation model: accepted.** Hooks are swapped once, from the dylib constructor, before `UIApplicationMain` and before `-[AppDelegate applicationDidFinishLaunching:]` creates the singleton, so no hooked method runs concurrently with installation. The verify-then-swap, re-read and rollback sequence is not designed for installation while hooked methods execute. That is out of scope for this model, and any later model (for example lazy installation) would need its own review.

**F-4, executable comparison: recorded accurately.** The independent auditor verified the IPA, executable and dylib hashes and metadata. They did **not** independently reproduce the 58-byte reference-executable comparison (the reverted executable equal to production `6d7bab90…`). That comparison remains the author's result (§6), produced against a reference `ipad-air-m2` build of the same input.

**Hardware-dependent unknowns: unresolved, carried as 4C.2.4 device acceptance items** (from §8):
1. re-signing of the app with the embedded `Frameworks/libmhnet_native.dylib` (§8 item 1);
2. runtime installation of the 12 statically verified selectors and class visibility at constructor time (item 2);
3. the local-network permission prompt on first connect, and behaviour after denial (item 3);
4. completion of the leave (grace and DISCONNECT) before iOS suspends a backgrounded app (item 4);
5. the bounded-but-not-guaranteed `stop()` join at `willTerminate` termination (item 5, [4C.2.2 §6](STAGE4C2_2_BACKEND_OWNER.md#6-thread-lifecycle-and-shutdown-contract)): on the device, with real sockets, the main-thread join is bounded only while the OS calls return promptly, and is not an unconditional wall-clock bound;
6. immediate same-MAC reconnect and remote membership cleanup timing on a physical network (item 7).

**Closeout scope:** documentation only. The implementation sources, the dylib (`62050e78…`) and the IPA (`c4dd42d7…`) are unchanged, and no rebuild was made.
