# ADR-0039: Workflow v2, a lighter objective-driven agent protocol

Status: ACCEPTED (2026-12-11, 0040:T000). The exact texts are in [protocol-texts.md](../../.specify/specs/0040-workflow-v2/protocol-texts.md).

Amended 2026-12-21 by [ADR-0050](ADR-0050-hosted-ci-runners.md): CI runs on GitHub-hosted runners.
Amended 2026-12-23: the next task may start while a delivery waits for CI (end of this file).
Approval evidence: the human's answers at 0040:T000 on 2026-12-11 (AskUserQuestion):
- **Protocol:** "Approuver tel quel (Recommandé)".
- **Full-matrix timing:** "J'allume mon pc a des moments aleatoires. Je pense le meilleur serait si possible au demarrage du pc. Aussi petite question mais on fera comment sur macOS une fois que le projet sera compatible et que je pourrais bosser dessus ? attention a ca". This amends Decision 5's schedule; the macOS concern becomes Decision 10.
- **Visual checks:** "L'agent, toi à la fin (Recommandé)". This confirms Decision 6: the agent runs the live GPU/UI checks itself, and the human demo at milestone end is where the human can reopen a problem.
Amends (on acceptance):
- [ADR-0015](ADR-0015-single-pr-task-delivery.md): the `[v]` publication snapshot and the fold-forward delivery record are replaced by same-PR completion.
- [ADR-0012](ADR-0012-resumable-task-protocol.md): the checkpoint is generated.
- [ADR-0014](ADR-0014-ci-task-delivery.md): unchanged in authority (exact-head native merge without a final human approval); its procedure moves into `scripts/deliver.ps1`.

Builds on [ADR-0038](ADR-0038-agentic-foundation-program.md) Decision 3 (protocol weight delegated to Claude) and its 2026-12-11 amendment: one decision batch per objective, and a reduced per-PR CI with a nightly full matrix.

## Context

The [audit](../audit/2026-12-codebase-audit.md) (section 4.5, PROC-1 to PROC-13) measured the following before-baseline at 0040:T000 (main `754ea1b`):
- **Start-up reads:** a `/next` on a code task reads about 29.5k tokens (103 KB): AGENTS.md 7.3k, PROJECT_STATUS 5.5k, next.md 3.1k, constitution 2.5k, the MILESTONES index 2.4k, a 0038-sized spec, plan, ledger header and task block about 8k.
- **CI time:** a code PR takes 7-10 min, and a documentation PR about 1 min.
- **Bookkeeping:** M33-M35 needed 10-14 PRs per milestone, about 30% of them documentation-only.
- **Duplication and lag:** delivery facts are folded one task late, and the same facts are hand-kept in five files.

## Problem

Keep what makes the protocol safe:
- approvals;
- one reviewable PR per task;
- the protected, fail-closed `quality-gate`;
- exact-head merge;
- real-hardware GPU/UI acceptance;
- convergence.

Remove what only costs context and time.

## Options

- **Delivery:**
  - (a) keep `[v]` and fold-forward;
  - (b) same-PR completion: the PR marks its own task `[x]`, and `main` only ever holds merged work (chosen);
  - (c) a bot commit after merge, rejected because it writes directly to main.
- **State:**
  - (a) hand-kept;
  - (b) generated from the ledgers by a script that the checker verifies (chosen);
  - (c) a database or tracker outside Git, rejected because the repository is the memory.
- **Approvals:**
  - (a) one gate task per milestone;
  - (b) one decision batch per objective (chosen by the human);
  - (c) none, which the constitution forbids.

## Decision

1. **Same-PR completion.**
   - Task states: `[ ]` pending, `[~]` in progress, `[!]` blocked, `[x]` complete. The `[v]` state is retired.
   - A task's PR sets its own `[x]`, its evidence and `PR: #n` before final CI. Because only merged work reaches `main`, a `[x]` on `main` is true by construction.
   - Merge commit and CI run are read from GitHub when needed (`scripts/verify_delivery.ps1`); they are never copied into files.
   - An unmerged PR is recovered by `/next`, which looks for the open PR of the selected task's branch.
   - Historical `[v]` and fold-forward records stay as written.
