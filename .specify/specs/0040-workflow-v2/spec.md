# Spec: 0040 - Workflow v2: a lighter, objective-driven agent protocol (M39 / Phase 0b-workflow)

Status: DRAFT (2026-12-11: prepared by 0039:T001 after the human chose "Protocole d'abord (Recommandé)", "Un lot par objectif (Recommandé)" and "Réduire + nightly (Recommandé)", [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md) amendment; opened by 0040:T000)

## Purpose and ownership

Cut the agent's bookkeeping cost per task. The [audit](../../../docs/audit/2026-12-codebase-audit.md) estimates it at 30-45% of a code task's tokens (PROC-1 to PROC-7, PROC-12).

Make the human's loop "state an objective, approve one decision batch, then type `/next`" work with Claude Code and other agent tools.

[ROADMAP](../../../ROADMAP.md) owns the program order; [MILESTONES](../../../MILESTONES.md) owns stage order; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [FEATURES](../../../FEATURES.md) owns F4001. This spec owns the requirements; the [plan](plan.md) owns execution; [tasks](tasks.md) owns task state.

## Product approval source

- **ADR-0038 Decision 3:** protocol weight is delegated to Claude.
- **Its 2026-12-11 amendment:**
  - M39 comes first;
  - one decision batch per objective;
  - per-PR CI is reduced, with the full matrix nightly and before a milestone closes.
- **Still to approve:** the constitution, AGENTS.md and command texts that implement these are human-approval changes (AGENTS.md section 7). 0040:T000 presents them.

## Requirements

- **R1, same-PR delivery:** a task's PR carries its own completion. No fold-forward delivery record and no one-task lag on `main`. Delivery facts are derived from `gh` when needed.
- **R2, one delivery command:** `scripts/deliver.ps1` runs the protected flow:
  - push;
  - observe the head;
  - mark Ready;
  - wait for the current-head `quality-gate`;
  - exact-head merge;
  - remote and local cleanup;
  - report.

  No step is weakened, there is no force-push, and the branch protection is not bypassed.
- **R3, generated state:**
  - A script generates the PROJECT_STATUS checkpoint, the MILESTONES execution index and the FEATURES rollups from the feature ledgers. Hand-kept duplicates go.
  - The dashboards are trimmed, with history archived under `docs/history/`.
  - The offline checker validates generated state against the ledgers.
- **R4, evidence lint:** the checker fails ledger lines over the agreed length, and existing over-long lines are trimmed or moved to linked files.
- **R5, CI split:**
  - Each PR runs msvc-debug, Tidy on changed files, format, one sanitizer and the state checks, with a fail-closed `quality-gate`.
  - A nightly schedule and a pre-convergence trigger run the full matrix.
  - CTest labels per module let local checks run `ctest -L <slice>`.
- **R6, objective workflow:**
  - An `/objective` command and a planner role research an objective (sources in `research.md`), draft its ADR(s), milestones and bundles, and ask one batched decision question.
  - On approval, everything is committed in one PR, and `/next` then runs the tasks without per-milestone gates unless an approved design must change.
- **R7, shorter instructions:**
  - `/next` covers selection, implementation, validation, delivery and report in far fewer lines.
  - AGENTS.md keeps the tool-agnostic rules and points to a generated code map.
  - The texts stay readable by other agent tools (opencode, Cursor), with notes on where each looks.
- **R8, measured effect:** measure the start-up read cost and the per-PR CI time before and after, and record them.

## Architecture approval boundary

- **Needs the human's approval in T000:**
  - the constitution amendment, the AGENTS.md and `/next` contract changes, and the CI policy (R1-R7);
  - any removal of an existing protection: `quality-gate`, exact-head merge, real-hardware GPU/UI acceptance, approval gates.
- **Unchanged:** engine code, build configuration other than CI and CTest labels, and dependencies.

## Bounded non-goals

- No engine or editor changes.
- No macOS CI runner (M46).
- No editor automation (M40-M41).

## Feature exit criteria

- R1-R8 are delivered and in use.
- M39 converges by running the new flow end to end: `/objective` prepares the M40 tooling bundle.
