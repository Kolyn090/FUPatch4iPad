# Original-game behavioural harness (Phase 1 2026-12-07; Phase 2 verification 2026-12-08)

> **Phase 2 (uncommitted):** the harness now checks the PRO membership invariant, and adds
> return-order, genuine-disconnect/rejoin, repeated-quest and hall-resynchronization scenarios.
> With the Phase 2 refactor: 8 scenarios, **365 assertions PASS**. Against the `8faaa60` MHNet
> sources with the same harness: **45 FAIL**, all of them the invariant. See "Phase 2 verification" below.

> **I3 internet relay model (uncommitted, 2026-12-09):** SimPostoffice, NAT, PPSSPP relay mode and
> five internet scenarios. Full run: **463 PASS** (the 365 LAN assertions unchanged, plus 98). See
> "I3: internet relay model" below and `INTERNET_MULTIPLAYER_INVESTIGATION.md` §17.

> **I4 relay transport (uncommitted, 2026-12-09):** the iPad's real MHNet joins the internet world
> with its production relay transport: four scenarios, 319 assertions. Full run: **782 PASS**
> (LAN 365 and I3 98 unchanged). See "I4: the iPad's real MHNet over the relay" below and
> `INTERNET_MULTIPLAYER_INVESTIGATION.md` §18.
>
> **I5 host names and internet address policy (uncommitted, 2026-12-09):** the iPad's relay
> profile may name its server or use a public address. Full run: **827 PASS** (LAN 365, I3 98 and
> I4 319 unchanged; new relay_mhnet_dns 45). See "I5" below and §19 of the investigation.

Status: **Phase1 immediate objectives PASS; resumable, test-only, uncommitted.** The original
QuestNet routines reproduce the asymmetric removal offline. No production code was edited in
this increment; pre-existing production working-tree changes are preserved. This does not
prove a production correction or replace physical acceptance.

Run: `multiplayer/native/mhnet/test/original/run_original_harness.sh [all|lan|internet|<scenario>] [--verbose]`.
LAN scenarios: two, native, three, four, psp_first, ipad_first, disconnect, control. Internet (I3):
relay_protocol, relay, relay_window_master, relay_window_120, relay_p2p_nat. I4: relay_mhnet_two,
relay_mhnet_three, relay_mhnet, relay_mhnet_window. I5: relay_mhnet_dns.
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
| `simnet.{hpp,cpp}` | Simulated IPv4 LAN (TCP with FIN/RST, UDP with broadcast) and the PRO group membership. I3: NAT, shared public addresses, path failures, receive limits. **Model.** |
| `simpostoffice.{hpp,cpp}` | I3: the aemu_postoffice relay server (TCP mode) on SimNet. **Model.** |
| `relay_checks.{hpp,cpp}` | I3: SimPostoffice and NAT against hand-written wire fixtures (`relay_protocol`). |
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

## Phase 2 verification (2026-12-08)

The property is "PRO membership is authoritative": after every step, the iPad's
`getMatchPlayers:` lists exactly the PRO members other than the iPad, and every iOS peer edge
lists every PRO member. The original-behaviour assertions of the 4E.4 case are kept unchanged in
substance: the native vector apply still sets the departed iPhone to 6, each PSP still marks it
failed, and the iPad game still issues exactly one `deletePlayer:`. Only the old assertion that
the deletion *removes* the iPhone ("4E.4 reproduced") is replaced by the invariant, because that
removal is the defect.

Every scenario runs two quests with the same hall group (repeated quests) and checks the hall
rosters against PRO once every hunter is back in the hall (hall resynchronization):

| Scenario | Hunters | Quest 1 return order | Extra | Refactor | Baseline `8faaa60` |
|---|---|---|---|---|---|
| two | iPad, PSP | PSP, iPad | | 32 PASS | 32 PASS |
| native | iPad, iPhone | iPad, iPhone | | 32 PASS | 32 PASS |
| three | iPad, iPhone, PSP | iPhone (4E.4), PSP, iPad | | 47 PASS | 9 FAIL |
| four | 2 iOS, 2 PSP | iPhone (4E.4), iPad, PSPs | | 60 PASS | 11 FAIL |
| psp_first | 2 iOS, 2 PSP | PSP1, iPhone, PSP2, iPad | | 56 PASS | 11 FAIL |
| ipad_first | 2 iOS, 2 PSP | iPad, PSP2, iPhone, PSP1 | | 56 PASS | 5 FAIL (quest 2) |
| disconnect | 2 iOS, 2 PSP | PSP2 disconnects mid-quest and rejoins; then iPhone, PSP1, iPad | iPhone disconnects/rejoins in quest 2 | 64 PASS | 9 FAIL |
| control | 2 iOS, 2 PSP | iPhone, PSP ticks withheld | | 18 PASS | 18 PASS |

