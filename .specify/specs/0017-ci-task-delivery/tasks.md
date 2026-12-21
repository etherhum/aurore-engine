# Tasks: 0017 - Task-final CI and clean delivery

Status: COMPLETE (2026-10-14) — T001-T007 delivered. T007 local contract review and verified exact-head protected CI/native merge/cleanup/published evidence establish amendment convergence. Historical T001-T006 acceptance is preserved; no engine task or new approval is supplied by this receipt.

- [x] T001 — Final, change-adaptive, fail-closed CI.
  Depends on: none
  Requirements: R1/R2; human two-option receipt in spec.md.
  Scope: workflow, scope classifier and behavioral Git-fixture validation.
  Read: spec/plan/research; existing workflow, toolchain and runner contracts.
  Acceptance: draft executes no self-hosted job; ready full-change executes all existing checks; docs-only excludes nonapplicable builds honestly; unknown/code/rename/delete stay conservative; failed/missing/cancelled required results block quality-gate.
  Validation: native scope fixtures, state fixtures/checker, actual draft/ready/full and docs-only CI; inspect native logs and gate outcomes.
  Evidence: integrated working tree at baseline 239b24d (before the later main fast-forward), Windows x64/PowerShell 7.6.6: `pwsh -NoProfile -File scripts/test_ci_change_scope.ps1` exit 0, all 56 real Git fixtures pass; `pwsh -NoProfile -File scripts/test_project_state.ps1` exit 0, all 49 fixtures pass. Real workflow gate run block executed in 13 isolated throwaway scenarios: full/docs/manual success accepted; failed/skipped-required/cancelled/missing checks, failed doc state, inconsistent scope, stale tested head, empty doc delta and doc-only manual dispatch reject with exit 1. Raw inputs/output/proof retained in validation-evidence-2026-10-12.zip. No local compiler/GPU run claimed. Actual draft/ready/full/docs CI pending delivery.
  Live recovery evidence: initial draft run38251194108 at `74b8256` completed with six skipped jobs and no assigned runner. Immediate push/Ready raced: Ready run38251657875 carried the preceding head and was cancelled by draft synchronize run38251661041 at `18ac3e8`; the real quality-gate failed on cancelled dependencies, not passed. Preserve both run/job/log records in the final CI archive. Procedure now observes the remote reviewed head while draft before Ready; a new settled-head run is required. These failed/cancelled runs are not completion proof.
  Full recovery resolution: settled Ready head `b8885503e5b48847bb7347b3d40ea0d3e17286c1`, base `6cdcd93`, tested merge `a4bed5a`, run38252478379: all 11 checks success. Actual configure/build/CTest executed for all six presets; 135 tests each in Debug/ASan/UBSan and 132 in both Release presets, zero failures/skips; clang-tidy/format/state pass. Source PR #64 MERGED at `83cde68252ba2f9965a8997fe712cd75c50ec95e`; raw artifacts, full native workflow log, JUnit, real cancelled-gate log, metadata and merge/cleanup proof are in ci-evidence-38252478379.zip. Docs-only behavior remains pending receipt CI.
  Documentary acceptance: PR #65 head `a6acbd3588a396612d6396555bbe3839731dd088`, base `83cde68`, tested merge `226b786`, run38254757185. Scope/project-state/quality-gate succeeded; full matrix/analysis/format were explicitly skipped as NOT APPLICABLE with no runner assigned, not reported as passing tests. Actual documentary scope covers all five changed regular non-executable allowlisted paths. All raw artifacts/native workflow output, scope/gate and current-head metadata retained in ci-evidence-38254757185.zip. PR #65 MERGED at `ce8cc9143b1e96a97c432430f39a9b47c9d3a0d1`; remote/local owned receipt heads absent. Required R1/R2 behavior and delivery complete.

