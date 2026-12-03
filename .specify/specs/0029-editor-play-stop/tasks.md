# Tasks: 0029 - Editor Play/Stop

Status: DRAFT (2026-12-03) — prepared by 0026:T005 from the approved M26 reservation (ADR-0024); all six tasks (T000-T005) are pending and nothing is approved. T000 (research, the decision packet and the human's architecture approval) runs first and may re-split the later tasks, preserving IDs and requirements R1-R8. T001+ implement only what the T000 ADR approves. M24 (0026) is the prerequisite; its terminal delivery is verified through its convergence PR.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are six ordered tasks T000-T005. Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research editor Play/Stop architecture and obtain explicit human approval.
  Weight: heavy
  Depends on: 0026:T005
  Requirements: spec.md R1-R8 and Architecture approval boundary; ADR-0013 (backend contract, eligibility, no runtime id in serialization); ADR-0025 (components, eligibility classifier, section 9 Play-mode link); ADR-0009/KI-0008, ADR-0018; ADR-0024 (milestone order); KI-0001; TD-0007.
  Scope: source and official-reference research (how Unity, Unreal and Godot enter and leave play mode and restore the edited scene, how Jolt integrates fixed-step simulation and the Jolt body-count limits, each with URL and access date), a concrete option comparison and recommendation per decision area of the spec's Architecture approval boundary, cost hypotheses as unmeasured with real later scenarios, the concrete affected files/interfaces and ADR amendments, and the human's actual approval or declination recorded exactly; the later tasks' scopes updated to the approved design (re-split if needed) without losing R1-R8. Documentation only: no engine or editor code, prototype or build change.
  Read: common read set; plan Fresh-session recovery and T000 decision packet; research.md; `samples/physics_demo/physics_sync.{hpp,cpp}` and `main.cpp`, `engine/physics/include/aurore/physics/physics_backend.hpp`, `engine/physics/jolt/src/jolt_physics_backend.cpp`, `engine/scene/include/aurore/scene/{scene,physics_eligibility,component_serialization}.hpp`, `engine/ecs/include/aurore/ecs/components.hpp`, `editor/main.cpp`, `editor/entity_ops.*`, `editor/edit_history.*`, `editor/menu_bar.*`, `editor/physics_authoring.*`, `editor/viewport_panel.*`, `tests/test_physics_sync.cpp`, ADR-0013 and ADR-0025, `docs/known-issues.md`, `docs/technical-debt.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, cost hypotheses (unmeasured), revisit criteria and a real later measurement scenario where relevant; every public API change, ownership change, scene-format change and new dependency is called out for explicit human approval; the human's actual approval, partial approval or declination is recorded exactly.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC's exact commands and actual current-head documentary CI. An approval alone does not prove a runtime result.
  Approval gate: REQUIRED before T001+. If the proposal is declined/deferred or partly approved, keep T000 `[!]` with the exact unanswered decision/unblock condition; do not silently pick an alternative or proceed. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Move the physics synchronization to the approved engine module.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R2, R5, R6, R7; the T000 ADR (module name, dependencies, lifetime).
  Scope: the approved engine module holding the entity-to-body synchronization (moved from `samples/physics_demo/physics_sync.*`, with its tests), the migration of the physics sample and `tests/test_physics_sync.cpp`, the dependency wiring in CMake, and the CPU tests of body creation/destruction/reconfiguration, determinism over a fixed number of steps and the body-limit behaviour the ADR approves. No editor change, no Play mode. Preserve the sample's behaviour.
  Read: common read set; T000 ADR; `samples/physics_demo/*`, `tests/test_physics_sync.cpp`, `engine/CMakeLists.txt`, `engine/scene/*`, `engine/physics/*`.
  Acceptance: the approved module is the only owner of the entity-to-body rule, the sample runs unchanged in behaviour, the dependency direction is as approved, and behavioural tests cover the contract; a needed backend, API or ownership change outside the ADR returns to human disposition.
  Validation: V-CODE (one Debug preset, affected tests, sanitizer checks the ownership change warrants, the physics sample smoke).
  Approval gate: T000's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Implement the approved Play/Stop state, restore mechanism and stepping.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R1, R2, R3, R4, R5, R7; the T000 ADR (restore mechanism, editing policy, time stepping, ownership).
  Scope: the approved snapshot/restore mechanism and its tests (exactness over every registered component, hierarchy and entity set), the editor Play/Stop state machine and its fixed-step driving of the synchronization, the approved policy for edits, save, load, import and undo during Play, and the history/selection rule across a cycle. ImGui-free logic with behavioural tests; no controls beyond what T003 adds.
  Read: common read set; T000 ADR; T001 evidence; `editor/main.cpp`, `editor/entity_ops.*`, `editor/edit_history.*`, `engine/scene/*`.
  Acceptance: Play, simulate N steps, Stop restores every authored value bit for bit in CPU tests including repeated cycles, a loaded scene and the policy's refusals; no runtime body id or simulated pose reaches serialization or history.
  Validation: V-CODE with behavioural tests and the sanitizer checks the new runtime state warrants; a changed-path editor smoke.
  Approval gate: T001's verified delivery required; a scene-format or history-contract change outside the ADR returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Implement the approved editor controls and mode indication.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R1, R4, R6; the T000 ADR (surface).
  Scope: the Play and Stop controls and shortcut, the visible mode indication, the disabled/read-only states the policy requires, and outlines/gizmos in Play as approved. ImGui kept out of testable logic.
  Read: common read set; T000 ADR; T002 evidence; `editor/menu_bar.*`, `editor/viewport_panel.*`, `editor/inspector_panel.*`, `editor/main.cpp`.
  Acceptance: the controls drive the T002 state machine, the mode is always visible, and every refused action says why; existing editor contracts (R6) keep working.
  Validation: V-CODE with behavioural tests of the command/state logic plus actual V-GUI scenario 1 (Play and Stop) with clean inspected logs.
  Approval gate: T002's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Prove complete real-editor Play/Stop acceptance.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R1-R7, especially R7; the approved measurement and regression policy; T001-T003 delivered implementation.
  Scope: the actual full live GUI/log matrix (V-GUI 1-6), the approved measurements and the required behavioural regressions, and bounded corrections to the approved feature only. No new mechanism or scope expansion. A missing prerequisite remains pending with its exact unblock condition.
  Read: common read set; complete plan V-CODE/V-GUI protocols; the approved ADR; T001-T003 evidence.
  Acceptance: all six V-GUI scenarios and the R1-R6 outcomes (R7 is this acceptance itself) pass on the actual editor/hardware, including the M16-M24 regression and the physics sample, with full logs clean except explicitly expected diagnostics; record only actual measurements; missing evidence is not green.
  Validation: execute exact V-CODE and complete V-GUI 1-6 with real recorded environments and inspected native logs; review acceptance against each requirement. Full CI cannot replace live GUI evidence.
  Approval gate: no new architecture or validation waiver implied; changes to approved behaviour or a missing-scenario disposition require actual human approval.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Converge M26 and prepare the next approved M27 bundle.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R8 and Feature exit criteria; all R1-R7 acceptance; constitution applicable DoD; ADR-0024 and the owning MILESTONES M27 reservation.
  Scope: explicit Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final observed rollups/checkpoint/evidence, a meaningful human self-demo, and preparation of the real next bundle from the approved M27 / Phase 13d reservation (input actions, `.specify/specs/0030-input-actions/`) as a documentation-only handoff with its own first research/human architecture task. No M27 implementation, unselected architecture approval or invented stage.
  Read: common read set; the complete delivered 0029 spec/plan, task evidence and ADR; actual affected code/tests and T004 live evidence; constitution DoD; the M27 scope in ROADMAP/MILESTONES/FEATURES and ADR-0024; the delivered 0026 T005 handoff as the pattern.
  Acceptance: no missing R1-R7 implementation, stale callers, unapproved design drift, untested boundary, unsafe lifetime, unfinished scaffold or acceptance gap; applicable DoD and independent convergence review recorded; global owners reflect observed M26 delivery and the selected next bundle; the next bundle is complete, readable and recoverable.
  Validation: documentary requirement/ADR/source/test/evidence convergence plus V-DOC; V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the approved M27 reservation determines successor identity/scope; new M27 designs remain future explicit human approvals. No M27 task executes here.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.
