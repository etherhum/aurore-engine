# ADR-0015: Single-PR task delivery with repository-hosted evidence

Status: ACCEPTED (2026-10-13)
Approval evidence: [0017:T006](../../.specify/specs/0017-ci-task-delivery/tasks.md) records the human's request that everything fit into one PR and exact selected option **Durable GitHub evidence release**.
Amends: [ADR-0014](ADR-0014-ci-task-delivery.md)'s separate receipt-PR/storage policy and [ADR-0012](ADR-0012-resumable-task-protocol.md)'s late snapshot reconciliation. All other approval, validation, ownership and protected merge constraints remain.
Amended: 2026-10-15 — the evidence release/archive/`delivery.json` requirement is replaced by a lightweight delivery record (see the last section). Items 3-4 and the receipt contract below are historical for tasks delivered through 0019:T001; they no longer apply to new tasks.
**Amended:** 2026-12-11 by [ADR-0039](ADR-0039-workflow-v2.md) (0040:T001): same-PR completion replaces the `[v]` publication snapshot and the fold-forward delivery record; delivery runs through `scripts/deliver.ps1`. Historical records under this ADR stay valid as written.

## Context

0015:T005 used implementation PR #80, evidence receipt #81 and completion bookkeeping #82. Final CI and merge facts cannot be committed onto their own tested head: doing so produces a new head and requires current validation again. The previous Git-only policy led to recurring receipt/closure PRs. Existing Actions evidence artifacts expire after 14 days.

The human approved one PR per task and durable final evidence in this same private repository's GitHub Releases. This is not a product release, another storage service, or permission to discard raw proof.

## Problem

Eliminate additional receipt/closure PRs while retaining real local/CI evidence, truthful completion and deterministic recovery without modifying an accepted source head, copying statuses or weakening main protection.

## Options

- Keep implementation plus documentary receipt/closure PRs: preserves Git-tree archives, but repeats publication/state checks and creates recursive bookkeeping.
- One PR plus expiring Actions evidence only: least publication work, but loses required raw reports after retention expires; not selected.
- One PR plus a dedicated same-repository evidence release: preserves raw final proof and actual delivery facts without new commits or CI runs; selected.

## Decision

1. Use exactly one owned draft-to-Ready PR per atomic task. Code, requirements/design amendments, local acceptance/review and the declared delivery destination belong in that PR. Keep existing whole-delta applicability, full six-preset/analysis/format gates, human/GPU approvals, current-head gate and exact-reviewed-head native merge. No direct main writes, receipt/closure PRs, automatic rebase, force push, protection bypass or copied status.
2. Before final CI, declare the actual PR URL and deterministic evidence-release URL in the task ledger. Tag naming is `evidence-<feature>-<task>`, for example `evidence-0017-T006`. A declared destination is not an existing receipt or future acceptance. Final source snapshots stay `[v]` / publication until external delivery is actually observed.
3. Retain final CI raw artifact ZIPs, native workflow logs, run/jobs/head/base/tested-merge/gate/scope/JUnit proof, local evidence and actual native merge/cleanup observations in `evidence.zip`. Preserve historical archives already in Git. Use existing maintainer `gh` credentials outside runner execution; CI stays `contents: read`. No new service or repository-wide immutable-release setting change.
4. After observed exact-head merge, remote/local owned branch absence and clean main fast-forward, create or finish the task's evidence release as a draft targeting the exact observed merge commit. Upload `evidence.zip` and `delivery.json`, then publish as a prerelease with `latest=false`. Re-download assets; verify their identities, digests, archive CRC and accepted current gate. A missing draft/asset, rejected publication or mismatched identity/digest keeps the same task in publication; never create a second PR or select a successor to work around it.
5. The published native receipt owns only facts that did not exist at the committed snapshot: current CI acceptance, actual merge, owned cleanup and durable asset identity. It never supplies missing product approval, local acceptance, feature convergence or GPU evidence. Requirements, decisions, task definitions and those pre-publication duties remain Git-owned. `[v]` plus the verified published receipt establishes actual terminal delivery; `[ ]`, `[~]` or `[!]` cannot be completed from a release alone.
6. The next `/next` first verifies this linked receipt and native PR/release/tag identities, then carries observed prior `[x]`, ledger/header/rollup and checkpoint reconciliation into the next ordinary task's owned branch/PR. Do not rerun delivered implementation or create a bookkeeping PR. Reconcile this prior snapshot before the ordinary offline state checker evaluates successor readiness. If no approved successor exists, report the boundary; verified delivery remains recoverable from the linked receipt, with no fabricated Git update.
7. Feature/milestone terminal receipts require the already-recorded final convergence and every applicable DoD, not only a task CI result. Later rollup refresh records this actual acceptance. A stale pre-publication header is qualified by its revision and declared receipt, not silently treated as current failure or unconditional completion.

### Receipt contract

`delivery.json` is a separate release asset; it is not inside the archive it hashes, avoiding a self-hash cycle. Schema version 1 contains:

