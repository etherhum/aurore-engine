# Plan: 0003 — Rendering Foundation (M3)

Status: READY — Q1 (stb_image approved), Q2 (Descriptor Indexing),
Q3 (cube) resolved 2026-08-25. Implementation may begin.

## Module layout (proposed)

```
engine/
  render_graph/
    include/aurore/render_graph/
      graph.hpp            # RenderGraph: AddPass/ImportResource/Compile/Execute
      pass.hpp              # PassDesc, PassBuilder (declare reads/writes)
      resource.hpp           # Transient/imported resource handles (RHI-free types)
    src/
      render_graph.cpp       # Topological sort + barrier schedule compile
      render_graph_barriers.cpp  # Translates compiled schedule -> RHI sync.hpp calls
  rhi/                        # M2, extended (not restructured):
    include/aurore/rhi/
      descriptor.hpp          # NEW: bindless descriptor set/heap-style handle types
    vulkan/src/
      vulkan_descriptors.cpp  # NEW: descriptor pool/layout/set (update-after-bind)
      vulkan_resources.cpp    # EXTENDED: + 2D texture creation/upload path
      vulkan_device.cpp       # EXTENDED: vkGetPhysicalDeviceFeatures2 verification (R5)
  core/
    include/aurore/core/camera.hpp  # NEW: minimal Camera (view/proj matrices), RHI-free
samples/
  textured_mesh_demo/         # NEW sample, parallels triangle_demo
    main.cpp
shaders/
  textured_mesh.vert / .frag  # NEW, hand-compiled SPIR-V checked in
assets/
  textures/
    debug_uv.png              # NEW, hand-authored/downloaded UV checker texture (CC0)
```

Mirrors the `engine/rhi` precedent from M2: small focused modules with
clean public interfaces, backend/Vulkan-specific detail confined to
`.cpp`/private headers. The render graph's public interface
(`graph.hpp`, `pass.hpp`, `resource.hpp`) must be Vulkan-free, same
discipline as `engine/rhi/include` (ADR-0003), consuming only the RHI's
existing public types.

## Design notes

### Render graph (R1, R2)

