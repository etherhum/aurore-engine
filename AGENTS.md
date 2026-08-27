# AGENTS.md — Operating manual for AI agents working on Aurore

This file is generic on purpose: it must be usable by any AI coding tool
(opencode, Claude Code, Cursor, GitHub Copilot in JetBrains/CLion, etc.).
Tool-specific wiring (opencode subagents, skills, commands) lives under
`.opencode/` and mirrors the rules here — it does not replace them.

Read this file, `.specify/memory/constitution.md`, and `PROJECT_STATUS.md`
before doing anything non-trivial. Do not assume conversation memory is
sufficient. The repository is the source of truth (Constitution, Section 4).

## 0. Before any significant task

Read, in order:
1. `AGENTS.md` (this file)
2. `.specify/memory/constitution.md`
3. `PROJECT_STATUS.md`
4. `ROADMAP.md` / the current milestone in `MILESTONES.md`
5. The feature's `spec.md`
6. The feature's `plan.md`
7. The feature's `tasks.md`
8. Relevant ADRs in `docs/decisions/`
9. Relevant skills/agent files under `.opencode/`

## 1. Core workflow (spec-driven)

```
ROADMAP -> MILESTONE -> FEATURE -> SPEC -> PLAN -> TASKS -> IMPLEMENT
   -> TEST -> REVIEW -> CONVERGE -> UPDATE DOCS -> NEXT TASK
```

Never work from "continue the engine" or "implement whatever's next and
interesting". The next task is determined by the roadmap's dependency graph
and the current milestone's task list — see `PROJECT_STATUS.md` for
"Next allowed tasks".

For large features, use "spec of specs": each feature under
`.specify/specs/<NNNN>-<slug>/` gets its own `spec.md`, `plan.md`,
`research.md`, `checklist.md`, `tasks.md`. Keep each feature small enough to
stay understandable in one sitting.

## 2. Tasks

Tasks must be small, atomic, dependency-ordered, and each one should be
understandable, testable, reviewable, revertible, and scoped. Avoid
"implement the entire X system"; prefer a chain of narrow tasks.

This applies during execution, not just at planning time: if a task or
a group of tasks turns out to be larger/riskier than it looked when
written down (e.g. touches many files, mixes unrelated concerns, would
produce a very large diff, or is hard for a single agent/subagent call
to keep coherent), split it further before implementing rather than
pushing through as one giant change. When delegating to subagents
(opencode Task tool or equivalent), prefer several smaller, clearly-
scoped delegations over one large one covering an entire milestone —
this keeps each step reviewable and makes partial progress safe to
commit incrementally.

## 3. Convergence

After implementing a feature, explicitly compare Codebase vs Spec vs Plan vs
Tasks. Look for missing functionality, incomplete implementation,
architecture drift, untested requirements, undocumented behavior, stray
TODOs, and regressions. Fix gaps before declaring the feature DONE.

## 3bis. Human demo step

At the end of every milestone (and any other point where a visible,
runnable result exists — a sample, a tool, a benchmark), the agent must
tell the human whether a self-demo is possible, and if so, exactly how
to run it themselves: which executable/sample, from which directory,
what to expect (window, log output, RenderDoc capture, benchmark
numbers), and any caveats (e.g. requires a real GPU, Debug vs Release
behavior differences). If no meaningful demo is possible yet (e.g. a
docs-only or pure-refactor change), say so explicitly rather than
staying silent. This is the project's stand-in for a product owner
demo — the human is both the stakeholder and, unlike a typical PO, can
run/inspect anything directly (build, debugger, RenderDoc, profiler),
so give enough detail for that.

## 4. Documentation update rule

After any significant change, check whether these need updating (it is fine
if none do, but the check must happen):
`PROJECT_STATUS.md`, `FEATURES.md`, `ROADMAP.md`, the feature's spec/plan/
tasks, ADRs, architecture docs, research docs, performance baselines,
`docs/known-issues.md`, `docs/technical-debt.md`.

## 5. Architectural decisions (ADRs)

Any significant technical decision gets an ADR in `docs/decisions/` named
`ADR-NNNN-slug.md` with: Context, Problem, Options, Decision, Consequences,
Rejected alternatives, Future reconsideration criteria. See
`docs/decisions/ADR-0000-template.md`.

## 6. Research-first

