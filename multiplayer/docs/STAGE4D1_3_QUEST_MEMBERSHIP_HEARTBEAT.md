# Stage 4D.1.3 — Quest membership heartbeat correction

**Implemented; offline verification PASS; sustained-membership physical PASS (iPad host / PSP member).**
The subsequent prepared IPA and PID37835 experiment supersede pending/no-IPA statements below.
Physical PASS applies only to iPad host / PSP member; reverse-role and cancellation/departure
acceptance remain unestablished. All earlier preparation/next-step statements are historical.
See [physical acceptance review](STAGE4D1_3_PHYSICAL_ACCEPTANCE.md) for reconciliation and limits.

Stage4D.1.2 physically passed bidirectional quest status, advertisement/details, initial joining,
member agreement and continued hunter visibility. Sustained membership failed: PSP abandoned
the quest after approximately one minute while the iPad retained its posting and both hunters
remained in the hall. This correction has not been physically tested.

## Accepted game-logic finding

Quest membership maintenance is independent of hall-presence expiry. The original PSP host
sends header-only6001; the member validates room state and owner, sets a maintenance latch and
replies with header-only6002. The host consumes that acknowledgment for participant maintenance.

| Function | PSP | Native iOS |
|---|---|---|
| Host heartbeat producer | 088B75B8 | 100014D2C |
| Member heartbeat consumer | 088B7728 | 1000153A0 |
| Member acknowledgment producer | 088B7790 | 10001542C |
| Host acknowledgment consumer | 088B7688 | 100015308 |

PSP member maintenance088B72CC uses counter09A292C2, reset to900 by initialization/refresh;
when negative it changes room state to4 and dispatches event14. Host maintenance088B70E8 uses
per-member225-count intervals and a missed-acknowledgment threshold of5. These are game update
counts; their exact wall-clock duration is not established. No timer is modified by this correction.

The existing codec already supports both records (native34 / PSP24 bytes per single-record
datagram). PID37730 native log lines2790/2796 show successful6001 translation. Translation occurs
before outbound eligibility; the policy omitted both IDs. Thus translation success did not prove
transmission. This omission is a verified defect consistent with the observed membership failure;
physical confirmation of the correction remains necessary.

## Exact production scope

Only `mhnet/src/native_lobby.cpp::outbound_lobby_eligible` changes: permit family2/kind10,
IDs6001/6002, zero body and FFFF header terminator. Existing bounded record walking rejects
truncation, trailing bytes and unsupported records anywhere in a batch. Transaction, repeat,
status and residue fields retain the existing codec's handling; no new interpretation is invented.

No codec or serializer changes. Registry identity mapping, routing authorization, membership
generation, UDP epoch/lifetime, consume-once permits, receive validation and native pass-through
remain unchanged. No generated heartbeat, timer change, additional6402 subtype or gameplay
transport is enabled. Notification observer, gathering-hall behavior and existing configuration
are preserved. Live debugger work remains suspended.

Existing diagnostics remain distinct: `lobby_translated` precedes policy;
`lobby_eligibility_suppressed` records policy refusal; `lobby_submitted` records bridge submission;
socket `send_success` records successful syscalls. Incoming translation and native receive delivery
have separate accounting. Neither translation nor syscall success proves remote game acceptance.

## Focused verification

- `hall_codec`: both IDs in both directions, exact bytes, mapped destinations, malformed bodies,
  bad terminators and unknown membership rejection.
- `native_send`: policy admission, exact directed PSP output, every truncation, bad family/kind/
  terminator, nonempty body, trailing bytes, unsupported mixed batches, UDP revocation.
- `native_owner`: native host sends6001/receives6002 and native member sends6002/receives6001;
  exact send/receive bytes through mocked transport. Each role verifies two translated outgoing
  records, one eligibility suppression, one submission and one successful send; the unsupported
  translated6205 remains blocked. This verifies transport roles, not simulated game lifecycle.
- Existing relevant codec, registry, routing, presence, adapter, transport and integration suites:
  **19/19 PASS**. Changed suites under ASan/UBSan: **3/3 PASS**.
- iOS ARM64 dylib compilation with existing `build_ios.sh` and `-Werror`: **PASS**.

Saved final results: `local/stage4d1/heartbeat-correction/regression-tests.log`,
`sanitizer-tests.log`, `build.log`, `sanitizer-build.log`, `arm64-build.log` and `verification.json`.
The earlier `focused-tests.log` records an intermediate test-expectation failure, superseded by
the final regression and sanitizer results. No debugger, acquisition, IPA, commit or push.

Next: report this change and verification before IPA preparation. Physical acceptance must verify
sustained membership beyond the previous failure interval, both host/member roles where practical,
then cancellation/rejoining and ordinary departure. Do not depart into the quest.
