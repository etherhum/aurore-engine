# Tasks: 0025 - Unshadowed spotlights

Status: DRAFT (2026-12-01; DEFERRED by ADR-0024 on 2026-12-03: it resumes after M30, the playable walking skeleton, and nothing here changes) — prepared by 0024:T007 from the approved M23 reservation; all six tasks (T000-T005) are pending and nothing is approved. T000 (research, the decision packet and the human's architecture approval) runs first and may re-split the later tasks, preserving IDs and requirements R1-R10. M23 is deferred by ADR-0024: it starts only after M30's terminal delivery (the playable walking skeleton); M22 and MAINT-0028 are already delivered. T001+ implement only what the T000 ADR approves.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are six ordered tasks T000-T005. Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research spotlight architecture and obtain explicit human approval (deferred by ADR-0024: starts only after M30 is delivered).
  Weight: heavy
  Depends on: 0028:T000
  Requirements: spec.md R1-R10 and Architecture approval boundary; ADR-0016 product scope and item 7; accepted ADR-0003/0009/0017/0020/0022/0023 constraints; KI-0001/0003/0004/0005/0017/0018; TD-0007.
  Scope: source/official-reference research (the spot light models and cone falloff laws of Unity, Unreal and Godot, the glTF `KHR_lights_punctual` spot definition and the clustered-culling bounds for cones in the literature, each with URL and access date), a concrete option comparison and recommendation per decision area in the plan's decision packet, cost hypotheses as unmeasured with real later scenarios, the concrete affected files/interfaces and ADR amendments, and the human's actual approval or declination recorded exactly; the later tasks' scopes updated to the approved design (re-split if needed) without losing R1-R10. Documentation only: no engine or editor code, prototype or build change.
  Read: common read set; plan Fresh-session recovery and T000 decision packet; research.md; `engine/ecs/include/aurore/ecs/components.hpp`, `engine/scene/src/component_serialization.cpp`, `engine/lighting`, `engine/scene_renderer` (`scene_logic.cpp`, `scene_renderer.cpp`), `shaders/light_culling.comp.slang`, `shaders/textured_mesh.frag.slang`, `engine/rhi/vulkan/src/vulkan_descriptors.hpp`, `editor/light_feed.*`, `editor/light_marker.*`, `editor/inspector_panel.*`, `editor/edit_history.*`, `editor/entity_ops.*`, `editor/menu_bar.*`, ADR-0020 and ADR-0023 as-built sections, `docs/known-issues.md` (KI-0003/0004/0005/0017/0018), `docs/technical-debt.md`, `docs/performance/environment-baseline.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, cost hypotheses (unmeasured), revisit criteria and a real later measurement scenario where relevant; every public RHI/API change, scene-schema and light-ABI change, ownership change and new dependency is called out for explicit human approval; the human's actual approval, partial approval or declination is recorded exactly.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC's exact commands and actual current-head documentary CI. An approval alone does not prove a runtime result.
  Approval gate: REQUIRED before T001+. If the proposal is declined/deferred or partly approved, keep T000 `[!]` with the exact unanswered decision/unblock condition; do not silently pick an alternative or proceed. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the approved light model, scene format and CPU side.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R2, R4 (CPU side), R6, R9; the T000 ADR.
  Scope: only what T000 approved for the component form, serialization, validation, packing, caps and diagnostics, the light feed and the KI-0018 items assigned to it; no shader and no editor UI.
  Read: common read set; T000 receipt and the approved ADR; the files named in the plan's T001 section; `tests/test_component_serialization.cpp`, `tests/test_scene_save_load.cpp`, `tests/test_light_data.cpp`, `tests/test_scene_renderer.cpp`, `tests/test_editor_light_feed.cpp`.
  Acceptance: the approved model round-trips, a malformed value is a diagnostic, an absent entry is unchanged, packing and caps and their diagnostics behave as approved, and the existing directional and point behaviour is unchanged.
  Validation: V-CODE with behavioral tests and the sanitizer checks the change warrants; a changed-path editor smoke.
  Approval gate: T000's verified delivery required; any scene-schema or data-model change outside the approved ADR returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Implement the approved GPU ABI, culling and spot shading.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R3, R4, R5, R6, R9; the T000 ADR.
  Scope: only the approved `LightData` layout and its every mirror, the culling bound with its CPU reference, the cone shading law, every permutation and sample that links the lit shader, reflection and layout tests and a throwaway real-GPU check; no editor authoring.
  Read: common read set; T000 receipt and the approved ADR; T001 evidence; `shaders/light_culling.comp.slang`, `shaders/textured_mesh.frag.slang`, `engine/rhi/vulkan/src/vulkan_descriptors.*`, `engine/scene_renderer`, `tests/test_shader_ports.cpp`, `tests/test_light_data.cpp`, `tests/test_scene_renderer_frame.cpp`, `samples/lighting_demo`, `samples/pbr_demo`, `samples/textured_mesh_demo`; KI-0003/0004/0017.
  Acceptance: a spot lights exactly its cone and range in the lit shader with the approved falloff, the clustered culling never drops a lit cluster against the CPU reference, no layout or reflection mismatch, every permutation and sample builds and runs with validation clean, and the no-spot result is unchanged.
  Validation: V-CODE with behavioral tests plus risk-triggered Release, sanitizer and analysis checks (a hand-kept layout and a compute shader change), and a real-GPU check with validation on.
  Approval gate: T001's verified delivery required; any RHI or ABI change outside the approved ADR returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Implement the approved editor authoring and visualisation.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R1, R6, R7, R8, R9; the T000 ADR.
  Scope: only the approved Create menu and Hierarchy buttons, Inspector fields, history entries, the marker or cone visualisation and any gizmo, frame selection, the shadow wording and the CPU tests of the ImGui-free parts.
  Read: common read set; T000 receipt and the approved ADR; T001-T002 evidence; `editor/light_feed.*`, `editor/light_marker.*`, `editor/inspector_panel.*`, `editor/edit_history.*`, `editor/entity_ops.*`, `editor/menu_bar.*`, `editor/hierarchy_panel.*`, `editor/frame_selection.*`, `editor/gizmo.*`, `editor/main.cpp`; `tests/test_editor_*`.
  Acceptance: a spot is created, aimed, edited and undone from the editor, one undo step per edit, with its visualisation, and the directional and point authoring is unchanged.
  Validation: V-CODE with behavioral tests plus actual V-GUI scenarios 1-3 with clean inspected logs.
  Approval gate: T002's verified delivery required; any ownership or data-model change outside the approved ADR returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Prove complete real-editor spotlight acceptance.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R1-R9, especially R9; the approved measurement and regression policy; T001-T003 delivered implementation.
  Scope: the actual full live GUI/log matrix (V-GUI 1-6), the approved measurements and the required behavioural regressions, and bounded corrections to the approved feature only. No new mechanism, scope expansion or unrelated polish. A missing hardware/UI/scenario/evidence prerequisite remains pending with its exact unblock condition.
  Read: common read set; complete plan V-CODE/V-GUI protocols; the approved ADR; T001-T003 evidence; `docs/performance/environment-baseline.md`.
  Acceptance: all six V-GUI scenarios and R1-R8 outcomes pass on the actual editor/hardware, including M16-M22 regression, with full logs clean except explicitly expected diagnostics. Required behavioral tests and applicable quality checks pass without suppression. Record only actual measurements; missing evidence is not green.
  Validation: execute exact V-CODE and complete V-GUI 1-6 with real recorded environments and inspected native logs; review acceptance against each requirement and the approved contract. Full CI cannot replace live GUI evidence.
  Approval gate: no new architecture or validation waiver implied; changes to approved behaviour or missing-scenario disposition require actual human approval.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Converge M23 and prepare the next approved bundle.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R10 and Feature exit criteria; all R1-R9 acceptance; constitution applicable DoD; ADR-0016, ADR-0024 and the owning MILESTONES reservation of the next milestone (M25 unless the human reorders).
  Scope: explicit Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final observed feature rollups/checkpoint/evidence, a meaningful human self-demo, and preparation of the real next bundle from the next approved reservation in the ROADMAP order (M25 unless the human reorders) as a documentation-only handoff with its own first research/human architecture task. No successor-milestone engine/editor implementation, unselected architecture approval or invented stage/priority.
  Read: common read set; the complete delivered 0025 spec/plan, task evidence and ADR; actual affected code/tests and T004 live evidence; constitution DoD; the next milestone's approved scope in ROADMAP/MILESTONES/FEATURES and ADR-0016; the delivered 0024 T007 handoff as the pattern.
  Acceptance: no missing R1-R9 implementation, stale callers, unapproved design drift, untested behavioral boundary, unsafe lifetime, unfinished scaffold or acceptance gap; applicable DoD and independent convergence review recorded; global owners reflect observed M23 delivery and the selected next bundle; the next bundle is complete, readable and recoverable with a deterministic first research/approval task.
  Validation: documentary requirement/ADR/source/test/evidence convergence plus V-DOC; V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the approved reservation of the next milestone determines successor identity/scope; its new designs remain future explicit human approvals. No product stage is inferred and no successor task executes here.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned PR; declare real number/URL before final CI.
  Publication: pending until MERGED.
