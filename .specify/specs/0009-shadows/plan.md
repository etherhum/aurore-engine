# Plan: 0009 — Shadows (M9, Phase 8b: shadow mapping)

Status: COMPLETE — historical implementation and closure per tasks.md; approval records remain below (reconciled 2026-10-06).

**Acceptance amendment — 2026-10-12:** The human's pre-M15 manual
verification authorization (quoted in spec.md) accepts the historical M9
manual evidence and waives missing RenderDoc shadow-pass/per-cascade
depth inspection and capture evidence per cascade boundary. These
captures were not performed; shadows-on/off screenshots show visible
output, not GPU pass ordering, barriers or individual cascade depth
contents. Runtime, test and Vulkan-validation requirements are unchanged.
This is dated acceptance, not a new run or backdated evidence; see
tasks.md T016/T017. The COMPLETE header is historical delivery;
`MILESTONES.md` owns current index closure. Future capture policy is unchanged.

**Read `research.md` first** — this plan implements its decisions:
4-cascade CSM with the practical split scheme, 3x3 PCF + slope-scaled
bias + normal offset, and — critically — **a new depth-only offscreen
render target capability in the RHI and render graph, flagged for human
approval before implementation begins** (see "Architecture approval
gate" below, first). Point-light shadows are deferred (research.md
Question 3, spec.md non-goals) — this plan covers directional CSM only.

## Architecture approval gate (resolve before any implementation task)

This is the item in this plan that changes the RHI's public API surface
(AGENTS.md Section 7 / Constitution Section 7): depth-only offscreen
rendering, image arrays, and a new render-graph pass/resource-access
pattern. It is additive (no existing graphics-pipeline API used by prior
samples changes) but is **new, larger surface area than M8's compute
pipeline addition** (which reused 100% of the existing descriptor/image
model). Concretely:

- `engine/rhi/include/aurore/rhi/types.hpp`: `ImageDesc` gains
  `std::uint32_t array_layers = 1` (default preserves every existing call
  site's behavior exactly — a single-layer 2D image). The Vulkan backend
  (`vulkan_resources.cpp`) creates a `VK_IMAGE_VIEW_TYPE_2D_ARRAY` image
  when `array_layers > 1`, plus (a) one array-view (`layerCount =
  array_layers`, for sampling the whole array in the fragment shader) and
  (b) `array_layers` individual single-layer views (`baseArrayLayer = i,
  layerCount = 1`, for rendering into one cascade at a time) — both
  views created at image-creation time, mirroring how `vulkan_resources.cpp`
  already creates a single view per image today.
- `engine/rhi/include/aurore/rhi/pipeline.hpp`: `GraphicsPipelineDesc`
  gains a `color_attachment_format = Format::Undefined` opt-out path —
  when both `color_attachment_format` stays `Undefined` *and* the caller
  explicitly requests a depth-only pipeline (a new `bool
  depth_only = false` flag, since `Undefined` currently also means "use
  the swapchain's format," per `vulkan_device.cpp`'s existing
  auto-default — the two meanings must not collide), the Vulkan backend
  creates a `VkPipelineRenderingCreateInfo` with `colorAttachmentCount =
  0`, no color blend state, and no fragment shader color output.
- `engine/rhi/include/aurore/rhi/command_list.hpp`: `begin_rendering()`
  gains an overload (or a new `begin_shadow_rendering(ImageHandle
  depth_array_image, std::uint32_t layer, std::uint32_t resolution,
  float clear_depth)`-style entry point, exact shape decided during
  implementation) that renders depth-only into one specific layer of an
  image array at an explicit resolution, independent of the swapchain's
  current extent (needed since `kShadowMapResolution = 2048` is
  unrelated to window size) — no color attachment, no viewport/scissor
  derived from `extent_`.
- `engine/rhi/include/aurore/rhi/device.hpp`: no change to
  `create_graphics_pipeline`'s signature (the new depth-only mode is
  expressed via `GraphicsPipelineDesc` fields, not a new method) —
  smaller surface than M8's dedicated `create_compute_pipeline` entry
  point, since a depth-only pipeline is still fundamentally a graphics
  pipeline (rasterization, not compute dispatch).
