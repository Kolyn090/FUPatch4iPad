# Stage4D.1.4 — limited physical acceptance

**Disposition: retain subtype9; limited physical acceptance, residual visual issue deferred.**
Runtime `4D.1.4-hunter-target-pose-1`, existing iPad profile/configuration. Sustained membership
acceptance remains scoped to iPad host / PSP member; reverse roles are not newly accepted.

Operator observations: facing agrees during sufficiently large movements. Small displacement
with large heading changes can leave remote facing inconsistent. This is a low-priority visual
limitation; no further threshold, interpolation, predicate or turning investigation is planned.

## Matched evidence

- `/Users/kolynlin/Downloads/mhnet-native-20261205T013444Z-37908.log`
  SHA-256 `d6efddb89cec53e4ecd667806ae17991dbe7ebf9654d956af1120f0688991f7d`
- `/Users/kolynlin/Code/FUPatch4iPad/multiplayer/local/stage4d1/ppsspp-mhnet-target-pose-20261204-203433.txt`
  SHA-256 `7ac246085c27299a9fc9d4e55435abb832f8959ec66fdf9b91da7bc2b9497684`

PSP receives span399.300 seconds:1986 records (960×186 bytes,595×74,417×24,5×218,
4×206,2×119, and one each59/216/35). Native counters reconcile:

| Measurement | Result |
|---|---|
| Outbound queue |15088 accepted =15087 popped +1 flushed; final depth0 |
| Owner processing |15087 =1986 translated +12686 rejected +415 stale-peer drops |
| Eligible submissions |1986; eligibility/routing/expiry refusals0 |
| Socket sends |1986 attempts,1986 successes; failures0 |
| PSP receive observations |1986; aggregate matches socket successes |
| Incoming bridge |2002 =1992 deliveries +10 rejections |
| Presence |193 refreshes,19 retentions,0 expirations |
| Shutdown |graceful1,forced0,uncertain0,outstanding0 |

Stale-peer drops begin after the peer roster falls to1; PSP voluntary disconnect precedes native
matchEnd by approximately59 seconds. PSP disconnect returns00000000 at41:55.846; group exits
and later server shutdown complete. No networking regression is identified in these matched
logs. Individual bridge rejection causes are not established. Graceful teardown does not prove
all game-level operations succeeded.

Sampled native6402 translations (92→74 bytes) and595 PSP74-byte records cannot uniquely
identify nested9 versus10/15. **No subtype9-specific capture count or per-packet delivery claim**
is supported. Existing bidirectional regression fixtures establish subtype9 translation and real
flag preservation; physical observations establish only the limited behavior above. Frequent
77-byte6402/status21 rejections continue without establishing an orientation dependency.
Fidelity and hunter diagnostic writers failed (native lines75 and2918); exact filesystem cause
remains unresolved, and no binary/JSONL result is inferred.

## Departure observation and remaining scope

Operator reports the PSP quest departure attempt displayed **“A communications error has
occurred”**. The console does not independently identify this UI string, exact timing or causal
packet. Record as **Stage4D.2 OPEN**: readiness/departure/loading/gameplay are not accepted.
Do not attribute this failure to subtype9 or claim aggregate socket delivery proves departure.
Gameplay transport remains disabled; no new support or policy relaxation is authorized here.

Existing verification is reused:19 relevant suites and4 ASan/UBSan suites PASS; ARM64/package
verification preserved. No tests, builds, experiments or IPA preparation were repeated for this
review. MPA.5 live debugger work remains suspended. Focus returns to Stage4D.2.
