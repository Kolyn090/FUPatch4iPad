# Phase 18.5 — Embedded focus cursor correction

**Operator-confirmed physical correction: PASS.** The operator tested the Phase18
IPA and confirmed the focus cursor issue is fixed. This is a scoped confirmation;
individual white/red rendering, animation, touch and other physical regression
checks have not been separately confirmed. MHNet acceptance is unchanged.

The Phase18.5 offline implementation record below is retained. Its no-IPA/no-commit
statements describe that stage; Phase18.6 subsequently prepared one acceptance IPA,
and Phase18.7 promotes the accepted correction into the browser distribution.

Accepted Phase18 IPA:
`multiplayer/local/phase18/ipad-focus-cursor-r1/MHFU_mhnet_ipad_air_m2_focus_cursor_correction_r1_public_membership_r8.ipa`.
IPA SHA256: `60de029c0437d6d7e0612e72326e68b04ad2f8c553294ffd76068c84f7692619`.
Executable SHA256: `642103eb172b5190a8478671032f905d20765c710be8483d41eb2a56c3b8db29`.
This package is preserved as the physically verified baseline for the reported
cursor correction. The accepted Phase17 package and its evidence remain preserved.

## Resumed implementation state

The interrupted session left three untracked implementation/test files and private
candidate executable/helper files. Builder/manifest integration had not happened;
no passing regression logs existed. Those files were inspected and completed rather
than treating prior announcements as verification. The two pre-existing untracked
Ghidra focus scanners were preserved without edits.

The Phase17 accepted executable is pinned to
`379ffad6fa49a97552bdfb1cda28da6404074ae23c44a63d065d4615dc5ba6e1`.
Its accepted IPA and SHA remain as recorded in the Phase17 report:
`9f616ff38a942563aebe0087b4051b2c3940501ce5c6657f05d4988f8d907a42`.

## Reused Phase18.3/18.4 evidence

The Cockpit embedded producer at10036981C–1003698C8 maps geometries85–95 to eleven
0x70-byte descriptors beginning at Cockpit+2888. It calls original calculator
10039CFE0 twice, with unit multipliers for A and geometry multipliers for B.
It bypasses compact converter1003A35A4 and its accepted button hook.

| Geometry | Descriptor base | Purpose | Correction |
|---|---|---|---|
|85|+2888|Embedded rectangle|None|
|86|+28F8|Conditional target icon|None|
|87|+2968|First target icon|None|
|88|+29D8|Second target icon|None|
|89|+2A48|Red quarter1|A/B XY only|
|90|+2AB8|Red quarter2|A/B XY only|
|91|+2B28|Red quarter3|A/B XY only|
|92|+2B98|Red quarter4|A/B XY only|
|93|+2C08|White cursor|A/B XY only|
|94|+2C78|Consumer unresolved|None|
|95|+2CE8|Atlas579 target overlay|None|

Type97 anchors gain L/T through the existing safe-area helper. These five cursor
positions are subsequently used as relative offsets. Red offsets are added to an
already projected full-viewport position from10000BD60; white offsets are added to
anchored target-icon positions. Target-icon descriptors also own selection/touch
rectangles, so changing86–88 would affect unrelated behavior.

Original red interpolation intentionally retains LDRH, SUB, SCVTF, separate FMUL
and FADD, FCVTZS and low16-bit wrapping. When both negative endpoints share the
65536 bias it works as the original game intended, including its rounding. Inset
translation makes the left-quarter endpoints cross that wrapping boundary. No
renderer instruction, unsigned load or animation producer is changed.

The constructor's default descriptor writes are subsequently cleared by whole-
Cockpit bzero at100369480. Default atlas536 is therefore not surviving metadata.
Cursor atlases600/604 are supplied at rendering. Identified later copies read the
embedded records into stack descriptors; no later embedded write was found beyond
initialization. The sole direct initialization chain runs before the main update
loop. Indirect alias/lifecycle closure remains a static-analysis limitation.

## Hook, ownership and allocation

Hook **1003698BC–1003698BF**, expect `f7c20191`, replace `11d50414`.
Displaced instruction: `add x23,x23,#0x70`. Return **1003698C0**, whose original next
instruction increments the geometry pointer by0x80. Existing loop comparison and
branch remain at1003698C4/C8. The displaced increment executes once on every path.

Helper **10049ED00–10049EE27**,296 bytes, original guard296 zero bytes.
Assembly: `tools/asm/focus_cursor_hook.s`. SHA256:
`64f4c26102c57d45140b19fac2d7df76acd0515d189a580a0191aa9d24690d63`.

