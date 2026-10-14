# AGENTS.md — Operating manual for AI agents working on Aurore

This file is generic on purpose: it must be usable by any AI coding tool
(opencode, Claude Code, Cursor, GitHub Copilot in JetBrains/CLion, etc.).
Tool-specific adapters live under `.opencode/` and `.omp/`; they mirror
the rules here and never replace the tool-agnostic project memory.
Read this file, `.specify/memory/constitution.md`, and `PROJECT_STATUS.md`
before doing anything non-trivial. Do not assume conversation memory is
sufficient. The repository is the source of truth (Constitution, Section 4).

## 0. Before any significant task

Use applicable instruction files already injected by the harness. Read:
1. `.specify/memory/constitution.md` and `PROJECT_STATUS.md`.
2. `MILESTONES.md`'s execution index and the relevant `ROADMAP.md` phase.
3. The active feature's entire `spec.md`, selected task/prerequisite
   records in `tasks.md`, and relevant `plan.md` sections.
4. Referenced ADRs, architecture contracts, issue/debt entries, setup
   procedures and affected source/callers as needed.

Read research and historical feature/milestone sections conditionally,
not the entire documentation tree. `start.md` is historical only.
`docs/architecture/overview.md` navigates current contracts; it does not
override accepted ADRs. Tool-agent files apply only to available agents.
Do not duplicate or inline-import the complete project context.

Read the required set once per invocation; re-read only changed inputs,
newly relevant contracts or the exact failure context. Verify the selected
predecessor's native delivery once until relevant proof changes; a restarted
invocation still performs recovery. Do not re-audit unrelated completed tasks
or replay their accepted scenarios. Collect acceptance/delivery evidence once;
reuse observed proof without inventing a status cache or skipping required checks.

## 1. Core workflow (spec-driven)

```
ROADMAP -> MILESTONE -> FEATURE -> SPEC -> PLAN -> ONE TASK -> IMPLEMENT
   -> VALIDATE -> REVIEW -> COMMIT/DRAFT PR -> FINAL CI -> MERGE/CLEANUP -> STOP
```

For `/next`, or an unqualified request to "go"/"continue", execute
`.omp/commands/next.md`'s protocol. Other tools may read that Markdown
directly; OMP command discovery is not required to understand it.

`PROJECT_STATUS.md` owns the selected execution checkpoint;
`MILESTONES.md` owns the ordered milestone/maintenance index and
dependencies; feature `tasks.md` owns atomic task state and evidence.
Recover an interrupted task's validation/publication before selecting
another. Under [ADR-0015](docs/decisions/ADR-0015-single-pr-task-delivery.md),
first fetch and verify the selected task's linked
native delivery receipt and evidence assets; a committed `[v]` publication
snapshot stays truthful at its revision. Only verified acceptance, current
CI, exact-head merge and owned cleanup permit treating it as delivered.
Missing/mismatched proof pins the same task in publication, never skips it.
Otherwise choose the first incomplete task in the active ledger's declared
order. A blocked/approval task is not permission to skip ahead. Never choose
a global first unchecked historical item.

Reconcile verified late `[x]`/checkpoint facts on the next ordinary task's
branch before its readiness check, then include them in that task's sole PR.
Run `scripts/verify_project_state.ps1` before successor execution; it remains
offline and must validate the reconciled Git snapshot, not a fabricated
status cache. No bookkeeping PR or direct main update. A consistent blocked
checkpoint is valid memory, not permission to implement. Conflicts follow
constitution ownership: correct evidence-backed clerical errors; ask for
material product/architecture disposition. "Newest wins" and precedent-based
approval are forbidden.

Features use `.specify/specs/<NNNN>-<slug>/spec.md`, `plan.md`, `tasks.md`
and research when needed. Keep applicable validation/evidence in the
task ledger rather than a duplicate per-feature checklist. Reuse
`.specify/templates/task-template.md`. Explicit human maintenance batches
may contain independent tasks, but `/next` always executes one task only.


## 2. Tasks

Tasks must be small, atomic, dependency-ordered, and each one should be
understandable, testable, reviewable, revertible, and scoped. Avoid
"implement the entire X system"; prefer a chain of narrow tasks.

Split a task before implementation when it mixes independent behavior,
approval/ownership boundaries or is no longer reviewable/revertible. Keep
closely related code, callers, tests and documentation together; file count
alone or a small helper is not a reason for another task/PR. Delegations use
bounded slices of that task; Main retains integration and delivery.

