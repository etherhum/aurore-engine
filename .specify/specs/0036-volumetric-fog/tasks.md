# Tasks: 0036 - Volumetric fog and light shafts

Status: DRAFT (2026-12-06) — prepared by 0035:T005 from the approved M33 reservation of [ADR-0032](../../../docs/decisions/ADR-0032-nature-atmosphere-priority.md). T000 is the research and human approval gate; T001+ implement only what it approves. M32 (0035) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are six ordered tasks: T000, T001, T002, T003, T004, T005 (T000 may re-split T001-T003 to the approved design, preserving IDs and R1-R8). Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research volumetric fog and light shafts, and obtain explicit human approval.
  Weight: heavy
  Depends on: 0035:T005
  Requirements: spec.md R1-R8 and Architecture approval boundary; ADR-0009; ADR-0020; ADR-0023; ADR-0032; ADR-0033; KI-0001; KI-0004.
  Scope: source and reference research (the scene renderer, the lit and background shaders, tone mapping and exposure, the M32 atmosphere passes and froxel volume, the cascaded shadows, the scene's `sky` and `exposure` entries; the primary references in research.md), a concrete option comparison and recommendation per decision area of the spec, unmeasured cost hypotheses with real later scenarios, the concrete affected files, a new ADR for the approved design, and the human's actual approval or declination recorded exactly; later tasks' scopes updated to the approved design (re-split if needed) without losing R1-R8. Documentation only: no engine or editor code, content, prototype or build change.
  Read: common read set; plan decision packet; research.md; `engine/scene_renderer/**` (headers first); `shaders/textured_mesh.frag.slang`, `atmosphere_*.slang`, `tone_mapping.slang`; ADR-0020, ADR-0023, ADR-0032, ADR-0033; `docs/known-issues.md`, `docs/technical-debt.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, unmeasured cost hypotheses, revisit criteria and a real later scenario where relevant; every renderer, public API, scene-format or dependency change is called out for explicit human approval; the human's approval, partial approval or declination is recorded exactly.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC and actual current-head documentary CI.
  Approval gate: REQUIRED before T001+. If declined/deferred or partly approved keep T000 `[!]` with the exact unanswered decision; do not silently pick an alternative. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the approved fog core.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R2, R7; the T000 ADR.
  Scope: provisional until T000: the media model and its GPU passes behind the scene renderer, with CPU tests of the maths against reference values.
  Read: common read set; the T000 ADR; files T000 names.
  Acceptance: per the T000 ADR.
  Validation: V-CODE with the affected tests; Tidy/Format on changed units; sanitizers on affected cases if memory ownership changes.
  Approval gate: T000's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Draw the approved fog and light shafts in the renderer.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R1-R4, R7; the T000 ADR.
  Scope: provisional until T000: the fog applied to lit geometry and the background, the light shafts from the sun's shadows, and the approved stability path, with a live smoke.
  Read: common read set; the T000 ADR; T001 evidence; files T000 names.
  Acceptance: per the T000 ADR; validation clean in a live smoke.
  Validation: V-CODE plus a live V-GUI smoke with clean inspected logs.
  Approval gate: T001's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Author and persist the approved fog settings in the editor.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R5, R6, R7; the T000 ADR; ADR-0009; ADR-0026.
  Scope: provisional until T000: the fog controls, undo, save/load, Play/Stop behaviour; no ImGui in testable logic.
  Read: common read set; the T000 ADR; T002 evidence; the editor files T000 names.
  Acceptance: per the T000 ADR; Stop restores the settings exactly; save/load equality.
  Validation: V-CODE plus a live V-GUI smoke with clean inspected logs.
  Approval gate: T002's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Prove the volumetric fog and light shafts on the real editor.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R1-R7; MILESTONES M33's observable exit.
  Scope: the full V-GUI matrix on the actual editor/hardware, the approved measurements and required regressions, bounded corrections to the approved feature only. A scenario that cannot be driven stays pending with its exact unblock condition unless the human records a waiver. The log must show each scenario's activity.
  Read: common read set; plan V-CODE/V-GUI protocols; T000's decisions; T001-T003 evidence.
  Acceptance: a person sees the fog and the light shafts change with the sun, scenes without fog keep their look, and the scenarios and R1-R6 outcomes pass, including the editor regression, with logs clean except explicitly expected diagnostics; record only actual measurements; missing evidence is not green.
  Validation: exact V-CODE and V-GUI with real recorded environments and inspected native logs; review against each requirement.
  Approval gate: no new architecture or waiver implied; changes to approved behaviour or a missing-scenario disposition require actual human approval.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Converge M33 and prepare the M34 bundle.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R8 and Feature exit criteria; all R1-R7 acceptance; constitution applicable DoD; ADR-0032 (the block order).
  Scope: Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final rollups/checkpoint/evidence, a human self-demo, and a documentation-only handoff bundle for M34 (terrain with layered dirt, grass and rock materials) with its own first research/human approval task. No implementation of M34.
  Read: common read set; the delivered 0036 spec/plan, task evidence and decisions; T004 evidence; constitution DoD; ROADMAP/MILESTONES/FEATURES for the nature block; ADR-0032; the delivered 0035 T005 handoff as the pattern.
  Acceptance: no missing R1-R7 implementation, stale callers, unapproved drift, untested boundary or acceptance gap; DoD and convergence review recorded; global owners reflect M33 and the prepared M34 bundle.
  Validation: documentary convergence plus V-DOC; V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the M34 design remains a future explicit human approval in its own T000.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.
