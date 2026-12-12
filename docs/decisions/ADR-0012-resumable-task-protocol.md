# ADR-0012: Resumable one-task development protocol

Status: ACCEPTED (2026-10-06)
Approval: Human request to implement the architectural audit's remediation and publish commits/PR; `.specify/specs/0016-development-protocol/spec.md` records its bounded scope.
Amends: ADR-0005's tool-adapter workflow; constitution 1.1.0 Section 3.
Amended: 2026-10-09 — renewed explicit maintenance-batch authorization;
record validated-slice/shared-delivery recovery without changing `/next`.
Amended: 2026-10-12 — explicit human CI/delivery request and selected two
local runners/change-adaptive CI; ADR-0014 replaces only the former
no-auto-merge publication policy with protected exact-head delivery/cleanup.
Amended: 2026-10-13 — [ADR-0015](ADR-0015-single-pr-task-delivery.md) authorizes one PR per task, a linked same-repository native delivery receipt and verified late snapshot refresh in the next ordinary task PR. No second receipt/closure PR; all acceptance/approval/CI gates remain.
Amended: 2026-10-15 — ADR-0015's evidence-release receipt is replaced by a ledger delivery line verified with `gh pr view`/`gh run list` (human-delegated simplification; see ADR-0015's last section). Late snapshot refresh in the next ordinary task PR and every acceptance/approval/CI gate are unchanged.
Amended: 2026-10-15 — human-approved batching: `/next` may execute up to three consecutive light tasks in one PR (ADR-0015 batching amendment); heavy tasks and approval checkpoints still run alone.
**Amended:** 2026-12-11 by [ADR-0039](ADR-0039-workflow-v2.md): a delivered task's checkpoint is recorded in its own PR (phase `publication`); the checkpoint becomes generated in 0040:T002.

## Context

Repository memory already separates constitution, operational rules, milestones, requirements, design, tasks, and decisions. The audit reproduced contradictory task selection and formatter failure masking. Historical summaries drifted from task ledgers and M14's required live acceptance was checked despite explicitly missing evidence.

## Problem

How can a fresh agent resume deterministically without loading every document, skipping approval/evidence, committing unrelated work, or automatically starting another task?

## Options

- Continue using narrative status plus unchecked-item heuristics: simple, but demonstrably ambiguous and unrecoverable after interrupted publication.
- Add an orchestration/database/retrieval system: unnecessary state duplication and dependency surface for a solo Markdown-driven repository.
- Keep existing owners, introduce compact explicit pointers and a read-only consistency check, and provide a one-task tool adapter.

## Decision

Choose the third option. `AGENTS.md` owns operational rules; `.omp/commands/next.md` adapts them to OMP and is readable by other tools (since 2026-12-03 the same protocol lives in `.claude/commands/next.md`; see the ADR-0005 amendment). OpenCode remains supported; its agent discovery/permissions are not assumed to apply to OMP.

`MILESTONES.md`'s execution index owns work-item/feature/dependency/committed closure mappings. `PROJECT_STATUS.md` owns the qualified task checkpoint and phase. Feature `tasks.md` owns definitions, acceptance and committed state/evidence, with only late actual CI/merge/cleanup supplemented by its declared, verified ADR-0015 evidence-release receipt. Specs/ADRs remain requirement/decision authorities; architecture overview is navigation.

Recover the selected task before choosing another. Otherwise choose the first incomplete task in declared active-ledger order; blocked and approval tasks are not skippable. Every invocation performs one task, applicable validation/review, owned publication and stops. Explicit human batch requests may authorize parallel independent tasks outside `/next`.

For an explicitly authorized maintenance batch, slices may be `[v]` while
the shared integration/PR/CI delivery remains outstanding. Keep the
dashboard pinned to the earliest unfinished selected slice with a precise
batch recovery action; mark delivery complete only after it is observed.
This is not permission for `/next` to execute a batch or skip an approval.

A read-only PowerShell checker rejects malformed pointers, duplicate IDs, dependency cycles/contradictions, and incomplete COMPLETE ledgers. Consistency and readiness are distinct: a truthful approval/UI blocker is valid state. Native Markdown remains the storage format; no opaque database, orchestration dependency, or duplicated checklist is added.

Completion requires observed acceptance. Preserve actual historical evidence and qualify as-delivered records; do not claim later quality gates ran retroactively. Unperformed M14 live save/reload stays pending; M15 remains a proposal until its explicit expanded approval gate.

2026-10-09 quality disposition (“Séparer bloquant et conseil”): all
configured clang-tidy families still execute and their reports are retained.
The explicit `.clang-tidy` blocking list covers compiler/analyzer/correctness
and selected local-copy risks; generic API/layout/style recommendations are
advisory, not proof of harmlessness or permission for automatic API changes.
Tests, sanitizers and formatting remain blocking. The owning maintenance
plan records measured diagnostics and the actual human decision; no source
suppression or retroactive quality pass is supplied by this classification.

Use a task branch, record ownership, stage explicit owned paths/hunks and keep publication/required-CI failure attached to the same task. Never reset others' work or force push. ADR-0014 authorizes human-approved protected exact-head delivery/cleanup; ADR-0015 replaces separate receipts with one PR and a declared native evidence release. Verify actual terminal delivery before refreshing prior snapshots in the next ordinary task PR or selecting its task; never infer missing approval/acceptance from a release. Markdown is guidance, not a security sandbox; host permissions remain separate.

## Consequences

- Small hot context and predictable recovery after many tasks.
- State/ledger discrepancies become explicit failures instead of agent improvisation.
- History is retained in existing feature/milestone records rather than growing the dashboard.
- A consistent blocked checkpoint deliberately stops autonomous implementation.
- New meaningful quality gates may reveal real existing defects; record/fix them rather than suppressing failure.

## Rejected alternatives

Global first-unchecked selection, newest-document precedence, automatic approval from precedent, completion inferred from test counts, blanket staging, and mirrored tool-specific instruction trees all create demonstrated ambiguity or weaken human control.

## Future reconsideration criteria

Revisit only if concurrent independent work routinely requires more than explicit branch/task ownership, or real measured maintenance cost proves the small Markdown/checker protocol insufficient. Tool discovery differences alone do not justify replacing repository memory.
