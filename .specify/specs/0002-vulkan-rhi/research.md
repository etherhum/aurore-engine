# Research: 0002 — Vulkan RHI

Researched: 2026-08-18. Priority given to official Khronos/LunarG/AMD
documentation and current (2025-2026) production engine writeups, per
AGENTS.md Section 6 (research-first).

## Vulkan version/extension baseline

- **Target: Vulkan 1.4 core** (SDK 1.4.357.0 installed on dev machine,
  per `docs/setup/toolchain.md`). Vulkan 1.4 promotes into core:
  `VK_KHR_dynamic_rendering` (already core since 1.3),
  `VK_KHR_dynamic_rendering_local_read` (new in 1.4 — makes dynamic
  rendering a full replacement for render passes/subpasses, including on
  tile-based GPUs), `VK_KHR_push_descriptor`, `VK_KHR_maintenance5/6`,
  `VK_EXT_host_image_copy`, and others.
- **Synchronization2** (core since 1.3) is the baseline sync API:
  `VkImageMemoryBarrier2`/`VkBufferMemoryBarrier2`/`VkDependencyInfo`,
  `vkCmdPipelineBarrier2`. Strictly better ergonomics than legacy
  `vkCmdPipelineBarrier` (explicit per-resource stage/access pairs,
  no more guessing a single combined stage mask).
- **Descriptor indexing** ("bindless") is core since Vulkan 1.2
  (originally `VK_EXT_descriptor_indexing`). Combined with **buffer
  device address** (also core since 1.2, `VK_KHR_buffer_device_address`)
  this is the standard modern "bindless" pattern: one large
  update-after-bind descriptor array for images/samplers, raw GPU
  pointers (via BDA) for buffers passed through push constants — avoids
  per-draw descriptor set binding entirely for buffer data.
- Rejected for M2: **descriptor buffers** (`VK_EXT_descriptor_buffer`).
  Real production usage (see Granite engine writeup, 2026) shows it
  removes the VkDescriptorSet/Pool model entirely but adds meaningful
  complexity (raw descriptor byte manipulation, driver-specific
  indirection quirks) for a benefit that only matters at far larger
  scale than a first triangle. Revisit once GPU-driven rendering
  (roadmap Phase 19) is underway.

## RHI design principles

- Consensus across researched engines (Vulkan tutorial engine docs,
  Filament, O3DE, Blender's Vulkan backend, multiple 2025-2026
  independent writeups): keep the RHI as a **thin, faithful wrapper**
  around Vulkan concepts (device, queues, command buffers, raw
  synchronization primitives) — do not bake pass/scheduling concepts into
  it. That belongs one layer up, in the Render Graph (Phase 3). See
  ADR-0006 for the specific decision this implies for synchronization
  ownership.
- Dynamic rendering (`vkCmdBeginRendering`/`vkCmdEndRendering`) replaces
  `VkRenderPass`/`VkFramebuffer` entirely — confirmed viable even on
  tile-based GPUs as of Vulkan 1.4. No render-pass-object code path is
  planned at any point.
- Queue strategy: a single graphics+compute+transfer capable queue is
  sufficient and simplifies M2 significantly; nearly all desktop GPUs
  (including our dev AMD RX 7900 XTX) expose a queue family supporting
  all three. Dedicated transfer/async-compute queues are valuable for
  overlap (see Synchronization2 frame-pacing docs) but are explicitly
  deferred — introducing them prematurely with no async workload to
  justify them would violate the "don't build ahead of need" principle
  applied elsewhere in this project (e.g. job system v0, ADR context).

## GPU memory allocation

- **Vulkan Memory Allocator (VMA)**, AMD/GPUOpen, MIT license, v3.4.0
  (2026-06), Vulkan 1.4 support confirmed, vcpkg port available
  (`vulkan-memory-allocator`). Industry standard — used by the majority
  of shipped Vulkan titles, Google Filament, and the official Khronos
  Vulkan-Samples repository.
- Chosen over hand-rolled allocation: manual Vulkan memory management
  (raw `vkAllocateMemory` per resource) hits the platform's allocation
  count limits quickly and requires re-implementing suballocation,
  alignment, and defragmentation — a solved problem VMA already handles
  robustly. This mirrors the audio/physics precedent in this project
  ("don't reinvent excellent existing industrial systems" — original
  project brief, Section 15).
- This is a **new major dependency** requiring human approval per the
  constitution (Section 7) before being added to `vcpkg.json` — flagged
  as an open question in spec.md.

## Shader compilation for the M2 triangle

- The full shader pipeline (compilation, caching, reflection,
  permutations, hot reload) is explicitly Phase 5 scope (roadmap) and
  must not be prematurely built now.
- For the M2 triangle specifically: compile a single trivial
  vertex+fragment GLSL pair to SPIR-V once, by hand, using `glslc` from
  the installed Vulkan SDK, and check the resulting `.spv` files into
  `shaders/` (source `.vert`/`.frag` also checked in for reference). No
  runtime shader compilation, caching, or reflection in M2 — that
  infrastructure is Phase 5's job, built against real requirements from
  materials/PBR work happening between now and then.

## Validation

- Vulkan Validation Layers (bundled with SDK 1.4.357.0) enabled in Debug
  builds unconditionally; Synchronization Validation preset enabled
  specifically given how easy it is to get Synchronization2 barriers
  subtly wrong. Per AGENTS.md Section 9, no validation warning may be
  suppressed to hide an error — any warning must be understood and,
  if truly benign, documented with justification.
- RenderDoc (installed, confirmed working via
  `scripts/verify_environment.ps1`) used for frame capture/debugging as
  needed during M2 implementation.

## Conclusion

M2 (Vulkan RHI) should implement: instance/device/queue setup (single
universal queue), swapchain, a thin Synchronization2-based barrier API,
command buffer submission with per-frame fences and a binary semaphore
pair for acquire/present, VMA-backed buffer/image creation (minimal:
just enough for one vertex buffer), and dynamic rendering for the
triangle draw. No render pass objects, no descriptor indexing/bindless
yet (nothing to index — deferred to when materials exist, Phase 6), no
multi-queue, no shader pipeline infrastructure beyond one hand-compiled
SPIR-V pair.
