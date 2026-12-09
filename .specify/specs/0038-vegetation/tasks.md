# Tasks: 0038 - Vegetation: alpha-tested foliage, instancing, wind and scattering

Status: DRAFT (2026-12-09) — prepared by 0037:T005 from the approved M35 reservation of [ADR-0032](../../../docs/decisions/ADR-0032-nature-atmosphere-priority.md). T000 is the research and human approval gate; T001+ implement only what it approves. M34 (0037) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are seven ordered tasks: T000, T001, T002, T003, T004, T005, T006 (T000 may re-split T001-T004 to the approved design, preserving IDs and R1-R9). Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research the vegetation, and obtain explicit human approval.
  Weight: heavy
  Depends on: 0037:T005
  Requirements: spec.md R1-R9 and Architecture approval boundary; ADR-0009; ADR-0020; ADR-0021; ADR-0025; ADR-0028; ADR-0029; ADR-0032; ADR-0033; ADR-0034; ADR-0035; ADR-0036; KI-0001; KI-0004; KI-0010.
  Scope: source and reference research (the scene renderer's instanced and shadow paths, the lit shader and its alpha-test permutation, materials and the glTF importer, the RHI pipeline and draw API, the terrain data and its edit paths, the scene format, the editor's authoring patterns; the primary references in research.md), a concrete option comparison and recommendation per decision area of the spec, unmeasured cost hypotheses with real later scenarios, the concrete affected files, the proposed CC0 plant models and textures with their licences, a new ADR for the approved design, and the human's actual approval or declination recorded exactly; later tasks' scopes updated to the approved design (re-split if needed) without losing R1-R9. Documentation only: no engine or editor code, content, prototype or build change.
  Read: common read set; plan decision packet; research.md; `engine/scene_renderer/**` (headers first); `engine/materials/**` headers; `engine/assets/src/gltf_mesh_importer.cpp` (material import only); `shaders/textured_mesh.*.slang`, `shaders/lit_common.slang`; `engine/rhi/include/aurore/rhi/pipeline.hpp`, `command_list.hpp`; `engine/ecs/include/aurore/ecs/terrain.hpp`; ADR-0021, ADR-0032, ADR-0035, ADR-0036; `docs/known-issues.md`, `docs/technical-debt.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, unmeasured cost hypotheses, revisit criteria and a real later scenario where relevant; every renderer, public API, scene-format, asset-format, content or dependency change is called out for explicit human approval; the human's approval, partial approval or declination is recorded exactly.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC and actual current-head documentary CI.
  Approval gate: REQUIRED before T001+. If declined/deferred or partly approved keep T000 `[!]` with the exact unanswered decision; do not silently pick an alternative. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Draw the approved alpha-tested foliage materials.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R8; the T000 ADR.
  Scope: provisional until T000: the approved alpha mode in materials and glTF import, the alpha-tested lit, shadow and entity-id paths and two-sided leaves, with CPU tests and a live smoke on one imported plant.
  Read: common read set; the T000 ADR; files T000 names.
  Acceptance: per the T000 ADR; validation clean in a live smoke.
  Validation: V-CODE with the affected tests plus a live V-GUI smoke with clean inspected logs.
  Approval gate: T000's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Instance, cull and animate the plants in the wind.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2, R3, R8; the T000 ADR.
  Scope: provisional until T000: the approved instancing and culling path and the wind animation shared by the lit, shadow and entity-id passes, with CPU tests of the instance data, culling and wind maths and a live smoke.
  Read: common read set; the T000 ADR; T001 evidence; files T000 names.
  Acceptance: per the T000 ADR; shadows stay attached to the moving plants; validation clean in a live smoke.
  Validation: V-CODE plus a live V-GUI smoke with clean inspected logs.
  Approval gate: T001's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Scatter the plants over the terrain.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R4, R8; the T000 ADR; ADR-0035.
  Scope: provisional until T000: the approved placement rules over the terrain and their update when the terrain is sculpted, painted or regenerated, with CPU tests of the scattering.
  Read: common read set; the T000 ADR; T002 evidence; the terrain data and edit paths T000 names.
  Acceptance: per the T000 ADR; plants follow the terrain's surface and edits.
  Validation: V-CODE plus a live V-GUI smoke with clean inspected logs.
  Approval gate: T002's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Author and persist the approved vegetation in the editor.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R5, R6, R7, R8; the T000 ADR; ADR-0009; ADR-0026.
  Scope: provisional until T000: the approved settings, undo, save/load, Play/Stop behaviour, the committed plant content with its licences and the approved vegetation scene; no ImGui in testable logic.
  Read: common read set; the T000 ADR; T003 evidence; the editor files T000 names.
  Acceptance: per the T000 ADR; Stop restores the vegetation exactly; save/load equality.
  Validation: V-CODE plus a live V-GUI smoke with clean inspected logs.
  Approval gate: T003's verified delivery required.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Prove the vegetation on the real editor.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R1-R8; MILESTONES M35's observable exit.
  Scope: the full V-GUI matrix on the actual editor/hardware, the approved measurements and required regressions, bounded corrections to the approved feature only. A scenario that cannot be driven stays pending with its exact unblock condition unless the human records a waiver. The log must show each scenario's activity.
  Read: common read set; plan V-CODE/V-GUI protocols; T000's decisions; T001-T004 evidence.
  Acceptance: a person sees grass and plants scattered over the terrain by the approved rules, with cut-out leaves, shadows and wind under the sky and the fog, and the character walking among them in Play; scenes without vegetation keep their look; the scenarios and R1-R7 outcomes pass, including the editor regression, with logs clean except explicitly expected diagnostics; record only actual measurements; missing evidence is not green.
  Validation: exact V-CODE and V-GUI with real recorded environments and inspected native logs; review against each requirement.
  Approval gate: no new architecture or waiver implied; changes to approved behaviour or a missing-scenario disposition require actual human approval.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T006 — Converge M35 and prepare the M36 bundle.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R9 and Feature exit criteria; all R1-R8 acceptance; constitution applicable DoD; ADR-0032 (the block order).
  Scope: Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final rollups/checkpoint/evidence, a human self-demo, and a documentation-only handoff bundle for M36 (volumetric clouds lit by the sky and sun) with its own first research/human approval task. No implementation of M36.
  Read: common read set; the delivered 0038 spec/plan, task evidence and decisions; T005 evidence; constitution DoD; ROADMAP/MILESTONES/FEATURES for the nature block; ADR-0032; the delivered 0037 T005 handoff as the pattern.
  Acceptance: no missing R1-R8 implementation, stale callers, unapproved drift, untested boundary or acceptance gap; DoD and convergence review recorded; global owners reflect M35 and the prepared M36 bundle.
  Validation: documentary convergence plus V-DOC; V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the M36 design remains a future explicit human approval in its own T000.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.
