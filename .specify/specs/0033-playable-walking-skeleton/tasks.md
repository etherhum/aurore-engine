# Tasks: 0033 - Playable walking skeleton

Status: DRAFT (2026-12-04) — prepared by 0032:T005 from the approved M30 reservation (ADR-0024). T000 is the research and human approval gate; nothing is approved. T001+ implement only what T000 approves. M29 (0032) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are six ordered tasks: T000, T001, T002, T003, T004, T005 (T000 may re-split the implementation, preserving IDs and R1-R6). Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research the starter scene and integration, and obtain explicit human approval.
  Weight: heavy
  Depends on: 0032:T005
  Requirements: spec.md R1-R6 and Architecture approval boundary; ADR-0009 (scene schema version 1); ADR-0013 (Jolt-free boundary, root-only eligibility); ADR-0019 (default scene path); ADR-0025 (colliders); ADR-0026 (Play session, exact restore); ADR-0027 (actions, capture, routing); ADR-0028 (character); ADR-0029 (follow camera); ADR-0024 (milestone order, M31 versus M23/M25 at the handoff); KI-0001; KI-0008; KI-0010.
  Scope: source and content research (the Sandbox assets and their licences, mesh sizes, materials, the course; a walk through the delivered stages to list real integration gaps), a concrete option comparison and recommendation per decision area of the spec, unmeasured cost hypotheses with real later scenarios, the concrete affected files and any ADR amendment, whether a gamepad is available for T004, and the human's actual approval or declination recorded exactly; later tasks' scopes updated to the approved design (re-split if needed, T002 closed as empty only with the human's approval) without losing R1-R6. Documentation only: no engine or editor code, content, prototype or build change.
  Read: common read set; plan decision packet; research.md; `projects/Sandbox/Assets/README.md`; `tests/test_character_course.cpp` (the scene generator pattern); `editor/main.cpp` (default scene, File > Load); `engine/ecs/include/aurore/ecs/components.hpp`; ADR-0019, ADR-0025, ADR-0026, ADR-0028, ADR-0029; the 0031 and 0032 ledgers' T004 entries; `docs/known-issues.md`, `docs/technical-debt.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, unmeasured cost hypotheses, revisit criteria and a real later scenario where relevant; every content addition (with its licence), editor behaviour change, public API or scene-format change and new dependency is called out for explicit human approval; the human's approval, partial approval or declination is recorded exactly.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC and actual current-head documentary CI.
  Approval gate: REQUIRED before T001+. If declined/deferred or partly approved keep T000 `[!]` with the exact unanswered decision; do not silently pick an alternative. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 content or code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Build the approved starter scene.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R2, R5; the T000 decisions.
  Scope: only what T000 approved: the committed starter scene in `projects/Sandbox` (floor, props, colliders, lighting, environment, player, follow camera), any approved new asset with its licence recorded, and CPU tests that load it and walk it on the real physics backend.
  Read: common read set; the T000 decisions; `tests/test_character_course.cpp`; `projects/Sandbox/Assets/README.md`.
  Acceptance: the scene loads with its bodies, character and camera eligible; a recorded walk reaches the intended places; no warning it does not explain.
  Validation: V-CODE with the new tests; V-GUI scenario 1 if the scene's look is part of the approval.
  Approval gate: T000's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Fix the approved integration gaps.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R3, R4; the T000 decisions and any approved ADR amendment.
  Scope: only the gaps T000 (or T001's evidence, after the human's disposition) approved for M30, each with behavioral tests; may be closed as empty only with the human's recorded approval.
  Read: common read set; the T000 decisions; T001 evidence; the affected source and its tests.
  Acceptance: each approved gap is fixed and tested; nothing outside the approved list changes.
  Validation: V-CODE with Tidy/Format on changed units and sanitizers on affected cases for memory/lifetime risk; V-GUI for an editor change.
  Approval gate: T001's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Wire the approved editor entry to the starter scene.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R2, R4; ADR-0019; the T000 decisions.
  Scope: only an approved editor entry (for example a fresh project opening the starter scene) and its tests; closed as not needed if T000 approved File > Load only.
  Read: common read set; the T000 decisions; `editor/main.cpp`, `editor/scene_io_panel.*`, ADR-0019.
  Acceptance: the approved entry opens the starter scene and the existing scene workflow is unchanged otherwise.
  Validation: V-CODE plus V-GUI scenario 1 with clean inspected logs.
  Approval gate: T002's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Prove the slice end to end on the real editor.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R1-R5; the approved measurement and regression policy; MILESTONES M30's observable exit.
  Scope: the full V-GUI matrix on the actual editor/hardware, the approved measurements and required regressions, bounded corrections to the approved feature only. A scenario that cannot be driven stays pending with its exact unblock condition unless the human records a waiver. The log must show each scenario's activity.
  Read: common read set; plan V-CODE/V-GUI protocols; the T000 decisions; T001-T003 evidence.
  Acceptance: a person walks, jumps and looks around the starter scene in Play, and the scenarios and R1-R4 outcomes pass, including the M16-M29 regression, with logs clean except explicitly expected diagnostics; record only actual measurements; missing evidence is not green.
  Validation: exact V-CODE and V-GUI with real recorded environments and inspected native logs; review against each requirement.
  Approval gate: no new architecture or waiver implied; changes to approved behaviour or a missing-scenario disposition require actual human approval.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Converge M30, close the playable-character block and record the next stage.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R6 and Feature exit criteria; all R1-R5 acceptance; constitution applicable DoD; ADR-0024 (the M31 versus M23/M25 choice at M30's handoff).
  Scope: Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final rollups/checkpoint/evidence, a human self-demo, the human's recorded choice of the next stage and a documentation-only handoff bundle for it with its own first research/human approval task. No implementation of the next stage.
  Read: common read set; the delivered 0033 spec/plan, task evidence and decisions; T004 evidence; constitution DoD; ROADMAP/MILESTONES/FEATURES for M31, M23 and M25; ADR-0024; the delivered 0032 T005 handoff as the pattern.
  Acceptance: no missing R1-R5 implementation, stale callers, unapproved drift, untested boundary or acceptance gap; DoD and independent convergence review recorded; the human's next-stage choice recorded exactly; global owners reflect M30 and the selected next bundle.
  Validation: documentary convergence plus V-DOC; V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the human's next-stage choice is required; new designs of that stage remain future explicit human approvals.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.
