# Stage 4C.1A — optional Mach-O dylib injection in the patcher

**Status:** implemented and tested on synthetic fixtures. It was also exercised on a gitignored local copy of the supported executable.
- No IPA was produced and nothing was installed or run.
- No hook, swizzle or MHNet code exists.
- The design context is [STAGE4C_NATIVE_INTEGRATION](STAGE4C_NATIVE_INTEGRATION.md).

## 1. What was added

| File | Change |
|---|---|
| `mhfu_patch/dylib.py` (new) | Strict thin-arm64 layout analysis, `LC_LOAD_DYLIB` construction, append-only insertion, dylib validation |
| `mhfu_patch/engine.py` | `patch(..., inject_dylib=None)`. With the default `None`, the code path is unchanged apart from a `'dylib': None` report key |
| `mhfu_patch/__main__.py` | `patch --inject-dylib DYLIB` (opt-in) and a read-only `macho-check --binary PATH [--name NAME] [--json]` using the shared preflight |
| `tests/test_dylib.py` (new) | 42 tests on synthetic Mach-O fixtures and a synthetic patch set |

The web UI and server are unchanged; the option is CLI only. There is no third-party dependency.

## 2. Usage

```
python3 -m mhfu_patch macho-check --binary <executable> [--name libmhfu_native.dylib]
python3 -m mhfu_patch patch --ipa <in.ipa> --out <out.ipa> --inject-dylib <path>/libmhfu_native.dylib
```

**`macho-check`** is read-only and runs the **same candidate-specific preflight** (`dylib.preflight`) that the injector uses. It reports:
- the load-command table and the first occupied file range;
- the structural capacity, and the candidate command size and insertion range;
- the dylib references, the signature and `cryptid`;
- eligibility, with the reasons when it is not eligible.

It exits with status 0 only if the candidate is eligible, and 2 otherwise. "Whole gap all zero" is printed as a diagnostic only; eligibility requires only the candidate insertion range to be zero. The check never writes to its input.

**`--inject-dylib`** does the following, with `<name>` being the dylib's file name:
1. Applies the normal patch steps and verifies the normal result SHA-256 first.
2. Appends one `LC_LOAD_DYLIB` for `@executable_path/Frameworks/<name>`.
3. Adds the file as `Payload/<App>.app/Frameworks/<name>`.
4. Re-reads both from the written IPA before replacing the output.

`--dry-run` performs every validation and writes nothing.

## 3. Supported binary format and validation

Accepted input is a thin little-endian `MH_MAGIC_64` arm64 slice (`CPU_SUBTYPE_ARM64_ALL`) of file type `MH_EXECUTE`, unencrypted. The arm64 slice of a fat input is selected by the existing code. Everything else is rejected with `DylibError`, which surfaces as `PatchError` / CLI exit 2:
- 32-bit, big-endian, fat-as-slice, x86_64, armv7 or arm64e input;
- the wrong file type;
- `cryptid ≠ 0`.

**Table checks:**
- `ncmds` and `sizeofcmds` must be nonzero, and the table must lie inside the file.
- Each `cmdsize` must be ≥ 8, a multiple of 8, and inside the table.
- The commands must sum exactly to `sizeofcmds`.
- Unexpected parse failures are converted to `DylibError`, so no `struct.error` leaks out.

**Command-specific structures (exact `cmdsize` checked before any field is read).** The parser deliberately supports only the commands found in the target executable and in Xcode-built iOS dylibs:

