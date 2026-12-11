# AGENTS.md — Operating manual for AI agents working on Aurore

This file is generic on purpose: it must be usable by any AI coding tool
(Claude Code, Cursor, GitHub Copilot in JetBrains/CLion, etc.).
Claude Code is the primary tool (since 2026-12-03); its adapters live under
`.claude/` (`commands/next.md`, `agents/`, `settings.json`) and `CLAUDE.md`.
They mirror the rules here and never replace the tool-agnostic project memory.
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
not the entire documentation tree. The original brief (`start.md`) and the
evidence zips were removed on 2026-12-03 and remain in Git history.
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
`.claude/commands/next.md`'s protocol. Other tools may read that Markdown
directly; slash-command discovery is not required to understand it.

`PROJECT_STATUS.md` owns the selected execution checkpoint;
`MILESTONES.md` owns the ordered milestone/maintenance index and
dependencies; feature `tasks.md` owns atomic task state and evidence.
Recover an interrupted task's validation/publication before selecting
another. Under [ADR-0015](docs/decisions/ADR-0015-single-pr-task-delivery.md)
(2026-10-15 amendment), verify with `gh`/git, no downloads, that the selected
task's PR is MERGED at its reviewed head with a successful run and that its
branch is cleaned up; a committed `[v]` publication snapshot stays truthful at
its revision. Only verified acceptance, current CI, exact-head merge and
owned cleanup permit treating it as delivered. A `[v]` task whose PR is not
merged pins the same task in publication, never skips it.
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
`.specify/templates/task-template.md`. `/next` executes one task, or one batch
of up to three consecutive *light* tasks in a single PR (definition and limits
in `.claude/commands/next.md` section 3 and the ADR-0015 2026-10-15 batching
amendment); heavy tasks always run alone. Explicit human maintenance batches
may contain independent tasks.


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

## 10. Agent specialization (see `.claude/agents/`)

Agents/subagents communicate through repository artifacts (specs, ADRs,
status, tasks, reports) — not through implicit conversation memory. Each
specialized agent has a defined scope, allowed files/modules, forbidden
actions, required reading, and validation requirements. See individual
files under `.claude/agents/` (Claude Code subagents).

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
final CI, retain its committed publication snapshot and record late failures
in the PR conversation and next ledger update, not a new commit or PR.
Never force-push or bypass protection. The 2026-10-12 human-approved delivery
policy (ADR-0014),
with the 2026-10-13 single-PR amendment (ADR-0015, simplified 2026-10-15), authorizes native
exact-reviewed-head merge without final human merge approval after local
acceptance, required human/GPU approvals, review and applicable protected CI.
Complete the same task's owned cleanup without another end approval.
Missing/failed CI, merge or cleanup is not completion; this authority never
waives another gate.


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

ADR-0015 requires one owned draft-to-Ready-to-MERGED PR per task, or per batch of light tasks.
Put code/contracts/local acceptance evidence and the actual PR reference in
that PR's ledger before final CI. After final CI, do not mutate the reviewed
source head to append CI/merge/cleanup proof. Any necessary implementation
correction invalidates that finalization and requires draft/head observation,
acceptance/review and fresh applicable current-head CI again. Never copy
statuses onto a new head.

Nothing is published after merge: no evidence release, tag, archive or receipt
(removed by the 2026-10-15 ADR-0015 amendment; older `evidence-*` releases are
historical). The delivery record is one ledger line folded in by the next
ordinary task: PR number, reviewed head, merge commit, CI run id/conclusion,
verified with `gh pr view`, `gh run list --commit` and branch-absence checks.
An unmerged `[v]` task keeps the same PR in publication (never a receipt/
closure/recovery bookkeeping PR or direct main commit) and no other task starts.
For the last task or milestone, a merge does not supply convergence or GPU
acceptance; refresh rollups only for actually completed contracts and never
create an extra closure PR.

## 12. Definition of Done

See `.specify/memory/constitution.md` Section 6. Non-negotiable.

## 13. Toolchain quick reference

See `docs/setup/toolchain.md` for versioned tools and executable quality
commands; `docs/setup/windows.md` for the developer environment. Do not
copy tool versions into agent instructions or infer validation from
installed-tool presence.

## 14. Code map and context budget

