# Official server fallback

`mhnet-official-servers.json` is the existing PPSSPP-schema list copied from the installed
`/Applications/PPSSPPSDL.app/Contents/Resources/assets/adhoc-servers.json` for offline fallback.
SHA256: `7c12f2ec3c4451693d385453f531fa9986e8689067c81a5530ba08a4c1e81512`.
No PPSSPP executable or implementation code is copied. This is upstream metadata, not newly
relicensed MHNet code; preserve upstream attribution/licensing when distributing the snapshot.
Canonical upstream: https://github.com/hrydgard/ppsspp/blob/master/assets/adhoc-servers.json

The dylib build copies the snapshot next to its output. Future IPA packaging must add it as
`Payload/MH Unite.app/mhnet-official-servers.json`. No IPA was built for I8 implementation.