| Command | Required size / rule | File data validated |
|---|---|---|
| `LC_SEGMENT_64` | 72 + 80 × `nsects`; unique segment names (a second `__TEXT` is rejected); only `__TEXT` may map file offset 0 | Segment range ≤ EOF; each non-zerofill section lies inside its segment's file range; section relocations (`reloff`, `nreloc` × 8) |
| `LC_SYMTAB` | 24 | `nsyms` × 16 (`nlist_64`); string table |
| `LC_DYSYMTAB` | 80 | TOC × 8, module table × 56, external refs × 4, indirect symbols × 4, external and local relocations × 8 |
| `LC_DYLD_INFO`, `LC_DYLD_INFO_ONLY` | 48 | rebase, bind, weak bind, lazy bind, export |
| `linkedit_data_command` (code signature, split info, function starts, data in code, code-sign DRs, optimization hints, exports trie, chained fixups) | 16 | `dataoff` + `datasize`; at most one `LC_CODE_SIGNATURE` |
| `LC_ENCRYPTION_INFO_64` | 24; **at most one** | `cryptoff` + `cryptsize` (counted as occupied even when `cryptid` is 0) |
| `LC_VERSION_MIN_IPHONEOS` | 16 | none (platform record) |
| `LC_BUILD_VERSION` | 24 + 8 × `ntools` | none (platform record) |
| `LC_MAIN` | 24 | entry offset after the table and inside the file |
| Dylib commands (`LC_ID_DYLIB`, the five load kinds) | ≥ 24; name offset inside the command | NUL-terminated ASCII name |
| `LC_LOAD_DYLINKER`, `LC_RPATH` | ≥ 16; path offset inside the command | NUL-terminated ASCII path |
| `LC_UUID`, `LC_SOURCE_VERSION` | 24, 16 | none |
| **Anything else** | **rejected** ("unsupported load command"), because it could reference file data this checker does not validate | — |

**Every referenced file range** must be nonempty to count, must start at or after the end of the load-command table, and must end within the file. Otherwise the input is rejected.

**Header capacity is derived structurally, not from zero bytes.** The earliest occupied offset is the minimum start over all validated ranges above. `__TEXT` must map the header at file offset 0 and contain that offset. The capacity is `[32 + sizeofcmds, earliest)`.

**Candidate eligibility** (shared by `macho-check` and the injector) requires all of the following:
- the command fits inside that capacity;
- the exact insertion range is all zero;
- the binary is not encrypted;
- there is no duplicate or conflicting dylib reference.

Nonzero bytes inside the insertion range are rejected rather than overwritten.

**Encryption:** two `LC_ENCRYPTION_INFO_64` records are rejected, whatever their `cryptid` values, so a later record can never mask an earlier encrypted one.

**Dependency checks:** an existing `LC_LOAD_DYLIB`, `LC_LOAD_WEAK_DYLIB`, `LC_LAZY_LOAD_DYLIB`, `LC_REEXPORT_DYLIB` or `LC_LOAD_UPWARD_DYLIB` whose path equals the new path, or whose file name equals the new file name in any directory, is rejected as conflicting. **Repeated injection is therefore rejected, not idempotent.** An IPA that already contains `Frameworks/<name>` is also rejected.

**The dylib file itself** goes through the same strict analysis. It must be a thin arm64 `MH_DYLIB`, unencrypted, with exactly one `LC_ID_DYLIB` and exactly one fully validated platform record (`LC_BUILD_VERSION` or `LC_VERSION_MIN_IPHONEOS`) naming the **iOS device** platform. iOS Simulator, Mac Catalyst, macOS and other platforms are rejected, as are fat or arm64e dylibs. The install name and minimum iOS version are reported. The minimum is not compared with the app's iOS 7.0 minimum, because it only limits which devices can launch the build. The file name must match `[A-Za-z0-9][A-Za-z0-9._-]{0,62}\.dylib` as a **full string** (`re.fullmatch`), so a trailing newline, spaces and control characters are rejected. No directory parts or `..` are allowed.

## 4. Load-command construction

`dylib_command` is laid out as follows, then zero-padded to a multiple of 8:
- `cmd = LC_LOAD_DYLIB (0xC)`;
- `cmdsize`;
- `name.offset = 24`;
- `timestamp = 2` (the value ld64 writes);
- `current_version = compatibility_version = 1.0.0`;
- the path plus NUL.

For `@executable_path/Frameworks/libmhfu_native.dylib` the command is 80 bytes. It is appended directly after the last existing command (the table end is 8-aligned).

