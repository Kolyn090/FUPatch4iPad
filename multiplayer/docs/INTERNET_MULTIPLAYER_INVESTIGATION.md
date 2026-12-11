# MHNet: Internet Multiplayer Investigation (read-only)

Date: 2026-12-08. Baseline: Phase 2 (`282f763`, runtime `phase2-pro-membership-1`), physically
accepted for the observed iPhone quest-return case (`30d5e9d`). Nothing here changes production code.
No IPAs were built, no physical experiments were run, and nothing was committed or pushed.

> Status, 2026-12-09: implementation steps I1-I5 are done offline and uncommitted (§15-§19). I4
> (§18) adds the production relay transport, I5 (§19) host names and the internet address policy;
> the "read-only" title applies to §1-§14.

Sources:
- MHNet source at `282f763`.
- The pinned PPSSPP reference at `multiplayer/references/ppsspp` (commit `454387f4…`). Its relay
  implementation `AdhocTransportRelay.cpp` and the `aemu_postoffice` client source are not
  imported.
- Upstream PPSSPP master, read on 2026-12-08: `Core/HLE/AdhocTransportRelay.cpp`,
  `assets/adhoc-servers.json`, `Core/Config.cpp`. The Config.cpp read was truncated.
- `Kethen/aemu_postoffice`: README, `design.md`, `aemu_postoffice_packets.h`, and
  `client/postoffice.c`. The client file was only partly read in the first pass. **I0 (§14) read
  the client and server source in full at pinned commits, and supersedes §3.4 where they differ.**
- ppsspp.org docs: settings/network, multiplayer/how-to-play, setting-up-relay-servers,
  adhoc-servers.

Labels: **VERIFIED** means read in source. **DOC** means taken from documentation. **INFERRED**
means reasoned from the sources but not executed. **UNKNOWN** means not established.

---

## 1. Answer in brief

1. **Today MHNet is LAN-only by construction.** It refuses every public address for the server,
   the local interface and peers. It needs a literal IPv4 server address. It uses PSP ports
   directly with port offset 0. It identifies peers by IPv4, and it receives data only on the
   exact port it sent from. Any NAT between two players breaks at least one of these rules.
2. **Unmodified PPSSPP on the internet now uses the relay by default.**
   - PPSSPP 1.20 added the `aemu_postoffice` relay. The relay mode setting defaults to `Auto`.
   - Every one of the 22 servers in the official server list
     (`metadata.ppsspp.org/adhoc-servers.json`) advertises `data_mode: "AemuPostoffice"`.
   - So a PPSSPP user who picks a listed server sends all PDP and PTP traffic through that
     server over TCP 27313, using port offset 10000 (the default).
   - Direct P2P (the mode MHNet speaks today) is used only with unlisted or custom servers, or
     when relay is forced off. It needs open inbound ports, UPnP or a VPN.
