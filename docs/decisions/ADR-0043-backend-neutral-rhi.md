# ADR-0043: A backend-neutral RHI (M43)

Status: ACCEPTED (2026-12-17)

[ADR-0047](ADR-0047-cross-platform-foundations.md) extends this decision on 2026-12-21 with M46 Metal library validation and generic RHI drawing support for ImGui.
[ADR-0051](ADR-0051-metal-backend.md) extends it on 2026-12-23 with the Metal backend, packed push-constant vectors and richer shader reflection.

- **Amended 2026-12-21:** the human approved deferring the dedicated Vulkan transfer queue in [0046:T008](../../.specify/specs/0046-jobs-and-scale/tasks.md). Decision 6 originally scheduled it for M45. The upload service and its interface remain in place.

- **Approval evidence:** the human's decision batch of 2026-12-17 (`/objective` "architecture and cleanup (M42-M45)"), recorded verbatim in [0043 spec](../../.specify/specs/0043-architecture-layering/spec.md#objective-and-decision-batch). Answer: D2 "Hybrid bindless (Recommended)".
- **Research:** [0044 research](../../.specify/specs/0044-backend-neutral-rhi/research.md); audit findings RHI-1 to RHI-4, RHI-7 to RHI-15, RHI-17 (enum), RND-2, RND-3 ([audit](../audit/2026-12-codebase-audit.md)).
- **Amends:** [ADR-0003](ADR-0003-renderer-rhi-abstraction.md) where it fixes the binding model, [ADR-0007](ADR-0007-shader-language.md) (shader artifacts); program [ADR-0038](ADR-0038-agentic-foundation-program.md) Decision 4 (one backlog, an RHI capability contract, golden-image conformance).

## Context

`rhi::Device` carries 18 renderer-feature calls (lights, cascades, shadow map, environment, atmosphere, fog, terrain, vegetation, materials) and a public 19-binding Vulkan descriptor set mirrored by 87 `[[vk::binding]]` attributes in 31 shaders. Slang ignores Vulkan set numbers on Metal, so this model does not carry to the planned native Metal backend (Apple M2 Pro: argument buffers Tier 2, unified memory, tile-based; M47-M49). Shaders are SPIR-V only and loaded by `.spv` file name in 61 places. Eight GPU layouts and 15 push-constant structs are hand-kept in C++ and Slang (KI-0017 was a real bug of this class). Every upload, compute job and readback blocks on its own pool, staging buffer and fence (five copies). An exception inside `render_frame` hangs the next frame (KI-0018). There is no capability query.

## Problem

Which binding model, layout source, shader artifact and upload design let a second backend be added without re-implementing renderer features, while the Vulkan editor renders byte-identically at every step?

## Options

- **Binding model:** (1) hybrid: an RHI-owned bindless table plus at most three typed `ParameterBlock`s per pipeline by update frequency, plus push constants; (2) bind groups only; (3) bindless plus a generic slot table in `Device`.
- **Layout source:** (1) Slang is the source, C++ generated from reflection at build time; (2) hand-kept on both sides with generated checks; (3) C++ is the source, Slang generated.
- **Shader artifacts:** (1) `ShaderBlob` and a build manifest per backend format, resolved by a `ShaderLibrary`; (2) runtime compilation by linking `libslang`; (3) file-suffix convention only.
- **Feature state:** (1) renderer-owned buffers and images bound through the generic model; (2) a generic global slot table in `Device`.
- **Uploads:** (1) one upload service (staging ring, timeline semaphore, graphics queue, in-place path), transfer queue later; (2) a transfer queue now; (3) merge the copies only.
- **Vulkan minimum:** (1) Vulkan 1.3 with descriptor indexing, timeline semaphores and optional `VK_EXT_memory_budget`; (2) `VK_EXT_descriptor_heap`; (3) `VK_EXT_descriptor_buffer`.

## Decision

