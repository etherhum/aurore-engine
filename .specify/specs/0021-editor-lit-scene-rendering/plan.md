# Plan: 0021 - Editor lit scene rendering

Status: DRAFT (2026-10-16) — PREPARED, not started. Nothing here is approved design: it is the execution frame and the T000 decision packet. T001-T006 cannot start until T000's actual architecture approval is recorded and its delivery verified.

## Authority and starting boundary

[Spec](spec.md) owns R1-R10; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the product-priority amendment. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-10-16 source baseline and unselected alternatives. This bundle was prepared by 0020:T005's handoff duty from the approved M19 reservation; Main owns global-document integration.

It builds on delivered contracts: the sample lighting capability (`engine/lighting`, `engine/shadows`, `engine/materials`, `engine/render_graph`, `shaders/textured_mesh.*`, `shaders/light_culling.comp.slang`, `shaders/shadow_depth.vert.slang`, orchestrated only in `samples/lighting_demo`), the RHI contracts of [ADR-0003](../../../docs/decisions/ADR-0003-renderer-rhi-abstraction.md) and [ADR-0006](../../../docs/decisions/ADR-0006-render-graph-synchronization.md), `MeshAsset` with sub-meshes, nodes and the optional `attribute_buffer` ([ADR-0019](../../../docs/decisions/ADR-0019-project-assets-static-import.md)), the scene serialization contract ([ADR-0009](../../../docs/decisions/ADR-0009-scene-serialization-hierarchy.md)), the viewport picking contract with the entity-id target ([ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md)) and the editor-local `EditHistory`/`entity_ops` ([ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md)). It must not weaken them.

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment). A missing/unmerged predecessor keeps that task selected. M18's terminal delivery (the PR that carries 0020:T005 and this bundle) must be verified first.
3. Create the ordinary owned **0021:T000** branch; reconcile only observed M18 `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only first-incomplete **0021:T000**: research, present options, record the human decision. If no decision is available, stay at T000 with its exact unanswered questions. If approved now, finish/deliver T000 and stop; T001 belongs to a later `/next`.

## T000 decision packet and architecture gate

Minimum packet, based on actual source and official references rather than guesses (the research file lists the facts and the unselected options per area; T000 re-verifies them against the then-current source):

- **Renderer placement and ownership.** Where the reusable scene renderer lives relative to ADR-0003's Renderer layer, the umbrella target and the module dependency rules; whether `samples/lighting_demo` (and the other lit samples) migrate onto it or stay as they are; who owns the cascade, culling and colour passes and the device-global light/shadow/cluster resources; the shape of the public interface (inputs: scene view, camera, lights, meshes; outputs: colour and entity-id targets).
- **Passes and synchronization.** Render-graph passes versus a direct command sequence for shadow cascades, light culling and the viewport colour pass; the compute-to-fragment barrier the graph does not model; the KI-0003 owner/initial-and-final-state contract that a shadow/culling pass feeding the viewport triggers; resize/minimize behavior of every new target (KI-0015).
- **Geometry path.** The second vertex-stream bind (a public `CommandList` change, ADR-0003 gate) versus alternatives; normals for the built-in cube/procedural meshes; per-entity matrix delivery given the full 128 B push-constant range (KI-0004); back-face culling and front-face handling for negative-determinant transforms (two pipeline variants versus dynamic state); sub-mesh and unresolved-reference behavior preserved.
- **Shading inputs.** The output/target format and colour-space convention (tonemap, gamma, the sRGB or UNORM target shown through ImGui), the combined colour plus entity-id output and the picking contract, and what supplies albedo/roughness/metallic for editor entities before M20 (`DemoColor`, a default material or a per-entity value) without creating persistent materials.
- **Lights and schema.** The light component(s), their module and dependency placement (`ecs` does not depend on `lighting`), how a directional light's direction derives from the transform, limits (64 lights today), behavior with zero directional lights, light slots/dense-array rebuild, and the scene serialization form (an additive optional registry entry per ADR-0009's amendment versus a version change); old scenes must load unchanged.
- **Authoring and history.** Hierarchy/menu creation, Inspector fields, viewport representation and whether lights are pickable (ADR-0017 reads the entity-id target), duplicate/delete behavior, the history entry type for parameter edits with drag coalescing, byte accounting, handle rewriting and replay (ADR-0018 caps).
- **Shadows.** Use of the device-global 4-layer 2048 cascade map for the single directional shadow caster, cascade fitting to the editor camera, bias (KI-0005), the documented limit for future multi-view use (M21) and any RHI change this needs.
- **Validation.** The test contract for the CPU-testable parts, shader port/reflection checks, the live protocol, regression policy for the existing lit samples, and the measurement scenarios for the DoD benchmark duty (frame/GPU time, memory) as unmeasured hypotheses with real later scenarios.
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0003/0006/0009/0010/0017/0018/0019. Keep generic engine APIs free of editor concepts. Give every mutation and resource exactly one owner. Any dependency is its own approval.
- Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area, in plain product terms (the human asked for plain-language explanations of the catalog and importer questions in 0020:T000 and delegated the engineering choice to "what a real engine like Unity or Unreal does").

**Gate:** T001-T006 cannot start until T000's actual architecture approval, plan amendments, concrete affected-file/read-set lists and behavioral test contracts are recorded and T000 delivery is verified. If an approved approach does not fit a bounded task, revise the decomposition under the repository task protocol; do not hide new systems in a later task. No source implementation or prototype belongs to T000.

## Conditional implementation boundaries

Candidate decomposition; each section becomes binding only through T000's approval and may be re-split by it.

### T001 — Scene renderer core

The approved renderer module/interface, per-view lighting state and its owner, the pass orchestration extracted from the sample capability, light-array construction and the CPU-testable logic (dense array building, cascade/cluster inputs, determinant-based culling selection if approved), with the approved RHI/API change if any, and migration of the callers the approved design names. Candidate touch points: a new or extended engine module, `engine/rhi` (only if approved), `shaders/`, `tests/`.

### T002 — Lit editor viewport

The editor viewport drawn by the approved renderer for meshes without shadows: normals for every drawn mesh, the approved geometry/transform path, front-face handling, the approved shading-input source, the output convention and the preserved entity-id output, replacing the flat `editor_viewport` pipeline. Candidate touch points: `editor/viewport_panel.*`, `editor/main.cpp`, `shaders/editor_viewport.*` or its replacement, `engine/assets` (built-in normals), `tests/`. A default light for scenes without authored lights is a T000 decision.

### T003 — Light components and persistence

The approved light component(s), their serialization (round-trip, absent entries, old files) and the registry/placement consequences; no editor UI beyond what tests need. Candidate touch points: `engine/ecs` or the approved module, `engine/scene/src/component_serialization.cpp`, `tests/`.

### T004 — Editor light authoring

Create/inspect/edit/duplicate/delete lights with undo/redo and selection integration, the approved viewport representation, light registry feeding the renderer each frame. Candidate touch points: `editor/inspector_panel.*`, `editor/hierarchy_panel.*`, `editor/menu_bar*`, `editor/entity_ops.*`, `editor/edit_history.*`, `tests/`.

### T005 — Directional shadows in the editor

The approved shadow integration for the directional light in the editor (cascade fitting to the editor camera, bias, no-directional behavior) and the approved resource ownership/state contract. Candidate touch points: the renderer module, `shaders/shadow_depth.*`, `editor/`, `tests/`.

### T006 — Live acceptance

The complete live matrix below with real logs and the required behavioral regressions. Bounded corrections only; no new mechanism.

### T007 — Convergence and next reservation

Code vs Spec vs Plan vs Tasks/ADRs and the full DoD, the self-demo and the documentation-only 0022 (M20 / Phase 12d-materials) bundle with its own research/approval first task. The handoff must carry the consequences M19 leaves for M20 (the approved shading-input source versus persistent materials, per-primitive materials, tangents/UV use, sRGB versus linear maps and the renderer's material binding).

## Validation protocols

These are required future execution commands/scenarios, **not results observed by this preparation**. Record actual environment/tool prerequisites and every nonzero exit; missing UI/GPU/tool/evidence stays pending.

### V-DOC — Documentation and readiness

From the repository root, after integration/reconciliation:

```powershell
pwsh -NoProfile -File scripts/test_project_state.ps1
pwsh -NoProfile -File scripts/test_ci_change_scope.ps1
pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json
pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -Json
```

Expect native zero exits, passing fixtures and consistent selected-task/dependency/approval/checkpoint state. Review local Markdown targets and cross-document IDs/stage order against their owners. Obtain actual current-head documentary CI scope/state/quality-gate; engine/analysis/format jobs are NOT APPLICABLE/skipped only for a truly documentation-only delta.

### V-CODE — Behavioral and applicable quality checks

Routine source tasks use one relevant local Debug preset, affected behavioral tests and the task's actual changed-path editor smoke in the [native developer environment](../../../docs/setup/toolchain.md#exact-quality-commands):

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (GPU-resource ownership, shader permutations and an RHI change are such risks; an RHI change also affects the Vulkan backend and every sample, so broaden to the samples that use it), recording the reason. Full current-head protected CI still runs the six presets, Tidy, Format and mandatory state/scope/gate. Add behavioral tests for the CPU-testable parts (light serialization round-trip and old-file loading, light array construction, history coalescing, culling selection); source scans, constant/default assertions or mocks do not prove behavior. GUI-only and shader-output behavior is V-GUI.

### V-GUI — Real editor scenarios and logs

From the repository root in the documented developer/runtime environment, launch `& .\build\msvc-debug\editor\aurore_editor.exe [--project <dir>]` on real Vulkan hardware with validation enabled (use temp project copies so the repository is not written). Record revision, build, GPU/driver, OS, display scale, rendered extent, project folder and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Matrix:

1. Lit shading: the default scene and an imported model (including the `nested_nodes.gltf` mirrored node and the multi-sub-mesh models) are shaded by the lights, no mesh looks inside-out, surfaces face lights correctly, and meshes without authored normals follow the approved normals policy.
2. Light authoring: create a directional and a point light from the editor, edit color/intensity/range/transform and see the shading change; rename, select, duplicate, delete; one Undo per drag gesture and Redo restore the parameters exactly.
3. Shadows: the directional light's shadows appear on and between meshes, move with the light, the cascades transition without visible seams under the approved bias, and the no-directional-light behavior matches the approved policy.
4. Persistence: save, quit, relaunch with the same `--project`, load: the same lights with identical parameters and the same shading; an older scene without lights loads unchanged under the approved default; unresolved mesh references and lights coexist.
5. Regression: viewport picking (including the approved light picking rule), gizmos, framing, import, duplicate, undo/redo, File/Edit menus, resize, three minimize/restore cycles and display-scale behavior as the M16-M18 matrices; the existing lit samples run as the approved regression policy requires.
6. Measurement: the approved frame-time/GPU-time/memory scenarios, recorded with the exact environment (only what is actually measured).

Expected: all R1-R7 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate failure diagnostics are retained and identified. Report only measurements actually performed.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Record dates, revision/environment, exact commands/scenarios, observed outcomes and approvals/reviews concisely. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, reviewed head, merge commit, CI run id) is folded in by the next ordinary task's PR, never a bookkeeping PR, receipt, release or direct main write.
