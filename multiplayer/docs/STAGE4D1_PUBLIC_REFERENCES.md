# Stage 4D.1 — bounded public-source check

Checked the six requested sources before further local reverse engineering. No repository was
cloned, no game launched, no tests or production changes made. This is a reference note for
the focused Stage 4D.1.1 correction, not a separate research phase. Negative findings describe
only the inspected files/tree paths and bounded issue sample, not every commit or branch.

| Source | Inspected material | Reusable finding / limit | License |
|---|---|---|---|
| [tclamb/mhp2g-decomp](https://github.com/tclamb/mhp2g-decomp) | `include/lobby_net.hpp`, `net.hpp`, `quest_net.hpp`; lobby-task symbol map and source paths | LobbyNet and QuestNet headers are largely unknown/padding, not recovered quest-room or 0x6605 schemas. Useful Japanese-build symbol/overlay leads; do not transplant addresses to US/iOS. | CC0-1.0 project; vendored PSPSDK has separate license |
| [FreedomUniteRecomp](https://github.com/PateeerQ/FreedomUniteRecomp) | README, `host/adhoc.c`, `host/lobby.c`, `host/net/proto.h`, recent issue sample | PDP/PTP HLE and custom TCP hub transport. Its host room/member protocol is NOT MHFU's 0x66xx quest protocol. Issue 32 reports LAN disconnects at quest entry, without a proved wire-schema fix in the inspected report. | GPL-3.0 (README says GPLv3 since v0.4.0); dependencies separate |
| [MHForever](https://github.com/Mango77x/MHForever) | `docs/08-multiplayer.md`, runtime AEMU link, README, research index | Strongest transport reference: author-reported EU PSP traces, PTP polling/blocking behavior, quest loading failures, game-selected connector roles. Uses relay TCP27313 and port offset10000; MHNet direct P2P/offset0 remains unchanged. | GPL-3.0-or-later per README; dependencies separate |
| [mhfu-re](https://github.com/SiD3W4y/mhfu-re) | README, functions/objects/runtime notes and file tree | Instrumentation/overlay/vtable notes; no room/member-list serialization or quest-availability checker found in inspected notes. | No license identified; no implementation copied |
| [Tutikumo](https://github.com/Aoyagi01/Tutikumo) | profile README, `host/hle/hle_adhoc.cpp`, `host/debug/quest_start.cpp` | ULJM05500 v1.01. PDP/PTP API implementation. Debug quest starter checks scene/fee and writes quest/scene state; it is not the game's network quest-join availability validator and must not bypass that validator. | MIT project; dependencies separate |
| [FUComplete](https://fucomplete.github.io/) | Home, FAQ, quest catalog | QuestID/FileID/title catalog and edition/custom-quest caveats are useful when checking whether both games have the same quest. Catalog is not network serialization or a validation algorithm. | No license established for these pages; link facts rather than copying content/code |

## Specific reusable points

- [MHForever transport notes](https://github.com/Mango77x/MHForever/blob/main/docs/08-multiplayer.md)
  distinguish hall PDP from quest PTP and say connector roles are game-selected, not necessarily
  the quest poster. This supports retaining game participant order; it supplies no actual
  0x6605 participant ordering algorithm. Its reported EU stream ports/ranges are not a reason
  to replace MHNet's locally recovered US/native participant-index port calculations.
- That document attributes one resolved quest-entry failure to rejecting the flag supplied to
  `sceNetAdhocPtpOpen`, and another to a recompiler control-flow bug. These are PSP-runtime
  implementation defects, not evidence of an iOS/PSP body-layout mismatch. Later loading-hang
  advice includes relay reachability, duplicate MACs and edition differences; only applicable
  transport/identity checks should be reused.
- [FreedomUniteRecomp issue 32](https://github.com/PateeerQ/FreedomUniteRecomp/issues/32)
  is a user report of LAN quest-entry disconnects after successful hall entry, including
  occasional completed quests. It is not a confirmed cause or a fix for MHNet's board/join path.
- [FUComplete quest catalog](https://fucomplete.github.io/files_doc/quests.html) separates
  village, hall, event and challenge quests. [FAQ](https://fucomplete.github.io/docs/faq.html)
  documents custom-quest slot/encryption differences. Use title/category/QuestID to cross-check
  one common ordinary quest against the actual US PSP and native iOS data; do not assume the
  Japanese-mod catalog proves native iOS availability or identical FileIDs.
- FreedomUniteRecomp's release-crossplay claims cover recompiled PSP releases, not the native
  iOS game. Likewise a shared server product crosslink does not establish shared hall names,
  nested structures, quest availability or iOS participant identity layouts.

No directly reusable 0x6605/0x66xx game-message schema, complete room-state machine,
member-list struct, or authoritative quest-availability predicate was identified in this bounded
check. No public finding justifies broad opaque forwarding, availability bypass, guessed member
ordering, or enabling gameplay/PTP. Stop public investigation here and retain the narrow local
Stage 4D.1.1 correction scope. The current checkout has no documented Stage 4D.1.1 correction
specification; this note does not invent a defect or modify the verified Stage 4D.1 implementation.

Reuse is presently factual/reference-only: no third-party implementation copied. Before importing
any code, inspect its exact pinned file license and provenance; top-level licenses do not cover
all vendored components. Snapshot identifiers and inspected-source evidence are saved under
`multiplayer/local/stage4d1/public-references/`.
