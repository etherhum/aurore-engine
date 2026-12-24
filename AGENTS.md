# AGENTS.md — Operating manual for AI agents working on Aurore

This file is tool-agnostic: Claude Code, Codex, opencode, Cursor, GitHub Copilot
and similar tools use it (section 15). The protocols, roles and procedures live
once under [`.agents/`](.agents/README.md)
([ADR-0041](docs/decisions/ADR-0041-agent-agnostic-workflow.md)); tool adapters
(`CLAUDE.md` and `.claude/` for Claude Code) only point there and never replace
the project memory. The repository is the source of truth (constitution
section 4); do not rely on conversation memory.

## 0. Before any significant task

Use instruction files the harness already injected. Read:
1. `.specify/memory/constitution.md` and the `PROJECT_STATUS.md` checkpoint;
2. `MILESTONES.md`'s execution index and the relevant `ROADMAP.md` phase;
3. the active feature's `spec.md`, the selected task records in `tasks.md` and
   their `Read:` set, and the relevant `plan.md` sections;
4. the ADRs, contracts, known issues, debt entries and source the task names.

Read research and history only when a cited record requires it. Read the set once
per invocation; re-read only changed inputs or the exact failure context. Find,
then read: grep a symbol, then read a line range (section 14).

## 1. Core workflow

```
OBJECTIVE -> RESEARCH -> ONE DECISION BATCH -> MILESTONES/FEATURES/TASKS
  -> /next per task: IMPLEMENT -> VALIDATE -> REVIEW -> SAME-PR DELIVERY -> STOP
```

- `/objective <text>` (`.agents/protocols/objective.md`) turns a human objective
  into research, ADRs, milestones and task bundles, asks every design decision in
  one batch and registers the approved bundle in one PR
  ([ADR-0039](docs/decisions/ADR-0039-workflow-v2.md) Decision 6).
- `/next`, or an unqualified "go"/"continue", runs `.agents/protocols/next.md`: one
  task, or one batch of up to five consecutive light tasks, then stop. Heavy tasks
  run alone. Other tools read that Markdown directly.
- `PROJECT_STATUS.md` holds the generated checkpoint; `MILESTONES.md` the ordered
  index; feature `tasks.md` files own task state and evidence. Generated content
  (`scripts/update_state.ps1`, `scripts/update_code_map.ps1`) is never edited by hand.
- A task's own PR marks it `[x]` with its evidence and `PR:` line; only merged
  work reaches `main`. An open PR pins its task: resume and deliver it before
  anything else. Only while `scripts/deliver.ps1` waits for its CI may the next task
  start (ADR-0039 amendment of 2026-12-23). Historical `[v]` and folded records stay as written.
- For tagged ledgers use `scripts/update_state.ps1 -Preview` after recovery.
  Add `-AfterMerge` only after confirming the publication PR merged, or while its
  delivery waits for CI. Report
  the ID and required Host. Pass only incompatible pending rows, never a
  compatible task, unmet prerequisite of the candidate, active work, approval
  or blocker. Untagged ledgers keep strict order (ADR-0048).
- `scripts/verify_project_state.ps1` (offline, on the committed snapshot) runs
  before execution. Conflicts follow constitution ownership: correct
  evidence-backed clerical errors; ask about material ones. "Newest wins" and
  precedent-based approval are forbidden.

Features live in `.specify/specs/<NNNN>-<slug>/` (`spec.md`, `plan.md`,
`research.md` when needed, `tasks.md`), from `.specify/templates/`.

## 2. Tasks

Tasks are small, atomic, dependency-ordered, testable, reviewable and revertible.
Split a task that mixes independent behavior or approval boundaries; keep closely
related code, callers, tests and docs together.

Each task has a stable ID (cross-feature `0014:T011`; keep suffixes such as
`T004b`), `Weight`, `Host` (new ledgers), `Depends on`, `Requirements`, `Scope`, `Read`, `Acceptance`,
`Validation`, `Evidence` and `PR`
(`.specify/templates/task-template.md`). States: `[ ]` pending, `[~]` in progress,
`[!]` blocked, `[x]` complete.

Evidence is one to three lines: what was checked, on which revision, the result and
what was not run (at most 800 characters per line, which the checker enforces). A build is not a GUI/GPU scenario; a serializer
test is not an editor round-trip; a screenshot is not clean-validation proof.
Missing evidence stays pending. Task completion is not feature closure.

## 2bis. Focused validation and CI

