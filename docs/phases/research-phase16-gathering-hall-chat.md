# Gathering Hall chat correction — December 11, 2026

Status: implemented; offline verification PASS. The user confirmed the chat correction
physically verified before Phase17; it is retained in the accepted Phase17 UI baseline.
The investigation and offline implementation record below describes the earlier checkpoint;
subsequent authorized packaging and acceptance are recorded in the Phase17 report.

## Verified component ownership

Original ARM64 fixture SHA256:
`cfd125beb07d3cd8bd39775e9cd872dbabbaa4793982543c53c209e5988eb39a`.
Common patched baseline SHA256:
`25ff0f7ea91f58b2e1531080d9a9c55e9363f7a66031b1da89abf193826f92b4`.
Relevant initializer, converter, calculator, renderer and input-handler bytes agree
between them. Baseline screen-anchor initialization already calls the safe-area helper.
Addresses below are hexadecimal and unslid; component IDs, atlas values and flags
in the signature table are hexadecimal, while indices and slots are decimal; record addresses are writable image data, not fixed heap pointers.

Constant-store reconstruction of initializer 10039D81C enumerated339 records across
the complete 25-entry pointer table100730AE8. Exactly two reference atlas 528;
geometry 83/84 are referenced only by these respective records in those tables.
This is bounded table exclusivity, not proof against all dynamic accesses.

| Field | Layout21, slot 12 | Layout23, slot 19 |
|---|---|---|
| Layout base | 106108720 | 106108CA0 |
| Compact record | 106108A20 | 106109160 |
| ID / atlas A / atlas B / flags | 800 / 210 / 210 / 10001 | 800 / 210 / 210 / 10001 |
| Geometry index / address / type | 84 / 1061031E0 / 97 | 83 / 106103160 / 99 |
| Original X / Y / width / height | 0 /106 /51 /81 | -51 /196 /51 /81 |
| Scale X/Y; pivot X/Y | 1/1;25.5/40.5 | 1/1;25.5/40.5 |
| Alternate X/Y; width/height | -51/16;51/81 | -51/16;51/81 |
| Render orientation byte+70 | 1, horizontal texture reversal | 0 |
| Implementation changes | None | Approved primary geometry and compact dimensions |

Types97/99 select top-left/top-right screen anchors. Both records originally have
compact width51/height81 and touch offsets0/0. Their stride is40 hex; active
descriptor stride 70 hex; geometry stride 80 hex. The tables reside in zero-initialized
DATA.common and are constructed by executable stores, explaining failed static
record-byte searches.

Geometry83 stores:10039EFD0–10039F030; geometry 84:10039F034–10039F074.
Compact21/12 stores:1003A2D6C–1003A2D90; compact23/19:1003A31C0–1003A31E4.
Layout21 has13 records and sentinel106108A60; layout 23 has20 and sentinel1061091A0.
The unchanged atlas descriptor is10072F9BC.

Menu opening10037DBB0 calls1003A49A0, selecting layout 21 and explicitly hiding
chat slot 12 and hamburger slot 11 via descriptor+6C. Menu close reaches100230258,
selecting layout 23; that function conditionally shows chat slot 19 through the
original predicates. The correction changes neither path nor visibility.

Historical correction:1061037E0 belongs to layout 0 slot 0; the layout 23 hamburger
is106109120, slot 18. Phase11 retains its original candidate as historical context
with this corrected attribution.

## Approved geometry and implementation

| Field | Address relative to selected record | Absolute assigned value / float32 bits |
|---|---|---|
| Primary X | geometry+10 | 12.5 /41480000 |
| Primary Y | geometry+14 | 247.5 /43778000 |
| Primary width | geometry+20 | 76.5 /42990000 |
| Primary height | geometry+24 | 121.5 /42F30000 |
| Touch width / height | compact+20/+24 | 76.5 /121.5 |

X12.5 is copied from the existing hamburger correction. Same type 99 anchor,
unit multipliers and equal widths give equal right edges. The approved gap is
247.5−(106+121.5)=20 source units. Float encodings were independently checked with
Python float32 packing before assembly. Source units are not screenshot pixels.

