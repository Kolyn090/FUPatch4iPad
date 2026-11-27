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

Each source citation names its file, function or structure, and inclusive line range in the imported copy, plus a link to the declared pinned revision. Local line anchors depend on the viewer. The [source index](analysis/psp/ARCHITECTURE.md#source-index) records file hashes. The declared provenance comes from [UPSTREAM.md](references/ppsspp/UPSTREAM.md). Stage 2 checked the original seven local Git blob hashes against pinned upstream tree metadata and checked all 20 newly imported files against their pinned blob IDs.

[LICENSE.TXT](references/ppsspp/LICENSE.TXT) contains GPL v2. Each inspected source file carries a GPL v2-or-later notice, copyright and warranty disclaimer. [Third-party notices](../THIRD_PARTY_NOTICES.md) acknowledge PPSSPP and original PRO Online contributors. Those notices and the imported source are preserved.

Stage 2 imported the approved direct P2P and control-client dependencies. The legacy LAN control, PDP and PTP contracts are now source-specified. Relay implementations and native MHFU protocol equivalence remain unresolved. [Missing dependencies](analysis/ios/INVESTIGATION_TARGETS.md#missing-source-dependencies) lists the known exact paths and why they matter.

## Stage 2 outcome

The current priority is legacy P2P on a controlled local Wi-Fi network. [TRANSPORT.md](analysis/protocol/TRANSPORT.md#stage-2-authoritative-legacy-lan-p2p-specification) records raw UDP PDP and plain TCP PTP framing, port mapping and error semantics. [CLIENT.md](analysis/psp/CLIENT.md#stage-2-external-control-client-lifecycle) records external session construction and parsing. [CLIENT_INTERFACE.md](analysis/ios/CLIENT_INTERFACE.md#stage-2-per-interface-lan-contract) classifies every proposed function and its remaining design questions. The [local experiment](docs/ROADMAP.md#stage-2-minimum-viable-local-experiment-design) is designed and unimplemented. No network runtime result is claimed.