Match the effort to the risk ([ADR-0039](docs/decisions/ADR-0039-workflow-v2.md), amendment of 2026-12-24):
- **Locally:** build one Debug preset, run the affected tests once (`ctest -L <module>`)
  and exercise the changed path once. Leave the whole suite, clang-tidy and the
  sanitizers to CI, unless the change touches memory lifetime or threading.
- **Editor:** one short session, only when the interface or the image changes.
- **Measurements:** stop when the answer is clear. Repeat only if a decision depends
  on the difference. Do not investigate the tools or re-prove a fixed defect.
- **Documentation:** change only what the task makes false or a reader needs. No page,
  table or issue to show that work was done.
- Documentation-only work uses the state and link checks.

For visual impact, follow [live-editor-check](.agents/procedures/live-editor-check.md)
before opening the PR. Run the affected golden cases locally and record the results.
Shared rendering changes, uncertain visual scope and every milestone convergence
require the full local suite (ADR-0040 Decision 7, amended 2026-12-17).

CI ([ADR-0039](docs/decisions/ADR-0039-workflow-v2.md) Decision 5): each code PR
runs msvc-debug, clang-asan, macos-debug and macos-asan (the portable code on hosted
Macs), the comparison of the test cases of both hosts, changed-file clang-tidy and
formatting on both hosts (the Mac leaves the units that Windows covers to Windows), and the state checks; a PR whose files belong to one platform
(`scripts/ci_change_scope.ps1`) runs the checks of that platform; documentation-only PRs
(an explicit allowlist; unknown paths count as code) run the state checks. A
non-applicable check is not a passing test. The full matrix (five Windows presets,
three macOS presets, whole-tree clang-tidy on both hosts) runs daily, on dispatch and before a milestone
converges. Main requires the fail-closed `quality-gate`; a failed daily full run
blocks the next `/next` until fixed.

## 3. Convergence

After a feature, compare code vs spec vs plan vs tasks: missing or incomplete
behavior, architecture drift, untested requirements, undocumented behavior,
stray TODOs, regressions. Fix gaps before declaring it done.

## 3bis. Human demo

At the end of every milestone, and whenever a runnable result exists, tell the
human whether a self-demo is possible and exactly how to run it: executable or
sample, directory, expected result (window, log, RenderDoc capture, numbers) and
caveats (real GPU needed, Debug vs Release). If none is possible yet, say so.

## 4. Documentation update rule

After a significant change, check whether these need updating (the check must
happen; generated parts excluded): `PROJECT_STATUS.md` notes, `FEATURES.md`,
`ROADMAP.md`, the feature's spec/plan/tasks, ADRs, architecture docs, research,
performance baselines, `docs/known-issues.md`, `docs/technical-debt.md`.

## 5. Architectural decisions (ADRs)

Any significant technical decision gets an ADR in `docs/decisions/`
(`ADR-NNNN-slug.md`, from `ADR-0000-template.md`): Context, Problem, Options,
Decision, Consequences, Rejected alternatives, Future reconsideration criteria.

## 6. Research-first

Research before any non-trivial technology decision. Source priority: official
docs/spec > official repo > peer-reviewed papers > GDC/SIGGRAPH talks > official
engineering blogs > credible community analysis. Prefer recent sources for
fast-moving topics. Record findings in the feature's `research.md`.

## 7. Human approval gates

Three decision classes apply:
- **Autonomous:** naming, established local patterns, private helpers,
  diagnostics, scoped tests/refactoring and faithful clerical corrections
  within approved requirements.
- **Autonomous, recorded in plan/task:** reversible internal choices,
  scoped decomposition, small measured optimizations, and temporary
  workarounds with an owner and revisit condition. Record constraints,
  not a new ADR for every local choice.
- **Human approval required:** material product ambiguity or destructive
  behavior, architecture/public API/data-model changes, renderer,
  memory/threading/module ownership, major dependencies, core technology,
  asset/serialization formats or irreversible migrations, compatibility,
  security/trust boundaries, consequential performance/correctness
  tradeoffs, important-system removal, roadmap or constitution changes.

Research narrows questions; precedent never supplies approval. Do not
reopen an approved choice without relevant new evidence. Record actual
approval scope/date/reference before implementing it. A draft proposal,
"as built" note, or silence is not approval.

For an objective planned through `/objective`, the human approves its design
decisions in one batch. Agents then execute within that batch and stop for
approval on any material deviation, destructive or irreversible action, or
decision outside it.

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

## 10. Agent specialization (`.agents/roles/`)

