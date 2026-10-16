# Tasks: 0021 - Editor lit scene rendering

Status: DRAFT (2026-10-16) — PREPARED, not started. Prepared by 0020:T005 from the approved M19 reservation; T000-T007 are pending. No implementation, prototype or design approval exists; T000 must research the design and obtain explicit human approval.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are eight ordered tasks T000-T007. Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties. T001-T007 are a candidate decomposition that T000 may re-split (preserving IDs and criteria; suffix IDs are inserted in order).

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research editor lit-rendering architecture and obtain explicit human approval.
  Weight: heavy
  Depends on: 0020:T005
  Requirements: spec.md R1-R9 and Architecture approval boundary; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) product scope; accepted ADR-0003/0006/0009/0010/0017/0018/0019 constraints; KI-0001/0003/0004/0005/0008/0015.
  Scope: source/official-reference research (Vulkan specification for the relevant dynamic state/vertex-input/storage-buffer facts, glTF `KHR_lights_punctual` conventions, Unity/Unreal editor lighting/shadow/light-authoring behavior, with URLs and access dates), a concrete option comparison/recommendation per decision area in the spec's Architecture approval boundary (renderer ownership/module and the fate of the sample orchestration; pass orchestration and synchronization ownership; vertex streams, normals, per-entity transforms and mirrored-transform culling; output convention and the preserved entity-id output; the shading-input source before M20; the light component model/placement/direction/limits/schema; authoring surface, viewport representation and undo; shadow resources and bias; validation/measurement and the sample-regression policy), behavioral/lifetime contract, exact approval receipt and faithful owning plan/task/ADR amendments (a new ADR for the renderer and the lighting/scene contract at least; ADR-0003/0009/0010/0018 amendments as approved). No source/test implementation, prototype, dependency integration, fake measurements or execution of T001 in this invocation.
  Read: common read set; plan Fresh-session recovery, T000 decision packet and Conditional implementation boundaries; research.md; `engine/lighting`, `engine/shadows`, `engine/materials`, `engine/render_graph`, `engine/rhi` (`device.hpp`, `command_list.hpp`, `descriptor.hpp`, `pipeline.hpp`) and its Vulkan backend, `shaders/textured_mesh.*`, `light_culling.comp.slang`, `shadow_depth.vert.slang`, `editor_viewport.*`, `samples/lighting_demo/main.cpp`, `editor/main.cpp`, `editor/viewport_panel.*`, `editor/inspector_panel.*`, `editor/edit_history.*`, `editor/entity_ops.*`, `engine/scene/src/component_serialization.cpp`, `engine/ecs/include/aurore/ecs/components.hpp`, `engine/assets/include/aurore/assets/mesh_asset.hpp`; ADR-0003/0006/0009/0010/0017/0018/0019; specs 0006-0009 research and the 0018/0019/0020 delivered evidence; KI-0001/0003/0004/0005/0008/0012/0015, TD-0001/TD-0002. Focused current-path read set, not a historical task scan.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, cost hypotheses (unmeasured), revisit criteria and a real later measurement scenario where relevant; concrete affected files/interfaces/ownership and any ADR amendments are enumerated; every public RHI/API, shared-renderer-ownership and scene-schema change and any new dependency is called out as its own approval; the human's actual explicit approval of each material choice (and exact dates/accepted/rejected scope/source) is recorded; spec/plan/task read sets and behavioral test contracts for T001-T006 are reconciled without erasing IDs or criteria.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC's exact commands and actual current-head documentary CI. An approval alone does not prove a runtime result. No engine or GUI test pass is claimed.
  Approval gate: REQUIRED before T001+. If the proposal is declined/deferred or partly approved, keep T000 `[!]` with the exact unanswered decision/unblock condition; do not silently pick an alternative or proceed. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned documentation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the reusable scene renderer core.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R3 (resource ownership only), R7-R8; approved T000 renderer ownership, pass orchestration, per-view state and RHI/API policy.
  Scope: only the approved renderer module/interface, per-view lighting state and its owner, the pass orchestration extracted from the sample capability, the light-array/cascade/cluster input construction and the CPU-testable logic, the approved RHI/API change (if any) with its Vulkan implementation, and migration of the callers T000 names. No editor viewport change, light component, UI or shadows beyond what the approved ownership needs.
  Read: common read set; T000 receipt and the approved ADR; the engine/RHI/shader/sample sources T000 lists.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum the CPU-testable logic is covered as behavior, any RHI change is exercised by the real backend and every affected sample still runs as the approved regression policy requires, and no GPU resource leaks on failure or teardown.
  Validation: V-CODE with the behavioral tests plus applicable sanitizer checks (GPU-resource ownership), an affected-sample smoke on real validation-enabled hardware, and broadened local checks recorded with their reason when the RHI changes; no GUI claim without V-GUI.
  Approval gate: T000 approval and verified delivery required; any RHI/API/ownership change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Draw the editor viewport with the scene renderer (lit, unshadowed).
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2, R6-R8; approved T000 geometry path, shading-input source, output convention and default-light policy.
  Scope: only the editor viewport migration to the approved renderer for lit meshes: normals for every drawn mesh, the approved per-entity transform and vertex-stream path, front-face handling for mirrored transforms, the approved shading-input source and output convention, the preserved entity-id output and picking, and removal of the flat `editor_viewport` path it replaces. No light component, UI or shadows. Migrate every caller; no shims.
  Read: common read set; T000 receipt; T001 contracts; `editor/viewport_panel.*`, `editor/main.cpp`, `shaders/editor_viewport.*`, picking (ADR-0017) sources, `engine/assets` mesh sources.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum every drawn mesh (cube, sphere, imported sub-meshes, a mirrored node) shades per the approved lights with no inside-out surface, picking still returns the same entity, and the unresolved-reference/sub-mesh behavior is unchanged.
  Validation: V-CODE with behavioral tests plus actual V-GUI scenarios 1 and 5 (picking, framing, resize/minimize) with clean inspected logs.
  Approval gate: T000 approval and verified delivery required; stop for newly needed RHI/ownership/schema/dependency change rather than infer permission.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Implement light components and scene persistence.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R4, R7-R8; approved T000 light component model, placement, direction derivation, limits and schema form; ADR-0009 and any approved amendment.
  Scope: only the approved light component(s) and their serialization, the registry/placement and dependency consequences, and CPU behavioral tests (round-trip, absent entries, old files, invalid values); no editor UI. A schema/version change that T000 did not approve returns to human disposition.
  Read: common read set; T000 receipt and ADR amendments; `engine/ecs`, `engine/scene/src/component_serialization.cpp`, `tests/test_component_serialization.cpp`, `tests/test_scene_save_load.cpp`.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum lights round-trip with identical parameters, a scene file without lights loads unchanged, invalid or out-of-range values are rejected per the approved policy without a crash, and light entities are saved by the existing entity enumeration rule.
  Validation: V-CODE with the behavioral tests; no GUI claim without V-GUI.
  Approval gate: T000 approval and verified delivery required; stop for a schema/ownership change not approved.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Implement editor light authoring.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R2, R4-R8; approved T000 authoring surface, viewport representation, undo integration and the light registry feeding the renderer.
  Scope: only the approved create/inspect/edit/duplicate/delete of lights with undo/redo and selection integration, the approved viewport representation and picking rule, and the per-frame feed of authored lights to the renderer, with CPU behavioral tests for the non-ImGui parts. Migrate every affected call site. No new history model beyond the approved entry type.
  Read: common read set; T000 receipt; T001-T003 contracts; `editor/inspector_panel.*`, `editor/hierarchy_panel.*`, `editor/menu_bar*`, `editor/entity_ops.*`, `editor/edit_history.*`, `editor/selection_state.*`, `editor/viewport_panel.*`.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum a created light is an undoable entity that shades the scene, a parameter drag is one undo step that restores the exact values, duplicate/delete follow the approved rules, a failed operation changes nothing, and selection/history/scene-epoch contracts hold.
  Validation: V-CODE with behavioral tests plus actual V-GUI scenarios 1, 2 and 4 with clean inspected logs.
  Approval gate: T000 approval and verified delivery required; stop for newly needed model/ownership/public-API/dependency change.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Implement directional shadows in the editor.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R3, R6-R8; approved T000 shadow resources, cascade fitting, bias and no-directional behavior; KI-0005.
  Scope: only the approved shadow integration for the directional light in the editor and its resource-ownership/state contract; no point/spot shadows. Any RHI change T000 did not approve returns to human disposition.
  Read: common read set; T000 receipt; T001-T004 contracts; the renderer module, `shaders/shadow_depth.*`, `engine/shadows`, `editor/` integration.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum cascade fitting inputs for the editor camera are covered as behavior, shadows are visible live on and between meshes, and resize/minimize/teardown leave no validation error or leaked resource.
  Validation: V-CODE with behavioral tests plus actual V-GUI scenarios 3 and 5 with clean inspected logs; applicable sanitizer checks recorded with reason.
  Approval gate: T000 approval and verified delivery required; stop for an unapproved renderer/RHI change.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T006 — Prove complete real-editor lit-scene and persistence acceptance.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R1-R8, especially R8; T000 approved behavior and measurement policy; T001-T005 delivered implementation.
  Scope: actual full live GUI/log matrix, required behavioral regressions, the approved measurements and bounded corrections to the approved feature only. No new mechanism, scope expansion or unrelated polish. A missing hardware/UI/scenario/evidence prerequisite remains pending with its exact unblock condition.
  Read: common read set; complete plan V-CODE/V-GUI protocols; T000 approved contract/receipt; T001-T005 evidence and current affected paths; native developer/runtime/validation procedure.
  Acceptance: all six V-GUI scenarios and R1-R7 outcomes pass on the actual editor/hardware, including M16-M18 regression, with full logs clean except explicitly expected diagnostics. Required behavioral tests and applicable quality checks pass without suppression. Record only actual measurements; missing evidence is not green.
  Validation: execute exact V-CODE and complete V-GUI 1-6 with real recorded environments and inspected native logs; review acceptance against each requirement and the approved contract. Full CI cannot replace live GUI evidence.
  Approval gate: no new architecture or validation waiver implied; changes to approved behavior or missing-scenario disposition require actual human approval. Failure blocks acceptance rather than narrowing tests.
  Evidence: pending; retain requirement-to-scenario/test mapping, commands/dates/revisions/environment/GPU-driver/display scale, observed results and complete logs, independent review and delivery record.
  PR: pending actual owned acceptance PR; declare real number/URL before final CI.
  Publication: pending; feature closure remains T007 even after this task's verified acceptance.