Quest 2 always returns in reverse member order. A genuine disconnect is the hunter's original
QuestNet teardown (its sockets close) plus a PRO leave. The checks: MHNet removes that hunter from
the iPad hall roster, the iPad stream to it ends, the iPad's original quest stops counting it
(status 6 in the Phase 2 run), the other quests continue, and after the PRO rejoin it is listed
again.

New observation (baseline): the removal is not iPhone-specific. In `psp_first`, PSP1's own quest
exit makes the iPad set PSP1 to 6 and the baseline adapter erases PSP1 while PRO still lists it.
In quest 2 of `ipad_first`, PSP2's exit does the same. The Phase 2 run keeps them listed.

How the baseline was run: `git archive 8faaa60 multiplayer/mhnet multiplayer/native` into a
scratch directory, with this harness's `harness_main.mm` and `run_original_harness.sh` copied
over, so only MHNet differs. The harness uses no Phase 2 API. Logs, the working-tree diff and
the suite results are kept in `multiplayer/local/harness/phase2-verification-20261208/`.

Model changes that follow the contract (not test relaxations), documented in the code:
- The iOS peer edge models MHNet's game-facing contract, so it follows Phase 2. The roster is
  PRO, the game's `deletePlayer:` is advisory, and an ended stream accepts sends only while the
  peer is a PRO member. The adapter's 0x6205 departure exception is not modelled, because the
  edge has no hall path. In the baseline run the edge still uses this Phase 2 model, so the
  baseline failures come only from the real iPad MHNet.
- `SubjectBackend` calls the hook from host code, so the iPad's `game.delete` events report the
  caller as `unknown`. Caller classification is unit-tested instead (`native_presence_tests`
  callsites).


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
- Phase 2 covers the return orders in the table, two quest generations, and genuine PRO loss
  with FIN for one PSP and the iPhone. Not covered: a peer that dies silently (SimNet has no
  path timeouts), mixes with a second MHNet iPad, LobbyNet/hall-watchdog callers, and full
  PPSSPP blocking/buffer timing.
- Phase 2 does not suppress game status 6 or change original timers. The game still decides
  quest state; only MHNet's membership projection and stream contract changed.

Resume with the same `run_original_harness.sh all` command (build once, five processes), or select
one scenario. To reuse the retained binary without rebuilding, set the four `MHNET_ORIGINAL_*`
image/artifact environment variables to the paths at the top, then run the executable with a
scenario name. No dependencies, image extraction or new static analysis are needed.


## I3: internet relay model (2026-12-09, uncommitted)

Purpose: the offline world that I4's relay transport and later PPSSPP interop are tested in. It
reuses this harness (SimNet, the PRO model, the PPSSPP model, original QuestNet under Unicorn);
no new framework.

What was added (all **models**, documented in the code with their sources):
- **SimNet NAT.** `set_nat(host, public)`: outbound TCP from a NATed host is seen with the NAT's
  public IPv4 and a fresh public port; nothing outside that NAT can connect or send UDP to it,
  including to the public address (no forwarding). Several hosts may share one public address.
  `sever_host` resets every connection of a host (network loss); `abort` resets one connection;
  `set_receive_limit` models a receiver that stops reading. With no NAT configured nothing
  changes (the 365 LAN assertions are identical).
- **PRO model.** `ProMember::seen` is the login's source address (the NAT's public address);
  `ip` is what CONNECT announces. Internet scenarios announce `relay_only` synthetic ids,
  including 225.0.0.0 and 0.1.0.0.
- **SimPostoffice** (`simpostoffice.cpp`): §14.2-14.7 of the investigation. Init records and
  the 5 s init timeout, PDP routing with source overwrite and no broadcast fan-out, listen /
  connect / accept with the notice and both 10-byte records, the 5 s connect limit, re-framed PTP
  blocks, pair-close propagation with queued data delivered first, duplicate-key replacement,
  20 sessions per MAC, 4000 sessions, the 512,000-byte output queue (receiver disconnected),
  strict mode against a 100 ms PRO snapshot. Test controls: output latency, output fragment size,
  crash/restart, kill one MAC. It holds PRO membership read-only, so relay state cannot change
  the roster. It does not use MHNet's I2 codec.
- **PPSSPP relay mode** (`ppsspp_adhoc.cpp`, `World::relay`): follows `RelayTransport` in
  `Core/HLE/AdhocTransportRelay.cpp` at the reference commit (read on the web, not imported):
  connects in the background with retries on the next `PtpConnect`, a random source port when the
  game passes 0, the listen port as `lport + portOffset`, master's background accept queue (or
  1.20.4's accept-on-call), one notice at a time, paced receive queue (950 us + 0.65 us/byte),
  block clamping, fatal zero or oversize blocks, lazy PDP re-creation, the 15 s relay-disable rule.
  Its wire bytes are written by hand in that file.

