# Stage 4C.2.4C: Executable UUID Isolation Experiment

**Status:** proposal approved (installation option (a)). The patcher option is implemented and the experimental IPA is generated and verified (§8). A focused self-review is done (§9). Uncommitted, at review; no signing, installation or device experiment yet. Base: `0e9d6de`.

**Known device conditions (operator):**
- iPadOS 18.7.3, so the iOS 18 privacy-state bug fixed in 18.6 (FB14321888, TN3179) does not apply;
- none of the MHFU installations appears in Local Network settings;
- a clean reinstall of 4C.2.4B produced no prompt;
- the Network framework diagnostic reported no local network access (`reason=3`).

## 1. Question and evidence

**Device result of 4C.2.4B (two probes):**
- `lnprobe.trigger errno=0`;
- `NWConnection` waiting with `path=2 reason=3` (`local_network_denied`) until the 5-second timeout;
- the POSIX `connect()` failed with `EHOSTUNREACH`;
- no alert appeared, and the app is not listed under Settings > Privacy & Security > Local Network.

So the app has no local network access. The question is why iOS never asks.

**Apple guidance:**
- **TN3179** (*Understanding local network privacy*, Build-time considerations): local network privacy uses the main executable UUID as part of its implementation, and an executable that "shares a UUID with other programs" may behave weirdly.
- **TN3178** (*Checking for and resolving build UUID problems*):
  - Some OS subsystems use the main executable UUID "as a shortcut to identify the app". With two bundle IDs and one main executable UUID, "the network subsystem might apply constraints for one of your apps to the other app" (r. 30421029).
  - "There's no Apple command to explicitly set a Mach-O image's build UUID after the fact."
  - "If a Mach-O image is signed, that signature covers the build UUID."

**Our artifacts:**
- Every MHFU variant built from the 1.00.11 input carries the same `LC_UUID` `58CC55C7-60CA-3196-B5D2-0C2AEB64B32B`: the MHNet app, the probe app, the working iPad app (`jp.co.capcom.mhp2gwd`) and the test builds.
- The patcher changes code and adds a load command; it never changes the UUID.
- **Not varied here:** the executable also declares a pre-iOS 14 SDK (production step `safe-area.01` sets `LC_VERSION_MIN_IPHONEOS` sdk 8.4 → 13.0). It is a production patch and stays as it is. If this experiment refutes the UUID hypothesis, the SDK declaration is the next candidate (§7).

## 2. Independent variable

Exactly **16 bytes**: the `uuid` field of the executable's single `LC_UUID` (load command 8; command at file offset `0xBF8`, bytes `0xC00`–`0xC0F` of the thin arm64 slice).
- No production binary step overlaps it. The nearest is `safe-area.01` at `0xC1D`–`0xC1E`.
- Everything else stays byte-identical to the 4C.2.4B IPA: the other executable bytes, the dylib (`6a54d50e…`, version `4C.2.4B-1`, not rebuilt), the Info.plist (bundle ID, display name, `NSLocalNetworkUsageDescription`, file sharing), and the member list, order and attributes.

**New UUID (deterministic):** RFC 4122 version 5, with the original UUID as namespace and the bundle ID as name: `uuid5(58CC55C7-60CA-3196-B5D2-0C2AEB64B32B, "local.fupatch.mhfu.mhnet")` = **`CCC8302E-3FAC-5C3F-A2BE-E23DD4ED324A`**.
- It is reproducible and documented.
- It is specific to this bundle ID, so a different experimental identity would get a different UUID.

## 3. Proposed build procedure (after approval)

**1. Patcher, opt-in flag `--executable-uuid derive|<UUID>`.** The default and every profile are unchanged.
- It applies only to a thin arm64 `MH_EXECUTE` with exactly one `LC_UUID` (`cmdsize` 24) inside the load-command area.
- It refuses a UUID equal to the original one, a non-RFC 4122 value, a range overlapping any binary step, and fat or multi-UUID inputs.
- **Order:** 42 steps applied and verified, then the UUID written, then dylib injection (unchanged), then the existing output re-verification.
- The report shows the old and new UUID.
- **Tests:** synthetic Mach-O fixtures (default unchanged, derive, explicit, every refusal), plus a CLI check.

**2. Command** (output under the ignored `multiplayer/local/`). It reuses the 4C.2.4B dylib, so the diagnostics stay identical:

```bash
python3 -m mhfu_patch patch \
  --ipa "$HOME/Files/MHFU/MONSTER_HUNTER_FREEDOM_UNITE_for_iOS__CAPCOM___v1.00.11_iPhone4_Univ_os60_-Widow.rc334d_902.ipa" \
  --out multiplayer/local/stage4c2_4c/MHFU_mhnet_uuid_ipad.ipa --profile ipad-air-m2 \
  --inject-dylib multiplayer/local/stage4c2_4b/libmhnet_native.dylib \
  --bundle-id local.fupatch.mhfu.mhnet --display-name "MHFU MHNet" \
  --local-network-usage "MHFU MHNet connects to the PRO server you configured on your local network." \
  --executable-uuid derive
```

