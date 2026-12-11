# Optional MHNet distribution assets

Supported profiles: `ipad-air-m2` and `iphone12-14` only. Current supported source is the exact
ARM64 executable pinned by patches/mhfu-ios.json; Japanese development is deferred. Other
device profiles keep their ordinary patch path and cannot enable MHNet.

The dylib is built from the accepted I8 r2 source plus missing-only provisioning. UIKit, seat
compatibility, diagnostics, LAN/relay and Phase2 ownership remain. Runtime label is retained
as `i8-seat-compatibility-2`; use the asset SHA256 in overlay.json to identify this distribution
build. It is not byte-identical to the manually accepted pre-provisioning dylib.

`overlay.json` pins the ordinary patch manifest, original slice, ordinary per-profile results,
accepted MHNet per-profile executables and asset hashes. It contains only sparse patch deltas,
not a complete executable. Browser hash checks and exact expected/replacement bytes remain
mandatory. UUID, load command and all15 observer hooks come from the accepted recipes. The
current dylib and official-list snapshot are the only binary/data assets added beyond JSON.
No game image, private capture, harness-generated guest code or GPL host implementation is
included. Server-list metadata originates from PPSSPP; see
multiplayer/native/mhnet/resources/README.md for provenance and upstream licensing attribution.
Do not infer new licensing for upstream metadata or distribute private input IPAs.

## Reproduce assets (maintainer, not gameplay)

Build `multiplayer/native/mhnet/build_ios.sh <private-output-directory>` first, then:

    python3 tools/prepare_mhnet_assets.py \
      --source-ipa /private/original-decrypted.ipa \
      --ipad-ipa /private/accepted-mhnet-ipad.ipa \
      --iphone-ipa /private/accepted-mhnet-iphone12-14.ipa \
      --runtime /private/output/libmhnet_native.dylib

The runtime input must match the reviewed distribution-build SHA256 pinned in the generator;
a different compiler output requires explicit release-pin review. Inputs remain private. The generator reads executable members only, applies existing patch
logic in memory, verifies pinned hashes and emits sparse deltas plus the runtime/config/list
assets here. It never creates an IPA or executes tests/gameplay. Identical inputs produce
identical asset JSON. Different compiler/SDK dylibs intentionally receive different hashes.
Then `cd ui && npm run build` publishes the existing browser patcher under mhfu_patch/web.
This is a static application build, not an IPA build or test run.

## Installation and first launch

Enable MHNet explicitly and choose a supported device. The patcher preserves the input bundle
identifier, version and device compatibility changes. It adds local-network usage text and
replaces existing bundle MHNet assets explicitly, including an outdated dylib. Device Documents
are never part of patcher rewrites. MHNet output is MHFU_MHNet_patched.ipa; it remains unsigned
and requires compatible whole-app signing. For save continuity, update in place under the same
bundle/signing identity; do not uninstall or silently substitute the experimental bundle ID.

On first launch, bootstrap creates MHNetConfig if needed and atomically publishes missing
mhnet.json and servers.json using no-replace links. Existing files, including invalid ones,
are preserved. Existing installations with mhnet.json but no profile store retain legacy LAN
selection. Fresh installations default to official:socom.cc with the bundled validated list,
TCP relay, PRO27312/relay27313/offset10000 and Hall01. Server availability is not guaranteed.
Existing MACs are untouched; the established identity loader generates a MAC only when absent.
No saves or diagnostics are edited/deleted. Invalid existing config remains fail-closed.

Outside a multiplayer session, hold three fingers for1.2 seconds to open MHNet settings. Change
LAN/internet profiles and Hall01–24 there; the actual native hall request is handled by the I8
next-session path. HTTPS refresh/cache fallback remains unchanged.

Already-MHNet input can be refreshed with MHNet enabled when its pinned executable is known.
Ordinary mode does not remove MHNet or guess at unknown executable variants: use the original
supported IPA when disabling/removing it. Cross-profile migration is subject to existing byte
and final-hash guards and is not claimed as accepted.

## Verification status

ARM64 dylib compilation and TypeScript/Vite build are compilation checks only. No tests,
full IPA generation, gameplay or first-install UI experiment was performed for this integration.
The prior I8 r2 manual acceptance does not establish this new distribution path. First-install
provisioning, upgrades with existing config/MAC/saves, both supported device profiles and the
unchecked ordinary path require separately authorized verification/manual acceptance.

## Checkpoint version difference

Native development source is public-membership-diagnostic-7. These browser assets remain
frozen at the I8 r2 + provisioning build described above; public-membership corrections and
r7 diagnostics have not been promoted. No asset regeneration occurred for this checkpoint.
