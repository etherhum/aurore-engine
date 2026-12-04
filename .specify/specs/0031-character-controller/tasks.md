# Tasks: 0031 - Character controller

Status: DRAFT (2026-12-04) — prepared by 0030:T005 from the approved M28 reservation (ADR-0024). T000 is the research and human architecture gate; nothing is approved. T001+ implement only what the T000 ADR approves. M27 (0030) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are six ordered tasks: T000, T001, T002, T003, T004, T005 (T000 may re-split the implementation, preserving IDs and R1-R8). Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research character-controller architecture and obtain explicit human approval.
  Weight: heavy
  Depends on: 0030:T005
  Requirements: spec.md R1-R8 and Architecture approval boundary; ADR-0004 (Jolt); ADR-0009 (scene schema version 1); ADR-0013 (Jolt-free boundary, meters, root-only eligibility, the tick, as amended by ADR-0027); ADR-0025 (collider data); ADR-0026 (Play session, `aurore_simulation`, exact restore); ADR-0027 (actions, tick clock, per-tick slot, capture and routing); ADR-0024 (milestone order); KI-0001; KI-0008.
  Scope: source and official-reference research (Jolt's character documentation and samples for `CharacterVirtual` and `Character` at the vcpkg 5.6.0 version; how Unity's `CharacterController` and Unreal's `CharacterMovementComponent` define walking, slopes, steps, ground and jumping; each with URL and access date), a concrete option comparison and recommendation per decision area of the spec's Architecture approval boundary, cost hypotheses as unmeasured with real later scenarios, the concrete affected files/interfaces and ADR amendments (ADR-0013 shapes/queries/character, ADR-0009/0025 if a component is saved), whether a gamepad is available for T004, and the human's actual approval or declination recorded exactly; the later tasks' scopes updated to the approved design (re-split if needed) without losing R1-R8. Documentation only: no engine or editor code, prototype or build change.
  Read: common read set; plan Fresh-session recovery and T000 decision packet; research.md; `engine/physics/include/aurore/physics/*.hpp`, `engine/physics/jolt/src/jolt_physics_backend.{hpp,cpp}`, the installed `Jolt/Physics/Character/*.h`, `engine/simulation/*` (`PhysicsSync`, `TickClock`), `engine/input/include/aurore/input/actions.hpp`, `editor/play_session.*`, `engine/ecs/include/aurore/ecs/components.hpp`, the scene serializer's component list, the editor's collider outline and Add Component code, `tests/test_physics_backend.cpp`, ADR-0026, ADR-0027, `docs/known-issues.md`, `docs/technical-debt.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, cost hypotheses (unmeasured), revisit criteria and a real later measurement scenario where relevant; every public API change, new shape, query, component, scene-format change, ownership change and new dependency is called out for explicit human approval; the human's actual approval, partial approval or declination is recorded exactly.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC's exact commands and actual current-head documentary CI. An approval alone does not prove a runtime result.
  Approval gate: REQUIRED before T001+. If the proposal is declined/deferred or partly approved, keep T000 `[!]` with the exact unanswered decision/unblock condition; do not silently pick an alternative or proceed. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the approved capsule and character surface on the physics boundary.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R2, R3, R4, R5, R7; the T000 ADR (mechanism, boundary API, queries, ADR-0013 amendments).
  Scope: the approved capsule shape and character create/update/destroy surface on the Jolt-free side and its Jolt implementation, any approved query, validation of bad parameters, and behavioural tests against the real backend (walking, stopping, gravity and landing, jump when grounded, slope and step limits, wall blocking and sliding, ground state, determinism). No ECS, scene, simulation or editor change; existing bodies and the physics sample unchanged.
  Read: common read set; T000 ADR; `engine/physics/*`, `tests/test_physics_backend.cpp`, the installed Jolt character headers.
  Acceptance: the character behaves as approved in behavioural tests, no Jolt type appears in an engine header, existing physics tests pass unchanged; a needed API, ownership or dependency change outside the ADR returns to human disposition.
  Validation: V-CODE (one Debug preset, affected tests, local Tidy on the changed units, ASan/UBSan on the physics cases for the new Jolt subsystem, a `physics_demo` smoke).
  Approval gate: T000's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Implement the approved character system and authoring.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R1, R2, R3, R6, R7; the T000 ADR (runtime owner, tick order, component, persistence, movement rules).
  Scope: the approved character component (and its scene persistence and schema handling if approved), the per-tick character system in the approved owner, driven by the tick's action snapshot before physics and writing the entity transform back, its Play/Stop lifetime, the editor's authoring surface (Inspector section, capsule outline) as approved; behavioural tests of the system, of persistence if any, and of Play/Stop restore with a character. ImGui kept out of testable logic.
  Read: common read set; T000 ADR; T001 evidence; `engine/simulation/*`, `engine/ecs/include/aurore/ecs/components.hpp`, the scene serializer, `editor/play_session.*`, the editor inspector and collider outline code, `tests/test_physics_sync.cpp`, `tests/test_editor_play_session.cpp`.
  Acceptance: an authored character spawns in Play and moves per tick from the snapshot as approved, Stop restores the scene exactly, scenes without a character behave as before, and behavioural tests cover the contract.
  Validation: V-CODE with behavioural tests and local Tidy; sanitizer checks for the new lifetime; an editor smoke.
  Approval gate: T001's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Implement Play integration, the movement direction and the demo course.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R2, R6, R7; the T000 ADR (reference direction, watching rule, demo course).
  Scope: the approved reference direction of `move`, the approved way to watch the character in Play, and the approved demo course (committed scene or sample) with the elements R7 needs; existing capture, release and routing (ADR-0027) unchanged except as approved.
  Read: common read set; T000 ADR; T001 and T002 evidence; `editor/main.cpp`, `editor/play_session.*`, `editor/play_input.*`, `projects/Sandbox` if a course scene is approved.
  Acceptance: the character can be driven around the course as approved and watched without M29, and existing editor contracts keep working.
  Validation: V-CODE with behavioural tests of any new logic plus actual V-GUI scenarios 1 and 4 with clean inspected logs.
  Approval gate: T002's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Prove complete real-editor character-controller acceptance.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R1-R7, especially R7; the approved measurement and regression policy; T001-T003 delivered implementation.
  Scope: the actual full live GUI/log matrix (V-GUI 1-6) with keyboard/mouse and a gamepad, the approved measurements and the required behavioural regressions, and bounded corrections to the approved feature only. No new mechanism or scope expansion. A missing prerequisite remains pending with its exact unblock condition.
  Read: common read set; complete plan V-CODE/V-GUI protocols; the approved ADR; T001-T003 evidence.
  Acceptance: all six V-GUI scenarios and the R1-R6 outcomes (R7 is this acceptance itself) pass on the actual editor/hardware, including the M16-M27 regression and the samples, with full logs clean except explicitly expected diagnostics; record only actual measurements; missing evidence is not green.
  Validation: execute exact V-CODE and complete V-GUI 1-6 with real recorded environments and inspected native logs; review acceptance against each requirement. Full CI cannot replace live GUI evidence.
  Approval gate: no new architecture or validation waiver implied; changes to approved behaviour or a missing-scenario disposition require actual human approval.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Converge M28 and prepare the next approved M29 bundle.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R8 and Feature exit criteria; all R1-R7 acceptance; constitution applicable DoD; ADR-0024 and the owning MILESTONES M29 reservation.
  Scope: explicit Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final observed rollups/checkpoint/evidence, a meaningful human self-demo, and preparation of the real next bundle from the approved M29 / Phase 13e reservation (character camera, `.specify/specs/0032-character-camera/`) as a documentation-only handoff with its own first research/human architecture task. No M29 implementation, unselected architecture approval or invented stage.
  Read: common read set; the complete delivered 0031 spec/plan, task evidence and ADR; actual affected code/tests and T004 live evidence; constitution DoD; the M29 scope in ROADMAP/MILESTONES/FEATURES and ADR-0024; the delivered 0030 T005 handoff as the pattern.
  Acceptance: no missing R1-R7 implementation, stale callers, unapproved design drift, untested boundary, unsafe lifetime, unfinished scaffold or acceptance gap; applicable DoD and independent convergence review recorded; global owners reflect observed M28 delivery and the selected next bundle; the next bundle is complete, readable and recoverable.
  Validation: documentary requirement/ADR/source/test/evidence convergence plus V-DOC; V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the approved M29 reservation determines successor identity/scope; new M29 designs remain future explicit human approvals. No M29 task executes here.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.
