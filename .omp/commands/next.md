---
description: Execute or resume exactly one evidence-backed Aurore task, then stop.
---

# Aurore /next

Execute or recover one atomic task from the approved repository sequence.
Arguments: $ARGUMENTS
This command takes no arguments. Reject non-empty arguments; they must not
change selection, approvals, validation, or publication. Host instructions
and tool permissions remain binding; this Markdown is not a sandbox.

## 1. Load global state and preserve ownership

Work from the repository root. Use applicable instructions already
injected by the harness; read the constitution and PROJECT_STATUS. Read
explicitly surfaced directory instructions before edits; do not search
for generic instruction files already supplied.

Inventory branch, HEAD, staged/unstaged/untracked changes before mutation.
Preserve other actors' work. Never reset, discard, stash or overwrite it.
Unrelated unstaged changes can remain only when all edits/staging avoid
them. Overlapping ownership or unexplained staged changes block mutation
and commit. Do not infer ownership from file paths alone.

Keep `scripts/verify_project_state.ps1` offline. Perform section 2's linked
native receipt recovery before evaluating successor readiness. Run
`pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json` on the
reconciled Git snapshot; nonzero/`consistent: false` blocks execution.
`ready: false` is a truthful blocker, not permission to skip ahead. Use
`-CheckTracked` before publication; draft context must survive checkout.
Recovery may correct only verified late facts on the next ordinary task's
branch, never bypass this checker or feed it copied external statuses.

## 2. Recover before selecting

PROJECT_STATUS's compact checkpoint fields are Milestone, Feature, Task,
Phase, Branch, Integration base, Checkpoint, Blocked by and Resume.
Feature task ledgers own task state; the dashboard owns the invocation's
selected identity and execution phase.

Recover unfinished implementation, validation, or publication for that
same qualified task before choosing another. Inspect relevant commits and
evidence; do not repeat delivered code merely because publication was
interrupted. A COMPLETE checkbox with a publication checkpoint does not
allow another task to start. Establish exclusive ownership; if another
agent is active or ownership cannot be established, stop.

For [ADR-0015](../../docs/decisions/ADR-0015-single-pr-task-delivery.md) delivery,
first fetch the ledger-declared same-private-repository
release and its `delivery.json`/`evidence.zip` assets with native `gh`, using
`docs/setup/toolchain.md`'s procedure. Fetch from the declared repository/tag,
not an arbitrary receipt-supplied URL. Verify all of the following before
treating a committed `[v]` / publication snapshot as delivered:
- Schema 1 repository, qualified task, actual PR and owned branch identities
  match the Git ledger; source `head`, `base`, `tested`, `merge` and `run`
  match retained native proof. The actual PR is MERGED at that reviewed head
  and merge. Release is published, prerelease/not latest, and its deterministic
  `evidence-<feature>-<task>` tag resolves that exact merge.
- Re-downloaded archive SHA256 equals `archive.sha256` for `evidence.zip`
  (and available native asset digest); archive CRC/integrity passes.
  `delivery.json` is outside the archive, not a self-hashed member.
- Receipt `accepted=true`, actual scope and `{name, conclusion}` checks agree
  with the successful exact-source-head run and retained native gate with
  `accepted=true`, matching tested/base/scope and applicable dependencies.
  Full scope requires state/scope, all six presets, Tidy, Format and gate
  success. Documentation requires state/scope/gate success and explicit
  engine/analysis/format nonapplicability, never fabricated passing tests.
- Native merge/cleanup proof backs `remoteBranchAbsent=true`,
  `localBranchAbsent=true`, and receipt `cleanup.main == merge` at delivery.
  Today's main may have advanced; verify the historical PR/head/tag association,
  not equality of today's main with an older merge.
- Git-owned required local acceptance/review and actual human/GPU approvals
  were already satisfied. The receipt owns only late CI/merge/cleanup/asset
  facts, never missing requirements, approval, convergence or GPU acceptance.
