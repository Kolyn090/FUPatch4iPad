> **Phase18 focus cursor — operator-confirmed physical correction PASS.**
> Operator tested the Phase18 IPA and confirmed the cursor issue is fixed. Individual
> physical regression checklist items were not separately confirmed; MHNet acceptance
> remains unchanged. Accepted IPA SHA25660de029c0437d6d7e0612e72326e68b04ad2f8c553294ffd76068c84f7692619,
> executable642103eb172b5190a8478671032f905d20765c710be8483d41eb2a56c3b8db29;
> preserved under multiplayer/local/phase18/ipad-focus-cursor-r1. Phase17 evidence retained.
> Browser distribution rebuilt with automatic correction in existing ipad-air-m2 only.
> All six iPhone profiles and MHNet payload/configuration preserved. Original-byte,
> executable-result and asset-integrity guards remain enabled. Offline and distribution
> verification details and scope limits: [Phase18 report](phases/research-phase18-focus-cursor.md).

> **Phase17 shell/bottle correction — physical acceptance PASS (user report, December 11, 2026).**
> Both buttons were physically tested on iPad Air M2 and confirmed fully working.
> New physically verified UI baseline: `multiplayer/local/phase17/ipad-shell-bottle-r1/MHFU_mhnet_ipad_air_m2_shell_bottle_correction_r1_public_membership_r8.ipa`.
> IPA SHA-256: `9f616ff38a942563aebe0087b4051b2c3940501ce5c6657f05d4988f8d907a42`.
> Executable SHA-256: `379ffad6fa49a97552bdfb1cda28da6404074ae23c44a63d065d4615dc5ba6e1`.
> Accepted chat and prior UI corrections retained. Existing MHNet r8 payload,
> bundle identity and assets preserved; **MHNet acceptance status unchanged**.
> Browser patcher rebuilt with automatic iPad Phase17 payloads. Vite-bundled engine
> reproduces the accepted executable exactly; iPhone profiles and MHNet payloads retained.
> Accepted IPA retained without rebuild; MHNet acceptance remains unchanged.
> [Phase17 report](phases/research-phase17-shell-bottle.md).


> **Gathering Hall chat UI correction — accepted; retained in the Phase17 baseline.**
> Only layout23 slot19 / geometry83 (type99, ID800, atlas528/528, flags10001)
> receives X12.5, Y247.5, dimensions76.5×121.5 and matching compact touch dimensions.
> Geometry84, hamburger, shared buttons, gestures and visibility/action logic retained.
> Main helper changes one mismatch branch; guarded120-byte extension at10049EB00.
> Ordinary iPad manifest/builder hash and optional distribution hash metadata updated;
> MHNet patch steps/runtime assets and iPhone profiles unchanged. No IPA, game, server,
> physical experiment, commit or push. See [chat implementation report](phases/research-phase16-gathering-hall-chat.md).

> **r8 distribution update — scoped manual PASS (operator report).** Hall-full presentation
> now works in the observed r8 attempt. Both browser device profiles now include the
> attempt-scoped reason correction and28 guarded observer sites. Browser/iPhone distribution
> acceptance beyond that observed iPad scenario remains PENDING. Provisioning, configurations,
> saves and ordinary patching retained. Earlier r7/frozen distribution notes are historical.
> ARM64 and browser compilation only; no tests, complete IPA, gameplay or servers executed.

> **Current native r8: admission-result lifetime correction; manual acceptance PENDING.**
> PID43545 proves rCallbackEnterLobby writes8072, then the roster-read callback writes0
> before LobbyTask presents generic4F0. A separate generation/attempt/object-scoped reason
> now feeds only the two verified common hall-admission Dialog callers. Original result
> writes, failure flags, admission, capacity, cleanup and networking remain unchanged.
> Reason clears after Dialog stores the text, on cancellation or a new attempt/generation.
> Existing localized getters and observer hooks reused; setup is independent of log availability.
> Browser assets remain r7, unchanged by this increment. Earlier scoped r7 PASS does not
> establish this failing path or r8 acceptance. No tests/gameplay/server launches.

# FUPatch4iPad / MHPatch — Project Handoff

> **Browser MHNet assets promoted to public-membership-diagnostic-7.** Current source
> runtime/provisioning plus guarded r7 executable patches on both existing device profiles.
> Historical frozen-I8 distribution notes below are superseded. Browser-generated iPad/iPhone
> manual acceptance remains PENDING; scoped hall-full manual PASS remains separate.
> No tests/full IPA/gameplay/server launch/commit/push. See patch asset README and admission docs.

> **Current manual result: scoped PASS — hall-full rejection and correct localized message.**
> Operator-reported only; broad r7 diagnostics and r6 owner-reference acceptance remain pending.
> Native source: public-membership-diagnostic-7. Browser distribution remains frozen at
> I8 r2 + provisioning (i8-seat-compatibility-2), without subsequent public-membership changes.
> Earlier PENDING presentation notes below are historical. See PUBLIC_MEMBERSHIP_ADMISSION.md
> checkpoint section for unresolved issues. No new tests/builds/gameplay for checkpoint.

> **Public membership r7: passive error-flow diagnostic, manual acceptance PENDING.**
> Original admission completion,18 shared-result writes, matchEnd state, and final
> Dialog/MessageDialog caller/text ID observed through guarded static observer hooks.
> Runtime public-membership-diagnostic-7. r6 behavior and diagnostics preserved; no new
> result/text/network change. Browser assets unchanged. No tests/gameplay/server launches.

> **Public membership r6: manual acceptance PENDING.** Minidata room-owner references
> can use validated PRO discovery identities independently of routing admission. Only this
> field gains generation-bound relay catalog fallback; source/header identities and status16
> filtering remain unchanged. Capacity, Phase2, promotion, timers and solo entry preserved.
> Runtime public-membership-diagnostic-6; r5 patches/diagnostics retained. Browser assets
> unchanged. No tests/gameplay/server launch.

> **Public membership r5: manual acceptance PENDING.** LobbyTask common-error selector
>10023108C now handles8072 with existing localized25E, preserving result/flags/cleanup.
> Five direct2108 consumers audited; both common EnterLobby failure consumers covered.
> r4 diagnostics retained with explicit core_gen/native_gen fields. Runtime
> public-membership-diagnostic-5. Browser assets unchanged. No tests/gameplay.

> **Public membership r4 diagnostics: manual acceptance PENDING.** Unsampled registration
> observations cover6003/6004/6005/6101/6201/6202 at policy, destination, physical send,
> transport/codec/recipient/queue/native-copy and activation discard stages. Existing logger
> retention and bounded-buffer failure accounting retained. Runtime public-membership-diagnostic-4.
> All r3 behavior/presentation retained; browser assets unchanged. No tests or gameplay.

> **Public membership r3: manual acceptance PENDING.** Arcade selector10042B89C now
> selects existing hall-full index4C for preserved result8072. Retains r2 EnterHall
> presentation patches, membership corrections and diagnostics. Browser assets unchanged.
> Runtime public-membership-diagnostic-3. No tests or gameplay executed.

> **Public-membership r2 hall-full presentation: manual acceptance PENDING.** Runtime
> public-membership-diagnostic-2. Scoped static iPad selector branches let8072 reuse localized
> lobby message0x25E through the original Dialog API; original result/predicates/cleanup stay.
> Passive hall.admission_response logs actual delivered6202 statuses. PID43073 supports
> continued PRO membership with overflow/opaque metadata but does not expose its rejection
> status. Browser assets unchanged. See PUBLIC_MEMBERSHIP_ADMISSION.md r2 for exact evidence.
> No tests, gameplay or server launches.

> **Public membership admission correction implemented; diagnostic manual acceptance PENDING.**
> Runtime public-membership-diagnostic-1. PRO discovery catalog256 is separate from the
> unchanged four-hunter projection; waiting peers do not evict admitted hunters. Genuine PRO
> removal can promote an oldest waiting peer. Remote names are bounded128-byte metadata,
> with strict identity/collision checks retained. pro.membership counters added. Browser assets
> deliberately NOT updated. See multiplayer/docs/PUBLIC_MEMBERSHIP_ADMISSION.md for bounds,
> shared-token limitations and verification scope. No tests or gameplay executed.

> **Browser MHNet distribution integration implemented; manual acceptance PENDING.** Optional
> checkbox for ipad-air-m2 / iphone12-14 only; other profiles preserve ordinary behavior.
> Sparse executable deltas and runtime/config/list hashes are in patches/mhnet; accepted UUID,
> observer hooks and device patches reused. First-launch bootstrap seeds only missing configs;
> existing config/MAC/saves/diagnostics preserved. Existing config without servers.json retains
> legacy LAN. Browser explicitly replaces bundled MHNet assets and preserves input bundle ID.
> ARM64 compilation and TypeScript/Vite build PASS; no tests, full IPA build or gameplay.
> I8 r2 source runtime plus provisioning retains its runtime label; identify this distribution
> dylib by its pinned asset SHA256. See patches/mhnet/README.md for reproduction and scope.

> **Current I8 r2: scoped manual physical PASS.** Operator confirms the UIKit panel, hall
> selection and seat interaction work. Runtime i8-seat-compatibility-2. No new log reviewed;
> unexercised settings, hall values and platform combinations remain unverified. Previous
> PENDING/source-only notes below are historical. No tests, rebuild or gameplay by the agent.

> **I8 r2 seat compatibility implemented; physical acceptance PENDING.** Existing codec now
> carries directed X11/12/13 and broadcast release X12, exact2-byte slots, and translates seat
> claim native0x92 ↔ PSP0x8C. Game-owned availability, occupancy and animation unchanged.
> Runtime i8-seat-compatibility-2; I8 UI, LAN/relay and Phase2 retained. See the seat section of
> ORIGINAL_MULTIPLAYER_LOGIC.md. No tests or gameplay executed; compilation/package checks only.

> **I8 source implementation ready for review; manual acceptance PENDING.** Standalone UIKit
> panel: three-finger hold outside a session; LAN/official/custom profiles, halls01–24, HTTPS
> refresh/cache/bundled fallback, next-session configuration reload using the actual native
> setPlayerGroup ID. Working r3 transport preserved. ARM64 syntax and dylib link PASS; no tests, game,
> server, IPA, commit or push. See multiplayer/docs/I8_NATIVE_SETTINGS.md for packaging and limits.
> **Operator additionally reports public multiplayer success over both Wi-Fi and cellular.**
> No separate cellular diagnostic log was reviewed. The r3 log actually requests24005 in the
> failed early attempts, then24000 in successful generation4; never assume a fixed native ID.

> **Current I6: scoped manual r3 PASS on socom.cc Hall06.** Operator confirms gameplay,
> completion, rewards and hall return. Native r3 log corroborates PDP/PTP and graceful exit.
> Working mapping reported24005/MHP2Q005; log records24000/room5: discrepancy unresolved.
> No blocking networking defect identified. Other roles/party sizes/servers unverified.
> Earlier PENDING/preparation statements below are historical. See investigation acceptance
> section for evidence and diagnostic limitations. No new tests or gameplay executed.

