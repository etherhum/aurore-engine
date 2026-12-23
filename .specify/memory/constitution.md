# Aurore Engine — Constitution

Status: ACTIVE
Version: 2.3.0
Last updated: 2026-12-23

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
- Primary platform: Windows 11. M46 adds Apple Silicon macOS as a secondary
  development and portable CPU test target (ADR-0001 and ADR-0047).
- Graphics APIs: Vulkan on Windows and Metal on macOS, behind one RHI abstraction.
  No gameplay/engine code may call either directly (see ADR-0003 and ADR-0051).
- Build system: CMake + CMake Presets + Ninja. Package manager: vcpkg
  manifest mode as the default source of third-party dependencies (see
  ADR-0002).
- Source control: Git + GitHub. The public repository is MIT licensed; the
  history before publication stays in a private archive (see ADR-0049).
- Physics: abstraction over a pluggable backend; initial backend is Jolt
  Physics (see ADR-0004).
- AI workflow: tool-agnostic spec-driven development; the protocols, roles and
  procedures live once under `.agents/`, and each tool (Claude Code through
  `.claude/` and `CLAUDE.md`; Codex, opencode, Cursor and Copilot through
  `AGENTS.md`) has only an adapter (see ADR-0005, ADR-0012 and ADR-0041). No tool session or adapter owns product/architecture truth.

Any change to a decision in this section is an **architecture change** and
requires the process in Section 7.

## 4. Repository is the memory

The conversation with any AI agent is NOT the project's memory. The
repository — code, docs, ADRs, specs, status files and the PR/merge history
recorded in task ledgers — is the source of truth. Any agent or human must be
able to recover actual delivery after months away without being told. A task is
delivered when the PR that carries its own `[x]` state and evidence is MERGED at
its reviewed head with a passing `quality-gate`. Only merged work reaches `main`,
so `main` never claims unmerged work. Delivery facts (merge commit, CI run) are
read from GitHub when needed, never copied by hand (ADR-0039).

## 5. Document ownership (no duplication of truth)

| Document | Owns |
|---|---|
| `constitution.md` (this file) | Fundamental, rarely-changing rules |
| `AGENTS.md` | Operational rules for AI agents |
| `ROADMAP.md` | Long-term direction, phases, dependency graph |
| `MILESTONES.md` | Milestone index, dependencies, scope and exit criteria; the index `State` column is generated from the ledgers |
| `FEATURES.md` | Global feature catalog with stable IDs; checkboxes generated from the ledgers |
| `PROJECT_STATUS.md` | Generated execution checkpoint, plus human-written pending decisions, blockers and notes |
| `docs/decisions/ADR-*.md` | Individual architecture decisions |
| `.specify/specs/<id>/spec.md` | Requirements for one feature |
| `.specify/specs/<id>/plan.md` | Implementation design for that feature |
| `.specify/specs/<id>/tasks.md` | Task definitions, state and concise evidence, completed in the task's own PR |
| `.specify/specs/<id>/research.md` | Research backing the feature's decisions |
| `docs/technical-debt.md` | Registry of known technical debt |
| `docs/known-issues.md` | Registry of known bugs/limitations |
| `docs/performance/*.json` | Performance baselines |
| `docs/architecture/overview.md` | Navigation to current contracts; no competing decisions |
| `.agents/protocols/next.md`, `objective.md` | The one-task execution and objective-planning protocols, for every agent tool (`.claude/commands/` holds Claude Code's adapters) |

Generated content is never edited by hand; the offline checker enforces this.

If two documents disagree: stop, identify the owning document, fix the
others, and write/update an ADR if the disagreement stems from an
architectural decision.

## 6. Definition of Done

A feature is DONE only when, as applicable to that feature:

- Implementation complete and matching its spec/plan.
- Tests added and passing (unit/integration/system as relevant).
- Static analysis (clang-tidy) passing with no unexplained suppressions.
- Formatting (clang-format) passing.
- ASan and changed-file analysis passing on each applicable platform for code PRs.
  Shared and unknown changes require both platforms (ADR-0048). Documentation-only
  PRs retain the state checks and protected gate. Require the full Windows matrix
  (including Release, UBSan and full clang-tidy) plus Mac Debug, Release, ASan
  and full analysis in daily runs and before milestone convergence.
- Vulkan validation layers and Metal API validation clean on each backend the
  change affects (rendering features) with no ignored warnings.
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
A task is complete when its own PR is MERGED at the reviewed head with a passing
`quality-gate` and owned cleanup is done; an unmerged or failed PR leaves the task
incomplete on `main`. Feature/milestone closure still requires every applicable
DoD, a passing full-matrix run on the converging head and recorded final
convergence.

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

For an objective planned through `/objective`, the human approves its design
decisions in one batch. Agents then execute within that batch and stop for
approval on any material deviation, destructive or irreversible action, or
decision outside it.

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
- 2.0.0 (2026-12-11): Human-approved workflow v2 (ADR-0039, 0040:T000, "Approuver
  tel quel (Recommandé)"): same-PR completion replaces the `[v]` snapshot and the
  fold-forward record; generated state; one decision batch per objective; per-PR
  CI with a daily (at PC start) and pre-convergence full matrix. Approval classes,
  exact-head protected merge, GPU/UI acceptance and convergence are unchanged.
  Installed in stages: sections 4, 5 (`tasks.md` row) and 6 (completion paragraph)
  by 0040:T001; the remaining section 5 rows by 0040:T002; the section 6 sanitizer
  bullet by 0040:T003; section 9 and the `/objective` row by 0040:T004 (complete).
- 2.1.0 (2026-12-21) Human approval “ok je valide” in 0047 D1 and D6.
  Section 3 adds arm64 macOS alongside primary Windows (ADR-0047). Section 6
  defines platform-specific checks at the tested CI cutover (ADR-0048).
  Real hardware checks and protected merge remain mandatory where applicable.
- 2.2.0 (2026-12-21) Human decision to publish the project under the MIT license
  (“Un commit par jalon”, “MIT”, “etherhum”, “Garder, mais ranger”). Section 3 replaces
  the private-repository line (ADR-0049). No gate or approval class changes.
- 2.3.0 (2026-12-23) Human approval "Amend it (Recommended)" in 0048 D7. Section 3
  names Metal on macOS beside Vulkan (ADR-0051). Section 6 asks for clean Metal API
  validation and drops the wording about the past CI cutover. No gate is removed.