Scenarios (each a fresh process; artifacts as for LAN):

| Scenario | What it shows | Assertions |
|---|---|---|
| relay_protocol | SimPostoffice and NAT against hand-written byte fixtures; no game code | 45 |
| relay | 3 PSPs (two share one public IPv4) and an iPhone edge behind NATs; 5 quests over the relay: fragmentation, 120 ms latency, a quest exit, a severed path, a 3 s relay outage and restart, a PRO departure and rejoin | 43 |
| relay_window_master | listener's game paused 7 s; PPSSPP master accepts in its own loop | 4 |
| relay_window_120 | same with 1.20.4 accept-on-call: the server closes the connect at 5 s; the retry then connects | 4 |
| relay_p2p_nat | negative control: the same NATs with P2P; the quest does not connect | 2 |

Results: full `all` run 463 PASS, 0 FAIL (`local/harness/build-1DaZix/original_harness`).
Repeated internet scenarios give byte-identical `events.txt`. Hashes, logs and paths:
`local/harness/i3-verification-20261209/verification.txt`. Three deliberate SimPostoffice
mutations (no source overwrite, no pair-close, connect limit +1 s) are each caught by
`relay_protocol`.

Limits (stated, not hidden):
- The iPad's real MHNet does not run in internet scenarios: it has no relay transport until I4.
  iOS hunters there are peer edges, checked for PRO-roster agreement only. (I4 adds the iPad's real MHNet: see below.)
- MHFU's QuestNet sends no PDP while connecting, so PDP relay routing is covered by
  relay_protocol, not by game traffic. Hall (LobbyNet) traffic is still not executed.
- SimPostoffice is a model of the reference server from the I0 reading; strict-mode re-checking
  of held sessions, the order of duplicate replacement versus accept matching, and zero-size
  PTP forwarding are inferred or unverified (both zero-size behaviours are testable).
- The 1.20.4 relay client was not read; `auto_accept=false` is master's client without the
  background queue. PPSSPP's real-time 1 s connect wait (`InstanceSyncStandAside`) is not modelled.
- Real server, real PPSSPP and real network timing remain I6/I7.

Recovery: `run_original_harness.sh internet` (build once, five processes) or one scenario. To
reuse the retained binary, set the four `MHNET_ORIGINAL_*` variables as above and run it with a
scenario name.


## I4: the iPad's real MHNet over the relay (2026-12-09, uncommitted)

Purpose: run the iPad's whole MHNet runtime (hooks, adapter, stream slots, owner, Session, PDP and
PTP bridges) with its production relay transport (`RelayIo`, INTERNET_MULTIPLAYER_INVESTIGATION.md
§18) against SimPostoffice, beside original PSP QuestNet over the PPSSPP relay model.

How it is wired (test code only; production unchanged by the harness):
- `RelayOptions::mhnet`: hunter 0 is the iPad with `SubjectBackend` (the real hooks), not a peer
  edge. `start_mhnet()` writes `servers.json` beside `mhnet.json`, selecting a custom relay
  profile (offset 10000, relay port 27313), as the app's selector would store it.
- The relay and the PRO server sit at 172.16.0.1, a private routed address outside every NAT,
  because I4 keeps the LAN address policy for profile hosts (public addresses come with I5).
- `ProSeam` joins PRO with the iPad's announced id (relay_only id, or the NAT's public address)
  and its login source (`seen`), so the strict relay accepts its connections.
- The iPad's TCP seam is the same `TcpSeam` on SimNet, behind the iPad's NAT. `TcpSeam::connect`
  reports `EINPROGRESS`, which `RelayIo` accepts like the POSIX seam's normalised result.
- `start_quest()` reads the original 6704 roster through a `RelayPdpProbe`: a relay PDP session
  for the recipient's MAC, with init and frame bytes written by hand (not MHNet's codec). The
  frame's source MAC (written by the server) must be the iPad's.
- `report()` prints the iPad hall roster and the iPad's relay counters (`OwnerStats::relay`).
- `disconnect_and_rejoin` rejoins with the hunter's original PRO record.

Scenarios (each a fresh process; artifacts as for LAN):

