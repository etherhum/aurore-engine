# Spec: 0017 - Task-final CI and clean delivery

Status: COMPLETE (2026-10-14) — T001-T007 acceptance and native delivery verified in tasks.md. Human-approved T007 removes routine local full-matrix duplication and repeated context/evidence audits; protected CI, approvals, live acceptance and ADR-0015 delivery remain unchanged. No engine work or new product approval is supplied by this maintenance.

## Approval receipt

The human requested concurrent jobs, CI at task finalization rather than every intermediate documentation push, automatic merge at task completion, branch removal and PR closure. After inspecting actual configuration/capacity and explaining impacts, the human selected **"Deux runners locaux"** and **"CI adaptée aux changements"**. The latter authorizes mandatory state/documentation checks without engine recompilation for pure documentation; code, CMake, dependency, CI, scripts or unrecognized changes require the complete matrix, with one required aggregate check demanding every applicable result. No unexecuted test is reported as passing.

This explicitly amends the prior agent no-auto-merge policy for trusted, approved and validated task delivery, not product/architecture/GPU approval gates. Existing main no-force-push/no-deletion/no-bypass protections remain. Backend/ECS/rendering decisions are unchanged.

Clarification approved 2026-10-12: after 0015:T002 source CI, the human states
"You can merge if everything is good" and explicitly requests /next authorize
assistant merge without end approval. T005 makes R4/R5's existing authority
explicit in AGENTS and /next after T002's source/receipt delivery. Required
architecture/GPU approvals, acceptance, review, current-head protected CI,
exact-head guard and owned cleanup are unchanged; no physics task starts.

Single-PR amendment approved 2026-10-13: the human states "everything should
fit into one PR so we can also gain a lot of time" and selects **"Durable
GitHub evidence release"** after the final-head/expiring-artifact tradeoff.
This authorizes same-private-repository evidence releases for final CI/raw
logs and an actual post-merge delivery receipt instead of separate receipt/
closure PRs. Local evidence and owning code/contracts remain in the one PR.
Current-head applicable CI, exact-head merge, approvals and owned cleanup
remain mandatory. A committed [v] publication snapshot is not a future pass;
its linked published receipt proves terminal delivery. The next ordinary
task PR folds that verified prior receipt into the Git ledger/checkpoint;
no dedicated bookkeeping PR or direct main commit. No expiring-only waiver,
new external service, privileged runner token or evidence-release immutability
setting change was approved. ADR-0015 owns this amended delivery boundary.

Local-validation amendment approved 2026-10-14: after discussing duplicated
local/CI checks and workflow overhead, the human states **"Reduce what you
think is right and can make things faster without regression. Dont overdue
things"**. T007 applies focused local build/tests and actual changed-path
smoke, with additional local configurations when the affected risk warrants
them. Full protected CI still runs once at finalization for code/instructions.
Read current required context and verify the selected predecessor receipt
once per invocation unless relevant inputs change; preserve recovery checks
after restart. No evidence-release waiver, framework, engine scope change,
test suppression or new privileged automation is authorized.

## Requirements

- R1: Intermediate work uses draft PRs. Draft runs consume no self-hosted jobs. Ready/open non-draft PRs run final checks; every later changed final commit is revalidated. Manual dispatch runs full validation. Remove duplicate push-to-main CI; test the PR merge result against main and retain strict up-to-date protection.
- R2: Classify the entire PR delta, including deletes/renames, conservatively. Only an explicit allowlist of non-executable documentation/evidence is documentation-only. Code/build/dependencies/workflow/scripts/agent policy or unknown files require all existing six build/test presets, static analysis and formatting. Project-state validation always runs for a final PR. One required `quality-gate` fails on failed/missing/cancelled applicable checks; intentional non-applicability is explicit, not a fabricated pass.
- R3: Two separately installed Windows x64 self-hosted runners on the existing trusted host, separate services/workspaces, same least-privilege NETWORK SERVICE account and installed toolchain. Preserve STATION. Cap each build to eight workers. Prove two distinct registered runners execute overlapping actual CI jobs; registration alone is insufficient. Do not promise a timing improvement before measurement.
- R4: Trusted task publication uses native GitHub auto-merge/merge on the exact reviewed head only after local acceptance, approvals and review are satisfied. Required applicable CI and conversations remain blocking, with no administrator bypass. Use merge commits to retain ledger commit ancestry. Enable remote head deletion; observe MERGED and branch absence. Return to main with fast-forward only and safely delete only the owned merged local branch. Close a linked issue through an actual closing reference; never invent an issue or close an unrelated one.
- R5: One owned implementation/documentation PR per task. Put code/contracts/local evidence in that PR; retain generated final CI evidence and actual merge/cleanup receipt as assets of a dedicated evidence release in the same private GitHub repository. Declare its deterministic link in the task ledger before final CI. Verify published assets/digests and task/PR/head/base/tested-merge/run/merge identities; missing/mismatched proof remains publication-blocked. Do not mutate the final tested head or open receipt/closure PRs. Reconcile the verified terminal receipt into Git snapshots in the next ordinary task PR; never fabricate a future pass or copy statuses to a new head.
- R6: Update the operational protocol, owning ADR/navigation, setup and toolchain instructions, checkpoint/index/catalog and this bundle. Record actual commands/head/base/environment/results and raw evidence; blockers stay unfinished. No final feature closure before all required live checks/publication are observed.
- R7: Routine source tasks use one relevant local Debug build, affected behavioral tests and real changed-path smoke; broaden local checks for compiler/configuration, memory/UB, dependency or measured-performance risks. Do not duplicate the entire protected matrix locally by default. Keep full applicable current-head CI, constitutional DoD, every required GPU/UI scenario and actual approval. Context/recovery/evidence handling is single-pass until relevant inputs change, not a new status cache or missing-proof shortcut.

## Non-goals

No GitHub-hosted paid runner migration, new engine/dependency/renderer behavior, shared compilation workspace, privileged CI token, untrusted-contributor execution, validation waivers, cache/status spoofing, automatic rebase/force push, merge queue or unrelated branch deletion. Changing main protection never uses an empty required-check list.

## Acceptance

1. Native Git-fixture scenarios classify doc-only, source/build/CI/unknown, deletion/rename and invalid-ref failures correctly.
2. Actual draft PR produces no self-hosted execution; Ready triggers current final CI. Full-change PR executes every existing compiler/test/analysis/format check; documentation-only task PR executes mandatory lightweight checks without claiming skipped tests passed. T006 proves one PR plus durable native evidence release, not another documentary PR.
3. A failed applicable check cannot produce a successful aggregate result. Missing/cancelled checks block it too.
4. STATION and the second NETWORK SERVICE runner are online, isolated, and execute overlapping observed CI jobs with the eight-worker cap configured.
5. Main requires the Actions-app aggregate with strict freshness/no bypass; native exact-head task merge and owned remote/local cleanup are observed. Under amended R5, final evidence/delivery receipt is published and downloaded/verified from the same private repository's declared evidence release without another PR.
6. Evidence and protocol converge; maintenance does not start physics or declare M15 complete.
7. T007's active instructions and 0018 V-CODE agree on focused local validation with risk-triggered expansion and unchanged full protected CI/live acceptance. Required checks are not waived, historical results are not rewritten, and delivery still uses one PR plus its verified durable receipt.
