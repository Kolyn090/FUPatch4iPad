# Phase 17 — Shell and bottle buttons

**Physical acceptance: PASS — user report, December 11, 2026.**
The shell and bottle button corrections were physically tested on iPad Air M2;
the user confirms both are fully working. Phase17 is the new physically verified
UI baseline, retaining the accepted Phase16 chat and earlier UI corrections.
This is UI acceptance only; MHNet acceptance status is unchanged.

## Accepted IPA and preserved baseline

- IPA: `multiplayer/local/phase17/ipad-shell-bottle-r1/MHFU_mhnet_ipad_air_m2_shell_bottle_correction_r1_public_membership_r8.ipa`
- IPA SHA-256: `9f616ff38a942563aebe0087b4051b2c3940501ce5c6657f05d4988f8d907a42`
- Executable SHA-256: `379ffad6fa49a97552bdfb1cda28da6404074ae23c44a63d065d4615dc5ba6e1`
- Included MHNet runtime: `public-membership-diagnostic-8`; acceptance unchanged.
- Bundle identifier: `local.fupatch.mhfu.mhnet`; device family `[1, 2]` preserved.

The existing IPA was retained in place and its SHA-256 rechecked against the
packaging report when recording acceptance. No rebuild, implementation change,
new test execution, installation, agent-operated experiment, commit or push was
performed for this documentation update. The original delivery report's PENDING
status records the pre-test packaging checkpoint and is superseded for UI acceptance
by this user report; its package hashes and integrity evidence remain preserved.

## Independent static verification

Original ARM64 SHA256: `cfd125beb07d3cd8bd39775e9cd872dbabbaa4793982543c53c209e5988eb39a`.
Common baseline: `25ff0f7ea91f58b2e1531080d9a9c55e9363f7a66031b1da89abf193826f92b4`.
Initializer 10039D81C–1003A327C and the 25-entry pointer table 100730AE8 are
byte-identical between the original and common baseline. Addresses here are unslid
hexadecimal; layout/slot/index quantities are decimal unless explicitly hexadecimal.

The complete initializer constant-store reconstruction yields **339 compact records
in 25 layouts**. The complete machine-readable inventory, including signatures,
geometry types and touch fields, is `tests/fixtures/ui_layout_inventory.json`.
The exact relevant inventory is:

| Layout | Slot | Button | Compact address | Atlas A/B |
|---|---|---|---|---|
|0|1|Bottle|106103820|530/530|
|3|1|Bottle|1061045A0|530/530|
|4|1|Shell|106104A20|529/529|
|15|1|Bottle|106107460|530/530|
|16|1|Shell|106107860|529/529|
|17|1|Shell|106107C60|529/529|
|18|1|Shell|106108060|529/529|
|19|1|Bottle|1061082A0|530/530|
|20|8|Bottle|1061086A0|530/530|

These nine are the only initialized references to geometry 2, either atlas 529/530,
or ID 400 hexadecimal. All have flags 10000001 hexadecimal and touch dimensions 51×81,
offsets 0/0. The preliminary inventory has no discrepancy.

The original atlas bytes at 10072F9C8 and10072F9D4 independently match the supplied
12-byte descriptors exactly. Geometry2 is 1061008E0, stride 80 hexadecimal from
1061007E0. The initializer stores at 10039D8B8–10039D8F0 establish type 99,
X −51/Y 196, dimensions 51×81, multipliers 1/1, alternateX−51/Y16 and dimensions 51×81,
pivots 25.5/40.5, orientation 0. No atlas or initializer bytes change.

## Runtime substitutions and scope

Runtime substitutions exist; the static atlas label is not a permanent weapon-state
identity. Examples 100360AA8–100360AB4 and100360E70–100360E7C set active slot1 to
529/529 after selecting layout0;100361260–10036126C sets 530/530. Similar substitutions
occur at 100361D9C,1003621B0,1003625C0,100364C20,100364F10,1003655C8/100365600 and
100365CD4/100365D0C. They use 1003A464C, which writes only the active descriptor's
atlas fields+14/+18. Adjacent setters change active ID, visibility and flags.
They do not change the compact source records or recalculate their rectangles.
Thus a converted bottle record can subsequently render shell artwork with the same
corrected rectangle; the compact signature continues to identify its source.

No additional geometry mutation requiring a patch was identified in the inspected
initializer, converter, weapon-layout setup and active-atlas setter paths. This is
bounded static coverage, not a claim that every indirect write is impossible.
All nine owners of geometry 2 are intended targets. Unrelated records are rejected;
the initializer/global scale, substitutions and weapon actions remain untouched.

## Matcher and assignments

