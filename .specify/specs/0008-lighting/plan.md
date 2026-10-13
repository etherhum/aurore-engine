# Plan: 0008 — Lighting (M8, Phase 8: multi-light storage + culling)

Status: APPROVED (2026-08-27, compute capability per tasks.md T001); COMPLETE — tasks T001-T015 and closure recorded 2026-08-27; reconciled 2026-10-06.

**Acceptance amendment — 2026-10-12:** The human's pre-M15 manual
verification authorization (quoted in spec.md) accepts the historical M8
manual evidence and waives the missing RenderDoc compute-pass/buffer
capture, including inspection of ordering, barriers and buffer contents.
The capture was not performed; screenshots/heatmap are visible-output
evidence, not inspection of GPU pass contents. Runtime, test and
Vulkan-validation requirements are unchanged. This dated acceptance is
not a new run or backdated evidence; see tasks.md T014/T015. The COMPLETE
header is historical delivery; `MILESTONES.md` owns current index closure.

**Read `research.md` first** — this plan implements its decisions:
clustered forward shading, `kMaxLights = 64`, directional + point lights
only, and — critically — **a new compute-pipeline capability in the RHI
and render graph, explicitly human-approved on 2026-08-27** (see the
resolved architecture approval gate and tasks.md T001).

## Architecture approval gate (resolved 2026-08-27)

This is the one item in this plan that changes the RHI's public API
surface (AGENTS.md Section 7 / Constitution Section 7): adding a
compute pipeline type + dispatch command + a render-graph compute pass
kind. It is purely additive (no existing graphics-pipeline API changes),
and reuses ADR-0006's existing Synchronization2 barrier machinery for
compute<->fragment hazards (no new synchronization model). Concretely:

