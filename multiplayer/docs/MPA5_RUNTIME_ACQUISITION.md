> **Archived research instructions only.** Live debugger development and acquisition remain
> suspended; commands below are retained for reference and are not current operator instructions.

# MPA.5 — Automated runtime evidence acquisition

Offline implementation and nine focused mocked tests PASS. No live game or debugger
connection was started. Stage4D.1.2 physical acceptance remains **PENDING**.

[Command, formats, regional audit and first controlled run](../tools/mpa5/README.md).
Generate an offline plan:

```bash
bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5/acquire.py \
  --recipe hall-entry-presence --output multiplayer/local/mpa5/plan
```

The runner imports ModKit's debugger, tracing, memory and isolated-lane implementations
and reuses MPA's PDP recorder. ULUS10391 requires the pinned local executable, matching
runtime resident text and an explicitly expected disc version. EU navigation helpers
remain unavailable for US automation; recipes are operator-prepared and automatically
capture bounded evidence. No buttons, memory writes, quest departure or emulator launch
are performed by the runner.

Five recipes cover hall entry/presence, hunter state, quest advertisement, discovery/details,
and acceptance/cancellation. I/D/B entry objects and exact appended cursor intervals,
room/X inputs, PDP payloads, raw participant records and register/context snapshots link
to existing MPA.3/4 artifacts. Overlay probes require a unique matching MWo3 text hash
and remain register-only where the ABI is unresolved. Shared-buffer ownership and game
semantics are not inferred from snapshots or successful API calls.

Default limits:30s,128 packets,64KiB payload,256 stopped hits,64 serializer samples,
4MiB reads and64 trace events. Scoped instrumentation is removed before failure/budget
resume. Prepaused CPUs are preserved; cancellation retains partial evidence. Cleanup
uncertainty is explicit and requires checking/stopping the dedicated lane before reuse.

`acquisition.json` is compatible with the existing corpus adapter. `contexts.json` retains
unavailable transport context: game roster and attachment ID are not PRO membership or
incarnation authority. Synthetic test evidence is excluded from automatic corpus discovery.
Generated plan/audit/recipes and verification results are under `multiplayer/local/mpa5/`.

Tests cover deterministic mocked capture, corpus/context compatibility, profile mismatch,
prepaused state, read/return failures, cancellation, budgets, runtime overlay identity,
trace cleanup and isolated planning. No production regressions, static analysis, overlay
extraction, IPA, physical experiment, external repository changes, commit or push occurred.
