# Optional MHNet binary integration

This source-only public candidate ships an empty package index and no runtime archive.
Ordinary patching remains the default. The public patcher never compiles, fetches,
or imports private MHNet source or history. A local explicit import supplies the
optional runtime. No build/import command publishes or changes Git refs.

## Package contract (API 1, native r8 ABI)

| Archive member | Purpose |
| --- | --- |
| `package.json` | SemVer, API/ABI, manifest/profile compatibility, runtime target, sizes and SHA-256 hashes, local release status |
| `runtime/libmhnet_native.dylib` | Stripped thin arm64 iOS runtime |
| `patches/overlay.json` | Existing guarded sparse executable patches, per-profile input/result hashes |
| `config/mhnet.json` | Runtime defaults |
| `config/servers.json` | Default public server selection; no custom endpoints or credentials |
| `config/mhnet-official-servers.json` | Attributed PPSSPP server metadata snapshot |
| `licenses/NOTICE.txt` | Provenance and unresolved release-review requirements |
| `licenses/ppsspp.txt`, `licenses/aemu.txt` | Reference license notices |

This is an exact allowlist: no extra paths, source, tests, internal docs, debug
files, research evidence, Git metadata, game images or IPAs. Archive SHA-256 must
be supplied explicitly by a trusted local exporter/operator. It is integrity
verification, not cryptographic publisher authentication. Do not accept a checksum
from an untrusted party as proof of origin.

Compatibility is deliberately narrow: exact ordinary manifest digest, all seven
ordinary profile result hashes, patcher API 1, native ABI `mhnet-native-r8-v1`,
arm64 iOS-device dylib identity (minimum OS no newer than iOS 12), config schemas,
and guarded overlay ranges/results. The official server metadata is pinned to its
reviewed public snapshot; changing it requires an explicit provenance-pin update.
Only `ipad-air-m2` and `iphone12-14` have MHNet overlays. All seven ordinary profiles
remain independently available. A change to the ordinary manifest or native hook
ABI requires a deliberately regenerated compatible overlay/package, rather than
silently bypassing validation. New runtime builds with the existing ABI need only
build/export/import, with a new package version.

## Import/update

From the public workspace, replace the two example values with the exporter output:

```sh
python3 tools/import_mhnet_package.py \
  --package /absolute/path/package-VERSION.zip --sha256 EXPORTER_SHA256
npm --prefix ui run build
```

Only `patches/mhnet-package/package.zip` and its generated index are managed. The
archive is validated before writes and is never extracted into the repository.
Duplicate/extra ZIP members, symlinks, traversal paths, excessive size, damaged
members, incompatible metadata/configs/overlays and wrong runtime targets fail
closed. Repeat imports of identical inputs do not write; updates replace the
single archive. Unexpected files in the managed directory cause rejection rather
than deletion. Run imports serially. An interrupted two-file update is rejected
by its digest on consumption; rerun import to repair it.

The browser distribution is rebuilt with Vite's `emptyOutDir`, so old generated
assets do not accumulate. The source archive and generated binary ZIP are ignored
by Git. The local generated browser JS/index also change and must be reviewed as
part of any later publication decision. Do not publish this local candidate.
The Pages workflow is manual-only. It runs `python3 tools/check_public_distribution.py`
before and after building, rejecting a nonempty package index, runtime archives,
unexpected generated files and unresolved assets. Local package imports do not
authorize publication; changing this source-only boundary requires separate approval.

A fresh checkout with an empty index/no installed archive builds and patches
ordinary inputs without any private repository or binary package access.

## Use

Python opt-in:

```sh
python3 -m mhfu_patch patch --ipa INPUT.ipa --out OUTPUT.ipa --profile ipad-air-m2 --mhnet
```

Without `--mhnet`, Python behavior is ordinary. In the browser select a supported
profile and explicitly check **Enable MHNet (local binary package)**. The option
is absent for unsupported profiles and defaults off. Package bytes are fetched
and rechecked only on opt-in. Installed archive integrity pins the browser assets
validated by the local importer; each payload and compatibility record is also
checked in the browser before composition.

Both patchers verify guarded patch bytes and final executable hashes. MHNet adds
only the runtime, bundled default configs/server list and local-network plist
notice. Runtime assets replace previous bundled copies; unrelated members,
application identifier/version and on-device Documents/configuration are retained.
Existing MHNet runtime defaults still use missing-only Documents provisioning.
Python and browser outputs can be used for subsequent package updates (binary
and XML plists are accepted). Outputs require normal iOS signing; these commands
are workflow documentation, not authorization to generate/release a live build.

## Offline verification

No game, public server or multiplayer session is launched. Tests use temporary
synthetic IPA containers and local executable fixtures, then delete their own
synthetic outputs. They do not emit a multiplayer-enabled IPA deliverable.

```sh
python3 -m unittest tests.test_mhnet_package -v
MHNET_BINARY_PACKAGE=/absolute/path/package-VERSION.zip \
MHFU_GOLDEN=/absolute/path/local-fixtures python3 -m unittest tests.test_mhnet_package -v
MHNET_BINARY_PACKAGE=/absolute/path/package-VERSION.zip \
MHFU_BROWSER_ORIGINAL=/absolute/path/mh_unite_original_arm64 \
MHFU_BROWSER_DISTRIBUTION=1 node --test tools/test_browser_mhnet.mjs tools/test_browser_phase17.mjs
```

The real-fixture Python test checks both supported profiles, asset refresh,
unsupported-profile rejection and untouched members. Without fixture variables it
is explicitly skipped; package adversarial tests still run. `local-fixtures` must
contain `mh_unite_original_arm64`; game binaries are never part of the package.
`npm ci --prefix ui` installs ordinary public build/test dependencies when needed.
The private export build command is in the private workspace's
`multiplayer/tools/binary_export/README.md`; it is intentionally not copied here.

## Release limitations

This pipeline does not authorize binary distribution, prove publisher identity,
perform physical acceptance or settle licensing. Current metadata explicitly
records `public_distribution_approved: false` and `license_review: required`.
Owner review of runtime/patch provenance, derivative-code obligations, source
availability, server metadata terms, attribution and rights is required before
public release. Included reference licenses are not a redistribution grant for
MHNet. Gameplay validation remains manual and separate. This implementation
changes neither native protocols nor the supported MHNet profile set.