> **I6 r3 Hall 06 selection:** explicit `halls` now decouples the native custom hall ID
> from the validated Q-family PRO group index. Default 24000/MHP2Q000 unchanged.
> r3 config maps 24000 to MHP2Q005, preserving r2 diagnostics and servers.json.
> Runtime `i6-public-relay-diagnostic-3`; manual gameplay pending; no tests executed.

> **I6 r2 passive diagnostics:** runtime `i6-public-relay-diagnostic-2`; retained PRO terminal
> socket status/errno and Session failure/layer, logged independently of relay-counter sampling.
> Quest-board 0x66xx/0x67xx outgoing translation observations and incoming native-delivery
> records bypass shared sampling. These are distinct stages, not remote-consumption proof.
> Public-relay r1 hall watchdog callbacks retained the member; later control closure caused
> update10000 and matchEnd. Initiating closure reason remains unknown from r1.
> No networking behavior changes or tests/gameplay executed. Manual acceptance remains pending.


> **Mandatory gameplay/testing policy — current, supersedes prior I6 authorizations.**
> All gameplay and multiplayer experiments are manual and user-operated. The agent must not
> launch/control PPSSPP or MHFU, launch multiplayer experiment servers, automate gameplay,
> menus or input, or conduct experiments independently. **Tests require explicit user
> authorization.** The agent may implement code/passive logging, prepare authorized builds and
> manual instructions, analyze user-collected evidence and investigate with static analysis.
> Logging must support ordinary play without timed coordination, debugger interaction or game
> automation. Diagnostic retention remains unlimited; preserve all existing evidence.
> This supersedes earlier autonomous I6 execution/process-management approvals and commands below.
> Canonical instructions: [AGENTS.md](../AGENTS.md).

> **Standing requirement: diagnostic retention has no limits.** MHNet diagnostic writers keep every
> file: no file-count limit, size cap, rotation, archival, replacement or automatic deletion; new
> files never overwrite earlier ones. Memory-safety bounds and protocol validation are unaffected.
> Do not reintroduce retention restrictions without the user's explicit authorization. See
> [AGENTS.md](../AGENTS.md).

> **I6 iPad IPA prepared — compilation/package inspection PASS; gameplay PENDING.**
> Runtime `i6-public-relay-diagnostic-1`; unique artifact/report under
> `multiplayer/local/i6/public-relay/ipad-r1/`. SHA256
> `82197eab63999210a1c1e6f2b9125032444be8cf72d58c2fcf3948f0c5503fc6`.
> Verified Phase2 iPad base preserved byte-for-byte except the ARM64 dylib; added bundled relay
> profile. Same bundle/display/executable. **Manual configuration still required:** merge/copy
> `local/i6/public-relay/servers.json` into device Documents/MHNetConfig/servers.json; bundled
> resource is reference-only. Keep mhnet.json, mhnet-mac and saves. Server socom.cc, PRO27312,
> TCP relay27313, offset10000. Unsigned dylib/app requires compatible in-place signing/install.
> No tests, games, servers, gameplay automation, commit or push performed for packaging.
> Compile corrected one diagnostic-only invalid ControlSocket field to report closure state.
> Detailed report and manual protocol: delivery-report.json and INSTALL_AND_PLAY.md beside IPA.

> **Current I6: public-relay manual-verification preparation (`6f43d39` + uncommitted diagnostics).**
> Local reference-server work is abandoned. Existing I4/I5 internet TCP relay implementation is
> retained; no protocol/networking-policy correction is justified by current evidence. Runtime
> `i6-public-relay-diagnostic-1` adds passive `server.connection`, `relay.links`, `relay.io`
> accounting plus `quest.gameplay` for the existing PDP owner counters; queued blocks, successful
> TCP syscalls, decoded traffic and native delivery stay
> distinct. LAN and Phase2 ownership are unchanged. Changes are source-reviewed only: **no tests,
> compilation or IPA build performed**. Historical baseline827 assertions do not verify these edits.
> Prepared `local/i6/public-relay/servers.json` uses socom.cc, PRO27312/relay27313/offset10000;
> no public service/availability/interop claim. Preserve existing mhnet.json, mhnet-mac and saves.
> See investigation §21 for configuration, diagnostics and ordinary-pace manual protocol.
> All gameplay/server operation and testing remain user-controlled; no automated launch/input,
> timed recording or debugger. Public PDP/PTP and original-game inbound PDP/native delivery are
> **PENDING**. Next: separately authorized packaging/verification, then user-supplied logs.

> **Internet multiplayer: direction approved, I0 done (read-only, 2026-12-08, uncommitted).**
> [Investigation and protocol contract](../multiplayer/docs/INTERNET_MULTIPLAYER_INVESTIGATION.md),
> §14 for I0.
>
> User decisions:
> - support PPSSPP's `aemu_postoffice` relay with an independent client written from documented
>   wire behaviour (no GPL code copied or linked without review);
> - TCP first, ENet deferred;
> - the direct LAN transport and Phase 2 PRO ownership are preserved;
> - server profiles use PPSSPP's server-list format;
> - hall and quest logic stay independent of the transport.
>
> Protocol target: `aemu_postoffice` `5605688f`, the pin of PPSSPP master `5371a01`. Wire
> compatible with 1.20.4's pin `530fee54`.
>
> Key findings:
> - PTP blocks carry a `u32` LE size prefix.
> - The reference server's default strict mode restricts relay routing to the PRO game and
>   group, and requires the relay connection's IP to equal the PRO login IP.
> - Default `adhocctl_relay_only` puts a synthetic id in the PRO IP field. Today's
>   `validate_peer` (`registry.cpp:16`) would reject large ids, which is session-fatal through
>   `session.cpp:150-152` once LAN admission is lifted.
> - Connect refusal and accept timing are about 5 s, not an immediate RST.
> - There is no authentication or encryption.
>
> Server selection (decision, 2026-12-08):
> - The initial release uses a native UIKit panel owned by MHNet (roadmap I8, after relay
>   interoperability is established at I6).
> - It covers the official PPSSPP list, custom servers and LAN mode, applies each server's
>   transport and ports automatically, and keeps the selection across launches.
> - It is independent of the networking code: it talks only to a server-profile store.
> - Integration with MHFU's original UI is deferred. No game UI reverse-engineering is needed.
>
> I8 details (decision, 04:12Z):
> - The selector opens from the existing native patch settings panel. Open item: no in-app
>   settings panel was found in the repo, only the browser patcher UI.
> - The selected profile persists, and custom profiles are stored separately.
> - The list comes over HTTPS from metadata.ppsspp.org (verified), with the GitHub asset as
>   fallback, then the last valid cached list, then a bundled copy. ATS stays enabled.
>
> I0 follow-up: no wire changes after the `5605688f` pin. 1.20.4 accepts relay PTP only on the
> game's accept call. MHNet tolerates zero-size PTP blocks on receive and never sends them.
>
> **I1 (server-profile configuration): implemented, uncommitted (2026-12-08).** Details are in the
> [report §15](../multiplayer/docs/INTERNET_MULTIPLAYER_INVESTIGATION.md).
>
> New files and model:
> - `mhnet/server_profile.hpp/.cpp`, with the JSON reader moved to `src/json_subset.hpp`.
> - `ServerProfile` with lan, direct and relay transports, PRO and relay ports, offset and
>   source.
> - `servers.json` in `MHNetConfig` holds the persistent selection plus custom profiles, saved
>   atomically.
> - The PPSSPP-schema official list comes from a cache file, with a bundled fallback.
>
> Compatibility:
> - `mhnet.json` schema 1 is unchanged and becomes the legacy `lan` profile.
> - Schema 2 makes `server` optional.
>
> Sessions:
> - Each session copies its profile at start, so the profile can't change during a session.
> - Only LAN profiles may start a session. Relay and direct profiles are refused before any socket
>   (`profiles_refused`).
> - No relay transport, DNS or UIKit yet. Phase 2 membership is untouched.
>
> Verification:
> - core 33/33, including the new `server_profile` with 161 checks;
> - native host normal, ASan and TSan 2,392 each;
> - hunter 24;
> - harness 365 PASS;
> - iOS dylib compiles.
>
> I2 relay codec (2026-12-08, uncommitted): investigation §16.
> - `mhnet::relay` in `relay_codec.hpp/.cpp`: init, PDP, PTP notice/ack and PTP block
>   encoders, plus incremental decoders that handle partial input and consecutive frames.
> - Sizes are checked before allocating; oversize frames make the decoder fail permanently;
>   zero-size PTP blocks are refused on send and skipped on receive.
> - Port offset helpers match PPSSPP's `offset_port_simple` and `reverse_port_simple`.
> - No sockets, profiles, game state or membership. Nothing calls it yet.
> - Tests use hand-written wire fixtures (8,293 checks, clean under ASan/UBSan). Core 34/34;
>   host, hunter, harness and iOS compile unchanged.
>
> I3 SimPostoffice (2026-12-09, uncommitted): investigation §17, `HARNESS.md` "I3".
> - Additions to the existing Unicorn harness:
>   - SimNet NAT, with hunters sharing one public IPv4 and no inbound paths;
>   - a PRO login source address, and `relay_only` ids;
>   - SimPostoffice (the relay server, from the I0 contract);
>   - a PPSSPP relay mode for the PSP model.
> - Five internet scenarios with original PSP QuestNet, 98 assertions:
>   - `relay_protocol`, with hand-written byte fixtures;
>   - `relay`: five quests with fragmentation, latency, a severed path, a relay outage and
>     restart, and a PRO leave and rejoin;
>   - `relay_window_master` and `relay_window_120`, for the 5 s acceptance window;
>   - `relay_p2p_nat`, the negative control.
> - Relay closure never changes PRO membership or the iOS edge roster. The strict relay follows
>   PRO.
> - Verification:
>   - harness 463 PASS (LAN 365 unchanged), with deterministic repeats;
>   - core 34/34, host ×3, hunter 24, and the iOS compile all pass.
> - Recovery: `run_original_harness.sh relay_protocol | internet | lan`. Records are in
>   `multiplayer/local/harness/i3-verification-20261209/`.
> - The iPad's real MHNet is not in internet scenarios until I4 gives it a relay transport.
>
>
> I4 relay transport (2026-12-09, uncommitted): investigation §18, `HARNESS.md` "I4".
> - `RelayIo` (`mhnet/relay_io.hpp/.cpp`) carries PDP and PTP over TCP to an `aemu_postoffice`
>   relay with the I2 codec: one connection per PDP port, listener, connect and accept; routing by
>   MAC; the profile's port offset applied once; MHNet's 8,192-byte datagram ceiling enforced at
>   the boundary (8,193-10,240 inbound discarded and counted, larger closes and re-opens).
> - It sits behind the existing seams: `PdpBridge` and `PtpBridge` now drive `PdpDatagramIo` and
>   `PtpStreamIo`, extracted from the UDP and TCP backends. LAN calls are unchanged.
> - Relay sessions use MAC identity: PRO addresses are opaque tokens (relay_only ids, or one public
>   address shared by several members). A shared-token PRO DISCONNECT removes the most recently
>   admitted member with that token, the PPSSPP rule.
> - Phase 2 is preserved: `RelayIo` never changes membership. Relay connection loss re-opens
>   bindings with backoff (250 ms to 8 s); stream ends go through the Phase 2 contract; total loss
>   is a diagnostic (`relay` path lost). No relay-specific hall or quest policy.
> - Relay profiles start when the host is an IPv4 literal under the LAN address policy. DNS and
>   public addresses stay in I5.
> - Diagnostics: change-only `relay` and `relay.data` records, counts only, no MACs.
> - Verification:
>   - core 35/35 (new `relay_io`, 171 checks) in normal, ASan/UBSan and TSan builds;
>   - native host normal, ASan and TSan 2,392 each; hunter 24; iOS dylib compiles;
>   - harness 782 PASS: LAN 365 and I3 98 unchanged, plus 319 for the iPad's real MHNet in
>     four relay scenarios (2, 3 and 4 hunters, shared public IPv4 and shared PRO address,
>     fragmentation, latency, return orders, repeated quests, a severed path, a relay outage and
>     restart, a genuine PRO departure, the 5 s acceptance window).
> - Observations for review: during a total relay outage the iPad's game keeps counting peers
>   (Phase 2 contract, same as a LAN outage); no inbound PDP from game traffic reached the iPad in
>   the harness.
> - Recovery: `run_original_harness.sh relay_mhnet_two`, then `internet`; source snapshots in
>   `multiplayer/local/i4-checkpoints/`; records in `multiplayer/local/harness/i4-verification-20261209/`.
>
> I5 host names and internet address policy (2026-12-09, uncommitted): investigation §19,
> `HARNESS.md` "I5".
> - **Address policy by transport.** LAN profiles keep `LanPolicy` unchanged, with no migration.
>   Relay profiles use the new `InternetPolicy`:
>   - the server is private or public, never loopback, link-local, multicast or reserved;
>   - the local address comes from the route, else the single active interface, and is never
>     guessed;
>   - there is no peer allowlist, since peers are admitted by MAC.
>   Direct internet P2P stays refused.
> - **Host names.** A `HostResolver` runs `getaddrinfo(AF_INET)` on a worker per lookup, polled by
>   the owner, never on the game thread or blocking the owner.
>   - The name is resolved once per session start, before any socket, and only the first IPv4
>     result is used. There is no fallback to another address, server or transport.
>   - Failure, timeout (10 s), cancellation, shutdown and the adapter deadline all end the pending
>     join cleanly, and a late result is never used.
> - Diagnostics: a change-only `resolve` record (family 4, counts, duration, resolver code). It
>   never carries the name or an address.
> - Phase 2 membership is unchanged. The total-relay-outage behaviour stays as documented (§18.5),
>   with no new roster policy. IPv6/NAT64 is deferred (§19.6).
> - Verification: core 37/37 (new `internet_policy`, `host_resolver`) in normal, ASan/UBSan and
>   TSan builds; native host normal, ASan and TSan 2,402; hunter 24; iOS dylib compiles; harness
>   827 PASS (LAN 365 unchanged; the iPad's relay at the public I3 address; new
>   relay_mhnet_dns).
> - Recovery: `run_original_harness.sh relay_mhnet_dns`; snapshots in
>   `multiplayer/local/i5-checkpoints/`; records in `multiplayer/local/harness/i5-verification-20261209/`.
>
> Next: I6 (local interop with a real `aemu_postoffice` and desktop PPSSPP; downloads need
> approval). Mandatory acceptance criterion: inbound relay PDP produced by original game traffic.