**The only bytes that change** are header bytes 16–23 (`ncmds`, `sizeofcmds`) and the new command's range. The file size is unchanged, and no section, segment, symbol, linkedit or signature offset moves. A post-insertion re-analysis confirms the same earliest offset, the unchanged earlier dependencies and the new path last.

## 5. Packaging and signing

- **Install location:** `Payload/<App>.app/Frameworks/<name>`, which corresponds exactly to `@executable_path/Frameworks/<name>`. The executable sits at the bundle root. No `LC_RPATH` is needed.
- **Unchanged:** the bundle identifier, Info.plist, entitlements, deployment target and every iPad/iPhone layout step. No local-network key is added in this stage. A test in `tests/test_dylib.py` asserts that the Info.plist is identical with and without injection.
- **The source IPA and executable are never modified.** The output is written to `<out>.part` and renamed only after verification. Any failure removes the `.part` file and leaves no output.
- **Signing:**
  - The patcher already outputs an unsigned IPA that the user's AltStore or Sideloadly re-signs.
  - After injection the executable's existing `LC_CODE_SIGNATURE` blob is stale, as it already is after the byte patches. The command is preserved and its offset is unchanged, so a re-signer can replace the blob in place.
  - The dylib must be signed by the same re-signing run. These tools sign nested code in `Frameworks/` (INFERRED from their documented behaviour; **unverified for this app**).
  - An unsigned or wrongly signed dylib makes dyld abort the launch. That is the expected failure mode, and rollback is reinstalling the non-injected IPA.

## 6. Actual-executable validation (read-only, plus one local copy)

The input was the common baseline executable (`25ff0f7e…`), from a gitignored local copy. This was repeated after the stricter checks; they accept it without exceptions.

**Layout:**
- thin arm64, `MH_EXECUTE`;
- one `LC_ENCRYPTION_INFO_64` with `cryptid 0`, `cryptoff 0x4000`;
- 40 load commands of 16 supported kinds, `sizeofcmds` 5,104, table end `0x1410`;
- 23 dylib references (system frameworks, `libobjc`, `libc++`, `libSystem`), no Frameworks/ dependency;
- `LC_CODE_SIGNATURE` present.

**Capacity:**
- The first occupied range is now the **former encrypted range at `0x4000`**. It is counted conservatively even though `cryptid` is 0.
- That gives **11,248 bytes of structural capacity**. The whole gap to `__TEXT,__text` at `0x764C` (25,148 bytes, all zero) is reported only as a diagnostic.
- The 80-byte candidate at `0x1410`–`0x1460` is eligible.

**Insertion on the copy** (`multiplayer/local/stage4c1a/`, ignored, never packaged):
- changed byte ranges lie only within `[0x10, 0x18)` and `[0x1410, 0x1460)`;
- `otool -h` shows ncmds 41 and sizeofcmds 5,184;
- `otool -l` of the original versus the copy differs **only** by the added "Load command 40" (every section, segment, symtab and signature offset is identical);
- `nm -n` output is identical;
- `otool -L` lists the new path last;
- the result is byte-identical to the first 4C.1A run (SHA-256 `3608b1d4…`), and the source file is unchanged.

**Patch compatibility:**
- One existing patch step, `safe-area.01` (`0xC1D`–`0xC1F`), edits the SDK field of `LC_VERSION_MIN_IPHONEOS` *inside* the load-command table. Injection does not touch it; `vtool` still shows version 7.0, SDK 13.0.
- No step of any profile overlaps the changed ranges (checked for all eight profiles).
- `apply_steps` on the injected copy reports all 36 default steps already applied with identical bytes. The executable's code and data are unchanged.

## 7. Test results

**Environment.** The suite runs under the project's own virtual environment (`.venv`, created by `run.sh` from `requirements.txt`, which provides `fastapi` and `uvicorn`):

```
.venv/bin/python -m unittest discover -s tests
```

The system Python lacks `uvicorn`, which is why `test_api` failed to import there earlier. No dependency was added or changed.

