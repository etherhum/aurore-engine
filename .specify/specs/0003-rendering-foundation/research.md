# Research: 0003 — Rendering Foundation (M3)

Researched: 2026-08-25. Priority given to official Khronos/Vulkan
documentation, GPUOpen/vendor guidance, and current (2025-2026)
production/hobbyist engine writeups, per AGENTS.md Section 6.

## Render graph design

Consensus across multiple independent 2025-2026 sources (Tony
Adriansen's "Building a Vulkan Render Graph", Raikiri/LegitEngine,
Frostbite/Filament/O3DE prior art already cited in ADR-0006):

- A render graph is a DAG: **passes are nodes, resources are edges**.
  Each pass declares which resources it reads/writes and in what usage
  (color attachment, sampled texture, storage buffer, transfer
  src/dst, ...). The graph does not execute anything itself during
  "build" — it only records a declarative description of the frame.
- **Compile step**: once all passes for a frame are declared, the graph
  performs a topological sort (a pass writing a resource must execute
  before any pass reading it), determines the final sink (in M3: the
  swapchain present image), and derives the full barrier schedule
  ahead of time: each resource write becomes a "flush" (the writer's
  access/stage that must be visible to subsequent readers), each read
  becomes an "invalidate" (the stage that must wait on the writer).
  This matches exactly the split ADR-0006 already decided: **the
  Render Graph computes the schedule, the RHI only exposes the raw
  Synchronization2 primitives to play it back.**
- **Execution step** is a straightforward playback: for each pass in
  topological order, place the precomputed barriers via the RHI's
  barrier API (already implemented in M2, `engine/rhi/include/aurore/
  rhi/sync.hpp` + `vulkan_barriers.cpp`), then invoke the pass's
  recorded callback to issue draw/dispatch/copy commands.
- Explicitly deferred to later milestones (confirmed out of scope for
  M3, matching "don't build ahead of need"): async compute / multi-queue
  scheduling, pass reordering/culling for optimization, resource
  aliasing (memory reuse across non-overlapping transient resources),
  subresource-level (mip/layer) barrier granularity, graph caching
  across frames (M3's graph can be rebuilt every frame — the sample's
  pass list does not change frame-to-frame yet).
- Transient/frame-local resources (e.g. a depth buffer) are declared to
  the graph and given a lifetime by it; M3 needs at most one such
  resource (a depth-stencil image for the textured mesh), so full
  aliasing/pooling machinery is unnecessary complexity for now — a
  transient resource still gets one real GPU allocation per frame graph
  instance in M3; pooling is deferred to Phase 4 (GPU Resource System
  deepening) once there's an actual memory-pressure justification.

## Bindless / descriptor model

Two viable modern approaches were compared:

1. **Classic bindless via Descriptor Indexing** (`VK_EXT_descriptor_
   indexing`, promoted to core in Vulkan 1.2): one large
   `VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER` (or split
   sampled-image/sampler) array bound in a single descriptor set,
   allocated with `UPDATE_AFTER_BIND_BIT`, indexed in the shader via
   `nonuniformEXT` when the index isn't dynamically uniform. This is
   the well-documented, widely deployed pattern (Sascha Willems'
   "How to Vulkan in 2026" reference sample; Vulkan-Samples
   `descriptor_indexing`; used by the vast majority of shipped Vulkan
   titles as of 2026).
2. **`VK_EXT_descriptor_heap`** (announced 2026, Khronos blog
   "Simplifying Vulkan One Subsystem at a Time", NVIDIA developer blog
   2026-06): a from-scratch replacement of the entire descriptor-set
   subsystem with a D3D12-style single heap of raw descriptor memory.
   Technically compelling (closer hardware match, simpler mental
   model) but explicitly still maturing: "the feature is new and still
   maturing across shader languages and toolchains" (NVIDIA blog,
   2026-06), driver support is NVIDIA-only as of this research
   (610+ driver), and it is currently an `EXT` with no confirmed
   cross-vendor (AMD/Intel) shipping timeline. Our dev GPU is an AMD
   RX 7900 XTX — no confirmed driver support.

**Decision: adopt classic Descriptor Indexing (core Vulkan 1.2) for
M3, not `VK_EXT_descriptor_heap`.** Reasoning: cross-vendor support
today (AMD, NVIDIA, Intel all support core 1.2 descriptor indexing),
mature tooling (RenderDoc/validation layers fully understand it),
extensively documented pattern with low implementation risk. Revisit
`VK_EXT_descriptor_heap` once AMD/Intel driver support and toolchain
maturity catch up — flagged as a future reconsideration criterion
below, not a rejection of the idea forever.

Concrete M3 design (per Sascha Willems 2026 reference + Vulkan-Samples
`descriptor_indexing`):
- One descriptor set layout with a single binding: a
  `VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER` array,
  `VARIABLE_DESCRIPTOR_COUNT` + `UPDATE_AFTER_BIND_BIT` binding flags.