> Physical acceptance of `phase2-pro-membership-1` (2026-12-08, operator report): **PASS for the
> observed scenario.** The iPad no longer lost the iPhone hunter after returning from a quest, which
> was the 4E.4 failure. No device logs have been analysed yet. Not physically verified: other
> return orders (PSP-first, iPad-first), genuine disconnect and rejoin, repeated quests, 0x6205
> departure, the documented residuals, and the deferred pre-0x6704 two-participant default. Those
> remain verified offline only (harness) or open.

> **MHNet Phase 2 — committed `282f763` (local, not pushed); IPAs prepared; physical acceptance
> PENDING (2026-12-08).** PRO membership is the only writer of the iPad hall roster. The game's
> `deletePlayer:` is advisory for a PRO member; the one exception is a peer whose own 0x6205
> departure was received. Presence expiry is removed, and the PSP status vector is forwarded
> unchanged. One stream liveness contract: an ended stream to a PRO member is remote-closed
> (`TcpSend` 0); failure only after PRO loss, session end or a local fault. Decision diagnostics:
> `game.delete` (caller, outcome, slot), `quest.vector`, per-caller `lobby.presence`,
> `member_closed`. Runtime version `phase2-pro-membership-1`.
>
> **IPAs** (`multiplayer/local/phase2_pro_membership_r1/`). Same accepted sources as 4E.4; only
> `Frameworks/libmhnet_native.dylib` is replaced, verified member by member. Hashes are in
> `preparation-report.json`.
> - iPad `MHFU_mhnet_ipad_phase2_pro_membership_r1.ipa`: SHA-256
>   `ab6de9cb4512c5a76e99fc48be1a291e8be80910c634cdfd6986a8c893c5aeda` (source `stage4d3b`).
> - iPhone 12/13/14 `MHFU_mhnet_iphone12_13_14_phase2_pro_membership_r1.ipa`: SHA-256
>   `ca155c104275d12b0df79717837c3c7b8ee5f67f2317b796c5394ec338c3ed0b` (source `iphone12_13_14_gate`).
> - dylib (arm64): `b1bbd3c8345ce149dd9f84cc616fb273ac84159d66cb660251e253c1d3985700`.
>
> **Verification** at `282f763`:
> - core CTest 32/32;
> - native host normal/ASan/TSan 2,327 checks each;
> - hunter runtime 24;
> - probe host OK;
> - original-game harness, 8 scenarios: **365 PASS**, while `8faaa60` fails the membership
>   invariant 45 times with the same harness.
>
> The final pre-commit review passed (ARCHITECTURE_REVIEW §15.1). The harness details are in
> HARNESS.md; the evidence is in `local/harness/phase2-verification-20261208/`.
>
> **Outstanding limitations:**
> - Physical acceptance has not been run. Suggested first run: the 4E.4 case (iPhone leaves the
>   quest first, with PSPs) plus a PSP-first return; check `game.delete ... kept_member` and
>   the full hall.
> - Deferred F8: before the first 0x6704 the gameplay filter assumes two participants.
> - Residuals (documented in §15.1):
>   - a peer that sent 0x6205 but stays in PRO is hidden until the next PRO publication;
>   - a member re-announced with a new IPv4 without a leave can see `TcpSend` 1;
>   - a dead device stays listed until PRO drops it.
> - The harness models (second iOS edge, PPSSPP HLE) and unexecuted LobbyNet are still
>   limitations.
>
> Resume: `cmake --build multiplayer/local/phase2-build -j8 && (cd multiplayer/local/phase2-build && ctest -j1)`;
> `multiplayer/native/mhnet/run_host_tests.sh normal`; `multiplayer/native/mhnet/test/original/run_original_harness.sh all`.

> **MHNet Phase1 original-game harness — immediate objectives PASS (test-only, uncommitted):
> [HARNESS.md](../multiplayer/native/mhnet/test/original/HARNESS.md).** Reused Unicorn2.1.4,
> original ARM64/MIPS QuestNet and real iPad MHNet runtime. The connection blocker was omitted
> harness hall `UdpOpen`/receive-ready initialization, now corrected. Original native6704
> producer/flush traverses MHNet and sets2–4 participant counts. Two/native/three/four/control:
> **57 assertions PASS**,600 connected frames per hunter, no unhandled calls. Three/four reproduce
> iPhone quest-only exit → original PSP recv error (FIN) → status5→6 → vector → native1000099AC
> → one `deletePlayer:` → iPad adapter roster loss while PRO is unchanged. With PSP ticks
> withheld after exit, native remains status5 with no deletion. Three/four/control repeats give
> identical event and roster bytes; exact evidence/hashes in `local/harness/verification-gjuzm5mn/`.
> The second native backend and PPSSPP HLE are models; LobbyNet and area/game-object callbacks
> do not execute. This confirms the mechanism offline, not the exact physical callsite/timing.
> No production edits or refactor in this increment; preserve all earlier working-tree changes.
> Resume: `multiplayer/native/mhnet/test/original/run_original_harness.sh all`.

> **MHNet architectural review (read-only, 2026-12-07): [ARCHITECTURE_REVIEW.md](../multiplayer/docs/ARCHITECTURE_REVIEW.md).** Incremental bug
> fixing is suspended. Finding: the components are sound, but the game-facing GameKit roster has
> several writers (PRO publications, three `deletePlayer:` callsites, presence expiry) instead of
> following PRO membership. Each lifecycle defect since §22 was a game-side "peer failed" decision
> turned into a permanent roster erasure. Recommendation: targeted refactor (PRO-sourced roster,
> callsite-classified `deletePlayer:`, one stream liveness contract), preceded by an
> original-behaviour multi-node model harness that must reproduce the 4E.4 failure offline. No code
> changed.

> **Stage 4E.4 — FAILED physical acceptance (`4E.4-quest-departure-1`, iPad log
> `mhnet-native-20261207T020913Z-39523.log`; §37 addendum).** The transport fix worked as designed
> (orderly EOF, `remote_closed=1`, `send_failures=0`, `discarded=0`; `broken=1` is part of the
> remote-closed state), yet the iPad's game still made one QuestNet status-6 transition
> (`deletePlayer:` plus `TcpClose`) and the hall returned with three hunters. Send, receive and
> socket-status paths are ruled out (V). Leading explanation (I): a PSP marks the departed iPhone 6
> because its PTP is no longer established (`088A7F6C`), MHNet forwards the PSP's status vector
> unchanged, and the native adopts it (`1000099AC`), even for a departed peer. The §37 reset
> hypothesis is unsupported. Still open: the iPhone and PPSSPP logs of the run, PPSSPP's PTP status
> after a remote close.

