# Plan: 0017 - Task-final CI and clean delivery

Status: COMPLETE (2026-10-14) — T001-T007 acceptance, contract convergence and native delivery verified in tasks.md. T007 applies the human-approved focused-local-validation amendment without changing protected CI or ADR-0015 delivery. /next still executes one atomic task.

## Baseline and ownership

Start: clean index/worktree on feature/0015-physics-foundation at 239b24d; PR #63 OPEN/CLEAN with all nine checks passing. Main observed at 55b331f. Maintenance branch chore/ci-task-delivery starts from the delivered approved 0015 head, preserving its docs; PR #63 is a publication prerequisite, not new engine work. Reconcile and explicitly record main integration before publishing maintenance. Never silently rebase or overwrite another actor.

Observed integration: PR #63 native exact-head merge on 2026-10-12 produced
main 6cdcd937b3b81a4051e1dff5b70e52c73fa98c77. Announced fetch/prune and
fast-forward only aligned the maintenance branch while preserving its owned
working tree. Safe deletion removed only the merged local 0015 branch; no
automatic rebase or unrelated local/remote branch deletion occurred.

## Independent bounded slices

1. CI: `.github/workflows/ci.yml`, `scripts/ci_change_scope.ps1`, `scripts/test_ci_change_scope.ps1`. Main owns integration. Keep existing commands/actions/presets and evidence retention. Add draft guards, explicit PR types including ready_for_review/converted_to_draft, dispatch, scope job and fail-closed quality-gate; fetch enough history to classify the entire PR against its base. Aggregate is unconditional after applicable dependencies (except draft), not silently skipped on failure. Tests use actual temporary native Git fixtures, no mocked git or source-text/wiring assertions.
2. Runner: `scripts/setup_ci_runner.ps1` and runner setup instructions. Install STATION-2 under a separate directory; preserve STATION, use NETWORK SERVICE. Verify official runner package hash, validate prerequisites before mutation, fail on occupied/unowned install destination/name and unavailable elevation; never print registration tokens. Main runs setup and actual overlapping CI proof. No fallback to a more privileged interactive-user runner.
3. Main: feature/ADR/protocol/setup quality docs, checkpoint/index/catalog, GitHub required gate/native auto-merge/head-delete settings, final validation and publication.

## Conservative CI applicability

Explicit allowlist: root PROJECT_STATUS/MILESTONES/FEATURES/ROADMAP/README Markdown; Markdown under docs; feature spec/plan/tasks/research Markdown; named CI/native validation evidence ZIPs under feature bundles; established non-executable rendering captures under docs/performance/renderdoc. Unknown extensions/locations, scripts, config, workflows, dependencies, source, instructions and empty/invalid comparisons require full CI or reject invalid inputs. Removed/renamed paths must be considered too; do not hide an old source path behind a new doc name. All tracked executable/symlink/nonregular entries stay full scope.

Documentation-only final runs still validate current tracked state and the CI classifier regression fixtures. Compiler/sanitizer/analysis jobs are explicitly not applicable. Full runs require project-state, all six matrix outcomes, analysis and formatting; matrix aggregate failure is not accepted. The gate's summary records scope and actual result.

## Resource and publication policy

Workflow sets CMAKE_BUILD_PARALLEL_LEVEL=8 for project builds and VCPKG_MAX_CONCURRENCY=8 for dependency builds (official vcpkg environment contract). Two isolated runner processes can schedule different jobs; do not share _work/build/vcpkg working directories. Same machine/global installed SDK, MSVC and LLVM remain read-only prerequisites. These worker caps are not host-process or memory quotas.

Native GitHub merge/delete uses existing maintainer credentials outside runner jobs; workflow GITHUB_TOKEN stays contents:read. Record local acceptance before arming auto-merge; CI passing does not discharge manual approvals/GPU scenarios. Use exact reviewed head guard and merge commits. Main strict required status changes from nine unconditional contexts to quality-gate only after the actual new full gate has been observed green; keep Actions app binding and no-bypass rules.

Current publication follows ADR-0015: exactly one task PR, then generated final CI and actual merge/cleanup receipt as same-private-repository evidence-release assets. Keep [v]/publication snapshot truthful; verify native receipt before recovery, then fold only observed prior completion facts into the next ordinary task PR. No separate receipt/closure PR, direct main commit or tested-head edit; preserve all current CI/approval/ownership gates and existing Git archives.

