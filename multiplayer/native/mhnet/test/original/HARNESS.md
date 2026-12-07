# Original-game behavioural harness (Phase 1, checkpoint 2026-12-07)

Status: **Phase1 immediate objectives PASS; resumable, test-only, uncommitted.** The original
QuestNet routines reproduce the asymmetric removal offline. No production code was edited in
this increment; pre-existing production working-tree changes are preserved. This does not
prove a production correction or replace physical acceptance.

Run: `multiplayer/native/mhnet/test/original/run_original_harness.sh [all|two|native|three|four|control] [--verbose]`.
It needs Unicorn 2.1.4 (Homebrew, verified with `brew list --versions unicorn`) and the local images
in the gitignored `multiplayer/local`:
- `ios/MH Unite` (decrypted Mach-O);
- `stage4b46/ram_08804000_09b23c80.bin` (PSP RAM dump);
- `psp/EBOOT.ELF` (import stubs only).

Artifacts go to `multiplayer/local/harness/<UTC stamp>/`: the real MHNet diagnostic log and the
configuration, `events.txt`, and original-produced translated `6704-<peer>.bin` records. They
are never deleted. Build executables are retained in unique `local/harness/build-*` directories
so a runtime-only repeat can use the same binary without recompiling.

## Files
| File | Role |
|---|---|
| `guest.{hpp,cpp}` | Unicorn CPU guests. `NativeGuest` (ARM64, Mach-O loader, GOT binding, unslid) and `PspGuest` (MIPS32 LE plus Allegrex instruction emulation). |
| `simnet.{hpp,cpp}` | Simulated IPv4 LAN (TCP with FIN/RST, UDP with broadcast) and the PRO group membership. **Model.** |
| `ppsspp_adhoc.{hpp,cpp}` | PSP adhoc HLE following the in-repo PPSSPP source (P2P transport, non-postoffice). **Model.** |
| `nodes.{hpp,cpp}` | One hunter = one game build running its original QuestNet code. |
| `harness_main.mm` | The iPad's real MHNet runtime, the deterministic owner gate, the OS seams on SimNet, the peer edge, and scenarios. |
| `run_original_harness.sh` | Build and run. |

## What executes as original code (verified by running)
Both builds use the same controller offsets (+0x21 state, +0x22 count, +0x23 self, statuses at +0x68).

| Build | Routine | Address | Result under Unicorn |
|---|---|---|---|
| iOS | Socket backend init (GameKit facade select) | `100217408(0)` | Runs; sets mode 1 (`0x100742910`) |
| iOS | QuestNet wrapper init | `1002C1014` | Runs: controller set up, roster read via `getMatchPlayers:`, `TcpListen:`/`TcpOpen:port:` |
| iOS | QuestNet wrapper tick | `1002C12F4` | Runs every frame: connection management, `TcpAccept`/`TcpConnect`/`TcpSend`/`TcpRecv`, status vector, the status-6 setter `100007FB4` (and its `deletePlayer:`), and `UdpOpen` |
| iOS | QuestNet wrapper exit | `1002C129C` | Wired, not yet exercised in a scenario |
| PSP | Socket backend init (adhoc select) | `088AA304(0)` | Runs; sets `0x09A1D868 = 1` |
| PSP | QuestNet wrapper init / tick / exit | `088AB068` / `088AB1CC` / `088AB1A0` | Init and tick run every frame: PTP open/listen/connect/accept, PDP create, reliable send pump `088A7F6C` (status 6 for a peer whose PTP is not established), `rand` `0880DA7C` |
| iOS | Indexed roster producer / send queue init / lobby flush | `100010F0C` / `100218374` / `100218814` | Original6704 executes into the real MHNet hooks/codec; recipient index/count and actual wire outputs verified for2–4 hunters |
| Both | Every routine these call (controller, pumps, vector apply, setters) | | Executed unchanged |

The iPad's MHNet runs for real: every hook (37 selectors on a host `GameCenterSupport` class), the
Adapter, NativeStreamSlots, the gameplay filter, Session, the PRO ControlSocket and the OwnerThread.
Its OS seams (PRO TCP, UDP, TCP) are connected to SimNet.

## What is replaced (stubbed), per build
iOS imports replaced with exact libc semantics: `memcpy`, `memmove`, `memset`, `bzero`, `memcmp`,
`gettimeofday` (world clock), `rand` (glibc LCG), `__stack_chk_fail`, `__assert_rtn`, and
`objc_msgSend`. Every other import throws "iOS import not modelled". None is hit so far.

`objc_msgSend` is handled by the harness:
- `[GameCenterSupport sharedManager]` returns a token.
- GameCenterSupport selectors go to a backend. For the iPad they are marshalled to the real MHNet
  hooks.