| Scenario | Hunters | What it shows | Assertions |
|---|---|---|---|
| relay_mhnet_two | iPad, PSP1 (different NATs) | three quests; return orders PSP-first, iPad-first, PSP-first | 57 |
| relay_mhnet_three | iPad; PSP1 and PSP2 behind one NAT; no relay_only, so PRO announces one address for both | shared-token admission and MAC routing; two quests; genuine departure of the later-admitted PSP and rejoin (`shared_token_departures`); the earlier-admitted case as a documented limitation (PPSSPP-identical) | 60 |
| relay_mhnet | iPad and PSP1 share one public IPv4; PSP2, PSP3; relay_only ids; 64-byte server writes | five quests: return order PSP3, iPad, PSP1, PSP2; 120 ms per hop and 7-byte writes with a severed PSP path; a 3 s relay outage and restart; a genuine PRO departure mid-quest and rejoin | 177 |
| relay_mhnet_window | iPad, PSP1 | the iPad's QuestNet listens through MHNet, then its game is paused 7 s; MHNet's own relay acceptance meets the server's 5 s connect limit; the quest connects after resuming | 25 |

Every MHNet scenario asserts: the original 6704 crosses the relay with the iPad's MAC as source;
every original quest connects; `hall_matches_pro` after every quest exit, path failure and relay
outage; no inbound connection to a NATed client; no relay protocol violation, mismatched
acknowledgement or uncertain close on the iPad.

Results: full `all` run 782 PASS, 0 FAIL (LAN 365 and I3 98 unchanged, I4 319); I3 `events.txt` byte-identical to the I3 record; repeated I4 scenarios give byte-identical `events.txt` (`local/harness/build-E9H05h/original_harness`).

Observations (recorded, production unchanged):
- In the 3 s outage the PSPs mark every peer 6 while the iPad's game keeps counting them (3):
  Phase 2 does not report a PRO member's stream end to the game, and no PSP vector can arrive.
  The same holds for a LAN access-point outage, so it is not relay-specific.
- The iPad receives no PDP from game traffic (`pdp_in` 0): MHFU's QuestNet sends none while
  connecting and PSP LobbyNet is not executed. Inbound relay PDP is covered by `mhnet.relay_io`.
- SimPostoffice holds a new strict-mode session until its 100 ms PRO snapshot lists the MAC (an
  inferred detail). `mhnet_relay_hall` waits 12 frames before checking the iPad's PDP sessions;
  MHNet does not depend on that timing.

Limits: one MHNet runtime per process, so other iOS hunters cannot join internet scenarios (the
peer edge has no relay transport); PSP hall traffic is not executed; no real server, PPSSPP or
network timing (I6/I7).

Recovery: `run_original_harness.sh relay_mhnet_two` (fastest), then the other three; `internet`
runs all nine internet scenarios. The retained executable and hashes are in
`local/harness/i4-verification-20261209/verification.txt`.

## I5: relay profiles by host name and at public addresses (2026-12-09, uncommitted)

I5 replaces the LAN address rule for relay profiles with the internet address policy and adds
owner-side name resolution (INTERNET_MULTIPLAYER_INVESTIGATION.md §19). In the harness:
- **Public relay address.** relay_mhnet, relay_mhnet_three and relay_mhnet_window now place the
  iPad's relay and PRO server at the I3 public address 192.0.2.1, the same server the PSPs use.
  relay_mhnet_two keeps 172.16.0.1, standing for a self-hosted relay on a private address. The
  "I4" section's note about the private address applies only to relay_mhnet_two now.
- **`RelayOptions::host` and `resolve_delay_ms`.** `start_mhnet` writes the name into
  `servers.json` and passes a `HarnessResolver` as the runtime's resolver.
  - The resolver answers the one configured name with the relay address once the delay has passed
    in harness time; any other name fails as "no such name".
  - The owner polls it inside its gated steps. The resolver records whether it was ever called on
  the game's thread.
- **The iPad's local address** is now chosen by the internet policy, not taken from `mhnet.json`'s
  `local`. `Interfaces` lists one active interface, so it is the iPad's address behind its NAT,
  as before.

New scenario:

| Scenario | Hunters | What it shows | Assertions |
|---|---|---|---|
| relay_mhnet_dns | iPad, PSP1 (different NATs) | the profile names `relay.harness.test`; the lookup answers after 500 ms while the game keeps running frames; it happens once and never on the game thread; PRO and relay reach the resolved public address; two quests with both return orders; no second lookup within the session; relay health | 45 |

Results: full `all` run 827 PASS, 0 FAIL (LAN 365, I3 98 and I4 319 unchanged with identical `events.txt`; relay_mhnet_dns 45); repeated MHNet relay scenarios give byte-identical `events.txt` (`local/harness/build-7ElHSA/original_harness`).

Recovery: `run_original_harness.sh relay_mhnet_dns`; records in
`local/harness/i5-verification-20261209/verification.txt`.