The independently audited capacity is10049ED00–10049EFFF,768 bytes. Original,
common baseline and accepted Phase17 bytes are zero throughout. Region SHA256:
`ef115a0e0c15cdc41958ca46b5b14b456115f4baec5e3ca68599d2a8f435e3b8`.
Actual Mach-O ownership is __TEXT, vm100000000, size618000, file offset0,
max/init protection5 (read/execute). The section is __const. Ghidra labels that
section non-executable; its metadata does not override the actual RX segment.

Saved matching-baseline Ghidra inspection found zero recognized incoming references
over all768 bytes. Function starts, unwind coverage, saved disassembly direct
references and raw64-bit pointer scans did not identify ownership/references there.
The566 existing manifest/MHNet range entries checked had no overlap. Recognized
static references cannot exclude every indirect access.

Accepted helpers remain disjoint: main49E900–49E9C7, gesture49EA00–49EA9B,
chat49EB00–49EB77 and shell49EC00–49EC67. The new helper occupies296/768 bytes;
the unused remainder is not patched. Both branches are aligned and within ARM64
unconditional branch reach. The final helper instruction at49EE24 is the guarded
return branch `a72afb17`.

At the hook x20 is the current geometry and x23 the current descriptor offset.
Primary-X base is [entrySP+18], primary-Y base is x25, alternate-X base x28 and
alternate-Y base x21. These pointers are established from the same Cockpit object.
Only exact loop offsets1C0/230/2A0/310/380, paired with their exact geometry-table
addresses, are accepted. Anchor must be97 and both multipliers exactly -1.0f.

The helper uses a0x70-byte (112-byte),16-byte-aligned private stack frame and saves/restores x8–x11,
complete q0–q2 and NZCV. Other GPR/SIMD registers are untouched, including LR.
There are no BL calls. All caller stack bytes at/above entrySP are preserved.
NZCV is preserved even though the following original comparison overwrites it.

## Coordinate implementation

Scale is read through the same verified GeResource GOT/singleton chain used by the
preceding original calculator: GOT100618158 → singleton slot → object+16D0.
That field is precisely what getter100359D8C returns.

For accepted records the helper computes, with float32 FMUL then FCVTZS:

```
A.x = trunc(scale * geometry[+10])
A.y = trunc(scale * geometry[+14])
B.x = trunc(scale * geometry[+40])
B.y = trunc(scale * geometry[+44])
```

Only descriptor halfwords+2C,+2E,+34,+36 are assigned. No fixed inset, no subtraction
from truncated coordinates and no geometry mutation. This matches original zero-
anchor semantics at the current scale and is absolute/idempotent. Dimensions,
metadata, source pivots/scales/orientation and visibility remain untouched.

Accepted iPad scale1.6, L141/T0, before → after (render coordinate units):

| Geometry | Primary XY | Alternate XY | Primary WH |
|---|---|---|---|
|89|77,-64 → -64,-64|-115,-256 → -256,-256|64×64 unchanged|
|90|141,-64 → 0,-64|333,-256 → 192,-256|64×64 unchanged|
|91|77,0 → -64,0|-115,192 → -256,192|64×64 unchanged|
|92|141,0 → 0,0|333,192 → 192,192|64×64 unchanged|
|93|137,-3 → -3,-3|333,192 → 192,192|128×128 unchanged|

White cursor X over target geometries86/87/88 changes316/399/476 →176/259/336;
Y470 and dimensions128×128 remain. At the first normal red interpolation step,
left/right X offsets change-9450/305 →-229/164. At t1 they change77/141 →-64/0.
The helper reproduces the unchanged zero-anchor renderer across the tested range,
including fractional rounding and final vertex/UV packing.

## Phase18.5 infrastructure and scope (historical offline checkpoint)

`build_ipad_patch.py` retains the pinned common input, now builds eleven guarded
steps, and exposes `build_focus_patch` for the two pinned Phase17 ordinary/MHNet
inputs. `build_steps(ui,gesture)` retains its nine-step historical interface when
no focus payload is supplied. The existing UI and gesture assembly files did not
change. Generated focus payloads are compared with the source manifest.

Only the existing ipad-air-m2 profile gets the two new steps; no new option or
device profile is added. All six iPhone profile definitions/results and all common
binary steps are identical to HEAD. Testing the helper under their scale/inset
values does not enable it for iPhones.