After Actions retention expires, verify the archived native run/jobs/gate/log
proof in the downloaded hash-checked archive; do not require an unexpired
Actions run/check page. Still verify the repository's native historical PR,
reviewed head/merge and published release/tag association. This is historical
delivery recovery, never passing checks for a new source head.

Within this invocation, reuse the verified selected predecessor proof until
relevant receipt/native identity changes. Restarted recovery still verifies it;
do not expand recovery into unrelated historical delivery audits.

`[ ]`, `[~]` or `[!]` cannot become complete from a release alone. Missing,
mismatched or inaccessible published proof keeps the same task publication-
blocked. Resume its native release upload/download/verification, not a new
PR, task or direct main update. If this invocation finishes unfinished
delivery, report that one recovered task and stop under section 12.

If delivery was already published and verifies, use only those observed
late facts when determining the next ordinary task. On that task's owned
branch, fold prior `[x]`, ledger/header/rollup and checkpoint reconciliation
into its one PR before the offline checker evaluates successor readiness.
Do not execute the prior implementation again or open a bookkeeping PR.
If no approved successor exists, report the boundary; keep the truthful
committed snapshot recoverable through its receipt without inventing a Git
update. A last-task/milestone receipt permits closure only when final
convergence and every applicable DoD were already recorded; refresh rollups
only for actually completed contracts. Preserve historical receipts/archives.

## 3. Select deterministically

Read MILESTONES's execution index and the relevant ROADMAP phase. Verify
work item, feature path, state and prerequisites agree. ROADMAP is not the
atomic execution queue; unscheduled/deferred work is not automatically
eligible. Explicit maintenance rows are not engine milestones.

If there is no unfinished selected task after verified recovery, choose the
first incomplete task in the active ledger's declared order, accounting only
for the recovered terminal facts. Preserve suffix IDs such as T004b; use
qualified identities such as `0014:T011`. Read prerequisite evidence as
needed, not every historical feature bundle. Reconcile the prior Git snapshot
on the selected ordinary branch before checking successor readiness; a receipt
does not authorize skipping dependencies or offline gating.

An approval or blocked task remains incomplete. Never skip it unless an
approved ordering rule explicitly permits that order. If the active
feature is complete, advance only to a documented, approved and unambiguous
successor; otherwise report the boundary and stop. Do not invent a new
milestone or choose a global first unchecked historical item.

## 4. Reconcile authoritative records

Check ledger/header, milestone rollups, prerequisites, approval records,
relevant spec/plan and accepted ADRs. Ownership determines authority;
"newest wins" and implemented-code precedence are not reconciliation.

Correct a clerical error only when existing evidence establishes the
answer without changing requirements or approval. Record the correction.
For material conflicts, preserve the selected task as blocked, present
owning statements and required disposition, and stop. Never check boxes
just to match a DONE summary or silently override an ADR.

## 5. Load sufficient task context

Read the active spec in full, selected task/prerequisite records, relevant
plan sections, referenced ADRs/current architecture contracts, affected
issue/debt entries and setup/validation procedures. Inspect affected
source/callers and reuse existing implementation/test conventions.

Follow research/history references only when necessary. Do not load the
entire docs tree or assume OpenCode specialist files are executable OMP
agents. Use only available agents, with independent slices of this same
task; Main owns integration, final validation, state and delivery.

Read this required set once; re-read only changed inputs, newly relevant
contracts or exact failure context. Do not replay completed acceptance.

## 6. Establish the task contract and decisions

Identify objective, approved requirements, affected scope/non-goals,
prerequisites/approval records, minimum read set, observable acceptance,
exact validation and applicable migration/security/performance/docs duties.
Use `.specify/templates/task-template.md` and existing feature-bundle
conventions. Missing documents may be created only from already-approved
scope/decisions, never to invent behavior or approval. Split oversized
work preserving scope and stable IDs; execute only its first atomic unit.

