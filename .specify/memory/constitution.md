# Aurore Engine — Constitution

Status: ACTIVE
Version: 1.4.0
Last updated: 2026-10-15

This document defines the non-negotiable rules of the Aurore project. It is
the highest-authority document in the repository. If any other document
contradicts this one, this document wins until an explicit amendment is
made here (see "Amending this document").

## 1. Mission

Aurore is a from-scratch, C++23, Vulkan-first game engine built as a
long-term (multi-year) portfolio project. The goal is engineering quality
comparable to AAA engine teams, not feature count. Aurore must, over time,
be capable of shipping a complete playable game built with the engine and
its editor.

## 2. Priority order (never reorder without a human-approved amendment)

1. Architectural quality
2. Code quality
3. Maintainability
4. Correctness
5. Tests
6. Performance
7. Evolvability
8. Rendering quality
9. Features
10. Development speed

Development speed is explicitly last. Never sacrifice architecture to move
faster.

## 3. Foundational technical decisions (KNOWN, not open for silent change)

- Language: C++23 (see ADR-0001).
- Primary platform: Windows 11. Portability preserved by design; no other
  platform is targeted yet (see ADR-0001).
- Graphics API: Vulkan, behind an RHI abstraction. No gameplay/engine code
  may call Vulkan directly (see ADR-0003).
- Build system: CMake + CMake Presets + Ninja. Package manager: vcpkg
  manifest mode as the default source of third-party dependencies (see
  ADR-0002).
- Source control: Git + GitHub. Repository is currently **private**.
- Physics: abstraction over a pluggable backend; initial backend is Jolt
  Physics (see ADR-0004).
- AI workflow: tool-agnostic spec-driven development, with Claude Code
  (`.claude/`, `CLAUDE.md`) as the adapter over repository memory (see
  ADR-0005 and ADR-0012). No tool session or adapter owns product/architecture truth.

Any change to a decision in this section is an **architecture change** and
requires the process in Section 7.

## 4. Repository is the memory

The conversation with any AI agent is NOT the project's memory. The
repository — code, docs, ADRs, specs, status files and the PR/merge history
recorded in task ledgers — is the source of truth. Any agent or human must be
able to recover actual delivery after months away without being told. Under
ADR-0015 (2026-10-15 amendment), a committed [v] publication snapshot plus its
MERGED PR is the delivery proof; the next ordinary task PR records the PR
number, reviewed head, merge commit and CI run id without a separate
bookkeeping PR. No evidence release or archive is required.

## 5. Document ownership (no duplication of truth)

| Document | Owns |
|---|---|
| `constitution.md` (this file) | Fundamental, rarely-changing rules |
| `AGENTS.md` | Operational rules for AI agents |
| `ROADMAP.md` | Long-term direction, phases, dependency graph |
| `MILESTONES.md` | Milestone/maintenance index, dependencies, scope and exit criteria |
| `FEATURES.md` | Global feature catalog with stable IDs and implementation rollups |
| `PROJECT_STATUS.md` | Selected execution checkpoint, blockers and exact resume action |
| `docs/decisions/ADR-*.md` | Individual architecture decisions |
| `.specify/specs/<id>/spec.md` | Requirements for one feature |
| `.specify/specs/<id>/plan.md` | Implementation design for that feature |
| `.specify/specs/<id>/tasks.md` | Atomic task definitions, acceptance/evidence and committed task-state snapshot; the delivery line (PR, heads, run id) is folded in by the next ordinary task |
| `.specify/specs/<id>/research.md` | Research backing the feature's decisions |
| `docs/technical-debt.md` | Registry of known technical debt |
| `docs/known-issues.md` | Registry of known bugs/limitations |
| `docs/performance/*.json` | Performance baselines |
| `docs/architecture/overview.md` | Navigation to current contracts; no competing decisions |
| `.claude/commands/next.md` | Tool adapter for AGENTS.md's one-task execution protocol |

If two documents disagree: stop, identify the owning document, fix the
others, and write/update an ADR if the disagreement stems from an
architectural decision.

## 6. Definition of Done

A feature is DONE only when, as applicable to that feature:

- Implementation complete and matching its spec/plan.
- Tests added and passing (unit/integration/system as relevant).
- Static analysis (clang-tidy) passing with no unexplained suppressions.
- Formatting (clang-format) passing.
- Sanitizers (ASan/UBSan, Debug CI) passing.
- Vulkan validation layers clean (rendering features) with no ignored
  warnings.
- Benchmarks measured and baseline updated where performance-relevant.
- Documentation updated (spec/plan/tasks/ADR/architecture docs as needed).
- No unexplained compiler warnings (warnings-as-errors).
- No known critical bugs introduced.
- Convergence check performed (code vs spec vs plan vs tasks).
- `PROJECT_STATUS.md` and `FEATURES.md` updated.

Individual tasks satisfy their own acceptance and applicable checks;
only final feature convergence evaluates the complete feature DoD.
Historical delivery records are evidence at their recorded revision, not
claims that newly introduced gates passed retroactively. An unmet
required check remains pending even if implementation is delivered.
Single-PR delivery does not assert future success: [v] plus an observed MERGED
PR (protected main requires the `quality-gate` on the exact head) establishes
terminal delivery. An unmerged or failed PR/CI/cleanup remains pending. Refresh
committed snapshots from that observed record in the next ordinary task PR, not
through a receipt/closure PR or direct main write. Feature/milestone closure
still requires every applicable DoD and recorded final convergence.

## 7. Architecture change control

No agent may silently change: architecture, public API, memory model,
threading model, renderer architecture, ECS architecture, asset/serialization
format, dependency strategy, build system, or coding standards.

If work reveals that a prior decision is wrong:
1. Stop.
2. Explain the problem.
3. Propose alternatives.
4. Evaluate impact.
5. Update the relevant spec/ADR draft.
6. Get human approval for anything in the "human approval gates" list
   (see `AGENTS.md`).
7. Only then implement.

## 8. No silent scope creep

A feature branch may only touch what its spec/plan/tasks describe. Anything
else must be necessary, documented, and justified in the PR description.

## 9. Human as final architect

The human is the final authority on: engine vision, major architecture,
trade-offs, priorities, scope, roadmap, and irreversible decisions. Agents
are responsible for research, analysis, implementation, tests, documentation,
validation, problem detection, and technical proposals — not unilateral
architectural authority.

## 10. Mandatory clarification rule

An agent must never invent a decision when multiple reasonable
interpretations exist and the choice could plausibly affect architecture,
public API, memory/threading model, dependencies, asset/serialization
format, or the roadmap. In that situation, the agent stops and asks,
grouping independent questions, with context, options, and a recommendation
when it has one. See `AGENTS.md` for the full question-priority rules.

## Amending this document

Amendments require an explicit human decision, a version bump, a dated
changelog entry below, and (for anything touching Section 3) a
corresponding ADR.

### Changelog

- 1.0.0 (2026-08-18): Initial constitution.
- 1.1.0 (2026-10-06): Human-authorized audit remediation; clarify
  tool-agnostic OMP/OpenCode adapters, task-evidence/checkpoint ownership,
  and task versus feature closure. ADR-0012 records the protocol decision.
- 1.2.0 (2026-10-13): Human-authorized one-PR-per-task delivery and exact
  selection "Durable GitHub evidence release" in 0017:T006. Qualify late
  native receipt/snapshot ownership under ADR-0015; preserve all acceptance,
  approval, current-head protected CI, merge and cleanup gates.
- 1.3.0 (2026-10-15): Human-delegated simplification of delivery evidence
  ("You can chose if it is necessary or not to keep the evidences ... and you
  can relax other things if you judge them not so essential"). The ADR-0015
  evidence release, archive and `delivery.json` are no longer required; delivery
  is recorded as a ledger line and verified with `gh pr view`/`gh run list`.
  All approval, acceptance, review, DoD, protected-CI, exact-head merge and
  one-task-per-`/next` gates are unchanged.
- 1.4.0 (2026-12-03): Human-approved move from Oh My Pi/OpenCode to Claude
  Code (audit plan E, "Oui, cet ordre"). `.omp/` and `opencode.json` are
  removed; the `/next` protocol moves unchanged to `.claude/commands/next.md`
  and the OpenCode agent roles to `.claude/agents/`. No rule, gate or
  ownership changes.
