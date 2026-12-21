# Tasks: 0015 - Physics Foundation (Phase 13a)

Status: COMPLETE (2026-10-13) — T001-T006 and consolidated T007/former T008 acceptance delivered with recorded final convergence/DoD. The committed [v]/VALIDATION_PENDING closure snapshot is reconciled from its published, independently re-downloaded and verified native …; full status history in Git)

- [x] T001 — **Go/no-go checkpoint; explicit human approval required.**
      Depends on: 0014:T012
      Present spec.md's full approval scope: (1) independent Jolt thread
      pool and oversubscription tradeoff; (2) proposed 13a foundation /
      13b character-controller split and proposed next-physics-milestone
      schedule; (3) PhysicsBackend public API including driven-pose
      operation, ECS RigidBody/BoxCollider/SphereCollider public APIs and
      ECS -> physics dependency, sample-local sync/internal mapping,
      root-only entities, exclusive shapes/meters/invalid-input policy,
      deletion/removal/reset lifetime, static/kinematic driving and fixed
      accumulation/large-delta policy. Jolt selection alone is already
      decided by ADR-0004. Prior approvals for other features grant no waiver.
      Acceptance: record actual date, exact accepted/rejected scope, and
      approval reference in this task, and reconcile spec/plan before code.
      Original 2026-10-06 drafting was not approval; actual receipt follows.
      Requirements: spec.md R1-R7 and its full architecture approval scope;
      ADR-0004 selects the backend only.
      Scope: approval receipt and owning documentation, no engine code,
      dependency integration, or execution of T002 in this invocation.
      Read: constitution; PROJECT_STATUS; MILESTONES execution index;
      ROADMAP Phase 13; this spec/plan/research; 0014:T012 evidence;
      ADR-0004/ADR-0008; architecture overview; toolchain procedures;
      current core JobSystem interface/implementation and official Jolt
      JobSystem/JobSystemWithBarrier/BodyInterface contracts.
      Validation: explicit three-scope human disposition, documentary
      convergence review, and
      `pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -Json`;
      required publication/CI before [x]. No physics runtime result is claimed.
      Selection evidence (2026-10-12): initial worktree/index clean at
      `30eaa73` on chore/ai-development-protocol; initial state checker exit 0,
      consistent=true, ready=false (idle), 193 tasks. PR #62 is MERGED at
      `55b331f`, all nine head checks pass in run 38233586078. M14 T012 is
      complete; branch feature/0015-physics-foundation starts at that observed
      merge. Stale spec M14 status corrected from existing closure evidence.
      Threading research corrected from official barrier/job documentation;
      no working adapter or Jolt package integration is claimed.
      **Human approval receipt (2026-10-12):** source is the user's answers
      to the three grouped approval questions in this `/next` invocation,
      after presentation of the full contract and corrected threading research.
      Exact selected options:
      - Threading: **"Approve independent pool"** — Jolt JobSystemThreadPool
        alongside core::JobSystem, no core API change; accept possible CPU
        oversubscription and revisit shared workers for measured need.
      - Scope: **"Approve phased delivery"** — M15/13a rigid-body foundation
        and falling-boxes sample, followed by Phase 13b playable character
        controller as the next physics milestone. Falling boxes do not satisfy
        vertical slice #5; no successor bundle/code is started here.
      - API and policies: **"Approve complete contract"** — all spec R1-R7,
        exact plan BodyHandle/MotionType/BodyDesc/BodyTransform/PhysicsBackend
        and RigidBody/BoxCollider/SphereCollider shapes; create/destroy/drive/
        step/read operations; ECS -> physics, never physics -> ECS/RHI;
        sample-owned generation-aware mapping; root-only eligibility;
        exactly one meter-dimensioned shape independent of render scale;
        invalid-input rejection/exclusion without clamping; deletion/removal/
        reparent/reset destruction; configuration recreation resets velocity;
        immediate static and next-tick velocity-aware kinematic driving;
        dynamic position/rotation read-back preserves scale; 1/60-second ticks,
        retained remainder, 0.25-second clamp/discarded excess, negative/
        nonfinite delta rejection without mutation. No interpolation/replay
        determinism. Real-Jolt CPU and live GPU/log acceptance remain required.
      No alternative was selected; no extra feature or validation waiver was
      approved. ADR-0013 records the significant integration decision and
      references this receipt. Spec/plan/research/roadmap/milestone/catalog/
      architecture navigation are reconciled before code. No physics API,
      dependency, backend, demo, serializer or core implementation changed.
      **Local validation/convergence (2026-10-12):** Windows x64 / PowerShell
      7.6.6, owned documentation worktree based on `55b331f`:
      `pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -RequireReady -Json`
      exits 0, consistent=true, ready=true, selected=0015:T001, 193 tasks,
      no blockers/errors. `pwsh -NoProfile -File scripts/test_project_state.ps1`
      exits 0, all 49 fixtures pass. Throwaway native link smoke resolves
      67 local Markdown targets in the ten owned documents, zero missing
      (external URLs/fragment semantics excluded).
      Durable commands/output/scenario/environment/review receipts:
      `validation-evidence-t001-2026-10-12.zip` in this bundle.
      Reviewed approved R1-R7, exact plan APIs/policies and human selections
      against ADR-0013/roadmap/index/catalog/navigation. Source/build/manifest/
      serialization, old accepted ADRs, issue/debt registries and performance
      baselines intentionally unchanged: no implementation/new runtime finding.
      No local physics/compiler/GPU run; those later implementation acceptance
      checks are not asserted by documentary approval.
      **Delivery (2026-10-12):** approval/contracts/ADR and local receipts
      committed/pushed at `5950629b10f66ce5bacaba26daf91cde96bcf395` on
      feature/0015-physics-foundation, PR #63 OPEN/unmerged:
      https://github.com/etherhum/aurore-engine-archive/pull/63.
      `gh pr checks 63 --watch --interval 30` exits 0; all nine checks pass
      at that head in run
      https://github.com/etherhum/aurore-engine-archive/actions/runs/38238044364.
      Required project-state, formatting, four compiler/preset configure/
      build/CTest jobs, Debug ASan/UBSan, and clang-tidy are observed green;
      advisory tidy policy remains unchanged. Original nine `evidence-*`
      artifacts (47 files), run/job/revision metadata and retention commands
      are versioned in `ci-evidence-38238044364.zip` in this bundle before
      upstream expiry. Local approval/state/49-fixture/67-link receipts are
      retained in `validation-evidence-t001-2026-10-12.zip`.
      T001 is complete; M15 and F1501-F1505 remain implementation-pending.
      Completion/idle bookkeeping does not backdate CI results at `5950629`
      or claim physics runtime proof. This invocation does not begin T002;
      observe the final PR-head checks before yielding, never auto-merge.
      Completion-checkpoint smoke: the native `-CheckTracked -Json` command
      exits 0 with consistent=true, ready=false solely because phase is idle,
      selectedTask=null, 193 tasks and zero errors; original output retained
      as state-completion-idle.json in the local evidence ZIP.