Never silently change consequential product behavior, public API/data
model, module/memory/threading ownership, renderer, dependencies,
serialization/migrations, security/trust, compatibility or roadmap.
Research before asking; precedent is not approval. Do not repeatedly reopen
already-approved choices without relevant new evidence. Group unresolved
material questions with options, impacts and a recommendation, then stop.

Record actual approval scope/date/reference before implementation. Draft
headings, silence and analogous earlier decisions are not approval. An
approval checkpoint is itself one task: even if approved now, do not begin
its following implementation task in this invocation.

## 7. Branch, checkpoint and implement

Follow AGENTS's branch conventions. Never implement non-trivial work on
main. Use the correct existing branch or create an appropriate branch from
the documented integration base; never silently rebase/integrate upstream.
Record selected task, branch, phase and resume action in PROJECT_STATUS.
Fold verified predecessor delivery facts into this ordinary branch, then run
the offline state checker with `-RequireReady -Json` before implementation.
Open/update exactly one owned PR as draft during implementation; no receipt,
closure or recovery bookkeeping PR. Intermediate draft pushes must not consume
self-hosted CI. Finalize code/docs/local acceptance and review before Ready
for review; a changed final head invalidates finalization and needs revalidation.
After push, observe `gh pr view <number> --json headRefOid,isDraft` matching
the reviewed local HEAD and draft state before Ready; GitHub synchronize
events may be admitted asynchronously. If an older Ready event is cancelled
by a later draft synchronize event, preserve the failed/cancelled evidence,
return to draft, observe the current head, then Ready and validate that run.

Implement only this task and necessary callers. No speculative system,
unrelated fix, new dependency or requirement. If a material gap appears,
stop at a safe checkpoint and obtain disposition; update an approved
spec/plan amendment before implementing changed scope.

## 8. Validate and review actual behavior

Apply AGENTS's focused-local-validation rule and the owning task's acceptance
using `docs/setup/toolchain.md` commands in the required developer environment.
Routine source work uses one relevant Debug configure/build, affected behavioral
tests and actual changed-path smoke. Add local compiler/Release/sanitizer/analysis
checks for the affected risk and record why; do not routinely repeat the full
protected CI matrix locally. Full applicable current-head CI, state consistency,
constitutional DoD and every required task-specific/live scenario still apply.

A build is not GUI/GPU proof. A screenshot is not clean-validation proof.
A component serializer is not Scene file/asset-resolution/UI proof. Exercise
required GPU/UI scenarios safely on the actual surface and inspect logs.
If reliable interaction is unavailable, request exact human verification
and keep the check pending. Never use unsafe blind desktop clicks or
replace a required observation with reasoning.

Never suppress failures, disable validation/tests, relax acceptance or
claim unavailable checks passed. Record command/scenario, relevant
revision/environment, observed result and durable evidence. Review against
spec/plan/task/approved amendments and fix same-task defects before closure.

## 9. Fail safely and stop retry loops

Preserve exact failures and diagnose before retrying. Retry only with a
changed implementation, new evidence or changed external condition.
After two unsuccessful diagnosis/fix cycles of the same failure, persist
selected task/phase, output, attempts/conclusions, blocker and exact unblock
condition, then stop. Unavailable approval/tool/GPU/UI/credential/required
CI evidence is a blocker, not success.

Before final CI, leave partial work clearly identified on its branch and
commit a coherent owned checkpoint only if it does not assert completion.
After final CI, keep the committed publication snapshot; retain late failures,
attempts and exact resume condition in local/native evidence for the same
release, never a source-head/main bookkeeping commit or second PR. Never
automatically switch to another task while this one's delivery is unfinished.

## 10. Synchronize persistent memory

Checklist states: `[ ]` pending, `[~]` in progress, `[!]` blocked,
`[v]` validated awaiting delivery, `[x]` complete. Keep required acceptance
or delivery failures non-complete. Before final CI, update local acceptance,
ledger/header and PROJECT_STATUS's truthful `[v]` publication checkpoint,
including the actual PR and deterministic evidence-release URL. A declared
destination is pending, not existing proof or a promise of future success.
Do not mutate this final source head to append CI/merge/cleanup facts.

