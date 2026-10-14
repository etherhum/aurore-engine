# Research: 0018 - Editor viewport selection

Recorded: 2026-10-13. Current-source/official research at `3837a2a31165cf9cbb8fae352916c04ef28433ac`; **no picking implementation, prototype, runtime experiment or measurement**. T001's subsequent exact human selections **Approve GPU synchronous packet** and **Approve submitted-frame contract** accept [ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md), which owns the chosen contract. Research below preserves facts/alternatives and preapproval provenance, not runtime evidence; tasks own the actual receipt and delivery.

## Observed repository facts

| Fact from inspected source/accepted contract | Consequence for T001 research, not a selected design |
|---|---|
| [`MeshAsset`](../../../engine/assets/include/aurore/assets/mesh_asset.hpp) contains vertex/index GPU handles and `index_count`, not CPU vertices/indices or bounds. [`import_gltf_mesh`](../../../engine/assets/src/gltf_mesh_importer.cpp) extracts local CPU vectors, uploads into `GpuOnly` buffers and returns only those handles/count. | CPU triangle picking cannot simply read retained geometry from the existing asset. Representation, retention, procedural registration, ownership and cost must be proposed/approved if required. Re-reading source files for every click is not an approved workaround. |
| [`AssetManager`](../../../engine/assets/include/aurore/assets/asset_manager.hpp) caches `AssetId -> MeshAsset`, supports imported and procedural registration, and returns an observer from `find`. [ADR-0011](../../../docs/decisions/ADR-0011-asset-identity.md#decision) distinguishes CPU cache/handle ownership from backend-owned GPU allocations; procedural callers destroy their own buffers. | A new CPU mesh store or GPU ID mapping must state its real owner and lifetime; cache ownership must not be mistaken for an existing unload system. Preserve UUID/sidecar identity and current session-resolution limits. |
| [`ViewportPanel::render`](../../../editor/viewport_panel.cpp) draws entities with `Transform`, `MeshRenderer`, `DemoColor` and `WorldTransform`, skipping unresolved assets. It uses the mesh's indexed buffers/count, `MeshRenderer::first_index` and propagated world matrix. [`main`](../../../editor/main.cpp) configures filled triangle geometry, no face culling, depth testing/writes and an opaque unlit shader. | The pickable set must match current actual draw eligibility and mesh/index/world transforms. Collider presence, hierarchy order and coarse bounds do not establish a visible hit. T001 must inspect effective depth/clipping/rasterization behavior, not infer it from one configuration field. |
| [`draw_panel`](../../../editor/viewport_panel.cpp) measures available panel size, recreates images on size change, displays `ImGui::Image`, then passes the item rectangle to the gizmo. It currently records window hover, not image click admission. The image uses integer available-region dimensions. | T001 must establish image-local coordinates and actual render-extent/DPI relation. Existing window hover is insufficient for exclusion/pixel boundaries; previous-frame hover is not a click contract. |
| [`main`](../../../editor/main.cpp) computes camera/projection before UI submission using the previous known viewport size, draws Viewport before Hierarchy/Inspector, can replace the scene during the Scene panel action, and renders afterward. | A click and its image/camera/world/scene snapshots cannot be assumed identical merely because they occur in one loop. Research must resolve consistency and stale-result admission, including load and resize during the loop. |
| [`core::perspective`](../../../engine/core/include/aurore/core/math.hpp) uses Vulkan zero-to-one depth and flips projection Y. The gizmo also adapts projection in [`gizmo.cpp`](../../../editor/gizmo.cpp). | A CPU ray or GPU pixel mapping must respect the actual render convention, not copy an OpenGL/unflipped example. Center/corner/boundary/DPI behavior needs behavioral tests and live evidence. |
| [`hierarchy_panel.cpp`](../../../editor/hierarchy_panel.cpp) holds a file-local `g_selected_entity`; row/create actions assign it, selected deletion clears it, and `selected_entity()` is read by [`main`](../../../editor/main.cpp) for Inspector/gizmo. [`inspector_panel.cpp`](../../../editor/inspector_panel.cpp) and [`gizmo.cpp`](../../../editor/gizmo.cpp) validate against the current Registry. | There is one existing selection but no viewport writer or explicit scene-replacement invalidation in the inspected path. A new authoritative selection API/owner is unselected; migrate every reader/writer only after approval, not a second panel-local state. |
| [`Entity`](../../../engine/ecs/include/aurore/ecs/entity.hpp) stores index and generation; [`Registry::destroy/valid`](../../../engine/ecs/include/aurore/ecs/registry.hpp) bumps generations and checks them. A newly constructed Registry starts with fresh index/generation values. [`main`](../../../editor/main.cpp) replaces `editor_scene` after successful load, preserving the current object on failure. | Generation protects reuse within one Registry, not equal handles in a different scene. T001 must specify scene identity and invalidation as behavior without treating an epoch/token representation as already approved. |
| [`destroy_images`](../../../editor/viewport_panel.cpp) waits for device idle before removing descriptors and destroying images. [ADR-0010](../../../docs/decisions/ADR-0010-editor-architecture.md#viewport-deviation-and-approval-boundary) and [ADR-0006](../../../docs/decisions/ADR-0006-render-graph-synchronization.md) retain the bounded direct-recording/manual-transition viewport exception, not permission for arbitrary expansion. | GPU picking must propose copy/readback/completion/resize/teardown ownership and any synchronization amendment. The current idle wait is a source fact, not measured proof that a new path is safe or responsive. |
| [`main`](../../../editor/main.cpp) enables docking and creates `DockSpaceOverViewport`; [`draw_panel`](../../../editor/viewport_panel.cpp) sets a first-use size hint for Viewport. No initial multi-panel docking arrangement occurs in these inspected sections. | A sane fresh workspace needs a bounded initializer and saved-layout detection. Preserve user layouts; do not force new settings onto all launches. This does not prescribe DockBuilder or an INI template. |
| [`tests/CMakeLists.txt`](../../../tests/CMakeLists.txt) has Catch2-discovered behavioral tests in `aurore_tests`; [`editor/CMakeLists.txt`](../../../editor/CMakeLists.txt) builds `aurore_editor` with ImGui/ImGuizmo and current scene shaders. | Reuse the testing/GUI conventions. Selection lifetime and image-coordinate contracts have meaningful behavioral cases; wiring/default/source-wording tests cannot replace them, and CTest alone cannot prove actual panel interaction. |

No CPU geometry retention, GPU ID attachment, picking/readback API or async ownership is asserted to exist from these facts. T001 must re-read affected sources at its actual revision before choosing.

## Official references inspected

- [Dear ImGui docking guide](https://github.com/ocornut/imgui/wiki/Docking), read 2026-10-13: docking flag/dockspace are the basic integration; dockspace submission precedes hosted windows. Programmatic DockBuilder lives in `imgui_internal.h` and the maintainer warns its API is unfinished/change-prone. The guide also names loading saved INI settings as an alternative. This informs a small reversible layout choice, not approval to add a dependency or overwrite settings. T001/T005 must check the **installed** ImGui version before adopting any API from the current upstream guide.
- [Khronos `vkCmdCopyImageToBuffer`](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdCopyImageToBuffer.html), read 2026-10-13: image-to-buffer copy requires valid extents, appropriate transfer-source/transfer-destination usage and source layout, and recording outside a render-pass instance. A GPU-visible-ID option therefore needs real transfer/resource/lifetime design, not just adding an ID field or reading a GPU-only image from the CPU. This reference does not settle host visibility, completion or application scheduling; T001 must research those additional official contracts if recommending readback.

These are source/reference observations, not a completed picking survey. No benchmark, measured latency, memory total, installed API availability or human selection of either approach is claimed.

## Unselected alternatives for T001

### CPU mesh-geometry hit testing

Research the actual rendered triangle/index subset and world transforms, clipping/culling, ray/image convention and agreement with visible coverage. Determine how imported **and procedural** geometry becomes available without a special-case copy of only the demonstration cube. Compare retention cost, representation, lifetime and public/module/API implications. Explain precision/edge/tie differences relative to rasterized pixels and how the approved R2 contract is met. Bounds may accelerate rejection after an approved design; they are not final visible hits. No new broad acceleration framework is justified merely by this milestone.

### GPU visible-ID picking and readback

Research the real ID rendering/mapping path, depth agreement with displayed geometry, format/pipeline/pass changes, affected RHI/native boundaries, transfer/host visibility/completion and cleanup. Explain which rendered snapshot a result belongs to, how long-lived readback resources are owned and how deletion/scene/image/newer-input invalidates a result. Evaluate response/stall costs with source-backed hypotheses and an actual later measurement plan. No direct engine/gameplay Vulkan use, general graph-bypass approval or speculative asynchronous queue is implied.

### Excluded substitutes

Collider raycasts, broad AABB-only final selection, hardcoded primitive intersections, no-op/mock pickers and fallback paths that only make sample cubes appear selectable do not satisfy R1/R2. Asset import/catalog, physics collider creation and mesh-format expansion are separately scheduled product work, not ways to evade the geometry/readback decision.

## Required future research output

T001 must complete the [plan's decision packet](plan.md#t001-decision-packet-and-architecture-gate): viable comparison, explicit recommended mechanism and concrete interfaces/files/ownership, rendered-image consistency, coordinate/tie/input policies, stale entity/scene/result rules, resource/latency hypotheses and validation scenarios, rejected options/consequences/revisit triggers, and exact human disposition. Relevant significant decisions become accepted ADR(s) only after approval; faithful plan/task amendments preserve the eight IDs and product scope. If the human declines/defers, record the precise blocker and alternatives rather than pretending product approval chooses a mechanism. T001 ends at research/approval delivery even when approved during that invocation.

## T001 current editor and shared-selection findings

Inspected revision: `3837a2a31165cf9cbb8fae352916c04ef28433ac`, 2026-10-13.
These are source facts and **unapproved proposal constraints**, not runtime
measurements or acceptance. Main owns integration of this packet.

- `editor/main.cpp:209-235` uses TriangleList/Fill, CullMode::None, depth
  test/write, D32 depth and RGBA8 color. `viewport_panel.cpp:150-181` submits
  only Transform + MeshRenderer + DemoColor + WorldTransform with a resolved
  MeshAsset, binding its buffers and `index_count`/`first_index`. Missing
  assets are not drawn or pickable. The imported sphere and registered cube
  share this path (`main.cpp:238-276,306-317`). No collider participates.
- `main.cpp:380,434-447,449-502` propagates transforms before UI, computes
  projection with the previous panel extent, builds Viewport/gizmo before
  Hierarchy/Inspector/load actions, then renders the edited/current scene
  before the same frame's ImGui sampling. Although the texture is submitted
  during UI construction, its actual sampled pixels are overwritten by that
  later render; “Image() was called first” is not previous-frame presentation.
  Picking must name the input-associated submitted image, not silently use
  the newly edited scene/camera after handling that click.
- `hierarchy_panel.cpp:22,63-65,89-90,116-124,151-157,201-203` owns every
  current selection writer and getter. LSP references resolve the two readers
  to `main.cpp:455,458` and declaration to `hierarchy_panel.hpp:25`. Inspector
  checks Registry validity (`inspector_panel.cpp:53-60`); gizmo checks validity
  and components (`gizmo.cpp:25-33`), but neither distinguishes equal numeric
  handles in another scene. The successful load swaps scenes at
  `main.cpp:481-488`; failure leaves the existing scene intact.
- `Entity` is two uint32 values, with null `{0xffffffff,0}`
  (`entity.hpp:24-34`). `Registry::destroy/valid` checks full generation and
  increments on destruction (`registry.hpp:48-72`). Reconstructing a picked
  old index with `generation_of()` would incorrectly accept a replacement;
  retain the full original handle plus a separate editor scene identity.
- Gizmo input exclusion must use current `Manipulate`/`IsOver`/`IsUsing`, not
  yesterday's hover. `gizmo.cpp:47-65` uses the actual image rectangle and
  unflips projection Y for ImGuizmo only. Main's current camera gating uses
  last-frame window hover (`main.cpp:382-425`), so this cannot also serve as
  image-click or gesture-origin admission.
- Installed MSVC Debug toolkit headers report Dear ImGui **1.92.8**:
  `imgui.h:32,1043-1061` provides current-item hover/visibility/click/rect
  queries; `ImGuizmo.h:136-148` provides current gizmo observers. Other
  presets were not asserted inspected. `imgui.h:1164-1171` states default
  `imgui.ini` is cwd-relative and NewFrame automatically loads it; a fresh
  initializer must not infer “fresh” merely from an absent node before load.

Official references read 2026-10-13:

- [Version-tagged Dear ImGui FAQ](https://github.com/ocornut/imgui/blob/v1.92.8/docs/FAQ.md#q-how-can-i-tell-whether-to-dispatch-mousekeyboard-to-dear-imgui-or-my-application):
  always feed backend input; WantCaptureMouse governs dispatch to an
  underlying application and includes drag/popup ownership. The viewport
  image is itself UI, so blindly requiring !WantCaptureMouse would exclude
  legitimate viewport clicks. Use image-item admission and explicit gesture
  ownership within the editor; do not disable backend input or relax popup
  blocking flags to force a click.
- [Docking guide](https://github.com/ocornut/imgui/wiki/Docking): submit the
  dockspace before hosted windows; DockBuilder is internal/unfinished, and
  loading a minimal saved INI is another option. T005 remains a reversible
  editor-local fresh-layout choice, not a toolkit upgrade or layout migration.

### Accepted behavioral contract authority

The integrated image/input/frame/shared-selection/lifetime contract and exact
interfaces/file handoff are owned by [accepted ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md)
following T001's explicit two-option receipt. This research records evidence
and alternatives, not a second implementation contract or a benchmark.

## T001 CPU geometry alternative and actual coverage limits

Source research at the same revision, independently investigated by
CpuGeometryResearch; no experiment or measurement. This is a viable proposal,
not an approved fallback or importer expansion.

- `mesh_asset.hpp:12-22` has GPU handles/count only. Importer
  `gltf_mesh_importer.cpp:20-114,119-172` extracts position-only float3
  vertices and widened uint32 indices into local vectors, uploads them, then
  drops CPU geometry. It imports the first mesh/primitive, not glTF nodes.
- Procedural registrations exist in `editor/main.cpp:261`,
  `samples/scene_demo/main.cpp:209-233`, `samples/physics_demo/main.cpp:122-146`
  and `samples/pbr_demo/main.cpp:338-406`. The PBR asset packs six spheres
  into complete shared buffers but its `index_count` is one sphere's count;
  each MeshRenderer supplies a different `first_index`. Retained CPU geometry
  must preserve the whole uploaded index stream, not truncate to draw count.
  PBR additionally bakes sphere centers into positions and ignores Transform;
  the editor's actual world-transform contract must not become a new global
  MeshRenderer interpretation.
- Backend draw is `vkCmdDrawIndexed(count,1,first_index,0,0)` with uint32
  indices (`vulkan_command_list.cpp:188-208`). CPU triangles would start at
  exactly first_index, not require triangle-aligned offsets or rebase indices.
  `vulkan_pipeline.cpp:189-246` uses one sample and strict LESS depth, no
  blend/depth bias/clamp. Equal compared depth retains the first accepted
  render-order surface; arbitrary entity-order/epsilon ties would differ.

The bounded CPU alternative adds owning compact float3 positions plus the
complete uint32 index vector to MeshAsset. Importer moves its existing
post-extraction vectors into that payload; all four procedural callers
provide the exact uploaded geometry once. AssetManager remains the cache
owner and must move procedural insertion (currently copies at
`asset_manager.cpp:25-29`); no shared_ptr, second cache, per-entity geometry
duplication, per-click import, GPU ownership transfer or new unload policy.
Affected files are MeshAsset/AssetManager headers and source, importer header
and source, the four callers, editor-local picker/snapshot and later behavior
tests; ADR-0011/0003 runtime-memory ownership would need approval. Scene JSON,
UUID/sidecars, ECS and importer feature subset remain unchanged.

A finite near-to-far ray against actual transformed triangles handles the
general mesh set without colliders. But ordinary intersections are not
bit-equivalent to rendered texel coverage. Matching more closely requires
homogeneous clipping, actual framebuffer-space sample/edge tests, interpolated
depth, strict LESS and recorded draw order: effectively a CPU raster evaluator.
Nonuniform/reflected/parent transforms can produce shear; transforming vertices
avoids singular inverse-model assumptions. A flattened transform can still
produce visible triangles; blanket zero-scale rejection would be incorrect.

[Vulkan vertex post-processing/clipping](https://docs.vulkan.org/spec/latest/chapters/vertexpostproc.html#vertexpostproc-clipping),
[polygon rasterization](https://docs.vulkan.org/spec/latest/chapters/primsrast.html#primsrast-polygons-basic),
[multisampling](https://docs.vulkan.org/spec/latest/chapters/primsrast.html#primsrast-multisampling)
and [depth operations](https://docs.vulkan.org/spec/latest/chapters/fragops.html#fragops-depth-comparison)
(official sources accessed 2026-10-13) leave implementation precision/shared-edge
and shader-vs-CPU arithmetic differences. Standard sample-center assumptions
also require the actual device property. Higher CPU precision or an arbitrary
epsilon cannot establish agreement at silhouettes, subpixel slivers or nearly
coplanar surfaces. The [glTF specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#meshes)
describes topology/sparse/index rules, not guarantees supplied by this importer;
CPU picking must retain actual uploaded data rather than silently reinterpret
unsupported import features.

Costs below are **formulas/hypotheses, not measured allocations or timings**:
logical retained bytes are `sum(12*vertices + 4*complete_indices)` plus vector
capacity/allocator/map overhead. One shared cube needs 240 logical bytes;
source-derived packed PBR geometry needs 170592 logical bytes. Click work is
linear in submitted triangles without an approved acceleration structure;
frame draw/transform metadata is O(draws), with reused capacity and no geometry
copy per frame. Large imported meshes/instances could make a click expensive.
CPU retention is credible when CPU geometry is independently required, but
cannot silently relax R1/R2's actual visible-pixel meaning. Same-pass GPU IDs
are the recommended direction for that meaning; no CPU+GPU fallback is proposed.

## T001 GPU capability, synchronization and official sources

Independent RHI/Vulkan source research at the same baseline; Main integrated
the report and LSP caller/implementation evidence. No code/runtime/benchmark.

| Source evidence | Consequence |
|---|---|
| types.hpp:8-18/44-71, pipeline.hpp:66-95 and command_list.hpp:50-66 | Existing transfer usages/GpuToCpu exist; no integer image format, auxiliary pipeline color or typed integer clear/offscreen shape. |
| vulkan_pipeline.cpp:205-246/326-342 | One blend element/format, one sample, strict LESS. MRT requires matching two-entry format/blend arrays. |
| vulkan_resources.cpp:179-213/228-260/394-550 | Host-visible mapped buffer allocation exists privately; optimal images are not directly CPU-readable. Synchronous staging uploads are a precedent, not implemented readback permission. |
| sync.hpp:13-40, vulkan_barriers.cpp:13-40/99-119 | Transfer states/scoped buffer helper exist; no public host-read/map/completion primitive. A named synchronous backend transaction avoids unrelated public synchronization machinery. |
| vulkan_device_selection.cpp:26-48/217-255 | Existing universal queue, dynamic rendering/Synchronization2; independentBlend not enabled. Identical disabled-blend attachment states avoid a new feature requirement. |
| vulkan_native_handles.hpp:25-49 and backend bridge | Device/queue/physical device/image view/callback command buffer only, not raw owned image/allocation/completion. An editor-native picker would broaden that ImGui exception. |
| device.hpp:139-145 and vulkan_device.cpp:270-353 | render_frame already returns bool. Missing/zero swapchain or acquire-out-of-date skips callback/returns false; present-out-of-date/suboptimal occurs after submit and still returns true. Publish only submitted viewport metadata, not physical scanout claims. |

Main's clangd references found only one external offscreen-rendering caller
(`viewport_panel.cpp:147`) plus RHI/Vulkan declarations/implementation. Device
implementations are VulkanDevice and tests/test_material_instance.cpp FakeDevice;
both must migrate a new pure virtual readback method. Primary format references
are editor/main.cpp and the pipeline/backend definitions; samples use defaults.
The bounded auxiliary-field proposal preserves that real primary capability,
not a legacy compatibility alias.

RG32_UINT directly stores both uint32 handle words. R32 index-only cannot safely
recover old generation from today's Registry; R32 ordinal needs a retained
frame table. RG32 adds `8*W*H` logical texel bytes, R32 `4*W*H` plus mapping;
actual allocation/bandwidth/latency remain unmeasured. A dedicated copy fence
on the same queue waits preceding relevant work without calling device-wide
idle on every click. It is still a blocking click, not a low-latency claim.

Primary official sources accessed **2026-10-13**:

- [Unsigned clear value](https://docs.vulkan.org/refpages/latest/refpages/source/VkClearColorValue.html):
  uint attachments use uint32 clear words; `{0xffffffff,0}` is the editor null.
- [Fragment output interfaces](https://docs.vulkan.org/spec/latest/chapters/interfaces.html#interfaces-fragmentoutput)
  and [pipeline rendering info](https://docs.vulkan.org/refpages/latest/refpages/source/VkPipelineRenderingCreateInfo.html):
  numeric types/locations and attachment formats/count must match.
- [Blend state](https://docs.vulkan.org/refpages/latest/refpages/source/VkPipelineColorBlendStateCreateInfo.html):
  without independentBlend, all attachment state elements must be identical.
- [Format properties](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetPhysicalDeviceFormatProperties.html),
  [image-format query](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetPhysicalDeviceImageFormatProperties.html)
  and [limits](https://docs.vulkan.org/spec/latest/chapters/limits.html): check
  actual color/transfer features, exact usage/extent/sample and output limits;
  source inspection does not prove this hardware check ran.
- [Image-to-buffer copy](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdCopyImageToBuffer.html):
  usage/layout, single-sample, bounded texel region and recording outside rendering.
- [Khronos host readback example](https://docs.vulkan.org/guide/latest/synchronization_examples.html#_cpu_read_back_of_data_written_by_a_compute_shader),
  [fence wait](https://docs.vulkan.org/refpages/latest/refpages/source/vkWaitForFences.html),
  [mapped invalidation](https://docs.vulkan.org/refpages/latest/refpages/source/vkInvalidateMappedMemoryRanges.html)
  and [VMA mapping](https://gpuopen-librariesandsdks.github.io/VulkanMemoryAllocator/html/memory_mapping.html):
  transfer-write to host-read visibility, successful completion and noncoherent
  invalidation before CPU access; mapping or fence wait alone is insufficient.
  VMA alignment/convenience API must be checked against installed sources during
  implementation, not inferred from the current upstream documentation.

Separate risk, **[INFERENCE], not reproduced**: frame fence reset precedes
acquisition, and acquire-out-of-date returns without submission
(`vulkan_device.cpp:279-295`, frame-context wait/reset). This may strand a
reused unsignaled frame fence. Private readback completion does not depend on
that fence but does not repair general frame orchestration. Keep this outside
picking implementation; if actual resize acceptance fails, preserve output
and obtain a scoped task/architecture disposition, not an unsolicited fix.