## 4. Binary integrity verification

| Check | Expected |
|---|---|
| Archive | `testzip` clean; member names, order and Unix attributes identical to the 4C.2.4B IPA |
| Members | Only `Payload/MH Unite.app/MH Unite` differs from the 4C.2.4B IPA |
| Executable vs 4C.2.4B (`04e9499e…`) | Exactly 16 differing bytes, all within `0xC00`–`0xC0F`. `otool -l` and `dwarfdump --uuid` (TN3178) show `CCC8302E-3FAC-5C3F-A2BE-E23DD4ED324A` |
| Reversibility | Restoring those 16 bytes gives `04e9499e…`. Reverting the injected command then gives production `6d7bab90…`, as verified before |
| Patch steps | 42 applied, checked against a reference `ipad-air-m2` build |
| Dylib | Byte-identical to `multiplayer/local/stage4c2_4b/libmhnet_native.dylib` (`6a54d50e…`) |
| Info.plist | Identical to the 4C.2.4B IPA (same three approved differences from production); no entitlements, `NSBonjourServices` or background modes |
| Uniqueness | `dwarfdump --uuid` on every local MHFU IPA: only the new IPA carries `CCC8302E…` |
| Previous artifacts | Original, production-variant, probe, 4C.2.3, 4C.2.4A and 4C.2.4B IPAs and dylibs unchanged |

## 5. Signing considerations

- Per TN3178 the signature covers the build UUID. The input's signature is already invalid after patching, and patcher output is always unsigned.
- The re-signer (the same tool and account as in the 4C.2.4B run) signs the app and `Frameworks/libmhnet_native.dylib` as usual. No entitlement is added.
- **Editing the UUID is unofficial** (Apple provides no tool), but it is a plain 16-byte data field. Effects on other subsystems are limited to identification. Crash symbolication of the game binary has no dSYM anyway.
- If the re-signer appends a bundle-ID suffix, the `info bundle_id` flags show it. The UUID is derived from the intended ID, not the runtime one.

## 6. Experimental controls

**Control (already observed):** the 4C.2.4B build on the same iPad shows no alert, `reason=3`, and the app is not listed.

**Held constant:**
- the iPad and iOS version;
- the Wi-Fi network and the PPSSPP server on the Mac;
- `mhnet.json` and the `lnprobe` marker;
- the re-signer and account;
- the bundle ID, display name and Info.plist;
- the dylib.

The working app and the probe app stay installed, unchanged. They carry the colliding UUID, which is the condition under test.

**Before the run** (read-only notes):
- the iOS version;
- the Local Network settings list, and whether any MHFU app appears in it.

**Install choice (decision for the operator):**
- **(a) Recommended:** delete "MHFU MHNet", install the UUID variant, then copy `mhnet.json` and `lnprobe` back. A fresh install is TN3179's way to reset an app's state.
- **(b)** Install over the existing app. This keeps the files, but leaves any state iOS associated with the old installation.

**Run** (separately authorized):
1. Launch, keep the app in the foreground, and enter hall 24000 once.
2. Note whether the alert appears, and respond as you choose.
3. Wait at least 10 seconds, then enter the hall once more.
4. Background the app and retrieve the log.
5. Check the Local Network list again.

## 7. Acceptance criteria

