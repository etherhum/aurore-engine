# Tasks: 0030 - Input actions

Status: DRAFT (2026-12-04) — prepared by 0029:T005 from the approved M27 reservation (ADR-0024); all six tasks (T000-T005) are pending and nothing is approved. T000 (research, the decision packet and the human's architecture approval) runs first and may re-split the later tasks, preserving IDs and requirements R1-R8. T001+ implement only what the T000 ADR approves. M26 (0029) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are six ordered tasks T000-T005. Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research input-actions architecture and obtain explicit human approval.
  Weight: heavy
  Depends on: 0029:T005
  Requirements: spec.md R1-R8 and Architecture approval boundary; ADR-0003 (no SDK type in engine headers); ADR-0013 (the 1/60 s tick); ADR-0018 section 3 (shortcut gate); ADR-0026 (Play session, `aurore_simulation`, Ctrl+P and Escape in Play); ADR-0024 (milestone order); KI-0001; TD-0007.
  Scope: source and official-reference research (how Unity's Input System, Unreal's Enhanced Input and Godot's InputMap name actions, bind devices, handle relative mouse and cursor lock and feed fixed-step updates; Microsoft's XInput, GameInput and Raw Input documentation and `ClipCursor`/`ShowCursor` behaviour; each with URL and access date), a concrete option comparison and recommendation per decision area of the spec's Architecture approval boundary, cost hypotheses as unmeasured with real later scenarios, the concrete affected files/interfaces and ADR amendments, whether a real gamepad is available for T004, and the human's actual approval or declination recorded exactly; the later tasks' scopes updated to the approved design (re-split if needed) without losing R1-R8. Documentation only: no engine or editor code, prototype or build change.
  Read: common read set; plan Fresh-session recovery and T000 decision packet; research.md; `engine/platform/include/aurore/platform/{input,window,application}.hpp`, `engine/platform/src/win32_window.cpp`, `tests/test_input.cpp`, `editor/main.cpp` (Escape, orbit camera, shortcut gate, message hook), `editor/play_session.*`, `editor/menu_bar.*`, `engine/simulation/*`, `engine/physics/include/aurore/physics/physics_backend.hpp`, ADR-0026, `docs/known-issues.md`, `docs/technical-debt.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, cost hypotheses (unmeasured), revisit criteria and a real later measurement scenario where relevant; every public API change, new module, ownership change, file format and new dependency (including a system library link) is called out for explicit human approval; the human's actual approval, partial approval or declination is recorded exactly.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC's exact commands and actual current-head documentary CI. An approval alone does not prove a runtime result.
  Approval gate: REQUIRED before T001+. If the proposal is declined/deferred or partly approved, keep T000 `[!]` with the exact unanswered decision/unblock condition; do not silently pick an alternative or proceed. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the approved action layer with keyboard and relative mouse.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R2, R5, R6, R7; the T000 ADR (home, API, binding model, snapshot rules).
  Scope: the approved module and public API, the default keyboard and mouse bindings, relative mouse motion from the approved mechanism, clearing held input on focus loss, and the per-tick snapshot rules with CPU tests over recorded sequences. Existing `InputState` consumers (editor, samples) keep working. No gamepad, no cursor capture UI, no Play surface beyond what the ADR assigns here.
  Read: common read set; T000 ADR; `engine/platform/*`, `tests/test_input.cpp`, `engine/CMakeLists.txt`, the approved module's directory, `editor/main.cpp` input reads.
  Acceptance: actions resolve from keyboard and mouse as approved, the R5 rules hold in behavioural tests, focus loss leaves nothing held, and no SDK type appears in an engine header; a needed API, ownership or dependency change outside the ADR returns to human disposition.
  Validation: V-CODE (one Debug preset, affected tests, local Tidy on the changed units, the sanitizer checks a new module warrants, an editor and sample smoke).
  Approval gate: T000's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Implement the approved gamepad support.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R1, R3, R5, R7; the T000 ADR (gamepad backend, devices, dead zone).
  Scope: the approved gamepad backend behind the platform boundary, the default stick and button bindings, the dead zone, combining with keyboard and mouse, and connection changes reported once; CPU tests through a fake device. No new dependency beyond the approved one.
  Read: common read set; T000 ADR; T001 evidence; the action layer and platform sources it touches.
  Acceptance: the gamepad drives the same actions as approved, a resting stick reads zero, connection changes neither crash nor spam, and behavioural tests cover the contract.
  Validation: V-CODE with behavioural tests and local Tidy; a real-device smoke when a gamepad is available (otherwise recorded as pending for T004).
  Approval gate: T001's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Implement Play integration, cursor capture and the demo surface.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R4, R5, R6, R7; the T000 ADR (capture and release rules, routing, demo surface).
  Scope: cursor capture and every approved release path, the routing between editor and gameplay input in Play, the per-tick feeding of the snapshot in the Play session, and the approved demo surface showing `move`, `look` and `jump` live. ImGui kept out of testable logic.
  Read: common read set; T000 ADR; T001 and T002 evidence; `editor/main.cpp`, `editor/play_session.*`, `editor/menu_bar.*`, `editor/viewport_panel.*`.
  Acceptance: capture and release follow the approved rule with no trapped cursor, editor shortcuts and ImGui typing behave as approved, the demo surface shows the actions, and existing editor contracts (R6) keep working.
  Validation: V-CODE with behavioural tests of the capture/routing state logic plus actual V-GUI scenarios 1 and 3 with clean inspected logs.
  Approval gate: T002's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Prove complete real-editor input-actions acceptance.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R1-R7, especially R7; the approved measurement and regression policy; T001-T003 delivered implementation.
  Scope: the actual full live GUI/log matrix (V-GUI 1-6) with a real gamepad, the approved measurements and the required behavioural regressions, and bounded corrections to the approved feature only. No new mechanism or scope expansion. A missing prerequisite (for example no gamepad) remains pending with its exact unblock condition.
  Read: common read set; complete plan V-CODE/V-GUI protocols; the approved ADR; T001-T003 evidence.
  Acceptance: all six V-GUI scenarios and the R1-R6 outcomes (R7 is this acceptance itself) pass on the actual editor/hardware, including the M16-M26 regression and the samples, with full logs clean except explicitly expected diagnostics; record only actual measurements; missing evidence is not green.
  Validation: execute exact V-CODE and complete V-GUI 1-6 with real recorded environments and inspected native logs; review acceptance against each requirement. Full CI cannot replace live GUI evidence.
  Approval gate: no new architecture or validation waiver implied; changes to approved behaviour or a missing-scenario disposition require actual human approval.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Converge M27 and prepare the next approved M28 bundle.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R8 and Feature exit criteria; all R1-R7 acceptance; constitution applicable DoD; ADR-0024 and the owning MILESTONES M28 reservation.
  Scope: explicit Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final observed rollups/checkpoint/evidence, a meaningful human self-demo, and preparation of the real next bundle from the approved M28 / Phase 13b reservation (character controller, `.specify/specs/0031-character-controller/`) as a documentation-only handoff with its own first research/human architecture task. No M28 implementation, unselected architecture approval or invented stage.
  Read: common read set; the complete delivered 0030 spec/plan, task evidence and ADR; actual affected code/tests and T004 live evidence; constitution DoD; the M28 scope in ROADMAP/MILESTONES/FEATURES and ADR-0024; the delivered 0029 T005 handoff as the pattern.
  Acceptance: no missing R1-R7 implementation, stale callers, unapproved design drift, untested boundary, unsafe lifetime, unfinished scaffold or acceptance gap; applicable DoD and independent convergence review recorded; global owners reflect observed M27 delivery and the selected next bundle; the next bundle is complete, readable and recoverable.
  Validation: documentary requirement/ADR/source/test/evidence convergence plus V-DOC; V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the approved M28 reservation determines successor identity/scope; new M28 designs remain future explicit human approvals. No M28 task executes here.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.