- A minimal Foundation shim covers `alloc`, `initWithLength:`, `mutableBytes`/`bytes`, `length`,
  `retain`/`release`/`autorelease`, `stringWithUTF8String:`/`stringWithCString:encoding:`,
  `initWithUTF8String:` and `UTF8String`. Anything else throws.

Game globals set by the harness, since the game's own boot does not run:
- iOS: the System online bit `*(0x100618350)+0x58B19E4`, a zeroed LobbyNet object
  (`0x1006183C0` slot) and the stack guard.
- PSP: the online flag `*(0x08A632C0)+0xF7A57C` bit 0.

QuestNet data callbacks, which deliver game records to game objects, are replaced with a log line:
iOS `1002C1118`, PSP `088AB35C`. Records are not applied to game state.

PSP CPU: Allegrex-only instructions are emulated in the exception hook: MADD, MADDU, MSUB and
MSUBU, MAX and MIN, CLZ and CLO.

## What is modelled (not original)
- **PPSSPP adhoc** (`ppsspp_adhoc.cpp`, every function cites its PPSSPP source lines).
  - Modelled functions: `PtpOpen`, `PtpConnect`, `PtpListen`, `PtpAccept`, `PtpSend`, `PtpRecv`,
    `GetPtpStat`, `PtpClose`, the PDP functions, the system clock and the MAC lookup.
  - Omitted: the send-buffer timing model, `PtpFlush`, alerts, the port-in-use check, postoffice
    mode, and blocking calls (these throw).
  - Assumes PPSSPP port offset 0 (PSP port = host port).
  - Any import not modelled throws.
- **SimNet**: POSIX-like TCP. Connect completes when a listener exists, otherwise it is refused.
  Close sends RST if unread data remains, otherwise FIN.
- **PRO server**: the PPSSPP adhoc-server protocol as MHNet's FakePro test parses it. The iPad joins
  when MHNet sends CONNECT. It is announced to and removed from the shared group.
- **Peer edge**: iOS hunters other than the iPad.
  - One process holds one MHNet runtime, so they run original QuestNet behind a model of MHNet's
    game-facing contract (NativeStreamSlots return values) directly on SimNet.
  - Their own MHNet internals (owner, stream filter, PRO client) do not run. The edge's UDP
    selectors reuse the production gameplay filter; TCP is modelled directly on SimNet.
  - The edge now implements the wrapper's UDP open/close/receive/send selectors. Empty receive
    returns0; payloads use the existing filter. Unknown selectors still fail loudly.
- **LobbyNet is not executed** on either build. The harness performs hall entry with the game
  wrapper's exact call sequence (`setPlayerGroup:`, `setMatchOnline:`,
  `setFirstMatchMakingFlg:`, `setMatchProc:`, then `update`/`isFirstMatchMaking` polling).
- **The controller quest descriptor is still built by the harness**: local index, count, entries
  with stride0xEC (iOS) /0xC8 (PSP), identity at+0. It is not populated by executing LobbyNet.
- **The original6704 producer and queue/flush execute.** For each remote, native100010F0C gets
  a synthetic upper roster: identity+0, descriptor+10 (length18 at+22), minidata+28 (lengthBA
  at+E2; status4 at+E1), index+E6, strideEC. Name is a synthetic UTF16 name; offers, room/owner,
  flags, reserved fields and all other profile bytes are zero. These are controlled structural
  inputs, not a recovered game/save profile. The codec validates I/D/B and routes the record;
  actual PSP-layout outputs (412/605/798 bytes for2/3/4 entries) are retained. Native receivers
  also see PSP wire; their LobbyNet is not executed by the peer edge.
- PSP6704 builder088B2854/reader088B29A4 remain unexecuted. The received wire roster is inspected
  but is not fed into those readers. No claim of end-to-end original LobbyNet departure.
- **Observers** at native100007FB4 and1000099AC, PSP088A84B4 record real setter calls and vector
  inputs without replacing instructions or setting statuses. PSP setter arguments are
  `(controller,index,status)`; native setter is `(index,status)`.
- **Determinism**: the MHNet owner thread runs for real, but its clock is gated. The first clock
  read of each step (`BackendOwner::step`) waits for a permit, and the frame loop grants exactly two
  steps per game frame. The owner never runs concurrently with guest code.

## Verified results and recovery checkpoint

Command: `multiplayer/native/mhnet/test/original/run_original_harness.sh all`.
Five fresh processes use one compiled executable, each with its own MHNet runtime/world.
All **57 assertions PASS**, with no CPU faults or unmodelled calls:

