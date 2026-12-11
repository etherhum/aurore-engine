# Tasks: 0040 - Workflow v2

Status: DRAFT (2026-12-11: prepared by 0039:T001; opened by 0040:T000)

## Shared task contract

- **States** follow [the atomic template](../../templates/task-template.md).
- **Order:** T000, T001, T002, T003, T004, T005.
- **Minimum common read:** the injected repository instructions; the constitution; PROJECT_STATUS's checkpoint; the MILESTONES execution index; spec.md; the selected task; ADR-0038 (with its amendment); after T000, ADR-0039.
- **Before successor execution:** verify the predecessor's delivery. Until T001 lands same-PR delivery, the current fold-forward rule applies.

## Atomic tasks

- [ ] T000 — Define workflow v2 and obtain the human's approval of its texts.
  Weight: heavy
  Depends on: 0039:T001
  Requirements: spec.md R1-R8 and Architecture approval boundary; ADR-0038 Decision 3 and amendment items 1-3.
  Scope:
  - ADR-0039: the workflow v2 contract;
  - the exact amendment texts: constitution, AGENTS.md, `next.md`, task template, CI policy;
  - the evidence-length limit;
  - the generated-state format;
  - a before-measurement of start-up tokens and CI time.
  - Non-goals: no implementation.
  Read: common read set; ADR-0012, ADR-0014, ADR-0015 (headers and decisions); `.claude/commands/next.md`; `.specify/memory/constitution.md`; `.github/workflows/ci.yml`; the audit section 4.5.
  Acceptance: every protocol change has the text the human approved verbatim; protections kept or dropped are listed explicitly; the human's answers are recorded exactly.
  Validation: V-DOC and documentary CI.
  Approval gate: REQUIRED. M38's verified delivery comes first. Opens the bundle (DRAFT to IN_PROGRESS).
  Evidence: pending.
  PR: pending.
  Publication: pending until MERGED.

- [ ] T001 — Deliver tasks in their own PR with one command.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R2; ADR-0039.
  Scope:
  - `scripts/deliver.ps1` and its test;
  - same-PR completion records;
  - `verify_delivery.ps1`/checker updates;
  - the approved `next.md` delivery section and ADR-0015 amendment.
  Read: common read set; ADR-0039; `scripts/verify_delivery.ps1`, `verify_project_state.ps1`, `test_project_state.ps1`; `next.md` sections 2, 5, 7, 8.
  Acceptance: this task's own PR is delivered by `deliver.ps1` with an exact-head merge and cleanup; a `/next` after it needs no fold-forward edits.
  Validation: V-SCRIPT, V-DOC, full protected CI.
  Evidence: pending.
  PR: pending.
  Publication: pending until MERGED.

- [ ] T002 — Generate the status, index and rollups, and lint evidence length.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R3, R4; ADR-0039.
  Scope:
  - a generator script with its test;
  - the checker comparing generated and committed state;
  - the evidence lint;
  - trimmed PROJECT_STATUS, MILESTONES and FEATURES, with history moved to `docs/history/`;
  - over-long ledger lines trimmed or moved to linked files.
  Read: common read set; ADR-0039; `scripts/verify_project_state.ps1`; the dashboards (located by grep, read in ranges).
  Acceptance: regenerating on a clean tree changes nothing; editing a ledger state then regenerating updates every rollup; the lint fails on an over-long line.
  Validation: V-SCRIPT, V-DOC, full protected CI.
  Evidence: pending.
  PR: pending.
  Publication: pending until MERGED.

- [ ] T003 — Split CI between per-PR and nightly runs, and label the tests.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R5; ADR-0038 amendment item 3; ADR-0039.
  Scope:
  - `ci.yml`: the reduced per-PR matrix, Tidy on changed files, a nightly and manual full matrix, a fail-closed `quality-gate`;
  - CTest labels per module;
  - `docs/setup/toolchain.md`.
  Read: common read set; ADR-0039; `.github/workflows/ci.yml`; `scripts/ci_change_scope.ps1`; `tests/CMakeLists.txt`; toolchain doc (CI section).
  Acceptance:
  - a PR run uses the reduced matrix and its `quality-gate` passes;
  - a manually triggered full-matrix run passes;
  - `ctest -L <module>` selects that module's tests;
  - the measured PR wall time is recorded.
  Validation: V-CI, msvc-debug configure, build and `ctest -L`.
  Evidence: pending.
  PR: pending.
  Publication: pending until MERGED.

- [ ] T004 — Add the objective workflow and shorten the instructions.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R6, R7; ADR-0038 amendment item 2; ADR-0039.
  Scope:
  - an `/objective` command and a planner agent definition;
  - an objective template;
  - a shorter `next.md`;
  - a shorter AGENTS.md with a generated code-map section and script;
  - notes for opencode and Cursor;
  - constitution wording as approved in T000.
  Read: common read set; ADR-0039; `.claude/commands/next.md`; `.claude/agents/*`; AGENTS.md; the constitution.
  Acceptance: the approved texts are in place; a fresh-session `/next` start-up is measured below the T000 baseline; the code map regenerates without hand edits.
  Validation: V-DOC, full protected CI.
  Evidence: pending.
  PR: pending.
  Publication: pending until MERGED.

- [ ] T005 — Converge M39 by using `/objective` to prepare the M40 tooling bundle.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R8 and Feature exit criteria; ADR-0038 amendment item 1.
  Scope:
  - Code vs Spec vs Plan vs Tasks convergence;
  - after-measurements (start-up tokens, PR CI time);
  - a real `/objective` run for the agent-tooling objective (M40-M41), with the human's one decision batch recorded and its bundle registered.
  Read: common read set; T000-T004 evidence; the audit sections 6 and 7.
  Acceptance: the before and after numbers are recorded; the M40 bundle is approved and registered; M39 has converged.
  Validation: V-DOC and documentary CI.
  Approval gate: the tooling objective's decision batch is the human's.
  Evidence: pending.
  PR: pending.
  Publication: pending until MERGED.