> **Stage 4E.4 — asymmetric peer loss during a quest: correction implemented (`4E.4-quest-departure-1`, IPAs in `multiplayer/local/quest_departure_r1/`; §37).**
> When a native left a quest before another native, the remaining native's MHNet saw the PTP close
> as a stream failure (inferred: the peer's reset), so `TcpSend` failed, the game called
> `deletePlayer:`, and the GameKit roster lost the peer while PRO kept it (iPad hall of 3, iPhone
> hall of 4). Not the PRO server (V). Correction: every PTP end is recorded with its cause, and any
> peer-side end (orderly EOF, or reset on receive/send) from a peer still in PRO now takes the 4D.2F
> remote-close path (`TcpSend` 0, bytes drained) until PRO removes the peer. Path errors, timeouts,
> stream faults and PRO departures still fail. New `quest.stream`/`quest.stream.end` diagnostics;
> probe records widened to 12 fields (fixes the cut `lobby.tx.policy` identify counters) with a
> compile-time check. Offline PASS; physical pending. The TCP reset itself remains inferred.

> **Stage 4E.3 — fourth hunter hall entry failure: root cause confirmed, correction implemented (`4E.3-hall-entry-1`, IPAs in `multiplayer/local/hall_entry_r1/`; §36).**
> A native joining as the fourth hunter with a PSP present fails with a communication error. The
> native game's GameKit glue (`0x1002183F8`) sends an unsolicited 0x6005 to every member before its
> 0x6201; the PSP adds the joiner from it, then its original hall-full test (`0x088AFBC0`, ≥ 4 valid
> entries) counts the joiner itself and answers the 0x6201 with 0x8072, and the joiner aborts.
> Three hunters and native-only halls are unaffected. Both native logs confirm the sequence (3 ×
> 0x6005, 0x6201, then the joiner's refused 0x6205 200–233 ms later). Correction: until the local
> 0x6201 of a session generation, a 0x6005 is sent only as the reply to its addressee's 0x6004
> (MHNet cannot tell PSP from native recipients on the wire, so the gate is scoped to the pre-join
> window, not by platform). Offline PASS (core, host, hunter, sanitizers); physical pending.
> **PPSSPP requirement:** port offset 0 on every instance, and restart PPSSPP after changing it.

> **Stage4D.2F r2 diagnostic** (`4D.2F-hall-return-diagnostic-2`, `..._diag_uuid_ipad_r2.ipa`) ran;
> findings in §22. Superseded by the EOF drain fix below.

> **Stage4D.3C — native-to-native hall reentry: corrections implemented: peer rejoin (`4D.3C-peer-rejoin-1`) and surviving-peer presence across roster changes (`4D.3C-peer-presence-2`; see §27). Physically observed on `4D.3C-peer-presence-2`: three-hunter hall synchronization works and the PSP leaving no longer disrupts the remaining natives. **Stage4D.3D — solo entry into an empty hall: correction implemented (`4D.3D-solo-hall-1`, IPAs in `multiplayer/local/solo_hall_r1/`; see §28). Physical PASS on `4D.3D-solo-hall-1`: independent entry into an empty gathering hall works.** **Stage4D.3E — hall item, Guild Card and Felyne exchange: investigated (§29), not implemented. Items (X 6/7/8) and Felyne Comrades (X 17/18) share one transaction block, have identical payloads on both platforms and are blocked only by the MHNet codec's type/size allowlist; Guild Cards differ in layout and chunking, exceed the 768-byte body cap and need a field map first.** **Stage4D.3E.1 — item and Felyne exchange implemented (`4D.3E1-exchange-1`, exchange_r1 physical FAIL: offers ride in the giver's 0x6101 minidata, which MHNet rejected). Correction r2: minidata offer fields (Felyne token, partner, item, quantity) translated in both directions (`4D.3E1-exchange-2`, IPAs in `multiplayer/local/exchange_r2/`). Physical: hall item exchange iPad↔PSP and native↔native PASS; in-quest item exchange PASS with the existing implementation (protocol unidentified; earlier "unsupported" conclusion corrected); Felyne exchange offline-tested, physical deferred (combat Felynes not unlocked); Guild Cards not implemented (4D.3E.2); three-hunter quest shows a communication error, failure point unverified. See §29.** **Stage4D.3E.2A — Guild Card structure mapping (investigation, §30): complete field map; the 108 bytes are 4 bytes of awards alignment padding plus 8 bytes per Felyne snapshot entry (13×); no platform-only fields. Automatic exchange only updates already-registered cards; new cards come from manual send and UI registration. Native→PSP is feasible with whole-card conversion from the sender's own card and one-to-one acks; PSP→native and native→native deadlock at chunk 4 without a bridge-generated ack or a native-layout wire form (decision needed). Not implemented.** **Stage4D.3E.2B — Guild Card relay design (§30): sender reaction to an ack depends only on the index; only the index-5 result is recorded. One relay acknowledgment per direction (PSP chunk 4 for PSP→native, native chunk 1 for native→PSP) resolves the chunk-boundary deadlock with real final results; native→native works as two relays over the PSP wire. Exact sizes: chunk bodies 786/790, ack bodies 46/54. No native card data available yet. Design only.** **Stage4D.3E.2C — Guild Card exchange implemented (`4D.3E2-guildcard-1`, IPAs in `multiplayer/local/guildcard_r1/`; §30): whole-card conversion, PSP-layout wire form both ways, one relay acknowledgment per direction, real final results forwarded unchanged. Offline PASS (focused, regression, sanitizer); physical pending.** **Stage4D health sync — remote hunter health flicker corrected (`4D-health-sync-1`, IPAs in `multiplayer/local/health_sync_r1/`; §31): player subtype 14 tail (area, tame, flag, value, current and red vital) translated both ways in `gameplay_filter`; subtype 1 unchanged. Offline PASS; physical pending.** **Stage4D.3E.2C r2 — Guild Card routing corrected (`4D.3E2-guildcard-2`, IPAs in `multiplayer/local/guildcard_r2/`; §32): guildcard_r1 failed because the native game sends directed records through sendUDPALL and the relay required a directed route; the recipient now comes from the record header. Includes the §31 health fix. Offline PASS; physical pending.** **Physical on `4D.3E2-guildcard-2`: Guild Card exchange PASS (exercised directions only), Felyne Comrade exchange PASS (resolves §29 deferral), health synchronization PASS (flicker resolved). Untested directions, full data fidelity, automatic refresh and healing not verified. False Felyne offer from self after PRO server loss (§33) corrected in `4D-disconnect-fix-1` (IPAs in `multiplayer/local/disconnect_fix_r1/`): an unexpected session loss keeps the local alias in roster entry 0, so hall reentry no longer copies a zero local identity; the game's explicit resets still clear it. Hall exit after PRO server loss (§34) corrected in `4D-disconnect-fix-2` (IPAs in `multiplayer/local/disconnect_fix_r2/`): `4D-disconnect-fix-1` physical: false SELF Felyne offer PASS, but the hunter stayed in the hall. An unexpected loss now keeps matchOnline and reports the original positive 10000 on every `update` until the game's own reset, so the original LobbyNet/hall handlers show the communication error and leave; -10000 stays reserved for the background force path, which now also completes after a loss. Physical acceptance on `4D-disconnect-fix-2`: false SELF Felyne offer PASS, unexpected server loss and hall exit PASS (§34 table). Event Quest crossplay with matching Apollo-injected PSP DLC: PASS for shared quest entry. Earlier acceptances, not retested on `4D-disconnect-fix-2`: item exchange PASS on `4D.3E1-exchange-2` (hall iPad → PSP, PSP → iPad, native-to-native, in-quest); Guild Card, Felyne exchange and health sync PASS on `4D.3E2-guildcard-2`. Unverified scope is listed in the §34 table.** **Stage 4E.1 — restrictions and protocol compatibility audit (investigation, §35):** 18 MHNet restrictions classified as original behaviour, necessary safety checks, or artificial limits. All 15 player subtypes were compared bit by bit; only 2, 10 and 14 differ, and all three are already translated. Three- and four-hunter quests are blocked by three artificial limits: 6704 accepts only two entries, the gameplay filter is fixed at two participants, and the 768-byte lobby cap rejects 4-entry 6605/6704. PTP, PDP, registry and native slots already support four. Family 7 subtypes 3–8 (shared ownership table, purpose inferred) are still dropped. Prioritized corrections are in §35; nothing implemented. **Stage 4E.2 — three- and four-hunter quests implemented (`4E.2-four-hunters-1`, IPAs in `multiplayer/local/four_hunters_r1/`; §35):** 0x6704 accepts 2–4 entries; four-entry 6605/6704 are admitted at their exact sizes (PSP 773/774, native 909/910); the gameplay filter uses the participant count from the translated 0x6704 (two-hunter default before one is seen); the supply box requester must be in the roster. Offline PASS (codec, filter, four-hunter session topology, regression and sanitizers). Physical pending. Family 7 subtypes 3–8, LAN-only, hall selection and unmapped lobby records unchanged.
> A native that stays in the hall closes its own PRO session when the other native returns: the peer
> removed on DISCONNECT stays in `PeerRegistry::retiring_` (no production `release_retiring`), so the
> same-MAC CONNECT returned `retiring_identity`, which `Session` treated as fatal. Fixed: release the
> retiring identity (by MAC or IP) on reconnect and evict the oldest when the retiring list is full.
> See ORIGINAL_MULTIPLAYER_LOGIC §27. Runtime `4D.3B-auto-network-1` passed automatic configuration,
> three-way hall occupancy, natives staying after the PSP leaves, and native-to-native quests (§26).

> **Current focus: Stage4D.3B — monster sync implemented and observed working.** Family-8
> subtypes 1–5 (enemy state and authority handover) are forwarded unchanged at exact sizes, with
> slot < 20 and handover index < participants. Runtime `4D.3B-monster-sync-1`,
> `multiplayer/local/stage4d3b/MHFU_mhnet_stage4d3b_monster_sync_uuid_ipad.ipa` (SHA-256
> `09db1311d9fd8b656d1e4f0805bf03c3348969de46bb6c869e10201843214e65`). Stage4D.3A supply box:
> physically reported fixed. Stage4D.2F visibility fixes: physical PASS. **Next after acceptance:
> iPhone 12 compatibility** (reuse shared MHNet; investigate existing iPhone patch profiles first).
> [Details](../multiplayer/docs/ORIGINAL_MULTIPLAYER_LOGIC.md#24-stage4d3b--large-monster-authority-and-synchronization-investigation).
>
> Physical acceptance (operator): hunter gameplay and area synchronization PASS; PSP-first return
> to hall PASS; supply-box synchronization observed working; large monster synchronization
> observed working. Full combat, damage, monster death, carving, rewards and monster ownership
> transfer: pending verification.
>
> **iPhone 12/13/14 MHNet port (experimental, physical test pending):**
> `multiplayer/local/iphone12_13_14/MHFU_mhnet_iphone12_13_14.ipa` (SHA-256
> `311e3b49bf91254ea75f6533bd47cf2ae45f9557c6277a5ebcaa0b664d09d20b`), runtime `4D.3B-monster-sync-1`,
> same bundle ID and executable UUID as the iPad build. Executable = existing `iphone12-14` profile
> (36 base steps) + reused `ipad.online_guild.lobi_view_attachment` (OS-level UIKit background-thread
> fix on the Online Guild entry path) + the same 15 MHNet hooks and LC_LOAD_DYLIB. iPad hamburger,
> gesture, loading-glyph and safe-area.34 override are not applied. `UIDeviceFamily` = [1]. Built by
> `multiplayer/local/iphone12_13_14/prepare_ipa.py` from the 4D.3B iPad IPA (only executable and
> Info.plist differ). The iPad build and profile are unchanged.

> **Current disposition:** Stage4D.1.3 sustained quest membership physically PASSes only for
> iPad host / PSP member. Reverse roles, cancellation/rejoin and quest departure remain
> unaccepted by that session. MPA.5 live debugger development/acquisition is **SUSPENDED**;
> retain it as research evidence, not an active milestone. Earlier PENDING/no-IPA/readiness
> statements below are historical snapshots, superseded by
> [physical acceptance](../multiplayer/docs/STAGE4D1_3_PHYSICAL_ACCEPTANCE.md) and
> [suspension limits](../multiplayer/docs/MPA5_KNOWN_LIMITATIONS.md).


**MPA.5 offline acquisition tooling complete:** [bounded PSP evidence runner](../multiplayer/docs/MPA5_RUNTIME_ACQUISITION.md)
reuses ModKit and the existing recorder, with five recipes and nine mocked tests PASS.
US executable/overlay validation is supported; EU navigation is not transplanted to US.
No live run or production change; Stage4D.1.2 physical acceptance remains PENDING.

**MPA.4 research tooling complete:** [cross-ISA serialization comparison](../multiplayer/docs/MPA4_SERIALIZATION_COMPARISON.md)
reuses cached exports and preserves166 normalized functions /108 comparisons. Four known-schema
probes and ten focused tests PASS, including deterministic warm reuse.93 comparisons remain
partial/unresolved; no new packet support. Production behavior is unchanged and Stage4D.1.2
physical acceptance remains PENDING.

**MPA.3 offline tooling complete:** [overlay indexing and packet discovery](../multiplayer/docs/MPA3_STATIC_DISCOVERY.md)
provides a cached local command using ModKit and existing Ghidra evidence. Reused298 overlays;
all38 dispatch rows revalidated,32 packet IDs and23 candidate X values indexed. Eight focused
tooling checks PASS, including deterministic repetition of the discovery command without
analysis. Production codecs/networking are unchanged; Stage4D.1.2 physical acceptance remains PENDING.

**Stage4D.1.2 corrected, offline PASS:** Stage4D.1.1 details confirmation physically PASSed;
PSP accepted the quest but hunter status stayed stale and the hunter expired. PID37071 evidence
is recovered and verified. Corrected minidata room-byte/owner conversion and admitted status3
presence credit; safeguards and observer retained. Separate unsigned runtime
`4D.1.2-hunter-quest-state-1` IPA prepared; physical panels/member-list acceptance pending.
[Canonical evidence, correction and delivery](<../multiplayer/docs/STAGE4D1_2_HUNTER_QUEST_STATE.md>).


**Stage 4D.1.1 correction:** hall/post/PSP discovery passed physically; details confirmation failed.
Original `6605/02` repeat5 was wrongly required to be0. Corrected and focused offline checks PASS;
separate unsigned IPA prepared, physical retest pending. Destination and lifetime safeguards,
observer and configuration preserved. [Canonical correction record](../multiplayer/docs/STAGE4D1_1_QUEST_DETAILS_CONFIRMATION.md).


**Stage 4D.1 implemented — offline verified, physical acceptance pending.**
Bounded room advertisement, joining/member lists and cancellation are supported in the existing
codec and outbound eligibility policy. The post carrier is `0x6606`, not an assumed X type;
shared blocks are copied and identity/minidata differences reuse structural converters. Existing
768-byte body limits retain a maximum of three roster entries. Hall functionality and observer
production sources are preserved; notification remains OPEN/low priority and gifting deferred.
No gameplay 20001/PTP activation, IPA, physical experiment, commit or push. See the
[canonical Stage 4D.1 record](../multiplayer/docs/STAGE4D1_QUEST_ADVERTISEMENT_JOINING.md) for evidence, checks and the next two-hunter acceptance step.
Earlier checkpoint banners below are historical and superseded by this checkpoint.


**Stage 4C.3D implementation checkpoint:** [bidirectional lobby UDP](../multiplayer/docs/STAGE4C3D_BIDIRECTIONAL_LOBBY_UDP.md)
adds atomic outbound identity stamps, frozen recipient routing, consume-once final-send permits,
independent bridge/socket enforcement, one-shot send accounting and native bidirectional mode.
Implementation and affected offline verification await consolidated independent review; no live
networking, device work or IPA was authorized. Restricted transport acceptance and subsequent
mandatory game-level lobby interoperability are separate milestones. The accepted receive-only
path and fidelity diagnostic remain preserved.


**Final physical acceptance (December 3, 2026): PASS.** The original December 2 run and
supplemental receive-fidelity observation satisfy all mandatory Stage 4C.3C requirements.
The original fidelity blocker is closed; another physical experiment is unnecessary.
See the [canonical physical acceptance record](../multiplayer/docs/STAGE4C3C_PHYSICAL_ACCEPTANCE.md) for evidence hashes, exact checker
result, accounting, settlement and non-blocking limitations. Receive-only offline functionality
and diagnostic source remain independently accepted. The Stage 4C.3D implementation checkpoint
above supersedes the earlier planning-only status; physical bidirectional activation remains pending.
Earlier pending-review, WIP and physical-blocker statements below preserve historical checkpoints
and are superseded by this final disposition. No outbound activation is implied.


## Current Stage 4C.3C.1B checkpoint

[Receive accounting and diagnostic corrections](../multiplayer/docs/STAGE4C3C1B_RECEIVE_ACCOUNTING.md)
are implemented on accepted 1A commit `9e6169c3dc8479025646112c817c03519dc4b730`, pending independent
**1C acceptance review**. Preserve the current uncommitted implementation and tests. Native ledger
transactions, one-entry closed polling and L1 freshness are implemented; split diagnostic
records respect eight fields and do not imply owner/Adapter transactional coherence. Final
verification and accounting identities are canonical in that record. Authorized TCP loopback
passes; UDP fixtures remain blocked by unavailable `127.0.0.2` binding (errno 49), including a
hall-fixture prerequisite failure. Full Stage 4C.3C and physical receive-only acceptance remain
pending. Earlier deferred-work/pending-review notices below are historical. No commit, IPA or
physical experiment accompanies this checkpoint.

## Stage 4C.3C.1A accepted checkpoint

[Final independent acceptance](../multiplayer/docs/STAGE4C3C1A_UDP_LIFETIME_SYNC.md#final-independent-acceptance): synchronization accepted, M1 fully resolved and no
remaining 1A blockers. The upstream UDP epoch gap, nested-open behavior, lock hierarchy and
exact flush accounting are resolved. Failure linearizes at synchronized Adapter readiness
revocation/inbound flush before failed-endpoint invalidation or cleanup. Independent checks:
owner failure ordering/fresh-session recovery **198**; bridge handoff/consumption/saved faults
**249**; native-host concurrent failure regressions **119** (reported by the independent review).
Transactional snapshots, closed-receive cardinality and L1 diagnostic freshness remain deferred
to 1B. Real-loopback EPERM remains an outstanding offline verification limitation. Full Stage
4C.3C acceptance and physical receive-only validation remain pending. Prior pending-review
notices are historical and superseded by this checkpoint.

**Last reviewed:** November 28, 2026
**Active branch:** `experimental/ppsspp-multiplayer` (iPad work merged to `origin/main` via PRs #1/#2; local `main` may lag `origin/main`)
**Current checkpoint:** iPad patch production-validated (Phase 15-A). Multiplayer work: Stage 4B.5 (experimental hall codec, committed `7734a6f`), Stage 4B.6 (owned real PDP bridge, committed `ae9836d`) Stage 4B.6.1 (bounded active hall diagnostic, committed `fc90fc1`), and **Stage 4B.6.2 (live run, documented, uncommitted)**: actual MHFU in PPSSPP **accepted a translated synthetic 0x6201 and replied with an accepted 0x6202**, corroborated by the PPSSPP log. PPSSPP keeping MHNet in its peer list after departure is unresolved (INFERRED: an installed-build behaviour triggered by MHNet's departure ordering). Stage 4B.6.2 is committed (`a7908a6`). Stage 4B.6.3A (visibility mode, committed `0cbcafa`). **Stage 4B.6.3B (documented, uncommitted): a synthetic MHNet hunter was rendered in actual PSP MHFU in PPSSPP** in two live runs. It was listed in the hall roster with entry and leave notices, removed on departure, and the PPSSPP peer list came back clean. Movement, long-duration sync, native iOS, cross-platform sessions and quests are untested. Stage 4B.6.3B is committed (`9e89187`). Stage 4B.6.4A (movement mode, committed `98c3ef2`). **Stage 4B.6.4B (documented, uncommitted): the synthetic hunter walked and stopped in actual MHFU in PPSSPP.** This closes the PSP-side synthetic diagnostic phase. **Next: Stage 4C native iOS integration**: a read-only [assessment and staged plan](../multiplayer/docs/STAGE4C_NATIVE_INTEGRATION.md) exists, and implementation needs separate authorization. **Stage 4C.0 (committed `6836603`):** native design with the [GameCenterSupport surface](../multiplayer/analysis/ios/GAMECENTERSUPPORT_SURFACE.md). **Stage 4C.1A (committed `faf727f`):** opt-in patcher `--inject-dylib` and `macho-check` ([details](../multiplayer/docs/STAGE4C1A_DYLIB_INJECTION.md)); default patching unchanged. **Stage 4C.1B (implemented):** [logging-only probe dylib](../multiplayer/docs/STAGE4C1B_INSTRUMENTATION.md); test IPA generated (multiplayer/local/stage4c1b/MHFU_probe_ipad.ipa, not installed).

**Stage 4C.3C WIP checkpoint — implemented, NOT ACCEPTED:** receive-only UDP and native-hook receive delivery are implemented, but independent acceptance remains blocked by six documented findings. This local recovery checkpoint is not stage acceptance. See the [implementation record](../multiplayer/docs/STAGE4C3C_RECEIVE_ONLY.md) for findings and current limitations. No physical receive-only result or mutual hunter visibility is claimed.

The previous handoff (hamburger-relocation era, November 24) is preserved at [archive/PROJECT_HANDOFF-2026-11-24.md](archive/PROJECT_HANDOFF-2026-11-24.md). This file is the concise current-state entry point for future agents. Canonical details live in the linked documents; do not duplicate them here.

## 1. What this project is

| Part | Purpose | Status |
|---|---|---|
| Patcher (`mhfu_patch/`, `ui/`, `patches/mhfu-ios.json`, `tools/`, `tests/`) | Patch the decrypted Monster Hunter Freedom Unite iOS 1.00.11 IPA in the browser or CLI: safe area/HUD, MFi controllers, iPhone profiles, **native iPad Air (M2)** profile | Original patcher by Fairuzzzzz. iPad work (Phases 11–15-A) is production-validated on iPad Air M2. See [README](../README.md) and [phases](phases/) |
| Online Guild crash workaround (Phase 15-A) | One NOP skipping a background-thread Lobi `addSubview:` | Room selection opens; online play still fails with a communication error. [Report](phases/research-phase15-online-guild-crash.md) |
| Multiplayer research (`multiplayer/`) | Make native iOS MHFU interoperate with PSP MHFU in PPSSPP via the PRO ad hoc server | Research plus the standalone C++17 engine **MHNet**; no game integration yet. [Index](../multiplayer/README.md) |

**Ultimate multiplayer goal:** native iOS/iPadOS MHFU and PSP MHFU (PPSSPP) share a Gathering Hall and quests through PPSSPP's PRO server, with a future native bridge replacing GameKit at the game-facing networking facade.

## 2. Architecture decisions to preserve

Canonical: [MHNET_ARCHITECTURE.md](../multiplayer/docs/MHNET_ARCHITECTURE.md), [IMPLEMENTATION_PLAN.md](../multiplayer/docs/IMPLEMENTATION_PLAN.md).

- PPSSPP is used unmodified in legacy **direct P2P, port offset 0** mode, with no relay or ENet. Set port offset 0 on every instance and restart PPSSPP after changing it (Stage 4E.3: a running instance with a changed offset joined PRO but exchanged no lobby records). Control is PRO TCP 27312; lobby PDP is UDP 10000; gameplay PDP is 20001; PTP uses 20000 + game participant index.
- The **platform-neutral core** (`multiplayer/mhnet/src`) owns no sockets. Real sockets live only in separate POSIX owners (`control_socket.cpp`, `tools/pdp_capture.cpp`).
- **Lobby translation is required.** PSP uses a 20-byte header with MAC[6]; native uses a 30-byte header with peer[16]. Only allowlisted schemas are translated: 17 rows are supported and 21 are rejected. Never pass unknown bodies through opaquely.
- **Identity:** the reversible native alias is 12 lowercase hex characters plus 4 NULs, backed by an explicit registry. Broadcast is FF×6 on PSP and the twelve-X sentinel natively.
- **Rooms:** an explicit Q/A selector for rooms 00–23 (`MHP2Q0nn` / `MHP2A0nn`, product ULUS10391). Native HR/room codes are not mapped onto rooms.
- **Participants:** game-supplied participant indices are preserved and never derived from discovery order.
- **Sequence and acknowledgements:** sequence prefixes are preserved, not renumbered. No invented ACKs: LOGIN_SENT ≠ responsive, and only a BSSID proves a join.
- **Resource safety:** generation and incarnation tokens, exactly one close per resource, ambiguous closes never retried, data plane disabled by default.

## 3. Verified evidence (externally observed by the user)

| Stage | Result | Canonical record |
|---|---|---|
| 4B.1 | Real TCP control socket, loopback (20 repeated runs) | [STAGE4B_CONTROL_IO.md](../multiplayer/docs/STAGE4B_CONTROL_IO.md) |
| 4B.2 | PRO registration against owned PPSSPP 1.20.4 (127.0.0.2 → 127.0.0.1:27312), including same-process reconnect with a **1000 ms delay. That delay is an observed workaround, not a protocol requirement**; immediate reconnect gets ECONNRESET | [STAGE4B_PRO_EXPERIMENT.md](../multiplayer/docs/STAGE4B_PRO_EXPERIMENT.md) |
| 4B.3 | Two-way peer discovery in MHP2Q023, game-facing peer enumeration in PPSSPP, voluntary departure | [STAGE4B_PEER_EXPERIMENT.md](../multiplayer/docs/STAGE4B_PEER_EXPERIMENT.md) |
| 4B.4.1 | Manual macOS run: 15/15 CTests, 1.12 s, actual TCP and UDP loopback | [STAGE4B_PDP_EXPERIMENT.md](../multiplayer/docs/STAGE4B_PDP_EXPERIMENT.md) |
| 4B.4.2 | Receive-only capture: 16 complete PSP lobby datagrams (8 × 0x6101, 4 × 0x6402, 4 × 0x6003; 1880 B), zero rejections, confirmed closure | Same, plus [STAGE4B_LOBBY_SCHEMAS.md](../multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md) |

Not established: outbound PDP, real PTP, translation delivery, native integration, character visibility and gameplay.

## 4. Current checkpoint: Stage 4B.4.4 (builds on 4B.4.3)

[STAGE4B_LOBBY_SCHEMAS.md](../multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md) records the corpus validation, runtime framing and PSP/native field correspondence. In short:

- **0x6003:** supported HEADER_ONLY reference case; runtime framing confirmed.
- **0x6402 (D + X):** containers are identical. The X block header is 12 bytes on PSP vs 20 natively. The observed type 10 uses an identical 16-byte slot, which makes it a **conditional** future candidate. It is blocked on descriptor equivalence and on the game-side consumer.
- **0x6101 (minidata):** **not ready**. The containers are 160 vs 186 bytes, native caps game data at 0x82, and the lobby-owned tail is unknown.
- No experimental schema is active by default. Stage 4B.3–4B.4.8 research and the Stage 4B.5 codec are committed (latest `7734a6f`).

## 5. Stage 4B.4.4 result and next checkpoint

[Stage 4B.4.4](../multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md#stage-4b44-semantic-research) found the following:

- **Matching routines.** PSP `0x08899954` and native `0x10022A668` are the same `requestEnterLobby`, with identical event registration.
- **Type 10.** It is a 20-frame remote-hunter update: f32 X, f32 Z, u16 heading, state byte, motion byte. Bytes 0xE–0xF are unwritten, unread padding.
- **Descriptor.** It is the 18-byte player-name field (16-bit units). Native type-10 handling never reads it.
- **Readiness.** 0x6402 type 10 is **conditionally ready for PSP → native only** (disabled by default; no visible effect until hall-membership flows exist). Native → PSP and 0x6101 are **not ready**.
- **Main blocker.** The PSP game-level producers and consumers live in an **overlay module (`0x09AB0000+`) absent from local artifacts**.

**Stage 4B.4.5 (done):** the overlay was recovered from an existing PPSSPP savestate ([acquisition](../multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md#stage-4b45-psp-overlay-acquisition)). **Stage 4B.4.6 (done):** [overlay semantics](../multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md#stage-4b46-overlay-semantic-analysis). **Stage 4B.4.7 (done):** [hall entry](../multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md#stage-4b47-hall-entry-participant-records-and-name-encoding). **Stage 4B.4.8 (done):** [two-player reference](../multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md#stage-4b48-two-player-reference-capture). **Stage 4B.5 (committed `7734a6f`):** [experimental codec](../multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md#stage-4b5-experimental-implementation). **Stage 4B.6 (committed `ae9836d`):** [owned real PDP bridge](../multiplayer/docs/TRANSPORT_ADAPTATION.md#stage-4b6-owned-real-pdp-bridge). **Stage 4B.6.1 (committed `fc90fc1`):** [bounded active hall diagnostic](../multiplayer/docs/STAGE4B_HALL_DIAGNOSTIC.md). **Stage 4B.6.2 (done):** [live result](../multiplayer/docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b62-live-result) (accepted 0x6202) and [lingering-peer investigation](../multiplayer/docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b62-lingering-ppsspp-peer-investigation). **Stage 4B.6.3A (committed `0cbcafa`):** [visibility mode](../multiplayer/docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63a-bounded-visibility-mode-implemented-not-run-live). **Stage 4B.6.3B (done):** [live visibility result](../multiplayer/docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b63b-live-visibility-result). **Stage 4B.6.4A (committed `98c3ef2`):** [movement mode](../multiplayer/docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b64a-bounded-movement-mode-implemented-not-run-live). **Stage 4B.6.4B (done):** [live movement](../multiplayer/docs/STAGE4B_HALL_DIAGNOSTIC.md#stage-4b64b-live-movement-result). **Stage 4C.0 (done):** [native design](../multiplayer/docs/STAGE4C_NATIVE_INTEGRATION.md). **Stage 4C.1A (committed `faf727f`):** [optional dylib injection](../multiplayer/docs/STAGE4C1A_DYLIB_INJECTION.md). **Stage 4C.1B (implemented):** [logging-only probe dylib](../multiplayer/docs/STAGE4C1B_INSTRUMENTATION.md); test IPA generated (multiplayer/local/stage4c1b/MHFU_probe_ipad.ipa, not installed). **Stage 4C.1B committed `49f3b5e`.** **Stage 4C.1C (documented):** [runtime validation](../multiplayer/docs/STAGE4C1C_RUNTIME_VALIDATION.md): the probe loads, the 25 hooks install, Game Center auth succeeds, and matchmaking fails (first flag -2); room values are confirmed. Evidence is gitignored in `multiplayer/local/stage4c1c/evidence`. **Next:** [Stage 4C.2 plan](../multiplayer/docs/STAGE4C2_BACKEND_PLAN.md), accepted (`f0a2a06`). **Stage 4C.2.0 (implemented, uncommitted):** [restricted LAN transport](../multiplayer/docs/STAGE4C2_0_LAN_TRANSPORT.md) (opt-in `LanPolicy`, loopback default unchanged) and change-only force-disconnect logging. Committed `21aafef` + `07ba5f1`. **Stage 4C.2.1 (committed `ac22b0a`):** [native adapter core](../multiplayer/docs/STAGE4C2_1_NATIVE_ADAPTER.md) (`native_config`, `native_adapter`, offline tests). **Stage 4C.2.2 (done, committed after review; Linux GCC 14.2 verified):** [real PRO backend owner](../multiplayer/docs/STAGE4C2_2_BACKEND_OWNER.md) (`native_owner`: a serial `BackendOwner` plus `OwnerThread` over the existing `ControlSocket`/`Session` in LAN mode; scripted-server tests only). **Stage 4C.2.3 (implemented, at source review checkpoint):** [native integration](../multiplayer/docs/STAGE4C2_3_NATIVE_INTEGRATION.md) (`multiplayer/native/mhnet`: hooks, runtime, host tests, iOS build; opt-in patcher `--local-network-usage`). The experimental IPA `multiplayer/local/stage4c2_3/MHFU_mhnet_ipad.ipa` is generated and verified (unsigned, not installed). Independent audit: PASS WITH NON-BLOCKING FINDINGS ([closeout](../multiplayer/docs/STAGE4C2_3_NATIVE_INTEGRATION.md#10-independent-audit-closeout)). Committed `a57d736`. **Stage 4C.2.4 (first device run):** MHNet selected, hall entry failed inside `ControlSocket::start()` (no local-network prompt). **Stage 4C.2.4A (done, self-reviewed):** [startup diagnostics](../multiplayer/docs/STAGE4C2_4A_STARTUP_DIAGNOSTICS.md). **Stage 4C.2.4B (done, self-reviewed):** [local network permission diagnostic](../multiplayer/docs/STAGE4C2_4B_LOCAL_NETWORK_PROBE.md). **Stage 4C.2.4C (implemented, at review):** [UUID isolation experiment](../multiplayer/docs/STAGE4C2_4C_UUID_PROPOSAL.md) (`multiplayer/local/stage4c2_4c/MHFU_mhnet_uuid_ipad.ipa`). **Next:** review, then a clean-install device run, needs authorization. **Stage 4C.2.4C committed `355d8bf`** (opt-in patcher `--executable-uuid`, unused; experiment suspended). **Stage 4C.2.4D (read-only investigation, committed):** [post-permission PRO session investigation](../multiplayer/docs/STAGE4C2_4D_PRO_SESSION_INVESTIGATION.md): the operator granted the local-network permission on device (alert, Allow, `NWConnection` ready, POSIX connect past `EHOSTUNREACH`); the PRO session still fails; the leading candidates are server-side (the concurrent probe connection from the same IP; a loopback-reported peer refused by the LAN policy). **Next:** existing-log retrieval and/or one authorized entry without `lnprobe`, needs authorization. **Stage 4C.2.4E (done, device-validated):** [successful native control-plane validation](../multiplayer/docs/STAGE4C2_4E_NATIVE_CONTROL_PLANE_VALIDATION.md): with the `lnprobe` marker deleted, native MHFU joined `MHP2Q000` on the LAN PRO server, reported matchmaking success with a real remote present (flag 2, roster 2, `pro_joined=1`), sustained ~55 s, and left cleanly (graceful close 544 ms after cancel; `WillTerminate` permanent shutdown observed). PPSSPP's server log corroborates login, shared group membership and departure; the hunters were not visible to each other (UDP bridge disabled, as expected). The marker-present run failed all four entries; the duplicate-address hypothesis remains unproven; lifecycle/reconnect acceptance cases stay open. **Next:** 4C.3 lobby UDP through PdpBridge, needs authorization. **Stage 4C.3A/4C.3B (implemented):** [native lobby UDP architecture](../multiplayer/docs/STAGE4C3A_NATIVE_LOBBY_UDP_ARCHITECTURE.md) — opt-in `lobby_udp: "dry_run"`: the game's own outbound lobby datagrams are queued (bounded, generation- and incarnation-tagged), preflighted with the same routing rules as `PdpBridge::submit_lobby`, and translated offline on the owner thread; no UDP socket exists in this build (`data_plane=0`, no PDP transport linked, no datagram syscalls imported), `receiveUDP` writes nothing, and `receive_only`/`bidirectional` run as disabled. Opt-in bounded raw capture (values-only logs otherwise). Review corrections M1/L1–L5 applied and the final self-review is clean; all pre-live-UDP lifecycle prerequisites (§9.7) stay open. The experimental dry-run IPA is generated (unsigned, not installed). **Stage 4C.3B.2 (done):** [corpus analysis](../multiplayer/docs/STAGE4C3B2_NATIVE_LOBBY_CORPUS_ANALYSIS.md) of the successful physical dry run (two PRO sessions; 1,073 datagrams; 144 translated — all byte-exact against the 4B model; 929 rejected as native-only `0x6402` nested types 20/22/2, which stay rejected; visibility not yet proven; same-MAC re-entry and two graceful closes evidenced). The [diagnostic retention audit](../multiplayer/docs/STAGE4C3B2_DIAGNOSTIC_RETENTION_AUDIT.md) records the confirmed silent-disable mechanism (eight-file refusal → no hooks) and its inferred, per-launch-unproven attribution to the failed-launch window; the 4C.3B.3 startup-reliability proposal is pending approval. **Stage 4C.3B.3 (done, reviewed and committed):** [diagnostic startup reliability](../multiplayer/docs/STAGE4C3B3_DIAGNOSTIC_STARTUP_RELIABILITY.md) — a refused diagnostic logger no longer disables multiplayer (new `MHNetNativeDiagnosticsUnavailable`; experimental lobby/capture/lnprobe still require diagnostics; control-plane matchmaking verified offline with no logger; host suite 1,063 checks under ASan/UBSan and TSan; iOS compile clean, no UDP data plane). Independent review: PASS, no Critical/High/Medium findings; corrections L-1/L-3 applied and L-2 recorded. **Next:** 4C.3C, needs §9.7 authorization. **Stage 4C.3B.4 (done, committed):** [lifecycle acceptance closeout](../multiplayer/docs/STAGE4C3B4_LIFECYCLE_ACCEPTANCE.md) — the operator-run physical acceptance (PID 34716, `4C.3B-2` UUID-variant IPA, evidence gitignored under `multiplayer/local/stage4c3b4/`) closed every §9.7 prerequisite: seven successful generations; diagnostic retention exhaustion with working matchmaking plus restoration; generation 4 fail-closed termination on PSP leave/rejoin with recovery; generation 7 termination during an in-flight leave with a live control socket (settlement logged, stop path measured at 98 µs). The §9.7 gate is closed; 4C.3C is ready for separate authorization.

## 6. Unresolved problems

- 18 UNKNOWN lobby schemas, including descriptor and minidata blobs. PSP lobby game code for type 10, minidata and requestEnterLobby callers is in an absent overlay. Room entry and shared-hall flow are not established.
- Participant order/authority, and the native descriptor/task state.
- Native ABI, threading and Game Center/Lobi dependencies for a bridge. No hooks exist.
- Quest, movement and player schemas.
- The immediate-reconnect root cause. The installed 1.20.4 build is **not** the pinned PPSSPP revision `454387f4…`: Stage 4B.6.2 log line numbers differ from the pinned source.
- PPSSPP kept MHNet listed after its 4B.6.2 departure. It did not recur in 4B.6.3B with the new departure sequence (0x6205 + status 1 + 500 ms grace); the cause remains INFERRED.
- Native iOS integration, mixed-platform hall sessions, long-duration synchronization, equipment beyond the unarmored template and quest synchronization are not demonstrated. Synthetic visibility and movement in PPSSPP are.
- Probe report `outbound_total` omits type-10 datagrams (a reporting omission; the enforced cap counts them). A fix is proposed.

## 7. Working rules for agents

- **Every live step needs the user's explicit go-ahead.** This covers networking, PPSSPP or game launch, device work, hooks and production patch changes. The user runs live experiments manually and reports the results.
- **Never commit or push without being asked.** Avoid destructive git operations and preserve uncommitted work.
- **Gitignored data:** proprietary binaries, raw captures and game-derived payloads stay under ignored `multiplayer/local/`. Docs record structure and hashes, not raw bodies.
- **Schemas:** do not activate new schemas or bypass the fail-closed data plane without approval.
- **Evidence labels:** use the project's labels (CONFIRMED / INFERRED / VERIFIED / UNKNOWN / PROPOSED). Sandbox EPERM skips are not socket verification.
- **Doc updates:** update the canonical document plus the checkpoint banners. Do not add parallel summaries.

## 8. Local environment

| Item | Location |
|---|---|
| Repository | `/Users/kolynlin/Code/FUPatch4iPad` |
| MHNet build | `cmake -S multiplayer/mhnet -B multiplayer/local/build/mhnet && cmake --build multiplayer/local/build/mhnet && ctest --test-dir multiplayer/local/build/mhnet` |
| Probe | `multiplayer/local/build/mhnet/mhnet_pro_probe --help` (opt-in `--execute`; `--dry-run` opens no sockets) |
| Owned PPSSPP | `/Applications/PPSSPPSDL.app` 1.20.4, PRO server 127.0.0.1:27312; MHNet uses alias 127.0.0.2 |
| Ghidra | `~/Code/ghidra_12.2_PUBLIC` (JDK `~/Code/jdk-25.0.5.1+2`); projects `multiplayer/local/stage3a/ghidra-project` (native) and `multiplayer/local/stage3c/project` (PSP); run headless read-only |
| RE exports | `multiplayer/local/stage3{a,b,c,d}/`, `multiplayer/local/stage4b43/` |
| Capture logs | `~/Desktop/mhnet-pdp-capture.txt`, `~/Desktop/ppsspp-pdp-debug.txt`; corpus in `multiplayer/local/stage4b43/corpus/` |
| Executables | Native common baseline SHA-256 `25ff0f7e…`; iPad production `6d7bab90…`; PSP `multiplayer/local/psp/EBOOT.*` (ULUS10391) |


## Stage 4C.3C.1A synchronization implementation

[Bounded receive barrier and frozen contexts](../multiplayer/docs/STAGE4C3C1A_UDP_LIFETIME_SYNC.md) are implemented, awaiting review. Session-scoped sockets remain bound; Adapter state serializes lifetime eligibility and leaf-queue transactions. Provisional limits are eight socket calls per endpoint/step, 256 per attempt and 1,000 ms; request churn cannot reset them. Exact barrier discards and close-flush results are recorded. No full Stage 4C.3C or transactional statistics acceptance is claimed: Stage 4C.3C.1B and its final matrix remain pending. No physical run or IPA was made.

**1A focused follow-up:** synchronization was accepted in principle; the post-activation transport-failure correction is implemented and awaiting independent re-review. Terminal pump failures now revoke/flush and settle; unconsumed API failures are not datagrams. L1 diagnostic change-signature, statistics snapshots and closed-receive cardinality remain deferred to 1B. See [M1 and L1 record](../multiplayer/docs/STAGE4C3C1A_UDP_LIFETIME_SYNC.md#post-activation-transport-failure-m1).

**M1 ordering follow-up:** the native-only pump now separates terminal recv detection from cleanup. Adapter readiness revocation/queue flush is the failure linearization point, before failed-endpoint invalidation or close. Concurrent receiving-thread regressions check the failed descriptor itself for both ports and uncertain cleanup. Legacy Stage 4B pump behavior is unchanged. Awaiting focused re-review; see [precise ordering](../multiplayer/docs/STAGE4C3C1A_UDP_LIFETIME_SYNC.md#m1-failure-ordering-correction). L1 and the specified 1B items remain deferred.


### Gathering hall physical checkpoint — presence-correction-2

Operator confirms mutual rendered/sustained hunters, movement/animation in both directions,
normal departures/rejoin and native Wi-Fi-loss removal on PSP; eight retained logs no longer
block logging. Offline captures corroborate1514/188 native packets received by PPSSPP in two
separate windows; canonical outgoing fidelity checker PASS. Native presence refresh/retention
and expiry records are reconciled. Missing hunter JSONL/earlier native log and incomplete capture
windows limit attribution; unexpected PSP disconnect on native remains untested.
False native departure history remains OPEN: separate Cockpit producer10022AAA4 precedes
internal removal, but its relationship to the reported retained-timeout message is unproven;
no speculative suppression was implemented. Preserve this functional hall baseline. Quest work
next targets one proven posting/joining exchange, then transition/session and native20001 PDP/PTP
integration; gameplay remains restricted. Full findings and actionable proposal:
[Stage4C.3D](../multiplayer/docs/STAGE4C3D_BIDIRECTIONAL_LOBBY_UDP.md#presence-correction-2-physical-gathering-hall-checkpoint-december-3-2026).


False departure-history follow-up (74d11da): exact Cockpit enqueue stores18 name bytes/event
kind but no peer alias. Separate kind3 removal-callback and kind2 status5-exit producers remain
possible; the observed false producer is unproven. No speculative suppression or production
change was made. One bounded extension of the existing hunter observer at10038598C is proposed
to correlate actual caller/kind/full identity and current retention state with a false display
and normal departure. It is not implemented/run. See the Stage4C.3D false-departure follow-up.
Native-to-PSP item gifting is OPEN/deferred; no investigation here. Quest posting/joining remains
next, after notification attribution/correction; no Stage4D implementation began.


Notification attribution diagnostic is now implemented (4C.3D-notification-attribution-1):
existing bounded observer, one verified common enqueue hook, explicit full-identity resolution
and nonblocking current presence snapshot; NO notification suppression. Normal/ASan/UBSan/TSan
focused tests169/config and60 hook machine-state cases pass; arm64 -Werror build and unsigned
IPA audit pass. Existing in-place identity/config retained. Physical attribution is pending;
see Stage4C.3D and local/stage4c3d/notification-attribution-1/OPERATOR_PROTOCOL.md.
Operator confirms equipment rendering on both platforms; native accepted quest is absent on
PSP quest board (OPEN, uninvestigated). Item gifting remains OPEN/deferred. No quest work began.


### MPA.5R.3 executable PSP reference corpus

Pinned private runtime execution now supplies reusable I/D/B reference fixtures:14 controlled
variants plus4 reconstructed capture-derived B objects,36 deterministic executions, with the
original27 calibration cases preserved. Thirteen synthetic roster envelopes replay through the
existing codecs separately from physical captures (11 translate,2 retain structural rejection).
Four captured B variants match402 existing observations. Six focused tooling tests PASS.
See [local reference command and limits](../multiplayer/tools/mpa5r/README.md). Room/X/hunter/quest
sender closures are inventoried from cache but not executed without verified initialization.
No production behavior or physical acceptance changed; Stage4D.1.2 remains PENDING.

### Stage4D.0 shared protocol decision

Retain MHNet; reuse shared header/D/B/X/body-grammar translation with explicit schema exceptions,
not universal opaque forwarding. Next Stage4D.1 targets one quest-post/join workflow; native
20001 and real native PTP remain later required integration, not already working transport.
Latest notification experiment is operator-reported **inconclusive**, with no false notification
reproduced despite repeated timeout retention. Notification defect stays OPEN/low priority;
retain the optional uncommitted observer and proceed toward quest posting. Gifting stays deferred.
See [shared protocol assessment](../multiplayer/docs/STAGE4D0_SHARED_PROTOCOL.md) for evidence and concrete next steps.


### MPA research checkpoint through MPA.5R.3

Completed infrastructure, commands, saved verification, limitations and the existing Stage4D.1.2
operator acceptance package are consolidated in [MPA checkpoint](../multiplayer/docs/MPA_CHECKPOINT.md).
Preserve private local caches/probe code and all uncommitted tooling. No rebuild, new analysis,
regression run, commit or push performed for this checkpoint. Stage4D.1.2 physical acceptance
remains **PENDING**; use the prepared IPA and stop at the first failed acceptance step.


### Stage4D.1.3A operator-controlled continuous diagnostics

The coordinated180-second workflow is superseded by the operator-run command in
[continuous recording instructions](../multiplayer/tools/mpa5/CONTINUOUS.md). It reuses MPA.5,
streams bounded evidence beneath local/stage4d1, preserves room/result events separately, and
finalizes/cleans instrumentation on Ctrl+C. JIT-aware checks cover resident sites and overlays.
No live capture was run for this implementation; sustained quest membership remains OPEN.


### Current focus: Stage4D.1.2 sustained quest membership

MPA.5 live debugger development/acquisition is **SUSPENDED**. A delay-slot breakpoint stop
was missed by cleanup; FINALIZED did not establish a running CPU. One authorized resume
restored execution and advancing ticks, followed by clean disconnection. Preserve the entire
continuous-oplWM8 recording and all MPA research/tooling.
[Known limitations and recovery](../multiplayer/docs/MPA5_KNOWN_LIMITATIONS.md).

Continue quest-membership stability from native/PPSSPP logs, cached analysis and verified MPA.5R
serialization probes. Initial status synchronization/join/agreement/visibility physically PASS;
sustained membership FAILS. Do not attribute the original dissolution to frequent rejected packets
or debugger interference without evidence. No new live capture or debugger implementation is
authorized by this handoff. Production behavior and pending physical acceptance are unchanged.

### Stage4D.1.3 quest membership heartbeat correction

The accepted game-logic investigation established independent quest maintenance6001/6002.
Their existing header-only codec support was omitted from outbound eligibility. The only
production change adds these exact family2/kind10, zero-body, FFFF-terminated records to
`native_lobby.cpp`; serializers, identity/routing/generation/lifetime safeguards and timers are
unchanged. Existing counters separately expose translation, policy suppression, submission,
socket success and incoming delivery. Both host/member transport roles and directions are tested.

Final offline verification:19 relevant suites PASS,3 changed suites ASan/UBSan PASS, ARM64 iOS
compilation with `-Werror` PASS. Evidence under `multiplayer/local/stage4d1/heartbeat-correction/`.
[Correction details](../multiplayer/docs/STAGE4D1_3_QUEST_MEMBERSHIP_HEARTBEAT.md).
Physical sustained-membership acceptance remains PENDING; no IPA prepared in this increment.
Report source/verification before packaging. No debugger, acquisition, commit or push; preserve
all existing MPA work, notification observer and the live-debugger suspension.

### Stage4D.1.3 physical acceptance — current disposition

**PASS: sustained two-hunter quest membership, iPad poster / PSP member.** Operator reports
approximately five minutes without dissolution. Runtime `4D.1.3-quest-membership-heartbeat-1`,
native PID37835 and `ppsspp-mhnet-quest-heartbeat-20261204-190420.txt` independently reconciled.
This supersedes earlier sustained-membership FAIL/PENDING notes, within these tested roles.

Final native accounting:10816 dequeued=1517 translated+9299 rejected;1517 translated=
1516 submitted+1 policy suppression;1516/1516 socket successes. PSP records1515 receives from
iPad (one unmatched datagram, cause/identity unresolved). Native receives1525 delivered, owner
rejections0; presence142 refreshes/14 retentions/0 expirations. Graceful1/forced0/uncertain0
shutdown agrees with PSP control-server leave/removal.25 sampled6001 translations span244.254s;
they are not25 confirmed individual transmissions or unique heartbeat cycles. Join-result to
last sampled heartbeat is258.887s; operator supplies the approximate five-minute game outcome.

1929 sampled77-byte6402/status21 rejections persisted despite stability. Do not attribute a
subtype or required quest role from that size. Fidelity and hunter diagnostic writes failed;
both existing writers have8-file/256-entry limits, but no errno/directory evidence proves the
cause. Networking continued independently. No writer modification or new acquisition tooling.

[Full acceptance review](../multiplayer/docs/STAGE4D1_3_PHYSICAL_ACCEPTANCE.md); hashes/native
copy under `multiplayer/local/stage4d1/heartbeat-correction/physical-acceptance/`.
Preserve the prepared Stage4D.1.3 IPA/configuration. Reverse host role, cancel/rejoin and quest
departure remain unaccepted by this session; gameplay20001/PTP/four-member restrictions remain.
Live debugger work stays suspended. No production change, new IPA, experiment, commit or push.


### Stage4D.1.4 target-pose synchronization — current implementation

Broadcast6402/subtype9 now uses the existing D/X codec in both directions and passes native
outbound eligibility. Preserve target position/heading, state/motion and real flag0D; zero only
unread0A and unwritten tail.10 and14/15, identity/routing/generation/lifetime and send permits
are preserved.19 relevant suites PASS;4 focused ASan/UBSan suites PASS. Evidence under
`multiplayer/local/stage4d1/target-pose/`; details in original logic reference section14.
Historical offline checkpoint: physical acceptance was pending; the limited review below
supersedes that status. Accepted4D.1.3 membership remains scoped to iPad host/PSP member.
No turning/predicate changes or Lobi support. Existing prepared IPA is preserved.


### Stage4D.1.4 physical observations — return focus to Stage4D.2

Limited physical acceptance: sufficiently large movements have consistent facing; small
movements with large heading changes may disagree. Treat this as a deferred, low-priority
visual limitation. Retain verified subtype9 support; no further threshold/interpolation/turning
investigation or modification. Current focus is quest readiness/departure, not visual tuning.
Console `ppsspp-mhnet-target-pose-20261204-203433.txt` shows1986 receives over399.300s and
successful disconnect/server shutdown, without identified networking regression.74-byte records
cannot distinguish subtype9/10/15. Matched PID37908 log confirms target-pose runtime,1986 submitted/1986 successful socket sends,
matching1986 PSP receives; zero presence expirations and graceful cleanup. Queue accounting
reconciles; stale-peer drops begin after peer roster departure. Incoming1992 deliveries/10 bridge
rejections reconcile2002 results. Both optional diagnostic writers failed, with cause unresolved.
No per-subtype9 activity count is established by the text logs.
See original logic reference section15. No new tooling, experiment, production change or IPA.

Operator reports PSP departure displayed “A communications error has occurred”. Departure is
**not accepted**; exact timing and cause remain unverified. Track under Stage4D.2 independently
of limited orientation acceptance. See `multiplayer/docs/STAGE4D1_4_PHYSICAL_ACCEPTANCE.md`.


### Stage4D.2B lobby readiness and departure — offline PASS

Codec rows for 6701/01, 6702, 6704 (exactly two hunters), 6706 and 6707 join the existing
header-only 6701/02, 6703 and 6708; all are outbound-eligible only in their exact native
kind/repeat/destination form (from the native descriptor table). 6101 status 4 earns
compatibility-presence credit; status 5 does not. MHNet adds no timers, retries or index
assignment. `mhnet.hall_codec` 5191 checks and `mhnet.native_presence` 54848 checks; full suite
28/29 PASS plus the pre-existing sandbox skip, in normal and ASan/UBSan builds; arm64 iOS syntax
compile PASS. Next gap is section 16 of the logic reference: native `Tcp*` backend, PDP 20001 and
gameplay records, plus the physical departure check. Not committed or pushed.


### Stage4D.2C QuestNet transport — blocked before implementation

Requirements map in logic reference §18. Reusable: `PtpTransport` (indexed open/listen,
expected peer, partial writes, ordered receive, EOF/close/reset with generations),
`reliable_port`, `PeerRegistry`, `GameplayDiagnosticFramer`. Missing: a real stream
implementation of `SimulatedTransportIo`, a native `Tcp*` slot bridge, and 20001 delivery.
Blocker: 20001 is category 3 only and the stream mixes unidentified category 2 records; filtering
within the sequenced stream is unverified. FreedomUniteRecomp's adhoc.c uses its own hub protocol
(semantic reference only). No code changed; next is Stage4D.2D content compatibility.


### Stage4D.2D gameplay record compatibility — research complete

Logic reference §19. "Category 2/3" is only the channel; records (`AQ_USR_HEAD`: size+4, queue
selector, subtype, family) are compatible per (family, subtype). Player records (families 1–4):
sizes equal for subtypes 1–9/11–15, subtype 10 needs a flags move (+0x12 ↔ +0x18). Subtypes
1–3 set the remote loaded bit the area barrier reads. Family 10 sizes match; families 7/8
unresolved. Native reliable frames are never rejected by sequence; datagrams need the epoch from
reliable frames and a newer sequence. No code changed.


### Stage4D.2C QuestNet transport — implemented, offline PASS

Logic reference §20. Gaps closed: PSP stream receiver never rejects by sequence (088A8B98);
family-10 receivers match field for field except subtypes 7/10, which crash native and are
dropped; connectors use an ephemeral source port. New: `gameplay_filter`, `ptp_socket`
(PtpSocketIo, DataSocketIo, PtpBridge), Session gameplay APIs, PDP 20001 gameplay paths,
`NativeStreamSlots`, owner servicing, Tcp* hooks, `questnet` config. Not committed or pushed.
