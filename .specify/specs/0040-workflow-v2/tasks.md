# Tasks: 0040 - Workflow v2

Milestone: M39
Feature-ID: F4001
Status: COMPLETE (2026-12-12: converged by 0040:T005, which ran the first `/objective` for M40-M41; opened 2026-12-11 by 0040:T000)

## Shared task contract

- **States** follow [the atomic template](../../templates/task-template.md).
- **Order:** T000, T001, T002, T003, T004, T005.
- **Minimum common read:** the injected repository instructions; the constitution; PROJECT_STATUS's checkpoint; the MILESTONES execution index; spec.md; the selected task; ADR-0038 (with its amendment); after T000, ADR-0039.
- **Before successor execution:** verify the predecessor's delivery. Until T001 lands same-PR delivery, the current fold-forward rule applies.

## Atomic tasks

- [x] T000 — Define workflow v2 and obtain the human's approval of its texts.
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
  Evidence: 2026-12-11, branch `feature/0040-workflow-decision` from main `754ea1b`, documentation only.
  - **Predecessor delivery:** 0039:T001 (PR#257) verified with `scripts/verify_delivery.ps1 -Pr 257` (delivered: true) and folded; M38 and F3901 are COMPLETE; M39 is open.
  - **Before-baseline:** `/next` start-up reads about 29.5k tokens (103 KB); CI takes 7-10 min per code PR and about 1 min per documentation PR (`gh run list`).
  - **Texts:** [ADR-0039](../../../docs/decisions/ADR-0039-workflow-v2.md) and [protocol-texts.md](protocol-texts.md).
  - **Human's answers:** "Approuver tel quel (Recommandé)"; full matrix "au demarrage du pc", with a macOS concern (Decisions 5 and 10); "L'agent, toi à la fin (Recommandé)". ADR-0039 is ACCEPTED.
  - **Checks:** the checker reports consistent; links resolve.
  PR: [#258](https://github.com/etherhum/aurore-engine-archive/pull/258) (sole owned PR).
  Publication: delivered — PR#258 reviewed `4c6cbd501276cd9fd2ea8d28c0d6fc07862236e1` MERGED at `29fc8058cc59f19abf6f0d928c122b3b2645bdcb`; workflow `CI` run `48886780688` success including `quality-gate`; branches deleted (`scripts/verify_delivery.ps1 -Pr 258`, 2026-12-11, folded by 0040:T001, the last fold-forward record under ADR-0039).

- [x] T001 — Deliver tasks in their own PR with one command.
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
  Evidence: 2026-12-11, Windows 11, PowerShell 7, branch `feature/0040-same-pr-delivery` from main `29fc805`.
  - `scripts/deliver.ps1` (prepare, Ready, exact-head gate wait, `--match-head-commit` merge, cleanup) and `scripts/test_deliver.ps1`: 7 fixture cases pass (bare origin plus a fake `gh`): happy path, draft reuse, prepare then deliver, failed gate exits 2 without merging, refusal from main, dirty tree, missing title.
  - The delivery texts are installed: `next.md` sections 2, 5, 7, 8; AGENTS.md sections 1, 2, 11; the task template; constitution 2.0.0 sections 4, 5 (the `tasks.md` row) and 6; amendment lines in ADR-0012, ADR-0014 and ADR-0015; the ADR-0039 implementation note (`-Prepare`). CI gains the `opened` trigger and runs the delivery fixtures.
  - `test_project_state.ps1` 49 pass, `test_ci_change_scope.ps1` 58 pass, the checker reports consistent and ready. This PR is itself delivered by `deliver.ps1` (acceptance).
  PR: [#259](https://github.com/etherhum/aurore-engine-archive/pull/259) (sole owned PR).

- [x] T002 — Generate the status, index and rollups, and lint evidence length.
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
  Evidence: 2026-12-12, Windows 11, PowerShell 7, branch `feature/0040-generated-state` from main `938b407`.
  - `scripts/update_state.ps1` derives the index `State` column, the `Feature-ID` FEATURES boxes and the PROJECT_STATUS checkpoint and next action; `-Check` is date-insensitive. `scripts/test_update_state.ps1` has 7 fixture cases, all passing (including keeping the completed task in `publication`).
  - The checker fails lines over 800 characters in ledgers 0040 and later; 2 new fixture cases; `test_project_state.ps1` 51/51.
  - CI's `project-state` job runs `update_state.ps1 -Check` and the new fixtures; `deliver.ps1` refuses stale generated state.
  - PROJECT_STATUS went from 19 KB to 2 KB, with its history archived verbatim (links fixed) in `docs/history/project-status-2026.md`. Status lines over 300 characters were shortened in 70 spec/plan/tasks files (about 38k characters). Installed: constitution section 5 rows, the `next.md` sections 5 and 7 state steps, the template header, AGENTS.md 14.4.
  - The checker reports consistent; `update_state -Check` is clean; 0 new broken links.
  - Live fix: PR#260's first run `48961491204` was cancelled, because the draft push's run and the Ready run raced in one concurrency group. `deliver.ps1` now waits for the push's run before Ready and reruns a cancelled gate once on the same head; `test_deliver.ps1` 9/9.
  PR: [#260](https://github.com/etherhum/aurore-engine-archive/pull/260) (sole owned PR).

- [x] T003 — Split CI between per-PR and daily full runs, and label the tests.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R5; ADR-0038 amendment item 3; ADR-0039.
  Scope:
  - `ci.yml`: the reduced per-PR matrix, Tidy on changed files, a daily full matrix at PC start (a queued schedule plus a Windows logon dispatch, ADR-0039 Decision 5) and a manual one, a fail-closed `quality-gate`;
  - CTest labels per module;
  - `docs/setup/toolchain.md`.
  Read: common read set; ADR-0039; `.github/workflows/ci.yml`; `scripts/ci_change_scope.ps1`; `tests/CMakeLists.txt`; toolchain doc (CI section).
  Acceptance:
  - a PR run uses the reduced matrix and its `quality-gate` passes;
  - a manually triggered full-matrix run passes;
  - `ctest -L <module>` selects that module's tests;
  - the measured PR wall time is recorded.
  Validation: V-CI, msvc-debug configure, build and `ctest -L`.
  Evidence: 2026-12-12, Windows 11, PowerShell 7, branch `feature/0040-ci-split` from main `2548f09`, head `640a6b4`.
  - `ci.yml`: a PR builds msvc-debug and clang-asan (Tidy already limited to changed units); `schedule` (02:00 UTC, queued until the runner is online) and manual runs keep the five presets and whole-tree Tidy; the gate accepts `schedule` as a full event.
  - Per-PR run `48965337034` (PR#261): success, 6 jobs plus the gate, no Release/UBSan job; wall 11m52s, contended by the full run started 16 s earlier on the same runner (job times: Tidy 4m42s, clang-asan 1m48s, msvc-debug 1m19s). T005 measures it uncontended.
  - Manual full run `48965313852` on the same head: success, all five presets, Tidy, format, state and gate; 11m35s.
  - Labels: `tests/CMakeLists.txt` labels each test with the modules its file includes, applied at ctest time from Catch2 filename tags. msvc-debug: 1244 tests, 16 labels; `-L rhi` 188, `-LE editor` 742; `-L simulation` 127/127 and the full suite 1244/1244 pass.
  - `scripts/dispatch_full_ci.ps1` (logon dispatch, skips when a full run is pending, on main's head or under 24 h old) with 5/5 fixtures in CI; `-DryRun` on main `2548f09` would dispatch. `register_full_ci_logon_task.ps1` installs it; not registered on this PC without the human's yes.
  PR: [#261](https://github.com/etherhum/aurore-engine-archive/pull/261) (sole owned PR).

- [x] T004 — Add the objective workflow and shorten the instructions.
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
  Evidence: 2026-12-12, Windows 11, PowerShell 7, branch `feature/0040-objective-workflow` from main `e033eec`.
  - Installed: `.claude/commands/objective.md` (ADR-0039 Decision 6), `.claude/agents/planner.md`, `.specify/templates/objective-template.md`; `next.md` is protocol-texts B (51 lines, 4.3 KB from 10.5 KB) with the ADR-0039 T001/T004 implementation notes; batch limit five; constitution section 9 sentence and the `objective.md` row; AGENTS.md follows outline D (12.9 KB from 23.9 KB) with section 15 for opencode, Cursor and Copilot.
  - Code map: `scripts/update_code_map.ps1` generates the measured block of `docs/architecture/code-map.md` (module links from CMake, sizes, top includers, largest files); a second run and `-Check` report up to date. It replaced stale hand numbers (tests 2.1 MB, not 801 KB).
  - Start-up read set, same method as the T000 baseline (bytes / 3.5): AGENTS.md 3.7k, PROJECT_STATUS 0.6k, next.md 1.2k, constitution 2.8k, MILESTONES index 2.6k, spec/plan/task about 8k: about 19k tokens, against 29.5k.
  - Checker: a completed task with a pending or duplicate `PR:` line fails (fixture added, `test_project_state.ps1` 52/52); it caught T003's leftover line on main, removed here. `update_state -Check` clean, `test_update_state` 7/7, 0 broken links in the changed docs.
  PR: [#262](https://github.com/etherhum/aurore-engine-archive/pull/262) (sole owned PR).

- [x] T005 — Converge M39 by using `/objective` to prepare the M40 tooling bundle.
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
  Evidence: 2026-12-12, Windows 11, PowerShell 7, branch `feature/0040-converge-m39` from main `5f58838`.
  - Convergence (code vs spec vs plan vs tasks): R1 same-PR delivery (T001-T004 delivered this way); R2 `deliver.ps1` (9 fixtures, used for PR#259-PR#263); R3 generated checkpoint, index `State` and FEATURES boxes (the index's other columns stay hand-written, as constitution section 5 defines); R4 the 800-character lint; R5 the CI split and labels (T003); R6 `/objective` (T004, run here); R7 shorter instructions (T004); R8 below. No open gap.
  - After-measurements against the T000 baseline: `/next` start-up about 19k tokens (29.5k before); per-PR CI on code changes 5m54s (PR#261 final run) and 3m09s (PR#262), against 7-10 min.
  - First `/objective` (agent tooling): research in `0041-agent-harness/research.md`; one batch of 4 questions plus one follow-up the human asked for (storage); answers recorded verbatim in ADR-0040 (ACCEPTED) and the 0041 spec; bundles 0041 (M40, T001-T008) and 0042 (M41, T001-T009) registered as PLANNED.
  - Found while registering: no index state meant "approved, not started". Added `PLANNED`; `update_state.ps1` opens the first ready PLANNED row and names it as the successor (`test_update_state` 9/9; checker fixtures 52/52; 0 broken links).
  - Live fix: PR#263's first delivery stopped at the merge (GitHub: required `quality-gate` expected). `deliver.ps1` had accepted the gate of the manual full run on the same commit; it now counts only `pull_request` runs' gates (a new fixture; `test_deliver.ps1` 10/10).
  - Milestone end: the full matrix runs on the converging head before the merge (read from GitHub). Human demo for M39: type `/objective <goal>` or `/next`; `ctest --preset msvc-debug -L <module>`; the "Aurore full CI" logon task.
  PR: [#263](https://github.com/etherhum/aurore-engine-archive/pull/263) (sole owned PR).