- [x] T002 — Install and prove the second isolated local runner.
  Depends on: none
  Requirements: R3; human Deux runners locaux selection.
  Scope: safe second-runner service installer, setup contract and live deployment/proof; preserve STATION.
  Read: spec/plan/research; official Windows runner/service configuration; current service and toolchain.
  Acceptance: STATION/STATION-2 online, separate services/workspaces, NETWORK SERVICE; actual distinct-runner CI job overlap with build worker cap eight.
  Validation: reviewed package checksum/configuration path, native elevated setup, service/API inventory, full CI job runner IDs and overlapping timestamps.
  Evidence: non-elevated `pwsh -NoProfile -File scripts/setup_ci_runner.ps1` exits 1 before mutation; actual UAC-elevated invocation exits 0 and verifies official runner 2.337.0 SHA256 `1150692AFA94E71F872017E254EA55B6EECE1EECE3FE7E3A6D4C93D0A1B85CFC`. STATION-2 id23 subsequently online beside preserved STATION id22; both services Running/Auto under NETWORK SERVICE at separate C:/actions-runner and C:/actions-runner-2 paths. Elevated log initially inaccessible to the standard reader was recovered without repeating installation; owned temporary elevation helpers removed. Original bounded installer output and service/API inventory retained in the local evidence ZIP. Actual eight-worker CI job overlap and timing remain pending, not inferred from registration.
  Live deployment acceptance: run38252478379 msvc-debug job114822180470 on STATION-2/id23 ran 12:59:04Z–13:01:33Z; clang-asan job114822180613 on STATION/id22 ran 13:00:06Z–13:02:36Z, 87 seconds overlap. Native configure/build logs show both CMAKE_BUILD_PARALLEL_LEVEL=8 and VCPKG_MAX_CONCURRENCY=8. Services remain Running/Auto/NETWORK SERVICE in separate roots. Full creation-to-last-job wall time 758 seconds versus recorded single-runner baseline 1184; different workspaces/cache/job set, not a controlled benchmark or guaranteed speedup. Source PR #64 delivered and remote/local owned source branches absent; all raw proof in ci-evidence-38252478379.zip.

- [x] T003 — Governed automatic merge and clean task publication.
  Depends on: T001
  Requirements: R4/R5/R6; human automatic merge/branch cleanup request.
  Scope: AGENTS/OMP/ADR/setup checkpoint protocol, GitHub native settings/protection, implementation and docs-only receipt PRs, owned local cleanup.
  Read: spec/plan/research; ADR-0012; current main rules and publication receipts.
  Acceptance: quality-gate required strictly from Actions app with no bypass; exact reviewed approved task head merged, branch remotely absent; safe main fast-forward/local owned-branch deletion; post-CI archives close through a docs-only receipt without starting next task.
  Validation: protocol convergence, state checker, actual native auto-merge/required gate, MERGED/head/base/branch observations, current-head CI and receipt proof.
  Evidence: approved policy/ADR/protocol implemented; native allow_auto_merge/delete_branch_on_merge now true. `gh pr merge 63 --auto --merge --match-head-commit 239b24d0c72f2bfd7e9b7a58b9e8dd1240df17c5` merged the already reviewed/approved nine-check-green PR at `6cdcd937b3b81a4051e1dff5b70e52c73fa98c77` (12:31:30Z); remote feature/0015-physics-foundation absent, owned local branch safely deleted after announced `git fetch --prune origin` / `git merge --ff-only origin/main`. Only stale remote-tracking refs pruned, no unrelated local or remote branches deleted. Only the observed duplicate old-workflow main push run38249576119 was cancelled; required pre-merge proof was not cancelled or reported passing. Ruleset24792104 still requires the old nine checks with no bypass until the actual new full gate passes; maintenance source/receipt merge and required-gate migration pending.
  Source delivery resolution: after all 11 current-head checks passed, ruleset24792104 was changed atomically to required quality-gate from Actions app15368, retaining strict freshness, conversation resolution, main deletion/force-push prevention and an empty bypass list. `gh pr merge 64 --auto --merge --match-head-commit b8885503e5b48847bb7347b3d40ea0d3e17286c1` produced main `83cde68` (13:14:00Z); remote source head absent, main fast-forwarded, only owned local chore/ci-task-delivery safely deleted. No closing issue exists. Repository settings/protection, native merge and cleanup observations retained in ci-evidence-38252478379.zip. Required docs-only receipt remains selected in publication.
  Receipt delivery acceptance: `gh pr merge 65 --auto --merge --match-head-commit a6acbd3588a396612d6396555bbe3839731dd088` produced `ce8cc91` (13:20:51Z) after actual current-head documentary gate success. Automatic remote deletion observed; clean main fast-forwarded, only owned local chore/ci-delivery-receipt safely deleted. No issue was invented/closed. Source/proof PRs #64/#65 are both MERGED/cleaned; raw receipt CI, merge and cleanup proof retained in ci-evidence-38254757185.zip. Completion bookkeeping does not backdate or copy these checks onto its changed head.

