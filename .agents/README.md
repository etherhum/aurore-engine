# Agent workflow files (tool-neutral)

The rules every agent tool follows, kept once ([ADR-0041](../docs/decisions/ADR-0041-agent-agnostic-workflow.md)).
Start with [`AGENTS.md`](../AGENTS.md); it says when each file applies.

- `protocols/next.md`: run or resume exactly one task (`/next`, "go", "continue").
- `protocols/objective.md`: turn a human objective into research, one decision batch and task bundles.
- `roles/*.md`: specialized roles (planner, architect, reviewers, renderer, vulkan, testing, performance).
- `procedures/*.md`: step-by-step procedures (live editor check, new feature spec).

Tool adapters only point here: `CLAUDE.md` and `.claude/` (Claude Code). Codex, opencode, Cursor and
Copilot read `AGENTS.md` directly. To run a protocol in a tool without slash commands, ask it to
follow the protocol file step by step. Build and test with `scripts/dev.ps1`.
