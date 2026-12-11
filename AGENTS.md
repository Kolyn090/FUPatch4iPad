# Repository instructions for agents

Read [PROJECT_HANDOFF.md](docs/PROJECT_HANDOFF.md) before project work.

## Permanent mandatory gameplay and multiplayer testing policy

All gameplay and multiplayer experiments must be performed manually by the user. This standing
requirement supersedes all previous authorizations for autonomous interoperability experiments,
including I6 local execution and process management.

The agent may implement code and passive diagnostic logging, prepare builds and clear manual
testing instructions when authorized, analyze user-collected logs/evidence, and use static
analysis to investigate observed problems.

The agent must not:

- Launch or control PPSSPP or MHFU.
- Launch multiplayer servers for experiments.
- Automate gameplay, menu navigation or player input.
- Conduct multiplayer experiments independently.
- Execute tests without explicit user authorization. A prior stage's test authorization is not
  ongoing permission to run new tests.

Diagnostic logging must let the user play normally, without timed coordination, debugger
interaction or automated game control. Preserve all existing evidence and the diagnostic
retention policy: no file-count or file-size limits, rotation, pruning, replacement, archival or
automatic deletion; new files must not overwrite previous files. Memory-safety bounds and
protocol validation remain in force.

Existing run commands and historical autonomous-execution approvals in project documents are
historical records, not permission to execute. Do not manage an existing game/server session
based on those earlier approvals; preparation and evidence analysis remain separate from the
user's manual execution.

## Other standing requirements

Preserve diagnostic retention and unique IPA naming requirements in
[multiplayer/docs/AGENTS.md](multiplayer/docs/AGENTS.md). Do not commit or push without explicit
authorization. Preserve all existing work and private evidence.