For any non-trivial technology decision: research before deciding. Priority
of sources: official docs/spec > official repo > peer-reviewed papers >
GDC/SIGGRAPH/technical conference talks > official engineering blogs >
credible community analysis. Prefer recent sources for fast-moving topics
(graphics APIs, tooling, AI agent workflows). Record findings in the
feature's `research.md`.

## 7. Human approval gates

Agents are autonomous for: local implementation, tests, documentation,
local refactoring, debugging, boilerplate, and small *measured*
optimizations.

Human approval is REQUIRED before: changing architecture, changing the
constitution, large roadmap changes, changing public API, changing renderer
architecture, changing the memory model, changing the threading model,
adding a major new dependency, migrating a core technology, changing an
asset/serialization format, or removing an important system.

## 8. Question priority

- CRITICAL (ask immediately): architecture, renderer, API, data model,
  threading, memory, dependencies, asset formats, serialization,
  long-term compatibility, roadmap.
- IMPORTANT (ask before proceeding far): tooling, editor architecture,
  testing strategy, CI, performance targets.
- NON-CRITICAL (do not ask, follow project conventions): naming,
  formatting, minor implementation details.

Research before asking: check docs, ADRs, prior decisions, and analyze
consequences first. Only ask if the answer genuinely cannot be determined
objectively from the repository.

## 9. Agent safety — never do these

Never: mass-delete files without approval, disable tests to make a feature
pass, disable Vulkan validation to hide an error, silently remove a feature
from the roadmap, modify an ADR without justification, ignore a failing
test, ignore a benchmark regression, add an arbitrary dependency, modify
systems out of scope for the current task, or declare a feature DONE
without convergence + validation.

## 10. Agent specialization (see `.opencode/agent/`)

Agents/subagents communicate through repository artifacts (specs, ADRs,
status, tasks, reports) — not through implicit conversation memory. Each
specialized agent has a defined scope, allowed files/modules, forbidden
actions, required reading, and validation requirements. See individual
files under `.opencode/agent/`.

## 11. Git workflow

```
Issue -> Spec -> Plan -> Tasks -> Feature branch -> Implementation
  -> Tests -> Review -> CI -> Merge
```

Commits are small, atomic, explicit, and revertible. No giant commits.
Branch naming: `feature/<feature-id>-<slug>`, `fix/<slug>`, `chore/<slug>`.

Enforced starting 2026-08-25 (M3 onward). Prior history (M0-M2, all
commits directly on `main`) is left untouched — no rebase/force-push to
"fix" past commits or branches.

### Commit message convention (Conventional Commits)

Format: `type(scope): short summary` (imperative, lowercase summary, no
trailing period), optionally followed by a blank line and a longer body
explaining the "why" and anything notable (decisions confirmed, tests
run, files of note).

Types: `feat` (new capability), `fix` (bug fix), `docs` (docs-only
change), `chore` (tooling/build/deps/CI, no source behavior change),
`test` (tests only), `refactor` (no behavior change), `perf` (measured
performance change).

Scope: the module/area touched, e.g. `rhi`, `platform`, `core`, `ci`,
`docs`, `m3`, or a spec ID like `0003-rendering-foundation` when a
commit is scoped to one feature spec.

Examples:
- `feat(rhi): implement Vulkan swapchain recreation on resize`
- `fix(platform): assign hwnd_ during WM_NCCREATE to avoid null-hwnd race`
- `docs(m2): close milestone, record RenderDoc capture`
- `chore(ci): pin vcpkg baseline to match vcpkg.json`

### Branch workflow

Starting with M3, every non-trivial feature/fix/chore gets its own
branch (`feature/000X-slug`, `fix/slug`, `chore/slug`), pushed and
opened as a PR against `main` (solo-dev PRs are fine — the point is CI
running on the branch and a recorded review step, per Section 1's
workflow), even without another human reviewer. Trivial one-line docs
fixes may go directly to `main` at the agent's discretion.

## 12. Definition of Done

See `.specify/memory/constitution.md` Section 6. Non-negotiable.

## 13. Toolchain quick reference

See `docs/setup/toolchain.md` for the full, versioned toolchain. Summary:
Visual Studio 2026 (MSVC v145, C++23 via `/std:c++23preview`), Clang 20.x as
secondary compiler, CMake + Ninja + CMake Presets, vcpkg manifest mode,
Vulkan SDK 1.4.35x, RenderDoc, Tracy, Catch2.