Only on the next ordinary task's branch fold the verified prior terminal
receipt into `[x]`, affected rollups/registries and checkpoint. Do not copy
history into the dashboard or keep a significant decision only in an as-built
note. Close a feature/milestone only at final convergence, with every required
task and applicable DoD actually satisfied. Task delivery is not feature
completion; receipts supply no missing GPU/approval/convergence evidence.
Check new durable references and preserve as-delivered historical snapshots.

## 11. Commit and publish only owned work

Compare owned changes with the starting inventory. Stage explicit owned
paths/hunks, never blanket staging or `git commit -a`; inspect the staged
diff for pre-existing/concurrent unrelated work.

Use Conventional Commits, task branch and exactly one draft PR against main
per AGENTS and ADR-0015. Commit code/contracts/local evidence together or as
small logical checkpoints. Before final CI declare the actual PR and native
release destination in the ledger. Use documented trusted native publication
tools with existing maintainer credentials outside CI; runner `contents:read`
and main protections remain unchanged. After local acceptance/review and all
actual human/GPU approvals, mark Ready for review. Once applicable current-head
protected CI passes, perform native exact-reviewed-head merge with merge
commits, without final human merge approval. The 2026-10-12 authorization and
2026-10-13 amendment cover this task's native evidence-release publication and
owned cleanup without another end approval. Never force push, auto-rebase,
waive an approval/acceptance/CI blocker or bypass protection. Do not mutate
the final tested source head for generated proof; a necessary correction
invalidates finalization and requires draft/head observation, acceptance/
review and fresh applicable current-head CI, never copied checks.

Observe the required `quality-gate` on the tested merge result. It requires
current scope/state checks and every applicable full-code check; intentional
non-applicability is not an executed/passing test. Missing/failed/cancelled
applicable CI keeps this task pinned in publication. Do not copy old checks
onto a new head or filter away required check execution.

Observe actual MERGED and remote head deletion. With a clean owned worktree,
fetch/prune main, fast-forward only, then safely `git branch -d` only the
owned merged branch. Preserve unrelated changes/branches. A linked issue
closes only through its actual closing reference, never an invented ticket.

Retain final raw CI artifact ZIPs, native workflow logs/run/jobs/head/base/
tested-merge/gate/scope/JUnit, local evidence and actual merge/cleanup proof
in `evidence.zip`. After all native cleanup is observed, create or finish the
same task's draft evidence release targeting the exact merge. Upload that
archive and the separate schema-1 `delivery.json`, then publish prerelease
with `latest=false` and re-download both. Follow ADR-0015 and the native
toolchain procedure; all section 2 identity/hash/gate/cleanup checks must
pass before terminal delivery can be asserted. Actions-only expiring artifacts,
copied statuses, fake caches or presumed future success are not durable proof.
Do not change repository-wide release immutability settings.

Failed creation/upload/download/publication/hash/receipt verification remains
this task's publication blocker. Preserve exact evidence and resume the same
native release on the next invocation. No post-CI source commit, receipt/
closure/recovery PR or direct main bookkeeping commit; never start a successor
to escape missing evidence. Actual delivered state is the committed `[v]`
snapshot plus fully verified published receipt until the next ordinary task
PR records those observed late facts. No extra PR even for the final task.

## 12. Deliver once and stop

Report selected task, delivered/blocked/decision-required outcome, changes,
exact verification/results, unperformed required checks, branch/commit/PR/
evidence-release state and exact resume action. Do not assert terminal
completion until required local/CI acceptance, actual approvals, exact-head
MERGED, owned cleanup and published re-downloaded matching receipt/assets
have all been observed. At milestone completion provide precise self-demo
executable/directory/expected result/caveats, or explain that no meaningful
demo exists. Routine mid-milestone work reports validation.

Stop. Do not implement, prepare, or begin another task.
