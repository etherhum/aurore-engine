# Spec: 0016 - Development Protocol Maintenance

Status: APPROVED (2026-10-06, renewed2026-10-09); COMPLETE maintenance delivery/enforcement per tasks.md / PR #62, not engine M16 or approval of M15. Subsequent pre-M15 manual acceptance, capture waivers and closure are delivered in owning engine ledgers (2026-10-12).

Authorization renewed 2026-10-09: the human asked the agent to take charge of
the audit tasks and choose their order. This covers the reported workflow,
quality-tooling, documentation and GitHub-enforcement corrections. It does
not approve physics, renderer changes, or missing historical acceptance.

## Objective

Make repository-backed task selection, context loading, approval, validation, recovery, and publication reliable without replacing the existing Markdown/spec-driven architecture.

## Requirements

- R1: Reconcile task ledgers, milestone rollups, owning requirements, and recorded architecture with existing evidence and dated amendments. Missing validation must remain pending.
- R2: Preserve and version the local M15 drafts, correcting their approval scope and internal contracts without implementing physics or inventing approval.
- R3: Provide a deterministic OMP `/next` adapter: recover or select one qualified task, load sufficient scoped context, enforce approval and acceptance, publish only owned work, and stop.
- R4: Keep `PROJECT_STATUS.md` compact; use an explicit milestone/maintenance index and stable task IDs, including suffixed IDs. A read-only PowerShell check must reject contradictory pointers, duplicate IDs, invalid dependencies, and falsely complete ledgers.
- R5: Make quality gates executable: propagate every formatter failure, cover project samples/benchmarks, fail on empty test discovery, and document/run supported static-analysis and sanitizer configurations accurately.
- R6: Preserve user changes and runtime behavior, maintain human control of product/architecture decisions, and keep both tool-agnostic rules and tool adapters coherent.
- R7: Publish atomic Conventional Commits on a `chore/` branch with a PR to `main`; record observed verification and remaining engine acceptance blockers.
- R8: Enforce the repository's PR/check policy on GitHub main after observing
  the published checks. Require PRs and successful quality/state checks,
  block force pushes/deletion, and record actual enforcement and any account
  capability blocker. No unavailable independent human reviewer is invented.
- R9: Apply the 2026-10-09 human-approved blocking/advisory static-analysis
  distinction. Keep configured families and reports; explicit relevant
  correctness/security/performance diagnostics block delivery. Do not
  automatically rewrite public APIs or suppress tests/sanitizers/formatting.

## Non-goals

- Implementing physics, changing renderer scheduling code, or redesigning existing asset/scene formats.
- Fabricating historical CI, UI, approval, or benchmark evidence.
- Automatically closing M14's live save/reload acceptance or approving M15.
- Databases, RAG, orchestration frameworks, bulk historical rewrites, or generated documentation filler.
- Automatic merge or force push.

## Acceptance

- Historical closure records and task ledgers agree; required missing acceptance stays visibly pending (R1).
- Architecture decisions are discoverable through ADRs and a short current-contract map; amendments preserve their provenance (R1, R6).
- M15's four drafts survive a clean checkout and remain unapproved (R2).
- `/next` has the correct OMP command format and fail-closed one-task/recovery semantics (R3).
- The state checker accepts consistent blocked state and rejects malformed or contradictory fixtures, including suffixed-task-ID cases (R4).
- The previous formatter false-green reproduction now fails; relevant builds/tests and configured quality checks have observed outcomes, not inferred results (R5).
- Scoped review is recorded and publication follows repository conventions (R7).
- GitHub enforcement is observed through the API; missing entitlement or
  enforcement remains a publication blocker rather than a claimed success.

## Approval and architectural boundaries

The current authorization covers the audit remediation, faithful reconciliation to existing implemented architecture, and development-workflow/tooling changes. It does not supply evidence of past validation or approve future physics/product changes. Any newly discovered material engine decision remains subject to the constitution.

2026-10-09 scoped audit decisions: the human initially retained the M5
capture requirement, approved keeping the simple direct viewport exception
without new renderer code, and selected “Séparer bloquant et conseil” for
clang-tidy. The subsequent same-day continuation explicitly waived only
the historical M5 capture comparison; [0005:T012b](../0005-shader-system/tasks.md)
and its owning spec/plan record that amendment. At that receipt M14
verification and M15 approval remained required; no historical proof was added.

2026-10-12 continuation: the human authorized completion of manually checked
pre-M15 milestones and accepted missing historical captures, extending the
earlier M5-only disposition to M8/M9. M14's human explicitly selected full
live/cache verification is recorded in 0014:T011. Owning engine ledgers retain
the dated amendments; no current or historical GPU/capture output is invented.
This does not approve or start M15, change future verification, or merge PR #62.