The matcher requires ID 400 hexadecimal, atlas 529/529 **or**530/530, geometry index 2,
flags 10000001 hexadecimal, and geometry type 99. Mixed pairs are rejected. Full flags
are checked exactly: subtract 1, rotate right 28 bits, compare 1; rotation is bijective,
so no additional flag combination is admitted.

Absolute assignments match accepted chat: X 12.5 (`41480000`), Y 247.5 (`43778000`),
width 76.5 (`42990000`), height 121.5 (`42F30000`), and matching compact touch dimensions.
Unit multipliers and the common type 99 anchor align the right edges with hamburger.
The source gap is 247.5−(106+121.5)=20. Alternate fields, pivots, orientation, scales,
touch offsets, flags, IDs and activation semantics remain unchanged. Repetition is
idempotent. Original converter/calculator instructions still generate A/B/C.

## Allocation and exact incremental changes

Existing hook 1003A35D0 and return 1003A35D4 are unchanged. The 200-byte main helper at
10049E900 and 156-byte gesture helper at 10049EA00 are byte-identical to Phase16.
Within the existing 120-byte chat helper, **only10049EB04–10049EB07 changes**: its
initial ID-mismatch branch now reaches the shell/bottle matcher. Accepted chat
checks/stores/return remain identical; geometry84 remains rejected.

New matcher: **10049EC00–10049EC67,104 bytes**. It branches back to the existing
chat assignment block at 10049EB48, avoiding duplicate write logic. Final return
still executes the original signed LDRSW x8,[x4] at 10049E95C and returns through
10049E960 to 1003A35D4. Only w8 is scratch, stack untouched. The following original
CMP overwrites NZCV before its consumer.

The full 256-byte candidate 10049EC00–10049ECFF was independently checked before
allocation: original/common bytes all zero; saved matching-baseline Ghidra analysis
reports zero incoming recognized references and zero function ownership. A temporary
read-only project copy was used. Installed Ghidra 12.1.4 could read the saved project;
the formerly used12.2 installation was absent. Original project files were untouched.
Actual Mach-O __TEXT mapping is read/execute (max/init5), despite Ghidra's non-executable
__const metadata. Four-byte alignment and branch ranges are valid. No overlap with
main/chat/gesture/common/device/MHNet ranges. Static recognized references do not
rule out every indirect access.

Assembler output 872 bytes includes deliberate gaps; builder emits only 200-byte main,
120-byte chat and 104-byte shell ranges, leaving gesture/gaps untouched. Builder guards
nine ranges totaling 600 bytes from the common baseline; iPad profile has 44 effective
ranges. New source/result and original-byte guards remain enforced.

Ordinary iPad result:
`57ffbfe089f11d0691ad3ee950317431810601b1de51879c2e8452d40e54918d`.
Current optional MHNet r8 result:
`379ffad6fa49a97552bdfb1cda28da6404074ae23c44a63d065d4615dc5ba6e1`.
Only dependent hash metadata and the UI-only packaging recipe change; MHNet executable
patch payloads, runtime/config assets and iPhone profiles remain unchanged. No package or browser bundle was generated during the offline implementation.
Subsequent authorized packaging produced the accepted Phase17 IPA listed above;
the previously delivered Phase16 IPA is also preserved.

## Actual verification results

- Full Python discovery: **233 tests run,191 passed,42 skipped,0 failures/errors**.
  Skips are existing environment-gated golden-image/real-IPA/E2E checks; the new
  private-baseline/helper/Unicorn checks executed. Counts are from this phase.
- TypeScript profile tests: **7 passed**, fresh compilation to temporary output.
- Isolated original ARM64 checks: **13,194 assertions passed**. The expanded matrix
  includes both accepted shell/bottle signatures, all 16 incoming NZCV patterns,
  signed displaced-load and general/SIMD/SP preservation. Both shell/bottle original
  converter outputs equal chat A/B/C rectangles across repeated conversion.
- Nine actual inventory records accepted; strict ID/atlas/geometry/type/flags and
  mixed-pair rejections pass. Every other initialized compact record is checked
  unchanged unless it belongs to an already accepted pre-existing correction.
- Whole-record tests preserve alternate fields, offsets and all unapproved bytes.
- Full-image comparison against Phase16 proves every difference lies exclusively in
 10049EB04–10049EB07 or10049EC00–10049EC67. Full original-source manifest application
  equals common-baseline builder output; all guarded ranges and hashes verify.
- Existing hamburger/chat/shared-button/gesture regressions pass. Existing optional
  overlay payloads compose with the new UI; runtime/config asset hashes verify.

