# Tasks: 0034 - Character polish

Status: DRAFT (2026-12-05) — prepared by 0033:T005 after the human chose M31 as the next stage ("M31 character (Recommended)"), from the approved M31 reservation (ADR-0024, ADR-0030 section 7). T000 is the research and human approval gate; T001+ implement only what it approves. M30 (0033) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are six ordered tasks: T000, T001, T002, T003, T004, T005 (T000 may re-split T001-T003 to the approved design, preserving IDs and R1-R6). Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research the character body and facing, and obtain explicit human approval.
  Weight: heavy
  Depends on: 0033:T005
  Requirements: spec.md R1-R6 and Architecture approval boundary; ADR-0009; ADR-0013; ADR-0025; ADR-0026; ADR-0027; ADR-0028; ADR-0029; ADR-0030 (sections 5 and 7); KI-0001; KI-0008; KI-0010; KI-0011.
  Scope: source and content research (the character, camera and display-pose paths; CC0 character sources if a model is an option, with licence, size and polygon count), a concrete option comparison and recommendation per decision area of the spec, unmeasured cost hypotheses with real later scenarios, the concrete affected files and any ADR amendment, whether a gamepad is available for T004, and the human's actual approval or declination recorded exactly; later tasks' scopes updated to the approved design (re-split if needed) without losing R1-R6. Documentation only: no engine or editor code, content, prototype or build change.
  Read: common read set; plan decision packet; research.md; `engine/simulation/src/character_system.cpp`, `camera_system.cpp`, `display_poses.cpp`; `editor/scene_draws.*`, `editor/display_world.*`; `tests/test_starter_scene.cpp`; `projects/Sandbox/Assets/README.md`; ADR-0028, ADR-0029, ADR-0030; the 0033 T004 entry; `docs/known-issues.md`, `docs/technical-debt.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, unmeasured cost hypotheses, revisit criteria and a real later scenario where relevant; every content addition (with its licence), editor behaviour change, public API or scene-format change and new dependency is called out for explicit human approval; the human's approval, partial approval or declination is recorded exactly.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC and actual current-head documentary CI.
  Approval gate: REQUIRED before T001+. If declined/deferred or partly approved keep T000 `[!]` with the exact unanswered decision; do not silently pick an alternative. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Add the approved character body.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R4, R5; T000's approved design.
  Scope: provisional until T000: the approved body source and attachment (content, scene data, the starter scene's player), CPU tests of its size and placement against the capsule and its save/load.
  Read: common read set; T000's decisions; the files T000 names.
  Acceptance: the body draws at the character in edit mode, matches the capsule and survives save/load; no unexplained warning.
  Validation: V-CODE with the new tests; a live editor smoke with validation on.
  Approval gate: T000's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Implement the approved facing.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2, R3, R5; ADR-0028; ADR-0030 section 5; T000's approved design.
  Scope: provisional until T000: the approved facing rule in its approved owner, its turn rate and rest behaviour, fed through the display poses, with CPU tests on the real backend.
  Read: common read set; T000's decisions; `engine/simulation/**`; `editor/play_session.*`; their tests.
  Acceptance: the body turns toward the walking direction at the approved rate, keeps its facing at rest and in the air, Stop restores the scene exactly and tick determinism is unchanged.
  Validation: V-CODE with Tidy/Format on changed units and clang-asan/ubsan on the affected cases.
  Approval gate: T001's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Integrate the body in the editor.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R3, R4, R5; T000's approved design.
  Scope: provisional until T000: authoring of any approved new field, the picking, gizmo and camera-obstruction rules for the body, ImGui-free helpers with behavioral tests; T000 may close this task as empty with the human's approval if the design needs no editor change.
  Read: common read set; T000's decisions; the editor files T000 names.
  Acceptance: the editor's contracts hold with the body; the camera is not pulled in by it.
  Validation: V-CODE plus a live V-GUI smoke on the starter scene with clean inspected logs.
  Approval gate: T002's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Prove the character body and facing on the real editor.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R1-R5; MILESTONES M31's observable exit.
  Scope: the full V-GUI matrix on the actual editor/hardware, the approved measurements and required regressions, bounded corrections to the approved feature only. A scenario that cannot be driven stays pending with its exact unblock condition unless the human records a waiver. The log must show each scenario's activity.
  Read: common read set; plan V-CODE/V-GUI protocols; T000's decisions; T001-T003 evidence.
  Acceptance: a person sees the character's body walk and turn toward its direction on the starter scene in Play, and the scenarios and R1-R4 outcomes pass, including the editor regression, with logs clean except explicitly expected diagnostics; record only actual measurements; missing evidence is not green.
  Validation: exact V-CODE and V-GUI with real recorded environments and inspected native logs; review against each requirement.
  Approval gate: no new architecture or waiver implied; changes to approved behaviour or a missing-scenario disposition require actual human approval.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Converge M31 and record the next stage.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R6 and Feature exit criteria; all R1-R5 acceptance; constitution applicable DoD; ADR-0024 (the deferred M23 and M25).
  Scope: Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final rollups/checkpoint/evidence, a human self-demo, the human's recorded choice of the next stage and a documentation-only handoff for it with its own first research/human approval task. No implementation of the next stage.
  Read: common read set; the delivered 0034 spec/plan, task evidence and decisions; T004 evidence; constitution DoD; ROADMAP/MILESTONES/FEATURES for M23 and M25; ADR-0024; the delivered 0033 T005 handoff as the pattern.
  Acceptance: no missing R1-R5 implementation, stale callers, unapproved drift, untested boundary or acceptance gap; DoD and convergence review recorded; the human's next-stage choice recorded exactly; global owners reflect M31 and the selected next bundle.
  Validation: documentary convergence plus V-DOC; V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the human's next-stage choice is required; new designs of that stage remain future explicit human approvals.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.
