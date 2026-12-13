# CLAUDE.md

@AGENTS.md

Adapter for Claude Code. `AGENTS.md` is the tool-agnostic source of truth;
this file only adds Claude-specific notes and never overrides it, the
constitution (`.specify/memory/constitution.md`) or an accepted ADR.

## Working mode

- The user usually just says "continue" / "go" / `/next`. That means run the
  protocol in `.agents/protocols/next.md` (`.claude/commands/next.md` is its adapter):
  recover or select exactly one task (or one light batch), implement, validate,
  deliver through the single-PR flow, report, then stop.
- When the user states a new goal ("volumetric clouds", "macOS"), run
  `/objective <goal>` (`.agents/protocols/objective.md`): research, one decision
  batch, then the bundle that `/next` executes.
- Autonomous: naming, local patterns, scoped tests/refactors, clerical fixes.
  Human approval required (stop and ask, with options and a recommendation):
  architecture, public API/data model, renderer, threading/memory ownership,
  dependencies, serialization formats, roadmap or constitution changes
  (AGENTS.md section 7), unless the objective's approved decision batch covers it.
- Keep the task list tool (`update_plan`) in step with the active task.

## Environment

- Windows 11, PowerShell. Use `pwsh`/PowerShell syntax for repo scripts.
- Build/test commands: AGENTS.md section 14. Toolchain details:
  `docs/setup/toolchain.md`. Prefer the `msvc-debug` preset for local checks.
- GPU/editor behavior cannot be validated in CI (KI-0001): run the real
  editor on a temp copy of `projects/Sandbox` and inspect the logs, or ask
  the human for exact verification and keep the check pending.

## Context budget

Do not read whole ledgers. `PROJECT_STATUS.md`, `MILESTONES.md`, `FEATURES.md`
and the feature `tasks.md` files contain lines of several KB: locate with
`Grep` (`^- \[` in tasks.md), then `Read` with offset/limit. See AGENTS.md
section 14 and `docs/architecture/code-map.md`.

## Git

Conventional Commits, explicit staging only (never `git add -A` /
`commit -a`), never force-push, never push to or commit on `main` directly.
Do not push, open PRs or merge without the user's go-ahead unless the `/next`
delivery flow (ADR-0014/0015/0039, `scripts/deliver.ps1`) applies to the current task.