Source manifest hashes and dependent MHNet overlay metadata are updated. The
MHNet executable overlay steps, native source, dylib/config/server assets and
iPhone overlay are unchanged. Historical accepted Phase17 inputs can upgrade
through the existing intermediate-input mechanism. The existing asset generator
retains its pinned historical recipe and applies only the guarded cursor delta
after reconstructing Phase17 UI.

The committed/shipped browser bundle was not rebuilt or changed. Browser-source
verification bundles only the test engine into a temporary directory. Distribution
promotion remains separate from this offline implementation.

Ordinary candidate SHA256:
`f4c5b289602fd96f73ea5b9faa52742b54c94e0cb7a3b5718582ee14070e066b`.
MHNet candidate SHA256:
`642103eb172b5190a8478671032f905d20765c710be8483d41eb2a56c3b8db29`.

## Completed verification

- Applicable Python suites:229 executed,226 passed,3 existing skips,0 failures/errors.
  A subsequent targeted rerun of the37 builder tests also passed after removing an
  unnecessary assembler dependency from their mocked unit-test inputs.
- New isolated ARM64 harness:134,434 assertions PASS;11 profile/anchor producer
  cases,432 helper state/guard cases,851 red renderer cases and33 white renderer cases.
  Executes the original producer/calculator/renderers and actual quad generators;
  only packet-buffer host accessors are synthetic. No game entry point executes.
- All seven manifest profile values plus zero, fractional nonzero-top/asymmetric,
  small and large synthetic anchor/scale cases. All five corrected and six
  unaffected descriptors, whole-record comparisons and immutable source geometry.
- All normal1/7 animation states, additional fractions, nextafter endpoints,
  external-coordinate16-bit wraps and original vertical-culling boundaries. All
  four quarter orientations, actual vertex/UV bytes, RGB/alpha and dimensions.
- All31 GPRs,32 complete SIMD registers,SP and16 NZCV patterns; accepted records,
  six neighbors, mismatched addresses/offsets/types/multiplier bits, caller stack,
  exact four-halfword write footprint and repeated producer initialization.
- Existing isolated button/converter harness:13,194 assertions PASS, preserving
  hamburger/chat/shell/bottle/shared behavior, geometry84 exclusion and gesture bytes.
- TypeScript profile tests7/7 PASS; full source TypeScript check PASS.
- Browser-source engine tests6/6 PASS: all ordinary profiles, exact new iPad
  MHNet executable, unchanged iPhone MHNet result, ordinary-to-MHNet upgrade,
  accepted Phase17 MHNet upgrade and corrupted runtime-asset rejection.
- Whole-image Phase17 comparison:271 changed bytes, entirely inside the two
  guarded ranges (300 bytes total). Every other executable byte is identical.
  Original-source manifest application equals common-baseline builder output;
  optional overlay composition equals the incremental accepted-baseline result.
- All four MHNet asset hashes and unchanged overlay step bytes verified. Dylib SHA
  remains2932e9eed64970be6a43d4c2bac355cee4b86361826ef4c2b864b86265a59037.

Private reports, helper/coordinate-only patch payload and test logs are under
`multiplayer/local/phase18/focus-cursor-r1`. No IPA was generated. Standard packaging
unit tests/browser tests use temporary synthetic ZIP fixtures, not a delivered app.

## Phase18.5 failed attempts, skipped checks and limitations

- Initial resumed Python focus test failed because source manifests were not yet
  integrated; corrected and included in the passing suite.
- Initial ARM64 harness compilation failed on C++ tokenization of `0x28BE+ordinal`;
  spacing corrected; the final harness compiles with -Wall -Wextra -Werror.
- Full Python discovery executed229 tests with3 skips but had one API class-setup
  error: sandbox denied binding127.0.0.1. The applicable rerun excludes its18 tests;
  they remain unverified here. No elevated server execution was attempted.
- Three existing skips: missing1.00.186 fixture and two opt-in real-IPA E2E tests.
  No full-IPA E2E, packaging acceptance, physical or multiplayer experiment performed.
- At the Phase18.5 checkpoint physical cursor acceptance was PENDING; the later
  operator confirmation above supersedes only that status. Geometry94 consumer and exhaustive indirect
  alias/lifecycle closure remain unresolved. Geometry95's separate atlas579 offset
  behavior is deliberately unchanged and may remain displaced.
- MHNet physical acceptance remains unchanged; these offline checks do not promote it.