**Real toolchain dylibs** (Xcode clang). These were throwaway files built in a temporary directory, never packaged and not tracked:
- **accepted:**
  - a one-function C dylib for `arm64-apple-ios12.0` (minos 12.0.0);
  - Objective-C++ dylibs using Foundation and libc++ for iOS 12.0 (`LC_DYLD_INFO_ONLY`) and iOS 15.0 (chained fixups and exports trie), reported as minos 12.0.0 and 15.0.0;
- **rejected:**
  - `arm64-apple-ios12.0-simulator` (iOS Simulator);
  - `arm64e-apple-ios14.0` (architecture);
  - `arm64-apple-macos11` (macOS);
  - a fat arm64 + arm64e dylib (magic).

- `.venv/bin/python -m unittest tests.test_dylib`: **42 tests, OK.** They cover:
  - valid insertion and command layout;
  - header updates;
  - preservation of existing commands;
  - exact allowed byte changes;
  - exact fit versus 8 bytes short;
  - no padding;
  - nonzero padding;
  - a section overlapping the table;
  - six malformed-table cases;
  - an unterminated name;
  - six unsupported formats;
  - the wrong file type;
  - encryption;
  - repeated injection;
  - conflicting dependencies (5 command kinds × 3 paths);
  - invalid names and paths;
  - truncation at six points;
  - no signature;
  - dylib validation, including platform records (missing, duplicated, simulator, macOS, Mac Catalyst, unknown) and an old-style `LC_VERSION_MIN_IPHONEOS`;
  - a failure after the `.part` file was written (forced read-back mismatch), which removes it;
  - the engine default path unchanged;
  - engine injection, with the Info.plist identical and the source untouched;
  - dry run;
  - invalid dylibs, an existing member and insufficient padding each failing with no output left behind;
  - the CLI `macho-check`;
  - the opt-in default;
  - **refinements:**
    - undersized and oversized versions of every fixed-size recognized command;
    - fields crossing command boundaries (dylib name, rpath, segment, section count);
    - `LC_BUILD_VERSION` tool-count mismatches;
    - invalid `LC_VERSION_MIN_IPHONEOS` sizes;
    - section extents outside the file or segment;
    - section relocations that occupy candidate padding, overlap the table or run past EOF;
    - out-of-range code signature, function starts, dyld info, dysymtab and module tables;
    - an oversized symbol table;
    - a duplicate code signature;
    - duplicate encryption records (1/0, 0/1, 0/0);
    - a duplicate `__TEXT` and a header-mapping segment;
    - seven unsupported command kinds;
    - `LC_MAIN` bounds;
    - 3,000 random corruptions of the header and table raising only `DylibError`;
    - trailing-newline and control-character names;
    - preflight, injector and `macho-check` agreement on eight fixtures, with read-only input checked.
- **Full suite (`.venv`):** 206 tests, **164 passed, 0 failed, 0 errors, 42 skipped**:
  - 40 skipped with "golden binary not available": `test_api` (18) and `test_engine` (22). They need `../re_mhfu/mh_unite_original_arm64` (or `MHFU_GOLDEN`), which is not on this machine.
  - 2 `test_cli_e2e` tests are skipped unless `MHFU_E2E=1` and the original and reference IPAs are present.

  The engine tests that exercise injection run on the synthetic patch set and do not need golden binaries.

## 8. Remaining blockers and next stage

1. **Re-signer behaviour for the embedded dylib** is unverified. It needs a real build with a signed test dylib, in a separately authorized step.
2. **The dylib must target iOS 12 or later** if it later links MHNet. A logging-only dylib can target lower.
3. **No dylib exists yet.** Stage 4C.1B (proposed) builds a logging-only arm64 dylib:
   - an Objective-C++ constructor that swizzles the selectors listed in [STAGE4C_NATIVE_INTEGRATION](STAGE4C_NATIVE_INTEGRATION.md#11-stage-4c1-proposal-logging-only) and always calls the originals;
   - no MHNet and no networking;
   - a separate display name and version suffix (an explicit, separately authorized Info.plist change);
   - then one device run.