- [x] T002 — Dependency and module integration.
      Depends on: T001, 0014:T012
      Approval required: T001 must record the actual accepted architecture;
      M14 T012 must close before integration.
      Add `joltphysics` to vcpkg and the engine/physics module, following
      existing CMake conventions. Confirm actual package/target export
      (confirmed actual Jolt package / Jolt::Jolt target during T002).
      Scope: manifest, engine build integration, private Jolt integration.
      Acceptance: link a scoped real-backend smoke executable initializing/
      shutting down Jolt; record actual compiler/preset/command/output.
      No empty public API placeholder counts as the completed module.
      Requirements: spec.md R1/R2; ADR-0004 and approved ADR-0013.
      Read: spec.md in full; plan Module/dependency layout; research package
      integration; ADR-0004/0013; toolchain/windows setup; manifest and
      engine/module CMake conventions; T001 and 0014:T012 delivery receipts.
      Validation: scoped throwaway executable linked to aurore_physics and
      real Jolt; repeat registration/shape creation/teardown and verify factory
      cleanup. Run all six compiler/test presets, formatting, clang-tidy,
      tracked state/fixtures and current-head protected CI before delivery.
      Non-goals: T003 public data/API, T004 simulation/layers/pool, ECS sync,
      GPU demo and serialization. No new public placeholder header.
      Selection evidence (2026-10-12): clean main/index at d63157b; initial
      state consistent=true, ready=false only for idle, 197 tasks. PR #66
      MERGED; run38255545431 scope/state/gate pass, other jobs nonapplicable;
      remote and local closure branches absent. T001 and 0014:T012 delivered.
      Implementation starts on owned feature/0015-jolt-integration from that
      integration base; no overlapping work or other selected task observed.
      Implementation: aurore_physics STATIC publicly links core, privately
      links Jolt::Jolt; private JoltRuntime installs default allocator hooks,
      owns embedded factory/type registration, rejects an overlapping owner,
      unregisters types/default material and clears global factory on teardown.
      No public placeholder/API, solver, pool, layers, ECS or demo added.
      Formatter uses the existing prerequisite-header category for Jolt.h.
      Blocker: actual clang-asan Jolt smoke link fails with lld-link
      `/failifmismatch: mismatch detected for 'annotate_string'`:
      aurore_physics.lib(jolt_runtime.cpp.obj)=1, Jolt.lib(BoxShape.cpp.obj)=0.
      This is a real static-library annotation incompatibility; ordinary
      CTest not pulling Jolt objects cannot discharge backend ASan acceptance.
      No annotation, ABI check, test or sanitizer was disabled. No retry of
      unchanged failed ASan link. Raw failure retained in local evidence.
      Unblock: human approval of a scoped ASan-compatible Jolt dependency
      build (prefer vcpkg overlay/sanitizer variant, same pinned source), then
      prove real smoke/full gates and review/publication before T002 completion.
      Local evidence (2026-10-12), Windows x64/PowerShell 7.6.6, VS18.8.1
      MSVC19.51.36252/LLVM22.1.8, owned worktree based on d63157b:
      `cmake --preset <preset> -DCMAKE_PROJECT_Aurore_INCLUDE=<throwaway-hook>`,
      `cmake --build --preset <preset> --target aurore_jolt_smoke`, real exe:
      msvc-debug/msvc-release/clang-debug/clang-release/clang-ubsan pass two
      cycles each: BoxShapeSettings registered, actual unit-box volume=1,
      duplicate owner rejected, factory/default material null after teardown.
      clang-asan fails before execution with the exact linker mismatch above.
      Successful smoke hooks are removed by `cmake --preset <preset> -U
      CMAKE_PROJECT_Aurore_INCLUDE`; no permanent smoke target/test added.
      `cmake --preset clang-analysis`, build, `verify_quality.ps1 -Check Tidy
      -BuildDirectory build/clang-analysis`: pass all 81 project translation
      units. A single new advisory says optional factory's explicit empty
      initializer is redundant; retained for explicit construction invariant,
      no suppression/runtime cost. Existing advisory backlog retained.
      `verify_quality.ps1 -Check Format`: pass 149 files. Native state fixtures
      pass 49; CI scope fixtures pass 56. LSP diagnostics on both private
      runtime files: no issues after configure supplied installed includes.
      State checker: consistent=true, ready=false for explicit blocked task
      and awaiting_approval only, selected=0015:T002, 197 tasks, zero errors.
      Review: exact approved module boundary preserved, source/package export
      confirmed, lifecycle exercised; T003+ APIs/solver/workers/sync not claimed.
      Documentation-impact check: owning spec/plan/research/tasks/status,
      catalog/index/architecture and KI-0013 updated; roadmap, accepted ADRs,
      technical-debt and performance baselines unchanged (no approved scope
      reversal, measured performance change or additional deferred feature).
      No GPU acceptance is required by T002 or claimed; no meaningful visible
      self-demo exists until the later physics_demo task.
      Full local `cmake --preset <preset>`, `cmake --build --preset <preset>`,
      `ctest --preset <preset> --output-on-failure` pass all six presets:
      135 tests each msvc-debug/clang-debug/clang-asan/clang-ubsan; 132 each
      msvc-release/clang-release; zero failures. This exercises existing
      consumers, not Jolt ASan linkage (no permanent test pulls its objects).
      All temporary CMake hooks restored to permanent configuration. Raw
      native matrix/tidy/format/fixture/smoke output, input smoke/driver,
      failure history, source SHA256 and environment/review retained in
      `validation-evidence-t002-2026-10-12.zip`; transcript-only logs are not
      substituted for native child output. Required actual Jolt ASan smoke
      and final protected current-head CI remain pending.
      Additional documentary smoke: 100 actual local Markdown file targets
      in nine owning/affected documents exist (external/fragment semantics
      excluded); native tracked state returns consistent blocked checkpoint.
      Evidence archive CRC verified; throwaway source/driver/hooks removed
      after retention. No permanent wiring/default-value tests introduced.
      Checkpoint publication: a57e18e8d2a3219daa03c3631a15980a626bcd6f committed
      and pushed on feature/0015-jolt-integration; PR #67 observed OPEN/draft
      at that exact head, https://github.com/etherhum/aurore-engine-archive/pull/67.
      Coherent blocked checkpoint only, not completed T002. No Ready transition,
      final protected CI acceptance, merge or branch cleanup claimed. Resume
      this same task after explicit sanitizer dependency-build disposition.
      **Human approval amendment (2026-10-12):** source is the user's exact
      selected answer **"Approve vcpkg ASan variant"** in this invocation,
      after the actual annotate_string failure and official-source research.
      Authorized: same pinned Jolt source, matching clang-cl ASan annotations
      through scoped vcpkg configuration; preserve ordinary presets, other
      dependencies' compiler settings, Debug consumer and all validation gates.
      No annotation suppression, waiver, public API/simulation scope extension
      or T003 implementation authorized. Preferred per-port triplet variant
      keeps the existing official port and ABI-tracked compiler/toolchain.
      Approved-variant runtime proof: same original smoke input, actual
      `cmake --preset clang-asan -DCMAKE_PROJECT_Aurore_INCLUDE=<throwaway>`,
      build aurore_jolt_smoke, executable exit 0. Two cycles register actual
      BoxShapeSettings/create volume=1/reject duplicate owner/clear factory
      and default material, with no ASan report. Original failed link is
      retained rather than relabeled. Ordinary static Jolt remains unchanged
      in other presets; only this vcpkg dependency is built clang-cl ASan.
      Actual Jolt cache: LLVM22.1.8 clang-cl, -fsanitize=address/frame pointers,
      Release /MD, official pinned 5.6.0. llvm-readobj --coff-directives on
      installed Jolt.lib reports 144 annotate_string markers, all =1.
      Throwaway cmake -P triplet probe: non-Jolt settings equal baseline and
      contain no compiler/sanitizer override; Jolt-only settings selected.
      Overlay-triplet hash invalidates ordinary package cache entries even
      though their settings stay baseline; observed one-time rebuild is not
      broader instrumentation or a package/version change. No cache hash or
      compiler tracking is disabled. Root/CRT probe failures retained with
      exact diagnostic/fix history; supported probes now compile/link.
      Final approved-variant local matrix (same commands/presets as above):
      all six configure/build/CTest pass again; 135 each Debug/ASan/UBSan,
      132 each Release, zero failures. Recovered real-Jolt ASan smoke supplies
      the missing new-backend proof; existing CTest is not substituted for it.
      Final analysis passes 81 TUs, format 149 files. Existing advisory output
      retained; only new optional-empty-init advice reviewed as above.
      Installed ASan ABI metadata explicitly hashes both compiler/root env
      inputs plus triplet/chainload/compiler identity. Official port version,
      source archive pin and optional features unchanged. No broader compiler,
      dependency, threading, renderer, ECS or public API change introduced.
      Local recovery inputs/raw failures+success/source review/ABI/binary proof
      are retained in `validation-evidence-t002-asan-recovery-2026-10-12.zip`.
      Required final current-head CI/retained CI receipt, actual source merge,
      receipt publication and owned cleanup remain pending. This invocation
      explicitly says never merge; do not arm native merge. Keep [v] and resume
      this same publication, never select T003 while delivery is unfinished.
      Final amended documentary checks: native 49 state/56 scope fixtures pass;
      111 local Markdown targets across 11 affected documents exist; tracked
      state consistent=true, ready=false only for invocation's no-merge
      delivery blocker, selected=0015:T002, zero errors. Local source/plan/
      task/approval convergence reviewed before Ready; required later APIs and
      demo remain explicitly unimplemented, not declared feature complete.
      Validated source/approval/local recovery archive committed and pushed at
      54ca312163cd89435bb942670ded57af750ecf45. PR #67 observed OPEN/draft at
      that reviewed head before Ready. Final source-head required CI is not
      copied from earlier results; retain its native output/artifacts after
      observation. Actual source merge/receipt/cleanup remains pending under
      the invocation's explicit no-merge instruction.
      **Source CI/delivery observation (2026-10-12):** final source head
      e52e941254d73049053705db671118368de86bd6 observed while still draft,
      then Ready. First `gh pr checks --watch` saw the preceding skipped draft
      run38263234609; no acceptance claimed from it. Actual Ready run
      https://github.com/etherhum/aurore-engine-archive/actions/runs/38263287906,
      tested merge 185c369e3931921b2ca47380162c8d2b8d02c9fb/base d63157b,
      passes all 11 checks; targeted `gh run watch ... --exit-status` exits 0.
      Scope full, aggregate accepted=true, all dependencies success. Actual
      six configure/build/CTest jobs: 135 each Debug/ASan/UBSan, 132 each
      Release; native JUnit zero failures/skips. Tidy81/format149/state49/
      scope56 pass. Existing Node20 action deprecation annotations retained,
      no action/compiler/sanitizer policy changed or warning suppressed.
      All 11 downloaded evidence artifacts, full native workflow log, watcher,
      exact run/job/head/base/tested metadata, JUnit and gate/scope proof are
      retained in `ci-evidence-38263287906.zip`, CRC verified, **pending
      versioned receipt**. Source PR #67 observed OPEN/Ready/CLEAN at e52e941;
      user invocation prohibits merge, so no native merge was armed/performed.
      These post-CI status/tasks/KI-0013/ZIP changes are exclusively owned
      uncommitted receipt work on feature/0015-jolt-integration; do not push
      them onto the reviewed source head or claim receipt publication complete.
      After observed human source merge, carry only that owned receipt to a
      documentation-only branch from merged main; actual lightweight CI,
      receipt merge and safe owned cleanup remain part of this same T002.
      **Human delivery authorization (2026-10-12):** the user now states
      "You can merge if everything is good" and requests /next explicitly
      authorize assistant merge without end approval. This supersedes the
      prior invocation's no-merge restriction, not required architecture/GPU
      approvals, review, current-head protected CI or exact-head guard.
      Source e52e941/base d63157b unchanged; all 11 current-head source checks
      remain success and PR #67 OPEN/Ready/CLEAN. Autonomous native merge is
      authorized; T002 receipt remains separate from the instruction amendment.
      **Source merge observed (2026-10-12):**
      `gh pr merge 67 --auto --merge --match-head-commit e52e941254d73049053705db671118368de86bd6`
      merges PR #67 at eea44eb6aa7d2bb771d9e984db8feb0857d88f67 (15:09:11Z).
      GH reports MERGED at the reviewed head; ls-remote reports main eea44eb
      and no remote feature/0015-jolt-integration. No bypass/rebase/force push.
      Announced fetch/prune observes that merge; created owned
      chore/0015-jolt-receipt from origin/main while preserving the three
      exclusively owned documentary edits and new CI ZIP. Source local branch
      cleanup waits for a clean owned worktree. T002 remains [v] until actual
      receipt CI/merge/cleanup; no instruction/source changes in this receipt.
      **Receipt delivery complete (2026-10-12):** PR #68 reviewed head
      5e732e078edb3dadf3f37eb4eb2c39bd7faf5495/base eea44eb observed while
      draft before Ready. Initial watcher saw skipped draft run38268390929;
      actual Ready run38268441158 passed scope/state/quality-gate. Full matrix,
      analysis and formatting explicitly NOT APPLICABLE, not passing tests.
      `gh pr merge 68 --auto --merge --match-head-commit 5e732e078edb3dadf3f37eb4eb2c39bd7faf5495`
      produced 084cb1136af9ef4af7cb18da72390c35666b5430 at 15:14:28Z;
      GH reports MERGED at exact reviewed head, remote receipt branch absent.
      Clean main fast-forwarded after observed fetch/prune; safe branch -d
      removed only owned feature/0015-jolt-integration and chore/0015-jolt-receipt.
      Native artifacts/workflow log/run and merge metadata are retained in
      ci-evidence-38268441158.zip, CRC verified. T002 acceptance and required
      source/receipt delivery complete; no feature closure or GPU demo claim.
      The separately requested instruction clarification is 0017:T005; no
      T003 preparation/implementation. Documentation impact checked: ledger,
      dashboard/index/catalog and known issue updated as applicable; approved
      engine contract/roadmap/ADRs/architecture/research/performance/debt remain
      unchanged by this completion receipt.