| Field | Required meaning |
|---|---|
| `schemaVersion` | Integer `1` |
| `repository`, `task`, `pr`, `branch` | Exact private repository, qualified task, actual single PR number and owned source branch |
| `head`, `base`, `tested`, `merge`, `run` | Full reviewed source SHA, base SHA, actual tested merge SHA, observed merge SHA and current successful run ID |
| `accepted`, `scope`, `checks` | `true`, actual `full` or `documentation` scope, and observed job name/conclusion records; explicit nonapplicability is not an executed test |
| `cleanup` | `remoteBranchAbsent=true`, `localBranchAbsent=true`, and `main` equal to observed merge SHA, backed by native observations |
| `archive` | Exact asset name `evidence.zip` and its lowercase 64-hex SHA-256 |

The retained native `gate.json` must have `accepted=true`, agree on tested/base/scope, and require all applicable dependencies. Full scope requires current scope/state, all compiler/test presets of the CI matrix (five since the ADR-0014 2026-12-03 amendment), Tidy, Format and aggregate success. Documentation scope requires current scope/state/aggregate success; engine/analysis/format must be explicitly nonapplicable. Native PR must be MERGED at the recorded reviewed head/merge, and release tag must resolve that exact merge. Verify downloaded archive SHA-256 against receipt and available GitHub asset digest; fetch assets from the declared repository/tag, not a manifest-supplied arbitrary URL.

This is evidence verification, not reuse of old check results for a new commit. Do not treat current later main as failure of a correctly delivered historical task: the receipt's cleanup records main at delivery, while current native PR/tag identities validate the historical association. Preserve unrelated branches/work.

After Actions retention expires, verify its retained native run/job/gate/log
proof from the downloaded hash-checked archive; do not require an unexpired
Actions run/check page. Native historical PR/head/merge and release/tag must
still match. This historical recovery never supplies checks for a new head.

## Consequences

- One PR and one final applicable CI cycle in the successful unchanged-head path; corrections still require real revalidation.
- No receipt/closure CI recursion. Evidence asset upload/download remains necessary, but does not change source head or trigger this PR-only workflow.
- Native repository release assets become part of durable project memory; an offline clone alone lacks post-commit evidence until its linked receipt is fetched.
- Committed Git state is a truthful pre-publication snapshot. Fresh invocations verify the native receipt before refreshing it in another ordinary task PR. The offline state checker does not infer external success or gain network/token requirements.
- Releases are not described as immutable unless actually enabled/observed. Repository maintainers can still delete ordinary releases; checksum verification detects changed bytes, not deletion. Missing evidence blocks recovery rather than inventing a passing outcome.
- Historical multi-PR receipts remain valid as-delivered evidence and are not rewritten or republished.

## Rejected alternatives

Expiring-only evidence was not selected. Source-head mutation, extra closure PRs, direct main bookkeeping, status spoofing, fingerprint caches and privileged CI writers are excluded. Locking all future releases/tags is an additional repository policy, not inferred from the selected durable-storage option.

## Future reconsideration criteria

Revisit native release retention/integrity only if actual availability, storage or trust changes require it. Immutable evidence storage, additional automation or changing snapshot ownership needs a scoped approved amendment. Preserve one-PR delivery and every actual acceptance/approval/protected-CI gate unless the human explicitly changes them.

## Amendment (2026-10-14): one-time M16 close-out batch exception

**Human approval:** asked how to proceed after requesting that the remaining M16 tasks "in one PR which will end the milestone", the human selected **"Approve one-PR exception"** (alternatives offered: three sequential PRs; two PRs T005+T006 then T007). Scope: exactly `0018:T005`, `0018:T006` and `0018:T007` on one owned draft-to-Ready PR, one applicable current-head CI cycle, one exact-head merge, and one evidence release `evidence-0018-T007`. This is **not** a standing policy change: every other task, feature and invocation keeps one atomic task per PR, and `/next` still executes one task.

Unchanged: each of the three tasks keeps its own ledger record, acceptance, human gates, review and evidence; the dependency order T005 → T006 → T007 is preserved inside the PR; `[v]` snapshots only before final CI; no `[x]` before the verified published receipt; the declared `evidence-0018-T005`/`T006` destinations are not published, and the shared release covers all three. Accepted consequence: a late failure in any of the three blocks all three, and T007's convergence rests on this PR's local evidence (not on separately merged T005/T006 receipts), so the receipt is the only source of T005/T006/T007 terminal delivery facts. The next ordinary task folds the observed late facts.

## Amendment (2026-10-15): lightweight delivery record replaces the evidence release

**Human approval:** after asking why releases/tags/archives are published, the human wrote: "Yeah we could relax that, what I meant by the repo is the memory is that you should have enough to work on the project etc without having me to tell you what you have done etc. You can chose if it is necessary or not to keep the evidences (and you can relax other things if you judge them not so essential)". Scope: delegated judgment over evidence retention and non-essential delivery ceremony. It does not relax approvals, local/live acceptance, review, constitutional DoD, applicable protected CI, exact-head merge or one-task-per-`/next`.