- `engine/rhi/include/aurore/rhi/pipeline.hpp`: add `ComputePipelineDesc`
  (a single `ShaderModuleDesc` with `stage = ShaderStage::Compute`, plus
  a descriptor-set-layout reference — reusing the existing set-0 bindless
  layout rather than inventing a second one, since the light-list build
  pass only needs to read the light buffer and write two new buffers,
  all of which fit as new bindings in the same set-0 layout, mirroring
  M6/M7's binding-addition pattern).
- `engine/rhi/include/aurore/rhi/device.hpp`: add
  `create_compute_pipeline(const ComputePipelineDesc&) -> PipelineHandle`.
- `engine/rhi/include/aurore/rhi/command_list.hpp`: add
  `dispatch(std::uint32_t group_x, std::uint32_t group_y,
  std::uint32_t group_z)`, and a way to bind a compute pipeline
  (mirroring the existing `bind_pipeline`/`draw_indexed` shape).
- `engine/render_graph/`: add a compute `Pass` kind (alongside the
  existing graphics-pass kind) so the graph's topological sort and
  compiled barrier schedule (ADR-0006) can place a
  `VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT` write-then-
  `VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT` read barrier between the
  light-list build pass and the main color pass, exactly as it already
  does for the existing color/depth->present ordering.

**Resolved:** human approval recorded 2026-08-27 in tasks.md T001 before
implementation. The CPU-side fallback in research.md Question 4 remains
historical rejected-alternative analysis, not an active pending gate.

## Module layout

**New `engine/lighting/` module** (unlike M7, which deliberately did NOT
create one) — this is exactly the point research.md/M7's plan.md flagged
as the trigger: Phase 8 needs a real `Light` type, multi-light storage,
and cluster-culling data structures, which M7's plan explicitly
anticipated moving/creating a home for. Mirrors `engine/materials/`'s
existing shape (a small C++ module: POD structs + a slot/array manager +
`static_assert`-verified GPU layouts, no rendering logic itself — the
BRDF/lighting *math* stays in the shader, same as M6/M7).

Contents:
- `engine/lighting/include/aurore/lighting/light_data.hpp` — GPU-side
  per-light struct (replaces `engine/materials/light_params.hpp`'s
  single-instance struct; see "Data layout" below). `LightParams`
  (M7) is **removed**, not kept alongside — mirrors spec.md's Motivation
  ("Phase 8 replaces, not extends" M7's struct), and its Vulkan
  descriptor binding constants are renamed/repurposed in
  `descriptor.hpp` (see below) since a single-instance UBO no longer
  matches the new per-light storage-buffer-array model.
- `engine/lighting/include/aurore/lighting/cluster_config.hpp` —
  compile-time/constructor-configured cluster-grid dimensions
  (`kClusterGridX/Y/Z`) and `kMaxLights`.
- `engine/lighting/src/` — any CPU-side helper (e.g. a thin
  `LightBuffer` wrapper around the RHI storage buffer + a
  `set_light(index, LightData)` API mirroring `MaterialSlotAllocator`'s
  shape from M6, though a full slot-allocator is likely unnecessary
  here — see "Light population" below for why a simple dense array is
  sufficient for M8, unlike M6's materials which needed create/destroy
  semantics).

## Data layout

```cpp
// engine/lighting/include/aurore/lighting/light_data.hpp
// std430 storage-buffer layout (NOT std140 — this is a storage buffer
// array, like MaterialParams, not a single-instance UBO like M7's
// LightParams was).
enum class LightType : std::uint32_t { Directional = 0, Point = 1 };

struct LightData {
    float position_or_direction[3]; // offset  0: world-space position
                                     // (point) or direction (directional)
    float range = 0.0F;             // offset 12: point-light range/radius
                                     // (0 = directional, ignored)
    float color[3] = {1, 1, 1};     // offset 16
    float intensity = 1.0F;         // offset 28
    std::uint32_t type = 0;         // offset 32: LightType
    float _pad[3] = {0, 0, 0};      // offset 36..47: pad to 48 bytes
};
static_assert(sizeof(LightData) == 48);
```

```cpp
// Cluster metadata, one entry per cluster cell (X*Y*Z grid), std430.
struct ClusterLightRange {
    std::uint32_t offset = 0; // start index into the light index list
    std::uint32_t count = 0;  // number of lights in this cluster
};
static_assert(sizeof(ClusterLightRange) == 8);
```

Three new GPU buffers (all `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`, following
M6's fixed-capacity-buffer precedent rather than per-frame reallocation):
1. **Light data buffer** — `kMaxLights` (64) x `LightData`, fixed
   capacity, mirrors `MaterialParams`' buffer exactly (CPU writes via a
   `Device::update_lights(std::span<const LightData>)`-style call,
   analogous to `update_material`).
2. **Cluster range buffer** — `kClusterGridX * kClusterGridY *
   kClusterGridZ` x `ClusterLightRange`, written **only** by the compute
   pass (not CPU-writable) — GPU-internal working data, not
   author-facing.
3. **Light index list buffer** — flat `uint32` array, fixed capacity
   sized as `kClusterGridX * kClusterGridY * kClusterGridZ *
   kMaxLightsPerCluster` (a second small constant, e.g. 32 — the max
   number of lights any single cluster can reference; large enough not
   to visibly clip in the demo scene, small enough to keep the buffer
   size sane) — also GPU-internal, compute-pass-written only.

Cluster grid dimensions: `kClusterGridX = 16`, `kClusterGridY = 9`
(matches a 16:9 screen-tile aspect, mirroring DOOM 2016's published
grid per research.md), `kClusterGridZ = 24` (logarithmic depth slices,
same order of magnitude as the DOOM 2016 talk's published figures) —
these are compile-time constants for M8, not yet configurable per-camera
or per-quality-tier (that is a future-reconsideration point, not this
milestone's job).

**Descriptor bindings** (extends `engine/rhi/include/aurore/rhi/
descriptor.hpp`'s existing set-0 layout, same pattern as M6/M7's
additions):
```cpp
inline constexpr std::uint32_t kLightBufferDescriptorSet = 0;
inline constexpr std::uint32_t kLightBufferDescriptorBinding = 2; // reuses M7's slot 2 (M7's struct is replaced, not kept alongside)
inline constexpr std::uint32_t kClusterRangeBufferDescriptorBinding = 3; // new
inline constexpr std::uint32_t kLightIndexListBufferDescriptorBinding = 4; // new
```

## Culling compute pass

New Slang compute shader, e.g. `light_culling.comp.slang`, one thread
group per cluster cell (`kClusterGridX x kClusterGridY x kClusterGridZ`
dispatch, one thread per cluster or one thread-group per cluster with a
parallel-light-test loop — exact thread-group sizing decided during
implementation, not architecturally significant). Per cluster: compute
the cluster's view-space AABB (from its X/Y screen-tile bounds and
Z depth-slice bounds, per Olsson & Assarsson's documented formulas),
loop over all `kMaxLights` entries in the light data buffer, sphere-vs-
AABB test each point light (directional lights are *not* tested —
research.md Question 3 already notes a directional light affects every
cluster and is instead handled as an always-present entry the fragment
shader adds unconditionally, not stored in any cluster's index list),
append surviving light indices to this cluster's slice of the light
index list buffer, and write the resulting `(offset, count)` into the
cluster range buffer.

This pass runs once per frame, before the main color pass, added as a
new render-graph compute pass (see "Architecture approval gate" above)
with declared read access to the light data buffer and write access to
the cluster range + light index list buffers — the render graph derives
the compute->fragment barrier automatically, per ADR-0006, no manual
barrier placement in sample code.

## Fragment shader changes

`textured_mesh.frag.slang` (or successor) replaces its M7 single-light
read (`LightParams` UBO) with:
1. Compute this fragment's cluster index from `gl_FragCoord.xy` (screen
   tile) and view-space depth (logarithmic Z slice formula, matching the
   compute pass's slicing exactly — shared via a small Slang include or
   duplicated constants, decided during implementation).
2. Read that cluster's `(offset, count)` from the cluster range buffer,
   loop over `count` entries in the light index list buffer, accumulate
   each point light's contribution using the *same* Cook-Torrance BRDF
   M7 already implemented (point-light attenuation added: standard
   inverse-square falloff clamped/windowed by `range`, per the common
   `attenuation = saturate(1 - (d/range)^4)^2 / (d^2 + 1)` windowed
   inverse-square form used by Filament/UE4 — cited in research.md as
   the standard technique, not re-researched from scratch here since
   it's a well-established, uncontested formula, unlike the
   clustered-vs-tiled/deferred question).
3. Add the always-present directional light + ambient term exactly as
   M7 did (unchanged BRDF math for that one light), on top of the
   summed point-light contributions.

## Light population (sample-side, no scene/ECS)

**New `samples/lighting_demo`**, following M7's `pbr_demo` precedent
(new sample rather than extending `textured_mesh_demo`/`pbr_demo`
further). Hardcodes an array of e.g. 24-40 point lights (within
`kMaxLights = 64`) in C++ with varied positions, colors, and a simple
per-frame animation (e.g. orbiting around a static object grid) so that
which lights affect which clusters changes every frame — this is what
makes culling *visibly* provable rather than merely present in code.
Renders on a grid of PBR spheres/cubes (reusing M7's mesh generator) so
the existing BRDF's response to multiple simultaneously-visible lights
is also visually checkable.

**No slot allocator/create-destroy machinery** (unlike M6's
`MaterialSlotAllocator`): M8's lights are uploaded as one dense
`std::span<const LightData>` once per frame via `update_lights()` (values
can change every frame — position for animation — but the *set* of
active lights doesn't grow/shrink at runtime in this milestone, unlike
M6's materials which needed real create/destroy). A slot allocator would
be speculative infrastructure with no concrete consumer in M8 — deferred
until/if Phase 9/10's scene system needs runtime light add/remove.

## Debug visualization (supports acceptance criteria's "prove culling")

A minimal on-screen or logged **per-cluster light count** debug view is
added (e.g. a debug key toggling a fragment-shader visualization that
maps `count` to a heatmap color, or a simpler periodic log of
min/max/average cluster light counts) — enough to *demonstrate* (not just
assert) that culling is rejecting lights per-cluster rather than every
cluster trivially referencing all 64 lights. This is the concrete,
inspectable evidence the acceptance criteria require, mirroring how M3's
RenderDoc capture proved the render graph's barrier correctness rather
than just trusting the code.

## Testing strategy

GPU-independent unit tests (CI, per KI-0001, mirroring M6/M7's
`LightParams`/`MaterialParams` `static_assert`/`offsetof` coverage
style):
- `LightData`/`ClusterLightRange` struct size/layout tests.
- Any CPU-testable pure-math helper extracted for the cluster-index
  computation (e.g. the logarithmic-Z-slice formula) — if implemented as
  a small, shared, pure function rather than only inline shader code, it
  should be mirrored/tested on the CPU side (unlike the BRDF itself,
  which M7 correctly left shader-only per R9 — the *cluster indexing
  math* is simpler, deterministic, and worth a direct CPU-side unit test
  since it's easy to get the log-slice formula subtly wrong).

Manual/GPU-dependent validation (not CI): `slangc -target glsl` layout
verification of the new structs (mirrors M5 T012/M6 T007/M7's technique),
`samples/lighting_demo`'s visual output + the debug heatmap view +
the originally required RenderDoc inspection of compute-populated
cluster/index buffers and fragment consumption (capture not performed;
explicitly waived by the 2026-10-12 amendment above), and a
Vulkan-validation-clean run.

## Risks / open watch-items during implementation

- The compute-pipeline RHI addition (see approval gate) is genuinely new
  surface area with no prior precedent in this codebase — budget real
  investigation time for descriptor-set-layout reuse across
  graphics/compute pipelines (Vulkan requires pipeline layouts to be
  compatible, not necessarily identical, across bind points sharing
  descriptor sets) and for the render graph's barrier derivation to
  correctly handle a compute-write -> fragment-read edge it has never
  had to schedule before.
- Logarithmic Z-slice cluster-index math must match *exactly* between
  the compute pass (building the cluster grid) and the fragment shader
  (looking a cluster up) — a subtle off-by-one or precision mismatch
  here would silently misattribute lights to the wrong cluster. Sharing
  one Slang include (or one set of named constants) between both shaders
  is the safeguard, not independent reimplementation.
- `kMaxLights = 64` / `kMaxLightsPerCluster = 32` are provisional,
  honestly-documented, easily-raised constants (mirrors `kMaxMaterials`)
  — do not let them be treated as an architectural ceiling.
- Directional lights are deliberately excluded from the cluster/culling
  path (always-on, added once per fragment) — do not accidentally also
  add the single directional light into the point-light cluster test
  path; this would double-count it and also pollute cluster index lists
  with an entry that's meaningless to cull (a directional light has no
  meaningful bounding volume).

## Task breakdown

See `tasks.md`.
