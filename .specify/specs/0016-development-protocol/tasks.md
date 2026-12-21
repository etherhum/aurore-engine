# Tasks: 0016 - Development Protocol Maintenance

Status: COMPLETE (2026-10-09). Human-authorized maintenance delivered through PR #62 with nine observed green CI checks and active main enforcement. No automatic merge; engine M5/M14 acceptance and M15 approval remain separate.

- [x] T001 — Establish scope, ownership, branch and evidence baseline.
  Depends on: none
  Acceptance: approved spec/plan identify preservation, approval and publication boundaries.
  Evidence: human request to implement audit fixes; base `260de38`; branch `chore/ai-development-protocol`; initial changes limited to PROJECT_STATUS and four M15 drafts. Git history identifies M12/M13 closure and M14 PR #61 without treating commit messages as missing UI evidence.

- [x] T002 — Reconcile feature requirements, task ledgers and M15 drafts.
  Depends on: T001
  Scope: existing feature-bundle reconciliation 0001-0015; resumed delta is M5 capture-acceptance recovery, M14 states and machine-readable M15 prerequisites. No engine implementation.
  Read: constitution, checkpoint/index, owning feature specs/plans/tasks and their recorded approval/evidence; retain the existing M15 drafts.
  Acceptance: R1/R2; closure discrepancies are evidence-backed, M14 required live verification pending, M15 contracts coherent and still DRAFT.
  Validation: scoped document convergence and state checker; persist all four M15 drafts.
  Resume acceptance: T011 is non-complete, its repeated-load/upload observation remains required, T012 depends on T011; M15 dependencies use qualified/local IDs without approving any draft.
  Approval: 2026-10-09 human choice “Maintenir la capture requise”; 0005:T012b isolates missing proof and T017/current dependent closure remains pending.
  Before-publication local evidence (2026-10-09, working tree at base260de38): real checker consistent/ready true; M5 T012b/T017 and M14 T011/T012 pending, M15 all DRAFT/unstarted dependencies explicit. Reviewer approved convergence; subsequent observed draft/context delivery is recorded in T007.

- [x] T003 — Reconcile architecture authority and persistent navigation.
  Depends on: T001
  Scope: ADR-0003/0006/0010 factual baseline/viewport exceptions, current contract map and existing issue/debt registries; preserve earlier architecture reconciliation.
  Read: affected ADRs, editor viewport and Vulkan instance/frame/resource code, historical 0012 approval/task/plan records and existing ownership contracts.
  Acceptance: R1/R6; ADR amendments and current map describe actual boundaries, significant prior decisions and persistent limitations are indexed without changing engine code.
  Validation: inspect linked contracts and source evidence; check referenced paths.
  Approval: 2026-10-09 human choice “Conserver et documenter” explicitly retains the simple direct viewport path; no historical approval or renderer change is invented.
  Evidence: source and dated approval reconciliation reviewed; 188 local Markdown path links and 31 heading anchors resolved. Vulkan API1.3/fence/binary-sem/runtime-vs-SDK facts, viewport exception and CPU-cache/Device-GPU ownership documented without scheduling/API changes. Raw link results and reviews are retained below.

- [x] T004 — Repair native quality probes, formatting and CI adapter safety.
  Depends on: T001
  Scope: native environment/quality probes, compiler-mode selection, CI/setup and formatter-only corrections. Sanitizer runtime and analysis follow the bounded T004b/T004c records below.
  Read: quality/environment scripts, toolchain/setup, CMake/presets, CI and the observed failing diagnostic/format output.
  Acceptance: R5/R6; formatter failures cannot be masked, project code coverage includes samples/benchmarks, empty tests fail, supported quality checks are executable and unsupported capabilities are explicit.
  Validation: formatter failure smoke; documented configure/build/test/analysis/sanitizer commands; native script error paths.
  Approval: 2026-10-09 human choice “Séparer bloquant et conseil”; all configured tidy families still execute, with explicit blocking checks and retained advisory output. Sanitizer ABI/tooling corrections are recorded in plan.md.
  Local evidence: environment exit0 with real x64 VS19.51.36252/LLVM22.1.8/SDK1.4.357, Git2.54/CMake4.4/Ninja1.13.2/Pwsh7.6.6; loader summary retains its OBS-layer warning and claims no rendered validation pass. Format147files exit0; bad-first/good-last fixture exit1. Both compilers: Debug135/135 and Release132/132; all project families built. Native PATH/header-order failures fixed; subsequent published CI evidence is recorded in T007.

