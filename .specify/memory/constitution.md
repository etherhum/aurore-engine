# Aurore Engine — Constitution

Status: ACTIVE
Version: 1.0.0
Last updated: 2026-08-18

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
- AI workflow: spec-driven development executed primarily through opencode,
  documented generically enough to remain usable from JetBrains/CLion and
  other tools (see ADR-0005).

Any change to a decision in this section is an **architecture change** and
requires the process in Section 7.

## 4. Repository is the memory

The conversation with any AI agent is NOT the project's memory. The
repository — code, docs, ADRs, specs, status files — is the only source of
truth. Any agent (or human) must be able to resume the project after months
away by reading the repository alone.

## 5. Document ownership (no duplication of truth)

| Document | Owns |
|---|---|
| `constitution.md` (this file) | Fundamental, rarely-changing rules |
| `AGENTS.md` | Operational rules for AI agents |
| `ROADMAP.md` | Long-term direction, phases, dependency graph |
| `MILESTONES.md` | Concrete milestone definitions and exit criteria |
| `FEATURES.md` | Global feature catalog with stable IDs and status |
| `PROJECT_STATUS.md` | Current state: milestone, task, blockers, debt |
| `docs/decisions/ADR-*.md` | Individual architecture decisions |
| `.specify/specs/<id>/spec.md` | Requirements for one feature |
| `.specify/specs/<id>/plan.md` | Implementation design for that feature |
| `.specify/specs/<id>/tasks.md` | Atomic tasks for that feature |
| `.specify/specs/<id>/research.md` | Research backing the feature's decisions |
| `docs/technical-debt.md` | Registry of known technical debt |
| `docs/known-issues.md` | Registry of known bugs/limitations |
| `docs/performance/*.json` | Performance baselines |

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