- [ ] T007 — Converge M19 and prepare the next approved M20 bundle.
  Depends on: T006
  Requirements: spec.md R10 and Feature exit criteria; all R1-R8 acceptance; constitution applicable DoD; ADR-0016 and the owning MILESTONES M20 reservation.
  Scope: explicit Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final observed feature rollups/checkpoint/evidence, meaningful human self-demo, and preparation of the real next bundle from the approved M20 / Phase 12d-materials reservation as a documentation-only handoff with its own first research/human architecture task. No M20 engine/editor implementation, unselected architecture approval or invented stage/priority.
  Read: common read set; complete delivered 0021 spec/plan, task evidence and research/accepted ADRs; actual affected code/tests and T006 live evidence; constitution DoD; approved M20 scope in ROADMAP/MILESTONES/FEATURES and ADR-0016; task template and recovery/delivery protocol; the delivered 0020 T005 handoff (this bundle) as the pattern.
  Acceptance: no missing R1-R8 implementation, stale callers, unapproved design drift, untested behavioral boundary, unsafe lifetime, unfinished scaffold or acceptance gap; applicable DoD and independent convergence review recorded; global owners reflect observed M19 delivery and the selected next bundle; the next bundle is complete/readable/recoverable with a deterministic first research/approval task, not a nonexistent link or blanket approval; exact real-editor demo instructions without promising unbuilt features.
  Validation: documentary requirement/ADR/source/test/evidence convergence plus V-DOC; run V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the approved M20 reservation determines successor identity/scope; new M20 data-format/GPU-layout/texture-lifetime designs remain future explicit human approvals. No product stage is inferred and no M20 task executes here.
  Evidence: pending; record dated requirement-to-code/test/live/ADR/DoD mapping, review dispositions, demo instructions, successor read set/task handoff and final commands/results.
  PR: pending actual owned convergence/handoff PR; declare real number/URL before final CI.
  Publication: pending until MERGED; M19 is not COMPLETE until all required convergence/DoD and verified terminal delivery exist.