The operator confirmation does not separately establish white selection over every
target icon, each red acquisition/animation case, or unrelated physical UI regressions.
Those individual checklist items remain unconfirmed; no additional experiment was
performed by the agent.

## Phase18.5 working-tree inventory (historical)

Ten modified files:

```
docs/PROJECT_HANDOFF.md
patches/mhfu-ios.json
patches/mhnet/overlay.json
tests/test_build_ipad_patch.py
tests/test_chat_layout.py
tests/test_engine.py
tests/test_manifest.py
tools/build_ipad_patch.py
tools/prepare_mhnet_assets.py
tools/test_browser_phase17.mjs
```

Four new Phase18 files:

```
docs/phases/research-phase18-focus-cursor.md
tests/focus_cursor_unicorn.cpp
tests/test_focus_cursor.py
tools/asm/focus_cursor_hook.s
```

Pre-existing untracked `tools/ghidra/FindFocusCursorAtlas.java` and
`tools/ghidra/FindFocusCursorFields.java` remain untouched. Nothing staged or committed.

## Phase18.7 — acceptance and browser distribution promotion

Operator report confirms the focus cursor issue is fixed in the preserved Phase18.6
IPA. Physical acceptance is PASS for that reported correction only. No individual
physical regression checklist item is promoted; MHNet acceptance remains unchanged.

The existing `npm run build --prefix ui` workflow rebuilt the shipped browser.
`mhfu_patch/web/index.html` now references `assets/index-96UMujCQ.js`, replacing the
obsolete `index-BhINfW1I.js`. Styles, native MHNet dylib and official-server asset
bytes are unchanged. There is no UI-source change, extra option, new profile or
new runtime/configuration behavior. Both rebuilds produced exactly the same five
output filenames and byte hashes. Entry JavaScript SHA256:
`c9482bb4027a6be970d75dc8dc8c0b88c3f55c7dca656985de7f1891e3f1348d`.

Fresh verification for promotion:

- Applicable Python:229 executed,226 passed,3 existing skips,0 failures/errors.
- Full discovery retried the18 HTTP API tests, but their shared class setup again
  failed because binding127.0.0.1 was denied (EPERM). They remain blocked, not passed.
- Existing skips remain the absent1.00.186 fixture and two opt-in real-IPA E2E tests.
- New isolated ARM64 harness134434 assertions PASS; original button/converter
  harness13194 assertions PASS. These ran freshly within the Python suites.
- TypeScript profile tests7/7 PASS; TypeScript production compilation PASS.
- Browser-source tests6/6 PASS. Actual generated-distribution tests6/6 PASS, using
  the shipped minified engine itself, not another source build. A test-only loader
  discovers bindings from its AST, omits only module-preload/React mounting, and
  executes unchanged engine functions. Asset requests read the shipped files.
- Both modes independently pin ordinary iPad executable SHA256 to
  `f4c5b289602fd96f73ea5b9faa52742b54c94e0cb7a3b5718582ee14070e066b`,
  and MHNet iPad SHA256 to
  `642103eb172b5190a8478671032f905d20765c710be8483d41eb2a56c3b8db29`.
  They check all six unchanged iPhone results, iPhone MHNet result, authorized
  executable ranges, accepted Phase17 upgrades and corrupted-asset rejection.
- Manifest digest, compiled focus payload, existing profile applicability and all
  MHNet asset hashes/overlay payloads remain consistent. Two complete shipped
  builds are byte-identical across all five files. Git whitespace/diff checks pass.

Only Phase18 implementation, regression tests, documentation, source manifests and
the required generated JavaScript/index replacement are included in the authorized
commit inventory. No local IPA/executable/log/probe artifact or Ghidra scanner is
included. The final inventory adds `tools/load_browser_distribution.mjs` and the
three generated-distribution paths to the historical14-file inventory above.
Private logs and build hash manifests are preserved under
`multiplayer/local/phase18/browser-promotion-r1`. No additional IPA or physical
experiment was performed for distribution promotion. No push is authorized.

Commit disposition: **BLOCKED by execution permissions**, not a verification
failure. After complete diff review and applicable verification, staging the exact
18-file inventory failed because the sandbox denied creating `.git/index.lock`.
The request for elevated execution was automatically rejected by the session's
approval policy. No file was staged, no commit was created, and no push occurred.
The reviewed implementation and generated distribution remain in the working tree;
the two pre-existing untracked Ghidra scripts remain untouched.