- [x] T004b — Make Debug sanitizer configurations ABI-compatible and prove them.
  Depends on: T004
  Requirements: R5/R6; supported real ASan/UBSan, no disabled checks or fake fallback.
  Scope: sanitizer-only CMake/presets, fetched Catch2 instrumentation/runtime PATH and private reflection-error formatting frame; diagnose the original malformed-JSON failure without altering parsing/type/message. No production ABI/runtime policy change.
  Read: actual compiler/runtime/archive directives, LLVM Windows runtime/link source, MSVC STL annotation rules, failed logs and existing reflection test/source.
  Acceptance: configured instrumentation detects intentional memory/undefined faults in throwaway consumers and the full Debug suites pass; preserve annotations/mismatch checks and original malformed-JSON test.
  Validation: compiler-object directives, actual fault probes, configure/build/CTest for each sanitizer, original failure under a working native debugger if required; retain logs/JUnit.
  Decomposition: 2026-10-09 native runs revealed separate CRT, STL annotation, Windows runtime-autolink and exception-path issues; isolate this from broad T004 instead of a giant engine cleanup.
  Tool approval: human 2026-10-09 selected “Installer WinDbg et diagnostiquer”; Microsoft installation is a debugging prerequisite, not a project dependency.
  Evidence: clang-asan and clang-ubsan configure/build/CTest each135/135. ASan heap-use-after-free probe clean0/fault1 with real report; UBSan signed-overflow probe clean0/fault1 with real report. Native WinDbg stacks isolated string cleanup; original malformed-JSON test unchanged and now passes with fully instrumented ordinary error frame (TD-0005). Outlined-check experiment failed and was reverted. LLVM Windows autolink source/COFF directives justified fno-rtlib-defaultlib + explicit standalone; no undefined/annotation/ABI check disabled. Raw before/after/debugger/JUnit/probe evidence retained.

- [x] T004c — Apply the approved analysis policy and bounded source fixes.
  Depends on: T004
  Requirements: R5/R9; every family still executes, explicit blocking checks and retained advice.
  Scope: .clang-tidy/.clangd, source-level matrix serialization with unchanged column-major 80-byte cascade ABI, GLM reconstruction in its consumer test, two test-helper copy/move fixes and owning setup records. No enum/API rewrite or added bounds-check cost.
  Read: actual classified diagnostics, cascade source/callers and existing NDC/snapping tests, cache/metadata tests, compilation database and clangd/clang-tidy contracts.
  Acceptance: zero configured blocking diagnostics, full advisory report retained, original geometry/cache/metadata behavior preserved; correct C++23 references through the real database.
  Validation: full quality adapter, matching builds/CTest and throwaway cascade consumer; LSP references. Obtain approval for any materially different fix.
  Evidence: `clang-analysis` configured/built; real quality adapter runs80projectTUs, zero configured blockers, advisory output retained. Matrix/copy/move fixes reviewed, unchanged80-byte column-major cascade ABI; actual throwaway API consumer exits0 after8camera/light cases and valid/malformed reflection handling. Corrected clangd database yields5cascade and12reflection references, not old-dialect guesses. Full compiler/sanitizer suites and147-file format pass retained.

- [x] T005 — Implement one-task resume protocol and compact state checks.
  Depends on: T001
  Scope: existing OMP adapter/template/checker plus isolated behavioral fixtures; reject malformed records/dependencies without rewriting historical ledgers.
  Read: ADR-0012, command/template, checker grammar, current checkpoint/index and active M15 dependency spelling.
  Acceptance: R3/R4; OMP command, task template, index and checker agree; consistency and readiness are distinct; stable/suffixed task IDs and blocked state are supported.
  Validation: real checker execution plus isolated malformed-state/dependency/closure fixtures; OMP command discovery metadata.
  Commands: `pwsh -NoProfile -File scripts/test_project_state.ps1`; `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json -CheckTracked`; read-only OMP RPC `get_available_commands` with no prompt invocation.
  Evidence: `test_project_state.ps1`49independentnativefixtures passed (including duplicate Status order, malformed tasks/dependencies/index, suffixed IDs, cycles, false closure, blocked/draft readiness and publication recovery). Real checker passed after reconciliation. OMP18.8.4 RPC `get_available_commands` lists `next` with source=file; no end-to-end task execution or permission sandbox is claimed. CheckTracked is required again after staged/committed delivery.

- [x] T006 — Validate integration and converge the remediation.
  Depends on: T002, T003, T004, T004b, T004c, T005
  Acceptance: applicable local checks and scoped review have observed outcomes; every audit finding is fixed or represented by a precise engine acceptance/approval blocker; no unrelated changes or fabricated proof.
  Validation: state/quality scripts, affected CMake/CTest configurations, focused reviewer; update task evidence and global rollups.
  Evidence: independent executable/doc reviewers approve final bounded corrections; Code vs Spec vs Plan vs Tasks reviewed against R1-R9. All local required paths exercised above. No renderer scheduling, physics, schema or asset sidecar changed; GPU/capture/live-UI acceptances remain explicit M5/M14 blockers. Feature/milestone is not COMPLETE before T007/T008.
  Durable artifact: `validation-evidence-2026-10-09.zip` beside this ledger contains actual final native logs/JUnit, failed-before ASan/analysis output, debugger stacks, fault/API smoke output, link/anchor results and environment/manifest. Local base/revision scope is working-tree260de38; delivery commits/PR/CI are recorded in T007, not invented retrospectively. Build/evidence is only the local collection location; the tracked archive keeps this proof after cleanup/CI artifact expiry.