- [x] T003 — Jolt-free data/API types (R1).
      Depends on: T002
      Approval required: T001's API contract.
      Scope: physics public headers, private handle bookkeeping. Implement
      BodyHandle/MotionType/BodyDesc/BodyTransform and the approved backend
      interface, keeping the small handle pattern physics-local (no RHI
      dependency and no assumed core handle template). Exactly one shape is
      valid; no Jolt type appears in public headers. Acceptance: consumers
      compile against the approved Jolt-free public contract; T004 proves
      runtime creation/error behavior rather than default-field assertions.
      Requirements: spec.md R1 and approved plan Public data/API; T001 receipt
      (2026-10-12) and ADR-0013 authorize exact types/operations/dependencies.
      Read: spec in full; plan Module/dependency layout and Public data/API;
      T001/T002 delivery evidence; ADR-0004/0013; current math/handle/backend
      header and CMake conventions; toolchain/windows procedures.
      Validation: throwaway standalone consumer of aurore_physics compiles
      both public headers independently and every approved signature without
      directly linking/includes for Jolt, ECS or RHI; run its executable in
      all six compiler/test presets. Run full configure/build/CTest matrix,
      formatting, analysis of the new consumer plus existing TUs, native
      state/scope fixtures and tracked state; actual protected full CI.
      Non-goals: concrete factory/body allocation/handle encoding, descriptor
      validation, solver/workers/driving/timing (T004), ECS and demo (T005+).
      No mock backend/default-field assertions or public fallback is added.
      Selection evidence (2026-10-12): clean main at e6ad4283; state exit 0,
      consistent=true, ready=false only for idle, 198 tasks. Recovered PR #71
      MERGED at exact reviewed 45d5e564, run38272002345 scope/state/gate pass;
      other checks not applicable, owned branches absent, no open PR observed.
      T002 source #67/receipt #68 are delivered. Owned API branch starts at
      observed main; stale dashboard publication warning corrected from
      native delivery evidence. Invocation says never merge: later source
      merge/receipt/cleanup will remain an explicit publication blocker.
      Implementation/smoke (2026-10-12), Windows x64/VS18.8.1 MSVC19.51.36252/
      LLVM22.1.8, owned worktree based on e6ad4283: added exact approved types
      and abstract signatures in body_handle.hpp/physics_backend.hpp, with
      PUBLIC physics include directory and unchanged core/Jolt dependencies.
      No public factory fallback, body allocator or Jolt ID encoding; those
      concrete resources belong to T004. Both headers compile independently
      in a throwaway consumer linked only to aurore_physics/compiler options.
      `cmake --preset <preset> -DCMAKE_PROJECT_Aurore_INCLUDE=<throwaway-hook>`,
      `cmake --build --preset <preset> --target aurore_physics_api_smoke`, real
      executable exit 0 for all six presets. Compile-time consumer checks
      every approved signature; actual output identifies the consumer and
      explicitly says no simulation invoked. No mock/default-value test.
      Smoke hook removed by native configure -U after each preset.
      Environment mandatory checks pass; existing OBS layer version warning
      retained (enumeration only, not clean-rendering proof). Formatting
      passes 151 files; LSP reports no issues in either public header after
      configure refreshed include paths. Full matrix/analysis/CI pending.
      Native 49 state fixtures pass. Combined state+scope command reached its
      120-second tool deadline during classifier fixtures, with no reported
      fixture failure; incomplete classifier result is not a pass. Preserve
      exact output and rerun only classifier with a 300-second deadline.
      Final local acceptance/review: all six native configure/build/CTest
      presets pass: 135 tests each Debug/ASan/UBSan, 132 each Release; native
      JUnit zero failures/errors/skips. `cmake --preset clang-analysis`, build,
      `verify_quality.ps1 -Check Tidy -BuildDirectory build/clang-analysis`
      pass 81 project TUs; separate actual consumer main/handle clang-tidy
      commands also exit 0 and exercise the new public headers. New advisory
      enum-width/default-number/special-member advice is retained: preserve
      the explicitly approved API/ABI rather than rewriting it for style.
      No suppression, dependency, compiler, core, ECS or renderer change.
      Classifier rerun with only deadline increased passes all 56 fixtures
      in 79.67 seconds. Native tracked state with RequireReady exits 0,
      consistent=true/ready=true, selected=0015:T003, 198 tasks, zero errors.
      Code vs approved spec R1/plan API/task consumer acceptance converged;
      no runtime simulation or descriptor rejection is claimed by T003.
      Native environment/smoke/matrix/JUnit/tidy/format/state/fixture output,
      original deadline failure, throwaway consumer/driver and source hashes
      are retained in `validation-evidence-t003-2026-10-12.zip`, CRC checked.
      All seven configure hooks restored; temporary consumer/scaffolding
      removed after evidence retention. No permanent default/wiring test.
      Documentation-impact check: status/catalog/index/spec/plan/tasks and
      architecture navigation updated; ROADMAP, accepted ADRs, research,
      known-issues/debt and performance baselines intentionally unchanged
      (no new decision, runtime defect, measured cost or feature scope).
      No meaningful GUI/GPU self-demo applies; factory/simulation remains
      T004. Full current-head protected CI and durable CI receipt remain
      required. Invocation prohibits merge: source/receipt merge and owned
      cleanup are an explicit blocker, never permission to select T004.
      Draft publication observed: approved source/contracts/local archive
      committed/pushed at a7baff63cfee1fcefd004a720576fdabfa04cfec on
      feature/0015-physics-api; PR #72 reports OPEN/draft at that exact head,
      base e6ad4283, https://github.com/etherhum/aurore-engine-archive/pull/72.
      Final bookkeeping head must be observed while draft before Ready;
      protected full CI is still pending, not copied from local results.
      Invocation prohibits merge; no auto-merge/source merge/receipt delivery
      or branch cleanup is armed or claimed. Keep this same T003 selected.
      Full current-head CI observed (2026-10-12): final reviewed source
      2c9e34510f5acfa604bf606f03ee87b1b2d21bb2/base e6ad4283 was observed
      OPEN/draft before Ready; actual full 11-path classifier valid=true,
      fullRequired=true, zero errors. Initial watcher saw only skipped draft
      run38277541592, not acceptance. Actual Ready run38277590926 at that head,
      tested merge eef75d452941a1610428d066258904248c7e1530, passes all 11
      checks; targeted `gh run watch 38277590926 --exit-status --interval 30`
      exits 0. All six configure/build/CTest jobs execute; native JUnit 135
      each Debug/ASan/UBSan, 132 each Release, zero failures/errors/skips.
      Native tidy81/format151/state49/scope56 pass; full gate accepted=true,
      every dependency success, no errors. Existing Node20 deprecation
      annotations retained; no action/dependency/gate waiver introduced.
      All 11 native artifacts, complete workflow output, head/base/tested/job
      and artifact metadata, JUnit/gate/scope/draft/watcher/ownership proof
      retained in `ci-evidence-38277590926.zip`, 63 files, CRC checked,
      **pending versioned documentary receipt**. PR #72 reports OPEN/Ready/
      CLEAN at exact reviewed 2c9e345; autoMergeRequest is null.
      Current invocation prohibits merge: no source merge/receipt/cleanup
      performed. Only this assistant's post-CI edits to PROJECT_STATUS.md,
      this ledger and the new CI ZIP are owned uncommitted receipt work on
      feature/0015-physics-api. Do not push them onto the reviewed source head.
      After permitted exact-head source merge, carry only that receipt to an
      owned documentary branch from observed merged main; actual lightweight
      protected CI, receipt merge and safe owned cleanup remain this T003.
      Keep [v] and recover publication before any T004 selection.
      **Publication recovery (2026-10-13):** initial inventory matches the
      explicitly owned prior receipt: only this ledger, PROJECT_STATUS and
      new ci-evidence-38277590926.zip, no staged work. State is consistent,
      selected=0015:T003; readiness blocker is the prior invocation's merge
      prohibition, not a new approval requirement. Native GH now observes
      PR #72 MERGED by etherhum at 06b05cb1bdf4936bcb8b1460b17f526a657fdcb9
      on 2026-10-12 19:48:43Z, exact reviewed head 2c9e345 unchanged. Remote
      main matches that merge and source head is absent; no open competing
      PR observed. Source CI archive CRC passes all 63 entries. No delivered
      implementation or full validation is repeated. Fetch/prune observes the
      merge; owned chore/0015-physics-api-receipt starts at that origin/main
      carrying only the three pending documentary files. This invocation's
      guarded native merge authority applies; lightweight receipt CI, merge
      and owned source/receipt local cleanup still required before [x].
      Recovery local acceptance: `verify_project_state.ps1 -CheckTracked
      -RequireReady -Json` exits 0, consistent=true/ready=true, 198 tasks,
      selected=0015:T003; native state49/scope56 fixtures all pass. Original
      CI ZIP retains its 63 historical entries plus observed source-merge
      recovery metadata; required source proof is published in this receipt.
      Documentation-only recovery changes no API/code/config/approval;
      no new engine/GPU/benchmark validation is claimed. Raw recovery
      commands/results are retained for the same-task final closure archive.
      **Receipt delivery complete (2026-10-13):** PR #73 reviewed head
      a9fbd6473cec25fd0bb83b9531ee98a0b972000a/base 06b05cb1 observed
      OPEN/draft before Ready. Ready run38372908159 passes current scope,
      state and quality-gate at tested merge 1c60351effd84e30194fee5979399e18f5cc1c96;
      native scope valid=true/fullRequired=false, gate accepted=true/no errors.
      Engine matrix, tidy and formatting explicitly NOT APPLICABLE, not
      passing tests. Native artifacts/log/head/job/gate/scope/merge proof are
      retained in ci-evidence-38372908159.zip, CRC checked (28 files).
      `gh pr merge 73 --auto --merge --match-head-commit a9fbd6473cec25fd0bb83b9531ee98a0b972000a`
      produces 976729545063e916221b0c4193c9cd5eebca3b56 (08:59:52Z).
      GH observes MERGED at exact reviewed head; remote main matches and
      receipt head is absent. Clean main fast-forwarded after fetch/prune;
      safe branch -d removes only owned feature/0015-physics-api and
      chore/0015-physics-api-receipt. Both source/receipt local/remote branches
      are absent. Source and receipt required acceptance/delivery complete.
      Final convergence: delivered headers match approved plan R1; source
      archive native JUnit confirms all six 135/132 counts with zero failures/
      skips, source gate executes all dependencies. No simulation/GPU claim.
      Recovery commands/state49/scope56/cleanup receipts are retained in
      validation-evidence-t003-2026-10-13.zip. Dashboard/index/catalog updated;
      spec/plan/ADRs/architecture/roadmap/research/issues/debt/performance
      intentionally unchanged by documentary recovery. M15/F15xx remain
      incomplete; T004-T008 unstarted. Owned chore/0015-physics-api-closure
      versions this late receipt proof and completion/idle bookkeeping;
      its own current-head lightweight CI/merge/cleanup still must finish
      before another /next. These records do not backdate its CI acceptance.
      Completion/idle smoke: native `verify_project_state.ps1 -CheckTracked
      -Json` exits 0, consistent=true, selectedTask=null, 198 tasks, zero
      errors; ready=false solely because idle executes no task. Receipt and
      recovery archives CRC pass; required durable source/receipt/local
      references exist. Final bookkeeping CI is not asserted by this smoke.