## Validation

Run native classifier fixtures and existing 49 project-state fixtures once after integration, actual classifier command on the owned delta, state checker with CheckTracked, and applicable quality commands. Validate workflow through actual draft/ready/full/documentary CI, inspect all job outcomes and logs, retain artifacts. Full CI also supplies real runner overlap/cap evidence. Installer requires an elevated Windows shell; current tool shell is not administrator. If elevation cannot be obtained, finish reachable implementation but keep runner/live proof and maintenance incomplete with the exact human command.

## Historical merge-authority clarification (0017:T005, delivered 2026-10-12)

Human-authorized 2026-10-12; prerequisite 0015:T002 source PR #67 and receipt
PR #68 are merged/cleaned before amendment implementation. Start owned
chore/next-merge-authority from observed main 084cb1136af9ef4af7cb18da72390c35666b5430.
Clarify existing R4/R5 authority in AGENTS, /next and ADR-0014: perform guarded
native merge and same-task receipts/cleanup without final human merge approval
only after all required acceptance, actual approvals, review and protected
current-head CI. No workflow/protection/token/engine/API change. Record T002's
observed completion, not future CI. Keep T001-T004's delivered evidence intact.
Instruction changes require full existing CI; retain its native artifacts/logs
through a separate documentation-only receipt with mandatory lightweight CI.
Review contract convergence inline; run state/classifier fixtures, actual PR
delta classifier and live native exact-head merge/cleanup. No GPU demo applies.

## Single-PR amendment (0017:T006, 2026-10-13)

The human explicitly requests one PR and selects durable same-repository
evidence release. AGENTS/next/template/toolchain migrate active publication
instructions together; constitution/ADR-0015 establish late receipt versus
committed snapshot ownership. ADR-0014/0012 preserve historical rationale
with this scoped amendment; no engine, workflow, classifier, runner, token
permission or protection changes. Earlier T005's separate receipt above is
its historical delivered procedure, not the current T006 execution rule.

Declare `evidence-0017-T006` and the actual single draft PR before final CI.
Keep raw local acceptance in the PR; after current full instruction CI passes,
retain original artifact ZIPs/native workflow/job/head/gate/scope/JUnit proof.
Exact-head merge and actual owned cleanup precede constructing schema1
`delivery.json`; separate `evidence.zip` has SHA-256/CRC proof. Prepare native
release as draft with exact observed merge target, prerelease/latest=false;
upload both assets, publish, re-download and verify identities/hash. No
immutable-release setting change or expiring-only evidence waiver.

Existing offline state/classifier fixtures/checks run; actual draft/Ready/
full CI, native merge/cleanup and release round-trip prove the new path.
No wording/wiring tests or permanent forwarding wrapper. Required proof
includes release publication/download failure blocking recovery, not a
pretend green status. Following /next verifies linked terminal receipt,
reconciles prior snapshots on its next ordinary task branch, then runs the
offline checker before successor execution; no second bookkeeping PR.

## Focused local validation (0017:T007, 2026-10-14)

Start clean main at ae35a075f305807313240b3b9ab7bf1d1b336e1e; owned branch
chore/focused-local-validation. The preceding0018:T003 delivery was already
published and verified in this invocation; carry only those observed late
facts here, without replaying its implementation or GPU acceptance.

Amend AGENTS, OMP /next, task template and toolchain local-validation guidance;
align the active0018 V-CODE contract and justify this operational amendment
in ADR-0014. Default source acceptance is one relevant Debug build, affected
existing behavioral tests and real smoke, not six local presets plus full
CI again. Additional local compiler/Release/sanitizer/analysis checks are
risk-triggered and recorded; full protected CI still supplies every applicable
compiler/test/sanitizer/Tidy/Format result before merge. GPU/UI/performance
acceptance, approval gates and feature DoD are unchanged. Read required
context and verify the selected predecessor once until relevant facts change;
collect evidence once without a new framework or weakening recovery.

Validate existing state/scope fixtures, the actual tracked checkpoint and
complete PR delta, local Markdown targets and contract convergence. Instruction
changes require actual full protected CI even though no engine source changes.
Use exactly one PR and evidence-0017-T007 under unchanged ADR-0015. No new
wording tests, workflow/scripts/classifier/protection/dependency changes or
engine task execution. T003a remains the next engine task after maintenance.
