# Tasks: 0032 - Character camera

Status: DRAFT (2026-12-04) — prepared by 0031:T005 from the approved M29 reservation (ADR-0024). T000 is the research and human architecture gate; nothing is approved. T001+ implement only what the T000 ADR approves. M28 (0031) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are six ordered tasks: T000, T001, T002, T003, T004, T005 (T000 may re-split the implementation, preserving IDs and R1-R8). Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research camera architecture and obtain explicit human approval.
  Weight: heavy
  Depends on: 0031:T005
  Requirements: spec.md R1-R8 and Architecture approval boundary; ADR-0009 (scene schema version 1); ADR-0013 (Jolt-free boundary, meters, root-only eligibility); ADR-0025 (components); ADR-0026 (Play session, exact restore); ADR-0027 (actions, `look`, capture and routing); ADR-0028 (character, reference yaw); ADR-0024 (milestone order); KI-0001; KI-0008.
  Scope: source and official-reference research (Cinemachine and Unreal spring-arm/camera-collision documentation, the Jolt query documentation at the vcpkg 5.6.0 version; each with URL and access date), a concrete option comparison and recommendation per decision area of the spec, unmeasured cost hypotheses with real later scenarios, the concrete affected files/interfaces and ADR amendments, whether a gamepad is available for T004, and the human's actual approval or declination recorded exactly; later tasks' scopes updated to the approved design (re-split if needed) without losing R1-R8. Documentation only: no engine or editor code, prototype or build change.
  Read: common read set; plan decision packet; research.md; `engine/core/include/aurore/core/camera.hpp`, `engine/physics/include/aurore/physics/*.hpp`, `engine/simulation/*`, `engine/input/include/aurore/input/actions.hpp`, `editor/play_session.*`, `editor/main.cpp` (view and Play wiring), `engine/ecs/include/aurore/ecs/components.hpp`, the scene serializer's component list, ADR-0026/0027/0028, `docs/known-issues.md`, `docs/technical-debt.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, unmeasured cost hypotheses, revisit criteria and a real later measurement scenario where relevant; every public API change, component, scene-format change, ownership change and new dependency is called out for explicit human approval; the human's approval, partial approval or declination is recorded exactly.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC and actual current-head documentary CI.
  Approval gate: REQUIRED before T001+. If declined/deferred or partly approved keep T000 `[!]` with the exact unanswered decision; do not silently pick an alternative. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the approved camera data and obstruction query.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R4; the T000 ADR and its amendments.
  Scope: only what T000 approved (the camera component and its scene entry if approved, the Jolt-free obstruction query on the physics boundary with real-backend tests); re-split by T000 if needed.
  Read: common read set; the T000 ADR; physics boundary and Jolt backend; ecs components and scene serializer if a component is saved.
  Acceptance: the approved data and query exist behind the approved boundary with behavioral tests; no editor or Play behaviour changes beyond approval.
  Validation: V-CODE with behavioral tests on the real backend; V-GUI only if an editor surface is added.
  Approval gate: T000's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Implement the follow and orbit camera logic.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2, R3, R4, R6; the T000 ADR.
  Scope: the approved follow, smoothing, `look` orbit with limits, the yaw relationship and obstruction response as ImGui-free, window-free logic with behavioral tests including determinism over recorded actions.
  Read: common read set; the T000 ADR; T001 evidence; `engine/simulation/*`; `engine/input/*`.
  Acceptance: CPU tests show smooth follow, orbit limits, the approved direction rule, obstruction pull-in and recovery against the real backend, and exact Stop restoration of any state it owns.
  Validation: V-CODE with Tidy/Format on changed units and sanitizers if memory/threading risk.
  Approval gate: T001's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Integrate the camera into Play.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R5, R6; ADR-0026 and ADR-0027 contracts; the T000 ADR.
  Scope: the chosen camera renders in Play and the editor view returns unchanged on Stop; `look` reaches the camera while the mouse is captured; Pause/Step behaviour; the course for acceptance.
  Read: common read set; the T000 ADR; T001-T002 evidence; `editor/main.cpp`, `editor/play_session.*`, `editor/play_input.*`, the viewport code.
  Acceptance: Play shows the follow camera, Stop restores the editor camera and the scene exactly, existing editor contracts keep working.
  Validation: V-CODE with behavioral tests of new logic plus actual V-GUI scenarios 1 and 4 with clean inspected logs.
  Approval gate: T002's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Prove complete real-editor camera acceptance.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R1-R7; the approved measurement and regression policy.
  Scope: the full V-GUI matrix on the actual editor/hardware, the approved measurements and required regressions, bounded corrections to the approved feature only. A scenario that cannot be driven stays pending with its exact unblock condition unless the human records a waiver.
  Read: common read set; plan V-CODE/V-GUI protocols; the T000 ADR; T001-T003 evidence.
  Acceptance: the scenarios and R1-R6 outcomes pass on the actual editor, including the M16-M28 regression, with logs clean except explicitly expected diagnostics; record only actual measurements; missing evidence is not green.
  Validation: exact V-CODE and V-GUI with real recorded environments and inspected native logs; review against each requirement.
  Approval gate: no new architecture or waiver implied; changes to approved behaviour or a missing-scenario disposition require actual human approval.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Converge M29 and prepare the next approved M30 bundle.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R8 and Feature exit criteria; all R1-R7 acceptance; constitution applicable DoD; ADR-0024 and the MILESTONES M30 reservation.
  Scope: Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final rollups/checkpoint/evidence, a human self-demo, and a documentation-only handoff for M30 (`.specify/specs/0033-playable-walking-skeleton/`) with its own first research/human architecture task. No M30 implementation.
  Read: common read set; the delivered 0032 spec/plan, task evidence and ADR; T004 evidence; constitution DoD; the M30 scope in ROADMAP/MILESTONES/FEATURES and ADR-0024; the delivered 0031 T005 handoff as the pattern.
  Acceptance: no missing R1-R7 implementation, stale callers, unapproved drift, untested boundary or acceptance gap; DoD and independent convergence review recorded; global owners reflect M29 and the selected next bundle.
  Validation: documentary convergence plus V-DOC; V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the approved M30 reservation determines the successor; new M30 designs remain future explicit human approvals.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.