- [x] T004 — Real Jolt backend and fixed-step behavior (R2/R7).
      Depends on: T003
      Approval required: T001's pool/driving/timing policies.
      Scope: private backend/layer implementation and CPU behavior validation.
      Implement create/destroy/set_driven_transform/step/get_transform,
      two-layer scheme, independent pool/allocator lifetime, descriptor
      rejection and static versus velocity-aware kinematic driving.
      Acceptance with real Jolt: a dynamic box settles at expected floor +
      box half-height within documented tolerance; fractional delta calls
      accumulate without early tick or lost remainder; equal accepted-time
      partitions produce equivalent dynamic poses. A 1-second delta advances
      only 0.25 seconds (at most 15 ticks), with no catch-up on a later zero
      call. Negative/nonfinite deltas reject without state/time mutation.
      Keep uncertain timestep/input boundaries as deterministic isolated
      CPU regression tests; do not claim cross-platform bitwise determinism.
      Record exact scenarios/tolerances/commands and observed results.
      Requirements: approved spec R1/R2/R7 and shape/driving/fixed-step
      contracts; T001's dated approval and ADR-0004/0013.
      Read: full spec; plan module/API/driving/accumulator/behavior sections;
      T001-T003 receipts; pinned Jolt 5.6.0 contracts/official HelloWorld;
      current private runtime/public interface, CMake/test conventions;
      architecture navigation, KI-0013/TD-0005 and toolchain/windows setup.
      Validation: real standalone CPU smoke for falling/settling, shape and
      static/kinematic driving; permanent real-Jolt regression tests for
      uncertain descriptor/time/lifetime boundaries; all six native compiler/
      CTest presets including ASan/UBSan, analysis, format, state49/scope56,
      tracked state, reviewed current-head full protected CI; source/receipt
      merges and owned cleanup before [x]. No ECS/RHI/GPU/mock coverage claim.
      Selection (2026-10-13): clean main/index at d4ae321; initial state is
      consistent=true, 198 tasks, ready=false only for idle. Native PR #74 is
      MERGED at exact reviewed f930495 with run38373464722 scope/state/gate
      success; local/remote closure branch absent, no competing open PR.
      Owned feature/0015-jolt-backend starts at that observed integration base.
      T004 is one runnable backend contract: body/solver/registration lifetime
      and all abstract operations must land together, not null/no-op factories.
      Approved API, threading/dependencies and simulation policies unchanged.
      Private resource choices are reversible: serialized shared registration
      leases outlive every backend resource; upstream two-layer filtering and
      solver defaults, preallocated temporary workspace, independent workers;
      opaque handle identities never alias another live backend or destroyed
      body. No new public configuration, ECS dependency or runtime-ID format.
      Implementation/smoke (2026-10-13), Windows x64, VS18.8.1/MSVC19.51.36252/
      LLVM22.1.8, worktree based on d4ae321: real Jolt factory and every
      abstract operation implemented; public API/core/ECS/RHI unchanged.
      Shared counted registration outlives worlds/shapes/workers; independent
      two-layer worlds use 1,024 body/pair/contact capacities, 10 MiB fixed
      workspace, upstream 2,048 jobs/eight barriers and one/two workers.
      Explicit capacity/update errors, no fallback/suppression; body insertion
      failure teardown respects pinned RemoveBody's prior-addition contract.
      Old/new static support bounds wake sleepers; removal wakes old support,
      unchanged static poses do not wake. Double quaternion normalization,
      exact exclusive dimensions/material validation, never-reused handle
      identities and invalid/stale/foreign diagnostics preserve body ownership.
      Native standalone consumer linked only to aurore_physics/compiler options:
      `cmake --preset msvc-debug -DCMAKE_PROJECT_Aurore_INCLUDE=<temporary-hook>`,
      `cmake --build --preset msvc-debug --target aurore_physics_runtime_smoke`,
      real executable exit0. Five seconds of real fall/contact show box0.48 m
      and sphere0.23 m (expected0.5/0.25, tolerance0.03); moved static floor
      produces box-0.52 m; half ticks, pending/latest kinematic x=2/hold,
      nonfinite delta rejection, simultaneous worlds/survivor/recreation pass.
      Hook removed with native configure -U before permanent test build.
      `aurore_tests.exe [physics] --reporter console` passes 14 cases/506
      assertions: timing/partitions/clamp, descriptor/pose boundaries, robust
      quaternions, unused static/kinematic mass, static contact relocation/
      sleeping support, velocity-aware kinematic contact/hold, ghost removal,
      stale/foreign handles and overlapping backend lifetimes. Tolerances are
      5 cm resting/1 cm stability, 1e-4 equivalent poses, observable >1 m
      kinematic launch followed by settling at0.7 m. No mocks/default tests.
      Prerequisite failure retained: first native environment diagnostic
      exits1 solely for unset SDK/query; selecting actual installed SDK
      resolved by slangc at C:/VulkanSDK/1.4.357.0 makes every mandatory check
      pass. Existing OBS layer API warning is retained, not GPU acceptance.
      First full clang-analysis build hits transient triangle_demo.exe file
      sharing failure; no running triangle process observed, then native
      exclusive access proves the lock cleared without changing bytes/killing
      a process. Retried full build passes. Exact failed/diagnosis/retry output
      retained. New source LSP reports no issues. Full matrix/quality/CI and
      required versioned source/receipt evidence remain pending.
      First six-preset configure/build/standalone smoke/CTest matrix passes:
      149 tests each Debug/ASan/UBSan, 146 each Release, zero failures/skips.
      Original native Tidy fails only new regression TU: GLM quaternion
      operator[] uses pointer arithmetic from the x subobject and triggers
      blocking clang-analyzer-security.ArrayBound. Both invalid-quaternion
      loops now access explicit named-member pointers; all component/NaN/
      infinity cases remain covered, no diagnostic suppressed. Specific TU
      analysis passes after correction. Additional throwaway consumer analysis
      exposes throwing iostream reporting, then implicit int-to-float time
      conversion; nonthrowing C reporting and explicit double conversion fix
      those probe-only issues. Final consumer Tidy exits0, advisory style/API
      advice retained. Before/fail/after commands and reports retained; final
      full matrix and native Tidy/Format rerun on corrected source are underway.
      Native state49/scope56 fixtures pass; tracked RequireReady reports
      consistent=true/ready=true, selected=0015:T004, 198 tasks, zero errors.
      KI-0013's stale T002 pending-receipt wording corrected from observed
      PR #68/084cb113 and owning completed T002 ledger; no ASan policy change.
      **Final local acceptance/convergence:** corrected-source configure/
      full build/standalone real-backend smoke/CTest pass on all six presets:
      149 tests each msvc-debug/clang-debug/clang-asan/clang-ubsan, 146 each
      Release preset; native JUnit zero failures/errors/skips. All six smoke
      executables exit0 with the same real contact/driving/time/lifetime proof.
      Final `[physics]` CLI run passes 14 cases/506 assertions. Native
      clang-analysis full build/Tidy passes 83 project TUs; standalone consumer
      Tidy also passes. Native Format passes 155 files; state49/scope56 and
      tracked RequireReady pass. Advisory enum/API/style/Catch-macro advice
      retained; no ABI rewrite, new suppression, changed gate or weakened test.
      Exact environment/commands/output/source snapshots/hashes, all six JUnit
      reports, original failures/diagnoses/corrections and smoke consumer are
      retained in `validation-evidence-t004-2026-10-13.zip`, CRC checked.
      All six temporary configure hooks removed; throwaway driver removed
      after evidence retention. No scaffolding/mock/public fallback remains.
      Code vs approved spec/plan/task converges for every concrete operation,
      real contact/time/input/driving/lifetime acceptance. No core/public API/
      ECS/RHI/dependency/serialization or materially new policy change.
      Documentation-impact check: owning spec/plan/tasks/research, dashboard/
      index/catalog/navigation and KI-0013 clerical delivery wording updated;
      accepted ADRs, ROADMAP, debt and performance baselines intentionally
      unchanged (no new decision/scope/debt/measured-cost claim). M15/R7 sync/
      live demo remain incomplete. CPU self-demo from repo root after build:
      `./build/msvc-debug/tests/aurore_tests.exe "[physics]"`; expect 14 cases/
      506 assertions, no window/GPU. Actual full current-head protected CI,
      source merge, versioned CI receipt and owned cleanup still required.
      Source/local proof committed in bounded owned checkpoints: backend
      acb5b66, behavioral regressions a9af20c, documentation/native evidence
      112ecf9165c2af1147c557678e521d1ba0b80e53. Draft PR #75 remains the
      owned source delivery. Final checkpoint edits change no tested backend/
      consumer/test source; actual full current-head CI is still required.
      Observe that final remote reviewed head while draft before Ready;
      preserve [v] through source merge/CI receipt/owned cleanup, no T005 work.
      **Security-gated publication (2026-10-13), KI-0014:** reviewed source
      079649138671be2c4779346059ea3f960c3b3727 pushed to private PR #75.
      Immediate GH head9ef9a33 lag was not acceptance; later exact0796491
      observed OPEN/draft before Ready. Before merge, evidence inspection
      identifies sensitive-named PI_TOOL_BRIDGE_TOKEN in the original
      developer-environment-bootstrap.log full environment JSON inside
      validation-evidence-t004-2026-10-13.zip, first committed112ecf9.
      No credential value printed/copied into this record. Returned PR #75
      to draft; autoMergeRequest=null. Ready run38378320406 concludes
      CANCELLED, not acceptance; native partial job/artifact/head proof,
      completed-job logs and exact failed whole-run log fetch are retained
      in ci-evidence-38378320406.zip (26 files/six actual artifacts, CRC pass).
      Whole-run log unavailable for job115232276790; successful-job logs
      fetched separately, never claiming unstarted/cancelled checks passed.
      Rebuilt current validation ZIP from scratch with an allowlisted setup
      receipt instead of environment JSON; CRC passes119 files and the token
      value is absent from every current member. All source hashes/native
      acceptance remain unchanged. Original pushed Git history still contains
      the old archive: current-file sanitation is not credential revocation
      or historical deletion. No native tool/setup helper exposes revocation;
      no permission to rewrite/purge history or infer expiry. Publication
      blocked until actual revocation/rotation/verified expiration and human
      disposition: clean replacement branch without old archive ancestry
      (recommended) or explicit acceptance of revoked credential history.
      Do not Ready/merge or pick T005. After that gate, fresh full current-head
      source CI, exact-head merge, documentary receipt CI/merge and owned
      cleanup remain required; no task/feature completion asserted.
      **Human history disposition and /new handoff (2026-10-13):** source
      is the user's explicit `history_disposition` answer **"Clean replacement
      branch"** to the grouped security questions in this invocation. Approval
      covers closing owned PR #75, preserving/quarantining its old branch and
      publishing only sanitized final content from observed main on a new
      owned branch with fresh full CI; no force-push and no claim that old
      private PR blobs are erased. Do not reopen this approved choice.
      Credential answer was **"I don't even know what is is"**, not an
      invalidation/expiry attestation. The user subsequently requests readiness
      for the next /next and plans `/new`; that is a conversation-reset intent,
      not observed tool-bridge restart or credential revocation. Keep [!].
      Current safe owned checkpoint ce177715d8ebab16dbb9ae41d843c350ecb208a6;
      worktree/index clean, PR #75 observed OPEN/draft at that head with
      autoMergeRequest=null, base/main d4ae321. All C++/test hashes and local
      acceptance are unchanged. No new task, source behavior or roadmap change.
      Exact next invocation recovery:
      1. Read constitution/checkpoint/index/this ledger/KI-0014 and run native
         tracked state. A consistent blocked checkpoint is not T005 permission.
      2. Establish actual old-token invalidation/expiry from authoritative
         tool-bridge lifecycle or host/operator evidence. Native helper docs
         expose no revocation action; actual Python tool proxy is `_ToolProxy`
         in a runtime-discovered omp-python-runner script. Source lifetime
         investigation was interrupted by the user's project-summary request;
         it is not completed revocation proof. If needed rediscover that helper
         via type(tool)/inspect.getfile, without printing environment/token
         values. Do not assume `/new` rotates credentials or ask the human to
         attest unfamiliar tooling without an actionable verified explanation.
      3. Once the credential gate is met, execute approved clean replacement
         against observed integration main; preserve old branch. Never merge
         old PR #75 or copy its unsafe archive ancestry. Only backend acb5b66
         and test a9af20c are code-only checkpoints; do not replay old evidence
         commit112ecf9. Transfer final sanitized content/proof instead, update
         owning branch/checkpoint and record the actual invalidation evidence.
      4. Source code/local proof are already accepted: reuse recorded hashes,
         six 149/146 JUnit/smoke results, Tidy83/consumer, Format155/state49/
         scope56. Revalidate any changed inputs and always require fresh
         full current-reviewed-head protected CI on the clean source PR.
      5. Observe exact-head source merge, separate documentary CI receipt with
         lightweight CI/merge and owned cleanup before [x] or any T005 work.
      Use only current sanitized validation ZIP119 and cancelled-CI ZIP26;
      never extract/copy old credential dumps or treat cancelled run as pass.
      **Lifecycle and development recovery (2026-10-13):** clean initial
      branch/index at47657684; PR #75 OPEN/draft at that same remote head,
      autoMergeRequest=null, observed main unchanged atd4ae321. Native tracked
      state exits0, consistent=true/ready=false, selected0015:T004,198 tasks,
      zero errors; the security blocker is truthful, not T005 permission.
      Runtime-discovered Python proxy confirms bearer POST `/v1/tool`.
      Installed OMP18.10.3 static `eval/py/tool-bridge.ts` recovered from
      omp.exe (SHA256 and exact offsets retained) creates a random UUID/server,
      caches its promise globally and has no expiry/token-rotation path in
      that module. Loopback127.0.0.1:61983 belongs to original omp.exe PID22368,
      created2026-10-13T10:51:38.431946+02:00, before this exposure.
      Non-dispatching requests with body{} return403 for incorrect bearer,
      400 for current environment bearer: authentication succeeds, missing
      session/run/name prevents any tool dispatch. The old credential dump
      was never extracted/submitted; no old-token rejection, host restart or
      invalidation is claimed. `/new` is not this server's token rotation.
      Development verification requested by the human: all eight current
      backend/CMake/test SHA256 values match the retained validated source;
      actual final JUnit XML for six presets confirms149 Debug/ASan/UBSan,
      146 Release, zero failures/errors/skips. Current native command
      `./build/msvc-debug/tests/aurore_tests.exe "[physics]" --reporter console`
      exits0,14 cases/506 assertions. Full matrix was inspected, not rerun.
      Backend development/local acceptance is complete; source/receipt delivery
      remains blocked, not task completion. Static source, host hash/lifecycle,
      probe source/results, current source comparison/JUnit counts and native
      recovery smoke are retained in security-recovery-t004-2026-10-13.zip.
      Exact host unblock: after this response, double Ctrl+C exits the owning
      OMP process. In an external PowerShell run
      `$hostExited = $null -eq (Get-Process -Id 22368 -ErrorAction SilentlyContinue); $bridgeStopped = $null -eq (Get-NetTCPConnection -LocalPort 61983 -State Listen -ErrorAction SilentlyContinue); [pscustomobject]@{HostExited=$hostExited; BridgeStopped=$bridgeStopped}`.
      Both fields must be True; retain that output. Restart `omp --continue`
      from repo root, invoke `/next`, verify recorded shutdown/new bridge
      lifetime, then recover only the approved clean-history T004 publication.
      No physics/source/approval/roadmap change; no T005 work or unsafe old
      archive transfer. The helper bearer belongs to OMP's local tool bridge,
      not Aurore/GitHub; a full environment evidence dump caused this exposure.
      Recovery native state49/scope56 fixtures both exit0; raw output is in
      the same sanitized security-recovery archive. Final tracked state must
      remain consistent/blocked. This is an owned local documentary checkpoint
      only: do not push/Ready/merge the contaminated branch before host unblock.
      The next invocation retains the human's approved clean-history choice;
      plain `/next` is sufficient after verified full OMP shutdown/restart.
      **Verified restart and clean-history recovery (2026-10-13):** human
      confirms "I restarted omp because you had me to do it". Native CIM/TCP
      observation at12:54:03+02:00 finds old PID22368 absent and no listener61983;
      replacement loopback50424 belongs to omp.exe PID19360, created12:53:21+02:00.
      Retained installed bridge source creates a new random UUID bearer inside
      each server closure; ending the old process/server ends its credential
      authority. No historical credential dump extracted/submitted, no claim
      that preserved private Git blobs are erased. KI-0014 lifetime gate met.
      PR #75 observed CLOSED/autoMergeRequest=null; old local/remote
      feature/0015-jolt-backend preserved/quarantined, never merged/force-pushed.
      New owned feature/0015-jolt-backend-clean starts at observed main d4ae321;
      only final sanitized content transferred, no old archive commit ancestry.
      Eight backend/CMake/test SHA256 values match retained validated source;
      all six final JUnit reports confirm149 Debug/ASan/UBSan or146 Release,
      zero failures/errors/skips. Current real `[physics] --reporter console`
      exits0,14 cases/506 assertions. Full local matrix not rerun or backdated.
      Raw shutdown/replacement/native transfer/smoke/quality proof retained in
      clean-publication-recovery-t004-2026-10-13.zip. Fresh reviewed-head full
      protected CI, exact-head source/receipt merges and owned cleanup remain
      this same T004; keep [v], never start T005 during publication.
      **Clean source acceptance/delivery (2026-10-13):** PR #76 reviewed head
      74a93ffc00418fb90f1178ced2af3aa809d71984 observed draft before Ready.
      Initial full run38387217692 passes all11 jobs; concurrent draft event
      run38387217736 is CANCELLED/skipped, not acceptance. Native exact merge
      refuses base policy; protected auto-merge remains OPEN/BLOCKED, never
      bypassed. Disabled auto-merge, returned to draft, observed unchanged head
      and completed/skipped draft run38389130079 before issuing fresh Ready.
      Fresh run38389162824 passes all11 current-head jobs at base d4ae321,
      tested merge20c6993e189cc59ece14a3a9eafff324c0e7d676; quality-gate accepted
      full scope/state/build/analysis/format dependencies without errors.
      Actual native six configure/build/CTest JUnit reports show149 each
      Debug/ASan/UBSan,146 each Release, zero failures/errors/skips. No previous
      checks copied onto this run. Native state49/scope56 proof retained in
      full workflow logs; all11 raw artifacts plus workflow/head/jobs/logs/
      JUnit/gate/scope proof in ci-evidence-38389162824.zip (60 files, CRC pass).
      Earlier successful/cancelled race evidence in ci-evidence-38387217692.zip
      (63 files, CRC pass); original compound local fixture deadline60s retained
      alongside separately successful native state49/scope56, not suppressed.
      `gh pr merge76 --merge --match-head-commit74a93ff` succeeds without bypass;
      observed MERGED at8f7194eeb2590016be8174feb6119bf60e963862,11:31:45Z,
      exact reviewed head unchanged. Remote source head absent; clean main
      fast-forwarded to observed merge and owned local source branch safely
      deleted. Old contaminated local/remote branch remains quarantined.
      Owned chore/0015-jolt-backend-receipt publishes the durable source/CI
      proof from merged main. Keep T004[v] until receipt lightweight CI,
      exact-head merge, durable receipt proof and owned cleanup; no T005 work.
      **Documentary receipt acceptance/delivery (2026-10-13):** PR #77 head
      9b93de7c05ba97556cb9cd4948a79d9adece054e observed draft at base8f7194e;
      draft run38391103618 completed/skipped before Ready. Actual Ready
      run38391140145 passes current scope/state/quality-gate at tested merge
      00b6af79ecff27fbc8994f8027e34c12bdabdcfa; engine matrix/Tidy/Format are
      explicitly NOT APPLICABLE/skipped, not passing tests. Native workflow
      logs retain actual state49/scope56 proof. PR #77 observed MERGED at
      67d202e3b4111810021fa27e0691960b8a6e8e95,11:36:42Z, exact reviewed head
      unchanged. Receipt remote/local owned branches absent; clean main
      fast-forwarded. Raw three artifacts/workflow/head/jobs/gate/scope/log/
      merge/cleanup proof in ci-evidence-38391140145.zip (14 files, CRC pass).
      Publication commands, protection/race/timeout diagnostics and archive
      safety scans retained in validation-evidence-2026-10-13.zip. Source
      full CI proves Tidy83/Format155/state49/scope56; no suppression or new
      policy. Source/receipt acceptance, delivery and owned cleanup observed;
      T004[x] is task closure, not M15/R7 sync/live-demo completion.
      chore/0015-jolt-backend-closure versions the late receipt proof and
      completion bookkeeping. Its own current lightweight CI/merge/cleanup
      remains publication recovery for this same completed task; do not
      claim that future check passed or select another task before observing it.
      KI-0014 resolved by ended bearer authority and approved clean delivery;
      old PR #75/branch/private blobs remain preserved/quarantined, not erased.
      **Completion-bookkeeping recovery (2026-10-13):** initial inventory
      is clean on main f51feeea3abb774476e847785d5fee4408964eca; no staged,
      unstaged or untracked work and no open PR/competing selected task.
      State checker exits0, consistent=true/ready=true, selected0015:T004,
      198 tasks. Recovery executes this same task, never T005.
      PR #78 is observed MERGED at f51feeea3abb774476e847785d5fee4408964eca,
      11:41:54Z, exact reviewed05bf27210f8689056a959ded6efedeb020008dcb,
      base67d202e3b4111810021fa27e0691960b8a6e8e95. Its own Ready run38391742849
      passes change-scope/project-state/quality-gate at tested merge
      ff1cc64ce2eed48528b90c4a04c37936a3b7d445. Native workflow logs prove
      state49/scope56 fixtures. Engine matrix/Tidy/Format are explicitly
      NOT APPLICABLE/skipped, not passing tests. Owned closure local/remote
      branches are absent; clean main matches observed origin/main merge.
      Three raw artifacts, workflow/jobs/head/logs/gate/scope/merge/cleanup
      receipts retained in ci-evidence-38391742849.zip (16 files, CRC pass).
      Documentation-only chore/0015-backend-publication-recovery starts from
      that observed main and publishes this proof plus the reconciled idle
      checkpoint. Its own applicable CI/exact-head merge/cleanup must finish
      before another task; no future acceptance is asserted by this record.
      Documentation-impact check: ledger/dashboard/index reconciled; catalog,
      spec/plan, accepted ADRs, architecture, research, roadmap, issue/debt
      registries and performance baselines intentionally unchanged: no new
      engine behavior, decision, security finding or measured cost. No new
      compiler/physics/GPU run is required or claimed by this documentary
      recovery; prior real-backend acceptance is not replayed or backdated.
      Local recovery smoke: `pwsh -NoProfile -File
      scripts/verify_project_state.ps1 -CheckTracked -Json` exits0,
      consistent=true, selectedTask=null, 198 tasks, zero errors; ready=false
      solely because the reconciled checkpoint is idle. Native
      `scripts/test_project_state.ps1` passes49 fixtures and
      `scripts/test_ci_change_scope.ps1` passes56 fixtures. Exact staged
      documentary diff reviewed; no source/API change or acceptance waiver.
      Local state/native fixture/review receipts retained under
      t004-publication-recovery/ in validation-evidence-2026-10-13.zip,
      CRC checked. The completed scope fixture tool output was observed;
      its later unavailable process handle is recorded, not a test failure
      or reason to rerun accepted fixtures. This evidence does not claim
      the recovery receipt's future CI/merge/cleanup.