2. **One delivery command.**
   - `scripts/deliver.ps1 -Task <id>` runs these steps:
     1. check the staged and committed state;
     2. push once;
     3. create the PR Ready, or reuse it;
     4. observe the remote head;
     5. wait for that head's `quality-gate`;
     6. `gh pr merge --merge --match-head-commit <head> --delete-branch`;
     7. observe MERGED and the deleted remote branch;
     8. fast-forward `main` and `git branch -d`.
   - The CI workflow gains the `opened` trigger. The draft-then-Ready sequence is no longer needed because the agent pushes once at the end.
   - Every protection stays: no force-push, no bypass, no copied statuses, and a correction after a failed run needs a fresh current-head run.
3. **Generated state.**
   - `scripts/update_state.ps1` generates the following from each feature's `tasks.md` header (`Milestone:`, `Feature-ID:`, `Status:`) and task marks:
     - the PROJECT_STATUS checkpoint block;
     - the MILESTONES execution-index `State` column;
     - the FEATURES checkboxes.
   - The checker fails when committed state differs from generated state.
   - PROJECT_STATUS keeps a short human-readable part (pending decisions, blockers, notes). Its dated history paragraphs move to `docs/history/`.
   - The narrative milestone rows and FEATURES bundle paragraphs freeze for delivered work. New entries are one line each.
4. **Concise evidence.**
   - In ledgers of feature 0040 onward, a line is at most 800 characters, and the checker fails a longer one.
   - Evidence is a short bullet list: command, result, pointer (PR, run, log path).
   - Long observations go in the PR description.
   - Older ledgers are frozen and exempt, except that their header `Status:` lines are shortened by T002.
5. **CI split** (the human's choice):
   - **Per PR:** `change-scope`, `project-state`, msvc-debug build and test, Tidy on changed translation units, format, clang-asan. All of them must pass for `quality-gate`.
   - **Full matrix** (msvc-release, clang-release, clang-ubsan, full Tidy plus the per-PR set) runs:
     - once a day, as soon as the human's PC is on (the human's choice, "au demarrage du pc"). A daily scheduled run stays queued until the self-hosted runner comes online, for up to 24 hours. A Windows logon task also dispatches the run when `main`'s head has no successful full run in the last 24 hours. T003 installs and proves both;
     - on `workflow_dispatch`;
     - required before a milestone converges.
   - A failed daily full run blocks the next `/next`, which selects or creates the fix first.
   - CTest labels per module allow `ctest -L <module>`.
