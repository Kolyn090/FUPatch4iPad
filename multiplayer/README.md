# PPSSPP multiplayer research

This directory contains source-based analysis of the imported PPSSPP revision **454387f4a924164475cdc289d389fe8e4373039f**. The project is investigating native MHFU iOS/iPadOS interoperability. No networking adapter or interoperability demonstration exists here.

## Read the analysis

| Question | Document |
|---|---|
| Overall layers and source index | [Architecture](analysis/psp/ARCHITECTURE.md) |
| Registration and server restrictions | [Server](analysis/psp/SERVER.md) |
| Client lifecycle and state | [Client](analysis/psp/CLIENT.md) |
| Game-facing PSP API behavior | [API](analysis/psp/API.md) |
| Matching state and callbacks | [Matching](analysis/psp/MATCHING.md) |
| Wire opcodes and layouts | [Opcodes](analysis/protocol/OPCODES.md), [packets](analysis/protocol/PACKETS.md) |
| Groups and peer discovery | [Discovery](analysis/protocol/DISCOVERY.md) |
| Session and data flow | [Session](analysis/protocol/SESSION.md), [transport](analysis/protocol/TRANSPORT.md) |
| Proposed native interface | [Client specification](analysis/ios/CLIENT_INTERFACE.md) |
| Native unknowns and prerequisites | [Boundary](analysis/ios/INTEGRATION_BOUNDARY.md), [investigation targets](analysis/ios/INVESTIGATION_TARGETS.md) |
| Findings, protocol differences, next steps | [Findings](docs/FINDINGS.md), [comparison](docs/PROTOCOL_COMPARISON.md), [roadmap](docs/ROADMAP.md) |

## Evidence conventions and limits

**CONFIRMED** means implemented in the inspected source. **INFERRED** marks interpretation. **VERIFIED** requires independently observed runtime evidence. **UNKNOWN** marks insufficient evidence. No PPSSPP runtime tests or native/PSP interoperability tests were performed for this analysis. Source comments citing upstream tests do not make those tests VERIFIED here.

Each source citation names its file, function or structure, and inclusive line range in the imported copy, plus a link to the declared pinned revision. Local line anchors depend on the viewer. The [source index](analysis/psp/ARCHITECTURE.md#source-index) records file hashes. The declared provenance comes from [UPSTREAM.md](references/ppsspp/UPSTREAM.md). This analysis did not fetch a second upstream copy to authenticate the import.

[LICENSE.TXT](references/ppsspp/LICENSE.TXT) contains GPL v2. Each inspected source file carries a GPL v2-or-later notice, copyright and warranty disclaimer. [Third-party notices](../THIRD_PARTY_NOTICES.md) acknowledge PPSSPP and original PRO Online contributors. Those notices and the imported source are preserved.

The imported subset delegates decisive client and transport operations to absent dependencies. Consequently, the legacy server format and matching payload format can be specified, while a complete relay-compatible client cannot yet be specified. [Missing dependencies](analysis/ios/INVESTIGATION_TARGETS.md#missing-source-dependencies) lists the known exact paths and why they matter.
