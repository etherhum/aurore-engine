# Tasks: 0037 - Terrain with layered dirt, grass and rock materials

Status: DRAFT (2026-12-07) — prepared by 0036:T005 from the approved M34 reservation of [ADR-0032](../../../docs/decisions/ADR-0032-nature-atmosphere-priority.md). T000 is the research and human approval gate; T001+ implement only what it approves. M33 (0036) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are six ordered tasks: T000, T001, T002, T003, T004, T005 (T000 may re-split T001-T003 to the approved design, preserving IDs and R1-R8). Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research the terrain and its layered materials, and obtain explicit human approval.
  Weight: heavy
  Depends on: 0036:T005
  Requirements: spec.md R1-R8 and Architecture approval boundary; ADR-0009; ADR-0020; ADR-0021; ADR-0025; ADR-0028; ADR-0029; ADR-0032; ADR-0033; ADR-0034; KI-0001; KI-0004; KI-0010.
  Scope: source and reference research (the scene renderer and its lit shader, materials and the bindless table, the RHI formats, the physics shapes and the character, the scene format and its migrations, the editor's authoring patterns; the primary references in research.md), a concrete option comparison and recommendation per decision area of the spec, unmeasured cost hypotheses with real later scenarios, the concrete affected files, the proposed CC0 texture sets with their licences, a new ADR for the approved design, and the human's actual approval or declination recorded exactly; later tasks' scopes updated to the approved design (re-split if needed) without losing R1-R8. Documentation only: no engine or editor code, content, prototype or build change.
  Read: common read set; plan decision packet; research.md; `engine/scene_renderer/**` (headers first); `engine/materials/**` headers; `engine/physics/include/**`; `shaders/textured_mesh.frag.slang`; `engine/rhi/include/aurore/rhi/types.hpp`; ADR-0021, ADR-0025, ADR-0032, ADR-0034; `docs/known-issues.md`, `docs/technical-debt.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, unmeasured cost hypotheses, revisit criteria and a real later scenario where relevant; every renderer, public API, scene-format, asset-format, content or dependency change is called out for explicit human approval; the human's approval, partial approval or declination is recorded exactly.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC and actual current-head documentary CI.
  Approval gate: REQUIRED before T001+. If declined/deferred or partly approved keep T000 `[!]` with the exact unanswered decision; do not silently pick an alternative. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the approved terrain data and collision.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R3, R7; the T000 ADR.
  Scope: provisional until T000: the terrain representation, its height data and normals, and the approved collision shape, with CPU tests against reference values.
  Read: common read set; the T000 ADR; files T000 names.
  Acceptance: per the T000 ADR.
  Validation: V-CODE with the affected tests; Tidy/Format on changed units; sanitizers on affected cases if memory ownership changes.
  Approval gate: T000's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Draw the approved terrain with its layered materials.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R1, R2, R4, R7; the T000 ADR.
  Scope: provisional until T000: the terrain in the scene renderer with the sun's shadows, the sky, the fog and the post pass, and the approved dirt, grass and rock blend, with a live smoke.
  Read: common read set; the T000 ADR; T001 evidence; files T000 names.
  Acceptance: per the T000 ADR; validation clean in a live smoke.
  Validation: V-CODE plus a live V-GUI smoke with clean inspected logs.
  Approval gate: T001's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Author and persist the approved terrain in the editor.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R5, R6, R7; the T000 ADR; ADR-0009; ADR-0026.
  Scope: provisional until T000: the approved creation or import path and settings, undo, save/load, Play/Stop behaviour, the committed textures with their licences and the approved terrain scene; no ImGui in testable logic.
  Read: common read set; the T000 ADR; T002 evidence; the editor files T000 names.
  Acceptance: per the T000 ADR; Stop restores the terrain exactly; save/load equality.
  Validation: V-CODE plus a live V-GUI smoke with clean inspected logs.
  Approval gate: T002's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Prove the terrain on the real editor.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R1-R7; MILESTONES M34's observable exit.
  Scope: the full V-GUI matrix on the actual editor/hardware, the approved measurements and required regressions, bounded corrections to the approved feature only. A scenario that cannot be driven stays pending with its exact unblock condition unless the human records a waiver. The log must show each scenario's activity.
  Read: common read set; plan V-CODE/V-GUI protocols; T000's decisions; T001-T003 evidence.
  Acceptance: a person sees the terrain's relief and its dirt, grass and rock blended by the approved rules under the sky and the fog, and the character walking and jumping on it in Play; scenes without terrain keep their look; the scenarios and R1-R6 outcomes pass, including the editor regression, with logs clean except explicitly expected diagnostics; record only actual measurements; missing evidence is not green.
  Validation: exact V-CODE and V-GUI with real recorded environments and inspected native logs; review against each requirement.
  Approval gate: no new architecture or waiver implied; changes to approved behaviour or a missing-scenario disposition require actual human approval.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Converge M34 and prepare the M35 bundle.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R8 and Feature exit criteria; all R1-R7 acceptance; constitution applicable DoD; ADR-0032 (the block order).
  Scope: Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final rollups/checkpoint/evidence, a human self-demo, and a documentation-only handoff bundle for M35 (vegetation: alpha-tested foliage, instancing, wind and scattering) with its own first research/human approval task. No implementation of M35.
  Read: common read set; the delivered 0037 spec/plan, task evidence and decisions; T004 evidence; constitution DoD; ROADMAP/MILESTONES/FEATURES for the nature block; ADR-0032; the delivered 0036 T005 handoff as the pattern.
  Acceptance: no missing R1-R7 implementation, stale callers, unapproved drift, untested boundary or acceptance gap; DoD and convergence review recorded; global owners reflect M34 and the prepared M35 bundle.
  Validation: documentary convergence plus V-DOC; V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the M35 design remains a future explicit human approval in its own T000.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.
