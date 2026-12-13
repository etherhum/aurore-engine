# ADR-0041: An agent-agnostic workflow, one build entry point, and editor piloting before the GPU tasks

- **Status:** ACCEPTED (2026-12-13, the human's decision batch, recorded below)
- **Milestones:** M40 (feature 0041, new task T004a and re-scoped convergence), M41 (feature 0042, re-ordered)
- **Builds on:** [ADR-0039](ADR-0039-workflow-v2.md) (workflow v2, tool adapters); [ADR-0040](ADR-0040-agent-tooling.md) (agent tooling)

## Context

The human runs out of Claude usage some weeks and wants another agent (ChatGPT Codex, opencode, Cursor, Copilot) to take over the same work without loss. `AGENTS.md` is meant to be tool-agnostic. In practice the agent-neutral parts still depend on Claude:

- The protocols (`/next`, `/objective`), the agent roles and the procedures live under `.claude/`.
- A build needs knowledge kept only in conversation history: `vcvarsall.bat`, `VCPKG_ROOT` and the Visual Studio Installer on `PATH`.
- Live editor checks rely on Claude driving the editor window (computer use), which other agents cannot do.

## Problem

Make the repository usable by any capable agent through the same files and commands, without duplicating the rules per tool.

## Options

1. Where the protocols, roles and procedures live: a neutral `.agents/` folder with thin per-tool adapters, `docs/agents/`, or everything inside `AGENTS.md`.
2. How an agent builds: one script `scripts/dev.ps1` that enters the Visual Studio and vcpkg environment itself, or documentation only.
3. How a non-Claude agent checks the live editor: a smoke script plus the human for interactive steps, or bringing M41's editor piloting (named pipe, `aurore` tool, MCP) forward before M40's GPU tasks.
4. When: now, before 0041:T005, or after M40.

## Decision

The human's answers (AskUserQuestion, 2026-12-13):

1. "Dossier neutre .agents/ (Recommandé)". The full texts move to `.agents/` (`protocols/`, `roles/`, `procedures/`). `.claude/`, `.opencode/`, `AGENTS.md` (Codex), Cursor and Copilot keep only adapters of a few lines that point there. Each rule has one copy.
2. "Script scripts/dev.ps1 (Recommandé)". One entry point, `scripts/dev.ps1 configure|build|test|tidy|format|editor`, enters the Visual Studio developer environment and sets `VCPKG_ROOT` by itself. Every agent and the human run the same command.
3. "Avancer M41 d'abord". Editor piloting comes before the GPU tasks, so any agent can drive the editor through the command registry:
   - M40 ends after a new task 0041:T004a (this workflow change) with its convergence 0041:T008.
   - M40's determinism, colour capture and GPU timing tasks (0041:T005-T007, spec 0041 R5-R7) move to feature 0042. They become 0042:T005a-T005c (spec 0042 R9-R11), after the MCP bridge (0042:T005) and before scenario replay (0042:T006), which needs them.
   - The MCP bridge is for any MCP-capable agent, not only Claude Code.
4. "Maintenant, avant T005 (Recommandé)". 0041:T004a is the next task.

## Consequences

- Any agent follows `AGENTS.md`, then `.agents/protocols/next.md`, and builds with `scripts/dev.ps1`. Rules are edited once, in `.agents/`.
- Until 0042:T005 lands, a non-Claude agent cannot drive the editor window. A live check it cannot perform stays pending for the human, as KI-0001 already requires.
- M40 converges without the GPU features. M41 grows by three tasks and owns R9-R11.
- The constitution's adapter row, `AGENTS.md` sections 0, 1, 10 and 15, `CLAUDE.md` and the skills' locations change in 0041:T004a.

## Rejected alternatives

- `docs/agents/`: more visible to humans, less conventional for tools.
- Everything in `AGENTS.md`: one file, but it grows past the reading budget.
- Documentation only for the build: each agent would copy the command and drift.
- A smoke script plus the human: kept as the fallback until 0042:T005, but not chosen as the plan.

## Future reconsideration criteria

- A cross-tool convention for agent folders emerges (for example a standard `.agents/` layout): align with it.
- A tool cannot read files outside its own folder: give it a fuller adapter.
- macOS work (M46) needs a POSIX counterpart of `scripts/dev.ps1`.