Each task needs a stable local ID, objective/requirement references,
bounded scope, explicit dependencies and approval references, minimum
read set, observable acceptance, required validation, and completion
evidence. Cross-feature IDs are qualified (`0014:T011`); preserve suffixes
such as `T004b`. Checklist states: `[ ]` pending, `[~]` in progress,
`[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete.

Evidence records the actual command/scenario, revision/environment,
observed result and durable artifact/CI/approval reference. A build is
not a GUI/GPU scenario; a serializer test is not an editor round-trip;
a screenshot is not proof of clean validation. Missing required evidence
remains pending. Task completion is not feature/milestone closure.


## 2bis. Focused local validation

Human-approved 2026-10-14 in0017:T007: for routine source changes, configure/
build one relevant Debug preset (normally msvc-debug), run affected behavioral
tests and exercise the actual changed CLI/editor/GPU path. Full protected CI
still runs all applicable compiler/test/sanitizer/Tidy/Format checks once at
finalization; do not duplicate that entire matrix locally by default.
Broaden local checks for an affected compiler/Release configuration, memory/UB,
dependency/build change, diagnostic or performance risk; record the reason and
commands. Task-specific acceptance, GPU/UI scenarios, approvals and constitution
DoD remain mandatory. Explicit requirements beyond routine duplicated quality
are not waived. Documentation-only work uses state/link/contract checks, not
an engine build; instruction changes still require full protected CI.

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

Before mutation/commit, inventory HEAD, branch, staged and unstaged work.
Preserve other actors' changes; overlapping ownership or unexplained
staged changes blocks mutation/commit. Stage explicit owned paths/hunks,
never blanket staging or `git commit -a`. Before final CI, record interrupted
validation/publication in PROJECT_STATUS and resume the same task. After
final CI, retain its committed publication snapshot and capture late failures
in local/native evidence for the same release, not a new commit or PR.
Never force-push or bypass protection. The 2026-10-12 human-approved delivery
policy (ADR-0014),
with the 2026-10-13 single-PR/evidence amendment (ADR-0015), authorizes native
exact-reviewed-head merge without final human merge approval after local
acceptance, required human/GPU approvals, review and applicable protected CI.
Complete the same task's native evidence-release publication and owned cleanup
without another end approval. Missing/failed CI, merge, published receipt or
cleanup is not completion; this authority never waives another gate.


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
opened initially as a **draft** PR against `main`. Intermediate draft pushes
must not consume self-hosted CI jobs. Finalize implementation/docs/local
acceptance/review before Ready for review and arming native protected merge.
After push, require `gh pr view <number> --json headRefOid,isDraft` to show
the reviewed local HEAD while still draft before Ready for review. GitHub
may admit synchronize events asynchronously; do not combine push/Ready
without observing that head. If an older Ready run is superseded by a draft
event, record cancellation and return to draft/Ready only after the remote
head is observed, then require a fresh successful current-head run.
CI classifies the complete PR delta: documented non-executable documentation
uses mandatory state/documentation checks; code/build/dependency/CI/script/
instruction/unknown changes require the full existing matrix. Main requires
the fail-closed `quality-gate`; a nonapplicable check is not a passing test.

Use merge commits and the exact reviewed head guard; never bypass checks,
auto-rebase or force-push. Observe MERGED and remote head deletion, fetch main
and fast-forward only with a clean owned worktree, then use safe `git branch -d`
only for the owned merged branch. Preserve unrelated local changes/branches.
Native merge closes the PR; close an issue only through its actual closing
reference. Do not invent a ticket or close another actor's issue.

ADR-0015 requires exactly one owned draft-to-Ready-to-MERGED PR per task.
Put code/contracts/local acceptance evidence and the actual PR reference in
that PR; declare the same private repository's deterministic release link
(`evidence-<feature>-<task>`, e.g. `evidence-0017-T006`) in its ledger before
final CI. After final CI, do not mutate the reviewed source head to append
CI/merge/cleanup proof. Any necessary implementation correction invalidates
that finalization and requires draft/head observation, acceptance/review and
fresh applicable current-head CI again. Never copy statuses onto a new head.

Using existing maintainer native `gh` credentials outside CI, publish raw
final CI/local evidence and actual merge/cleanup proof in `evidence.zip`,
plus the schema-1 `delivery.json` outside that archive, as assets of the
dedicated non-product evidence release. The release must be prerelease,
not latest, and its tag must resolve the actual merge. Re-download the
published assets; verify native identities, current successful gate/scope/
dependencies, receipt and locally calculated archive SHA256 as documented
in ADR-0015 and `docs/setup/toolchain.md`. Keep runner `contents:read`;
do not change repository-wide immutability settings or rely solely on
expiring Actions artifacts.

Failed upload/download/hash/receipt verification keeps this task publication-
blocked. Resume that same native release, never open a receipt/closure/
recovery bookkeeping PR, commit directly to main or start another task.
Keep the committed `[v]` publication snapshot; actual completion requires
observed acceptance and all published delivery proof, not future success.
The next `/next` verifies it before selection and folds only observed late
`[x]`/rollup/checkpoint facts into the next ordinary task's PR. Preserve
historical snapshots/archives. For the last task or milestone, the receipt
does not supply convergence or GPU acceptance; refresh rollups only for
actually completed contracts and never create an extra closure PR.

## 12. Definition of Done

See `.specify/memory/constitution.md` Section 6. Non-negotiable.

## 13. Toolchain quick reference

See `docs/setup/toolchain.md` for versioned tools and executable quality
commands; `docs/setup/windows.md` for the developer environment. Do not
copy tool versions into agent instructions or infer validation from
installed-tool presence.
