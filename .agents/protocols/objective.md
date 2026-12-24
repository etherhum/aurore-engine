# Aurore /objective

Objective: the text the user gave with the request.

Turns one human objective (for example "volumetric clouds", "build on macOS",
"skeletal animation") into everything `/next` needs, with a single round of human
decisions ([ADR-0039](../../docs/decisions/ADR-0039-workflow-v2.md) Decision 6).
An empty objective is rejected. Host instructions and permissions stay binding;
the approval classes of AGENTS.md section 7 are unchanged.

## 1. State
- Read the constitution, the PROJECT_STATUS checkpoint, the MILESTONES execution index and the ROADMAP phase the objective belongs to.
- Inventory branch, HEAD and staged, unstaged and untracked changes; unexplained changes block.
- Run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`. `consistent: false` blocks.
- An open task PR is delivered first (`/next`); `/objective` starts on a clean `main`.

## 2. Research
- Restate the objective in one sentence and quote the human's words verbatim.
- Research before deciding (AGENTS.md section 6): official docs and specs first, then papers, conference talks and engineering blogs; read the affected code with grep and ranges.
- Use the `planner` agent for independent research slices (one per subsystem or question); Main owns the synthesis.
- Write `research.md` in the first new feature folder: findings with sources, measurements, constraints from existing ADRs, risks.

## 3. Draft the bundle
- Prefer work whose result can be seen or played. Infrastructure needs a named feature that it unblocks (ADR-0039, amendment of 2026-12-24).
- Shape milestones and features (`new-feature-spec` skill), each with `spec.md`, `plan.md`, `research.md` and `tasks.md`:
  - tasks follow `.specify/templates/task-template.md`: `Weight`, `Depends on`, `Requirements`, `Scope`, `Read`, `Acceptance`, `Validation`;
  - every milestone ends with a convergence task that states the human demo.
- Draft the ADR(s) (`docs/decisions/ADR-0000-template.md`) as PROPOSED.
- Record the batch with `.specify/templates/objective-template.md` in the first feature's `spec.md`.
- Commit on a branch `feature/<id>-<slug>`; nothing is registered as active yet.

## 4. One decision batch
- Ask every design decision at once: each with its options, their consequences and a recommendation (state of the art first for rendering, per the human's standing preference).
- Group questions by subsystem and keep each answerable on its own.
- Wait for the answers. Ask again only about an answer that is ambiguous or contradicts another.

## 5. Record and register
- Record the answers verbatim with the date in the batch record and the ADR(s); mark the ADR(s) ACCEPTED, or redraft and ask again if an answer changes the design.
- Register the milestones in ROADMAP and MILESTONES, the features in FEATURES, and the first task as the next selection; run `scripts/update_state.ps1`.
- Run `scripts/verify_project_state.ps1 -CheckTracked`, review the staged diff, commit, and deliver the bundle in one PR with `scripts/deliver.ps1` (`-Prepare`, then a plain run), as for a documentation task.

## 6. Report and stop
- Report the objective, the milestones and tasks created, the decisions as answered, what `/next` will run first, and what will still need the human (GPU/UI checks, demos).
- Stop. `/next` executes the bundle; it stops only for a material deviation, a destructive or irreversible action, a new dependency or format change outside the batch, a GPU/UI check that needs the human, or two failed fix cycles.