- [x] T007 — Publish scoped commits and PR with observed required CI.
  Depends on: T006
  Acceptance: R7; Conventional Commits on the maintenance branch, PR against main, required CI observed; no automatic merge. Keep interrupted delivery pinned with exact commit/PR/run references.
  Validation: inspect staged ownership before each commit; observe GitHub publication/check results.
  Local delivery receipt (2026-10-09): six owned, reviewed commits `90e156d`, `cfc9ab3`, `f184146`, `1ba4827`, `37e0e0d`, `f640a0f`. No blanket staging or unrelated path; raw evidence archive committed. `verify_project_state -Json -CheckTracked` passes with193tasks. A fresh `git archive HEAD` restore independently runs the checker exit0 with the same selected0016:T002 and all required feature/draft context present. Remote PR/CI/enforcement are still unobserved at this receipt, so this task is not complete.
  Remote receipt: branch pushed, PR https://github.com/etherhum/aurore-engine-archive/pull/62 opened without merge. Run37931615193 at2374577 reports8/9pass; ASan fails during build-time discovery with0xc0000139 (entry-point/runtime mismatch), not the original JSON test. Configure selected LLVM runtime, but subsequent vcvars prepended MSVC's same-named DLL. CI now exports the configured runtime path and re-prepends it after vcvars in build/test. Real post-vcvars discovery smoke exits0 and lists135cases; observe the new published run before completion. No unchanged rerun or failure suppression.
  Observed delivery: https://github.com/etherhum/aurore-engine-archive/actions/runs/37935278076 at `a88205b` passes all9checks (GitHubActions app15368): project-state, MSVC/Clang Debug/Release, ASan, UBSan, tidy and format. `gh pr checks62 --watch` exits0. PR#62 remains OPEN/unmerged; independent reviews and local raw archive retained, previous failing run preserved. T008 enforcement remains separate, not inferred from green CI.
  Durable CI artifact: `ci-evidence-37935278076.zip` beside this ledger retains the actual nine-job native reports/JUnit and applied ruleset JSON downloaded before14-day expiry. Its receipt pins a88205b/source run37935278076; local baseline evidence remains in the separate validation archive, not relabeled as CI proof.

- [x] T008 — Enforce main protections and restore the engine checkpoint.
  Depends on: T007
  Scope: GitHub main ruleset/protection settings and final maintenance/global state only; no automatic merge or engine code.
  Approval: 2026-10-09 human authorization to take charge of the reported audit tasks; R8/plan record the bounded policy.
  Read: observed published check names/results, repository permissions/entitlement, GitHub branch-protection API and current engine acceptance ledger.
  Acceptance: require PR and published quality/state checks; block force push/deletion with no routine admin bypass. Observe settings or record a capability blocker; only after delivery restore 0005:T012b awaiting its retained capture comparison, ahead of M14/M15.
  Validation: GitHub API read-back of applied enforcement; final `verify_project_state.ps1 -Json -CheckTracked` accepts the honest engine blocker.
  Evidence: ruleset24792104 `aurore-main-quality-gates` created ACTIVE for refs/heads/main. API read-back shows bypass_actors[], current_user_can_bypass=never, deletion/non_fast_forward blocks, required PR/resolved review threads with zero unavailable human approvals, and all9strict checks bound to GitHubActions app15368. Active branch-rules projection matches; PR#62 OPEN/unmerged/CLEAN. Restore0005:T012b awaiting actual retained capture comparison, not engine implementation. Record-only closure delivery does not backdate native/source CI evidence at a88205b.
  Final state smoke: `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json -CheckTracked` exits0, consistent=true/ready=false, selected0005:T012b,193tasks, no errors; blockers are the retained capture observation and awaiting_verification phase. This proves truthful blocked-state recovery rather than auto-starting physics.

  Subsequent approval receipt (2026-10-09): after the remaining work and
  waiver tradeoff were listed, the human explicitly waived only the
  historical M5 RenderDoc comparison (“Pour M5 oui c'est bon j'accepte de
  renoncer”). 0005:T012b owns the documentary amendment and its publication;
  it supersedes the earlier same-day retain-capture choice without rewriting
  the completed audit's original receipts. T017 convergence, M14 live
  round-trip/cache verification and M15 architecture approval remain pending.
  This continuation does not approve physics, waive Vulkan validation or
  claim a capture result.

  Subsequent human acceptance receipt (2026-10-12): the human authorized
  completed status for manually checked milestones before M15 and accepted
  missing historical captures. 0008:T014/T015 and 0009:T016/T017 own the
  extended capture-waiver amendments. The human separately selected **Full
  workflow manually verified** for M14's live round-trip/same-mesh/clean-
  validation/single-upload requirements; 0014:T011 owns the exact attestation.
  0005:T017 and 0014:T012 own current documentary convergence/delivery.
  PR #62 remained OPEN/unmerged at `e58d7e2`, with all nine checks in run
  37956039624 observed passing; remote main remained `260de38`. No audit
  implementation or historical validation is repeated, no M15 task starts.