Added 2026-10-16 as a navigation aid for agents with a limited context window
(about 200k tokens). It changes only *how* to find and read things. It does not
change `/next`, task selection, task states, approval gates, delivery, the
reads that section 0 requires or any ADR; on any conflict, sections 0-13, the
constitution and `.claude/commands/next.md` win. Sizes are approximate (about
3.5 characters per token, measured 2026-10-16) and drift; recount rather than
trust them.

### 14.1 Module map (direct `target_link_libraries` links)

| Module (`engine/<m>`, target `aurore_<m>`) | Links to | Approx. C++ tokens |
|---|---|---|
| `core` | spdlog, glm | 4k |
| `platform` | core, Win32, GameInput (private; gamepads since 0030:T002) | 10k |
| `input` | core, platform (named actions; added by 0030:T001, ADR-0027) | 1k |
| `physics` | core, Jolt (no ecs/rhi) | 6k |
| `rhi` | core, Vulkan, VMA; `rhi/vulkan/src` is the backend | 64k (API 9k, backend 55k) |
| `render_graph` | rhi | 5k |
| `shader_system` | core, nlohmann_json | 12k |
| `materials` | core, rhi, shader_system, render_graph | 2k |
| `lighting`, `shadows` | core, rhi, render_graph | 1k, 3k |
| `scene_renderer` | core, rhi, lighting, shadows; shader_system private (no ecs/scene/assets/editor) | about 7k (added by 0021:T001a) |
| `assets` | core, rhi, materials (since 0022:T002), nlohmann_json; private: stb_image header (decode only, the implementation unit stays in rhi) and mikktspace (tangents, since 0022:T003) | about 33k |
| `ecs` | core, assets, physics (reaches materials/rhi/render_graph/shader_system transitively; no direct materials link since 0022:T004) | 8k |
| `scene` | core, ecs, nlohmann_json | 6k |
| `simulation` | ecs, scene, physics, input (no editor/ImGui/renderer; added by 0029:T001, ADR-0026; tick clock since 0030:T001a, ADR-0027) | 3k |
| `editor/` | `aurore_engine` umbrella, imgui, imguizmo | about 112k (392 KB, 66 files, recounted 2026-11-09 after M21) |
| `samples/`, `tests/`, `shaders/` | umbrella | 43k, about 229k (801 KB), about 13k (recounted 2026-11-09) |

The umbrella member list is explicit in `engine/CMakeLists.txt` (a new module
needs `add_subdirectory` and umbrella wiring). `docs/architecture/overview.md`
is the navigation page to current contracts; the ADR index is `docs/decisions/`.

### 14.2 Conventions

- C++23, namespace `aurore::<module>`, one static library per module, strict
  warnings as errors on project targets (`aurore_compiler_options`).
- Tests are Catch2 cases in `tests/test_<subject>.cpp`. The test list in
  `tests/CMakeLists.txt` is explicit (no glob): a new test file must be added to
  `add_executable(aurore_tests ...)`. `tests/null_device.hpp` and
  `tests/counting_device.hpp` are the RHI fakes for CPU tests.
- Keep ImGui out of testable editor logic (`editor/menu_bar.*`, `asset_import.*`,
  `asset_resolution.*` are ImGui-free; the draw code is in separate files).
- New behavior needs behavioral tests; GPU/UI behavior needs a live run on the
  real editor with logs (KI-0001: no GPU in CI).

