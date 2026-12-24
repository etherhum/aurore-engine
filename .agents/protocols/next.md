# Aurore /next

Takes no arguments; reject any. Host instructions and permissions stay binding.
Arguments: whatever the user gave with the request.

## 1. State
- Read the constitution and the PROJECT_STATUS checkpoint (generated).
- Inventory branch, HEAD and staged, unstaged and untracked changes. Never reset, stash or overwrite others' work; unexplained changes block the task.
- Run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`. `consistent: false` blocks.
- Check the last daily full-matrix run on `main` (`gh run list --workflow CI --branch main -L 5`; the full runs come from schedule or dispatch). A failure blocks: select or add its fix task first.

## 2. Recover, then select
- If the selected task's branch has an open PR, resume it: fix, then `scripts/deliver.ps1`. Never start another task meanwhile, except as the next line allows. A MERGED PR means the task is delivered (`scripts/verify_delivery.ps1 -Pr <n> -Json` confirms it on demand).
- **While a delivery waits for CI** (`scripts/deliver.ps1` runs in the background on a complete task), start the next task, one at a time (ADR-0039 amendment of 2026-12-23):
  - branch from the delivered head, and select with `-AfterMerge` as if the PR had merged; its integration base is that head;
  - if the CI fails, commit what you have, fix the earlier branch first and deliver it again, then merge it into the new branch;
  - before the new task's own delivery, the earlier PR must be MERGED and `origin/main` merged into the branch. `deliver.ps1` refuses otherwise.
- Recover implementation, validation and waiting checkpoints first. Never split a batch.
- For tagged ledgers run `./scripts/update_state.ps1 -Preview` on this machine. Add `-AfterMerge` only for a publication checkpoint confirmed MERGED on GitHub, or while its delivery waits for CI. Report the task ID and Host. A reason means resume, report a blocker or switch hosts before selecting. Never use a simulated host to accept work.
- Only independent, incompatible pending rows can be passed (ADR-0048). Stop at an earlier compatible row, active work, blocked task or pending approval. Untagged ledgers keep strict first-incomplete order.
- **Light batch:** the selected task plus up to four immediately following light tasks may share one PR. A task is light when it is declared `Weight: light`, or when it has no approval, GPU/UI acceptance, public API, data-model, format, threading, renderer or dependency change. When in doubt, it is heavy.
- Take the whole batch by default: one light task per PR only when no other is eligible. Batch only contiguous eligible tasks on this host. When the milestone is complete, continue with the next milestone that `/objective` registered. If there is none, report and stop.

## 3. Context and contract
- Read the spec, the selected task(s) and their `Read:` set, and the ADRs they name. Find with grep and read in ranges, never whole large files (`docs/architecture/code-map.md` locates modules).
- Work only within the approved objective batch, the spec and the ADRs. Stop and ask (grouped questions, options, a recommendation) before any of these:
  - a material design change, a public API, data-model, format, dependency, threading or renderer change outside the batch;
  - a destructive or irreversible action;
  - a GPU/UI check that needs the human.

## 4. Implement
- Branch `feature/<id>-<slug>` from `main`, and mark the task `[~]`.
- Generate the checkpoint with `pwsh -NoProfile -File scripts/update_state.ps1 -Task <id> -Phase implementation -Branch <branch> -Base <main sha>`. For tagged ledgers append `-ExecutionHost windows` or `-ExecutionHost mac` for the actual machine, plus `-AfterMerge` when advancing from confirmed publication. Then run `verify_project_state.ps1 -RequireReady -Json`. Never hand-edit generated content.
- Implement the task, its callers, tests and docs; nothing out of scope.
- Delegate (subagents, parallel sessions) only for independent slices. Main owns integration, state and delivery.

## 5. Validate
- One Debug preset, then build, then `ctest -L <affected modules>` once, then exercise the changed path once. CI runs the rest (AGENTS.md section 2bis): do not repeat it locally.
- Before opening the PR, follow [live-editor-check](../procedures/live-editor-check.md) for GPU/UI work and changes with visual impact. Run affected golden cases locally, exercise uncovered behavior in the real editor and review Vulkan validation logs. Record coverage and evidence. Run the full suite for shared rendering paths, uncertain visual scope and at every milestone convergence. CI does not run the GPU suite.
- Never suppress a failure or claim an unrun check. After two failed diagnosis-and-fix cycles, record the blocker as `[!]`, then stop.

## 6. Complete in the same PR
- Get the PR number first: `pwsh -NoProfile -File scripts/deliver.ps1 -Prepare -Title "<conventional title>" -BodyFile <pr-body.md>` pushes and opens a draft PR (no CI run).
- Before delivery, in the same branch:
  - mark the task `[x]` with one to three lines of evidence (at most 800 characters each) and `PR:`;
  - run `scripts/update_state.ps1 -Phase publication` (with the same `-Task`, `-Branch`, `-Base`), then `verify_project_state.ps1 -CheckTracked`; after a code change, also `scripts/update_code_map.ps1`;
  - at milestone end, record convergence (code vs spec vs plan vs tasks) and the human demo, and require a passing full-matrix run on this head (`gh workflow run CI --ref <branch>`).
- Stage explicit paths only, review the staged diff, and commit (Conventional Commits).
- Run `pwsh -NoProfile -File scripts/deliver.ps1`. It pushes, marks the PR Ready, waits for the current-head `quality-gate`, merges at the exact head and cleans up. Run it in the background: it leaves a branch you switch to meanwhile alone. If CI fails, fix, commit and run it again; never copy statuses.

## 7. Report and stop
- Report the task(s), the outcome, the checks run and their results, the PR and merge, anything not verified, and the human demo (or why there is none).
- Stop.
