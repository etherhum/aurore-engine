# ADR-0015: Single-PR task delivery with repository-hosted evidence

Status: ACCEPTED (2026-10-13)
Approval evidence: [0017:T006](../../.specify/specs/0017-ci-task-delivery/tasks.md) records the human's request that everything fit into one PR and exact selected option **Durable GitHub evidence release**.
Amends: [ADR-0014](ADR-0014-ci-task-delivery.md)'s separate receipt-PR/storage policy and [ADR-0012](ADR-0012-resumable-task-protocol.md)'s late snapshot reconciliation. All other approval, validation, ownership and protected merge constraints remain.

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

The retained native `gate.json` must have `accepted=true`, agree on tested/base/scope, and require all applicable dependencies. Full scope requires current scope/state, all six compiler/test presets, Tidy, Format and aggregate success. Documentation scope requires current scope/state/aggregate success; engine/analysis/format must be explicitly nonapplicable. Native PR must be MERGED at the recorded reviewed head/merge, and release tag must resolve that exact merge. Verify downloaded archive SHA-256 against receipt and available GitHub asset digest; fetch assets from the declared repository/tag, not a manifest-supplied arbitrary URL.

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
