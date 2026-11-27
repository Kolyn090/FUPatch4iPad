# Stage 3C cross-platform function equivalents

Entries are **behavioral** mappings of targeted static paths, not original names/signatures or proof that entire functions are interchangeable. PSP addresses are MIPS VAs; native addresses are ARM64 VAs. Mapping confidence is CONFIRMED for the bounded structures/operations described, with integration policy INFERRED. No runtime equivalence is VERIFIED.

| PSP entry | Native entry | Argument/result and structural correspondence | Confirmed differences / evidence |
|---|---|---|---|
| 0x088A748C | 0x100008EB8 | Per-peer open/connect or listen/accept progression; reliable ports 20000+participant index | PSP MAC[6] and accepted SDK handle versus native peer[16]/slot-backed facade; complete authority/order not established |
| 0x088A7860 + 0x088A812C | 0x100008270 | Bulk/reliable gameplay producers; length-byte record copies, six-byte header, optional four-byte vector | PSP splits paths and queries PTP pressure; identity and participant ordering differ/need mapping |
| 0x088A7BDC + 0x088A8E3C | 0x100008634 | Datagram polling / reliable accumulation and queue routing | Six-byte Adhoc peer equality versus native16; stream policies need adapter |
| 0x088A8C78 | 0x100009B9C | Availability from six-byte header and byte0 total; incomplete0, empty-header -6, malformed error | Equal bounded framing, no full payload-equivalence claim |
| 0x088AA370 | 0x100217460 | Open from generic config, local/remote port and peer, returns handle/error | PSP MAC[6], config ports+0x10/+0x12, buffer/retries consumed; native peer[16]/virtual slots |
| 0x088AA520 | 0x1002175D0 | Connect poll from handle; 0 connected/-1 pending | Real PSP connection versus native type-2 virtual handshake |
| 0x088AA67C | 0x1002176E8 | Listen from local config; returns handle/error | PSP backlog 3/retries; native allocates four-slot virtual state |
| 0x088AA83C | 0x100217848 | Accept with peer/port outputs and pending result | PSP new SDK handle, native listener slot reused; six/16-byte peer output |
| 0x088AA9B4 | 0x100217988 | State/buffer status consumed by game | PSP GetPtpStat versus native synthetic state 4 / space 0x2000; role correspondence only |
| 0x088AAC80 | 0x1002179A4 | Reliable receive, count/WOULD_BLOCK handling | PSP signed16 input→int length cell; native low32/virtual message queue |
| 0x088AAD58 | 0x100217A44 | Reliable send, byte-count/game-error result | PSP short successful count→-12; native full-count success; buffer partial backend writes |
| 0x088AAE10 | 0x100217AD4 | Close and invalidate caller handle | SDK ownership versus native virtual queues/slot |
| 0x088AAED0 | 0x100217B60 | PDP create from local configuration | PSP binds local port/buffer; native facade ignores those arguments/refcounts opens |
| 0x088AAF28 | 0x100217BC4 | PDP receive with peer, port, payload and count outputs | PSP MAC[6] and signed16 capacity; native peer[16] and native truncation/drop policy |
| 0x088AAFA4 | 0x100217C4C | PDP send from peer/port/buffer/count | PSP timeout 0 / flag 0 and MAC6, native GameKit target/sentinel; different lobby format above this layer |
| 0x088AB028 | 0x100217CB0 | PDP delete / handle invalidation | PSP SDK handle versus native open ownership |
| 0x088AD87C | 0x100218584 | Sequence receive/filter, strip BE32 prefix | PSP 15 remote registry entries versus native 3; six/16-byte identities |
| 0x088ADA44 | 0x1002186F8 | Queue prefix+record; sequence increment length+4, repeat metadata | Metadata32 is local; differing record lengths require sequencing policy |
| 0x088ADBA4 | 0x100218814 | Repeated send pump, nominal250000-us code threshold | Same mechanism in bounded path, not runtime timing proof |
| 0x088AE598 / 0x088AE718 | 0x10000D1A8 / 0x10000D328 | Lobby rows 10/12, IDs 0x6402/0x6404; two BE16-length-prefixed components | Descriptor/minidata bodies opaque; header 20 versus30 |
| 0x088AFC34 | 0x10000E3AC | Lobby validate length/destination/self filtering | Body length+20/MAC[6] versus +30/peer16 |
| 0x088AFE90 | 0x10000E5CC | Table-driven header constructor, matching38 × 5 rows | Destination+10 differs width6/16; later fields/body shift10 |
| 0x088AFFD0 / 0x088AFFE8 / 0x088B0010 | 0x10000E6C0 / 0x10000E6D4 / 0x10000E6FC | Body length / u8 / BE16 append | Body starts20 versus30; length wrappers do not establish embedded schemas |
| 0x088B00DC | 0x10000E76C | BE16-length-prefixed bytes append | Copied body contents not completely matched |
| 0x088B012C | 0x10000E7E4 | Lobby send of builder+4 with body+header length, port 10000 | PSP header 20, native 30; broadcast representation differs |
| 0x088B01BC / 0x088B0284 | 0x10000E82C / 0x10000E8AC | Destination select / descriptor append | Six/16-byte identity and potentially embedded descriptor fields |
| 0x088B1CA8 | 0x100010410 | ID 0x6701, BE16 plus u8 body | Same three-byte bounded body; record 23 versus 33 |

Supporting PSP call sites and instruction interpretation are in [GAME_FUNCTIONS.md](GAME_FUNCTIONS.md); complete field comparison is in [SERIALIZATION.md](SERIALIZATION.md). Native register lanes/callers remain in [NATIVE_ABI.md](../ios/NATIVE_ABI.md).

No one-to-one mapping is claimed between PSP **0x088AC5E0 / 0x088AC308 / 0x088AC870** platform tasks and native **0x100454684** GameKit matchmaking update, or between PSP ctl callback **0x088AC0E8** and any particular native delegate. Those are lifecycle responsibilities requiring a bridge. Native local-identity aliases **0x10035F0C8 / 0x10035F100** and roster wrapper **0x1004570DC** correspond in role to PSP MAC/peer queries, not identical structures or roster order. Full group-name/bit30/leader mapping remains UNKNOWN.