- [x] T005 — Public ECS components plus sample-local sync (R3/R4/R7).
      Depends on: T004
      Approval required: T001's component/dependency contract.
      Scope: ecs components/CMake dependency and
      samples/physics_demo/physics_sync.hpp/.cpp; no ECS-aware code in
      engine/physics. One sync instance owns generation-aware Entity ->
      BodyHandle/configuration mapping for one registry/backend pair.
      No BodyID/handle is stored in ECS/serialized. Reconcile removal,
      invalidity, reparenting, config changes and teardown before stepping;
      drive static/kinematic poses, read dynamic position/rotation, preserve
      render scale. This location/ownership is fixed by the approved plan,
      not an unspecified choice left to implementation.
      Observable acceptance using real Jolt and registry entities:
      - A eligible dynamic root falls and its ECS Transform changes to the
        simulated pose without changing scale; a child with non-null Parent
        never gets a body. Reparenting a mapped root removes its collider.
      - Delete an entity or remove Transform/RigidBody/required collider;
        step a probe through its former location and observe no ghost
        collision. Reuse its index with a new generation and observe no
        stale pose write-back. Reset before registry replacement/teardown
        removes old bodies; restoring eligibility creates a fresh body.
      - Both/no colliders and zero/negative/nonfinite dimensions create no
        collision body; corrected exclusive shape becomes eligible.
        Changing render scale does not change contact height; changing
        explicit collider dimensions does. No shape precedence/clamping.
      - Moving a static floor changes collision location before stepping;
        a kinematic platform reaches its ECS target on a fixed tick and
        changes contact behavior. Neither motion overwrites ECS pose.
        A no-tick frame retains the latest pending kinematic target.
      Keep focused regression tests for uncertain lifetime, exclusivity,
      and driving transitions; default-value/mocked forwarding assertions
      are not proof. Record actual scenario/commands/outcome before checking.
      Requirements: spec.md R3/R4/R7; approved T001 receipt and ADR-0013.
      Read: full spec; plan ECS/sync/behavior sections; ADR-0004/0008/0013;
      current ECS entity/registry/view/components, hierarchy, public physics
      contract and real backend tests; setup/toolchain/windows procedures.
      Validation: real-Jolt focused regressions plus independent CPU smoke;
      configure/build/CTest on all six compiler/sanitizer presets, analysis
      configure/build/Tidy, Format, tracked state/state49/scope56 fixtures;
      current full protected CI, exact-head source and documentary receipt
      merges and owned cleanup. No GPU scenario is required by this task.
      Selection (2026-10-13): clean main/index at0bcd546, no open PR; state
      consistent=true/ready=false solely for idle,198 tasks. Recovery #79
      MERGED at0bcd546 with reviewed95a951b and run38393182977 scope/state/gate
      passing; other checks NOT APPLICABLE/skipped, owned branches absent.
      T005 first incomplete active item; T001 approval/T004 delivery observed.
      Owned feature/0015-physics-sync starts from that integration base.
      Internal reversible choice: helper remains sample-local; tests compile
      its cpp directly until T006 introduces the actual sample executable.
      No new engine sync target/API, serialized component, demo/GPU or T006 work.
      Implementation: approved component fields and PUBLIC ECS -> physics;
      sample-local PhysicsSync owns full index+generation-keyed bodies/config,
      removes invalid/dead/non-root mappings before stepping, recreates changed
      physical configuration at current pose, drives static/kinematic bodies
      and reads dynamic pose back without touching scale. Reset/destructor
      release every owned body. New-body map allocation and recreation failure
      cannot leak or retain stale handles. Invalid delta rejects before sync
      mutations. Direct smallest-pool iteration avoids per-frame View snapshots.
      **Local acceptance (2026-10-13):** Windows x64, VS18.8.1/MSVC19.51.36252,
      LLVM22.1.8, owned source based on0bcd546. Independent throwaway real-Jolt
      executable configure/build/run passes: root box settles y0.48m with
      scale2/3/4 preserved; no-tick static support edit settles box at-0.52m;
      deleted support releases sleeping box to-19.6493m; actual recycled index
      with new generation starts sphere at9m then falls to8.67454m; reset precedes
      registry replacement. Final source smoke repeated after compiler fix.
      Focused actual aurore_tests.exe "[physics_sync]" passes17 cases/262
      assertions on MSVC Debug. Permanent real-world regressions cover root/
      null-parent/child/reparent, sleeping ghosts on entity/each required
      component removal/restoration, generation reuse, reset/replacement/
      destruction, exclusive/invalid/corrected box/sphere dimensions, explicit
      resize versus render scale, dynamic pose authority, static no-tick drive,
      latest pending kinematic target and passenger launch/contact, physical
      configuration velocity reset, invalid material/mass/pose/delta and
      finite nonzero quaternions across float norms. Contact tolerance5cm;
      equivalent poses1e-4. No mocks/default-value/wiring tests or GPU proof.
      Final cmake --preset / cmake --build --preset / ctest --preset
      --output-on-failure pass all six:166 each Debug/ASan/UBSan,163 each
      Release, zero failures/errors/skips. Analysis configure/build/Tidy passes
      85 TUs; Format passes158 files; state49/scope56 fixtures pass. Original
      Clang -Wmissing-designated-field-initializers failure retained; explicit
      optional-shape initialization fixes it without suppression. Existing
      unused CMAKE_TOOLCHAIN_FILE configure notices retained (same configured
      toolchain); no compiler warning ignored. New advisory GLM union-member,
      designated-initializer/default-number and Catch macro/style/complexity
      findings reviewed and retained under existing policy; no blanket autofix,
      new suppression or public-data change. LSP shows advisory findings only,
      no compiler errors in helper. Required full current-head CI remains pending.
      Review/convergence: R3/R4/R7 and approved plan/ADR-0013 align with actual
      fields, dependencies, eligibility/lifetime/config/driving/time behavior;
      no engine physics->ECS/RHI or Jolt leak, runtime IDs in components,
      serialization/renderer change, dynamic teleport or T006 code. Source
      hashes, native commands/output/JUnit/failure/review and predecessor#79
      raw recovery proof retained in validation-evidence-t005-2026-10-13.zip.
      Documentation-impact check: spec/plan/tasks/dashboard/catalog/index and
      architecture navigation updated. Roadmap, accepted ADRs, research,
      issue/debt registries and performance baselines intentionally unchanged:
      no new decision, dependency pin, limitation or measured performance claim.
      Self-demo: from repo root run build/msvc-debug/tests/aurore_tests.exe
      "[physics_sync]" for real CPU behavior; no visible/GPU demo until T006.
      Draft source PR #80; keep T005[v] until actual protected source/receipt
      acceptance, exact-reviewed-head merges and owned cleanup. No T006 work.
      **Source delivery (2026-10-13):** reviewed1bb0c2dc16cd334a79c8a3f82d79fffe2678402a,
      PR #80 https://github.com/etherhum/aurore-engine-archive/pull/80. Push initially
      returned stale remote9b7dd09; no Ready occurred until observed exact
      current draft head and completed/skipped draft run38396647073. Ready
      run38396708737 passes all11 checks at tested merge79b7ca0d538cb1b2b24d45f825050633dfa50a9d,
      base0bcd546. Actual six native JUnit reports166/163, zero failures/skips;
      full scope and accepted gate require state/build/analysis/format success.
      Workflow logs preserve state49/scope56/native analysis85/format158 proof;
      all11 original artifact ZIPs plus workflow/jobs/head/gate/scope/JUnit
      and merge/cleanup proof in ci-evidence-38396708737.zip (CRC checked).
      First workflow retention failed from cp1252 decoding of UTF-8; resumed
      only failed fetch as raw bytes, not a CI retry or suppressed failure.
      gh pr merge80 --merge --match-head-commit1bb0c2d succeeds without bypass;
      actual MERGED at76ed2f4be44d51595f71b314610c03287d2137e9,12:36:44Z,
      reviewed head unchanged. Source remote/local owned branch absent; clean
      main fast-forwarded to observed merge. chore/0015-physics-sync-receipt
      versions native full CI/late local publication proof from merged main.
      Keep T005[v] until receipt current lightweight CI, exact-head merge,
      required durable receipt and owned cleanup; no T006 selection here.
      **Receipt acceptance/delivery (2026-10-13):** PR #81
      https://github.com/etherhum/aurore-engine-archive/pull/81, reviewed36c870dcb1d0042aa0836ad321dc0f5037e27584,
      observed exact draft head; draft run38398781958 completed/skipped before
      Ready. Initial checks watcher returned only old skipped draft contexts,
      not acceptance. Actual Ready run38398870476 passes scope/state/gate at
      tested mergec2bb810e155346da26da56b5c003ad16e583ee9e, base76ed2f4.
      Build/matrix/Tidy/Format are explicitly NOT APPLICABLE/skipped, not
      executed/passing tests. Native logs preserve state49/scope56. Receipt
      MERGED ataf91f6857b69fc8f3b8c468dbe9bb33a2721a54b,12:40:58Z,
      exact reviewed head unchanged. Immediate remote read still showed the
      branch; subsequent read observed asynchronous native deletion before
      cleanup. Receipt remote/local owned branches absent; clean main
      fast-forwarded. Three original artifact ZIPs/workflow/head/jobs/gate/
      scope/merge/cleanup in ci-evidence-38398870476.zip (CRC checked).
      T005[x] follows actual local/full source/required receipt acceptance and
      owned delivery/cleanup, not promised CI. chore/0015-physics-sync-closure
      versions this late proof and completion/idle bookkeeping; its own
      lightweight CI/exact-head merge/cleanup must be observed before the
      next task. No future closure CI pass or T006 implementation is asserted.

