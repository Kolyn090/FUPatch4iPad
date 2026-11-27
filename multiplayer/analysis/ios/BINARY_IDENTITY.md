# Stage 3A native binary identity

Static inspection on November 27, 2026. All native addresses in this directory are **unslid virtual addresses** for this one image. File offsets are explicitly labeled. No target code was executed or modified.

| Property | Observed value |
|---|---|
| Local input | `multiplayer/local/ios/MH Unite` |
| SHA-256 | `25ff0f7ea91f58b2e1531080d9a9c55e9363f7a66031b1da89abf193826f92b4` — exact requested match |
| File size | 8,593,744 bytes |
| Format | Thin little-endian Mach-O 64-bit ARM64, subtype ALL; `MH_EXECUTE` |
| UUID | `58CC55C7-60CA-3196-B5D2-0C2AEB64B32B` |
| Image base | `0x100000000`; PIE, runtime slide unknown |
| Encryption | `LC_ENCRYPTION_INFO_64`: cryptoff 16,384; cryptsize 6,373,376; **cryptid 0** |
| Load commands | 40; 5,104 command bytes |

## Segment mappings

| Segment | VM start | VM size | File offset | File-backed size |
|---|---|---|---|---|
| `__PAGEZERO` | `0x0` | `0x100000000` | `0x0` | `0x0` |
| `__TEXT` | `0x100000000` | `0x618000` | `0x0` | `0x618000` |
| `__DATA` | `0x100618000` | `0x5C6C000` | `0x618000` | `0x120000` |
| `__LINKEDIT` | `0x106284000` | `0xFC000` | `0x738000` | `0xFA150` |

Use `fileoff + (VA - vmaddr)` within the owning file-backed segment. Subtracting the image base is valid for the inspected `__TEXT` sites, but is **not** a general mapping rule for `__LINKEDIT` or zero-filled memory.

## Patch provenance

**CONFIRMED (manifest and bytes).** This is the **common patched baseline**, not the original release or the hardware-tested Phase 15-A iPad executable. Its hash equals `slice.result_sha256` in [the production manifest](../../../patches/mhfu-ios.json). All **36** common `binary_steps` replacement ranges match this file. The manifest separately identifies the original arm64 slice as `cfd125beb07d3cd8bd39775e9cd872dbabbaa4793982543c53c209e5988eb39a`.

The Phase 15-A site at VA `0x1003DF09C` / file offset `0x3DF09C` still contains `7ede0294` (`bl 0x100496A94`, `_objc_msgSend`), rather than the iPad workaround's NOP. The later device-tested executable hash remains recorded in the [historical Phase 15 report](../../../docs/phases/research-phase15-online-guild-crash.md). No historic hashes or experimental artifacts were changed.

## Reproducibility and tool limits

Used existing macOS `file`, `otool`, `nm`, `strings`, Xcode **Apple LLVM 17.0.0** `llvm-objdump`, Python **3.15.0** standard library, and locally installed **Ghidra 12.2 / JDK 25** headless tooling. REA executable/MCP binary operations were unavailable; these findings are ordinary local-tool evidence, not REA Evidence records. No tools were installed.

Raw outputs, metadata parsing scripts, focused instruction listings, decompiler output and project databases stay under ignored `multiplayer/local/stage3a/`. `git check-ignore` confirms `/multiplayer/local/`; `git ls-files multiplayer/local` is empty. They are intentionally not documentation dependencies that readers must download.

Objective-C class/method names and type encodings come from runtime metadata; unnamed C functions receive address labels only. `LC_FUNCTION_STARTS` supplies adjacent-start extents, which are upper bounds including possible padding, not recovered source sizes. Ghidra analysis coverage and any limitations are recorded in [FUNCTIONS.md](FUNCTIONS.md). LLVM's automatic Objective-C message comments can assign the wrong selector across control flow; selector claims here use the actual selector-reference pointer and instructions instead.

**CONFIRMED** denotes inspected source or static binary facts, **INFERRED** interpretation, **VERIFIED** independently observed runtime evidence, and **UNKNOWN** missing evidence. This stage adds no runtime VERIFIED networking result.
