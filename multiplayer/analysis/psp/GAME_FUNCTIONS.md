# Stage 3C PSP game function catalog

These are descriptive research labels, not recovered original symbols. Addresses are PSP **MIPS VAs**, not file offsets. CONFIRMED means bounded static instruction/control-flow evidence, not execution. See [analysis configuration](BINARY_IDENTITY.md#analysis-configuration-and-limits), [import sites](IMPORTS.md), [argument contracts](GAME_NETWORKING.md) and [native equivalents](NATIVE_EQUIVALENTS.md). Functions were created at direct-call targets and checked against prologues, returns and delay slots; no complete original boundary table is available.

## Resident function groups

| Entry | Recovered purpose / connected evidence |
|---|---|
| 0x0880ED70 / 0x08899874 / 0x088B0A58 | NUL-terminated copy / choose ULUS10391 and MHP2Q0 or MHP2A0 / copy 24-byte initialization record including group prefix |
| 0x088A748C | Per-peer connection driver; opens/connects or listens/accepts, validates accepted MAC, closes/replaces handles; per-peer records have 32-byte stride |
| 0x088A7860 | Bulk gameplay constructor; six-byte header and record copies; JAL 0x088A79E4→0x088AAFA4, delay-slot `li a2,0x4e21` at 0x088A79E8 |
| 0x088A7BDC | Gameplay datagram polling and peer/header routing |
| 0x088A812C | Reliable gameplay constructor, optional four-byte peer vector, PTP status/backpressure check and send |
| 0x088A8C78 | Complete-record check; copies header of six bytes, checks byte0 length, incomplete/empty/error paths |
| 0x088A8E3C | Reliable receive accumulation, parser loop, queue routing and memmove of incomplete tail |
| 0x088AA14C | Platform-to-game error normalization |
| 0x088AA370 / 0x088AA520 | PTP open / connect; actual SDK calls at 0x088AA4F8 / 0x088AA630 |
| 0x088AA67C / 0x088AA83C | PTP listen / accept; SDK calls at 0x088AA818 / 0x088AA974 |
| 0x088AA9B4 | PTP status/query checks; GetPtpStat at 0x088AABAC |
| 0x088AAC80 / 0x088AAD58 | PTP receive / send; SDK calls 0x088AAD0C / 0x088AADD0, int length cells; send rejects a successful short count with -12 |
| 0x088AAE10 | PTP close; SDK call 0x088AAEAC; invalidates caller handle |
| 0x088AAED0 / 0x088AB028 | PDP create / delete; SDK calls 0x088AAF08 / 0x088AB044 |
| 0x088AAF28 / 0x088AAFA4 | PDP receive / send; SDK calls 0x088AAF4C / 0x088AAFF4 |
| 0x088AC0E8 | ctl event callback and registered game-callback forwarding |
| 0x088AC308 | Platform network utility configuration and asynchronous status pump |
| 0x088AC5E0 / 0x088AC870 | Ordered initialization / teardown; reached Net/Adhoc/ctl imports and handler registration/removal |
| 0x088ACC60 | Copies nine product-code bytes to 0x09A1DC34 |
| 0x088ACCE8 | Copies eight group-name bytes to 0x09A1DC40 |
| 0x088AD87C / 0x088ADA44 / 0x088ADBA4 | Lobby sequence-prefix receive / enqueue / repeated-send pump |
| 0x088ADD80 | Game initializer; passes ULUS10391 literal 0x089B2960 into product setup |
| 0x088AE020 | Scan task; SDK Scan at 0x088AE040 |
| 0x088AE1D4 | Queued group task copies eight-byte selected name |
| 0x088AE2C0 | Peer task; rejects more than three remote peers with game error 0x8052 |
| 0x088AE598 / 0x088AE718 | Lobby constructor rows 10 / 12, IDs 0x6402 / 0x6404 |
| 0x088AE894 | Lobby pump/dispatch boundary; receives through 0x088AFC34 |
| 0x088AFC34 | Lobby length/destination/self filtering; 20-byte header and six-byte identity comparisons |
| 0x088AFE90 | Lobby header constructor; destination copy length 6, body clear at builder+24, sentinel stores at +22/+23 |
| 0x088AFFD0 / 0x088AFFE8 / 0x088B0010 | Body-length writer / u8 append / BE16 append |
| 0x088B00DC | BE16-length-prefixed bytes append |
| 0x088B012C | Lobby send; builder+4 and body-length+20, port 10000, six-byte broadcast destination |
| 0x088B01BC / 0x088B0284 | Select inner destination / append descriptor using size at descriptor+0x12 |
| 0x088B0534 / 0x088B05B8 / 0x088B0604 | WLAN address copy / peer MAC copy / ctl peer-list sizing and fetch |
| 0x088B0724 / 0x088B089C | Scan results versus 24 candidate names / queue chosen group descriptor |
| 0x088B1CA8 | Lobby row 28 / ID0x6701; BE16 plus u8 body |

## Supporting instruction interpretation

The lobby constructor's memcpy-like call copies **6** bytes to builder+14; its clear starts at builder+24. In 0x088B012C, the send arguments are builder+4 and sign-extended body count+0x14. These independent paths establish wire offsets; decompiler pointer scaling is not used as the unit of measure. The native counterparts use +34 / +30 wire length and a 16-byte destination.

PTP-open arguments extend beyond a0–a3 into t0–t3 under the selected EABI. A generic four-register prototype would lose buffer/retry/count/flag evidence. SDK stubs were annotated from existing definitions and final wrapper listings rechecked. `jal` argument setup in the delay slot executes before the callee. Return values pass through v0 even where an automatically inferred decompiler `void` prototype fails to display them.

All local projects, scripts, instruction listings and decompiler outputs remain ignored in `multiplayer/local/stage3c/`. No pseudocode is original game source. Generic MIPS decoding, missing overlays and indirect calls limit coverage; no quest/combat decoder catalog or unrelated component audit was attempted.
