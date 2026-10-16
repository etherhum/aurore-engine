# Architecture map

Updated: 2026-10-06 — navigation reconciled to existing implementation and
approved decisions under the user-authorized architectural audit. This is
an index, not a second specification, approval record, or completion ledger.
Navigation amended: 2026-10-09 — current source, bounded graph/viewport
evidence and cache/GPU lifetime links; no new status or requirements owner.

## Read the owning contract

| Boundary | Durable decision / current constraint |
|---|---|
| Language/platform, build/dependencies | [ADR-0001](../decisions/ADR-0001-cpp-standard-and-platform.md), [ADR-0002](../decisions/ADR-0002-build-and-dependencies.md), [toolchain](../setup/toolchain.md) |
| Renderer -> API-neutral RHI -> Vulkan | [ADR-0003](../decisions/ADR-0003-renderer-rhi-abstraction.md); isolated editor-native bridge in [ADR-0010](../decisions/ADR-0010-editor-architecture.md) |
| Graph vs device/upload/viewport synchronization | [ADR-0006](../decisions/ADR-0006-render-graph-synchronization.md), including supported writer-then-reader domain and approval boundary; [KI-0003](../known-issues.md#ki-0003--out-of-graph-swapchain-and-upload-synchronization) |
| Slang compilation/reflection | [ADR-0007](../decisions/ADR-0007-shader-language.md): explicit C++ layouts validated, not generated; Release build outputs, Debug subprocess reload |
| Entity storage / component ownership | [ADR-0008](../decisions/ADR-0008-ecs-storage.md): sparse sets, generation handles, single-threaded iteration |
| Hierarchy / scene file format | [ADR-0009](../decisions/ADR-0009-scene-serialization-hierarchy.md): paired hierarchy, explicit JSON registry, file-local IDs |
| Editor executable / inspector | [ADR-0010](../decisions/ADR-0010-editor-architecture.md): ImGui + ImGuizmo, separate inspector registry |
| Asset UUID / sidecar / MeshRenderer | [ADR-0011](../decisions/ADR-0011-asset-identity.md): preserve sidecars; explicit source loading; M14 workflow human-confirmed in T011 |
| CPU asset-cache entries vs Device GPU allocations / teardown | [ADR-0003 ownership contract](../decisions/ADR-0003-renderer-rhi-abstraction.md#resource-ownership-and-teardown); [KI-0010](../known-issues.md#ki-0010--mesh-reference-resolution-is-session-scoped) |
| AI/tool portability, task resumption and CI delivery | [ADR-0005](../decisions/ADR-0005-ai-workflow.md), [ADR-0012](../decisions/ADR-0012-resumable-task-protocol.md), [ADR-0014](../decisions/ADR-0014-ci-task-delivery.md), [ADR-0015](../decisions/ADR-0015-single-pr-task-delivery.md): draft/final applicable CI and governed merge/cleanup; one PR per task; delivery is the MERGED PR on protected main plus a one-line ledger record (no evidence release since 2026-10-15; earlier `evidence-*` releases are historical). Verify with `gh pr view`/`gh run list` before refreshing Git snapshots in the next ordinary task PR. Owning approval/evidence remains in 0017. |
| Physics backend and approved integration | [ADR-0004](../decisions/ADR-0004-physics-backend.md) selects Jolt; [ADR-0013](../decisions/ADR-0013-physics-foundation-integration.md) indexes T001's policies. [Jolt-free interface](../../engine/physics/include/aurore/physics/physics_backend.hpp) wraps [private backend](../../engine/physics/jolt/src/jolt_physics_backend.cpp), shared registration leases and independent worlds/workers. [ECS components](../../engine/ecs/include/aurore/ecs/components.hpp) and [sample-local PhysicsSync](../../samples/physics_demo/physics_sync.cpp) keep runtime IDs outside components/serialization. Actual physics_demo/live acceptance is delivered in T006/PR#84; final M15 convergence and protected publication are COMPLETE through PR#85 and [verified terminal evidence](https://github.com/etherhum/aurore-engine/releases/tag/evidence-0015-T007), recorded in the [0015 ledger](../../.specify/specs/0015-physics-foundation/tasks.md). This is not a playable controller. |
| Scene-authoring priority and remaining design gates | [ADR-0016](../decisions/ADR-0016-scene-authoring-priority.md), [approved milestone queue](../../MILESTONES.md#approved-scene-authoring-queue-2026-10-13), [0018 spec](../../.specify/specs/0018-editor-viewport-selection/spec.md) and task ledger: selection/default layout, essentials, project assets/import, lit editor, PBR assets, browser/placement, HDR skylight, spotlights, collision authoring and persistent reference scene precede controller. Product order alone never supplies technical approval; the first picking gate is now explicitly accepted in ADR-0017 below. Remaining future ownership/API/asset/scene/renderer designs still require their own gates; reserved IDs are not implemented modules. |
| Approved viewport picking extension | [Accepted ADR-0017](../decisions/ADR-0017-viewport-picking.md), [exact T001 receipt](../../.specify/specs/0018-editor-viewport-selection/tasks.md#t001-architecture-approval-receipt-2026-10-13) and owning ledger: M16/0018 is COMPLETE (verified 2026-10-15): shared authority, bounded integer auxiliary rendering/readback, the same-draw full-handle ID image with submission-gated metadata and guarded old-texel read, image-local click routing, fresh dock layout and live acceptance are delivered. Main retains scene/generation/intent authority. No automated CI GPU acceptance is inferred. Asset/ECS/Scene and dependency/queue ownership stay unchanged. |
| Approved authoring-essentials design (names, duplicate, history, framing) | [Accepted ADR-0018](../decisions/ADR-0018-editor-authoring-essentials.md) with dated amendments in [ADR-0009](../decisions/ADR-0009-scene-serialization-hierarchy.md), [ADR-0010](../decisions/ADR-0010-editor-architecture.md) and [ADR-0011](../decisions/ADR-0011-asset-identity.md); [exact T000 receipt](../../.specify/specs/0019-editor-authoring-essentials/tasks.md#t000-architecture-approval-receipt). Persistent names ([`ecs::Name`/`normalize_name`](../../engine/ecs/include/aurore/ecs/name.hpp), the optional `"Name"` [registry entry](../../engine/scene/src/component_serialization.cpp), [editor name operations](../../editor/entity_name.cpp)) are implemented by 0019:T001 (validated awaiting delivery, PR#95; [ledger](../../.specify/specs/0019-editor-authoring-essentials/tasks.md#atomic-tasks)); duplicate, history and framing (T002-T005) are unstarted; the 256-entry/~16 MiB history bound and 1.15 framing margin are unmeasured. |
| Approved project assets and static glTF import design | [Accepted ADR-0019](../decisions/ADR-0019-project-assets-static-import.md) (2026-10-15) with dated amendments in [ADR-0001](../decisions/ADR-0001-cpp-standard-and-platform.md), [ADR-0009](../decisions/ADR-0009-scene-serialization-hierarchy.md), [ADR-0010](../decisions/ADR-0010-editor-architecture.md) and [ADR-0011](../decisions/ADR-0011-asset-identity.md); [exact T000 receipt](../../.specify/specs/0020-project-assets-static-import/tasks.md#t000-architecture-approval-receipt). Project folder with a derived sidecar catalog, built-in cube id, model asset with sub-mesh table/split vertex streams/node hierarchy, OS file dialogs, File/Edit menu bar, eager resolution that keeps unresolved references. **Implemented (M18, T001-T004 delivered; T005 convergence on PR#111):** 0020:T001 (PR#104): [`Project`](../../engine/assets/include/aurore/assets/project.hpp), [`AssetCatalog`](../../engine/assets/include/aurore/assets/asset_catalog.hpp), [`AssetManager::resolve/resolve_path/register_builtin_mesh`](../../engine/assets/include/aurore/assets/asset_manager.hpp), the cube's [built-in id](../../editor/builtin_assets.hpp) and the [Sandbox project](../../projects/Sandbox/aurore.project.json); 0020:T002 (PR#105): the static glTF importer with sub-mesh table, normal/UV attribute stream and node list; 0020:T002a (PR#106): [`platform::open_file_dialog/save_file_dialog`](../../engine/platform/include/aurore/platform/file_dialog.hpp) (Windows Common Item Dialog); 0020:T002b (PR#107): the editor's File/Edit [menu bar](../../editor/menu_bar.hpp) routed to the existing operations; 0020:T003 (PR#108): the editor opens one project per process ([`--project`](../../editor/editor_args.hpp), default Sandbox) and resolves scene mesh references through the catalog ([`resolve_mesh_references`](../../editor/asset_resolution.hpp)); unresolved ids keep their entities and references, are logged once and counted in the Scene panel, and a loaded scene no longer gets default cubes; 0020:T003a (PR#109): `File > Import Mesh...` ([`import_model`](../../editor/asset_import.hpp), [`AssetManager::import_project_mesh`](../../engine/assets/include/aurore/assets/asset_manager.hpp), [`inspect_gltf_model`](../../engine/assets/include/aurore/assets/gltf_mesh_importer.hpp), [`EditHistory::insert_subtree`](../../editor/edit_history.hpp)) validates a glTF first, imports it in place or copies it into `Assets/Models/<stem>/` (never overwriting), writes the sidecar and catalog entry and places the node hierarchy as one undoable entry; a refused file changes nothing and the Scene panel shows the cause; 0020:T004 (PR#110): the complete live acceptance on the real editor with the logs inspected. The editor viewport is still unlit and position-only (the attribute stream is stored but nothing binds it): lighting is the prepared [0021 bundle](../../.specify/specs/0021-editor-lit-scene-rendering/spec.md) (M19, DRAFT, no design approved). [KI-0010](../known-issues.md#ki-0010--mesh-reference-resolution-is-session-scoped) is mitigated for the editor; its residual (session-scoped procedural ids in samples, no unload) stays. |

## Module dependency map

These are direct internal links in the existing CMake targets, not a new
layering proposal; follow each module's CMake file for external dependencies.
`aurore_engine` is the [umbrella consumer target](../../engine/CMakeLists.txt).

| Module | Direct internal dependencies |
|---|---|
| [core](../../engine/core/CMakeLists.txt) | none |
| [platform](../../engine/platform/CMakeLists.txt) | core |
| [physics](../../engine/physics/CMakeLists.txt) | core; Jolt::Jolt private, no ECS/RHI dependency; public Jolt-free interface, private real solver/registration/world/body ownership |
| [rhi](../../engine/rhi/CMakeLists.txt) | core; Vulkan implementation is under `rhi/vulkan` |
| [render_graph](../../engine/render_graph/CMakeLists.txt) | rhi |
| [shader_system](../../engine/shader_system/CMakeLists.txt) | core |
| [materials](../../engine/materials/CMakeLists.txt) | core, rhi, shader_system, render_graph |
| [lighting](../../engine/lighting/CMakeLists.txt) / [shadows](../../engine/shadows/CMakeLists.txt) | core, rhi, render_graph |
| [assets](../../engine/assets/CMakeLists.txt) | core, rhi |
| [ecs](../../engine/ecs/CMakeLists.txt) | core, materials, assets, physics for approved MotionType; no direct rhi/render_graph dependency |
| [scene](../../engine/scene/CMakeLists.txt) | core, ecs |
| [editor](../../editor/CMakeLists.txt) | aurore_engine; tool-local ImGui/ImGuizmo |

ECS's mesh/material observer values do not own GPU allocations.
[AssetManager](../../engine/assets/include/aurore/assets/asset_manager.hpp)
owns CPU cache entries; [Device/backend teardown](../../engine/rhi/vulkan/src/vulkan_device.cpp)
owns GPU records and remaining allocation destruction. Follow
[ADR-0003](../decisions/ADR-0003-renderer-rhi-abstraction.md#resource-ownership-and-teardown)
for lifetime discipline; cache destruction is not GPU unload. Scene files
remap entity identities rather than persisting runtime handles. This map
changes no allocator/memory model, file format, or threading policy.

## Implementation and evidence entry points

These links locate the owning implementations and existing evidence, not
claims that tests or live scenarios were rerun during reconciliation.

| Concern | Source / test / durable evidence |
|---|---|
| Runtime Vulkan declaration and frame primitives (distinct from SDK) | [instance](../../engine/rhi/vulkan/src/vulkan_instance.cpp), [device features](../../engine/rhi/vulkan/src/vulkan_device_selection.cpp), [frame context](../../engine/rhi/vulkan/src/vulkan_frame_context.cpp); [M2 requirements/evidence](../../.specify/specs/0002-vulkan-rhi/tasks.md) |
| Graph compile/playback and supported access shapes | [compiler](../../engine/render_graph/src/render_graph.cpp), [CPU graph tests](../../tests/test_render_graph.cpp); [M3 as-built boundaries](../../.specify/specs/0003-rendering-foundation/plan.md#as-built-t005t014-2026-08-25) |
| Manual viewport attachment-to-ImGui handoff / safe teardown | [viewport](../../editor/viewport_panel.cpp), [editor frame/teardown](../../editor/main.cpp); [0012 T003 dated approval/as-built evidence](../../.specify/specs/0012-editor-shell/tasks.md), [ADR-0010 provenance](../decisions/ADR-0010-editor-architecture.md#viewport-deviation-and-approval-boundary) |
| Bounded integer attachment and synchronous pixel-readback capability | [Vulkan-free descriptor](../../engine/rhi/include/aurore/rhi/command_list.hpp), [Device contract](../../engine/rhi/include/aurore/rhi/device.hpp), [private backend transaction](../../engine/rhi/vulkan/src/vulkan_device.cpp); [0018:T003 evidence/limits](../../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks), [ADR-0017 ownership](../decisions/ADR-0017-viewport-picking.md#resource-and-transition-ownership). No editor picking or CI GPU assertion. |
| Real full-handle viewport mesh path | [Viewport draw/image/frame admission](../../editor/viewport_panel.cpp), [Main submission boundary](../../editor/main.cpp), [editor-only ID fragment](../../shaders/editor_viewport.frag.slang); [0018:T003a real GPU/source/evidence](../../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks). Same geometry/color draw, original full handles, true null versus unavailable, last submitted logical frame before overwrite. |
| Image-local click routing to the shared selection | [Pure half-open mapping/admission and intent-before-read application](../../editor/viewport_pick.cpp), [image-item capture and gizmo ownership](../../editor/viewport_panel.cpp), [gizmo hover/use result](../../editor/gizmo.cpp), [Main pick order](../../editor/main.cpp); [CPU boundary tests](../../tests/test_editor_viewport_pick.cpp); [0018:T004 evidence](../../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks). |
| Fresh dock layout without overwriting user layouts | [Pure fresh-settings detection](../../editor/dock_settings.cpp), [DockBuilder initial arrangement](../../editor/dock_layout.cpp), [Main once-only wiring](../../editor/main.cpp); [CPU tests](../../tests/test_editor_dock_settings.cpp); [0018:T005 evidence](../../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks). Existing ini files are never replaced; no reset feature. |
| Minimize-safe swapchain/frame lifecycle | [Swapchain recreate deferral](../../engine/rhi/vulkan/src/vulkan_swapchain.cpp), [needs-recreation and fence-reset-after-acquire](../../engine/rhi/vulkan/src/vulkan_device.cpp), [frame fence split](../../engine/rhi/vulkan/src/vulkan_frame_context.cpp); [KI-0015](../known-issues.md#ki-0015--editor-minimize-creates-a-zero-extent-swapchain-with-validation-errors), [0018:T006 evidence](../../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks). Internal backend only; no public RHI change. |
| Authoring essentials as built (names, frame selection, duplicate, undo/redo) | [`ecs::Name`/`normalize_name`](../../engine/ecs/include/aurore/ecs/name.hpp) and the optional `"Name"` registry entry ([serialization](../../engine/scene/src/component_serialization.cpp)); [`MeshBounds` on `MeshAsset`](../../engine/assets/include/aurore/assets/mesh_asset.hpp) and [framing](../../editor/frame_selection.cpp); [entity operations, snapshots and slot placement](../../editor/entity_ops.cpp); [bounded linear `EditHistory`](../../editor/edit_history.cpp) wired into [Hierarchy](../../editor/hierarchy_panel.cpp), [Inspector](../../editor/inspector_panel.cpp), [gizmo](../../editor/gizmo.cpp) and [Main](../../editor/main.cpp); CPU tests `test_name`, `test_editor_entity_name`, `test_mesh_bounds`, `test_editor_frame_selection`, `test_editor_entity_ops`, `test_editor_edit_history`; [0019 ledger](../../.specify/specs/0019-editor-authoring-essentials/tasks.md#atomic-tasks) (live evidence in T001-T006). Editor-local; the only public engine additions are `Name` and `MeshBounds`; the history is never persisted. |
| Deferred GPU deletion vs CPU asset cache | [CPU deletion-queue tests](../../tests/test_deletion_queue.cpp), [CPU observer-lifetime stand-in tests](../../tests/test_deferred_destruction.cpp) (not live GPU teardown proof), [cache implementation](../../engine/assets/src/asset_manager.cpp), [backend resource teardown](../../engine/rhi/vulkan/src/vulkan_resources.cpp); [TD-0002 resolution](../technical-debt.md#td-0002--bindless-descriptor-slot-reuse-vs-in-flight-command-buffers) |

## State, evidence, and revisitation

- [PROJECT_STATUS](../../PROJECT_STATUS.md) owns the active checkpoint;
  [MILESTONES](../../MILESTONES.md) owns bundle/closure evidence.
  M14's full live/cache workflow is human-confirmed on 2026-10-12 in
  **0014:T011**, not proved by component JSON tests alone. Its ledger owns
  documentary publication/closure ([KI-0002](../known-issues.md#ki-0002--m14-live-save-reload-verification-human-confirmed)).
- [Known issues](../known-issues.md) indexes accepted limits and validation
  gaps; [technical debt](../technical-debt.md) records deferred corrective
  work/capability and provenance gaps. They do not convert every future
  feature into a bug.
- [ROADMAP](../../ROADMAP.md) / [FEATURES](../../FEATURES.md) own future scope.
  [ADR-0004](../decisions/ADR-0004-physics-backend.md) accepts Jolt/backend
  abstraction only. [ADR-0013](../decisions/ADR-0013-physics-foundation-integration.md)
  indexes the separate 2026-10-12 human approval in
  [0015:T001](../../.specify/specs/0015-physics-foundation/tasks.md) for
  integration/threading/scope. T004 implements the approved concrete backend,
  with [CPU regressions](../../tests/test_physics_backend.cpp); local CPU/
  quality, fresh full CI and clean source/receipt delivery accepted in
  PRs #76/#77 after verified bridge shutdown/replacement (KI-0014); owned cleanup observed.
  T005 implements approved components and sample-local synchronization with
  [real-Jolt sync regressions](../../tests/test_physics_sync.cpp), local CPU/
  quality and protected source/receipt delivery in PRs #80/#81. No live demo or GPU
  validation is proved by these CPU checks.
- Later architecture reversals need human approval. Retrospective ADRs link
  original dated decisions; the 2026-10-06 reconciliation is current
  authorization, never retroactive proof that a check was run.