**Judgment recorded:** the goal of "repository is the memory" is that a fresh agent can tell what was done and what is next. Git plus the ledger plus a MERGED PR on a protected main already provide that. Protected main requires the fail-closed `quality-gate` on the exact head, so a MERGED PR is itself proof that gate passed; the archive, hashes, CRC checks and `delivery.json` re-verified facts nobody consumed and cost a publication script plus a verification step per task. Raw CI logs are reproducible by re-running CI.

**New rules (supersede ADR-0015 decisions 2-4 and the receipt contract for new tasks):**

1. Keep one owned draft-to-Ready PR per atomic task, observation of the remote final head before Ready, full applicable current-head CI, exact-reviewed-head guarded native merge (`gh pr merge <n> --merge --match-head-commit <head> --delete-branch`), observation of MERGED, remote/local branch absence and a clean main fast-forward. No evidence release, tag, `evidence.zip`, `delivery.json`, hash or CRC verification, and no declared release link in ledgers.
2. Before final CI the ledger records the actual PR number/URL and a truthful `[v]` snapshot, as before. After merge nothing further is published; the task is done for the invocation.
3. **Delivery record.** The next ordinary task folds `[x]` and writes one line in the task's Publication field: PR number, reviewed head, merge commit, CI run id and conclusion. Verify them with `gh pr view <n> --json state,headRefOid,mergeCommit` (MERGED; the merge commit's second parent is the reviewed head), `gh run list --commit <reviewed head> --event pull_request --json databaseId,workflowName,conclusion` (the run that passed), and `git ls-remote --heads origin <branch>` plus `git branch --list <branch>` (both empty). No downloads.
4. **Recovery.** A `[v]` task whose PR is not MERGED stays in publication and the same invocation resumes Ready/CI/merge/cleanup; nothing needs uploading.
5. Local acceptance evidence stays in the ledger, kept concise (command, result, pointer). A zip of screenshots/logs/captures may be committed in the feature directory when it holds raw artifacts that cannot be regenerated; it is optional.
6. Existing `evidence-*` releases and archives are historical, not rewritten and no longer verified. Releases already declared in ledgers for unstarted tasks are removed.

**Consequences:** raw CI logs are no longer retained after GitHub's retention window; accepted, because the protected merge gate, the ledger's run id and local acceptance evidence remain. If a historical CI log is ever needed, re-run CI on that commit. **Revisit** if a task's CI proof is ever disputed or the repository adds contributors who need an audit trail.

## Amendment (2026-10-15): light tasks may share one PR

**Human approval:** "I think for the project that some 'light tasks' can be done multiple in a single PR. No need to do one pr per task it is taking too long." Scope: batching of low-risk tasks only; it does not relax any gate for heavy tasks.

**Rule:** `/next` may execute the selected task together with the tasks that immediately follow it in ledger order, in one owned PR, when every task is *light* — it declares `Weight: light`, or (undeclared) has no human approval/architecture gate, no live GUI/GPU/hardware acceptance scenario, no public API/data-model/serialization/threading/renderer/dependency change and no migration. `Weight: heavy` (or doubt) runs alone. At most three tasks per batch, one coherent reviewable diff, dependency order preserved; the first non-light task ends the batch. Each task keeps its own ledger entry, acceptance, review and `[v]`/`[x]`; one CI cycle and one merge cover the batch, and the delivery line is written per task with the shared PR. An approval checkpoint is always its own task.

**Consequences:** fewer PR/CI cycles for trivial work; accepted cost, as in the M16 close-out exception, is that a late failure in one task blocks the PR (split the failing task out when cheaper). Revisit the three-task cap from experience.

## Amendment (2026-10-15): one-time M17 close-out batch exception

**Human approval:** after the options for the last three M17 tasks were laid out (three sequential PRs; T006 and T007 in one PR; all three in one PR) and `0019:T005` was delivered on its own PR#101, the human wrote: "Do those both tasks in one pr to close the milestone". Scope: exactly `0019:T006` and `0019:T007` on one owned draft-to-Ready PR, one applicable current-head CI cycle and one exact-head merge. This is **not** a standing policy change: every other task, feature and invocation keeps one atomic task per PR (or a light batch), and `/next` still executes only what it is told to.

Unchanged: each of the two tasks keeps its own ledger record, acceptance, review and evidence; T006's live GUI/log matrix is run on the real editor and is not replaced by CI; dependency order T006 → T007 is preserved inside the PR; `[v]` snapshots only before final CI; no `[x]` before the verified MERGED PR and its delivery line (folded by the next ordinary task); no evidence release (the 2026-10-15 lightweight-delivery amendment). Accepted consequence, as in the M16 close-out: a late failure in either task blocks both, and T007's convergence rests on this PR's own T006 local evidence rather than a separately merged T006. M17 is not COMPLETE until the PR is MERGED and verified.