- A new sampler capability: hardware PCF comparison sampling
  (`VK_COMPARE_OP_LESS`, `VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER` with a
  white/max-depth border color so out-of-frustum samples read as "not in
  shadow") — the bindless texture array's existing default sampler (M3)
  is not comparison-mode; the shadow map needs its own, separately bound,
  dedicated comparison sampler (a small, additive RHI/descriptor change,
  not a change to the existing bindless sampler).
- `engine/render_graph/`: `Usage` (resource.hpp) gains two new values,
  `DepthAttachmentLayer` (write access to one specific array layer — the
  shadow pass writing cascade `i`) and `SampledArray` (read access to
  the whole array — the color pass sampling all cascades), both mapping
  onto the same `ResourceState` enum ADR-0006 already defines
  (`DepthAttachmentWrite`/`ShaderReadOnly` — no new `ResourceState`
  values needed, only new `Usage` tags that map onto existing states).
  `ResourceAccess` gains an optional `layer` field (defaults to
  "whole resource," used only by `DepthAttachmentLayer`). The graph's
  `compile()` must correctly derive: cascade-0..3 writes (four
  sequential `DepthAttachmentLayer` passes, or one pass looping over
  layers internally — decided during implementation, see "Shadow pass"
  below) all completing before the one `SampledArray` read in the main
  color pass — an extension of the existing topological-sort/barrier
  logic, not a new scheduling model.

**This must be explicitly confirmed by the human before T0xx below
begins implementation** (see spec.md's "Architecture decision requiring
human approval" and tasks.md T001). There is no "CPU fallback" rejected
alternative here (unlike M8's compute-pipeline gate) — depth-only
offscreen rendering has no meaningful non-GPU alternative; if this gate
is not approved, shadow mapping cannot proceed in any form and M9 would
need to be re-scoped entirely (there is no smaller shadow-mapping
technique that avoids needing an offscreen depth render target).

## Module layout

**New `engine/shadows/` module** (mirrors `engine/lighting/`'s M8
precedent: a small C++ module of POD structs + `static_assert`-verified
GPU layouts + CPU-testable pure-math helpers, no rendering logic itself —
the PCF/bias sampling math stays in the shader, same as M7/M8's BRDF).

Contents:
- `engine/shadows/include/aurore/shadows/cascade_data.hpp` — GPU-side
  `ShadowCascadeData` struct (see "Data layout" below) and
  `kCascadeCount`/`kShadowMapResolution` compile-time constants.
- `engine/shadows/include/aurore/shadows/cascade_math.hpp` — CPU-side
  pure functions: `compute_cascade_splits(near, far, lambda,
  cascade_count) -> std::array<float, N>` (practical split scheme, R1)
  and `compute_cascade_view_projection(camera, cascade_near,
  cascade_far, light_direction, shadow_map_resolution) ->
  ShadowCascadeData` (frustum-corner bounding sphere + texel-snapped
  light-space view-projection, R2) — both **unit-testable** (R8), unlike
  the BRDF/PCF sampling.
- `engine/shadows/src/` — any thin CPU-side wrapper needed around the new
  RHI depth-only-image-array creation (mirrors `engine/lighting/`'s
  `LightBuffer`-style thin wrapper).

## Data layout

```cpp
// engine/shadows/include/aurore/shadows/cascade_data.hpp
inline constexpr std::uint32_t kCascadeCount = 4;
inline constexpr std::uint32_t kShadowMapResolution = 2048;

// std430 storage-buffer layout (one entry per cascade), mirrors
// LightData/ClusterLightRange's storage-buffer-array precedent (M8).
struct ShadowCascadeData {
    float view_projection[16]; // offset   0: light-space VP matrix (column-major, matches this codebase's existing Mat4 convention)
    float far_split_depth = 0.0F; // offset 64: this cascade's far view-space depth (fragment shader cascade selection)
    float _pad[3] = {0, 0, 0};     // offset 68..79: pad to 80 bytes (multiple of 16)
};
static_assert(sizeof(ShadowCascadeData) == 80);
```

One new GPU storage buffer: `kCascadeCount` (4) x `ShadowCascadeData`,
fixed capacity, CPU-writable once per frame (recomputed every frame since
the camera moves — no caching, per spec.md's non-goals), mirroring
`LightData`'s `update_lights()`-style upload shape:
`Device::update_shadow_cascades(std::span<const ShadowCascadeData>)`.

One new GPU image: the shadow map depth array —
`ImageDesc{ .width = kShadowMapResolution, .height =
kShadowMapResolution, .format = Format::D32_SFLOAT, .array_layers =
kCascadeCount, .usage = ImageUsage::DepthStencilAttachment |
ImageUsage::Sampled }` — the RHI addition from the "Architecture approval
gate" above is what makes `array_layers` and a depth-only-sampled
combination possible.

**Descriptor bindings** (extends `engine/rhi/include/aurore/rhi/
descriptor.hpp`'s existing set-0 layout, same pattern as M6/M7/M8's
additions):
```cpp
inline constexpr std::uint32_t kShadowCascadeBufferDescriptorBinding = 5; // new (after M8's binding 4)
inline constexpr std::uint32_t kShadowMapArrayDescriptorBinding = 6; // new — combined image sampler (comparison), texture2DArray
```

## Shadow pass

A new render-graph pass sequence, scheduled **before** the existing
compute (M8 light-culling) and color+depth passes: for each of the 4
cascades, bind the shadow-casting pipeline (depth-only, vertex-shader-
only — no fragment shader needed for a pure depth pass, per every
researched source's standard practice, saving fragment-shader cost
entirely), render all shadow-casting geometry (M9: the same hardcoded
meshes samples already draw — see "Sample integration" below) using that
cascade's `view_projection` matrix (pushed via a small push constant,
well within the 128-byte budget since this pipeline carries no other
per-draw data), into layer `i` of the shadow map depth array. Four
sequential `DepthAttachmentLayer` writes (declaration order deterministic
scheduling, mirrors M8 T006's Kahn's-algorithm-tie-breaking precedent) —
implemented as 4 separate `PassDesc` entries (one per cascade, simplest
to reason about and test individually) rather than one pass looping
internally over layers, since the render graph's barrier/compile model
operates at pass granularity, not sub-pass-internal-loop granularity.

The existing color pass declares a `SampledArray` read of the shadow map
depth array (barrier: `DepthAttachmentWrite` (last cascade write) ->
`ShaderReadOnly`, reusing ADR-0006's exact Synchronization2 machinery,
no new synchronization primitives) — the render graph derives this
automatically from the four writes + one read declaration, no manual
barrier placement in sample code (unlike M8's compute pass, which needed
a manual `memory_barrier()` call because the render graph doesn't track
buffers — the shadow map *is* an `ImageHandle`/`GraphImageHandle`, so it
is fully graph-tracked, a cleaner integration than M8's buffer
workaround).

## Fragment shader changes

`textured_mesh.frag.slang` (or successor) gains, after M8's existing
cluster-lookup/point-light-accumulation logic:
1. Compute this fragment's view-space depth (already available from M8's
   `camera_forward`-based reconstruction, T010) and select the cascade
   whose `far_split_depth` is the smallest value still `>=` this
   fragment's depth (a simple 4-entry linear scan — `kCascadeCount = 4`
   is small enough that a loop is not a meaningful cost, no binary search
   needed).
2. Transform the fragment's world position by that cascade's
   `view_projection` matrix to get light-space clip coordinates, divide
   by `w`, remap XY from `[-1, 1]` to `[0, 1]` texture-space.
3. Apply the normal offset (nudge the world position along the surface
   normal by a small, resolution-dependent constant, R5) **before** step
   2's transform, and the slope-scaled bias (R5) when comparing sampled
   depth.
4. Sample the shadow map array at `(uv, cascade_index)` with a 3x3 PCF
   loop (9 taps, hardware comparison sampler, R4) and average the
   binary in/out-of-shadow results into a `[0, 1]` shadow factor.
5. Multiply the directional light's contribution (and only the
   directional light's — point lights are unshadowed, non-goal) by the
   shadow factor before accumulating it into the final BRDF result,
   exactly where M8's `evaluate_brdf()` call for the directional light
   already sits.

## Sample integration

**Extends `samples/lighting_demo` (M8)**, not a new sample — this spec's
own reasoning: the sample already has the directional light, the
Cook-Torrance BRDF, and a scene with meaningful depth range (orbiting
lights at varying distances); shadows are a visual *addition* to that
existing scene, not a new mechanism requiring a fresh demonstration
context (unlike M7->M8's own reasoning for adding `lighting_demo` as a
new sample, which was driven by a new *light population* mechanism, not
present here). A **ground plane** is added (a simple hardcoded quad, two
triangles, reusing the existing vertex format) since the current sphere
grid has no surface a viewer can use to visually judge shadow
correctness (spheres casting shadows onto empty space, or onto each
other only at glancing angles, is a weak demonstration) — this is the
one new geometry `lighting_demo` needs. A runtime toggle (a new key,
mirrors M8's `Key::H` heatmap-toggle precedent) switches shadow sampling
on/off for before/after comparison screenshots.

`samples/pbr_demo`/`samples/textured_mesh_demo`/`samples/triangle_demo`
are not extended with shadows (no ground plane, no obvious benefit) —
confirmed (not assumed) during implementation that any shared shader
change (e.g. a new descriptor binding) does not break their existing
render path, mirroring M8's own confirmation that `pbr_demo`/
`textured_mesh_demo` still worked after the light-buffer descriptor
changes.

## Testing strategy

GPU-independent unit tests (CI, per KI-0001, mirroring M7/M8's struct-
layout `static_assert`/`offsetof` coverage style, extended with real
pure-function tests per R8 — this spec has more CPU-testable logic than
M7/M8 did):
- `ShadowCascadeData` struct size/layout tests (mirrors `LightData`/
  `ClusterLightRange`).
- `compute_cascade_splits()`: verify the practical split scheme's output
  against hand-computed expected values for a few (near, far, lambda)
  inputs (pure math, deterministic, no GPU involved) — e.g. verify
  monotonically increasing splits, verify `lambda = 0` reduces to pure
  uniform splits and `lambda = 1` reduces to pure logarithmic splits (a
  strong, easy-to-assert correctness property of the blend formula
  itself).
- `compute_cascade_view_projection()`: verify the resulting matrix
  correctly transforms the cascade's own frustum corners into the
  `[-1, 1]` NDC range (a property that must hold for *any* correct
  implementation, testable without needing a GPU or a rendered image),
  and verify texel-snapping produces a translation that is an exact
  multiple of the world-space texel size for a few test inputs.

Manual/GPU-dependent validation (not CI): `slangc -target glsl` layout
verification of `ShadowCascadeData` (mirrors M5 T012/M6 T007/M7/M8's
technique), `samples/lighting_demo`'s visual output (shadows visibly
present, moving correctly with light direction and camera), before/after
toggle screenshots, the originally required RenderDoc inspection of the
4-layer shadow pass executing before color with plausible per-cascade
depth content (capture not performed; explicitly waived by the
2026-10-12 amendment above), and a Vulkan-validation-clean run.

## Risks / open watch-items during implementation

- The depth-only offscreen RHI addition (see approval gate) is
  genuinely new, larger surface area than M8's compute pipeline — budget
  real investigation time for Vulkan image-array view creation (array
  view for sampling vs. per-layer views for rendering, both needed
  simultaneously from the same `VkImage`), depth-only
  `VkPipelineRenderingCreateInfo` configuration, and comparison-sampler
  setup (a genuinely new sampler kind this engine has never created).
- Cascade split / view-projection math (R1/R2) must exactly match
  between the CPU-side computation (`cascade_math.hpp`, uploaded once per
  frame) and the fragment shader's cascade-selection logic (the
  `far_split_depth` comparison) — a subtle sign or range-convention
  mismatch here would silently select the wrong cascade for some
  fragments. Unlike M8's cluster-index formula (duplicated in two
  shaders), here the split computation lives in **one place** (C++,
  R8's testable pure function) and is uploaded as data — the fragment
  shader only *compares against* uploaded values, not re-deriving the
  split scheme itself, which is a stronger correctness position than
  M8's cross-shader-duplication pattern.
- `kCascadeCount = 4` / `kShadowMapResolution = 2048` are provisional,
  honestly-documented, easily-adjusted constants (mirrors `kMaxLights`)
  — do not let them be treated as an architectural ceiling; 2048 was
  chosen as a reasonable default matching common real-time engine
  practice (research.md sources), not benchmarked against this engine's
  actual GPU budget (no performance target has been set for shadow-pass
  cost — track as a watch-item, not a blocker, mirroring this project's
  "measure before optimizing" priority).
- Normal offset / slope-scaled bias constants (`bias_min`, `bias_max`,
  normal-offset magnitude) are scene/resolution-dependent tuning
  parameters with no single universally-correct value (every researched
  source describes them as requiring visual tuning per scene) — expect
  an implementation task to include manual visual tuning against
  `lighting_demo`'s specific geometry/light setup, not a
  first-attempt-correct formula.
- Point-light shadows are deferred (research.md Question 3) — do not
  accidentally scope-creep the `ShadowCascadeData`/descriptor-binding
  design in a way that forecloses a future cube-map-array addition
  (e.g. keep the shadow-map-array binding's shader type as a generic
  `texture2DArray` today, not something CSM-cascade-specific in naming,
  so a future point-light shadow atlas can plausibly reuse the same
  descriptor-slot pattern without a rename).

## Task breakdown

See `tasks.md`.