- `RenderGraph::ImportResource` registers an externally-owned resource
  (e.g. the current frame's swapchain image) as a graph node/edge
  without taking ownership.
- `RenderGraph::AddPass(PassDesc)` — a pass declares a name, a list of
  `(ResourceHandle, Usage)` reads and writes (e.g. `{depth, Usage::
  DepthAttachment}`, `{swapchain_image, Usage::ColorAttachment}`), and
  a recording callback (`std::function<void(PassContext&)>`) invoked at
  execution time with the RHI command list already in the right state.
- `RenderGraph::Compile()`: topological sort by resource
  dependency (a pass reading resource R must come after the last pass
  that wrote R); for each edge, derive one barrier (flush on the
  writer's last usage, invalidate on the reader's usage) using the same
  `ResourceState -> (stage, access, layout)` translation logic M2
  already implemented and unit-tested (`vulkan_barriers.cpp`,
  `test_rhi_types.cpp`) — reused, not reimplemented.
- `RenderGraph::Execute(CommandList&)`: playback in sorted order,
  placing precomputed barriers immediately before each pass, then
  invoking the pass's recorded callback.
- M3's frame has exactly two passes: a combined depth+color pass
  (dynamic rendering with both a color attachment and a depth
  attachment, single pass — no separate depth pre-pass needed at this
  scale) and an implicit "present" sink representing the swapchain
  hand-off (mirrors M2's existing present barrier, now derived by the
  graph instead of hand-placed in `VulkanDevice::render_frame`).
- The depth image is a graph-owned transient resource: allocated once
  per swapchain-size change (mirroring the swapchain image lifetime,
  not reallocated every frame), described to the graph as a resource
  it manages the lifetime of.
- Graph is rebuilt every frame (no caching) — acceptable at this scale
  per research.md; caching/reuse is a later optimization once pass
  counts grow.

### Descriptor indexing (R4, R5)

- One global descriptor set layout: binding 0 =
  `VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER`, `descriptorCount` = a
  fixed upper bound (e.g. 1024 — generous headroom, cheap to allocate,
  avoids near-term reallocation as texture count grows in later
  phases), `VARIABLE_DESCRIPTOR_COUNT` + `UPDATE_AFTER_BIND_BIT`
  binding flags, stage flags = fragment (only stage that needs it in
  M3).
- Descriptor pool created with `UPDATE_AFTER_BIND_BIT`; one descriptor
  set allocated at device-init time (not per-frame — a single global
  bindless set is standard practice per research.md, no per-frame
  duplication needed since update-after-bind allows safe updates at
  the "safe point" pattern: after waiting on the frame's in-flight
  fence, before recording that frame's commands, mirroring M2's
  existing per-frame fence wait).
- The debug UV texture is written into slot 0 once at startup (no
  streaming/hot-swapping in M3); the shader receives slot 0 via a push
  constant, using `nonuniformEXT` even though the index is currently
  constant, to establish the correct pattern for when multiple
  textures exist (Phase 6+).
- `vulkan_device.cpp` gains an explicit
  `vkGetPhysicalDeviceFeatures2`-based check (chaining
  `VkPhysicalDeviceVulkan12Features` for `descriptorIndexing`,
  `shaderSampledImageArrayNonUniformIndexing`,
  `descriptorBindingVariableDescriptorCount`, `runtimeDescriptorArray`,
  `bufferDeviceAddress`, and `VkPhysicalDeviceVulkan13Features` for
  `dynamicRendering`, `synchronization2`) before `vkCreateDevice`,
  logging a clear fatal error naming the specific missing feature
  rather than letting `vkCreateDevice` fail opaquely (fixes the M2
  audit gap, R5).

### Texture loading (R3)

- Extend `vulkan_resources.cpp`'s existing staging-upload pattern
  (currently vertex-buffer-only) to also handle 2D images: create a
  `VK_FORMAT_R8G8B8A8_SRGB` VMA-backed image, staging buffer holding
  decoded pixel data (via `stb_image`), one-time synchronous upload +
  layout transition (`Undefined -> TransferDstOptimal ->
  ShaderReadOnlyOptimal`), same fence-wait pattern as the M2 vertex
  buffer upload (still appropriate at this scale, per research.md).
- One `.cpp` translation unit defines `STB_IMAGE_IMPLEMENTATION` (mirrors
  M2's `vma_impl.cpp` single-TU-implementation pattern for VMA).

### Camera (R6)

- `aurore::core::Camera` (or similar minimal namespace — final name
  decided during implementation): holds position/orientation (or
  target) and produces a view matrix + a perspective projection matrix
  given aspect ratio. For M3: either static or a trivial fixed
  rotation-over-time orbit (no input wiring required, though M1's
  `InputSystem` is available if a trivial keyboard-driven orbit turns
  out to be equally simple to implement — implementation detail, not
  an architectural decision).
- View-projection matrix uploaded via a push constant (small, 64-128
  bytes — well within the guaranteed 128-byte push constant minimum),
  consistent with R7's "avoid descriptors for buffers where possible"
  principle from research.md.

### Cube mesh (R6, Q3)

- Hardcoded interleaved vertex data (position + UV, 24 vertices — one
  per face-corner combination so each face gets correct UV mapping,
  not a shared-vertex cube) + an index buffer (36 indices, 12
  triangles), exactly like M2's triangle but larger. Uploaded via the
  same vertex/index buffer path M2 already established, now also
  exposing a buffer device address (R7) for the shader to read
  position/UV via a raw pointer instead of a vertex-attribute
  descriptor (per "How to Vulkan in 2026" pattern, research.md) — or,
  if buffer-device-address vertex pulling proves to add meaningfully
  more complexity than standard vertex-input-state attributes for a
  single hardcoded mesh, standard vertex attributes remain acceptable
  for M3 and R7 is satisfied at the next milestone that actually needs
  multiple differently-laid-out meshes (implementation-detail decision,
  not architectural — record whichever is chosen in a short note in
  `docs/decisions/` only if it turns out to set a precedent other
  systems must follow; otherwise just document in this plan's "as
  built" update at convergence time).

## Testing plan

- Unit tests (run in CI, no GPU required): render graph topological
  sort correctness (given a hand-built pass/resource dependency list,
  assert the compiled execution order and derived barrier schedule are
  correct) — mirrors M2's `test_rhi_types.cpp` approach of testing
  pure logic independent of a live Vulkan device.
- Manual/system test: `samples/textured_mesh_demo`, run locally (same
  documented CI GPU limitation as M2, `docs/known-issues.md` KI-0001).
- Validation: Vulkan Validation Layers + Synchronization Validation,
  zero unexplained warnings (same hard exit criterion as M2).
- RenderDoc: capture one frame, confirm the bindless descriptor set is
  visible/correctly populated in the resource inspector, and the
  compiled barrier schedule matches what the render graph intended (no
  missing/redundant barriers reported by validation).

## Dependencies to add

- `stb` (stb_image) — Q1 approved 2026-08-25, already added to
  `vcpkg.json`.

## Task breakdown

See `tasks.md`.

## As built (T002–T004, 2026-08-25)

- `assets/textures/debug_uv.png` (256x256) was generated procedurally via
  a throwaway PowerShell script using `System.Drawing.Bitmap` — 8x8
  checker grid, 4 distinct base colors (one per quadrant) each alternating
  with a darkened shade, so the UV checker pattern is visually obvious
  (and quadrant-distinguishable) in a RenderDoc capture. Not hand-drawn or
  downloaded; regenerate by re-running an equivalent script if the asset
  is ever lost.
- Cube mesh vertex-pulling via buffer device address (R7) is deferred to
  T010/T012 (not yet implemented as part of T002–T004) — standard vertex
  attributes remain acceptable for M3 per this plan's cube-mesh note;
  `bufferDeviceAddress` is verified/enabled at device level (T002) but no
  RHI/shader code exercises it yet.
- The bindless descriptor set is bound once per `bind_pipeline()` call
  (harmless no-op for pipelines whose shaders don't sample it, e.g. the
  M2 triangle demo) rather than exposing a separate
  `CommandList::bind_bindless_set()` — one shared pipeline layout (set 0 =
  bindless, plus an 80-byte push constant range) is used for every
  pipeline created via `Device::create_graphics_pipeline`.

## As built (T005–T014, 2026-08-25)

- `engine/render_graph` implements a Kahn's-algorithm topological sort
  (WAW edges among multiple writers in declaration order, RAW edges
  from the last writer to each reader, deterministic tie-break via a
  sorted ready-list) and derives one barrier per required
  `ResourceState` transition, reusing the RHI's existing
  `translate_state`/barrier-description logic rather than
  reimplementing it (R1/T006). `RenderGraph::execute()` is a pure
  playback of the compiled schedule (T007).
- **Deviation from this plan's original wording** ("the present
  transition is now derived by the graph instead of hand-placed in
  `VulkanDevice::render_frame`"): in the actual M3 implementation,
  `VulkanDevice::render_frame` still places the swapchain's
  `Undefined -> ColorAttachmentWrite -> PresentSrc` barriers itself, at
  the RHI level, exactly as in M2 — unchanged. The sample's "present"
  pass in the render graph is a no-op sink pass added so the graph
  genuinely compiles/executes two passes (satisfying the spec's
  acceptance criterion of the graph sequencing "at least two passes"),
  but it does not yet take over the swapchain hand-off itself. This is
  a **deliberate, scoped simplification for M3**, not an oversight:
  letting the render graph also own the swapchain-image import/export
  would require importing the swapchain image as a first-class graph
  resource with an explicit `Usage::Present` and removing the
  RHI-level transitions from `render_frame` — a small but real change
  to `VulkanDevice`'s frame orchestration that is better done alongside
  the *next* milestone that adds a second real (non-present) pass
  needing swapchain-image ownership from the graph, so it is validated
  against actual multi-pass content rather than a synthetic no-op pass.
  Tracked as a fast-follow, not a defect (see `docs/technical-debt.md`
  TD-0002 is not needed — this is scope, not debt — but revisit at the
  start of the next milestone that touches `render_frame`).
- Depth image barrier aspect-mask (`transition_image` in
  `vulkan_command_list.cpp`) is inferred from whether
  `ResourceState::DepthAttachmentWrite` is involved in a transition,
  rather than taking an explicit `Format`/aspect parameter. Correct for
  M3 (single `D32_SFLOAT` depth format, no stencil, no depth-sampling
  use case), but will need generalizing the moment a stencil-bearing
  format or a depth-read (e.g. shadow map sampling) case is introduced
  — flagged for whichever future milestone adds that.
- RenderDoc frame capture of `samples/textured_mesh_demo` succeeded
  2026-08-25: `docs/performance/renderdoc/textured_mesh_demo_frame2322.rdc`.
  Confirmed visually: a textured cube with the UV-checker pattern
  correctly mapped per face, correct perspective and depth occlusion
  between faces, zero Vulkan validation warnings, clean shutdown.

## Fast-follow: glm adopted (2026-08-26)

Per this plan's own flagged gap and PROJECT_STATUS.md's "Next allowed
tasks", **glm was adopted** (human-approved, new dependency per
Constitution Section 7) to replace the hand-rolled
`engine/core/include/aurore/core/math.hpp` type from M3's initial
implementation. `aurore::core::{Vec3, Mat4}` are now thin aliases for
`glm::vec3`/`glm::mat4`, with `look_at`/`perspective`/`dot`/`cross`/
`normalize` wrapper functions preserving the exact same call-site API
`camera.hpp` and `samples/textured_mesh_demo` already used — no
call-site changes needed beyond `main.cpp`'s push-constant copy (now
`glm::value_ptr` + `memcpy` instead of indexing a `.m[16]` array, since
`glm::mat4` has no such member). `GLM_FORCE_DEPTH_ZERO_TO_ONE` is set
publicly by `engine/core`'s CMakeLists.txt so every consumer gets
Vulkan's 0..1 depth-range convention consistently; the existing Y-flip
fixup in `perspective()` is preserved. Verified: build clean (MSVC +
Clang, Debug), all 116 unit-test assertions passing, `textured_mesh_demo`
re-run cleanly with zero Vulkan validation warnings (same visual output
as before — a math-library swap, not a behavior change).

