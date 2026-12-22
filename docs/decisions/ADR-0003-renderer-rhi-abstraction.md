# ADR-0003: Renderer / RHI abstraction

Status: ACCEPTED (2026-08-18)
Amended: 2026-10-06 — current user-authorized architectural-audit reconciliation;
original layering decision retained, resolved synchronization and tooling
exception linked. No new backend or runtime change.
Amendment record: [0016 maintenance spec](../../.specify/specs/0016-development-protocol/spec.md).
Amended: 2026-10-09 — correct runtime/SDK and synchronization baseline
facts; index viewport and CPU-cache/GPU-allocation ownership. The approved
0016 audit reconciliation preserves implementation, not a new API minimum
or retrospective approval of every as-built deviation.
Amended: 2026-10-13 — explicit [0018:T001 human receipt](../../.specify/specs/0018-editor-viewport-selection/tasks.md#t001-architecture-approval-receipt-2026-10-13)
accepts [ADR-0017](ADR-0017-viewport-picking.md)'s bounded optional unsigned
auxiliary attachment and Vulkan-free synchronous RG32 pixel readback, with
backend-owned reusable staging/private completion and no native bridge leak.
This is approved future implementation, not a runtime/ownership cutover claim;
existing asset GPU allocation, ECS/Scene data and dependencies stay unchanged.
Implementation record (2026-10-14): [0018:T003](../../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks)
implements the bounded RHI capability and sole offscreen caller cutover;
its ledger owns actual validation/publication state. The editor ID mesh path
remains T003a; no new native bridge, asset/ECS/Scene or queue ownership changes.

## Context

The engine must support Vulkan first while not structurally preventing a
future DirectX 12 (or other) backend, and gameplay/engine code must never
depend on a specific graphics API.

## Problem

How is the rendering stack layered, and where do API-specific concerns
live?

## Decision

Layering (see the current [architecture map](../architecture/overview.md)
and [M3 as-built plan](../../.specify/specs/0003-rendering-foundation/plan.md#as-built-t005t014-2026-08-25)):

```
Engine
  -> Renderer (render graph, materials, GPU scene, passes)
  -> RHI (Render Hardware Interface — API-agnostic types & calls)
  -> Backend (Vulkan first; DX12 possible later)
```

- The RHI defines API-agnostic abstractions: device, queue, buffer,
  texture, pipeline, descriptor/bindless model, command list, sync
  primitives, swapchain.
- No Vulkan (or future DX12) types/headers may leak into backend-agnostic
  RHI, engine, or gameplay contracts. The editor's narrowly isolated
  Vulkan-native bridge for Dear ImGui was the accepted tooling exception
  (see [ADR-0010](ADR-0010-editor-architecture.md)). Update 2026-12-22
  (0047:T013, [ADR-0047](ADR-0047-cross-platform-foundations.md) Decision 3):
  the editor draws ImGui over the RHI and `vulkan_native_handles.hpp` is
  removed, so no exception remains.
- A Render Graph / Frame Graph sits above the RHI and owns declared
  graph-resource pass scheduling and barrier derivation. The original
  synchronization question was resolved by
  [ADR-0006](ADR-0006-render-graph-synchronization.md) and
  [TD-0001](../technical-debt.md#td-0001--render-graph-vs-rhi-synchronization-ownership-undecided).
  ADR-0006 inventories the swapchain-boundary, synchronous-upload and
  editor-viewport exceptions; these do not supersede the layering decision.
- First backend: **Vulkan**. The implemented runtime API declaration is
  **1.3** in [instance creation](../../engine/rhi/vulkan/src/vulkan_instance.cpp)
  and [VMA setup](../../engine/rhi/vulkan/src/vulkan_resources.cpp), not the
  installed SDK version. Dynamic rendering was
  [promoted to core in Vulkan 1.3](https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_dynamic_rendering.html),
  not 1.4. [Device creation](../../engine/rhi/vulkan/src/vulkan_device_selection.cpp)
  enables dynamic rendering/Synchronization2 and Vulkan 1.2 descriptor
  indexing features on one universal queue.
- Frame submission uses per-frame **fences and binary semaphores**, not
  timeline semaphores: [frame context](../../engine/rhi/vulkan/src/vulkan_frame_context.cpp)
  and [submission](../../engine/rhi/vulkan/src/vulkan_device.cpp).
  This matches [M2 R3](../../.specify/specs/0002-vulkan-rhi/spec.md).
  The original 1.4/timeline wording was an intended baseline, not proof of
  delivery. Its correction under 0016 neither raises the API requirement
  nor authorizes a synchronization migration; those need a new approved
  decision if required by concrete renderer work.

## Resource ownership and teardown

The [asset identity decision](ADR-0011-asset-identity.md) owns UUID/cache
semantics; GPU allocation and destruction remain in Device/backend:

- As amended by [ADR-0045](ADR-0045-jobs-physics-scale-asset-residency.md)
  Decision 4 (0046:T005-T006), [ResidencyManager](../../engine/residency/include/aurore/residency/residency_manager.hpp)
  releases imported GPU resources on eviction or shutdown. A copied
  [MeshAsset](../../engine/residency/include/aurore/residency/mesh_asset.hpp)
  does not extend their lifetime. The creator retains ownership of buffers
  passed to `adopt_mesh`.
- Device owns actual GPU records. Explicit `destroy_buffer`/`destroy_image`/
  `destroy_pipeline`/`destroy_texture` calls use the existing deferred
  deletion discipline ([TD-0002](../technical-debt.md#td-0002--bindless-descriptor-slot-reuse-vs-in-flight-command-buffers)).
  [Device teardown](../../engine/rhi/vulkan/src/vulkan_device.cpp) waits idle
  and flushes pending deletion before releasing backend managers;
  [resource-manager teardown](../../engine/rhi/vulkan/src/vulkan_resources.cpp)
  frees remaining buffer/image records before the VMA allocator.
- ECS mesh/material values are observers. Rendering requires live cache
  entries and GPU handles; callers must stop using them before destroying
  their resources. Device must outlive operations through ResidencyManager and
  resource-owning tools. [Editor teardown](../../editor/main.cpp) destroys
  the viewport/ImGui texture registration before shutting down ImGui and
  before Device teardown. This documents existing lifetime boundaries,
  not a new ownership transfer or unload mechanism.

## Consequences

- Enables swapping/adding backends later without touching gameplay code.
- Forces upfront API design discipline (RHI must be designed before large
  amounts of Vulkan-specific code are written) — aligns with the
  "Setup-first" / "research before code" project rule.

## Rejected alternatives

Directly coupling engine code to Vulkan (fastest short-term, rejected: it
violates the constitution's priority on architecture over speed and would
make any future backend or clean unit-testing of engine logic very costly).

## Future reconsideration criteria

Revisit if the RHI abstraction proves to leak Vulkan-specific concepts that
have no DX12 equivalent (e.g. certain extension-only bindless features) —
to be evaluated once the first non-Vulkan backend is actually attempted, if
ever.

## Amendment (2026-10-16): additive vertex-stream and instancing calls for the scene renderer

Approved by the human in [ADR-0020](ADR-0020-editor-lit-scene-rendering.md) (0021:T000, 2026-10-16); implementation, acceptance and publication are owned by 0021:T001 (additive RHI) and T001a (scene renderer). Exactly these public RHI additions are approved, all backwards compatible and Vulkan-free: `rhi::VertexInputBinding` gains `input_rate` (`Vertex` default, `Instance`); `rhi::CommandList::bind_vertex_buffers(first_binding, span<BufferHandle>, span<const uint64_t> offsets)` is added beside the unchanged `bind_vertex_buffer`; `CommandList::draw_indexed` gains defaulted `instance_count` and `first_instance`. The layering is unchanged: the new `engine/scene_renderer` module belongs to the Renderer layer above the RHI (links core, rhi, render_graph, lighting, shadows) and has no dependency on ecs, scene, assets or the editor. Dynamic front-face state, storage-buffer vertex pulling, new descriptors, feature enablement and push-constant growth are not approved (revisit criteria are in ADR-0020).

**As built (2026-10-20, 0021:T001, [PR #114](https://github.com/etherhum/aurore-engine-archive/pull/114)):** exactly the three additions above shipped, with these precisions. `rhi::VertexInputRate { Vertex, Instance }` is the type of `VertexInputBinding::input_rate`. `bind_vertex_buffers` takes `std::span<const BufferHandle>` (not `span<BufferHandle>`: every caller that could pass the non-const span still compiles) and `std::span<const std::uint64_t>`; it is equivalent to `bind_vertex_buffer` for a live handle at binding 0 but, unlike it, rejects a non-live handle. `draw_indexed(index_count, first_index = 0, instance_count = 1, first_instance = 0)`; `first_instance` selects the first element of instance-rate bindings (verified on hardware). Invalid arguments throw `std::invalid_argument` (the existing RHI error style): empty buffer list, offsets list of a different size, a binding range beyond 16 bindings (the Vulkan-guaranteed minimum `maxVertexInputBindings`), a buffer handle that is not live, an unknown `VertexInputRate`, and `first_instance + instance_count` overflowing 32 bits; `instance_count == 0` is a legal no-op. The mapping and the checks live in the Vulkan-private, CPU-tested `vulkan_vertex_input.{hpp,cpp}`; `VulkanCommandList` stays the only `CommandList` implementer. Nothing else in the RHI changed.

## Amendment (2026-11-03): one additive texture call, bounded slot allocators and a sampler policy

Approved by the human in [ADR-0021](ADR-0021-textured-pbr-material-assets.md) section 3 (0022:T000, 2026-11-03); implementation, acceptance and publication are owned by 0022:T001. Exactly one public RHI addition is approved, backwards compatible and Vulkan-free: `rhi::TextureDesc{width, height, Format format, bool generate_mips}` and `Device::create_texture(const TextureDesc&, std::span<const std::byte> rgba8) -> Texture` (formats `R8G8B8A8_SRGB` and `R8G8B8A8_UNORM` only; invalid input or slot exhaustion returns an invalid `Texture` with an error log). `create_texture_from_file` and `destroy_texture` keep their signatures and behavior. Behavior changes that need no new signature are also approved: the shared bindless sampler uses `maxLod = VK_LOD_CLAMP_NONE` and anisotropy up to 16 where the device supports `samplerAnisotropy`; the texture and material slot allocators are bounded at `kMaxTextures` (1024) and `kMaxMaterials` (256) and fail with a diagnostic instead of writing out of range; `update_material` is applied at the next frame start inside the backend. `VulkanDevice` and the three test fakes are the implementers touched. The layering and every other clause are unchanged.

**As built (2026-11-03, 0022:T001, [PR #123](https://github.com/etherhum/aurore-engine-archive/pull/123)):** exactly the approved addition shipped. `rhi::TextureDesc{width, height, format, generate_mips}` and the constexpr helpers `texture_mip_levels` and `texture_desc_error` live in `descriptor.hpp` (`kMaxTextureExtent` 8192); `Device::create_texture(const TextureDesc&, std::span<const std::byte>)` returns an invalid `Texture` with a logged error for a non-RGBA8 role, a zero or oversized extent, a pixel span other than `width * height * 4`, a device-limit extent, a format without blit/linear-filter support for a mip chain and slot exhaustion. The shared sampler is trilinear with `maxLod = VK_LOD_CLAMP_NONE` and `min(16, maxSamplerAnisotropy)` anisotropy when the optional `samplerAnisotropy` feature is supported (`VulkanDeviceInfo::max_sampler_anisotropy`); `create_texture_from_file` is reimplemented over the same backend path with unchanged behavior except that an image above the device's `maxImageDimension2D` now returns an invalid `Texture` instead of throwing. `update_material` frame synchronization stays with 0022:T003a. `VulkanDevice` and the three fakes are the only implementers; `CountingDevice` tracks textures for later cache tests.

## Amendment (2026-11-28): additive sampled-image, environment and compute-job calls

Approved in [ADR-0023](ADR-0023-hdr-skylight.md) section 4 (0024:T000; the human's answers `d3`, `d45`, `d3b` and `d3c`); implemented by 0024:T001 and T001a, whose as-built sections in ADR-0023 record the exact signatures. Additive only: `Format::R16G16B16A16_SFLOAT`; `Device::create_sampled_image` (mips, layers, cube, usage, optional initial data; no bindless slot; destroyed by `destroy_image`); `Device::bind_environment` and `Device::update_environment`; the blocking one-shot `Device::run_compute_job`; a subresource-range `CommandList::transition_image` and a compute-readable sampled state; set-0 bindings 7-9 and always-valid placeholders. Every `Device` implementer (`VulkanDevice`, `NullDevice`, `CountingDevice`, the `FakeDevice` of `test_material_instance.cpp`) and `CommandList` implementer (`VulkanCommandList`, the `RecordingCommandList` of `test_scene_renderer_frame.cpp`) implements them. Any other public RHI change returns to human disposition.