| Result | Conclusion |
|---|---|
| The alert appears and the app is then listed under Local Network, while the control showed neither | **UUID hypothesis supported.** If allowed: the second entry shows `lnprobe.end … "ready"` (`state=3`, `path=1`), `owner.joins started≥1` and no `owner.start_failure`. If denied: listed but off, and `reason=3` persists (still supports, since the alert is the variable) |
| No alert, not listed, `reason=3` as before | **The shared-UUID hypothesis is weakened, not refuted.** A unique UUID on this one app was not sufficient. That does not rule out every UUID-related privacy-state issue: state iOS may already hold for the shared UUID or for other installed apps, or identity factors besides the UUID. Other candidates move up: Next candidates: the pre-iOS 14 SDK declaration (header sdk 13.0, no `LC_BUILD_VERSION`), re-signing identity, or an iOS issue. Possible next steps, each separately approved: a minimal sideloaded test app built with a current SDK using the same re-signer; Settings > General > Transfer or Reset > Reset Location & Privacy (resets every app; operator's choice) |
| The app was not active, the iOS version or network changed, the log is missing `loaded "4C.2.4B-1"`, or the UUID check fails | **Inconclusive:** repeat with the controls restored |

**Consent:** the experiment only lets iOS present its normal alert. The user's answer is respected; there are no retries, and the probe stays opt-in.

**Outcome policy:** if the hypothesis is supported, every experimental build with its own bundle ID should get its own derived UUID by default (explicit flag, recorded in the report). Production builds stay unchanged.

## 8. Implementation and generated IPA

**Patcher (opt-in):** `--executable-uuid derive|<UUID>`, implemented in `mhfu_patch/exeuuid.py` and wired into `engine.patch` and the CLI.
- **Default unchanged:** the report has `executable_uuid: null` and the output is byte-identical (tested). No profile uses the option.
- **Validation:** the same strict thin arm64 `MH_EXECUTE` layout checks as dylib injection; exactly one `LC_UUID` with `cmdsize` 24 inside the load commands.
- **Refused:** a value equal to the current UUID; nil or non-RFC 4122 UUIDs; overlap with any binary step's replaced range; `derive` without `--bundle-id`; `--keep-fat` (only the arm64 slice would change).
- **Order:** the steps are applied and the step result SHA is verified, then the UUID is replaced and read back, then the dylib is injected; the output re-check uses the final slice SHA.
- **Report:** `executable_uuid {offset, old, new, method, slice_sha256}` and `final_slice_sha256`; the CLI prints `uuid : old -> new`.

**Tests:** `tests/test_exeuuid.py`, 9 tests on synthetic Mach-O fixtures:
- locate and apply (16-byte diff only);
- deterministic, identity-specific derivation, including the documented value;
- every refusal;
- request parsing;
- engine default unchanged;
- derive combined with injection, where only the UUID differs and the plist and dylib are identical;
- an explicit UUID;
- refusals write no output;
- an executable without `LC_UUID`.

Full Python suite: 220 tests OK (42 skipped, as before).

**Command (as run):**

```bash
python3 -m mhfu_patch patch \
  --ipa "$HOME/Files/MHFU/MONSTER_HUNTER_FREEDOM_UNITE_for_iOS__CAPCOM___v1.00.11_iPhone4_Univ_os60_-Widow.rc334d_902.ipa" \
  --out multiplayer/local/stage4c2_4c/MHFU_mhnet_uuid_ipad.ipa --profile ipad-air-m2 \
  --inject-dylib multiplayer/local/stage4c2_4b/libmhnet_native.dylib \
  --bundle-id local.fupatch.mhfu.mhnet --display-name "MHFU MHNet" \
  --local-network-usage "MHFU MHNet connects to the PRO server you configured on your local network." \
  --executable-uuid derive
```

| Item | Value |
|---|---|
| IPA | `multiplayer/local/stage4c2_4c/MHFU_mhnet_uuid_ipad.ipa`, 813,115,439 bytes, 14,205 members, SHA-256 `80831a0137470c0a9afadf23337c83d59d661e6413d415166dbce6d69130e760` |
| Executable | SHA-256 `a42486b238836f14de2d449268b2c75cee66ef93a916c3d83a768288d9b5d9d9` (8,593,744 bytes) |
| UUID | `58CC55C7-60CA-3196-B5D2-0C2AEB64B32B` → `CCC8302E-3FAC-5C3F-A2BE-E23DD4ED324A` (version 5, offset `0xC00`); `dwarfdump --uuid` and `otool -l` agree |
| Dylib | Reused, not rebuilt: `multiplayer/local/stage4c2_4b/libmhnet_native.dylib` (`6a54d50e…`, `4C.2.4B-1`), byte-identical in the IPA |

**Verification:**

| Check | Result |
|---|---|
| Archive | `testzip` clean, no duplicates |
| Patch steps | 42 applied (the reference `ipad-air-m2` build of the same input: 42/42, steps result `6d7bab90…`) |
| vs the 4C.2.4B IPA | Same member names, order and attributes; only the executable differs, by exactly 16 bytes within `0xC00`–`0xC0F`; restoring them gives `04e9499e…` |
| vs production | Restoring the UUID, the header counts and the 80 zero padding bytes gives production `6d7bab90…` |
| Info.plist | Identical to 4C.2.4B: bundle ID, display name, `NSLocalNetworkUsageDescription`, file sharing; no `NSBonjourServices` or `UIBackgroundModes` |
| SDK declaration | `LC_VERSION_MIN_IPHONEOS` identical (7.0, sdk 13.0); one `LC_UUID` |
| Entitlements and signature | No entitlement added; the stale signature blob is unchanged from the input; re-signing required |
| Uniqueness | Every other local MHFU IPA's arm64 executable carries `58CC55C7…` (the original's armv7 slice has `AB585F04…`); only this IPA has `CCC8302E…` |
| Previous artifacts | Original, baseline, phase 15-A, `ipad-air-11`, probe, 4C.2.3, 4C.2.4A and 4C.2.4B IPAs and dylibs unchanged |

## 9. Self-review (focused, by the implementing agent; not an independent audit)

**Verdict:** no blocking defect.

| ID | Finding |
|---|---|
| U1 | The UUID is derived from the *intended* bundle ID. If the re-signer appends a suffix, the UUID still differs from every other installation, so the variable is preserved |
| U2 | The established packaging verifier assumes that injection is the only difference from production, so it reports 74 differing bytes for this IPA. The full revert (UUID + injection) was checked separately and matches production |
| U3 | The option is CLI and engine only; the web UI does not expose it. That is intentional for an experimental flag |
| U4 | Editing the UUID is outside Apple's tooling (TN3178). The effect is limited to identification by subsystems that use it, and a crash-symbolication mismatch, which is irrelevant here (no dSYM) |
