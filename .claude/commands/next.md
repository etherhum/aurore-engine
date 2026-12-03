---
description: Execute or resume exactly one Aurore task (or one batch of light tasks), then stop.
---

# Aurore /next

Execute or recover one atomic task, or one batch of *light* tasks (section 3),
from the approved repository sequence.
Arguments: $ARGUMENTS
This command takes no arguments. Reject non-empty arguments; they must not
change selection, approvals, validation, or publication. Host instructions
and tool permissions remain binding; this Markdown is not a sandbox.

## 1. Load state and preserve ownership

Work from the repository root. Use instructions already injected by the harness;
read the constitution and PROJECT_STATUS. Do not search for generic instruction
files already supplied.

Inventory branch, HEAD and staged/unstaged/untracked changes before mutating.
Preserve other actors' work: never reset, discard, stash or overwrite it. Overlapping
ownership or unexplained staged changes block mutation and commit; do not infer
ownership from paths alone. If another agent is active or ownership cannot be
established, stop.

`scripts/verify_project_state.ps1` stays offline. After section 2, run
`pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json` on the reconciled
snapshot: `consistent: false` blocks execution and `ready: false` is a truthful
blocker, not permission to skip ahead. Use `-RequireReady -Json` before
implementing and `-CheckTracked` before publication. Never feed it copied
external statuses.

## 2. Recover before selecting

PROJECT_STATUS owns the checkpoint (Milestone, Feature, Task, Phase, Branch,
Integration base, Checkpoint, Blocked by, Resume); the feature `tasks.md` owns task
state. Recover unfinished work of the selected task before choosing another;
do not repeat delivered code because publication was interrupted. A COMPLETE
checkbox with a publication checkpoint does not allow another task to start.

Verify the predecessor's delivery with `gh`/git, no downloads
([ADR-0015](../../docs/decisions/ADR-0015-single-pr-task-delivery.md)):
- `gh pr view <n> --json state,headRefOid,mergeCommit` is MERGED and the merge
  commit's second parent equals the reviewed head.
- `gh run list --commit <reviewed head> --event pull_request --json databaseId,workflowName,conclusion`
  shows the applicable run succeeded (protected main also requires `quality-gate`
  on that head).
- `git ls-remote --heads origin <branch>` and `git branch --list <branch>` are empty.

`pwsh -NoProfile -File scripts/verify_delivery.ps1 -Pr <n> -Json` runs these three
checks read-only (exit 0 and `delivered: true` only when all pass).

A `[v]` task whose PR is not MERGED stays in publication: resume Ready/CI/merge/
cleanup for that same PR, report it and stop. Once delivery is verified, fold
`[x]`, the one-line delivery record (PR, reviewed head, merge commit, CI run id),
rollups and checkpoint into the next ordinary PR *before* the checker evaluates
readiness. No bookkeeping PR, no re-implementation. A last-task/milestone merge
closes it only if final convergence and every applicable DoD were already recorded.
Historical `evidence-*` releases are not re-verified.

## 3. Select deterministically

Read MILESTONES's execution index and the relevant ROADMAP phase; verify work
item, feature path, state and prerequisites agree. Choose the first incomplete
task in the active ledger's declared order (keep suffix IDs such as `T004b` and
qualified IDs such as `0014:T011`). A blocked or approval task stays incomplete;
never skip it or pick a global first unchecked historical item. If the feature is
complete, advance only to a documented, approved, unambiguous successor, else
report the boundary and stop.

**Light batch.** To avoid one slow PR per trivial task, the selected task plus the
tasks that *immediately follow it in ledger order* may share one PR when every
task in the batch is light:
- a task is light if it declares `Weight: light`, or (absent a declaration) it has
  no human approval/architecture gate, no live GUI/GPU/hardware acceptance
  scenario, no public API/data-model/serialization/threading/renderer/dependency
  change and no migration — typically documentation, ledger/state work, mechanical
  refactors or small CPU-tested changes; `Weight: heavy` always runs alone; when in
  doubt it is heavy;
- at most three tasks, one coherent reviewable diff, dependency order preserved;
  the first non-light task ends the batch (it is never added).
Each task keeps its own ledger entry, acceptance, review and `[v]`/`[x]` state,
and the PR names all of them. One CI cycle covers the batch; a failure blocks the
whole PR (split the failing task out and re-run if it is cheaper). An approval
checkpoint is always its own task: even if approved now, do not begin its
following implementation task in this invocation.

## 4. Load context and fix the contract

Read the active spec in full, the selected task(s) and prerequisite records,
relevant plan sections, referenced ADRs/architecture contracts, affected issues/
debt and the setup/validation procedure; inspect affected source and callers and
reuse existing conventions. Follow research/history links only when needed. Read
the required set once per invocation; re-read only changed inputs or failure
context. Use only agents that actually exist, on independent slices of the same
task; Main owns integration, validation, state and delivery.