### 14.3 Commands (details and versions: `docs/setup/toolchain.md`)

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
./scripts/verify_quality.ps1 -Check Format
pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json
& .\build\msvc-debug\editor\aurore_editor.exe --project <copy of projects/Sandbox>
```

Sanitizer presets are `clang-asan` and `clang-ubsan`; Tidy uses `clang-analysis`
(toolchain doc). Use a temp copy of `projects/Sandbox` for live runs: imports
write into the project.

### 14.4 Reading budget

- Find, then read: `grep` a symbol, then read a line range. Do not open whole
  files over about 400 lines; use `file:A-B` ranges.
- Ledgers and status files contain single lines of several KB (for example task
  Evidence lines in `tasks.md`, the Resume line in `PROJECT_STATUS.md`). Locate
  a task with `grep -n "^- \[" tasks.md`, then read only its range and the
  `Read:` line, which is the task's read set. Do not widen it without a reason.
- `PROJECT_STATUS.md`: the Execution checkpoint block at the top and the
  "Next allowed action" at the end are authoritative; the dated paragraphs
  between them are history, read conditionally (section 0). Older history is
  archived verbatim in `docs/history/` (status before 2026-12-01, milestone
  records M0-M15); do not read it unless a cited record requires it. When the
  dashboard grows past about 20 KB again, archive the oldest dated paragraphs
  there the same way.
- Do not read other features' `.specify/specs/**` unless the active task, the
  prerequisite/delivery check or a cited anchor requires that record, and never
  read `MILESTONES.md` or `docs/decisions/*` in full: use the execution index and
  the ADRs named by the task.
- A normal `/next` start-up (instructions, constitution, checkpoint, index, full
  spec, selected task) costs roughly 40-60k tokens; plan the code reading
  around that. Delegate independent reads/reviews to read-only subagents rather
  than loading everything into one context.

### 14.5 Coupling hotspots (read these deliberately)

- Included by many files (counted over engine, editor, samples and tests):
  `ecs/components.hpp` (29), `scene/scene.hpp` (24), `core/logging.hpp` (23),
  `ecs/registry.hpp` (23), `assets/asset_id.hpp` (17), `ecs/view.hpp` (17),
  `rhi/device.hpp` (15), `assets/asset_manager.hpp` (14) and
  `editor/edit_history.hpp` (9 editor includers; 14 with tests). Changing one
  needs a `grep` of its includers.
- Wiring hubs: `editor/main.cpp` (1067 lines on 2026-11-09, includes many project headers;
  recount) and the sample `main.cpp` files (`samples/lighting_demo/main.cpp`, 581
  lines, keeps the render-graph scheduling; the light-culling/cascade-shadow
  orchestration lives in `engine/scene_renderer`, shared with the editor).
- Large single files: `engine/assets/src/gltf_mesh_importer.cpp` (943 lines),
  `engine/rhi/vulkan/src/vulkan_descriptors.{hpp,cpp}`, `vulkan_resources.cpp`,
  `vulkan_device.cpp`, `shaders/textured_mesh.frag.slang`.
- Known contract traps: push constants are full at 128 B (KI-0004); the RHI
  has `bind_vertex_buffer` plus the additive `bind_vertex_buffers` (the scene
  renderer binds three streams, 0021:T001); the scene schema
  is version 5, with versions 1-4 migrated on load, terrain data in `.r16`/`.splat` and vegetation instances in `.veg` sidecar files, and the fog drifting with the root `wind` (`scene_migration.hpp`, ADR-0009, ADR-0033, ADR-0034, ADR-0035, ADR-0037, KI-0008); the scene renderer's views
  are reverse-Z (depth cleared to 0, `Greater`; shadow maps keep standard depth; CPU math keeps
  `core::perspective`, ADR-0036); the editor viewport pass
  is a direct command pass with manual transitions (KI-0003); device-global
  light/shadow/cluster state lives in `rhi::Device`; `MaterialParams` (64 B) is a fifth
  hand-kept layout (C++, Slang, stride constant, reflection test), `TerrainParams` (224 B, set 0
  binding 17, `scene_logic.hpp`/`terrain_params.slang`) a sixth, `VegetationParams` (656 B since the grass block, set 0
  binding 18, `vegetation_logic.hpp`/`vegetation_params.slang`, 0038:T003/T003b) a seventh; the stored
  plants and the generated grass (`grass_logic.hpp`) draw through `CommandList::draw_indexed_indirect` from GPU-written buffers; textures (1024) and
  materials (256) are capped with no unload (KI-0010, ADR-0021).

### 14.6 Work slices (one task still touches one slice, plus its callers)

| Slice | Directories | Typical read |
|---|---|---|
| Vulkan backend | `engine/rhi` | 70k with tests |
| Render graph, materials, lighting, shadows, shaders | `engine/render_graph`, `materials`, `lighting`, `shadows`, `shaders/` | 35k |
| Scene data | `engine/ecs`, `engine/scene` | 27k |
| Assets | `engine/assets`, `tests/test_gltf_import.cpp`, `test_asset_*` | 49k |
| Physics | `engine/physics`, `engine/simulation`, `tests/test_physics_*` | 22k |
| Editor | `editor/`, `tests/test_editor_*` | about 100k |
| Platform and shader system | `engine/platform`, `engine/shader_system` | 20k |
| State and docs | `.specify`, `PROJECT_STATUS.md`, `MILESTONES.md`, `scripts/*.ps1` | on demand |

A task that crosses slices (for example the M19 renderer, which spans the
render-graph/lighting slice, the Vulkan backend and the editor) should split its
reading with read-only subagents and keep one integrating owner.