- [x] T004 — Maintenance convergence, durable proof and closure.
  Depends on: T001, T002, T003
  Requirements: R6 and all feature acceptance.
  Scope: task evidence/index/catalog/checkpoint, final docs-only receipt and same-task cleanup.
  Acceptance: all native/live/merge/runner proof retained with exact revision/environment; no required blocker hidden; maintenance complete without physics implementation.
  Validation: current-head required CI, final state consistency, actual merged receipt and owned cleanup; no demo/GPU claim for this tooling-only work.
  Evidence: Code vs approved Spec vs Plan vs Tasks converged after actual PR #64/#65 delivery. Source full CI, real cancelled-gate rejection, native fixtures, two-runner build overlap/caps, strict Actions-app protection/no bypass, both exact-head merge commits and owned remote/local cleanup are observed and retained in validation-evidence-2026-10-12.zip, ci-evidence-38252478379.zip and ci-evidence-38254757185.zip. Dashboard/index/catalog completion records these delivered requirements, not future source/receipt CI. Any changed bookkeeping head still requires current lightweight CI/protected publication. Documentation impact checked: owning bundle/status/catalog/index, operational ADR/protocol and runner/toolchain/navigation updated as applicable; approved engine roadmap/physics specs, known issues/debt and performance baselines intentionally unchanged. Existing non-failing Node20-to-Node24 action deprecation annotations retained, not hidden; no unrelated action/dependency migration. Tooling-only result has no engine/GPU demo; human inspection uses `gh run view 38252478379` and runner API/service inventory from the repository root.