Agents communicate through repository artifacts, not conversation memory. Each
has a scope, allowed files, forbidden actions, required reading and validation:
`planner` (research slices for `/objective`), `architect` (ADRs, roadmap shape),
`code-reviewer`, `documentation` (read-only audits), `testing`, `performance`,
`renderer` and `vulkan` (bounded implementation slices). Main keeps integration,
state and delivery.

## 11. Git workflow

Branches: `feature/<feature-id>-<slug>`, `fix/<slug>`, `chore/<slug>`; never
commit on `main`. Commits are small and atomic, in Conventional Commits:
`type(scope): summary` (imperative, lowercase, no trailing period), optional body
with the why. Types: `feat`, `fix`, `docs`, `chore`, `test`, `refactor`, `perf`.
Scope: the module or spec ID (`rhi`, `ci`, `0040`).

Before mutating, inventory HEAD, branch, staged and unstaged work; preserve
other actors' changes (unexplained staged changes block). Stage explicit paths
only, never `git add -A` or `git commit -a`. Never force-push, rebase shared
history or bypass protection.

Delivery is `scripts/deliver.ps1`
([ADR-0039](docs/decisions/ADR-0039-workflow-v2.md) Decision 2): `-Prepare` pushes
and opens a draft PR for its number; after the ledger records `[x]`, evidence and
`PR:`, a plain run marks it Ready, waits for the exact head's `quality-gate`,
merges with `--match-head-commit --delete-branch` and cleans up. The policy of
ADR-0014/0015 as amended by ADR-0039 authorizes this exact-reviewed-head merge
after local acceptance, required human/GPU approvals and review. A failed gate
means fix, commit and deliver again; statuses are never copied. One owned PR per
task or light batch. Nothing is published after merge; delivery facts are read
from GitHub, never copied into files. A merge never supplies a milestone's
convergence or GPU acceptance: the last task records them in its own PR. Close
an issue only through the PR's actual closing reference.

## 12. Definition of Done

`.specify/memory/constitution.md` section 6. Non-negotiable.

## 13. Toolchain

`docs/setup/toolchain.md` (versioned tools, quality commands, CI) and
`docs/setup/windows.md` (developer environment). Do not copy tool versions here.

## 14. Commands and reading budget

```powershell
./scripts/dev.ps1 configure                  # msvc-debug unless -Preset is given
./scripts/dev.ps1 build
./scripts/dev.ps1 test                       # or: test -Label <module>
./scripts/dev.ps1 format                     # check; tidy: Tidy on the changed files
pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json
./scripts/dev.ps1 editor -Scene <file>       # the editor on a fresh temp copy of projects/Sandbox
```

`scripts/dev.ps1` enters the x64 Visual Studio developer environment and sets
`VCPKG_ROOT` itself, from any PowerShell. On a Mac, `scripts/dev.sh configure`, `build`, `test`,
`format`, `tidy` and `editor` do the same ([macos.md](docs/setup/macos.md)). Sanitizer presets are `clang-asan`,
`clang-ubsan` and `macos-asan`; Tidy uses `clang-analysis` or `macos-analysis`. Use a temp copy of `projects/Sandbox`
for live runs: imports write into the project.

[docs/architecture/code-map.md](docs/architecture/code-map.md) holds the module
map and links, sizes, the most-included headers, the largest files, contract
traps and work slices.

- Do not open whole files over about 400 lines; read ranges.
- Ledgers and status files hold long lines: locate a task with
  `grep -n "^- \[" tasks.md`, then read only its range and its `Read:` set.
- Never read `MILESTONES.md` or `docs/decisions/*` in full; use the execution
  index and the ADRs the task names. Do not read other features' specs unless the
  task or a cited anchor requires it.
- `PROJECT_STATUS.md` is small and generated; history lives in `docs/history/`
  and Git. Add no dated paragraphs.
- Delegate independent reads and reviews to read-only subagents rather than
  loading everything into one context.

## 15. Agent tools (Claude Code, Codex, opencode, Cursor, Copilot)

Codex, opencode, Cursor and Copilot read this file natively; Claude Code reads it
through `CLAUDE.md`. The protocols are plain Markdown: a tool without slash
commands runs one by following `.agents/protocols/next.md` or
`.agents/protocols/objective.md` step by step (with the objective text for the
latter). `.agents/roles/*.md` describe roles any tool can adopt;
`.agents/procedures/*.md` are procedures (for example `live-editor-check`).
Claude Code's `.claude/commands`, `.claude/agents` and `.claude/skills` are
adapters of a few lines that point to these files. A tool-specific rule belongs
in that tool's own settings, never in a copy of these rules. A check a tool
cannot perform (a GUI step without editor piloting, before 0042:T005) stays
pending for the human; it is never assumed.