The user observes that the existing visible chat does not overlap the corrected
hamburger. Y 247.5 is an intentional new placement decision; it does not establish
or repair an observed original overlap.

The existing shared-button ID-mismatch branch at 10049E968 now targets the separate
chat matcher at 10049EB00. The other 196 bytes of the 200-byte main helper are
identical to Phase15-A.
The entire hamburger path, shared-button accepted path, original instruction at
10049E95C and return branch at 10049E960 remain fixed.

The chat matcher requires all six approved conditions: compact ID 800, atlas 210/210,
geometry 53 hex, flags 10001, and geometry type 63 hex. Flags are checked using
SUB w8,#1 then CMP w8,#10,LSL#12, an exact 32-bit equality test. No runtime record
pointers are hardcoded. Geometry 84 fails before any write.

The matcher assigns exactly six absolute fields. Scales, pivots, alternate fields,
touch offsets, orientation, anchor type, identifiers, flags and all other bytes
remain unchanged. Repeated conversion is idempotent.

## Extension ownership and control flow

| Allocation | Half-open address range | Bytes |
|---|---|---:|
| Existing layout helper | 10049E900–10049E9C8 | 200 |
| Existing gesture helper | 10049EA00–10049EA9C | 156 |
| New chat extension | 10049EB00–10049EB78 | 120 |

The assembler uses .org 0x200 hex to resolve local branches without moving existing
instructions. Its 632-byte output includes 312 zero gap bytes. The builder emits
only the 200-byte main range and 120-byte extension; it never patches that gap.

Independently checked 124 bytes from 10049EB00 through 10049EB7B in both the original
and common baseline: all zero. The chosen 120-byte subset is four-byte aligned,
inside the previously identified zero run 10049E8E4–10049EFFF. Current common,
device and MHNet patch ranges do not overlap it.

A read-only copy of the saved FUPatch4iPad21 Ghidra project reports matching
baseline SHA256, zero recognized incoming references, zero instruction ownership
and zero function ownership throughout the 124-byte candidate. No Mach-O function
starts, data-in-code entries or aligned absolute 64-bit pointers point into it.
Ghidra labels its __const block non-executable; actual Mach-O __TEXT max/init
protections are both 5 (read+execute), so segment mapping permits instruction fetch.
This metadata distinction is explicit; zero bytes and absent recognized references
cannot exclude every possible indirect reference.

All branches are aligned and in range. The changed conditional branch reaches
10049EB00; extension exits target 10049E95C, then the unchanged displaced
LDRSW x8,[x4] and branch return to 1003A35D4. Only w8 is scratch; no stack use,
extra calls, pointer-register or SIMD clobbers. The original CMP at 1003A35D4
defines NZCV before its consumer; helper-produced flags are dead.

## Builder, manifest and distribution

Builder: 8 guarded ranges totaling 496 bytes from the common baseline. Production
iPad profile: 43 effective ranges, including 36 common ranges and 7 additional
profile ranges; the horizontal-origin override remains inside common safe-area.34.
Every original-byte guard and both source/result hash checks remain enabled.

Ordinary corrected iPad SHA256:
`2f944cce26669c59dfb5c32a3d14af1c0398230f6d14fee695ad7d3b308ed079`.
Optional r8 distribution result carrying the same UI correction:
`d55d8d5292db741b6da60205a27a1b9931979c5eeb0acf2a496fca96028b3447`.

The optional overlay pins the base manifest and iPad executable hashes. Exactly
those three metadata values change; all overlay patch steps, runtime/configuration
assets and the iPhone overlay stay identical. The packaging generator verifies its
historical r8 target first, then applies the guarded four-byte dispatcher change
and 120-byte extension. No networking, membership, multiplayer or MHNet runtime code
changes. All six iPhone profiles and common binary steps remain identical.
Browser bundles were not rebuilt; their pre-existing working changes are preserved.

## Offline verification

Final result: **95 Python tests PASS, 7 TypeScript profile tests PASS, and
11,034 isolated ARM64 assertions PASS; no skips in the executed suites.**

Commands (no IPA generation):

    .venv/bin/python -m unittest tests.test_ipad_helpers tests.test_build_ipad_patch tests.test_arm64_encoding tests.test_manifest tests.test_chat_layout -v

