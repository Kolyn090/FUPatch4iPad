# Instructions for coding agents

These are standing project requirements. Read them before changing anything in this repository,
together with [docs/PROJECT_HANDOFF.md](../../docs/PROJECT_HANDOFF.md).

## Diagnostic retention: no limits (standing user requirement)

MHNet diagnostics must never limit, rotate, replace or delete their own output. This applies to
every diagnostic writer, current and future, including the native/probe log
(`Documents/MHNetDiagnostics/mhnet-native-*.log`), hunter evidence, lobby capture, receive and send
fidelity records, and any PPSSPP-side or tooling logs added later.

- No file-count limit, file-size cap, byte budget that stops writing, retention window,
  rotation, archival, pruning or automatic deletion.
- Existing diagnostic files are preserved where they are. A new file uses a new unique name
  (`O_EXCL`); a writer never overwrites, truncates or renames an earlier file.
- Do not add "precautionary" limits for disk usage, privacy or tidiness. Do not reconsider or
  reintroduce any diagnostic retention restriction without explicit authorization from the user.
- This does not cover memory-safety bounds (fixed buffers, per-line or per-read length bounds,
  in-memory queue capacities) or protocol validation; keep those unchanged.
- Raw game payloads and real hunter names still belong only in gitignored `multiplayer/local`.

## IPA packaging: unique filename per revision (standing user requirement)

Every delivered IPA gets a new, unique filename that names its target and revision, for example
`MHFU_mhnet_ipad_auto_network_r1.ipa` and `MHFU_mhnet_iphone12_13_14_auto_network_r1.ipa`; the next
revision is `_r2`. Never overwrite or reuse an earlier IPA name or file (packaging scripts refuse an
existing output path). When an iPad and an iPhone IPA are delivered together they carry the
byte-identical MHNet dylib, and the report gives each IPA's path and SHA-256 plus the dylib SHA-256.
IPAs stay in gitignored `multiplayer/local`.