- [x] T005 — Explicit guarded assistant merge without final human approval.
  Depends on: T004, 0015:T002
  Requirements: R4/R5/R6; spec.md's 2026-10-12 clarification receipt and ADR-0014.
  Scope: AGENTS, /next, owning ADR/spec/plan/tasks, checkpoint/index/catalog and documentary proof; no workflow/protection/token/engine/API changes or T003 work.
  Read: constitution; PROJECT_STATUS; execution index; spec.md; plan.md clarification; ADR-0014; AGENTS publication rules; /next section 11; toolchain CI/evidence procedure; 0015:T002 delivery evidence.
  Acceptance: assistant performs exact-reviewed-head protected merge and same-task receipt/owned cleanup without final end approval only after required acceptance, actual human/GPU approvals, review and current-head applicable CI; blockers remain binding; no next physics task starts.
  Validation: state checker with CheckTracked, native state/classifier fixtures, actual complete PR scope classification (full for instructions), all current-head full CI checks; native exact-head MERGED/remote deletion/main fast-forward/safe owned cleanup; separate raw-evidence receipt lightweight CI/merge/cleanup.
  Evidence: 2026-10-12, Windows x64/PowerShell; recovered T002 source #67 and receipt #68 before this amendment. Receipt head 5e732e0/base eea44eb, run38268441158 scope/state/quality-gate passed; compiler/analysis/format explicitly not applicable. Exact-head native merge produced main 084cb1136af9ef4af7cb18da72390c35666b5430; remote receipt head absent, main fast-forwarded and only owned local source/receipt branches safely deleted. Raw receipt proof retained in 0015 ci-evidence-38268441158.zip. T005 implementation/validation/publication pending; task does not reopen completed T001-T004 or implement physics.
  Local acceptance/review: guarded authority is explicit in AGENTS and /next and agrees with approved R4/R5/ADR-0014; actual approval/acceptance/review/protected-CI and exact-head guards remain binding, as do same-task receipts and one-task selection. No source/workflow/protection/dependency change. At base 084cb11 on Windows x64, `pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -RequireReady -Json` exits 0, consistent=true/ready=true, selected=0017:T005; `test_project_state.ps1` passes all 49 native fixtures and `test_ci_change_scope.ps1` all 56. Raw local transcripts retained in validation-evidence-t005-2026-10-12.zip. Full current-head instruction CI and native source/receipt delivery remain pending; no GPU demo applies.
  Publication recovery: instruction PR #69 at reviewed 9ce5218e4ce3e201ad8ac7fa5d7d85bfe4571e9a/base 084cb11 observed OPEN/draft before Ready. Actual complete 13-path PR delta classifier reports fullRequired=true because AGENTS and /next are instruction paths; zero errors. Draft run38269408592 skipped, not acceptance. Actual Ready run38269422344 is in progress; no current-head full-CI success or source merge claimed yet. Any post-CI documentary changes stay off this reviewed instruction head and publish through the same-task receipt.
  Full instruction CI/source delivery observed: actual Ready run38269422344 at 9ce5218e4ce3e201ad8ac7fa5d7d85bfe4571e9a/base 084cb11, tested merge 5ec6dd714d4083ec98bbf17f0b78c17ffba36159, passes all 11 checks. Native configure/build/CTest ran all six presets: Debug/ASan/UBSan 135 tests each, Release 132 each, JUnit zero failures/errors/skips. Tidy/format/state/scope and aggregate accepted=true, all dependencies success. Existing Node20 deprecation annotations preserved; no gate/action/dependency waiver. All 11 native artifacts, full workflow output, head/job metadata, JUnit summary and exact merge observation retained in ci-evidence-38269422344.zip, CRC verified. Without requesting end approval, `gh pr merge 69 --auto --merge --match-head-commit 9ce5218e4ce3e201ad8ac7fa5d7d85bfe4571e9a` produced 95886f6913fb9c27269d719997b85f1696e52ed0 at 15:34:09Z. GH reports MERGED at exact reviewed head; remote source branch deletion observed after native housekeeping (initial immediate ls-remote still saw the head, later fetch/prune and ls-remote confirmed absence). Owned documentary recovery edits and CI ZIP moved without overwrite to chore/next-merge-receipt from merged main. No new human approval requested or protection bypassed. T005 remains [v] until actual receipt current-head lightweight CI/native merge/owned cleanup.
  Documentary delivery/completion observed: PR #70 reviewed head 83b82915172abd9795dbeeec937fbb23711a3955/base 95886f6 observed draft before Ready; actual run38271504357, tested merge 11288571c00591f5e3c24b012dc2ba1b4e2b2d5e, passed scope/state/quality-gate, accepted=true, zero errors. All five paths are non-executable documentary/evidence; engine/analysis/format explicitly NOT APPLICABLE, not passing tests. Raw artifacts, native workflow output, run/job/head/gate/scope and merge observation retained in ci-evidence-38271504357.zip, CRC verified. `gh pr merge 70 --auto --merge --match-head-commit 83b82915172abd9795dbeeec937fbb23711a3955` produced 78690d27af9abd478cb6fe4daf18268d1910f890 at 15:38:38Z. Exact reviewed receipt reports MERGED, remote head absent; clean main fast-forwarded and only owned source/receipt local branches safely deleted. Both required source/proof deliveries and cleanup are complete without final end approval; no issue invented/closed and no protection bypass. Contract vs approved Spec/Plan/Tasks converged: explicit guarded authority, unchanged approval/CI/security boundaries and same-task receipt/one-task rule; no physics/API/renderer change. Documentation impact checked: protocol/ADR/owning bundle/toolchain/dashboard/index/catalog updated; engine roadmap/architecture/research/performance/known issues/debt unchanged by this clarification. Completion bookkeeping records observed delivery, must pass its own current lightweight CI and protected publication, and does not backdate that result. Tooling/docs-only: no meaningful engine/GPU demo; from repository root `gh run view 38269422344` shows full actual CI and `gh pr view 69` / `gh pr view 70` show native merged delivery. Next physics task remains unstarted.

