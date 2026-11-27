# Research roadmap

All steps below are **INFERRED** proposed work. This documentation task implements none of them.

1. Complete the pinned source closure with approval. Start with AdhocTransport.h, the external adhocctl/postoffice headers and their implementation/build dependencies. Establish relay wire format, actual peer socket framing, port mapping and revision provenance. [Dependency list](../analysis/ios/INVESTIGATION_TARGETS.md#missing-source-dependencies).
2. Record a reproducible two-PPSSPP MHFU baseline on a controlled network. Save build/configuration, game product/revision/language, server implementation and selected transport. Correlate API events and byte captures from login through room/quest/departure.
3. Observe the native game independently. Establish Game Center authentication and capture actual error details and game-facing buffer/callback boundaries. Preserve source timing and object lifetimes. [Native targets](../analysis/ios/INVESTIGATION_TARGETS.md#native-and-psp-tracing-targets).
4. Compare the actual game-message schemas and session rules. Document which messages map byte for byte and which require translation. A mismatch in simulation/quest authority could require a substantially different approach.
5. Only after these contracts are known, prototype a separate research client for login/scan/join, then peer Matching, then a minimal gameplay exchange. Verify each stage separately before integrating with native code.
6. Test native/PPSSPP interoperability through full session lifecycle, including rejoin, timeout, NAT/shared-IP cases, packet loss, host departure, language/revision variants and UI-thread safety. Record observed outcomes before promoting findings to VERIFIED.

The gating uncertainties are [packet outer framing](../analysis/protocol/TRANSPORT.md), [native ABI](../analysis/ios/INTEGRATION_BOUNDARY.md) and [game payload compatibility](PROTOCOL_COMPARISON.md). No server availability claim or interoperability success is established by the present source study.