| Scenario | Participants | Result / artifacts under `multiplayer/local/harness/` |
|---|---|---|
| two | iPad + PSP | Connected at600 frames; `20261207T035258Z-IE8HYc` |
| native | iPad + iPhone edge | Connected at600 frames; `20261207T035258Z-bH6nMG` |
| three | iPad + iPhone edge + PSP | Connected; original iPhone exit reproduces removal; `20261207T035259Z-RmUM8e` |
| four | iPad + iPhone edge +2PSPs | Connected; original iPhone exit reproduces removal; `20261207T035259Z-7W1bwk` |
| control | Same four; PSP ticks withheld only after exit | No propagated6 or roster deletion; `20261207T035300Z-YstL2v` |

Every connected controller is state4, all participant statuses3, fail/depart bits0 after600
frames. Every original-produced6704 reaches its recipient with correct count/local index; real
MHNet `quest_participants` equals2/3/4. The iPad alone runs the complete MHNet runtime; the second
native remains a documented peer model. Successful status3 connection is not quest-area entry.

**Wiring blocker resolved:** the harness omitted hall `UdpOpen`. `BackendOwner::service_streams`
requires the hall receive-ready barrier (`native_owner.cpp`). `enter_hall` now opens UDP and waits
for that existing barrier before starting QuestNet. Port0 offsets and original index roles
already agree. Initial corrected run `20261207T034355Z` reached state4; the compiler read that
initialization edit during the verification build, so it was not an untouched baseline run.

### Actual removal chain (four-hunter event clock, seconds)

| Time | Executed original path / observed effect |
|---|---|
|20.284 | iPhone `1002C129C` exit; its own status3→5, PRO unchanged |
|20.300 | Both PSPs receive departure command; target status3→5 |
|20.317 | iPad status3→5 (caller100008DF8); PSP PtpRecv model sees FIN |
|20.317 | Both original PSP recv pumps call088A84B4, target5→6; caller/RA088A8F00 (call088A8EF8) |
|21.384 | iPad original1000099AC sees vector `[3,6,3,3]` from peers |
|21.384 | Setter100007FB4 called with target1/status6, RA1000099FC;5→6, one `deletePlayer:` |
|23.284 | PRO still4; actual iPad adapter hall roster excludes iPhone; iPhone edge roster still4 |

The three-hunter chain matches: exit20.217, PSP5→6 at20.250, native vector/removal21.317.
The mechanism is **confirmed within this model**. The first PSP6 in these runs comes from the
**recv-error branch**, not the send-pump GetPtpStat branch proposed initially. The latter remains
statically verified, but must not be claimed as the observed trigger. The PSP HLE model translates
FIN into DISCONNECTED following the referenced PPSSPP source. Real emulator timing is not tested.

Negative control advances the same native game/owner for180 frames after the same original exit,
but withholds PSP QuestNet ticks. The iPad stays status5, fail0, no deletions; PRO and hall roster
retain4. No game timers, status tables, vectors or MHNet production policies are patched. This
control tests the relay dependency, not real paused-PSP liveness beyond3seconds.

Repeated three/four/control runs of the identical binary produce **byte-identical events.txt and
6704 outputs**. Exact input image hashes, executable/source hashes and first/repeat paths:
`multiplayer/local/harness/verification-gjuzm5mn/verification.json`; repeat console results are
beside it. Executable: `local/harness/build-cwFQ0a/original_harness`.
Original failed attempts/artifacts remain retained (missing observer ABI, missing peer UDP seam).

## Why the earlier regressions missed it

4D.2F, 4E.4 eof_drain,4D.3C and core questnet_transport fixtures script one peer's transport
stimuli. They prove that peer FIN/reset can be drained without failing native TcpSend, but never
execute a third-party PSP's recv/setter/vector decisions or native1000099AC. Thus their
no-delete result follows from never supplying the game-produced status6. This harness executes
that missing chain and exposes the roster side effect without forcing `deletePlayer:` itself.

## Remaining limitations and next step

- This is an offline mechanism reproduction, not a replay of the physical capture; exact physical
  caller and timing remain inferred. It does not prove every4E.4 instance has this cause.
- LobbyNet/hall watchdog, rendered hunter lists, player-record callbacks and quest loading/area
  entry do not execute. Asymmetry means actual iPad adapter roster versus PRO and the peer edge,
  not two fully running physical GameKit adapters.
- Only listed platform mixes, one iPhone exit order and one quest generation are verified.
  Repeated quests, genuine PRO loss, remaining exit orders, GameKit callers relying on roster
  erasure, and full PPSSPP blocking/buffer timing remain outside these checks.
- No production correction is implemented. Phase2 may now assess PRO-owned membership and
  quest-scoped deletion/liveness against this reproduction; do not suppress game state6 or
  change original timers merely to make this harness pass.

Resume with the same `run_original_harness.sh all` command (build once, five processes), or select
one scenario. To reuse the retained binary without rebuilding, set the four `MHNET_ORIGINAL_*`
image/artifact environment variables to the paths at the top, then run the executable with a
scenario name. No dependencies, image extraction or new static analysis are needed.