- [x] T006 — Actual physics_demo sample/live acceptance (R5/R6).
      Depends on: T005
      Requirements: approved spec R5/R6; T001's complete contract and ADR-0013.
      Scope: samples/physics_demo executable/CMake plus existing sample-local
      PhysicsSync; reuse AssetManager, procedural cube and ECS rendering.
      No engine/public API, dependency, serialization or renderer change;
      no T007/T008 work or reusable engine sync system.
      Read: full spec; plan sample geometry/ownership/live validation;
      T001 approval and T005 delivery; ADR-0004/0013/0015; scene_demo rendering,
      physics_sync interface, samples CMake; toolchain/Windows GPU procedures.
      Acceptance: explicit floor BoxCollider dimensions in meters and separate
      matching visual scale; a small grid/stack of dynamic boxes. Actual
      real-hardware falling/floor + box collisions/plausible settling, no
      sustained jitter or penetration; zero unexplained Vulkan/synchronization
      validation messages and clean shutdown. Capture a settled-box screenshot
      in docs/performance/renderdoc/; screenshot alone is not log cleanliness.
      Validation: actual msvc-debug sample with preset/hardware/full logs and
      timed visible observations; all six configure/build/CTest presets,
      clang-analysis build/Tidy, Format, state/classifier fixtures and tracked
      readiness; current full protected single-PR CI/exact-head merge/cleanup
      and declared native evidence release round-trip under ADR-0015.
      Approval: T001's explicit 2026-10-12 complete contract and phased scope;
      no new architecture/product disposition is needed for this bounded demo.
      Selection/recovery (2026-10-13): clean main/index at
      f3b01e82c67f407f06443fdd124a8c3d9b102822; no open PR. Initial offline
      state consistent=true/ready=true at predecessor0017:T006. Re-downloaded
      evidence-0017-T006 verifies native PR#83/head/base/tested/run/merge/tag,
      accepted full gate, SHA-256/CRC and actual owned cleanup before selection.
      Late predecessor completion is reconciled in this ordinary task branch,
      never a second receipt/closure PR or direct main write.
      Internal reversible choice: reuse scene_demo's -0.5..0.5 unit cube and
      shaders. Floor centered y=-0.25 uses half-extents(5,0.25,5) meters and
      visual scale(10,0.5,10); 27 unit boxes in a 3x3 grid of three-high stacks
      use half-extents(0.5,0.5,0.5), spacing1.4 and initial y1.5+1.5*layer.
      Root Transform pose directly supplies model matrices after sync.step;
      no hierarchy propagation, new shader, render-scale collision inference,
      static map, or per-frame View candidate snapshot allocation.
      Live acceptance (2026-10-13), Windows x64/MSVC Debug at the recorded
      exercised source hashes: actual executable on AMD Radeon RX7900XTX,
      Vulkan API1.4.349/driver2.0.395 (vendor26.8.1 LLPC). Exact process/title/
      client PrintWindow captures show separated layers falling, floor/box
      contact and stable three-high stacks. Timed1.5/5/10-second captures are
      byte-identical, with no visible sustained jitter/fall-through. The human
      independently states "I saw the cubes fall" in this invocation; that
      attests only fall, not validation cleanliness. Full combined stdout/
      stderr reports validation=true and no warning/error/VulkanValidation/
      VUID/SYNC messages. Native WM_CLOSE on the identified owned window
      exits0 after logical device/instance destruction and clean-exit log.
      Both actual sessions close normally; later observed maximize recreates
      swapchain1264x681->2560x1369 and retains the settled scene without errors.
      Screenshot: docs/performance/renderdoc/physics_demo_t006_settled_screenshot.png
      (actual2560x1369 client pixels). Capture diagnostics retained: denied
      foreground activation was safely replaced by exact-window PrintWindow;
      later equality assertion compared differing client dimensions and stopped
      before optional agent resize/minimize/Escape actions. No blind clicks,
      capture retries, unperformed interaction pass or validation waiver.
      Native live acceptance is observed; applicable local quality and review
      are recorded below. The following prepublication statements describe
      their committed revision; verified terminal recovery is recorded later.
      Self-demo: from repository root run
      build/msvc-debug/samples/physics_demo/physics_demo.exe after the matching
      configure/build. Expect gray floor and27 colored boxes falling into nine
      three-high stacks; close window or press Escape. Real Vulkan GPU/SDK
      validation layers required; no controller or physics serialization.
      Delivery evidence: https://github.com/etherhum/aurore-engine-archive/releases/tag/evidence-0015-T006
      PR: #84 https://github.com/etherhum/aurore-engine-archive/pull/84
      Actual owned0a0ce8007d195358a0c28ab5304c98371a3bb0fa head observed
      draft before any Ready action; the release was pending at that snapshot.
      First local quality attempt: all six configure/build/CTest pass166 each
      Debug/ASan/UBSan and163 each Release, zero failures/errors/skips; full
      analysis build/Tidy86 passes with advisory output retained. Format
      rejects only the new owned main.cpp's include ordering/indentation.
      Original raw failure/matrix/analysis output is preserved before native
      clang-format normalization, without changing expressions or ownership.
      Final local acceptance: all six rebuilt presets/CTest again pass166 each
      Debug/ASan/UBSan and163 each Release, zero failures/errors/skips. Full
      configure/analysis build/Tidy86 passed before normalization; affected
      main.cpp is rebuilt and re-analyzed afterward with the same configured
      check policy, exit0. Format159, state49 and scope56 fixtures pass;
      state consistent=true/ready=true selected0015:T006. Generic API/layout/
      magic-number/complexity advisories are retained, not suppressed.
      Final rebuilt MSVC Debug executable additionally creates the actual
      sample window, runs3s and closes normally with validation=true, full
      device/instance teardown, zero warning/error/validation messages and
      exit0; no capture retry or optional interaction pass is claimed.
      Scoped code/spec/plan/task review agrees on this task's root geometry,
      existing rendering/sync/lifetime and unchanged public boundaries.
      T007 architecture and former T008 feature/milestone convergence were
      pending at this snapshot. Documentation-impact check updates owning bundle/status/
      catalog/index and verified predecessor facts; roadmap/ADRs/current engine
      architecture/issues/debt/performance baselines intentionally unchanged.
      Local commands/native output/JUnit/source hashes/review and actual GPU
      timed captures/full logs/measurement failure diagnostics, plus verified
      predecessor receipt/native verification proof are retained in
      validation-evidence-t006-2026-10-13.zip. The predecessor's complete raw
      archive remains in its verified durable release, not duplicated here.
      Draft run38410757786 at0a0ce80 completed skipped, all six jobs unassigned
      to any runner; not acceptance. Final reviewed head still needed draft
      observation/Ready/current full CI/native delivery at this snapshot.
      Its truthful[v] publication state asserted no future success; actual
      terminal recovery below supplies only observed late delivery facts.
      Native delivery/recovery (2026-10-13): actual PR#84 MERGED at
      2b63a8b1c41d355ba0647c976b1ced9ff486b616; reviewed
      2393ce29886a41ee5ce7e4c399282f9d5d04aa87, base
      f3b01e82c67f407f06443fdd124a8c3d9b102822, tested
      0980185e811f6a1a4f1155444509cd99b0c45732. Current full run38412500293
      passes all11 jobs and accepted gate, all applicable dependencies success.
      Native six JUnit166 Debug/ASan/UBSan and163 Release, zero failures/errors/
      skips; Tidy86/Format159/state49/scope56 native summaries verified.
      Published prerelease/nonlatest evidence-0015-T006 tag resolves the merge;
      delivery.json/evidence.zip re-downloaded, native PR/head/base/tested/run/
      gate/checks/tag/cleanup match. GitHub asset digests and archive SHA256
      84956a62df9af15d36f7ec4478a86a8f5e523751d0d751eb47a86b0e45b81b3b
      verified; outer+nested14 ZIP CRC checks and all11 raw artifact digests
      pass. Both owned source refs absent; clean main fast-forward at merge.
      Current source hashes match retained formatted-source/live evidence.
      Observed late[x]/rollup/checkpoint facts travel in this ordinary closure
      PR, not another T006 receipt/closure PR or direct main completion write.