Private-image checks use MHFU_UI_BASELINE or the existing sibling analysis baseline;
isolated converter checks additionally use the installed Unicorn library selected
by UNICORN_PREFIX. No dependencies were installed.

Coverage includes exact acceptance; geometry 84 and all signature-field mismatches;
flags mismatches; exact float values; equal right edges; 20-unit source gap;
whole-record preservation; repeated conversion; hamburger and all four shared-button
indices; old main-helper hash with only the dispatcher instruction restored;
gesture bytes; discontiguous range boundaries; original-byte rejection; and
whole-image preservation outside guarded ranges. Original-source manifest application
equals common-baseline builder output byte-for-byte.

Isolated Unicorn execution uses original converter 1003A35A4 and calculator 10039CFE0,
synthetic records/anchors and a stub scalar getter returning 1.5. It does not execute
the initializer, application entry point, rendering loop, gameplay or networking.
All 16 incoming NZCV combinations and 10 accepted/rejected signatures are compared
against the original displaced instruction and following CMP: 31 general registers,
SP, 32 SIMD registers and resulting NZCV agree. Negative geometry type tests confirm
the signed displaced load. Converter output A/B/C is identical on repeated chat
conversion, right edges align with hamburger, and geometry 84 records/descriptors
match the unpatched converter. Result: 11,034 isolated ARM64 checks PASS.

The in-memory overlay test proves unchanged MHNet steps compose with the new UI,
reconstructs the pinned historical r8 image, reproduces the guarded UI upgrade,
and verifies every shipped runtime/configuration asset hash.

The packaging-oriented engine test's expected iPad hash is updated, but that test
was not run because it creates synthetic IPAs. Physical presentation, edge-touch
delivery and runtime lifecycle remain unverified by offline checks.

## Proposed manual acceptance, after separately authorized IPA preparation

1. Keep the current app identity/saves and prepare a uniquely named diagnostic IPA.
2. User launches normally and enters the Gathering Hall. Compare chat/hamburger
   right edges, intended gap, size and clipping.
3. Open/close the menu repeatedly. Verify original hide/show predicates and no
   visible change to the layout 21 chat presentation or unrelated controls.
4. Tap chat center and usable edges; open, use and dismiss chat normally.
   Verify hamburger taps and shared bottom-row buttons still work.
5. Restart and repeat the ordinary chat/menu checks.

Any later passive diagnostics must support normal play without debugger interaction,
timed coordination or automated input, and must preserve all existing evidence.
Residual risks: unrecognized dynamic cave/data references, device-specific projection
and integer rounding, edge-touch delivery, and presentation/interaction changes that
only physical observation can establish.

## Changed files

- tools/asm/ui_layout_hook.s — separate strict chat matcher and dispatcher target.
- tools/build_ipad_patch.py — discontiguous emission, guards and ordinary result pin.
- patches/mhfu-ios.json — iPad helper payload, chat range, feature and result hash.
- tools/prepare_mhnet_assets.py — guarded UI-only upgrade of historical r8 input.
- patches/mhnet/overlay.json — three hash metadata values; patch payloads unchanged.
- patches/mhnet/README.md — explain that distribution metadata dependency.
- tests/test_ipad_helpers.py — assembled matcher, preservation and idempotence checks.
- tests/test_build_ipad_patch.py — separated-range builder regressions.
- tests/test_manifest.py — current iPad counts, byte total and hash expectations.
- tests/test_engine.py — update packaging test expected hash; not executed this stage.
- tests/test_chat_layout.py — alignment, real-image guards, overlay and converter tests.
- tests/chat_layout_unicorn.cpp — isolated original ARM64 function verification.
- docs/phases/research-phase11-permanent-ipad-patch.md — historical address correction.
- docs/PROJECT_HANDOFF.md and this report — current result and manual acceptance scope.

Pre-existing browser assets, ui/src/App.tsx and tools/ghidra/FindChatAtlas.java were
not edited by this task. The read-only Ghidra analysis used a temporary project copy;
the existing analysis database and original executables were preserved.
