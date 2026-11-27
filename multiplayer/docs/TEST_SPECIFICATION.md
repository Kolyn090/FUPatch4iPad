# Stage 3D specification for Stage 4A and later tests

All tests below are **PROPOSED future work**. Stage 3D validates research bytes/documentation only; it does not implement a codec or execute a network experiment. The initial standalone prototype must not modify, launch or load code from the native game. Synthetic fixtures contain no proprietary asset. Reuse the repository's ordinary test approach and standard socket/clock seams; no elaborate framework or dependency is required by this plan.

## Deterministic offline acceptance

| Area / fixture | Required acceptance result |
|---|---|
| Header conversion | Both directions for every enabled family/kind/key; exact offsets from [codec](../analysis/protocol/LOBBY_TRANSLATION.md#fixed-header), destination conversion, opaque byte, sentinel, transaction/status/repeat unchanged |
| Empty bodies | All 14 HEADER_ONLY rows accept exactly 0 body bytes; adding one byte rejects. Kind2 rows retain transaction and header status, no fabricated body |
| Identity bodies | Rows 22/24/27 validate exact PSP 10/20/11 versus native 18/36/19 bytes; PSP identity prefix8, native 16; row 24 preserves two-identity order; row 27 count unchanged/bounded |
| PSP auxiliary identity bytes | Both zero and nonzero tail2 input decode to same MAC in proved identity-only schemas. Reverse emits canonical00 00. Assert semantic round trip, and bytewise round trip only for canonical input |
| Golden vectors | Both [hex vectors](../analysis/protocol/LOBBY_TRANSLATION.md#synthetic-hexadecimal-fixtures) parse to documented source/target sizes. Row28 vector is structural-only: ordinary supported codec rejects it as UNKNOWN |
| Alias round trip | All 256 byte values in unconstrained MAC positions and every allowed unicast first-byte value; exact 12 lowercase hex+four zero bytes; valid source MAC round trip. Never silently normalize arbitrary GameKit text |
| Reserved/colliding identities | All-zero, multicast, broadcast-as-unicast, malformed padding/case/length reject. Two MACs differing only in first byte collide under PPSSPP last-five key and cannot both become active |
| Broadcast and targeted-inner record | FF6↔twelve-X+zero4 exact; outer broadcast with inner unicast remains targeted in header; unknown unicast destination produces explicit error |
| Lengths | Recalculate outer body and embedded identity counts, checked arithmetic, exact source consumption, target cap enforced before queue admission. Test0/1/exact/limit/limit+1 and huge claimed lengths without huge allocation |
| Malformed input | Short prefix/header/body, identity prefix6/7/9 or15/17, forbidden sentinel, invalid count, trailing garbage and unsupported family/kind/key reject transactionally; no output or registry mutation |
| Unknown messages | All 18 UNKNOWN and3 SPECIAL_HANDLING rows reject in initial profile, including descriptor/minidata-bearing6402/6404. A row with a reached receiver is not implicitly supported |
| Sequence | Preserve prefix bytes after header/body resizing. Zero records are independently accepted by codec; repeated nonzero inputs yield the same encoded output. Receiver model accepts newer values with arbitrary positive gaps, rejects equal/older. Test near uint32 wrap and explicit generation reset without inventing wrap-safe original behavior |
| Combined records | Two or more supported records in one test datagram preserve order; valid+malformed/unsupported member yields no partial output; boundary/count/cap checks include aggregate target expansion |
| Fragmented record harness | Every split position of header/body plus byte-at-a-time, two combined records and trailing incomplete suffix; output only after complete record, EOF suffix rejects, source/generation accumulators never mix. UDP truncation rejects rather than carry into next datagram |
| Room syntax | Round-trip all 48 explicit names in Q/A families, indices 0..23; exact eight bytes, no NUL on wire; reject negative/24/noncanonical suffix/unknown family/product. This proves syntax, not original display numbering or mode meaning |
| Room separation | Native HR keys 1e9..+3 map to local suffix16..19 only in the retained descriptor model; codes 1/25 collide modulo24 while GameKit groups differ. Assert no backend join is derived implicitly from that modulo |
| Registry traces | Duplicate identical CONNECT idempotent; conflicting MAC/last-five/IP rejects; local entry immutable; removal blocks sends but supports bounded retiring references; rejoin new generation suppresses stale events/data |
| PDP | One complete datagram per delivery, logical source/destination port, broadcast membership snapshot, unknown IPv4 reject, no self echo. TOO_SMALL reports required size and retains core datagram; native truncation/drop compatibility model tested separately |
| PDP ownership | Refcount bindings, final close once, no send-after-close; fan-out partial OS failure reports per-peer outcome without claiming rollback/delivery |
| PTP connect/accept | Poll pending without duplicate resources; refusal/timeout/cancel explicit. Accepted core handle differs from listener; native shim model consumes listener resource but returns same virtual slot |
| PTP writes | Script shortwrite/WOULD_BLOCK/shortwrite/complete and verify exactly one ordered copy on fake wire. Full admission or reject; no byte prefix accepted on NO_SPACE; reconnect never resends old-generation suffix |
| PTP reads | Split and combined six-byte-framed records, optional vectors, incomplete tails, malformed total<6/>capacity, bounded accumulators, EOF with partial record. Raw recv boundaries never become record boundaries |
| PTP cleanup | Close listener/accepted independently in core; native slot reuse invalidates old completion; duplicate close harmless internally and public stale handle rejected; no residual bytes/callback after destroy |
| Control parser | Source-confirmed LOGIN144, client JOIN9, server SCAN15, CONNECT139, BSSID7 plus other pinned opcode sizes. Test every TCP split/coalescing, EOF midrecord, unknown opcode and maximum buffers; no host struct padding |
| Lifecycle | TCP/login-write establishes LOGIN_SENT only; SCAN_COMPLETE establishes responsive; BSSID establishes joined. Empty scan is valid. Late BSSID after cancel/leave cannot repopulate membership. No invented login/leave ACK |
| Clock/error/event behavior | Injected time for heartbeat/deadlines; separate game inactivity config20/60 code units from socket clocks. No callbacks under locks/reentrant mutation; exactly one terminal outcome; errors retain layer and original code |
| Native ABI model | No game loaded: mocked calls verify int32 lengths/status, ushort ports, peer16 writes/canaries, pending/error output side effects and four-slot cap. Unknown higher-level lifecycle mapping remains explicitly unavailable |
| Bounded gameplay allowlist | [Four anonymous inner control records](../analysis/protocol/GAMEPLAY_COMPATIBILITY.md#confirmed-anonymous-session-control-records) preserve exact bytes/lengths under coherent supplied participant state. Other quest/movement payloads are not declared compatible |

Pass criteria: every enabled schema has positive/negative tests in both directions; rejected input cannot publish partial bytes/state, resources return to zero on teardown, deterministic fake traces reproduce exact bytes/events, no hidden network access or native binary load. Report supported rows and unresolved gates rather than a single misleading multiplayer-success boolean.

## Progressive interoperability milestones

| Milestone | Prerequisites | Success evidence / limit |
|---:|---|---|
| 1. Standalone codec and identity | Approve Stage 4A implementation; synthetic fixtures and explicit profile | Deterministic tests above pass for 17 lobby rows, identity/room formatting and bounded gameplay controls; no claim of full lobby support |
| 2. Standalone transport/lifecycle | Milestone1; fake socket/clock/event seams | Partial-I/O, error, handle, generation, cleanup and control parser tests pass without a live server/game |
| 3. PRO registration | Separate authorization for local networking; pinned local server/config, distinct IPs/MACs | Complete login write plus valid scan completion; keep LOGIN_SENT separate from acceptance. Save versions/config/trace hashes |
| 4. PPSSPP peer discovery | Pinned PPSSPP direct backend, known product/group and controlled peer | BSSID and peer CONNECT/leave events agree on both ends; actual peer registry matches; no native game involved |
| 5. Controlled application exchange | Above; isolated PSP test endpoint, supported fixture schemas and coherent identities | Independent receive log/nonce response proves exact translated bytes, not just successful send; test UDP and TCP separately. This is not real MHFU Gathering Hall presence |
| 6. Native runtime integration | Safe explicitly identified crash-workaround build; validated ABI/lifecycle/thread/capacity/descriptor/participant contracts and authorized runtime work | No UIKit crash, no remaining synthetic aliases routed into GameKit, correct caller states/bytes/errors and cleanup; transport readiness alone is insufficient |
| 7. Shared Gathering Hall | Required descriptor/minidata/roster schemas resolved beyond initial 17 rows; participant/authority assignments agree | Both actual games display the same participants, exchange supported state and handle join/leave/rejoin without divergence; independently observe both ends |
| 8. Quest synchronization/gameplay | Bounded actual post/accept/init/departure/movement schemas and simulation/authority evidence | Both actual games synchronize selected quest operations/movement and departure; record failures and scope. No broader title/version/network compatibility inferred |

None of milestones3..8 is executed or authorized by this document. Live tests must use private controlled services, record executable/source/config identities and distinguish transport refusal, membership, schema, participant-index, authentication and game-state failures. Stop at a failed gate and collect the smallest trace that resolves it; do not send unknown messages simply to see whether a game crashes.

## Minimum runtime evidence still needed

Use the [room experiment](../analysis/protocol/ROOM_MAPPING.md#minimum-remaining-runtime-experiment) and [participant scenarios](../analysis/protocol/PARTICIPANT_ORDERING.md#proposed-prototype-policy). Add one paired descriptor/minidata capture for each blocking operation and one actual native lifecycle trace with thread IDs, caller states, status/length values and operation generations. Observe sequence reset and member removal across reconnect. Exact HR labels, original Q/A mode names and displayed numbering can be measured without reconstructing unrelated UI code. Actual gameplay captures remain necessary before a generic unchanged-forwarding policy is allowed.