Reproduce Python: `.venv/bin/python -m unittest discover -s tests -t . -q`.
TypeScript: compile tools/test_profile_info_changes.ts with the existing tsc to a
scratch CommonJS directory, then node --test with ui/node_modules on NODE_PATH.
Private verification records are preserved under multiplayer/local/phase17.

## Historical physical acceptance procedure

After separately authorized IPA preparation, the user should test both a shell
weapon layout and a bottle weapon layout, including weapon/state transitions that
swap their artwork. Check size, right alignment, 20-unit intended gap, clipping,
center/edge taps and correct shell/bottle actions. Repeat menu cycles, weapon switches
and restart. Confirm hamburger/chat/shared controls and normal gameplay remain intact.
No debugger interaction or timed coordination is required. This was the proposed
procedure before the manual run. The user subsequently confirmed both buttons
fully working on iPad Air M2: **physical acceptance PASS**. No additional per-step
measurements or broader MHNet acceptance are inferred from that report.

## Browser integration and local commit preparation

Phase17 is automatic in the existing ipad-air-m2 profile, with no separate option.
Its ordinary result remains57ffbfe089f11d0691ad3ee950317431810601b1de51879c2e8452d40e54918d;
with the existing optional MHNet r8 overlay it remains the accepted executable
379ffad6fa49a97552bdfb1cda28da6404074ae23c44a63d065d4615dc5ba6e1.
Source manifest note now records physical verification; the dependent overlay's
base-manifest digest was refreshed. Payloads and executable hashes did not change.

The existing TypeScript profile/patch architecture already imports these manifests.
No extra UI option or new runtime patching path was needed. The Vite build refreshed
web/index.html and replaced index-DpOgbQXg.js with index-BhINfW1I.js. Styles, MHNet
dylib and official server asset bytes are unchanged. No networking code/configuration
was changed, and MHNet multiplayer acceptance status is unchanged.

Fresh verification for browser integration:

- Vite/TypeScript production build PASS.
- Python discovery with available golden binaries first attempted the full suite;
  the HTTP API class setup was blocked by sandbox localhost bind denial (EPERM).
  The remaining applicable suites were run explicitly:215 tests,212 passed,3 existing
  environment-gated skips (missing1.00.186 fixture and opt-in real-IPA E2E),0 failures.
- All7 TypeScript profile tests PASS.
- All5 new Vite-bundled browser engine tests PASS: all seven ordinary device profiles,
  exact iPad MHNet executable equality with the preserved accepted image, unchanged
  iPhone MHNet result, ordinary-executable upgrade with supported binary plist input,
  and rejection of corrupted MHNet asset downloads. Unrelated fixture members and
  executable bytes outside authorized profile ranges remain identical.
- The optional MHNet preparation function and asset fetch integrity guards run in
  the Vite-bundled test, using Node's browser-compatible Blob/fetch/WebCrypto APIs;
  no interactive browser click or manual gameplay claim is made.
- Original ARM64 helper/converter regressions freshly pass13,194 assertions, including
  hamburger/chat/shared/shell/bottle behavior, geometry84 rejection and gesture bytes.
- All six iPhone profile definitions, common patch steps, MHNet executable overlay
  steps and shipped runtime/configuration asset hashes equal their pre-change values.

Reproduce browser engine tests with node --test tools/test_browser_phase17.mjs;
provide MHFU_BROWSER_ORIGINAL and MHFU_BROWSER_ACCEPTED_EXE when private image paths
differ from the documented local defaults. Private outputs/results remain under
multiplayer/local/phase17/browser-integration, outside Git.

Existing limitation found during verification: browser output Info.plist is XML,
but the existing input parser supports binary plists only. Directly feeding such
an output back to the browser is unsupported without normalizing the plist first.
Original supported binary-plist input produces the exact accepted executable, so
there is no executable-hash discrepancy. This existing packaging limitation was
not changed as part of the layout correction.

Scope review excludes the pre-existing App.tsx edit that changes the MHNet checkbox
default from false to true. Its working-tree bytes and previous generated assets
were backed up and preserved; the committed production build uses the prior committed
App source with only the reviewed manifest/payload changes. The unrelated FindChatAtlas
script remains untracked. No private IPAs, decrypted images, logs or saves are included.
The Phase16 prerequisites and their tests/documentation are included because Phase17
reuses its matcher, assignments and extension infrastructure.

### Commit disposition

The requested local commit could not be created: Git failed to create
.git/index.lock with Operation not permitted under the filesystem sandbox.
Nothing was staged, no commit SHA was produced, and nothing was pushed.
The exact22-file pathspec and local commit commands are preserved in
multiplayer/local/phase17/browser-integration/commit-files.txt and COMMIT_COMMANDS.md.
Unrelated working changes and all accepted IPAs remain preserved.