3. **The two kinds of connectivity are separate, and the gap is in gameplay.**
   - PRO (TCP 27312) is outbound-only. MHNet's existing PRO client could reach a public PRO
     server once the LAN checks allow it and a hostname can be resolved.
   - Gameplay data is where the incompatibility lies. A relay-mode PPSSPP never sends a datagram
     to a peer's IP. It only talks to the postoffice, and it addresses peers by MAC and offset
     port. A direct-P2P MHNet and a relay-mode PPSSPP can share a PRO group but cannot exchange
     a single packet (INFERRED from both transports' code).
4. **Recommendation: add a postoffice relay transport to MHNet.**
   - It sits behind the existing transport seam and is selected by a new transport profile.
   - PRO membership stays the only roster writer, exactly as in Phase 2.
   - It is the only approach that works with unmodified PPSSPP across different networks,
     needs no inbound reachability on iOS (cellular CGNAT included), and reuses the public
     server infrastructure.
   - Direct P2P over the internet (port forwarding, UPnP or offsets) is a secondary option at
     most. It fails on cellular. UPnP discovery needs a multicast entitlement that a sideloaded
     app does not have.
5. **The main open items:**
   - the exact PTP framing in the postoffice protocol (the design document and the client source
     disagree);
   - whether the postoffice server checks that a MAC belongs to the PRO group;
   - the latency of MHFU gameplay over a TCP relay.

   All three can be settled offline, by reading the full client source, by an in-process
   postoffice model in the harness, and later by a local-only interop run against a real
   postoffice server, which would need approval.

---

## 2. Current LAN-specific assumptions and restrictions (VERIFIED)

| # | Restriction | Source | Internet effect |
|---|---|---|---|
| L1 | With no LAN policy, the server and the source must be loopback | `mhnet/src/control_socket.cpp:165-167` | Default build can't leave the device |
| L2 | The LAN policy accepts only private or link-local unicast addresses (10/8, 172.16/12, 192.168/16, 169.254/16). CGNAT 100.64/10 counts as `public_net` | `mhnet/include/mhnet/lan_policy.hpp:18,26`; `mhnet/src/lan_policy.cpp:37-40` | All public servers are refused |
| L3 | The server, the local address and the `peers` allowlist must pass L2 | `mhnet/src/lan_policy.cpp:51,55` | — |
| L4 | Peer admission requires L2 or a known MAC. Any other peer is dropped silently and counted in `rejected_peers_` | `mhnet/src/lan_policy.cpp:66`; `mhnet/src/session.cpp:123-129` | Public-IP peers that PRO announces are invisible |
| L5 | Local interface selection requires the routed or listed address to pass L2 | `mhnet/src/control_socket.cpp:128-137` | A cellular `pdp_ip0` address (CGNAT or public) is never chosen |
| L6 | The server must be a dotted-quad IPv4 literal with no DNS. Port defaults to 27312 | `mhnet/src/native_config.cpp:176,181`; `mhnet/include/mhnet/session.hpp:20`; `native_config.hpp:18` | Most listed servers are hostnames, e.g. `socom.cc` |
| L7 | The transport profile rejects relay, ENet, UPnP, NAT traversal and any nonzero offset | `mhnet/src/transport_types.cpp:11-13` (fields reserved in `transport_types.hpp:10-12`) | PPSSPP's default offset (10000) and relay are both unsupported |
| L8 | PDP ports are fixed at 10000 (lobby) and 20001 (gameplay). PTP ports are 20000 + participant index | `mhnet/src/transport_types.cpp:30-34` | Offset-0 PSP ports collide with what PPSSPP binds locally at offset 10000 |
| L9 | PDP binds the exact local IP and port, and sends to the PRO-announced `peer.ipv4` on the same logical port | `mhnet/src/pdp_transport.cpp:102,159-160` | Assumes the peer's PRO-visible IP is reachable at the PSP port, i.e. no NAT |
| L10 | Received PDP is dropped unless its source port equals the destination port ("offset 0") | `mhnet/src/pdp_socket.cpp:475` | NAT port remapping silently drops everything |
| L11 | PTP binds the local IP and port and listens for inbound connections | `mhnet/src/ptp_transport.cpp:113-129` | Needs inbound reachability; impossible behind CGNAT |
| L12 | Peers are resolved by IPv4. Two peers with one IPv4 cause `endpoint_conflict` | `mhnet/src/transport_types.cpp:20-28` | Peers behind the same NAT are unsupported |
| L13 | **Registry admission** refuses a new peer whose IPv4 matches another member's (`endpoint_conflict`) | `mhnet/src/registry.cpp:119-121` | Two friends behind one home router on a public server: the second is rejected from the roster. Relay mode needs this keyed by MAC |
| L14 | PDP sockets set no `SO_BROADCAST`. Broadcast becomes per-peer unicast | `mhnet/src/pdp_socket.cpp:31` | Fine: matches PPSSPP and the relay's per-MAC delivery |
| L15 | iOS Local Network permission is wired through the patcher's `--local-network-usage` and runtime checks | `native/mhnet/mhnet_native.mm:1004` | Not needed for public destinations. Still needed for LAN mode |

Documented operating requirement: "PPSSPP requirement: port offset 0 on every instance"
(`docs/PROJECT_HANDOFF.md:116,272`). Public-server users run with offset 10000, the PPSSPP default
(DOC), so today's MHNet is incompatible with their default settings even before NAT is considered.

---

## 3. PPSSPP internet multiplayer as it stands

### 3.1 PRO (adhocctl) server: membership and discovery
- PRO is TCP 27312, outbound from every client.
- The server keeps groups and announces each member's nickname, MAC and the **IPv4 it sees**.
  On the internet that is the public, post-NAT address.
- PRO handles discovery only. It carries no game data.
- PPSSPP chooses the server through `sProAdhocServer`. The list comes from
  `sAdhocServerListUrl = http://metadata.ppsspp.org/adhoc-servers.json`, cached for 24 h, with
  the bundled `assets/adhoc-servers.json` as fallback (VERIFIED in pinned source at
  `Core/HLE/sceNetAdhoc.cpp:186-330`; the URL default comes from upstream `Config.cpp`, read
  truncated).
- The server status pages (`status_data_json`, `status_xml`) are informational.

### 3.2 How the transport is chosen (VERIFIED, `Core/HLE/sceNetAdhoc.cpp:338-360,1504-1530`)
- `Auto` (the default, per upstream `Config.cpp`, read truncated): relay if the chosen host is in
  the server list with `AemuPostoffice`, or in the user's "custom with relay" list. P2P if it is
  in the plain custom list or unknown.
- `AlwaysOn`: relay. `Off`: P2P.
- `bAdhocUseUdp` (default off) runs the postoffice over ENet/UDP instead of TCP. PPSSPP 1.21
  added it. The built-in server does not support it (DOC: PR #22864).
- The current server list has 22 entries, **all `AemuPostoffice`**, none with a port. The relay
  port is the constant `AEMU_POSTOFFICE_PORT` 27313 (`Core/HLE/AdhocTransport.h:137`).

### 3.3 Direct P2P (MHNet's current model)
- Each PSP port is shifted by `portOffset` (`iPortOffset`, default 10000; DOC "Leave at 10000").
  Binding uses `port + portOffset`, and receive subtracts it.
  See `Core/HLE/AdhocTransportP2P.cpp:106,401,444` and `offset_port_simple` at
  `Core/HLE/sceNetAdhoc.cpp:793-805`.
- PDP sends go to the PRO-announced IP at the peer's offset port. PTP connects there over TCP.
  Every peer therefore has to be reachable inbound on its offset ports.
- UPnP: `UPnP_Add(...)` asks the router to map each bound port
  (`AdhocTransportP2P.cpp:487,696,901`). `isOriPort` (UPnP plus "use original port") maps the
  external port to the un-offset PSP port, so real PSPs can be reached. UPnP is off by default
  (upstream Config, truncated read).
- There is no hole punching, STUN or other NAT traversal. PPSSPP relies on forwarding, UPnP or a
  VPN such as Hamachi, Netmaker or ZeroTier (DOC how-to-play).
- Same-public-IP peers are ambiguous (`analysis/protocol/TRANSPORT.md:29-43`).

### 3.4 Relay (`aemu_postoffice`)
- Upstream `AdhocTransportRelay.cpp` (VERIFIED, master): every PDP and PTP operation opens a
  session to `GetAdhocServerIP():27313`, the same host as PRO.
  - PDP: `pdp_create_v4(addr, localMac, offset_port_simple(lport), useUdp, enetReliable)`.
  - PDP send: `pdp_send(handle, mac, offset_port_simple(dport))`.
  - PTP: `ptp_listen_v4(…, lport + portOffset)`, `ptp_connect_v4(…, mac, offset_port_simple(pport))`,
    then `ptp_accept`, `ptp_send`/`ptp_recv`, `ptp_is_dead`.
  - **Peers are addressed by virtual MAC plus offset port. Peer IPs are never used.**
  - Relay PTP receive spaces blocks about 950 µs + len×13/20 µs apart, to mimic PSP segmenting.
- Wire format (VERIFIED from `aemu_postoffice_packets.h` and `design.md`):
  - One socket per PDP session, per PTP listener and per PTP connection.
  - Each socket starts with a 24-byte packed `init`: `int32 type` (0 PDP, 1 PTP_LISTEN,
    2 PTP_CONNECT, 3 PTP_ACCEPT, 4 PDP_UNRELIABLE), `src_mac[8]`, `u16 sport`, `dst_mac[8]`,
    `u16 dport`. Fields are in **host little-endian order**.
  - PDP frames carry a 14-byte header (`mac[8]`, `u16 port`, `u32 size`) followed by the
    payload. The header holds the destination MAC on send and the source MAC on delivery.
  - PTP: listen; connect (the server closes the socket if nobody listens); the server sends the
    listener a 10-byte notice (`mac[8]`, `u16 port`); the listener opens a new accept socket; then
    a byte stream.
  - ~~UNKNOWN: whether PTP data carries a 4-byte length prefix per block.~~ **Resolved in I0
    (§14.3): every PTP block carries a 4-byte little-endian `u32 size` prefix. Both client and
    server confirm it. `design.md`'s "pass-through" description is out of date.**
  - Size limits: PDP block at most 10,240 bytes; PTP block at most 51,200 bytes.
- Membership still comes from PRO. The design defers discovery to adhocctl 27312.
- No inbound reachability is needed ("No port forwarding/dmz/upnp/offset needed", DOC).
- Authentication: none; identity is the MAC the client claims. ~~Whether the server checks that
  MAC against PRO groups is UNKNOWN.~~ **Resolved in I0 (§14.4): with the reference server's
  default `strict_mode`, routing is restricted to members of the same adhocctl game and group,
  and the relay connection's IP must match the PRO connection's IP.**
- **Correction (I0, §14.5):** on the reference server's default `adhocctl_relay_only`, the PRO
  CONNECT and DISCONNECT records carry a synthetic per-client id in the IP field, not the peer's
  public IPv4.
- IPv6: the client has v6 entry points. Server-side IPv6 support is UNKNOWN.
- License: GPL-3.0-only (SPDX headers).
- Mixing relay and P2P peers in one group: no documented behaviour, and no bridging code in the
  relay transport. INFERRED incompatible: a relay peer emits nothing toward peer IPs, and a P2P
  peer never contacts 27313.

---

## 4. PRO connectivity versus gameplay connectivity

| Layer | Path | MHNet today | Over the internet |
|---|---|---|---|
| PRO control | TCP to server:27312, outbound | Works on LAN | Works once L1-L3/L6 allow a resolved public server. No NAT problem |
| Lobby PDP 10000 / gameplay PDP 20001 | P2P: UDP to peer IP. Relay: TCP to server:27313 | P2P, offset 0 | P2P: needs inbound UDP on every peer and matching offsets. Relay: outbound only |
| PTP 20000+i | P2P: TCP to peer IP. Relay: via server | P2P | P2P: one side must accept inbound TCP. Relay: outbound only |

The Stage 4C.2.4E pattern of a successful PRO join with the hunters invisible to each other is
exactly what a PRO-only fix would reproduce on the internet. Tests and diagnostics must count
the two layers separately: `pro_joined` versus PDP and PTP delivered per peer.

---

## 5. Compatibility with unmodified PPSSPP across networks (INFERRED)

| Peer (unmodified PPSSPP 1.20+) | MHNet with direct P2P (extended) | MHNet with relay transport |
|---|---|---|
| Listed public server, defaults (relay Auto, offset 10000) | **No.** The peer uses the relay | **Yes**, with offset 10000 |
| Custom or private server, P2P, offset 0, same LAN | Yes (today) | Only if that server runs a postoffice (PPSSPP built-in server via PR #22831, or standalone) and the peer turns relay on |
| Custom server, P2P, internet, ports forwarded or UPnP | Possible only if MHNet uses the peer's offset, its ports are reachable, and both sides honour remote offsets. Fails on cellular | Not interoperable unless the peer turns relay on |
| Peer behind CGNAT or a strict NAT, P2P | No | Yes, if the peer uses relay |
| Peer using the ENet/UDP relay option | No | Not until MHNet implements ENet (`PDP_UNRELIABLE`, ENet framing). It needs a standalone server |
| Peer on 1.19 or older (no relay) | P2P rules only | No |

Everyone in a group has to use the same port offset (DOC). For relay that means the
offset-shifted ports form the addressing namespace inside the postoffice.

---

## 6. iOS requirements and restrictions

- **Inbound reachability.**
  - Cellular is almost always behind CGNAT, so inbound TCP and UDP are impossible.
  - Wi-Fi needs router forwarding to the device's current IP, which changes, and iOS gives no
    UPnP.
  - Direct P2P can't be the internet default on iOS. The relay is outbound-only, so it works.
- **UPnP and SSDP.**
  - Discovery sends to multicast 239.255.255.250.
  - Since iOS 14 that requires `com.apple.developer.networking.multicast`, which Apple grants per
    team on request. A sideloaded, re-signed IPA cannot rely on it.
  - NAT-PMP/PCP (unicast to the gateway, UDP 5351) would avoid the entitlement, but PPSSPP does
    not use it. It also needs the Local Network permission and does not help on cellular.
    Not recommended.
- **Local Network privacy.** Applies only to local destinations. Public relay and PRO traffic
  never trigger it. The existing permission flow (L15) stays for LAN mode.
- **DNS.** Most servers are hostnames, so name resolution is required.
  - `getaddrinfo` blocks, so it must run on the owner thread or a dedicated resolver, never on
    a game hook.
  - Results must be revalidated for each session. Many servers use dynamic DNS (`duckdns`,
    `ddns.net`).
- **IPv6-only and NAT64 networks.**
  - Some cellular and Wi-Fi networks are IPv6-only.
  - Connecting an `AF_INET` socket to a literal IPv4 address can fail there unless a CLAT is
    present.
  - Fix: resolve through `getaddrinfo` (which synthesizes NAT64 addresses on iOS), and let the
    server connection use `AF_INET6`.
  - The postoffice client has v6 entry points. The PRO protocol's IPv4 fields stay meaningful
    only as identity data.
- **Backgrounding.**
  - When the app is suspended, its sockets go quiet or are torn down.
  - Over the relay, the peer then sees the relay stream end. That is the same failure as on LAN,
    and Phase 2's `end_stream` rules already cover it.
  - A PRO session whose server times out first will drop membership, and that ordering matters
    (see §9 R5).
- **ATS.** Does not apply to BSD sockets. It does apply to an HTTP fetch of the server list
  (`http://metadata.ppsspp.org/…`) through `NSURLSession` in the native MHFU app. Bundle or
  configure the list instead, or fetch only over HTTPS if available (UNKNOWN).
- **Network changes.** Wi-Fi to cellular handover changes the local address mid-session. Relay
  peers are keyed by MAC, so a reconnect needs only new PRO and relay sessions, with no
  peer-side IP change. Under P2P, the residual in §15.1 (re-announce with a new IPv4) would apply.

---

## 7. Approaches compared

| Approach | Unmodified PPSSPP compatibility | Works on cellular / CGNAT | iOS feasibility | Infrastructure | Size of MHNet change | Gameplay quality |
|---|---|---|---|---|---|---|
| A. Direct P2P over the internet (lift L2-L6, add offsets, manual forwarding) | Only for peers on custom servers in P2P mode with forwarded ports | No | Wi-Fi with manual forwarding only | Any PRO server | Medium (offsets, NAT-tolerant receive, PTP direction) | Best when it works (UDP, direct) |
| B. A + UPnP | Same as A | No | Blocked (multicast entitlement) | Same | A + miniupnpc | Same |
| C. VPN overlay (Tailscale/ZeroTier/Hamachi) plus today's LAN mode | Yes, if every player joins the VPN with offset 0 | Usually yes | iOS VPN apps exist but take the single VPN slot. L2 must accept the overlay range (100.64/10 for Tailscale) | Third-party VPN | Small (allow configured overlay ranges) | Good |
| **D. `aemu_postoffice` relay over TCP (recommended)** | **Yes, with default PPSSPP on every listed server** | **Yes** | **Yes, outbound only** | Existing public servers, or PPSSPP's built-in server | Medium-large (new relay transport, MAC addressing, DNS, offsets) | TCP head-of-line latency through the server |
| E. D over ENet/UDP | Only peers that enabled the UDP option, on standalone servers | Yes | Yes | Standalone servers only | D + ENet | Better than D |
| F. Custom MHNet relay or TURN | No (PPSSPP can't use it) | Yes | Yes | New infrastructure | Large | Varies |

C costs little and helps testing between friends today. Policy can allow it in a small,
separate step.

---

## 8. Recommended strategy

**Relay transport (D) as the internet path. P2P and LAN stay unchanged as the default. ENet (E)
comes later.**

Principles:
1. **Phase 2 ownership is untouched.**
   - PRO membership remains the only writer of the hall roster and the stream-liveness
     authority.
   - The relay is a data plane only. It never adds or removes peers.
   - A PDP datagram from a MAC that is not a PRO member is dropped and counted, as L4 does today.
2. **Reuse the seams.**
   - `TransportProfile` already reserves `relay`, `enet`, `local_offset` and `remote_offset`.
   - `SimulatedTransportIo` already abstracts create, bind, listen, connect and accept.
   - `PdpSocketIo`, `PtpSocketIo` and `DataSocketIo` are the concrete POSIX implementations.
   - Add a relay-backed implementation set instead of branching inside `PdpTransport` and
     `PtpTransport` wherever possible.
3. **Address peers by MAC in relay mode.**
   - Today's endpoint is `{ipv4, port}`. Relay needs `{mac, offset_port}`.
   - Introduce a small peer route type, or carry the MAC already in `PdpPendingSend`
     (`pdp_transport.cpp:159`) through to the I/O seam. Resolve received datagrams by source MAC
     instead of `resolve_transport_ipv4`.
   - In relay mode only, relax registry `endpoint_conflict` (L13) and `resolve_transport_ipv4`
     (L12). Keep the MAC collision rules.
4. **Make the port offset explicit.**
   - The relay addresses ports as `psp_port + offset`, and listen uses `lport + portOffset`.
   - The group's offset must be configurable, default 10000 for public servers, applied the
     same way PPSSPP does, including `offset_port_simple`'s 0 → 0 and wrap to 65535.
   - LAN P2P keeps offset 0 unless configured otherwise.
5. **Server reachability.**
   - Accept hostnames, resolved off the hook path. IPv4, or IPv6 for NAT64.
   - Allow public addresses only under an explicit `internet` policy. The LAN policy stays as
     strict as it is.
   - PRO and postoffice share one host (as in PPSSPP): 27312 and 27313, each overridable.
6. **Gameplay semantics over TCP.**
   - PDP over the relay is reliable and ordered, so datagrams are never lost but can arrive late
     in bursts.
   - MHNet's gameplay filter and framer must tolerate bursty, late delivery. Never use it to
     fabricate missing packets.
   - Measure end-to-end latency in the harness under injected relay delay.

---

## 9. Required changes, dependencies and risks

### 9.1 Changes (by area, none made)

| Area | Change |
|---|---|
| `native_config` | Schema bump. Add `mode: "lan" \| "internet"`. `server` accepts a host name or literal. Add `pro_port` (27312), `relay_port` (27313), `transport: "p2p" \| "relay"` (later `"relay_udp"`), `port_offset` (default 0 for LAN, 10000 for internet), and an optional `server_list` entries array in PPSSPP's JSON shape (`name`, `host`, `data_mode`, …) for future UI selection |
| `lan_policy` → network policy | Keep `LanPolicy` as it is. Add an `InternetPolicy`: public server allowed, no peer IP allowlist, MAC identity, local interface from the route (any up, non-loopback interface, `pdp_ip0` included) |
| Resolver | New owner-thread resolver (`getaddrinfo`, NAT64-aware) with per-session revalidation. Diagnostic records the resolved family only. Server addresses are not personal data, but MACs stay out of logs |
| `ControlSocket` | Accept a resolved `sockaddr` (v4 or v6) for the PRO connection. The PRO protocol is otherwise unchanged |
| `transport_types` | `validate_transport_profile` accepts `relay` (and offsets) in internet mode. Add a peer route type `{mac, port}` |
| Relay I/O | New `RelayPdpIo` and `RelayPtpIo`: the 24-byte init per socket, the 14-byte PDP framing, the PTP listen/connect/notice/accept handshake, and close semantics. Clean-room, no copied code (see R1) |
| `PdpTransport` / `PtpTransport` | Route by MAC in relay mode. Drop the L10 source-port rule for relay (the relay supplies the source port). Apply the offset at the I/O edge |
| `registry` / `session` | Make `endpoint_conflict` and IPv4 resolution depend on the profile (L12, L13). L4 admission in internet mode: PRO membership plus MAC |
| `BackendOwner` | Tell relay-server loss (every relay socket closes, or the 27313 connect fails) apart from peer stream end. Server loss is a transport fault, not `remote_closed`. Diagnostics record which one occurred |
| Native layer | Config plumbing and diagnostics (`relay.connect`, `relay.loss`, per-peer PDP/PTP counts). No GameKit facade changes expected |

### 9.2 Dependencies
- The full `aemu_postoffice` client and server source, to pin down PTP framing, session limits,
  error and close semantics, and any server-side MAC validation. Reading only, no download into
  the repo without approval.
- For later interop: a postoffice server. Options are PPSSPP's built-in server (PR #22831,
  TCP only) or a standalone `aemu_postoffice` build. Both need explicit approval, and the user's
  owned desktop PPSSPP must be a version that has the built-in relay (1.20.4 is installed; whether
  that version's built-in server includes the postoffice is UNKNOWN).
- ENet only for phase E.

### 9.3 Risks
- **R1 Licensing.** `aemu_postoffice` is GPL-3.0-only. Linking or copying its client into MHNet,
  which is injected into the native app, would bind MHNet to GPL-3.0. A clean-room implementation
  of the wire format (structs and handshake as documented) is lower risk, but this needs the
  user's decision. Not legal advice.
- **R2 Moving target.** The relay protocol and its options (UDP, reliable, chat) changed through
  late 2026. Pin a protocol revision and check `data_mode` before connecting.
- **R3 Unauthenticated identity.** A peer is whoever claims a MAC. Mitigation: accept relay data
  only from current PRO members. Spoofing inside one group stays possible, as in PPSSPP.
- **R4 Latency.** TCP relay adds a server round trip plus head-of-line blocking. Unmeasured for
  MHFU gameplay PDP 20001. The how-to-play page warns about distant servers.
- **R5 Ordering of failures.** Relay loss and PRO loss can arrive in either order. If relay loss
  comes first while PRO still lists the peer, Phase 2 currently reports `remote_closed` (`TcpSend`
  0) and the hunter stays, which is correct for one peer but wrong for a dead server. That needs
  its own classification (§9.1 BackendOwner).
- **R6 Same-NAT peers.** Relaxing L12 and L13 touches registry admission. It must stay
  profile-gated so LAN behaviour does not change.
- **R7 Mixed groups.** A P2P-only PPSSPP peer in a relay group gets no data. The game would show
  a member it can't reach. That is a usability issue: document it, and show it in diagnostics.
- **R8 iOS lifecycle.** Background suspension and network handover are unchanged in kind but more
  frequent on cellular.
- **R9 Public servers are third-party.** Physical tests on them reach real users' groups. Use a
  private game group name, or a self-run local server, for early tests.

---

## 10. Verifying with the Unicorn harness

The harness (`native/mhnet/test/original/`) runs the original QuestNet with `SimNet`
(`simnet.hpp:22`), which models an IPv4 LAN plus PRO membership. It also has `PpssppAdhoc`, a
model of PPSSPP's **P2P** HLE (`ppsspp_adhoc.hpp:1-3`). Internet behaviour can be verified
offline by extending the models, not the game:

1. **`SimPostoffice`**: an in-process server on SimNet TCP 27313 that implements the documented
   wire format. It routes PDP by `(mac, port)` and handles the PTP listen/connect/accept steps.
   Every routed frame is counted.
2. **`PpssppAdhoc` relay mode**: mirror `AdhocTransportRelay.cpp`, with offset 10000 and MAC
   addressing. This is a model, citing upstream lines.
3. **NAT model in SimNet**: per-host address rewriting (source IP and port remapped) plus no
   inbound. That proves relay traffic never depends on peer IPs, and that the current P2P path
   fails as expected (a negative control).
4. **Scenarios** reusing `hall_matches_pro` and `edges_match_pro`:
   - relay four-hunter hall and quest;
   - same-public-IP peers;
   - mixed relay and P2P (expect no data, with a diagnostic);
   - relay server loss before and after PRO loss (R5);
   - Wi-Fi to cellular reconnect;
   - injected relay latency and jitter, to measure gameplay tolerance (R4).
5. **Byte-level conformance**: golden tests of the init, PDP and notice structs against the
   documented layout, and of offset arithmetic against `offset_port_simple`.
6. **Optional, later, needs approval**: a loopback-only interop run of MHNet's host test against
   a real postoffice server and desktop PPSSPP. This is the one check the models can't replace.

What the harness cannot establish: real iOS NAT64 and handover behaviour, carrier CGNAT, real
server latency, and server-side policies. Those stay for a small, targeted physical test.

---

## 11. Server selection: native UIKit panel (user decision, 2026-12-08)

**Decision.** The initial release uses a native UIKit server selection panel owned by MHNet.
Server selection is **not** built into MHFU's own UI. Integrating with the game's UI is deferred,
and no more game UI routines need reverse-engineering for this feature.

Scope of the panel:
- **Three kinds of entry:**
  - **Official PPSSPP list:** `metadata.ppsspp.org/adhoc-servers.json` in PPSSPP's schema
    (`{"servers":[{name, host, ip, location, description, data_mode, status_*, hidden}]}`).
  - **Custom servers:** user-entered host, plus optional transport, ports and offset.
  - **Existing LAN mode:** today's `LanPolicy` path, unchanged.
- **Configuration applied automatically** from the chosen entry, with no manual network
  settings:

  | Entry | Transport | Ports | Offset |
  |---|---|---|---|
  | Official, `data_mode: AemuPostoffice` (all 22 today) | Relay over TCP | 27312 / 27313 | 10000 |
  | Official, any other `data_mode` | Direct P2P (internet mode, §7 caveats) | 27312 | 10000 |
  | Custom | Per-entry choice, default relay | 27312 / 27313, overridable | Default 10000, overridable |
  | LAN | Direct P2P, LAN policy | 27312 | 0 (current requirement) |

  These rules match PPSSPP's `Auto` relay selection (§3.2). The list carries no ports, so
  defaults apply unless a custom entry overrides them.
- **The selection persists** across launches. It is stored with MHNet's native config, not in
  the game save. A change takes effect at the next multiplayer session, never during a live one.

Separation from networking:
- The panel reads and writes only a small **server-profile store**:
  - the list of profiles;
  - the selected profile id;
  - each profile's resolved settings: host, transport, ports, offset.
- The networking layer reads the selected profile once per session, through the same
  `native_config` path used by file-based configuration (I1).
- Neither side depends on the other's types. The store is testable without UIKit, and the
  networking layer without the panel.
- Server identity (the host string), resolved address and transport stay separate. Resolution
  happens for each session (§6, DNS).

**Decisions confirmed (user, 2026-12-08 04:12Z).** I8 stays deferred until relay
interoperability is established (I6).
- **Entry point.** The selector opens from the existing native iOS patch settings panel. **Open
  item:** a repository search found no native in-app settings panel. The only settings UI is the
  browser-based patcher (`ui/`, `mhfu_patch/server.py`), which sets IPA options at patch time.
  The panel the user means must be identified before I8. If none exists in-app, I8 includes a
  minimal native settings panel that hosts the selector.
- **Persistence.** The selected profile persists across launches. Custom server profiles are
  stored separately from the official list, so a list refresh never changes or removes them.
- **Official list source.**
  - Prefer HTTPS.
  - **Verified 2026-12-08:** `https://metadata.ppsspp.org/adhoc-servers.json` serves over
    HTTPS (200, `application/json`, 22 entries, no TLS error).
  - Fallback source: `https://raw.githubusercontent.com/hrydgard/ppsspp/master/assets/adhoc-servers.json`
    (200, `text/plain`, 22 entries). It matched the metadata copy entry for entry, though not
    byte-identical; whitespace differences are unverified.
  - The GitHub asset changes a few times a month: 5 commits from 2026-08-31 to 2026-11-26,
    most recently `8fb82242`.
  - Whether plain HTTP redirects to HTTPS is unverified, and irrelevant because only HTTPS is
    used.
- **Caching.** Keep the last list that parsed and validated, plus a fallback list bundled at
  patch time. Fetch order: HTTPS metadata, then the HTTPS GitHub asset, then the cached copy,
  then the bundled copy. An invalid download never replaces the cache.
- **ATS stays enabled.** No `NSAllowsArbitraryLoads` and no exception domain are needed, because
  both sources are HTTPS. This supersedes the ATS options listed below.

Notes for implementation (I8):
- **List retrieval.**
  - Ship a bundled snapshot of the official list and refresh it in the background.
  - The URL is plain HTTP, which ATS blocks in the native app. Options:
    - an ATS exception for that single domain, added by the patcher;
    - HTTPS, if the host supports it (UNKNOWN);
    - the bundled snapshot only.
  - Decide in I8. Status fields (`status_data_json`) are informational only.
- **Presentation.** The panel needs an entry point that doesn't depend on MHFU's UI routines,
  for example:
  - a view controller MHNet presents from the GameKit matchmaking facade it already hooks,
    before the PRO connect;
  - or a launch-time or settings-style entry.

  Choose in I8. Either way it must not block game hooks, and it must not run while a session is
  live.
- **Diagnostics** record the selected profile's kind and transport, never MACs.

---

## 12. Incremental roadmap (each step needs separate authorization)

| Step | Scope | Exit criterion |
|---|---|---|
| I0 | Read the full `aemu_postoffice` client and server source and pin a protocol revision. Settle the PTP framing and MAC validation questions. Licensing decision (R1) | **Done (read-only, 2026-12-08): §14. R1 decided by the user: independent client from documented wire behaviour, TCP first, ENet deferred** |
| I1 | Config schema and `InternetPolicy` (parsing and validation only), resolver interface, transport-profile gating. The schema includes the server-profile model (PPSSPP list entries, custom entries, LAN, selected id) that the I8 panel will write. LAN path byte-identical | **Server-profile model implemented, uncommitted (2026-12-08): §15.** `InternetPolicy` and the resolver interface move to I5, where they are first used (no unused code now) |
| I2 | Offline relay codec (init, PDP, notice) with golden tests; offset arithmetic | **Implemented, uncommitted (2026-12-08): §16.** TCP-mode codec plus incremental decoders; hand-built wire fixtures; no sockets |
| I3 | `SimPostoffice`, PPSSPP relay model and SimNet NAT in the harness. Negative control: current P2P fails behind NAT | **Implemented, uncommitted (2026-12-09): §17.** 5 internet scenarios, 98 assertions; LAN 365 unchanged. The iPad's MHNet joins the internet scenarios in I4 |
| I4 | Relay I/O implementations behind the seam, MAC routing, profile-gated registry and resolution, relay-loss classification | **Implemented, uncommitted (2026-12-09): §18.** `RelayIo` with the I2 codec; the iPad's real MHNet in 4 relay scenarios (319 assertions); harness 782 PASS; core, host and hunter clean in normal, ASan and TSan |
| I5 | Owner-thread DNS, IPv6/NAT64 PRO connect, native config plumbing, diagnostics | **Implemented, uncommitted (2026-12-09): §19.** `InternetPolicy` for relay profiles (public/private servers, route-chosen local address), non-blocking `HostResolver`, per-session resolution without fallback, `resolve` diagnostics; IPv6/NAT64 deferred (§19.6). Harness 827 PASS; core, host and hunter clean in normal, ASan and TSan; iOS compiles |
| I6 | Local interop (loopback): MHNet host test against a real postoffice server and desktop PPSSPP. Needs approval for any download | PDP and PTP exchanged with real PPSSPP. **Mandatory (from I4/I5): inbound relay PDP produced by original game traffic reaches MHNet and the native game** (§18.5, §19.5) |
| I7 | Physical: iPad on Wi-Fi with a PPSSPP peer over a private or self-run relay, then cellular. The server is chosen through the config file | Hall plus one quest; latency recorded |
| I8 | **Native UIKit server selection panel** (§11), starting only once relay interoperability is established (I6 passed). Covers the official PPSSPP list, custom servers and LAN mode, automatic transport and port configuration, and persistent selection. Talks only to the server-profile store, never to networking internals | Store unit tests; panel builds; the selected profile drives a session in the host test; LAN selection byte-identical to the file-configured LAN path; physical check of selection and persistence |
| I9 (opt.) | ENet/UDP relay; VPN-overlay policy (C); integration with MHFU's original UI (deferred by decision) | Separate decisions |

---

## 13. Open questions
- ~~PTP data framing over the postoffice.~~ Resolved: §14.3.
- ~~Does the postoffice reject MACs that are not in the PRO group?~~ Resolved for the reference
  server: §14.4. What public servers actually run, and with which settings, is still UNKNOWN.
- Does the installed PPSSPP 1.20.4 ship the built-in postoffice? Partly resolved: 1.20.4 has a
  relay client (aemu_postoffice pin `530fee54`). The built-in relay server (PR #22831) is
  post-1.20.4, dev builds only (INFERRED from dates).
- Is `metadata.ppsspp.org` available over HTTPS? This affects how the I8 panel fetches the list
  (§11).
- MHFU gameplay tolerance to 50-200 ms bursty relay delivery.

---

## 14. I0: relay protocol contract (read-only, 2026-12-08)

User decisions in force:
- support the `aemu_postoffice` relay;
- write an independent client from the documented wire behaviour, without copying or linking GPL
  code;
- keep the direct LAN transport and Phase 2 membership ownership;
- TCP first, ENet deferred;
- server profiles in PPSSPP's server-list format;
- hall and quest logic must not depend on the transport.

This section describes behaviour only. No upstream code was copied. Labels as in the header.
"Reference client" means `client/postoffice.c`. "Reference server" means `server_cpp` plus
`adhocctl/server_cpp`. Both were read in full at `5605688f`.

### 14.0 Findings that change the plan
1. **PTP framing is resolved.** Every PTP block carries a 4-byte little-endian `u32 size`
   prefix. Client and server agree. The "pass-through" in `design.md` is out of date.
2. **The reference server restricts routing to the PRO group by default** (`strict_mode: true`
   in `server_cpp/config.json`):
   - the relay socket's source IP must equal the IP the adhocctl server recorded for that MAC;
   - the MAC must be in a group;
   - delivery requires the same game and group on both ends.

   So **MHNet's relay sockets must come from the same public address as its PRO socket.** On
   iOS that means binding them to the PRO socket's local address (§14.5).
3. **The PRO IP field can be a synthetic id.**
   - With the default `adhocctl_relay_only: true`, PRO CONNECT and DISCONNECT records carry a
     per-client counter where the IPv4 would be (VERIFIED in `adhocctl/server_cpp/server.cpp`).
   - Read as an address, that is n.0.0.0 (INFERRED, little-endian server). For n ≥ 224, or
     n ≥ 256 (first byte 0), MHNet's `validate_peer` returns `invalid_endpoint`
     (`mhnet/src/registry.cpp:16`).
   - With the LAN admission check removed, `registry_->connect` would fail, and `session.cpp:150-152`
     treats that as a **session-fatal** membership failure.
   - In internet mode the PRO "ip" must become an opaque peer token.
4. **Refusal and timeout timing differ from LAN TCP.**
   - A PTP connect to a port with no listener is not refused at once. The server holds it until
     `session_init_time_limit_ms` runs out (default 5000), then closes it.
   - A listener that does not accept within `connect_time_limit_ms` (default 5000) makes the
     connector fail by close.
   - The relay listener must therefore accept automatically, independent of the game's accept
     call, as PPSSPP does.
5. **The wire format is stable across the versions in use.**
   - PPSSPP 1.20.4 (pin `530fee54`) and master (pin `5605688f`) share the structs, init types
     0-3, size prefixes and handshakes.
   - `5605688f` adds init type 4 (ENet only) and treats a zero-size PTP block as fatal.
   - MHNet must never send a zero-length PTP block.
6. **There is no authentication or encryption.**
   - Any client can replace another's session by claiming its MAC and port. On strict servers,
     this is limited to clients whose IP matches that MAC's PRO login.
   - All game data, nicknames and MACs travel in plaintext to a third-party server.

### 14.1 Pinned revisions (VERIFIED via GitHub API, 2026-12-08)

| Component | Revision | Date | Note |
|---|---|---|---|
| PPSSPP master | `5371a0106a9325aa05975156279134270696fc98` | 2026-12-07 | `Core/HLE/AdhocTransportRelay.cpp` last changed at `472ab46d` (2026-11-30) |
| PPSSPP latest release | `v1.20.4` | 2026-05-16 | No `AdhocTransportRelay.cpp` (relay predates the transport split; listing read partially). Postoffice pin `530fee545c27ffb8524a8f496cbbcfdb687fe8c5` (2026-04-16) |
| Local reference | `multiplayer/references/ppsspp` `454387f4…` | — | Gitlink `5605688f`, the same as master |
| **Protocol target** | **`aemu_postoffice` `5605688fa5b5c8d44934b726a01e0a4cb938bb50`** | 2026-11-13 | Pinned by PPSSPP master. Client and server read in full |
| `aemu_postoffice` main | `d26abc587373229ffc448ea2de2c5802996b5f8f` (release `2026-12-02`) | 2026-12-02 | 19 commits after the target: moderation, banlist, chat, warnings. No wire change seen (compare read partially) |

Target behaviour is `5605688f`. Compatibility floor is `530fee54` (1.20.4 clients), same TCP wire
format. The 1.20.4 relay client was not read; its use of zero-length PTP blocks is UNKNOWN.

### 14.2 Connection opening (common)
- **Server and ports.**
  - One TCP connection to `relay_host:27313` for each PDP socket, each PTP listener, each PTP
    connect and each PTP accept.
  - The relay host is the PRO host in PPSSPP (`GetAdhocServerIP()`).
  - The reference server listens on 27313 TCP and UDP (ENet), and on 27312 for adhocctl, in one
    process.
- **Init record.** The first bytes on every connection are 24 bytes, packed, little-endian:
  - `i32 type` (0 PDP, 1 PTP_LISTEN, 2 PTP_CONNECT, 3 PTP_ACCEPT, 4 PDP_UNRELIABLE, ENet only);
  - `src_mac[6] + 2 pad`, `u16 sport`;
  - `dst_mac[6] + 2 pad`, `u16 dport`.

  There is no magic, version or authentication. The reference client leaves the pads
  uninitialised for connect and accept, and the server ignores them. **MHNet sends zeros.**
- **Init handling on the server.**
  - Partial inits are buffered.
  - An unknown type closes the connection.
  - No valid init within `session_init_time_limit_ms` (default 5000, minimum 500) closes it.
  - Bytes after the init are kept as stream data for PDP and discarded for PTP_LISTEN.
- **No reply** is sent for PDP or PTP_LISTEN init. Readiness is implicit.
- **Duplicate key** (same MAC and port and kind): the new session replaces the old one, and the
  server closes the old socket without any message.
- **Limits.**
  - `max_num_sessions` (4000) counts pending plus established; extra connections are closed at
    accept.
  - `max_num_sessions_per_mac` (20, minimum 1) counts every session kind for a declared MAC.
- **Strict-mode gate** (§14.4) applies to pending sessions. A session that fails it is held
  until the init timeout, then closed.

### 14.3 PDP and PTP semantics

**PDP (datagram over a stream).**
- **Frame.** A 14-byte header, little-endian: `mac[6] + 2 pad`, `u16 port`, `u32 size`. Then
  `size` payload bytes.
  - Client to server: the header names the destination MAC and port.
  - Server to client: the header names the source MAC and port. The server overwrites them from
    the sender's registered session, so the sender cannot forge its own source.
- **Size.**
  - The reference client refuses sends over 10,240 bytes.
  - The server removes a session whose frame size is more than twice that.
  - The reference client treats a received size over 10,240 as fatal.
  - Size 0 is legal.
- **Routing.**
  - Exact `(dst_mac, dst_port)` lookup.
  - **No broadcast fan-out.** A broadcast MAC is a lookup miss and is dropped silently. Senders
    expand broadcast to each peer, which MHNet already does (L14).
  - No destination: silent drop.
- **Backpressure.** Each session's outbound queue is capped at `data_queue_size_limit_byte`
  (512,000). On overflow the **receiving** session is disconnected, not trimmed. A stalled
  receiver loses its sessions.
- **Death.**
  - Remote close or error makes the session dead.
  - The reference client discards buffered PDP after death.
  - MHNet may deliver complete buffered frames first. Either way is safe, because PDP is
    unreliable at the game level.

**PTP (stream).**
1. **Listen.** Init type 1 with `(own_mac, lport + offset)`. The listener receives 10-byte notices
   (`mac[6] + 2 pad`, `u16 port`), one per incoming connect, naming the connector.
2. **Connect.**
   - Init type 2: `src = (own_mac, sport + offset)`, `dst = (peer_mac, pport + offset)`.
   - If no listener exists yet, the server waits up to the init timeout, then closes.
   - Otherwise it sends the notice and waits for an accept up to `connect_time_limit_ms`
     (default 5000, minimum 1000), then closes.
   - **Success** is one 10-byte record on the connect socket naming the acceptor. The reference
     client ignores its contents. MHNet checks that it names the target.
   - **Refusal** is a close with no message.
3. **Accept.**
   - The listener opens a **new** connection with init type 3:
     `src = (own_mac, listen port)`, `dst = (connector mac, connector port)` taken from the
     notice.
   - The server matches it against the pending connect. If nothing matches, it closes at once.
   - On success, the accept socket receives a 10-byte record naming the connector, and both
     sides switch to data mode.
4. **Data.**
   - Each block is `u32 size` (little-endian) followed by `size` bytes.
   - `size` must be 1 to 51,200. Zero or more than 51,200 is fatal in the reference client.
   - The server re-frames blocks and does not inspect payloads.
   - The receiver may treat the data as a stream (default) or keep block boundaries.
   - PPSSPP spaces delivery to the game by about 0.95 ms + 0.65 µs/byte to mimic PSP segmenting.
     That is emulation pacing, not wire behaviour.
5. **Close.**
   - Closing either side of a bonded pair closes the other in the same server tick. That covers
     close, error, bad size, queue overflow and timeout.
   - Data sent before the close is still delivered (PTP stream mode).
   - Closing a listener does not cancel its pending connects; they time out.
   - There is no goodbye frame.

**Port offset.**
- Relay ports are `psp_port + offset`, with PPSSPP's `offset_port_simple` rules: 0 stays 0, and
  a result of 0 becomes 65535. Default offset 10000.
- Receivers report `relay_port − offset` to the game.
- PTP listen uses plain `lport + portOffset`, which only differs from `offset_port_simple` for
  port 0.
- MHFU ports become 20000 (lobby PDP), 30001 (gameplay PDP) and 30000+i (PTP).
- All group members must use the same offset.

### 14.4 Is routing restricted to the PRO group? (VERIFIED for the reference server)
- With `strict_mode` on (default; forced off only when `enable_adhocctl` is false), the relay
  uses a snapshot of the in-process adhocctl state, refreshed every 100 ms:
  - the declared source MAC must be logged in to adhocctl;
  - the TCP source IP must equal that login's IP;
  - the MAC must be in a group;
  - for PTP, the other MAC must be in the same group;
  - at delivery, source and destination must share game code and group.
- A failure is held, then dropped. A client that disappears from the snapshot loses its relay
  sessions.
- Consequences for MHNet:
  - open relay sessions only after the PRO group join completes;
  - expect relay sessions to drop when PRO membership ends;
  - originate relay connections from the PRO connection's source address.
- Non-strict servers, or a postoffice run without in-process adhocctl, route any MAC and port to
  any MAC and port.
- Public servers' actual settings are UNKNOWN. The status endpoints (`data.json`) might expose
  them; not checked.

### 14.5 Identity: MAC, PRO id, duplicate IP, offset
- **MAC.**
  - The only relay identity. It is self-declared in the init record.
  - The reference adhocctl rejects a MAC whose bytes 1-5 are all zero.
  - A duplicate MAC at PRO login evicts the earlier client.
- **PRO "ip" field.**
  - With `adhocctl_relay_only` (default true; forced true when the server runs dual-stack or IPv6),
    CONNECT and DISCONNECT carry a synthetic id that is unique among current clients.
  - Without it they carry the real IPv4.
  - The relay snapshot always uses the real address.
  - MHNet must treat the field as an opaque 4-byte token. It is still the key for PRO DISCONNECT
    (`session.cpp:156`), and it is never a transport address in relay mode.
- **Duplicate IP.**
  - Allowed: up to `adhocctl_max_num_sessions_per_ip` (16) logins per IP string.
  - With relay_only, those clients get distinct ids, so MHNet's `endpoint_conflict` (L12/L13)
    would not fire.
  - On non-relay_only servers, two players behind one NAT share an IPv4, and the rule would
    wrongly reject the second. Relay mode must key by MAC.
- **Source address under strict mode.**
  - Relay connections must reach the server from the same address as the PRO connection.
  - Risks on iOS:
    - IPv6 temporary-address rotation;
    - a different address family chosen by the resolver;
    - Wi-Fi to cellular handover between the PRO connect and a later relay connect.
  - Mitigation: resolve once per session, use the PRO socket's family, and bind relay sockets
    to the PRO socket's local address (`getsockname`). MHNet already binds explicitly (L5, L9).
    After a handover, rebuild the whole session.
- **Keepalive.** The adhocctl server drops a client after 30 s without a packet. MHNet already
  sends PRO ping every 2000 ms (`pro_control.hpp:36`, `pro_control.cpp:276-279`). The relay has
  no keepalive of its own (TCP keepalive settings are UNKNOWN).

### 14.6 Termination and status mapping (contract for MHNet)

| Relay event | Meaning | MHNet mapping (Phase 2 preserved) |
|---|---|---|
| PTP data-socket EOF or reset after bonding | Peer closed, peer's session removed, or server removed the pair | Stream end → `end_stream`: `remote_closed` while the peer is a PRO member, otherwise as today |
| PTP connect socket closed before the 10-byte record | Refused, no listener (≤ init timeout), not accepted (≤ connect limit), or strict-mode reject | Connect failure (refused). Expect up to ~5 s latency, not an immediate RST |
| 10-byte connect/accept record naming an unexpected MAC | Protocol violation | Close, count `relay.protocol`. Never add the MAC |
| PDP socket EOF | Server loss, replacement by a duplicate session, queue-overflow disconnect, or strict-mode removal | Transport fault for that port, not a peer event. Re-open with backoff while PRO membership lasts |
| Every relay socket closes together, or 27313 connect fails | Relay server lost | `relay_lost` transport fault (risk R5): no `remote_closed` for every peer. Record it in diagnostics |
| Oversized or zero PTP size, PDP size > 10,240 | Malformed server stream | Close that session, count it. Never allocate from the size before validating |
| PDP from a MAC that is not a current PRO member, or from an unexpected port | Untrusted or stale | Drop and count. Never mutate the roster |

I4 note (§18.1): the relay-loss row is implemented as a diagnostic classification only (`relay`
path `lost`). Each stream still ends through the Phase 2 contract, as the I4 requirements ask;
nothing suppresses or adds per-peer events for a relay loss.

### 14.7 Authentication, encryption, malformed input, trust boundaries
- **No authentication** on relay or adhocctl.
  - The adhocctl source has a TODO for v2 auth.
  - The reference server trusts declared MACs, with the strict-mode IP match as the only binding.
  - Session replacement by MAC and port is possible for any client that passes strict mode
    (same IP as that MAC's login) or for anyone on a non-strict server.
- **No encryption.** Plain TCP; ENet not examined. The relay operator and anyone on the path
  see:
  - the nickname, MAC and product code at PRO login;
  - all PDP and PTP payloads (hall records with hunter names, chat, quest data).

  Exposure is the same as unmodified PPSSPP. MHNet diagnostics keep the existing rules: no MACs,
  and raw payloads only in `multiplayer/local`.
- **The relay and PRO servers are untrusted inputs.** A hostile or buggy server can:
  - forge any source MAC and port;
  - drop, delay, reorder or replay data;
  - close any session at will;
  - stall handshakes.

  MHNet rules:
  1. Bounded parsing: validate every size before buffering, use fixed per-session rings, and
     never block a game hook.
  2. Relay data never adds, removes or reorders roster members. Only PRO does (Phase 2).
  3. Source checks: the source MAC must be a current PRO member, and the source port must be
     one of the expected logical ports.
  4. A notice for an unknown MAC is not accepted. The connector times out on the server.
  5. Handshake records are checked against the expected peer.
  6. Per-session re-open has backoff and a bound, so a hostile replacement loop can't spin.
  7. A server that violates the protocol ends the relay transport and records a diagnostic. It
     never crashes the game.
- **Reference-server robustness notes** (for harness modelling only):
  - several `exit(1)` paths;
  - unchecked `find()` dereferences under strict mode.

  Public servers may run other implementations (for example `server_njs`). MHNet must not
  depend on server quirks.

### 14.8 MHNet code points the contract touches (VERIFIED locations, no changes made)

| Location | Today | Relay requirement |
|---|---|---|
| `registry.cpp:16` `validate_peer` | Rejects first byte 0 or ≥ 224 | Internet mode: PRO ip is an opaque token; validate MAC and nickname only |
| `registry.cpp:119-121` | Same-IPv4 → `endpoint_conflict` | Profile-gated: MAC identity in relay mode |
| `session.cpp:123-129` | LAN-only admission | Internet admission: PRO membership plus MAC |
| `session.cpp:150-152` | Registry connect failure is session-fatal | Must not be reachable through a legitimate synthetic id |
| `session.cpp:156` | PRO DISCONNECT resolved by ipv4 | Keep, as token lookup |
| `transport_types.cpp:20-28` `resolve_transport_ipv4` | IPv4 resolution | Relay: resolve by MAC (relay supplies source MAC) |
| `ptp_transport.cpp:190` | Accept resolves the peer by `remote.ipv4` | Relay: by the MAC in the accept record |
| `pdp_socket.cpp:15` `kMaxPdpDatagram = 8192` | MHNet ceiling | Relay frames 8,193-10,240 are legal on the wire: read and discard with a count, don't kill the session |
| `pdp_socket.cpp:475` | Source port must equal destination port | Relay: source port is `peer psp port + offset`, checked against expected ports |
| `transport_types.cpp:11-13,30-34` | Offset 0, fixed ports | Profile offset; logical ports stay 10000, 20001, 20000+i |
| PTP send path | — | Never emit a zero-length PTP block |

### 14.9 Minimum transport interface MHNet needs
The game-facing layers (`native_adapter`, `native_owner`, the gameplay filter, and hall and quest
logic) already work in MAC and logical-port terms. Transport selection stays below
`PdpTransport` and `PtpTransport`. Minimum seam:

- **Logical endpoint** `{MacAddress mac, u16 psp_port}`, used in place of `{ipv4, port}` above the
  I/O layer. The direct I/O maps it to `{peer.ipv4, psp_port + offset}` from the PRO snapshot.
  The relay I/O maps it to `(mac, psp_port + offset)` frames.
- **Datagram path:**
  - `open(local_psp_port)`;
  - `send(to: LogicalEndpoint, bytes)`, returning ok, would-block or dead (all or nothing);
  - `poll_recv()`, returning `{from: LogicalEndpoint, bytes, truncated}`;
  - `close()`;
  - an event that separates a path fault from data.
- **Stream path:**
  - `listen(local_psp_port)`, with automatic accept into a bounded backlog and
    `poll_accept() → {stream, remote: LogicalEndpoint}`;
  - `connect(local_psp_port, remote)`, completing ok, refused or fault;
  - `send(bytes)`, chunked into blocks of 1-51,200 bytes and never empty;
  - `recv()` as a byte stream;
  - `close()`;
  - end events: peer-closed or path fault.
- **Path status** for the owner: `relay_up`, `relay_lost`, and the address family and local
  address used, for diagnostics.
- **Profile:**
  - `{transport: direct|relay, offset, relay_endpoint (resolved), bind_local (PRO socket's local
    address)}`;
  - `validate_transport_profile` accepts `relay` plus an offset only in internet mode.

The existing `SimulatedTransportIo` verbs (create, bind, listen, request_connect, request_accept,
accept, close) carry over. What changes is the endpoint type, and source identity coming back
from the I/O layer instead of being derived from IPv4.

### 14.10 Verification with the existing harness (no new framework)
- **CTest unit tests** in the existing core suite:
  - golden byte layouts for init, PDP and notice records and the PTP size prefix;
  - offset arithmetic, including 0 and wrap;
  - size-limit and malformed-stream cases.
- **Unicorn harness** (`native/mhnet/test/original/`), extending `SimNet` and the PPSSPP model.
  This is no new framework.
  - A `SimPostoffice` node on SimNet TCP 27313 that models §14.2-14.4:
    - strict and non-strict modes;
    - the init and connect timeouts;
    - duplicate replacement;
    - the per-MAC session limit;
    - queue-overflow disconnect;
    - pair close propagation.
  - The SimNet PRO model emits relay_only synthetic ids, including ≥ 224 and ≥ 256.
  - `PpssppAdhoc` gets a relay mode following `AdhocTransportRelay.cpp` at `5371a01`: offset
    10000, auto-accepting listener, pacing.
  - Scenarios:
    - the existing two, three and four-hunter hall and quest scenarios in relay mode;
    - same-IP peers;
    - a strict-mode source-IP mismatch (negative);
    - a no-listener connect (5 s refusal);
    - a session replacement;
    - relay loss before and after PRO loss;
    - Wi-Fi to cellular rebuild;
    - an oversized-frame server.
  - The same `hall_matches_pro` and `edges_match_pro` invariants must hold.
- What stays for I6/I7: real server and PPSSPP interop on loopback (needs approval), iOS address
  selection and NAT64, and latency.

### 14.11 Verification follow-up (2026-12-08 04:12Z)
- **Post-pin protocol changes: none on the wire (VERIFIED from per-file commit history).**
  - `aemu_postoffice_packets.h` was last changed on 2026-10-26 (`b5b7949`), before the pin.
  - `client/postoffice.c` has one later commit, `69a09c9` (2026-12-02). It contains a bool
    return fix and unsigned-cast warnings only.
  - `server_cpp/session.cpp` and `server.cpp` have only warning and build commits after the
    pin (`0006f51`, `69a09c9`).
  - The target `5605688f` is therefore wire-equivalent to the current release `d26abc58`.
- **The PPSSPP 1.20.4 relay client lives in `Core/HLE/sceNetAdhoc.cpp`**, gated by
  `serverHasRelay` (VERIFIED). It uses `AEMU_POSTOFFICE_PORT` 27313, and `offset_port_simple`
  and `reverse_port_simple` behave as in master (VERIFIED for PDP; PTP listen and connect
  offsets are from a summarised read).
- **1.20.4 accepts relay PTP only when the game calls `sceNetAdhocPtpAccept`**, with no
  background accept queue as in master (partly summarised read).
  - When MHNet connects to a 1.20.4 peer, success depends on the PSP game accepting within the
    server's `connect_time_limit_ms` (5 s default). Otherwise MHNet sees a refusal by close.
  - MHNet keeps the game's own retry behaviour and must not invent retries or acceptances.
  - MHNet's own listener still accepts automatically.
- **Zero-length PTP from 1.20.4 peers.**
  - The 1.20.4 wrapper `ptp_send_postoffice` has no length check (VERIFIED). A summarised read
    suggests a flush path may send zero length.
  - **Contract adjustment:** MHNet never *sends* a zero-size PTP block, but on *receive* it
    treats a zero-size block as an empty block, skipping it rather than failing the session.
    That keeps it compatible with peers running older clients.
  - Whether the `5605688f` server forwards zero-size PTP frames is unverified. The harness
    models both behaviours.

### 14.12 Remaining unknowns
- Settings and implementations of public servers (strict mode, relay_only, `server_njs`
  differences).
- Whether PPSSPP 1.20.4's relay client ever sends a zero-length PTP block.
- The ENet path (deferred).
- TCP keepalive and option settings in the reference sockets (`sock_impl`, `native_socket`).
- How MHFU gameplay tolerates relay latency.

---

## 15. I1: server-profile configuration (implemented, uncommitted, 2026-12-08)

I1 implements the configuration model only. There is no relay transport, no DNS resolution, no
UIKit code and no change to the hall, quest or Phase 2 membership logic.

### 15.1 Files and ownership
All three files live in `<Documents>/MHNetConfig/`, separate from the game saves
(`Documents/savedata`).

| File | Writer | Contents |
|---|---|---|
| `mhnet.json` | The user (unchanged) | Game and diagnostic settings, plus the legacy LAN server. Schema 1 is unchanged. Schema 2 is schema 1 with `server` optional |
| `servers.json` | MHNet. The future selector is its only writer, via `save_profile_store` | `{"schema":1,"selected":"<id>","custom":[…]}`: the persistent selection and the custom profiles |
| `official-servers.json` | The future I8 fetcher | Cached copy of the PPSSPP official list, unchanged PPSSPP schema |
| `<app bundle>/mhnet-official-servers.json` | I8 packaging | Bundled fallback list. Optional; looked up if present |

Profile ids:
- `lan` is the legacy LAN server from `mhnet.json`;
- `official:<lower-case host>`;
- `custom:<slug>`, where the slug is `[a-z0-9_-]`, 1 to 32 characters.

Custom profiles are stored only in `servers.json`, so refreshing the official list never touches
them.

### 15.2 Model (`mhnet/native_config.hpp`, `mhnet/server_profile.hpp`)
- **`ServerProfile`:** `{id, name, host, transport (lan|direct|relay), pro_port, relay_port,
  port_offset, source (legacy_lan|official|custom)}`.
  - The host is an RFC 1123 name or a strict IPv4 literal. IPv6 literals are deferred.
  - `lan` profiles need a LAN-policy IPv4 literal and offset 0.
- **Official entries** use the PPSSPP rule for automatic configuration: `data_mode`
  `AemuPostoffice` means relay; anything else, or no data mode, means direct. Defaults are PRO
  27312, relay 27313, offset 10000.
  - Unknown members are ignored.
  - Hidden, invalid, duplicate or excess entries (more than 128) are skipped and counted.
  - A list with no usable entry is `invalid_server_list`, so it never replaces a good cache.
- **Custom entries** default to relay, 27312/27313 and offset 10000 (0 for lan). Every field can
  be overridden. `relay_udp` (ENet) is refused.
- **Selection precedence:**
  1. no store, or `lan`: the legacy profile, which is exactly today's behaviour;
  2. `custom:`: the store;
  3. `official:`: the cache, then the bundled list.

  An unresolvable selection or a broken store refuses the configuration, so MHNet falls back to
  pass-through. It never falls back silently to another server.
- **A custom `lan` profile** replaces the LAN server, with automatic local address and peers from
  PRO membership. It runs the unchanged LAN path.
- **Parsing.** The strict `mhnet.json` reader moved unchanged into `src/json_subset.hpp`. A
  lenient mode adds UTF-8, `\uXXXX` and general numbers for the PPSSPP list and the store.
  Limits: depth 8, 64 KiB for the store, 256 KiB for the list. Duplicate keys and malformed UTF-8
  are refused.
- **Persistence.** `save_profile_store` writes `servers.json.new`, runs `fsync`, then renames it
  over `servers.json`. It refuses to save a store that wouldn't parse back.

### 15.3 Immutability and gating
- The runtime reads `mhnet.json`, `servers.json` and the lists once, at the first
  `authenticatePlayer` (process lifetime, as before).
- Each session copies the whole `NativeConfig`, including `profile`, in
  `BackendOwner::start_pending`, so a selection can never change during a session. A test checks
  that a configuration-source change after load never reaches a later session.
- I8 will add a reload between sessions only.
- **Gating.** `session_supported(profile)` maps the profile through `transport_profile()` to the
  existing `validate_transport_profile`. Only `lan` passes.
  - Relay and direct internet profiles are accepted as configuration, but each session refuses
    them before any socket: `profiles_refused`, `create_failures`, a matchmaking failure to the
    game, and no PRO connection.
  - Phase 2 membership code is untouched.
- **Diagnostics.** The `config` event adds the profile source, transport, offset and list
  availability. Never the host or a MAC.

### 15.4 Backward compatibility (verified offline)
- Every schema 1 file parses exactly as before, and now also yields the legacy profile:
  `lan`, host = server, `pro_port` = `port`, offset 0.
- Error precedence is unchanged: schema 1 without `server` is still `missing_field`, whatever
  else is wrong.
- The only changed existing assertion: `"schema": 2` is now valid, so the unsupported-schema
  checks use 3 (and 0).
- Profile keys are refused in `mhnet.json` (`unknown_key`). Host names in `mhnet.json` are still
  refused (`invalid_address`).
- With no `servers.json` (every existing installation), sessions behave exactly as before. The
  whole existing host suite runs this way.

### 15.5 Tests
- **New** `mhnet.server_profile` (161 checks) covers:
  - host rules;
  - a PPSSPP list shaped like the live one (UTF-8, escapes, extra fields, hidden, duplicates,
    bad entries, more than 128 entries, malformed JSON and UTF-8, depth, size);
  - store parsing and defaults, plus about 40 refusal cases;
  - serialize, parse and save round trips, atomic replacement, refused saves leaving the file
    unchanged;
  - selection precedence (legacy, custom LAN, custom relay, official cache before bundled,
    unknown, schema 2 without a server);
  - transport gating.
- **`mhnet.native_config`:** schema 1 legacy profile and schema 2 cases.
- **`mhnet.native_owner`:** relay and direct refused before PRO with exactly one failure each;
  the LAN path unchanged; a configuration change after load is ignored.
- **Native host:** `servers.json` with a custom LAN profile joins through the LAN path; a relay
  profile is accepted but refused at session start with no PRO connection; a broken store means
  pass-through (`unknown_profile`); schema 2 without a server means pass-through (`no_profile`).
- Results are in §15.6.

### 15.6 Regression results
All runs are on the uncommitted I1 tree on top of `30d5e9d`, 2026-12-08:
- **Core CTest:** 33/33, including the new `server_profile`. `pdp_bridge_loopback` skips under
  `-j8` (port contention, as before) and passes serially.
- **Native host:** normal, ASan/UBSan and TSan each 2,392 checks (was 2,327). Local network probe
  51.
- **Hunter runtime:** 24.
- **Original-game harness,** all 8 scenarios: **365 PASS, 0 failures**, the same as Phase 2.
  Artifacts in `multiplayer/local/harness/20261208T042944Z-p1Z5Fk`.
- **iOS arm64 dylib:** compiles with `-Werror` (`build_ios.sh` into a scratch directory). No IPA
  was built or installed.
- No new compiler warnings in the changed files.

---

## 16. I2: relay packet codec (implemented, uncommitted, 2026-12-08)

The codec turns the §14 contract into pure byte handling. It has no sockets, server profiles,
game state, PRO membership or diagnostics. It was written from the documented layout in §14.2
and §14.3; no upstream source was copied, linked or consulted for this step (no new research).

### 16.1 Files
- `mhnet/include/mhnet/relay_codec.hpp`, `mhnet/src/relay_codec.cpp`: namespace `mhnet::relay`.
  The only MHNet include is `mhnet/types.hpp` (for `MacAddress`).
- `mhnet/tests/relay_codec_tests.cpp`: CTest suite `mhnet.relay_codec`.
- `mhnet/CMakeLists.txt`: the source and the suite are registered. The native and iOS build
  scripts glob `src/*.cpp`, so they compile the codec too, but nothing calls it yet.

### 16.2 Wire coverage (TCP mode)
| Record | Bytes | Encode | Decode |
|---|---|---|---|
| Init | 24: `i32 type`, `src_mac[6]+pad[2]`, `u16 sport`, `dst_mac[6]+pad[2]`, `u16 dport` | `encode_init` (types 0 to 3; destination zeroed for PDP and listen; pads zero) | `decode_init` (types 0 to 4, for a harness server model; pads ignored; negative or above 4 is `invalid_type`) |
| PDP frame | 14-byte header `mac+pad`, `u16 port`, `u32 size`, then payload 0 to 10,240 | `encode_pdp` (destination) | `PdpDecoder` (source) |
| PTP notice / ack | 10: `mac+pad`, `u16 port` | `encode_notice` | `decode_notice`, `NoticeDecoder` |
| PTP block | 4-byte `u32 size`, then 1 to 51,200 bytes | `encode_ptp_block`, `encode_ptp_stream` (splits long sends into maximum-size blocks) | `PtpDecoder` |

- All integers are composed byte by byte as little-endian; no struct `memcpy`, so host byte
  order and padding never matter.
- `pdp_unreliable` (4) is ENet-only: it decodes, but the TCP encoder returns `unsupported`.
- `offset_port` and `reverse_port` follow `offset_port_simple` and `reverse_port_simple`:
  port 0 stays 0, a sum that wraps to 0 becomes 65535, and the reverse is plain modular
  subtraction.

### 16.3 Error and bounds behaviour
- **Encoders** check sizes before reserving or writing. On refusal the output buffer is
  unchanged.
  - A PDP payload above 10,240 is refused (`too_large`). An empty datagram is legal.
  - A zero-size PTP block is refused (`empty_block`); `encode_ptp_stream` of zero bytes emits
    nothing.
- **Decoders** are incremental. `feed()` consumes at most one record and reports how much it
  used, so partial input, byte-at-a-time input and several frames in one buffer all work.
  There is no hidden queue.
  - The length is validated before any payload memory is reserved. A hostile `0xFFFFFFFF`
    length allocates nothing.
  - PDP above 10,240 and PTP above 51,200 return `too_large` and the decoder stays failed: every
    later call returns `failed` and consumes nothing. The caller then closes that relay session
    (§14.6 mapping, I4).
  - A zero-size PTP block is skipped and reported as `empty_block`, counted in `empty_blocks()`,
    and the stream continues (the §14.11 contract adjustment for 1.20.4 peers).
  - A zero-size PDP datagram is delivered as an empty frame.
- MHNet's own 8,192-byte PDP ceiling (`pdp_socket.cpp:15`) is not applied in the codec. That
  policy (discard frames of 8,193 to 10,240 with a count) belongs to the relay transport in I4.

### 16.4 Tests (`mhnet.relay_codec`, 8,293 checks)
- **Fixtures are hand-written byte arrays** from the documented layout, not encoder output: a
  PTP_CONNECT init (`02 00 00 00`, MAC, `00 00`, sport `31 75` for 30001, ...), a PDP init, a
  PDP frame to port 65535 with a 2-byte payload, a notice for port 513 (`01 02`, which exposes
  byte-order mistakes) and a 3-byte PTP block. Encoders must reproduce them exactly; decoders
  must parse them.
- Padding with non-zero bytes decodes to the same values; stray destination fields on PDP and
  listen inits never reach the wire.
- Boundaries: exactly 10,240 and 51,200 accepted, one more rejected; size fields checked as
  `00 28 00 00` and `00 C8 00 00`; a type in the high byte (`00 00 00 01`) is invalid.
- Streams: byte-at-a-time feeding, three consecutive PDP frames including an empty one,
  block / empty block / block for PTP, and a 51,300-byte send reassembled through arbitrary
  997-byte segments.
- Failure stickiness and no allocation on hostile lengths.
- Deterministic garbage: 200 random streams through every decoder in random chunk sizes; no
  decoder consumes more than given or holds more than the protocol maximum.
- Round trips are used only on top of the fixtures (the reassembly case), never on their own.

### 16.5 Regression results
On the uncommitted I1 plus I2 tree, on top of `30d5e9d`, 2026-12-08:
- **Core CTest:** 34/34, including `relay_codec`. `pdp_bridge_loopback` skips under `-j8` (port
  contention, as before) and passes serially.
- **Codec under ASan/UBSan** (`-Wall -Wextra -Wpedantic -Wconversion`): 8,293 checks, no findings
  and no warnings. The one ASan report seen during development was in the new garbage test's
  own buffer setup (fixed), not in the codec.
- **Native host:** normal, ASan/UBSan and TSan each 2,392 checks (unchanged; the codec is not
  wired in). Local network probe 51.
- **Hunter runtime:** 24.
- **Original-game harness,** all 8 scenarios: **365 PASS, 0 failures**, the same as Phase 2 and I1.
  Artifacts in `multiplayer/local/harness/20261208T044533Z-LM81l9`.
- **iOS arm64 dylib:** compiles with no warnings (`build_ios.sh` into a scratch directory). No
  IPA was built or installed.

### 16.6 Not done in I2 (by design)
- No relay socket, connection state machine, MAC routing or `PtpTransport` seam work (I4).
- No `SimPostoffice` harness model yet (I3). `decode_init` exists so that model can parse
  client inits without a second implementation.
- No ENet, DNS, IPv6 or UIKit.
- LAN behaviour and the Phase 2 membership owner are untouched.

---

## 17. I3: SimPostoffice in the original-game harness (implemented, uncommitted, 2026-12-09)

I3 builds the offline internet world that I4's relay transport will be tested in. It extends the
existing Unicorn harness (`native/mhnet/test/original/`); no new framework was created. Harness
details are in `HARNESS.md` ("I3: internet relay model").

### 17.1 What was added
| Piece | File | Basis |
|---|---|---|
| NAT, shared public IPv4, path failures, stalled receivers | `simnet.{hpp,cpp}` | Model; with no NAT the LAN behaviour is unchanged |
| PRO login source address (`seen`) and `relay_only` synthetic ids | `simnet.hpp`, `harness_main.mm` | §14.5 |
| `SimPostoffice`, the relay server in TCP mode | `simpostoffice.{hpp,cpp}` | §14.2-14.7 (reference server, I0 reading) |
| PPSSPP relay mode for the PSP model | `ppsspp_adhoc.cpp`, `World::relay` | `RelayTransport` (`AdhocTransportRelay.cpp`, local reference commit), read on the web for this step; `NetAdhocPtp_Connect` from the local reference |
| Protocol checks with hand-written byte fixtures | `relay_checks.{hpp,cpp}` | §14 tables, typed by hand |
| Scenarios and the `lan` / `internet` groups | `harness_main.mm`, `run_original_harness.sh` | |

SimPostoffice, the PSP relay client model and the fixtures each write their own bytes. None uses
MHNet's I2 codec, so I4's client (which will use I2) is checked against code it does not share.
One clearly labelled agreement group decodes SimPostoffice output with I2.

### 17.2 Coverage against the I3 requirements
| Requirement | Where | Result |
|---|---|---|
| Relay server per the I0 contract | relay_protocol | 45 checks |
| PDP delivery | relay_protocol (source overwrite, zero size, no broadcast, drops, oversize) | PASS. MHFU's QuestNet sends no PDP while connecting, so game traffic does not exercise it |
| PTP listen, connect, accept, data, close | relay_protocol; relay (5 quests of 3 original PSP QuestNets) | PASS |
| Refusal | relay_protocol: no listener → closed at 5.0 s with no record; unmatched accept closed at once | PASS |
| Multiple peers on one public IPv4 with distinct MACs | relay_protocol; relay (PSP1 and PSP2 behind 203.0.113.10) | PASS |
| NAT without inbound connections | relay (`nat_blocked` stays 0); relay_p2p_nat negative control (P2P quest does not connect, NAT blocks) | PASS |
| Fragmented delivery | 1-byte client writes, 5-byte server pieces; relay quest 1 at 64-byte and quest 2 at 7-byte pieces | PASS |
| Connection delays | 300 ms protocol check; relay quest 2 at 120 ms per hop | PASS |
| Five-second acceptance window | relay_protocol (closed at 5.000 s, open at 4.9 s); relay_window_master (no loss while the game is paused 7 s); relay_window_120 (closed at 5 s, the retry then connects) | PASS |
| Genuine transport failures | severed client path, relay crash for 3 s then restart, stalled receiver (queue overflow), oversize frames | PASS |
| PRO membership versus relay state | relay: after each relay closure or failure, PRO and the iOS edge roster still list the hunter; a PRO departure makes the strict relay drop the sessions and the roster follow PRO | PASS |
| Relay closure cannot remove a roster member | structural (SimPostoffice holds PRO read-only) and asserted after every relay event | PASS |
| Independent evidence | hand fixtures; three deliberate SimPostoffice mutations each caught | PASS |

### 17.3 Findings for I4
1. **Relay refusals look like retries to PPSSPP.** A connect closed without a record is started
   again on the game's next `PtpConnect` (`ptp_connect_postoffice`). PPSSPP does not report
   `CONNECTION_REFUSED` for it. MHNet's relay connect should not turn a server close into a
   permanent refusal while the peer is a PRO member.
2. **A stale notice can serve a retried connect.** With 1.20.4 semantics, the notice from the
   connect that expired is still queued. Because PPSSPP's retry reuses the socket's source port,
   the accept for that stale notice matches the retry (same tuple) and the pair bonds. MHNet's
   listener must accept notices in order, one at a time, and treat an immediate close of an
   accept as harmless.
3. **PPSSPP picks a random source port for `PtpOpen(sport 0)`.** Ports are part of the relay key.
   A fixed source port per peer would turn retries into duplicate-key replacements.
4. **MHFU listeners close after their accepts.** The listen session disappears once the game has
   its connections. Relay listeners must not be treated as long-lived.
5. **Relay loss below 15 s does not disable PPSSPP's relay.** The quest itself fails (the games
   mark peers 6), while PRO and hall membership stay.

### 17.4 Regression results (uncommitted tree on `30d5e9d`, 2026-12-09)
- **Harness `all`:** 13 processes, **463 PASS, 0 FAIL**. The 8 LAN scenarios give 365, unchanged
  per scenario (32, 32, 47, 60, 56, 56, 64, 18). Internet: relay_protocol 45, relay 43,
  relay_window_master 4, relay_window_120 4, relay_p2p_nat 2.
- **Determinism:** a repeat of the internet scenarios with the same executable gives
  byte-identical `events.txt`.
- **Core CTest** 34/34. **Native host** normal, ASan/UBSan and TSan 2,392 each; probe 51.
  **Hunter** 24. **iOS dylib** compiles with no warnings. No IPA was built.
- The standalone protocol checks also pass under ASan/UBSan.
- Records: `multiplayer/local/harness/i3-verification-20261209/` (logs, hashes, executable
  `local/harness/build-1DaZix/original_harness`).

### 17.5 Limits
- The iPad's real MHNet is not in the internet scenarios. It has no relay transport yet, and its
  LAN admission would reject `relay_only` ids (§14.0.3). Bringing it in is I4's exit criterion. (Done in I4, §18.)
- iOS peers are peer edges (MHNet contract model) and only their PRO roster is checked.
- SimPostoffice follows the I0 reading of the reference server. Three points are inferred:
  - held sessions are re-checked each tick;
  - duplicate replacement happens before accept matching;
  - zero-size PTP forwarding is unverified, though both behaviours are testable.
- The 1.20.4 client was not read. `relay_window_120` approximates it as master's client without
  the background accept queue.
- No real server, real PPSSPP, real network timing or ENet. Those are I6/I7 and I9.

### 17.6 Recovery checkpoints
Each checkpoint can be resumed without redoing earlier work:
1. **Protocol model only:** `run_original_harness.sh relay_protocol` (no game images used).
   Checks SimPostoffice and the NAT.
2. **Original game over the relay:** `run_original_harness.sh internet` runs the five internet
   scenarios.
3. **No LAN regression:** `run_original_harness.sh lan` must still give 365 PASS.
4. **Fast repeat without rebuilding:** set `MHNET_ORIGINAL_IOS_IMAGE`, `MHNET_ORIGINAL_PSP_RAM`,
   `MHNET_ORIGINAL_PSP_ELF` and `MHNET_ORIGINAL_ARTIFACTS`, then run
   `local/harness/build-1DaZix/original_harness <scenario>`. Compare `events.txt` hashes with
   `i3-verification-20261209/verification.txt`.
5. **I4 starting point:**
   - give the iPad's MHNet a relay I/O behind the §14.9 seam, using the I2 codec;
   - connect its TCP seam to SimNet with the iPad behind a NAT;
   - add the iPad to `relay` (and to `relay_window_*` as the listener), with
     `hall_matches_pro` back in force.

## 18. I4: relay transport in the MHNet runtime (implemented, uncommitted, 2026-12-09)

I4 gives MHNet a production TCP relay transport for `aemu_postoffice`, written from the §14
contract with the I2 codec, and runs the iPad's real MHNet runtime in the I3 internet world.
No upstream code was copied or linked. Harness details are in `HARNESS.md` ("I4").

### 18.1 Design
The relay is a third data-plane backend beside `PdpSocketIo` (UDP) and `PtpSocketIo` (TCP). Nothing
above the backend seam learned about the relay except identity and routing:

| Layer | Change | LAN path |
|---|---|---|
| `RelayIo` (`mhnet/relay_io.hpp/.cpp`, new, in `mhnet_pdp_socket`) | One TCP connection to the relay per PDP port, listener, connect and accept (§14.2). Implements the existing `SimulatedTransportIo` plus two interfaces extracted from the UDP/TCP backends | Not used |
| `PdpDatagramIo`, `PtpStreamIo` (`pdp_socket.hpp`, `ptp_socket.hpp`) | Interfaces extracted from `PdpSocketIo` and `PtpSocketIo` so `PdpBridge` and `PtpBridge` drive either backend. Sends carry the destination MAC; reads can carry a source MAC | Same calls, MAC ignored |
| `PeerRegistry` | `PeerIdentity::mac` for relay sessions: a PRO address is an opaque token (relay_only ids such as 225.0.0.0 or 0.1.0.0, or one public address shared by several members) | `PeerIdentity::ipv4`, unchanged |
| `PdpTransport`, `PtpTransport` | `incoming_from` / `complete_accept_from` resolve the peer by MAC (relay only); connects name the peer's MAC; the IPv4 entry points refuse in relay mode | Unchanged logic |
| `Session` | `SessionConfiguration::relay` (must match both transport profiles and equal offsets). Admission skips the IPv4 allowlist and IPv4 clash checks. PRO DISCONNECT with a shared token removes the most recently admitted remote with that token, the PPSSPP rule (`addFriend` prepends, `deleteFriendByIP` removes the first match); `shared_token_departures` counts them | Unchanged |
| `Adapter` | `BackendResult::route_by_mac`: the frozen-route check compares MACs only, since tokens may repeat | Unchanged |
| `BackendOwner` | A relay profile builds the server from the profile host and `pro_port`, takes peers from PRO (`peer_count` 0), creates `RelayIo` with the session's MAC, local address and `port_offset`, hands it to the ControlSocket as the data io and to both bridges, pumps it before the bridges each step, and retires it with the data plane | Unchanged |
| `server_profile.cpp` `session_supported` | Relay profiles start when the host is an IPv4 literal accepted by `lan_unicast_address` and both ports are set. Host names and public addresses wait for I5 | Unchanged |
| `transport_types.cpp` | The relay profile validates (`direct_ipv4` false, equal offsets). ENet, UPnP and NAT traversal stay refused | Unchanged |
| `mhnet_native.mm` | Change-only `relay` and `relay.data` diagnostic records: counts and the path state, never a MAC, address or port | Not emitted |

Ownership is unchanged. `RelayIo` never adds, removes or reorders members. It reads the roster
only to decide which listener notices to accept. A relay connection's end is a transport event:
- a PDP or listener connection re-opens by itself while it is bound, with backoff from 250 ms
  doubling to 8 s, reset after 30 s of stability;
- a bonded stream reports its end to `PtpTransport` like a TCP stream, so the Phase 2 contract
  applies unchanged (remote-closed while the peer is a PRO member);
- the loss of every relay connection is recorded as `relay` path `lost`, with losses and
  recoveries counted. It is a diagnostic classification only. It produces no roster change and
  no relay-specific hall or quest policy.

This replaces the §14.6 suggestion that relay loss should suppress per-stream remote-closed
ends. Per the I4 requirements, the existing lifecycle is reused and the game's own timers decide.

### 18.2 Wire behaviour and limits
| Point | Behaviour | Basis |
|---|---|---|
| Init records | Type 0 per bound PDP port, 1 per listener, 2 per connect (peer MAC, `dport` = PSP port + offset), 3 per accept (the notice's MAC and port) | §14.2, verified reference |
| Offset | Every relay port is the PSP port plus the profile's `port_offset` (`relay::offset_port`); received ports are reversed. Applied once, in `RelayIo` only | §14.5, verified |
| Source address | Every relay connection binds to the PRO socket's local address, so a strict server sees the same login address | §14.4, verified (strict default) |
| Port 0 | A stream bound to port 0 gets an unused pseudo-random port (never the 20000+ gameplay range), since ports are part of the relay key | §17.3 finding 3 |
| Accepts | Notices are taken in order, one acceptance at a time, only from current PRO members, into a backlog of 4 per listener. An acknowledgement naming another endpoint closes the accept (`accepts_mismatched`). An accept closed before its record is harmless | §17.3 finding 2, §14.7 |
| Connects | The acknowledgement must name the target MAC and relay port, otherwise `EPROTO`. A close before it maps to `ECONNREFUSED`, the same connect failure a LAN RST gives; the original game's own retry decides what follows | §14.6, §17.3 finding 1 |
| PDP payloads | Outbound above 8,192 bytes (MHNet's datagram ceiling) is refused with `EMSGSIZE`. Inbound frames of 8,193-10,240 bytes, legal on the wire, are read and discarded with a count; the session stays. Above 10,240 the session closes and re-opens | §14.3, MHNet limit |
| PTP blocks | Writes are framed in blocks of at most 51,200 bytes; an empty write is refused (never an empty block). Inbound empty blocks are skipped and counted; above 51,200 the stream fails with `EPROTO` | §14.3, §14.11 |
| Send while re-opening | `would_block`, as a full UDP buffer would be; a native one-shot send reports it and moves on | Phase 2 send contract |
| Byte-exact send fidelity | Has no relay equivalent: a candidate observation ends `inconclusive` | Diagnostic only |
| Bounds | 24 resources, per-binding output and input bounds, notices and backlog bounded; no blocking calls; owner thread only | |

### 18.3 Verification
**Unit tests** (`mhnet.relay_io`, 171 checks). The wire bytes are written out by hand from §14,
not produced by the codec under test. They cover:
- option validation;
- PDP: init bytes, outbound framing to two members, MAC attribution of two peers behind one
  address, reversed ports, oversize discard, a frame split across reads, protocol-error close and
  re-open with backoff, EOF and refused re-opens, path lost and recovered;
- native permit and gameplay policies;
- PTP listen: notices before membership is known, non-member refusal, serialised accepts, an
  acknowledgement with data in one read, mismatched and lost accepts, listener re-open;
- PTP connect: MAC requirement, distinct random source ports, mismatched and refused
  acknowledgements, EOF as pair close, 51,200-byte block splitting;
- Session plus `PdpBridge` over `RelayIo`: shared-token admission, inbound attribution by MAC,
  non-member rejection, broadcast expansion to one frame per member, shared-token PRO departure,
  and a relay connection loss that leaves the roster untouched;
- the LAN path keeps IPv4 identity and refuses mismatched relay configurations.

`server_profile` now checks relay gating: valid profile, refused without a host, with a host name,
with a public address, or with a zero port; accepted with a LAN IPv4 literal. `native_owner`
checks that a relay profile with a LAN IPv4 host starts a session (PRO at the profile host, two
members sharing one PRO address both listed) and that the LAN profile still never admits both.

**Original-game harness.** The iPad (hunter 0) runs its whole MHNet runtime with a relay server
profile (`servers.json`, custom relay at 172.16.0.1, offset 10000). Its TCP seam reaches
SimPostoffice from behind a NAT. The PSPs run original QuestNet over the PPSSPP relay model. The
relay sits on a private routed address because I4 keeps the LAN address policy (I5 brings public
addresses). Four scenarios:

| Scenario | Hunters | What it covers | Assertions |
|---|---|---|---|
| relay_mhnet_two | iPad, PSP1 on different NATs | three quests, return orders PSP-first, iPad-first, PSP-first | 57 |
| relay_mhnet_three | iPad, PSP1 and PSP2 behind one NAT, no relay_only (PRO announces one address for both) | shared-token admission and routing; two quests; genuine departure of the later-admitted PSP and its rejoin; the earlier-admitted case as a documented limitation | 60 |
| relay_mhnet | iPad and PSP1 share one public IPv4; PSP2, PSP3 on others; relay_only ids; 64-byte server writes | five quests: return order PSP3, iPad, PSP1, PSP2; 120 ms per hop plus 7-byte writes; a severed PSP path; a 3 s relay outage and restart; a genuine PRO departure mid-quest and rejoin | 177 |
| relay_mhnet_window | iPad, PSP1 | the iPad listens while its game is paused 7 s; MHNet accepts within the server's 5 s limit | 25 |

In every MHNet scenario:
- the original 6704 roster from the iPad's original producer crosses the relay as a PDP frame,
  and the server names the iPad's MAC as source;
- every hunter's original quest connects;
- the iPad hall roster equals PRO membership after every quest exit, path failure and relay
  outage (`hall_matches_pro` is back in force);
- no inbound connection to any NATed client is needed;
- the iPad's relay transport sees no protocol violation, mismatched acknowledgement or uncertain
  close.

### 18.4 Verified versus inferred
Verified reference behaviour (§14, read in I0, or PPSSPP source):
- the wire records, offsets, init types, strict source check, no broadcast fan-out and pair
  close;
- the random source port for `PtpOpen(0)` and serialised notice handling (PPSSPP relay client);
- the shared-token DISCONNECT rule (`addFriend` and `deleteFriendByIP`).

Inferred SimPostoffice behaviour, which no production decision depends on:
- a strict server holds a new session until its 100 ms PRO snapshot lists the MAC. The harness
  waits 12 frames before checking the iPad's PDP sessions. `RelayIo` has no timing assumption
  about it: held output is simply buffered;
- held sessions re-checked per tick, duplicate replacement before accept matching, zero-size
  forwarding (§17.5).

### 18.5 Observations (not changed, for review)
1. **Total relay outage, iPad's view.** During the 3 s outage in `relay_mhnet` the PSPs' games
   marked every peer 6, while the iPad's game kept counting them as connected (3). The Phase 2
   contract does not report a PRO member's stream end to the game, and no PSP vector could reach
   the iPad. A LAN access-point outage under Phase 2 behaves the same way, so this is not
   relay-specific. No relay policy was added. It needs a decision if it matters physically.
2. **Inbound PDP from game traffic.** The iPad received no PDP frame in the harness (`pdp_in` 0).
   MHFU's QuestNet sends none while connecting, and PSP LobbyNet is not executed. Inbound relay
   PDP is covered by the unit tests only.
3. **Shared tokens without relay_only.** When the earlier-admitted member of a shared address
   leaves, the address cannot say who left; MHNet removes the later one, exactly as PPSSPP does.
   With relay_only ids (the reference server's default) every token is unique and this does not
   arise.

### 18.6 Regression results (uncommitted tree on `30d5e9d`, 2026-12-09)
- **Harness `all`:** 17 processes, **782 PASS, 0 FAIL**. LAN 365, unchanged per scenario (32, 32,
  47, 60, 56, 56, 64, 18). I3 internet 98, unchanged (45, 43, 4, 4, 2), with `events.txt`
  byte-identical to the I3 record. I4: relay_mhnet_two 57, relay_mhnet_three 60, relay_mhnet 177,
  relay_mhnet_window 25 (319).
- **Determinism:** a repeat of the four I4 scenarios with the same executable gives
  byte-identical `events.txt`.
- **Core CTest** 35/35 in the normal, ASan/UBSan and TSan builds (new `relay_io` 171 checks;
  `server_profile` and `native_owner` extended).
- **Native host** normal, ASan/UBSan and TSan 2,392 each; probe 51. **Hunter** 24 (normal and
  ASan). **iOS dylib** compiles with no warnings. No IPA was built.
- Records: `multiplayer/local/harness/i4-verification-20261209/` (logs, hashes, retained
  executable `local/harness/build-E9H05h/original_harness`).

### 18.7 Limits
- Relay profiles need an IPv4-literal host under the LAN address policy. DNS, public addresses
  and IPv6/NAT64 are I5.
- No real server, real PPSSPP, real network timing or physical device (I6, I7). No ENet.
- The iPad is the only MHNet runtime in a process. Other iOS hunters cannot join internet
  scenarios (the peer edge has no relay transport).
- Hall (LobbyNet) traffic of the PSPs is still not executed.

### 18.8 Recovery checkpoints
1. **Relay backend alone:** `ctest -R relay_io` in the core build (no harness, no images).
2. **Profile gating:** `ctest -R server_profile`.
3. **The iPad over the relay:** `run_original_harness.sh relay_mhnet_two` (fastest), then
   `relay_mhnet_three`, `relay_mhnet`, `relay_mhnet_window`.
4. **No regression:** `run_original_harness.sh lan` must give 365 PASS, and
   `run_original_harness.sh internet` the I3 98 plus the I4 scenarios.
5. **Fast repeat:** the four `MHNET_ORIGINAL_*` variables plus the retained executable named in
   `local/harness/i4-verification-20261209/verification.txt`.
6. **Source snapshots:** `local/i4-checkpoints/` holds the full working-tree patch, the untracked
   files and their hashes at each checkpoint.
7. **I5 starting point:** owner-thread DNS for profile hosts, `InternetPolicy` for public
   relay/PRO addresses, then IPv6/NAT64 PRO connect.

## 19. I5: host names and the internet address policy (implemented, uncommitted, 2026-12-09)

I5 lets a relay profile name its server and use a public address. The LAN address rules stay
where they were. In their place for relay profiles is a transport-specific address policy, plus
owner-side name resolution that never blocks the game. No upstream code was copied or linked.

### 19.1 Address policies by transport
| Profile | Policy | Server | Local address | Peers |
|---|---|---|---|---|
| LAN (legacy or custom) | `LanPolicy`, unchanged | LAN-unicast IPv4 literal | explicit, or chosen by route then longest prefix (unchanged) | IPv4 identity, LAN-unicast, optional allowlist (unchanged) |
| Relay | `InternetPolicy` (new, `mhnet/internet_policy.hpp`) | host name, or an IPv4 literal that is private or public (CGNAT 100.64/10 included) | always automatic: the OS route toward the server when it is an active interface, otherwise the single active interface; ambiguity fails (`endpoint_conflict`), nothing is guessed | none: admitted by PRO membership, addressed by MAC (I4) |
| Direct (internet P2P) | none | refused at session start, as before | | |

Details:
- Refused for relay servers and local addresses: unspecified, loopback, link-local, multicast,
  broadcast and reserved addresses.
- `SessionConfiguration::internet` is required with `relay` and is exclusive with `lan`. Session
  and ControlSocket check that the server and local identity match it.
- ControlSocket binds to the policy's local address on an active interface, re-checks it at every
  start, and verifies the peer is the exact resolved server, as LAN does.
- The `mhnet.json` LAN block (explicit `local`, the peer allowlist) belongs to the LAN profile and
  is ignored by relay sessions.
- `session_supported`: a relay profile is supported when both ports are set and its host is a
  valid host name or an `internet_server_address` literal. Direct profiles stay refused. Nothing
  is ever substituted for another transport.
- Existing LAN configurations need no migration. Their path is byte-for-byte the same, and a
  public server under the LAN profile is still refused.

### 19.2 Resolution
Interface (`mhnet/host_resolver.hpp`), POSIX implementation (`src/host_resolver.cpp`):
- `getaddrinfo(AF_INET, SOCK_STREAM)` runs on a detached worker per lookup. Nothing blocks:
  `start` returns a ticket, and `poll` and `cancel` take one lock.
- The worker and the resolver share their state, so an abandoned lookup can finish safely after
  its ticket is gone.
- At most 4 lookups run at once, abandoned ones included. Beyond that `start` refuses.
- Results:
  - resolved: the first IPv4 address in resolver order, plus the count;
  - failed / `not_found`: no such name, or no IPv4 address;
  - failed / `transport_failure`: a temporary or other failure.
  The EAI code is kept as a diagnostic number.

Owner (`BackendOwner::resolve_pending`), for a relay profile whose host is not an IPv4 literal:
- The lookup starts when the join reaches the front of the queue, before any configuration
  check that opens a resource. It is polled once per owner step. The join stays *pending*: no
  descriptor, no Session.
- Withdrawal works as before, and each path abandons the lookup:
  - a leave for that generation (`closed`);
  - a newer join while the old one is no longer wanted;
  - the adapter's attempt deadline;
  - shutdown (`failed`).
  A late result is never used, because the ticket is forgotten and the next join starts its own
  lookup.
- The owner's own budget is `OwnerOptions::resolve_timeout_ms` (default 10 s, 1-60 s). It sits
  below the game's 15 s connect deadline.
- Outcomes:
  - success: the first IPv4 result must pass `internet_server_address`. PRO is
    `{address, pro_port}` and the relay is `{address, relay_port}`, one address for both, as in
    PPSSPP;
  - failure: the join fails, with `StartOperation::resolve` and the status (`not_found`,
    `transport_failure`, `timeout`, `resource_exhausted`, or `invalid_endpoint` for a refused
    address).
  No second address, no other server and no other transport is tried.
- **Address changes.** Every session start resolves again; nothing is cached. During a session,
  PRO and every relay connection use that session's address. A relay re-open after a loss reuses
  it, and an address change is picked up by the next session.
- A change of local interface mid-session ends the PRO connection through the existing control
  loss path. Membership stays PRO's (Phase 2) and nothing relay-specific is added.
- Literal relay hosts and LAN profiles never touch the resolver.

### 19.3 Diagnostics and native plumbing
- `OwnerStats` gains `resolve_started`, `resolved`, `failed`, `refused`, `timeouts`,
  `cancelled` and `unavailable`, plus the last lookup's duration, IPv4 count and resolver code.
- The native layer emits a change-only `resolve` record: family 4 (only IPv4 is requested) and
  those counts. It never contains the name or an address; the host test checks the log for both.
- The local-network permission probe now runs for LAN profiles only. It probes the LAN server,
  which is meaningless for a relay session. Its LAN behaviour is unchanged.
- The test seam `MHNetNativeTestEnvironment::resolver` supplies a resolver; production uses the
  POSIX one.

### 19.4 Verification
| Area | Tests |
|---|---|
| Policy | `mhnet.internet_policy` (new): address classes; validation; the LAN policy still refuses public addresses; Session configuration (relay needs the internet policy, never both, endpoints must match); members behind one public address and a public-address member admitted by MAC, with a shared-address departure removing exactly one |
| Local address and ControlSocket | `mhnet.control_socket_lan` (extended): route first, sole interface, Wi-Fi plus cellular without a route is `endpoint_conflict`, link-local, down or truncated listings refused; internet ControlSocket binds and connects to the exact endpoints, refuses peer mismatch, other sources, refused server classes and both policies at once, and re-checks the interface at start; the LAN policy still refuses a public server |
| Resolver | `mhnet.host_resolver` (new, offline): `localhost` and a numeric name resolve on workers; consumed-once tickets; cancel; refusals for empty and oversize names; capacity freed after completion |
| Owner | `mhnet.native_owner` (extended): lookup before any socket and polled without restart; PRO at the resolved public address; two members sharing a public address both listed; per-session re-resolution following an address change; `not_found` and temporary failures; refused resolved addresses (loopback, unspecified, link-local, multicast); timeout; cancellation with the late result ignored and a fresh lookup for the next join; shutdown during a lookup; resolver capacity; public literal without a lookup; the LAN `local` ignored for relay; local-address conflict and route choice; no usable interface; LAN profile with a public server still refused without a lookup |
| Profiles | `mhnet.server_profile` (extended): host names, public and CGNAT literals supported; loopback, unspecified, link-local, multicast, broadcast, reserved and malformed hosts refused; the official relay entry is now supported |
| Native host | `native_host_test` (extended): a custom relay profile with a host name connects PRO to the resolved address on the owner thread (no resolver call on the game thread); an unresolvable name fails without a connection; a direct profile is refused; the suite log carries `resolve family=4` and neither the name nor the address |
| Harness | relay_mhnet, relay_mhnet_three and relay_mhnet_window now use the I3 **public** relay address 192.0.2.1; relay_mhnet_two keeps the private address 172.16.0.1 (self-hosted relay); new **relay_mhnet_dns**: the profile names `relay.harness.test`, the harness resolver answers after 500 ms of harness time, the game keeps running frames, one lookup off the game thread, PRO and relay at the resolved address, two quests with both return orders, no second lookup within the session |

### 19.5 Behaviour carried forward unchanged
- **Total relay outage (§18.5, observation 1):** during an outage the iPad's game keeps counting
  peers while the PSPs drop them. This follows the Phase 2 stream contract and matches a LAN
  outage. I5 adds no roster policy; it remains documented for a decision.
- **Inbound relay PDP from original game traffic (§18.5, observation 2)** is still exercised only
  by unit tests. It is now a mandatory I6 acceptance criterion (roadmap).

### 19.6 Limits
- **IPv6 stays deferred.** Only A records are requested and the PRO and relay sockets are
  AF_INET. On an IPv6-only network without CLAT (NAT64 without 464XLAT), a relay host name fails
  with `not_found`, and a literal fails to connect.
- That case is not needed for supported relay connectivity. Mainstream Wi-Fi is dual-stack, and
  iOS cellular IPv6-only networks provide CLAT, under which AF_INET connects work.
- Revisit if I7 shows otherwise. The resolver interface and `InternetPolicy` are the places to
  add AF_INET6.
- No real DNS server, public server, real network or device was used (I6, I7). The POSIX
  resolver test is limited to names answered without the network.
- A lookup that hangs inside `getaddrinfo` keeps its worker until the OS gives up. The join has
  already failed by then. A fifth concurrent hang refuses new lookups until one ends.
- Direct internet P2P remains unimplemented and refused.

### 19.7 Regression results (uncommitted tree on `30d5e9d`, 2026-12-09)
- **Harness `all`:** 18 processes, **827 PASS, 0 FAIL**.
  - LAN 365, unchanged per scenario.
  - I3 internet 98, with `events.txt` byte-identical to the I3 record.
  - I4 scenarios 319, unchanged. `events.txt` is byte-identical to the I4 record even for the
    three scenarios now at the public relay address, because the event log carries no server
    address.
  - New relay_mhnet_dns 45.
- **Determinism:** a repeat of the five MHNet relay scenarios with the same executable gives
  byte-identical `events.txt`.
- **Core CTest** 37/37 in the normal, ASan/UBSan and TSan builds (new `internet_policy` and
  `host_resolver`; `native_owner`, `control_socket_lan`, `server_profile` and `relay_io`
  extended).
- **Native host** normal, ASan/UBSan and TSan 2,402 each; probe 51. **Hunter** 24 (normal and
  ASan). **iOS dylib** compiles with no warnings. No IPA was built.
- The first TSan host run exposed a test-only race: owner statistics were read before the owner
  thread had published them. The tests now wait for publication; production was not changed.
- Records: `multiplayer/local/harness/i5-verification-20261209/` (retained executable
  `local/harness/build-7ElHSA/original_harness`).

### 19.8 Recovery checkpoints
1. **Policy and resolver alone:** `ctest -R "internet_policy|host_resolver|control_socket_lan"`.
2. **Owner resolution:** `ctest -R native_owner` (`host_name_resolution`, `internet_local_address`).
3. **The iPad by name:** `run_original_harness.sh relay_mhnet_dns`, then `internet`.
4. **No regression:** `run_original_harness.sh lan` must give 365 PASS.
5. **Source snapshots:** `local/i5-checkpoints/`. **Records:** `local/harness/i5-verification-20261209/`.
6. **I6 starting point:** a real `aemu_postoffice` and desktop PPSSPP on loopback (needs approval
   for any download). Acceptance must include inbound relay PDP produced by original game traffic.


## 20. I6 — real relay interoperability preparation (current baseline6f43d39)

I0–I5 and Phase2 are committed; earlier “uncommitted” labels are historical. I6 has started
preparation, **not passed interoperability**. No old checkpoint operations or historical suites
were repeated. The root `AGENTS.md` referenced by the handoff is absent; the existing standing
instructions are `multiplayer/docs/AGENTS.md`.

With explicit fetch/build approval, the exact server target5605688fa5b5c8d44934b726a01e0a4cb938bb50
was acquired under `local/i6/aemu_postoffice/`. Its unmodified `server_cpp/build_linux.sh`
(including its config/game-database checks) completed with installed tools and bundled libraries;
no dependency installation. GPL-3.0-only server code remains an isolated executable, with its
license retained; none is copied or linked into MHNet. Installed desktop PPSSPP is1.20.4.

A separate `local/i6/server-loopback/` runtime holds the binary, game database, license and config:
IPv4 loopback127.0.0.1, PRO37312, relay TCP37313, HTTP38888, strict mode enabled, ENet disabled.
No service/game was launched in preparation. Exact binary hash, source revision and build log:
`local/i6/preparation.json` (raw artifacts remain ignored).

Next: explicitly authorized local execution, with an isolated PPSSPP profile and no changes to
existing sessions. Reuse the native host hooks, production RelayIo/Session and original-game
harness. The current harness's network seams are SimNet; those successes cannot establish real
server interoperability. A loopback test must not loosen production InternetPolicy's loopback
rejection. Keep any endpoint adaptation within the test seam and identify it in the report.

Required evidence remains: real PPSSPP PDP/PTP in both directions, and **inbound relay PDP
produced by original game traffic reaching MHNet and an identified original native receiver**.
Raw relay-byte injection or queue acceptance alone does not satisfy that criterion. Record
modeled/stubbed endpoints separately from actual game execution. No production change, IPA,
commit, push, public-server connection or device experiment is part of this preparation.


### 20.1 Authorized local execution: server bind failure; I6 blocked

Local server/isolated PPSSPP execution was explicitly authorized. Before any PPSSPP launch or
client connection, the unmodified pinned server exposed two startup issues:

- Its macOS `dirname(exe_path); chdir(exe_path)` sequence failed to select its configuration
  directory. Supplying the explicit working directory allowed startup without a source edit.
- `server_cpp/native_socket_linux.cpp:103` checks `inet_pton(AF_INET6, ...) == -1` instead of
  requiring success1. For IPv4 text127.0.0.1 it returns0, so the zero-initialized IPv6 address
  is bound. `lsof` verified wildcard TCP27312/27313 despite the config specifying loopback;
  HTTP38888 correctly bound127.0.0.1. No client was connected, no PPSSPP/game launched, and
  no PDP/PTP interoperability is claimed. This is an upstream listener/address parsing issue,
  not an observed MHNet relay protocol defect.

Experiment stopped before client launch. Server PID8751 remained live at inspection: normal
SIGTERM was rejected with EPERM; escalation was rejected because sandbox approvals are disabled.
**Operator cleanup required:** `kill -TERM 8751`, then verify its listeners are gone with
`lsof -nP -a -p 8751 -iTCP -sTCP:LISTEN`. No further live run before cleanup is confirmed.
Evidence is retained under `local/i6/live-ittc1olj/` (process metadata, config and both startup
logs). No production or reference source changes were made. A next-run candidate is the explicit
IPv4-mapped IPv6 loopback address `::ffff:127.0.0.1`, which follows the existing successful IPv6
parse path; it must be verified by actual listener inspection before PPSSPP connects.


### 20.2 Listener correction verified (local reference build only)

The operator reported manual cleanup; subsequent `lsof` still found old PID8751 listening on
wildcard27312/27313. No PPSSPP launch or connection was made to that server. Stronger operator
cleanup (`kill -KILL 8751`, then confirm no listeners) was requested; it remains the resume gate.

Corrected local reference implementation requires `inet_pton(...) != 1` on both parser checks
in `native_tcp_listen`. Invalid text is rejected, IPv4 text selects AF_INET, and IPv6 stays
AF_INET6. Only the socket object was rebuilt, then linked with the existing reference objects.
Pinned checkout is unchanged; patch, GPL license, original/patched hashes and binary hash are
under `local/i6/bind-fix/`. No MHNet production or wire-protocol behavior changed.

Verification: a bind-only probe checked actual kernel addresses for127.0.0.1, mapped loopback
and::1, plus invalid-address rejection. Its listen call was explicitly stubbed; this is not the
real-listener result. A separate full corrected-server run (PID9334) then produced actual IPv4
listeners127.0.0.1:37312,127.0.0.1:37313 and127.0.0.1:38889, verified with `lsof`. No wildcard
listeners were present for that process. Its owned PTY accepted Ctrl+C; process exited and
listener absence was checked. The corrected-server listener test therefore PASSes independently
of the earlier probe's sandbox EPERM. No claim of PDP/PTP or original-game reception yet.

Resume after old-server cleanup: run this corrected binary in an isolated working directory
using PPSSPP-compatible PRO/relay ports27312/27313 and verify all actual listeners again before
PPSSPP launch. Preserve original binary and failed startup evidence. I6 acceptance remains open.


### 20.3 Bind gate closed; isolated PPSSPP launch attempted

Old PID8751 and standard-port listeners were confirmed absent before startup. Corrected server
PID9659 then started from `local/i6/interop-pgnpd8me/` on the PPSSPP standard PRO/relay ports.
`lsof` verified **IPv4 127.0.0.1 only** on27312,27313 and HTTP38888 before any PPSSPP launch.
The actual listener proof is retained in that directory. This supersedes the cleanup blocker
above. The local reference parsing issue is resolved; MHNet production is unchanged.

Reused ModKit Lane31 with its root under `local/i6/lanes/`: cloned game/save/profile, original
MAC retained for save compatibility, existing profile untouched. Network configuration targets
127.0.0.1, relay Auto with localhost in the relay list, offset10000, embedded PRO server off,
UPnP off, cheats/plugins off. No public game server is configured.

Launch attempts: installed unmodified PPSSPP1.20.4 via ModKit AppEmulator returned LaunchServices
-10827; a direct LocalEmulator attempt produced no listener. A captured direct invocation exited
by SIGABRT(-6), as did a software-renderer attempt. The log reports unavailable Metal/Vulkan;
that message alone does not establish the abort's root cause. No game reached a verified running
state, no debugger was attached, no PDP/PTP traffic is claimed. Evidence: local/i6/ppsspp-*
launch logs/results. The operator has been given the isolated Terminal launch command; the
corrected reference server remains running while awaiting that result. No production changes,
dependencies, IPA, public-server experiment, commit or push.


## 21. I6 — public TCP relay manual-verification preparation

**Current baseline6f43d39; I0–I5 completed/committed.** The local reference-server experiment is
abandoned. Do not launch/control its processes or troubleshoot it further. All gameplay testing
is permanently manual; no tests, builds or networking experiments were executed in this increment.

### 21.1 Readiness review and scope

Existing I4/I5 production paths already support named/public IPv4 relay servers, asynchronous
DNS, route-selected source binding shared by PRO/relay sockets, MAC-routed PDP/PTP with the
profile's offset, strict decoding/identity checks, reconnect backoff and Phase2 PRO membership.
Server selection is loaded from `servers.json` beside `mhnet.json`; a custom profile needs no
list refresh, UIKit or application UI modification. No evidence establishes another production
transport correction, so no codec, membership, policy, timers or LAN behavior were changed.
The local reference socket parser problem is not an MHNet internet-protocol finding.

Passive diagnostic preparation uses runtime **i6-public-relay-diagnostic-1** (hunter evidence
version/its existing test expectation aligned). The only data-path additions are observational
TCP byte counters in RelayIo. Transport counters increment independently of log availability.
New `quest.gameplay` exposes existing gameplay PDP submission, rejection and inbound queue
counters separately from the shared native UDP-delivery count. New native monitor records use existing snapshot/rate-limit machinery and do not block gameplay.

| Evidence stage | Records / interpretation |
|---|---|
| Selection | Existing `config` status/profile source/transport/offset; compare with operator's saved profile (no names/addresses logged) |
| DNS | Existing `resolve`: outcomes, duration, AF_INET result count and resolver code; no per-packet lookup |
| PRO connection | New `server.connection`: generation, socket phase/status/errno, opens, actual sent/received bytes and closes |
| PRO membership | Existing `owner`, `owner.joins`, `adapter`, Phase2 `game.delete` and `lobby.presence`; roster publication counts are not unique join counts |
| Relay transport | Existing `relay`/`relay.data`; new `relay.links` separates opens, completed TCP connections, failures/timeouts, connect/accept bonds and live links |
| Relay bytes | New `relay.io`: actual TCP syscall TX/RX bytes (including init/ack/framing), queued PTP blocks/bytes, decoded PTP bytes, empty blocks, protocol errors, last errno |
| Native delivery | Existing `lobby.receive`/owner rejection counts, `quest.gameplay` and `quest.stream` input/output plus game-side observations |
| Disconnection | Existing `owner.closes`, `quest.stream.end`, relay loss/recovery and new connection close/error fields |

`pdp_out` and `ptp_queued_*` measure acceptance into relay output queues, not individual socket
writes or remote delivery. TCP bytes prove successful local syscalls, not remote consumption.
`pdp_in`/`ptp_decoded_bytes` show relay decoding, not native delivery or application. Native
receive counters and actual game observations must corroborate the required original-game
inbound PDP path. Counts include control traffic and cannot uniquely identify packet subtypes.
Fields are count/status-only; no new raw payload/identity logging or retention limits.
Relay counters describe the current/last backend, keyed with the owner's relay session count;
PRO socket counters follow the published ControlSocket lifetime. Do not sum repeated snapshots.

### 21.2 Prepared configuration (no automatic connection)

Files: `multiplayer/local/i6/public-relay/servers.json` and `PPSSPP_SETTINGS.md`.
The concrete example uses **socom.cc**, already cited as a public PPSSPP hostname in §2.
No DNS lookup, service availability, current server policy or public connection was tested here.
If the operator chooses another existing TCP AemuPostoffice server, replace the host on both
clients; do not use an arbitrary PRO-only server or PPSSPP's built-in PRO server.

On iOS, manually back up the configuration. Keep existing `Documents/MHNetConfig/mhnet.json`,
`mhnet-mac`, saves and diagnostic options. Require `lobby_udp`=`bidirectional` and `questnet`=true
in that existing mhnet.json. Merge the prepared custom profile into an existing servers.json
rather than dropping other profiles; select `custom:public-relay`. Defaults are made explicit:
PRO27312, relay27313, offset10000, TCP (`transport`=`relay`). Do not put a hostname in the legacy
schema1 `server` field or change its LAN address: the profile store supplies the public host.
The LAN JSON/selection remains available by selecting `lan` again. Never overwrite mhnet-mac.

All participants must use the exact same host, relay TCP mode and offset10000, compatible game
region/content, and Online Gathering Hall1/MHP2Q000. Native Play with Friends mapping remains
24000→MHP2Q000. Restart native MHFU manually after changing files: the selection loads once per
process. PPSSPP relay UI must be Always on, or Auto with a relay-capable server entry; disable
its built-in PRO server and UPnP. If the installed version offers relay UDP/ENet, leave it off.
Do not guess numeric relay-mode settings. Preserve distinct per-installation MACs and saves.

### 21.3 Manual operator protocol

Only the user performs these steps, at ordinary playing pace; no timer/deadline or debugger:

1. After a separately authorized IPA build/install, confirm the native log's runtime label and
   config success. Start passive PPSSPP console logging manually, then open both games normally.
2. Manually enter the same online hall. Verify both hunters, names/appearance and movement.
   In native logs check DNS/PRO membership, relay connection and inbound PDP/native deliveries.
3. Post a quest on native; inspect/accept it on PPSSPP. Compare member lists and wait normally
   to confirm sustained membership. Observe whether each side sees status/readiness changes.
4. Ready both hunters and depart manually. Confirm both reach the area, movement and ordinary
   gameplay synchronize. This exercises real PTP bonding plus original-game gameplay PDP;
   relay decoding alone is insufficient evidence of native delivery/application.
5. Return from the quest and compare hall rosters. Where practical exercise the other return
   order and a second quest. Record exactly which roles/orders were tried. If a step fails,
   note the visible error and last successful action; do not adjust settings mid-session.
6. Exit both games normally to retain final counters. Retrieve full native and PPSSPP logs,
   the configuration used (keep identity files private), observed actions/errors, platform
   versions/region and approximate session times. No need to synchronize clocks: event order
   and relative intervals can correlate the logs.

Manual PPSSPP console command (macOS; only the user runs it, after closing their existing game
normally; uses the existing user profile and opens the ordinary menu, without automatic input).
In PPSSPP Developer Tools / Logging Channels, manually enable SCENET at Debug for networking
evidence; leave CPU/kernel/graphics tracing off to avoid high-frequency per-frame logs. The
command deliberately does not enable global debug logging:

```sh
MHNET_LOG_DIR=$(mktemp -d /Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/i6/public-relay/session-XXXXXX)
/Applications/PPSSPPSDL.app/Contents/MacOS/PPSSPPSDL --log="$MHNET_LOG_DIR/ppsspp.log"
```

Native logs are in the installed app's `Documents/MHNetDiagnostics/`, files `mhnet-native-*.log`.
Manually export through app document sharing/the existing device-container retrieval procedure;
keep full files and store a copy under local/i6/public-relay. Do not rely on optional hunter or
fidelity writers: existing continuous text logging provides these counters even if they fail.
No cap, rotation, pruning, overwrite or deletion is introduced.

### 21.4 Remaining blockers / verification status

- **New diagnostics are source-reviewed only: not compiled or tested**, per explicit instruction.
  The827-assertion baseline is historical evidence for I0–I5, not verification of these edits.
- IPA build, signing/install and physical/public-relay tests are not performed or authorized in
  this increment. Existing installed Phase2 IPA alone does not establish I1–I5 relay inclusion.
- Real PPSSPP PDP/PTP interop and original-game inbound relay PDP reaching the native receiver
  remain unverified; manual evidence must establish them. Public service/strict-mode policy,
  latency and acceptance-window timing are also unverified.
- IPv4 only; IPv6-only/NAT64 without usable AF_INET/CLAT remains unsupported. DNS uses the first
  IPv4 result with no fallback, direct internet P2P and ENet remain deferred.
- Full relay outage retains PRO members under Phase2; original-game responsiveness can differ
  until its timers expire. No new membership/timeout policy masks that documented limitation.
- No UIKit selector, new testing framework, server experiment or historical regression rerun.

The implementation is prepared for a separately authorized packaging/verification step; it is
not a new build PASS or physical acceptance. Manual-only policy is permanent.


### 21.5 Authorized iPad packaging

ARM64 iOS12 dylib compilation with -Wall/-Wextra/-Werror PASS. First compilation identified a
new diagnostic reference to nonexistent ControlSocketView::uncertain_closes; corrected to
phase==closure_uncertain (state0/1, not a counter), then compilation passed. No networking
behavior changed. No tests or gameplay executed. Historical source-only status in §21.4 is
superseded only for compilation/packaging, not test or physical verification.

Unique IPA and full SHA256/size/provenance: `local/i6/public-relay/ipad-r1/delivery-report.json`.
Verified accepted Phase2 iPad base hash, unchanged executable/plist/all old members except the
new dylib, ARM64 compatibility/load reference and final archive CRC. Added app resource
MHNetConfig/servers.json; it must still be installed/merged manually into Documents because
the runtime uses Documents, not that bundle resource. See INSTALL_AND_PLAY.md beside the IPA.
Existing saves/config identities untouched; compatible signing and in-place installation needed.
No signing, install, launch, tests, public experiment, commit or push performed.

## I6 r3 manual public-relay acceptance (2026-12-10)

Operator reports successful quest gameplay, completion, rewards and return to the Gathering
Hall on socom.cc, Hall06. Scoped manual PASS for the exercised iPad/PPSSPP session; other
servers, larger parties, reversed host roles and full reward fidelity are not established.
Native evidence: ~/Downloads/mhnet-native-20261210T213321Z-42794.log (2911 lines), runtime
`i6-public-relay-diagnostic-3`. Operator reports working mapping `24005 -> MHP2Q005`.
**Configuration discrepancy:** line7 logs `hall=24000 room=5`, not24005. Both observations
are preserved; the exact operator configuration file has not been independently inspected.

Generation4 ran approximately197.7 seconds from update0 to matchEnd. Final relay counters:
2427 outgoing /5923 incoming PDP;189532 TCP bytes written /369929 read;81 queued PTP blocks
(3399 bytes),2257 decoded PTP bytes; no protocol errors, relay losses, connection failures or
timeouts recorded. Gameplay:1655 submitted destination operations,1339 inbound enqueues,
zero recorded failed/expired/stale gameplay sends. These counters do not prove individual
remote consumption. Quest vector reached53, participants2, departed0/failed0. Hall status2
with peer present at2249227770.363 corroborates return; rewards/completion are operator
observations, not independently decoded reward records.

Shutdown follows resign/background and matchCancel; matchEnd2249302232.829 precedes
terminal2249302517.956, graceful1/forced0/uncertain0. No update10000 is recorded. Terminal
status/reason16 means not_found, layer4=PDP, errno0. This retained last-failure value must not
be misread as the reason the operator ended the session. Diagnostic snapshots capture latest
state, not a complete causal event history. Shared counter sampling still limits nonterminal
metrics. Native hall watchdog callbacks continue with kept_member, without session loss.

Quest-board metadata: inbound6603 (5 deliveries); outgoing6602,6603,6605,6606,6608,660B,
6701,6702,6704,6706,6708. These are translation/delivery observations, not individual wire
acknowledgments or semantic compatibility proofs. Unsupported traffic continues; no cause
for a new networking correction is established. Earlier small-displacement orientation
limitation remains deferred and was not specifically reaccepted here.

Change audit from6f43d39: r1 passive relay/TCP/PRO/gameplay counters and manual-only policy;
r2 retained terminal snapshots and unsampled quest-board metadata; r3 explicit native custom
hall/Q-group decoupling. Native hall admission, Q-group syntax/range, default24000/MHP2Q000,
LAN transport, Phase2 ownership and diagnostic retention remain. Hunter fixture change is
runtime label only. Local reference-server patches, configurations, logs, binaries and IPAs
remain ignored/private, excluded from checkpoint. ARM64/package inspection passed for r1-r3;
no tests were executed for these changes; baseline827 assertions are historical evidence only.

## I8 implementation checkpoint

See [I8_NATIVE_SETTINGS.md](I8_NATIVE_SETTINGS.md). Source implemented; ARM64 syntax and dylib link
checks passed, no tests or physical acceptance. UIKit is independent of transport; adapter
accepts panel-owned settings only between fully retired sessions. User reports Wi-Fi and
cellular public success on r3. No networking correction or new IPA in this increment.

## I8 r2 manual acceptance

Operator reports manual I8 r2 PASS for UIKit settings panel, hall selection and seat interaction. This is observed acceptance for the exercised session; all24 halls, every profile operation, occupied-seat contention and all platform/host-role combinations are not individually established. No new diagnostic log was reviewed for this acceptance. No tests or rebuild were performed during checkpoint preparation.

## Public membership admission correction

See [PUBLIC_MEMBERSHIP_ADMISSION.md](PUBLIC_MEMBERSHIP_ADMISSION.md) for PID43041 evidence,
separate256-peer discovery/four-hunter projection policy, bounded remote metadata handling,
diagnostic counters and limitations. Manual acceptance pending; no tests executed. Browser
assets remain unchanged pending the user-operated diagnostic IPA experiment.