Establish objective, approved requirements, scope/non-goals, approval records,
observable acceptance and exact validation (`.specify/templates/task-template.md`).
Reconcile ledger, rollups, prerequisites, approvals, spec/plan and ADRs by ownership
("newest wins" is not reconciliation). Correct only clerical errors that existing
evidence settles and record them; for a material conflict keep the task blocked,
present the owning statements and required disposition, and stop. Never check
boxes to match a summary. Split oversized work preserving scope and IDs and
execute only its first atomic unit.

Never silently change product behavior, public API/data model, module/memory/
threading ownership, renderer, dependencies, serialization, security/trust,
compatibility or roadmap. Research before asking; precedent is not approval.
Group unresolved material questions with options, impacts and a recommendation,
then stop. Record actual approval scope/date/reference before implementing.

## 5. Branch, checkpoint and implement

Follow AGENTS's branch conventions; never implement non-trivial work on main.
Branch from the documented integration base without silently rebasing. Record task(s),
branch, phase and resume action in PROJECT_STATUS, fold verified predecessor facts,
then run the checker with `-RequireReady -Json`.

Open exactly one owned PR as draft; draft pushes must not consume self-hosted CI.
Finalize code/docs/local acceptance/review before Ready; a changed final head
invalidates finalization. After pushing, observe `gh pr view <n> --json headRefOid,isDraft`
equal the reviewed local HEAD and still draft before Ready. If a later draft
event cancels a Ready run, go back to draft, observe the current head, then Ready.

Implement only the selected task(s) and necessary callers: no speculative system,
unrelated fix, dependency or requirement. On a material gap, stop at a safe
checkpoint and get disposition; amend the approved spec/plan before changing scope.

## 6. Validate and review actual behavior

Apply AGENTS's focused-local-validation rule and the task's acceptance with the
`docs/setup/toolchain.md` commands: one relevant Debug configure/build, affected
behavioral tests and a smoke run of the changed path; add Release/sanitizer/
analysis checks only for the affected risk and record why. Full applicable
current-head CI, state consistency, DoD and required task-specific/live scenarios
still apply. A build is not GUI/GPU proof; a screenshot is not clean-validation
proof; exercise required GPU/UI scenarios on the real surface and inspect logs.
If reliable interaction is unavailable, ask the human for exact verification and
keep the check pending.

Never suppress failures, disable validation or claim unavailable checks passed.
Record command/scenario, revision/environment and observed result concisely, and
review against spec/plan/task/amendments, fixing same-task defects before closure.

## 7. Failures and memory

Preserve exact failures and diagnose before retrying; retry only with a changed
implementation, new evidence or changed condition. After two failed diagnosis/fix
cycles of the same failure, persist task/phase, output, attempts, blocker and
unblock condition, then stop. Unavailable approval/tool/GPU/UI/credential/CI is a
blocker, not success. Before final CI, commit only coherent owned checkpoints that
do not assert completion. After final CI keep the committed `[v]` snapshot and note
late failures in the PR conversation and the next ledger update. Never switch
tasks while one's delivery is unfinished.

States: `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting
delivery, `[x]` complete. Before final CI update local acceptance, ledger/header
and PROJECT_STATUS's truthful `[v]` checkpoint with the actual PR; never record
future CI, merge or cleanup, and do not mutate the final source head to append them.
Fold the verified prior delivery record only on the next ordinary branch. Close a
feature/milestone only at recorded final convergence with every applicable DoD.

## 8. Commit, CI, merge

Stage explicit owned paths/hunks only (never blanket staging or `git commit -a`) and
inspect the staged diff. Use Conventional Commits and the task branch. After local
acceptance/review and all human/GPU approvals, mark Ready. When the applicable
current-head `quality-gate` passes, merge natively with the exact-head guard and
cleanup, with no final human approval:

`gh pr merge <n> --merge --match-head-commit <head> --delete-branch`

Never force-push, auto-rebase, bypass protection or waive an approval/acceptance/CI
blocker; a correction after finalization needs re-observed draft head, review and
fresh CI, never copied checks. Intentional non-applicability is not a passing
test. Observe MERGED and remote branch deletion; with a clean owned worktree
fast-forward main and `git branch -d` only the owned branch; preserve unrelated
work. Nothing is published after merge. Failed/cancelled CI or a blocked merge keeps
the task pinned in publication (resume the same PR next invocation).

## 9. Report and stop

Report the selected task(s), delivered/blocked/decision-required outcome, changes,
exact verification and results, unperformed required checks, PR/commit state and
the exact resume action. Do not claim completion before acceptance, approvals,
exact-head MERGED and cleanup are observed. At milestone completion (or any point
with a runnable result) give the human demo: executable, directory, expected
result and caveats, or state that none exists.

Stop. Do not implement, prepare or begin another task.
