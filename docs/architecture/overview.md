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
| AI/tool portability, task resumption and CI delivery | [ADR-0005](../decisions/ADR-0005-ai-workflow.md), [ADR-0012](../decisions/ADR-0012-resumable-task-protocol.md), [ADR-0014](../decisions/ADR-0014-ci-task-delivery.md), [ADR-0015](../decisions/ADR-0015-single-pr-task-delivery.md): draft/final applicable CI and governed merge/cleanup; one PR per task with a declared same-repository durable native evidence release. Verify late delivery before refreshing Git snapshots in the next ordinary task PR. Owning approval/evidence remains in0017. |
| Physics backend and approved integration | [ADR-0004](../decisions/ADR-0004-physics-backend.md) selects Jolt; [ADR-0013](../decisions/ADR-0013-physics-foundation-integration.md) indexes T001's policies. [Jolt-free interface](../../engine/physics/include/aurore/physics/physics_backend.hpp) wraps [private real backend](../../engine/physics/jolt/src/jolt_physics_backend.cpp), shared registration leases and independent worlds/workers. Approved [ECS components](../../engine/ecs/include/aurore/ecs/components.hpp) and [sample-local PhysicsSync](../../samples/physics_demo/physics_sync.cpp) keep runtime IDs outside components/serialization. The [actual physics_demo](../../samples/physics_demo/main.cpp), explicit collider/render dimensions, real-GPU fall/contact/settling and clean full validation/shutdown logs are delivered in T006/PR#84 with [verified native evidence](https://github.com/etherhum/aurore-engine/releases/tag/evidence-0015-T006). The owning [0015 ledger](../../.specify/specs/0015-physics-foundation/tasks.md) records final consolidated T007/former T008 convergence and pending protected/native milestone publication; Phase13b is not this falling-boxes slice. |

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
