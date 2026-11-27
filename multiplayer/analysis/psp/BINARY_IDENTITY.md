# Stage 3C PSP executable identity

Static inspection on November 27, 2026. Proprietary inputs and all raw outputs/projects remain ignored under `multiplayer/local/`. All three requested SHA-256 values matched before analysis and are retained unchanged.

| Input | SHA-256 | Size / format |
|---|---|---|
| `multiplayer/local/psp/EBOOT.BIN` | `3354adb3ee40821f230c4055b9bf7cc5d4c864e42abb74ce8ac022933f9697a7` | 1,910,672 bytes; `~PSP` container |
| `multiplayer/local/psp/EBOOT.ELF` | `106f796cb72e5c092a70c0a505839b5a55205c9ccb1cdd54db231f76e2a5b12e` | 1,910,672 bytes; ELF32 little-endian MIPS, stripped |
| Native ARM64 input | `25ff0f7ea91f58b2e1531080d9a9c55e9363f7a66031b1da89abf193826f92b4` | Previously identified [common patched baseline](../ios/BINARY_IDENTITY.md) |

## ELF and module mappings

CONFIRMED header fields: `ET_EXEC` (2), machine MIPS (8), version 1, entry **`0x08906A54`**, flags **`0x10A23001`**. Program headers begin at file offset 0x34, 300 entries of 32 bytes. Section headers begin at 0x1CA164, 620 entries of 40 bytes. There is one `PT_LOAD`; the other 299 program entries have type 0 and zero file size. They accompany many named overlay sections with zero stored size and are not additional file-backed code segments.

| Region | PSP VA | File offset | File-backed size / memory size |
|---|---|---|---|
| PT_LOAD | `0x08804000` | `0x25B4` | `0x1C7BB0` / `0x1561580`, flags RWX, align 16 |
| `.text` | `0x08804000` | `0x25B4` | `0x109F58` |
| `.sceStub.text` | `0x0890DF58` | `0x10C50C` | `0x880` (272 eight-byte stubs) |
| `.lib.ent` | `0x0890E7DC` | `0x10CD90` | `0x10` |
| `.lib.stub` | `0x0890E7F4` | `0x10CDA8` | `0x2A8` |
| `.rodata.sceModuleInfo` | `0x0890EAA0` | `0x10D054` | `0x34` |
| `.rodata.sceNid` | `0x0890ED98` | `0x10D34C` | `0xC80` |
| `.data` | `0x0890FA18` | `0x10DFCC` | `0xBC198` |

For a file-backed PT_LOAD VA, file offset is **`0x25B4 + VA - 0x08804000`**. Stored bytes end at VA 0x089CBBB0; later globals reside in the segment's zero-fill memory. Do not read them as file bytes. Overlay section names/declared addresses do not prove their implementations are present. The parsed resident networking paths are covered; absent overlay/ISO assets limit whole-game reachability conclusions.

Both container and ELF module metadata name **`MonsterHunterPortable2ndG`**, version 1.1. ELF module attributes are 0; GP is **`0x089D3BA0`**. Export range is 0x0890E7DC..0x0890E7EC; import range 0x0890E7F4..0x0890EA9C. The single system export table has two function entries (NID 0xD632ACDB→0x08906A54, 0xCEE8593C→0x08906DF8) and four variable entries. Their raw metadata is established; unneeded kernel export names were not inferred from filenames. The ELF has no conventional dynamic-link table but does contain PSP SDK imports, described in [IMPORTS.md](IMPORTS.md).

Variable exports are NID 0x0F7C276C→0x08932CC0, 0xCF0CC697→0x08932CD0, 0xF01D73A7→0x0890EAA0 and 0x11B97506→0x08931F6C. Export targets and function-import stubs are separate inventories.

## Regional identity

CONFIRMED binary evidence supports **ULUS10391 / expected USA release**: save-data strings name ULUS10391, the networking initializer **0x088ADD80** passes the literal at **0x089B2960** to **0x088ACC60**, and that helper copies exactly nine bytes to **0x09A1DC34**, the product-code area supplied via 0x09A1DC30 to `sceNetAdhocctlInit` at **0x088AC78C**. This is connected game/network identity evidence, not a filename guess. The internal Japanese-era module name is shared provenance and does not override that product code. Another literal `ULUS10266` also exists; isolated strings are not treated as the active network product. PARAM.SFO/UMD metadata was not supplied, so independent disc metadata confirmation remains unavailable.

## Analysis configuration and limits

Used existing Ghidra **12.2 / JDK 25**, Python standard-library ELF/import/instruction parsing, `file` and Xcode LLVM header inspection. No Allegrex/PSP language definition was available in the installed MIPS processor catalog. Ghidra used **`MIPS:LE:32:default`, compiler `eabi`**. Its integer argument sequence a0–a3,t0–t3 and v0 result agrees with the inspected eight-argument PTP-open call; branch delay slots were retained when inspecting instructions. Pointers and int lengths are 32-bit; several game wrapper lengths are explicitly sign-extended 16-bit.

Generic MIPS is not complete Allegrex/VFPU support. Apple LLVM could inspect ELF headers but its installed disassembler lacked a MIPS target; targeted instruction listings came from Ghidra instead. No tool or extension was installed. Imports were parsed independently and named only from existing pinned PPSSPP registrations. Source-derived argument-count/return annotations improve decompilation but do not make its prototypes original symbols. Function boundaries were recovered by control flow, direct-call targets and stack prologues; there is no native-style LC_FUNCTION_STARTS table or complete original symbol set. No whole-program/overlay completeness or runtime VERIFIED result is claimed.