- Device features required: `descriptorIndexing`,
  `shaderSampledImageArrayNonUniformIndexing`,
  `descriptorBindingVariableDescriptorCount`, `runtimeDescriptorArray`
  (all Vulkan 1.2 core feature bits) — these must be explicitly checked
  via `vkGetPhysicalDeviceFeatures2` and enabled at device creation
  (M2 left a known gap here per the M2 audit: features were assumed,
  not verified — M3 must fix this while adding the descriptor-indexing
  feature bits).
- One texture (the "first textured mesh") is loaded, uploaded, and
  placed at a fixed index (0) in the bindless array. The shader
  indexes it with a push-constant-carried index (dynamically uniform
  in M3 since there's only one draw) — full `nonuniformEXT` handling
  is exercised even though M3 only has one texture, so the pattern is
  correct and directly extensible when multiple materials/textures
  exist (Phase 6).
- Buffer access continues via **buffer device address** (already core
  since Vulkan 1.2, `VK_KHR_buffer_device_address`), consistent with
  "How to Vulkan in 2026": raw GPU pointers passed through push
  constants avoid needing buffer descriptors at all. M2's vertex
  buffer upload path is extended (not replaced) to also expose a
  device address.

## GPU resource manager (buffers/textures) scope for M3

- M2 already has a minimal VMA-backed buffer/image creation path
  (`engine/rhi/vulkan/src/vulkan_resources.cpp`), used for exactly one
  hardcoded vertex buffer with a synchronous (blocking) staging upload.
- M3 needs: texture loading (2D image, one mip level, one format —
  no mipmapping, no compression, no KTX2/basis — those are Phase 4/12
  concerns), plus a depth-stencil image (transient, owned by the
  render graph). The existing staging-upload pattern from M2
  (synchronous, single command buffer + fence) is reused as-is for the
  texture upload — still appropriate at this scale (a handful of
  resources per frame graph build, not a streaming system).
- Explicitly deferred (Phase 4 — GPU Resource System deepening):
  streaming, resource lifetime tracking across many frames/scenes,
  async transfer queue, defragmentation, resource pooling/aliasing.

## Image loading library

- `stb_image` (public domain / MIT dual license, single-header,
  vcpkg port `stb`) is the de facto standard for simple 2D image
  loading (PNG/JPG/BMP) in small-to-medium engines and samples,
  including official Vulkan tutorials and Vulkan-Samples. No mature
  alternative offers meaningfully less integration cost for M3's needs
  (one hardcoded texture, no HDR/compressed formats yet). This is a
  new dependency requiring human approval (Constitution Section 7) —
  flagged as an open question in spec.md, though it is a minor,
  extremely low-risk, single-header, public-domain dependency compared
  to VMA/Vulkan (M2 precedent).

## Mesh data for M3

- Per ROADMAP.md vertical slice 2 ("Camera -> Mesh -> Texture -> PBR",
  end of Phase 7), M3 only needs to get *a* textured mesh on screen —
  not a mesh *loading* pipeline (glTF import is Phase 12, Asset
  Pipeline). A hand-authored cube or quad with UVs, hardcoded in C++
  exactly like M2's triangle, is sufficient and consistent with
  "don't build ahead of need."

## Camera

- ROADMAP's vertical slice 2 mentions "Camera" — M3 needs at minimum a
  basic view/projection matrix (hardcoded or simple orbit/fly
  controller) to have a meaningful 3D mesh on screen rather than a
  flat 2D quad at NDC coordinates. A minimal, engine-owned (not RHI)
  camera struct producing a view-projection matrix uploaded via a
  small uniform/push-constant buffer is sufficient; a full
  camera/input-driven controller system is not required for M3's exit
  criteria (a static or trivially-orbiting camera is acceptable) —
  full camera system design is Phase 6+ (Materials/PBR) territory once
  there's an actual gameplay-facing need.

## Conclusion

M3 (Rendering Foundation) should implement: a render-graph v0 (DAG,
compile-then-playback, per ADR-0006 split), a classic bindless
descriptor-indexing model (core Vulkan 1.2, not the newer
`VK_EXT_descriptor_heap`), a minimal texture load/upload path (stb_image
+ M2's existing staging pattern extended to images), a depth buffer as
a render-graph-owned transient resource, and a hardcoded textured mesh
(cube or quad) rendered with a basic camera — culminating in vertical
slice 2's midpoint (full slice 2 also requires PBR, Phase 7, out of
scope here). No mesh-loading pipeline, no material system, no
streaming, no async compute, no resource aliasing/pooling.

## Future reconsideration criteria

- Revisit `VK_EXT_descriptor_heap` once cross-vendor (AMD, Intel)
  driver support and shading-language toolchain support mature —
  candidate trigger: when starting Phase 19 (GPU-Driven Rendering),
  which most benefits from the heap model's flexibility.
- Revisit resource aliasing/pooling when GPU memory pressure from
  real content becomes measurable (Phase 4).