6. **Objective workflow** (the human's choice: one batch per objective). `/objective <text>` runs these steps:
   1. researches (`research.md`, primary sources first, subagents for breadth);
   2. drafts the ADR(s), milestone(s) and full bundles (spec, plan, tasks with Weight, Read, Acceptance and Validation);
   3. asks every design decision in one batch, with options and a recommendation;
   4. records the answers verbatim and accepts the ADRs;
   5. registers and delivers everything in one PR.
   - `/next` then executes without further gates.
   - It still stops and asks when:
     - an approved design must change materially;
     - a destructive or irreversible action, a new dependency or a public format change outside the batch appears;
     - a required GPU/UI check needs the human;
     - two diagnosis-and-fix cycles fail.
   - Each milestone's last task converges it and states the human demo.
7. **Batching:** up to five consecutive light tasks share one PR. Documentation-only steps (proof, disposition, convergence) join an adjacent code PR instead of getting their own. Heavy tasks still run alone.
8. **Shorter instructions:**
   - `next.md` becomes the approved short text (about 80 lines).
   - AGENTS.md keeps the tool-agnostic rules, with sections 14.1/14.5/14.6 moved to a generated `docs/architecture/code-map.md` and a target of about 12 KB.
   - The constitution moves to version 2.0.0 with the approved texts.
   - Other tools (opencode, Cursor) read AGENTS.md natively and `.claude/commands/*.md` as plain Markdown. No duplicate adapter files.
9. **Unchanged:**
   - the human approval classes (AGENTS.md section 7, constitution sections 7, 9 and 10);
   - one owned branch and PR per task or light batch;
   - explicit staging;
   - exact-head native merge authority (ADR-0014);
   - real-hardware GPU/UI acceptance with clean validation logs (KI-0001);
   - convergence and the feature DoD;
   - the human demo step.
10. **Working from the Mac** (the human's concern, recorded for M46):
    - Today every CI job and the protected `quality-gate` run on the Windows PC's self-hosted runner. Once the project builds on macOS, work done from the Mac would otherwise wait for the PC to be switched on before it can merge.
    - M46 must therefore make Mac-side work deliverable without the Windows PC: a `quality-gate` reachable from a runner that is available (GitHub-hosted CPU runners, a self-hosted runner on the M2 Pro, or both), designed and costed in M46.
    - M46 must also add host-aware task selection: a ledger field such as `Host: any | windows-gpu | mac-gpu`. On the Mac, `/next` skips Windows-GPU acceptance (and the reverse) without skipping the order of dependent tasks.
    - Until M46, development stays on the Windows PC.
    - Amendment (2026-12-21) [ADR-0048](ADR-0048-host-aware-delivery.md) governs Decisions 5, 7 and 10. Only `any`, `windows` and `mac` apply from 0047:T001. GPU and UI requirements stay in validation. CI applicability changes at 0047:T016.

### Implementation note (0040:T001)

The PR number must be in the ledger before the final CI run, so `deliver.ps1` has a `-Prepare` mode: it pushes and opens the PR as a draft (no CI run) and prints its number. The ledger record is then committed, and a plain `deliver.ps1` run pushes, marks the PR Ready and completes Decision 2's flow. Protections and outcome are unchanged. The script takes `-Title`/`-BodyFile` instead of the `-Task <id>` named in protocol-texts B, and T004 installs B with this invocation.

### Implementation note (0040:T004)

`next.md` installs protocol-texts B with three factual adjustments that keep its meaning: the `-Prepare`/plain `deliver.ps1` invocation above; `gh workflow run CI --ref <branch>` for the full matrix (every dispatch is full; the workflow has no `full` input); and the `update_state.ps1` and `-RequireReady` steps T001-T002 introduced. The code map (`scripts/update_code_map.ps1`) is regenerated by `/next` after code changes but not enforced by CI, because its sizes change with every code PR.

## Consequences

- `main` reflects delivery immediately: no fold-forward edits and no one-task lag. A `/next` start-up drops the predecessor fold-in (4-5 file edits).
- The expected effect is at most about 15k start-up tokens and about 5 min per code PR. These are hypotheses that T005 measures.
- A Release, UBSan or full-Tidy regression can surface up to a day later. The daily-run blocker rule bounds it.
- The daily full run needs the Windows PC on; it runs when the PC starts.
- Generated files must never be edited by hand; the checker enforces this.

## Rejected alternatives

- A bot commit on `main` after merge: it bypasses protection.
- Dropping CI on documentation PRs: `quality-gate` stays fail-closed.
- A vector RAG over the repository: the audit (section 6) recommends exact search and a generated code map.

## Future reconsideration criteria

- Measured start-up or CI time does not drop.
- The daily full run misses regressions that matter.
- Another agent tool needs a native adapter.

## Amendment (2026-12-23): work while CI runs

The human ships about 15 pull requests a day and asked for a much faster CI. Offered to make the speed-up the next task,
"including the rule change that lets me start a new task while the previous PR is still in CI", they answered "Yes, speed up CI".
The last 24 code pull requests took 6 to 20 minutes, 12 at the median, during which no work was allowed.

- While `scripts/deliver.ps1` waits for the `quality-gate` of a complete task, the next task may start on a branch from the
  delivered head. There is one delivery and one task in progress at most.
- If that gate fails, the earlier pull request is fixed and delivered first, then merged into the new branch.
- A branch that contains another open pull request, or lacks the current `main`, cannot be delivered: `deliver.ps1` refuses it.
- Nothing else changes: the same checks, the exact-head merge, no force-push, no copied statuses.

## Amendment (2026-12-24): effort in proportion to the risk

The human found that most of the time goes to repeated tests and documentation, and too little to the engine. The record agrees: the last eleven
milestones are infrastructure, and a small fix (0049:T006) ran twice locally the suite that CI repeats. Offered to lighten the verification
rules and to defer 0049:T009 and T010, they answered "Oui prépare-la" and asked to speed up the concrete work.

- Local checks cover the change, once. CI keeps every check it has and proves the rest. AGENTS.md section 2bis holds the rule.
- The full batch of light tasks is the default (Decision 7), and evidence takes one to three lines (Decision 4).
- `/objective` prefers work whose result can be seen or played. Infrastructure needs a named feature that it unblocks.
- A PR that changes only documentation and agent instructions (`AGENTS.md`, `CLAUDE.md`, `.agents/**/*.md`) runs the documentation checks. The human
  agreed on 2026-12-24. `.claude/`, the constitution, scripts and workflows still run every check.
- Unchanged: the checks of code PRs, the golden cases for rendering changes, the full matrix before a milestone converges, the human gates.
