# MPA.5 live debugger work — SUSPENDED

Live debugger development and acquisition experiments are suspended by operator instruction.
Retain all MPA.1–5 and MPA.5R code, cached analysis, fixtures, verification and private evidence.
Do not run the existing acquisition commands until a separately authorized future task resolves
these defects and verifies actual CPU restoration. No debugger implementation was changed here.

## Observed recorder-induced stop and known defects

Session: `multiplayer/local/stage4d1/continuous-oplWM8/session/`. All evidence is preserved.
After FINALIZED, PPSSPP1.20.4 remained debugger-stopped at0889A888, ticks168393250252.
Breakpoint and watchpoint queries were empty. The debugger remained responsive.

1. **Delay-slot handling defect.** Target0889A88C is the delay slot of the conditional branch
   at0889A888. ModKit's1.20.4 fallback filters a stop when its PC differs from the requested
   breakpoint address. The observed branch-PC stop is therefore consistent with a recorder hit
   being filtered out before the capture loop could observe/resume it. This is the strongly
   supported explanation, not a captured complete debugger-operation trace.
2. **Insufficient cleanup verification.** Recorder cleanup recognized exact armed PCs and
   scoped cleanup success; it did not verify that CPU execution actually resumed. A delay-slot
   stop at the preceding branch could be missed. `cleanup_confirmed=true` in this session does
   NOT mean the CPU was running. FINALIZED means files were written, not safe game execution.
3. **Significant observation overhead.**2406 stopped hits across approximately68.16 seconds
   of packet evidence (~35/s), including841 nonblocking receive WOULD_BLOCK outcomes80410709.
   Such activity perturbs timing. It does not establish the cause of the original uninstrumented
   minute-long membership failure.
4. **Incomplete debugger-operation evidence.** The journal ends with a successful6605/02 roster
   response at68.162583 seconds; no room/result event was captured. It does not log every debugger
   command or the filtered stop, so the exact last request cannot be reconstructed.

Original journal hashes and sequence continuity were verified during read-only inspection.
Do not alter or treat this session as physical acceptance of sustained quest membership.

## Authorized recovery (completed)

Exactly ONE explicit debugger resume was issued after confirming empty breakpoint/watchpoint
lists. CPU returned to stepping=false/paused=false. Ticks advanced from168393250252 to168477446909
and PC advanced from0889A888 to08859188. Debugger disconnected cleanly. Recovery evidence:
`multiplayer/local/stage4d1/dissolution-acq/recovery-resume.json`.
No recording, restart, memory write, gameplay navigation or persistent guest modification occurred.

## Development focus

Return to Stage4D.1.2 quest-membership stability using already available evidence:

- Native PID37730 log and matching PPSSPP quest-state console log: advertisements/details,
  initial join/member agreement and hall visibility physically PASS; sustained membership FAILS.
- Existing analysis independently verified103 presence refreshes,10 retentions,zero expirations.
  Do not reopen the resolved native hunter-expiry defect without contradictory evidence.
- The1441 sampled6402/schema rejections precede quest posting; frequency alone is not causality.
- Reuse MPA.3 mappings, cached PSP/native exports and MPA.4 comparisons for focused state/owner/
  membership/transaction reasoning. Do not repeat extraction or broad static analysis.
- MPA.5R I/D/B execution can check byte-level serialization within verified initialization
  boundaries. It does not prove membership lifetime, owner validation or multiplayer settlement.
- Keep missing payload/caller/timer evidence explicit. Native fidelity failed in PID37730;
  missing diagnostic files and filtered debugger events must not be fabricated.

No further analysis, production change, IPA, tests, commit or push was performed for this
suspension/recovery task. Quest combat/departure transport, gifting and notification suppression
remain outside scope. Resume live debugger work only under separate authorization.