1. **Capabilities.** `rhi::DeviceCapabilities` from `Device::capabilities()`: backend and shader format, push-constant size, alignments, bindless limits, multi-draw-indirect, indirect count, timestamps, unified memory, memory budget, hardware ray tracing. Plus `frames_in_flight()` and `memory_budget()` (VMA, optional `VK_EXT_memory_budget`). Quality tiers (ADR-0044) read them.
2. **Binding model: hybrid** (Unreal 5 shape, Slang's own guidance, within WebGPU's four groups). One bindless table owned by the RHI (Vulkan: a descriptor-indexing set with a capability-bounded variable count; Metal: one Tier 2 argument buffer plus a residency set), which tracks its members so a Metal backend can keep residency in step. At most three typed `ParameterBlock`s per pipeline (frame/view, pass, material or draw), built from reflection and bound with `CommandList::bind_group`. Push constants up to 128 B per draw, sized per pipeline (closes KI-0004's fixed range).
3. **Slang is the single source of GPU layouts.** Shared Slang modules declare the structs and constants; a build tool reads `slangc` reflection JSON and writes C++ headers with the structs, `static_assert`s on every offset and size, and shared constants (cluster grid, caps). Duplicate shader definitions become imports.
4. **Shader artifacts.** `rhi::ShaderBlob{format, bytes, entry}` replaces `ShaderModuleDesc::spirv`. The build writes a manifest (logical name, permutation, stage, file per format, reflection); `shader_system::ShaderLibrary` resolves names to blobs; no caller names a `.spv` file. Windows builds SPIR-V and also compiles every shader to Metal source as a portability probe whose failure list may only shrink; the Mac build (M46) adds `.metallib`. Hot reload keeps the external `slangc`, targeting the device's format. The two `ShaderStage` enums merge. No new dependency.
5. **Feature state leaves `Device`.** Lights, clusters, cascades, the shadow map, environment, atmosphere, fog, terrain, vegetation and the material table become renderer-owned resources, written through per-frame rings or the upload service and bound through the frame/view block and the bindless table. The 18 feature calls, the binding-state classes, the 19-binding set and the fixed compute slots (set 1) are deleted; caps come from capabilities.
6. **Upload service.** One `UploadService`: a staging ring, batched copies at frame start, a timeline semaphore value per batch with staging reclaimed when it passes, and an in-place write path for host-visible device-local memory (unified memory, resizable BAR). Compute jobs and readback share its submit helper. `CpuToGpu` writes are bounds-checked and flushed. M45 residency uses the graphics queue. Revisit a dedicated Vulkan transfer queue behind the same interface during world partition work. The [M45 measurements](../performance/residency-load-baseline.md) show that the upload budget holds but do not isolate transfer waits. Profile continuous streaming and require a measured benefit that justifies cross-queue synchronization and ownership transfers.
7. **Exception-safe frames.** A guard in `render_frame` submits a minimal buffer (wait, transitions, fence signal) and presents if recording throws after the fence reset; device loss is a typed error.
8. **Vulkan minimum:** 1.3 with descriptor indexing; timeline semaphores enabled; `VK_EXT_memory_budget` used when present. Descriptor heaps are revisited when `VK_EXT_descriptor_heap` is KHR and exposed on the RX 7900 XTX; only the backend would change.
9. **Byte-identical migration.** Every step keeps the eight golden cases at zero changed pixels. If a declaration move changes pixels, the task stops for the human; references are never updated silently.
10. **Deferred until a first caller:** indirect-count draws, dispatch-indirect and a pipeline cache (M44 GPU culling or later).

## Consequences

- A Metal backend implements generic primitives only; renderer features stay in the renderer.
- Every shader changes its declarations (no arithmetic changes). The descriptors code becomes table-driven.
- New contracts to keep: the manifest, the generated headers and the capability table. KI-0004, KI-0017's class and KI-0018 close.
- M44 builds the frame graph on renderer-owned buffers; M45 residency uses the upload service.

## Rejected alternatives

- Bind groups only: the material texture array would be rebuilt per draw; GPU-driven work gets harder.
- A slot table in `Device`: keeps the Vulkan-shaped contract this milestone removes, and Metal needs its own slot mapping.
- Hand-kept layouts with checks: two copies remain. C++ as the source: needs a C++ parser or macros, and shader authors lose their types.
- Runtime `libslang`: a new link dependency and slower start-up for no current need.
- A transfer queue now: ownership transfers on every upload with no streaming caller yet.
- Descriptor heaps or buffers now: too new or superseded; AMD support unverified.

## Future reconsideration criteria

- The Metal probe shows a Slang construct that cannot map (for example unbounded combined-sampler arrays).
- `VK_EXT_descriptor_heap` becomes KHR with AMD support.
- Residency sets or Metal 4 change the cost model of the bindless table.

## Amendment (2026-12-22): the bindless table has a fixed size in Metal shaders

Approved by the human on 2026-12-22 (0047:T007). Apple's compiler refuses the unbounded texture array slangc
writes into an argument buffer ("flexible array members"), which stopped 25 of the 61 permutations.
Metal shaders declare 16,384 textures (`rhi::kMetalBindlessTextures`), the cap the Vulkan backend already applies.
Vulkan keeps the unbounded array and its SPIR-V does not change.

- The table takes 128 KB, and Metal's API validation requires a buffer of that full size.
- Rejected: 16,384 for both backends, which changes the Windows shaders and gives up the unbounded table there.
- Rejected for now: a pointer to the textures. One form is refused by Apple's compiler and two crash Slang 2026.13.1.
  Reconsider with a later Slang, or if a Mac scene needs more textures.