- [x] T006 — Single-PR delivery with durable same-repository evidence.
  Depends on: T005
  Requirements: amended R5/R6; user's 2026-10-13 one-PR request and exact
  selected answer "Durable GitHub evidence release" in this conversation.
  Scope: owning constitution/ADRs/spec/plan/task records, AGENTS, OMP /next,
  task template, setup/toolchain, architecture/index/catalog/checkpoint.
  Preserve existing CI workflow/classifier/protection, compiler/sanitizer/GPU
  gates, runner contents:read and old delivered ledgers/archives. No engine work.
  Read: constitution; status/index; full 0017 spec; publication plan/ADRs;
  existing AGENTS/next/template/toolchain/state-parser/CI triggers; official
  release creation/assets/retention contracts (research.md).
  Acceptance: exactly one owned PR; final native evidence/delivery receipt
  published and re-downloaded from its same-private-repository evidence release
  with identities/digests verified; no post-CI source-head edit, receipt/closure
  PR, copied status, direct main mutation or premature [x]. Recovery verifies
  the linked receipt before successor selection; next ordinary task PR folds
  only observed prior completion facts into Git snapshots.
  Validation: native state checker/49 fixtures and scope/56 fixtures; actual
  single-PR complete-delta classification and existing full current-head CI
  for policy/instruction changes; native exact-head merge/owned cleanup;
  real GitHub release upload/download/identity/hash verification. No new
  permanent tests for document wording or native CLI forwarding; real smoke.
  Approval scope: source is the explicit user request and selected storage
  option above, not inferred from prior workflows. Evidence release is not a
  product release or new service; no repository-wide immutable-release setting
  or CI permission expansion. Publication gates and expiring-evidence rejection
  remain. Native published receipt supplements the committed [v] snapshot;
  previous [x] historical records and artifacts remain unchanged.
  Selection: clean main/index at0c932ef71abc17c22f2cb48501b13ec23d2ae952;
  state consistent=true/ready=false solely for idle. T005 physics closure#82
  MERGED at that head, required lightweight acceptance/owned cleanup observed;
  no open PR or overlapping work. Owned chore/single-pr-task-delivery.
  Delivery evidence: https://github.com/etherhum/aurore-engine-archive/releases/tag/evidence-0017-T006
  At the committed prepublication snapshot this destination was pending, not existing evidence; the dated terminal recovery below records its verified publication.
  PR: #83 https://github.com/etherhum/aurore-engine-archive/pull/83
  Local acceptance/review (2026-10-13), Windows x64/PowerShell7.6.6 at
  baseline0c932ef: native verify_project_state.ps1 -CheckTracked -Json exits0,
  consistent=true/ready=true, selected0017:T006,199 tasks. Native state49 and
  scope56 fixtures pass;87 local Markdown file targets resolve, zero missing
  (external/fragment semantics excluded). Real native gh release view for
  declared evidence-0017-T006 exits1 'release not found': expected unpublished
  destination, not delivery or passing acceptance. No source/GPU/local matrix
  run is claimed by this policy-only amendment; instruction changes require
  the actual existing full protected CI on final head before native merge.
  Owned staged whitespace check initially rejected new EOF blank lines;
  corrected only those owned lines, final diff check passes; raw diagnostic
  retained. No warning suppression, test/CI/approval waiver or fabricated status.
  Constitution1.2/ADR0015, amended0014/0012, spec/plan, AGENTS/next/template/
  toolchain and index/catalog/navigation agree on one PR, existing protected
  gates, native evidence.zip/delivery.json, actual late delivery recovery and
  next ordinary PR snapshot refresh. Archived native gate/job/run metadata
  remains usable after Actions expiry; current native PR/tag identities must
  match. No need for new dependency, automation wrapper or privileged runner.
  Documentation-impact check: all owning policy/memory surfaces updated;
  existing engine roadmap/specs/APIs, workflow/scripts/protection/runner settings,
  issues/debt and performance baselines intentionally unchanged. Old task
  receipts/archives remain as-delivered, not rewritten or republished.
  Local commands/link/probe/review/failure proof in
  validation-evidence-t006-2026-10-13.zip. At the committed prepublication
  snapshot, final accepted run/native merge/cleanup/raw evidence/release
  round-trip remained pending at the declared destination; [v] was truthful
  then. No completion was inferred from a destination or future publication.
  **Native delivery/recovery (2026-10-13):** PR #83 is MERGED at
  f3b01e82c67f407f06443fdd124a8c3d9b102822; reviewed head
  d5709cfeb62e08728ae5f66cc83213598b9985b7, base
  0c932ef71abc17c22f2cb48501b13ec23d2ae952, tested merge
  e595d391dddc1a3558f9aa06d31977866d92e9dd. Current full run38404578817
  (https://github.com/etherhum/aurore-engine-archive/actions/runs/38404578817)
  passes all11 native jobs; gate accepted=true with all five applicable
  dependencies success. Six native JUnit reports:166 each MSVC Debug/Clang
  Debug/ASan/UBSan,163 each MSVC/Clang Release; zero failures/errors/skips.
  The declared evidence-0017-T006 release is PUBLISHED, prerelease/nonlatest;
  its tag resolves the exact observed merge. delivery.json and evidence.zip
  were independently re-downloaded and verified twice: receipt/native PR/
  head/base/tested/run/tag/gate/cleanup identities match; both GitHub asset
  digests verified. evidence.zip SHA256
  b78794233a132dbc5bff59624aa0a429fee9acb1e67169d822d2e3f70bc56ea0;
  delivery.json SHA256
  1982050d917a5683162d2d765eef8de55739c46b39816ab965752d388ed1c5e4.
  Outer and16 nested ZIP CRC checks pass; all11 raw artifact digests match
  native inventory. Clean main at delivery/recovery=f3b01e82c67f407f06443fdd124a8c3d9b102822;
  owned remote/local chore/single-pr-task-delivery absent; no open PR.
  **Convergence/reconciliation (2026-10-13):** archived review establishes
  code/spec/plan/tasks convergence, supplemented by the verified terminal
  delivery above; all applicable T001-T006 evidence is complete. T001-T005
  historical original acceptance remains unchanged, not copied to this head.
  These clerical late completion/catalog/index facts are carried in the next
  ordinary0015:T006 PR under ADR-0015, not a separate closure PR or direct
  main write. This maintenance needs no GPU demo and supplies no new product
  approval, physics milestone closure or T007/T008 completion.

- [x] T007 — Remove routine local validation duplication without weakening delivery.
  Depends on: T006, 0018:T003
  Requirements: R7/R6; exact human2026-10-14 reduction request in spec.md.
  Scope: owning operational instructions, ADR-0014 justification, template,
  toolchain and active0018 V-CODE; checkpoint/index/catalog and verified late
  T003 facts. No engine, workflow, scripts, classifier, protection or dependency
  change; no removal of GPU/UI acceptance, approvals or durable receipts.
  Read: constitution; checkpoint/index; full0017 spec and T007 plan; AGENTS;
  OMP /next; template; ADR-0014/0015; toolchain;0018 validation and T003 proof.
  Acceptance: one relevant local Debug build/affected tests/real smoke by
  default, with risk-triggered expansion; unchanged full applicable protected
  CI and every required live scenario/approval. Required context and selected
  predecessor recovery are single-pass until relevant inputs change or restart.
  Historical acceptance/receipts remain intact; no new framework or status cache.
  Validation: native state/scope fixtures, actual offline readiness/tracked
  snapshot and complete-delta classifier; local Markdown targets; contract
  review; actual draft/Ready/full protected CI and native guarded merge/owned
  cleanup plus published release re-download/identity/hash verification.
  Approval: exact human request quoted in spec.md authorizes this bounded
  operational amendment, not renderer/API/data-model changes or CI waivers.
  Selection: clean main/index/worktree at ae35a075f305807313240b3b9ab7bf1d1b336e1e,
  no open PR/other worktree; owned chore/focused-local-validation. Prior T003
  published delivery was verified before this maintenance request; no re-audit
  of unrelated historical receipts or replay of accepted GPU scenarios.
  Local acceptance/review (2026-10-14, Windows x64/PowerShell7.6.6): native
  state49 and scope56 behavioral fixtures pass. Offline preimplementation
  -RequireReady and current -CheckTracked checks exit0, consistent=true/
  ready=true, selected0017:T007,208 tasks. Actual complete PR delta at
  3b81d4a45400d87a2c65e4d77eda50c5a81a1acd classifies full because AGENTS,
  OMP next and template are instructions, not documentation-only.58 local
  Markdown file targets resolve; external/fragment semantics are not checked.
  Main's requirement-to-owner review finds no contract gap: focused local
  checks/risk expansion agree with unchanged protected CI/live/approval/DoD/
  delivery rules. No engine source or validation waiver, new framework,
  wording tests or changed CI/scripts/protection/dependencies. No local engine
  matrix/GPU run or timing improvement is claimed for this policy-only change.
  Documentation-impact review: owning operational/bundle/checkpoint/index/
  catalog and active0018 validation are updated; constitution, product ROADMAP,
  ADR0012/0015/0017, architecture/research/issues/debt/performance intentionally
  unchanged. Historical records/archives retained; only verified late T003 facts
  reconcile here. Raw commands/link/scope/state/review evidence is retained in
  validation-evidence-t007-2026-10-14.zip. No new runnable product/demo applies.
  PR: #90 https://github.com/etherhum/aurore-engine-archive/pull/90 ; sole owned
  chore/focused-local-validation draft; final remote reviewed-head observation,
  Ready/current full CI/native merge/cleanup/publication remain pending.
  Delivery evidence: https://github.com/etherhum/aurore-engine-archive/releases/tag/evidence-0017-T007
  Publication: pending actual current protected full CI, exact-reviewed-head
  native merge, owned cleanup and published prerelease/nonlatest evidence-0017-T007
  re-download/identity/hash verification. Keep this truthful[v] snapshot after
  final CI; no post-CI source/main bookkeeping, second PR or engine task.
  Native delivery/recovery (2026-10-14): PR#90 reviewed head
  `2b14b5093d76360c773b66ffde4e7d0def16ed25`, base
  `ae35a075f305807313240b3b9ab7bf1d1b336e1e`, tested merge
  `e24fa3cb8ee97b5875b3989829bfdb18ad7a9167`, MERGED at
  `07d7b8701cc4af2cdd4ee26a9f408a0391e397a0`. Full run38569639917 all11
  jobs and gate accepted, all five dependencies success; native JUnit177 each
  Debug/ASan/UBSan and174 each Release, zero failures/errors/skips; Tidy88/
  Format162 pass. Both owned refs absent; clean main at merge. Published
  prerelease/nonlatest evidence-0017-T007 tag resolves exact merge; receipt
  re-download/native PR/run/jobs/gate/tested ancestry/cleanup/assets match.
  evidence.zip SHA256 `411682f00a8e5f511e98d9f35f41544af9ecd38b3fabf1772d3a8e3451d3de72`;
  delivery.json SHA256 `7e4bbbd978a55c3c99874cef18cd01293546f9974d9ff1735705817a8573801f`.
  Native asset/raw artifact digests and outer/12 nested ZIP CRC pass. Release
  download HTTP500 recovered through native asset API; no source-head change.
  All14 retained source hashes match and required local acceptance/review was
  already recorded. Original pending/[v] wording above is the committed
  publication snapshot, not current failure. Contract review plus observed
  delivery converge T007/R7 and maintenance; no new product demo applies.
  These evidence-backed late facts reconcile only in ordinary0018:T003a PR.