- [x] T007 — Approved architecture, final convergence and M15 closure.
      Depends on: T004, T005, T006
      Requirements: spec R1-R7/all acceptance; constitution DoD; original T007
      public-boundary review and former T008 final-convergence/closure acceptance.
      Scope: evidence-backed source/contract/dependency/acceptance review and
      owning feature/status/catalog/index/navigation documentation. No engine,
      public API, dependency, renderer or Phase13b implementation; any material
      mismatch stops for approval rather than silently changing the contract.
      Read: full spec/plan; T001 approval and T004/T005/T006 source/CPU/GPU/CI/
      native delivery proof; ADR-0004/0013/0015; affected headers/CMake/private
      backend/sync/demo/tests/serialization; toolchain, issues/debt and roadmap.
      Acceptance A (original T007): concrete changed-header/dependency review
      against T001 approval. Only approved physics API and ECS components/
      dependency; no RHI/render-graph/materials API change, physics->ECS/RHI
      dependency or Jolt leakage into consumers. Compilation is not this review.
      Acceptance B (former T008): actual code vs approved spec/plan/tasks
      convergence, retained T004/T005 real-backend behavior and T006 live proof;
      every applicable DoD/approval/observable acceptance accounted for without
      claiming missing checks. Update PROJECT_STATUS, FEATURES F15xx and M15
      owning rollup; Phase13a foundation never substitutes for the approved
      Phase13b playable-controller vertical slice. Publication remains pending
      until exact-head protected merge/owned cleanup/verified native receipt.
      Validation: current CPU/sample smoke appropriate to convergence, inspect
      retained exact-source all-six/Tidy/Format/sanitizer/GPU evidence, native
      state/classifier fixtures/tracked readiness; actual complete-PR scope and
      applicable protected CI; single-PR exact-head delivery/release verification.
      User-authorized consolidation (2026-10-13): "Continue. I think you can do
      the rest of the tasks for the milestone in only one PR". Both remaining
      items are bounded dependent review/documentation work; keep all their
      acceptance/prerequisites in one atomic T007 unit under ADR-0015's one-PR
      rule. Former T008 identity/provenance remains below; no general policy,
      roadmap, architecture, approval, quality or durable-evidence amendment.
      Selection: clean main/index at2b63a8b1, no open PR; predecessor T006
      native receipt/assets/CRC/digests/gate/cleanup/current-source verified
      before selection. Owned chore/0015-physics-convergence.
      Final architecture review: compared delivered2b63a8b1 against approved
      pre-integration6cdcd937b3b81a4051e1dff5b70e52c73fa98c77. BodyHandle and
      physics_backend.hpp contain exactly the approved opaque/data/operation
      surface; ecs/components.hpp adds only approved RigidBody/BoxCollider/
      SphereCollider. Physics CMake exports core only and Jolt::Jolt PRIVATE;
      ECS publicly links physics. Backend/sync own runtime handles privately;
      component serializers register only Transform/MeshRenderer. Complete
      RHI/render_graph/materials/core/scene baseline diff is empty; no core
      scheduler adapter, renderer API, Jolt consumer leak or serialization
      change. Approved pinned Jolt/ASan-only variant and existing trust/quality
      gates are unchanged. Independent boundary reviewer finds no mismatch.
      Final behavior review: real Jolt world/layers/pool/counted leases, input/
      opaque-handle validation, h=1/60/clamp.25/max15/remainder/no-debt behavior,
      static wake/immediate pose and velocity-aware pending kinematic targets,
      generation/root/exclusive-shape reconciliation, removal/config/reset,
      dynamic pose authority/preserved scale and explicit demo dimensions all
      match approved R2/R4/R5/R7. Independent behavior reviewer finds no gap.
      Evidence convergence: seven retained T004 backend/runtime/layer/test
      source hashes and all T005 ECS/sync/test hashes match current files;
      later approved test-target additions explain T004's old test CMake hash.
      T004 standalone real CPU contact/driving/time/lease proof and T005 real
      root/contact/deletion/generation/reset/scale proof were read, not replaced
      by defaults or serializer reasoning. Native source/receipt PR#76/#77/
      #80/#81 are independently MERGED at their recorded reviewed identities.
      T006 re-downloaded exact-source full CI and actual GPU timed captures/
      clean validation/shutdown/screenshot/human-observed fall satisfy R5/R6.
      Current direct [physics],[physics_sync] executable passes31 cases/768
      assertions; actual current physics_demo window runs3s, validation=true,
      no warning/error/VUID/SYNC messages, full device/instance destruction,
      normal owned-window close and exit0. No new capture or code/build retry.
      Applicable DoD: R1-R7 implemented and reviewed; current source six-preset
      native166/163 tests incl.ASan/UBSan pass with no failures/errors/skips;
      Tidy86/Format159 and warnings-as-errors pass at T006's exact source,
      with existing advisory findings retained and no unexplained suppression.
      Actual live Vulkan/synchronization validation is clean; no known critical
      introduced defect found. Approved T001/T002 decisions preserved; required
      docs/rollups/navigation updated. No physics benchmark/performance target
      or optimization is specified/changed; no performance-baseline or timing
      improvement claimed. Existing unrelated debt/limitations remain recorded.
      Code vs Spec vs Plan vs Tasks converges; every original T007/T008
      criterion is accounted for. At the prepublication snapshot only this
      closure's current documentary CI/native delivery remained, not engine/
      GPU acceptance; [v]/VALIDATION_PENDING was truthful then. The verified
      terminal recovery below records late task/M15 completion under ADR-0015.
      Delivery evidence: https://github.com/etherhum/aurore-engine-archive/releases/tag/evidence-0015-T007
      PR: #85 https://github.com/etherhum/aurore-engine-archive/pull/85
      Owned2468f34960b8520521ebb864285a43353ec7c7cc head observed draft;
      final reviewed head still required native CI at that snapshot.
      Local closure validation: native state49/scope56 fixtures pass; tracked
      RequireReady exits0, consistent=true/ready=true selected0015:T007,
      18workitems/198tasks. Raw reviewer/CPU/sample/native predecessor evidence
      and actual fixture-result summary in validation-evidence-t007-2026-10-13.zip.
      Completed Bash fixture stdout is observed; later proc transport fetch
      is unavailable, so no raw local-fixture transcript or rerun is claimed.
      Full actual current-head native CI output was still required separately
      and the declared destination remained pending at that source revision.
      Native terminal recovery (2026-10-13): PR#85 MERGED at
      987bb32504e45ef8911a77cafac70b9a0559f2b0, reviewed
      138169d50de38e5f438b05a153e72145c853ce83, base
      2b63a8b1c41d355ba0647c976b1ced9ff486b616, tested
      33d289c9f9b37caa4f79fc5df22b54c220a24b8a, run38421987761.
      Actual current documentary scope/state/quality-gate succeed; build/
      analysis/format are explicitly NOT APPLICABLE/skipped, not passing tests.
      Published prerelease/nonlatest evidence-0015-T007 tag resolves actual
      merge. delivery.json/evidence.zip independently re-downloaded: native
      PR/head/base/tested/run/tag/gate/checks/cleanup identities, GitHub asset
      digests, archive SHA256
      cc7b0ce7ca882ea3895090f18722f89f5aa1c57264c4769c892d47ff3e01c27a,
      all three raw artifact digests and recursive five ZIP CRC checks pass.
      Both owned source refs absent; clean main fast-forward at actual merge.
      Recorded pre-CI convergence/DoD plus this verified terminal receipt
      establishes M15 COMPLETE. Late records fold into the ordinary approved
      0018:T000 roadmap PR, not a second M15 closure PR/direct main update.

### T008 — Consolidated final-convergence/closure provenance

The originally separate T008 atomic entry is incorporated into T007 by the
dated user request above, not skipped, silently removed or marked complete
without evidence. Its stable ID is retained here for historical references.
Its original prerequisites T004/T005/T006 plus T007's approved-architecture
review remain mandatory and ordered within the one delivery unit. Its entire
acceptance is T007 Acceptance B: actual code/spec/plan/tasks and applicable
DoD converge, original CPU/live evidence is inspected, owning dashboard/
F15xx/M15 rollups reconcile only observed facts, and Phase13b stays distinct.
No separate execution/receipt/PR is created for this retired queue entry.
