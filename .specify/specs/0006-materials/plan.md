# Plan: 0006 — Materials (M6)

Status: COMPLETE — historical as-delivered milestone; see dated scope amendment below and tasks.md for evidence (reconciled 2026-10-06).

## As-delivered amendment (2026-10-06)

Spec.md R6 records two material draws over one cube's index ranges, not
the originally required separate objects (tasks.md T009/T011). No reusable
submesh-assignment system is delivered. This authorized reconciliation
changes recorded acceptance scope today; no earlier approval is fabricated.
T006's backend slot-ownership refinement remains recorded in tasks.md.

## Module layout

New module `engine/materials/` (mirrors the `engine/shader_system/`,
`engine/render_graph/` pattern — depends on `aurore_core`,
`aurore_rhi`, `aurore_shader_system`, and `aurore_render_graph`; none
of those depend back on it):

```
engine/materials/
  include/aurore/materials/
    material_params.hpp     # POD parameter layout: albedo/roughness/
                              # metallic + texture indices (R1)
    material_instance.hpp   # MaterialInstance: pipeline handle +
                              # material_index (slot in the GPU buffer)
    material_slot_allocator.hpp  # thin wrapper reusing
                              # BindlessSlotAllocator's exact pattern
                              # (Vulkan-free, independently testable)
  src/
    material_instance.cpp
  CMakeLists.txt
```

`engine/materials` does not talk to Vulkan directly (ADR-0003 still
applies transitively — it calls `aurore_rhi`'s existing `Device`
interface for buffer creation/upload, exactly as sample code already
does for textures/meshes). It does not introduce any new Vulkan-facing
files in `engine/rhi/vulkan/` beyond the two small, targeted extensions
described below (pipeline layout, descriptor layout).

## GPU representation of material parameters — decision

**Decided: a single, fixed-capacity `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`
containing a tightly-packed array of `MaterialParams` structs, one
descriptor at (set 0, binding 1), bound once at startup (not per-frame,
not per-material) — materials are selected by a `material_index` field
in the existing push constant, indexing directly into this array in the
shader (`materials[material_index]`).** No new descriptor is allocated
per material; only a CPU-side buffer offset (`material_index *
sizeof(MaterialParams)`) is written to. See research.md for the full
options analysis (storage buffer array vs. bindless uniform-buffer-per-
material vs. dynamic uniform buffer offsets). This mirrors the same
"fixed generous upper bound, allocated once" precedent already
established by `VulkanBindlessDescriptors::kMaxTextures` (1024):

```cpp
// engine/rhi/vulkan/src/vulkan_descriptors.hpp (extended)
static constexpr std::uint32_t kMaxMaterials = 256;
```

`MaterialParams` (exact struct, `engine/materials/include/aurore/
materials/material_params.hpp`):

```cpp
struct MaterialParams {
    float albedo[4];              // rgba, alpha reserved (unused pre-PBR)
    float roughness = 0.5F;
    float metallic = 0.0F;
    std::uint32_t albedo_texture_index = kInvalidBindlessIndex;
    std::uint32_t _padding = 0;    // keep 32-byte, std430-friendly stride
};
static_assert(sizeof(MaterialParams) == 32);
```

A single roughness/metallic-carrying, one-albedo-texture struct is
deliberately the *only* layout M6 defines (per spec.md's "single
schema" non-goal) — enough to prove R6's two-distinct-materials
acceptance criterion (differing color and/or differing texture) without
speculatively covering parameters PBR (Phase 7) will actually need.
Expect this struct to be revisited, not treated as a frozen format,
once Phase 7 defines the real PBR parameter set.

### Slot allocation and lifetime

`MaterialSlotAllocator` (new, `engine/materials/`) is a direct copy of
`BindlessSlotAllocator`'s logic (free-list-on-counter, Vulkan-free,
unit-testable) — not because materials need a different algorithm, but
because it belongs to a different module (`engine/materials` should not
depend on an RHI-Vulkan-backend-private header) and has a different
capacity ceiling (`kMaxMaterials`, not `kMaxTextures`). If, during
implementation, sharing the exact same class proves cleaner (e.g. by
promoting `BindlessSlotAllocator` to a public `aurore_rhi` header), that
refactor is allowed as a small mechanical dependency cleanup — not an
architecture change — but is not required for M6 to be correct.

Destruction (`Device::destroy_material` or equivalent, exact API name
decided during T0xx implementation): reuses M4's
`DeferredDeletionQueue` exactly as `VulkanDevice::destroy_texture`
does — schedules a single callback that frees the material's slot
(pushes it back onto `MaterialSlotAllocator`'s free list) only once the
frame-in-flight window has cycled, per R4. No Vulkan object destruction
is needed for the slot free itself (there is no per-material
`VkBuffer`/`VkImage` — the whole point of the single-buffer design) —
but the hazard is the same class as TD-0002: without deferring the free,
a new material could be allocated the same slot and overwrite its data
in the shared buffer while an in-flight command buffer's draw call
(recorded with the old `material_index`) is still executing on the GPU,
reading stale-but-now-wrong data for that index. Deferring the slot
free through the exact same queue closes this hazard with the same
mechanism, rather than inventing a parallel one.

If a `MaterialInstance` owns its own texture(s) (as opposed to
referencing an existing, separately-owned `Texture`) and that texture
must be destroyed along with the material, the callback also calls the
existing `destroy_texture` path — which itself schedules its own
deferred callback (nesting deferred callbacks is fine; `schedule()` is
just an entry appended to `DeferredDeletionQueue::pending_`, per M4's
plan.md design).

## Push constant extension

Current push constant (`vulkan_pipeline.cpp`, 80 bytes total):

```cpp
struct PushConstants {
    float view_projection[16];              // offset  0, size 64
    std::uint32_t bindless_texture_index;   // offset 64, size  4
    std::uint32_t _padding[3];               // offset 68, size 12
};
static_assert(sizeof(PushConstants) == 80);
```

**New layout — `material_index` replaces 4 of the existing 12 padding
bytes; total size is unchanged at 80 bytes** (well within Vulkan's
guaranteed 128-byte minimum, same margin comment style as the existing
`static_assert`):

```cpp
struct PushConstants {
    float view_projection[16];              // offset  0, size 64
    std::uint32_t bindless_texture_index;   // offset 64, size  4
    std::uint32_t material_index;           // offset 68, size  4
    std::uint32_t _padding[2];               // offset 72, size  8
};
static_assert(sizeof(PushConstants) == 80);
```

This is a strictly additive change from the shader's point of view
(one new `uint` field in the push constant block) and requires no size
increase — chosen deliberately over appending `material_index` after
the existing padding (which would have pushed the struct to 96 bytes)
because there was already unused space. `bindless_texture_index` is
kept as-is for now (per-draw albedo override / debug use) rather than
immediately folded into `MaterialParams::albedo_texture_index`; see
Open follow-up note below.

**Open follow-up note (not a blocking question, a documented
implementation decision to make during T0xx, not before):** whether
`bindless_texture_index` in the push constant becomes redundant with
`MaterialParams::albedo_texture_index` and should be removed once
materials exist, or whether both are kept (push-constant override wins
for non-material draws, e.g. debug/UI quads) is an implementation
detail with no architectural consequence either way — decide pragmatically
when wiring the sample (R6) based on what keeps `textured_mesh_demo`'s
existing non-material code path (if kept alongside the new
material-driven path) simplest.

## Vulkan descriptor/pipeline layout changes

`vulkan_descriptors.hpp`/`.cpp` (extended, not rewritten): a second
descriptor, `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`, fixed count (not
`VARIABLE_DESCRIPTOR_COUNT` — capacity is a compile-time constant,
`kMaxMaterials`, allocated once, unlike the texture array which
legitimately varies in count over the run), added to the same set 0
bindless descriptor set layout, at binding 1 (binding 0 remains the
existing bindless texture array — see `kBindlessDescriptorBinding`).
New named constants, mirroring `kBindlessDescriptorSet`/
`kBindlessDescriptorBinding` (`engine/rhi/include/aurore/rhi/
descriptor.hpp`):

```cpp
inline constexpr std::uint32_t kMaterialBufferDescriptorSet = 0;
inline constexpr std::uint32_t kMaterialBufferDescriptorBinding = 1;
```

`vulkan_pipeline.cpp`'s pipeline layout creation is extended only in
the push-constant-range size/content sense described above; the
descriptor set layout itself (`bindless_set_layout_`, passed in at
`VulkanPipelineManager` construction) already flows through unchanged —
it is `VulkanBindlessDescriptors`'s job (in `engine/rhi/vulkan/`) to own
both bindings under one `VkDescriptorSetLayout`, not
`VulkanPipelineManager`'s.

The material parameter buffer itself is created once (device init time,
alongside the existing bindless texture descriptor pool/set
allocation), persistently mapped (VMA `VMA_ALLOCATION_CREATE_MAPPED_
BIT`, same pattern used for other CPU-writable GPU buffers in this
codebase), and updated by writing directly into the mapped pointer at
`material_index * sizeof(MaterialParams)` when a `MaterialInstance`'s
parameters change — no `vkUpdateDescriptorSets` call needed per
material edit (unlike the texture array, where each new texture *is* a
new descriptor write; here there is exactly one descriptor, written
once at startup, pointing at the whole buffer).

## Reflection validation (mirrors M5 T015)

`samples/textured_mesh_demo` (or the R6 sample) calls a new
`validate_material_buffer_binding()` helper (`engine/materials` or
alongside the existing `validate_bindless_texture_binding()` in sample
code — decide during implementation based on which keeps the helper
reusable across samples without over-engineering a facility only two
call sites use), parsing the fragment shader's `ReflectionData`
(`engine::shader_system::parse_reflection_json`, already public from
M5) and asserting the shader's actual (set, binding) for its
`materials` storage-buffer parameter matches `kMaterialBufferDescriptorSet`/
`kMaterialBufferDescriptorBinding`, throwing with a clear diagnostic on
mismatch — exactly the same shape as T015's bindless-texture-binding
validation, applied to the new binding (R5).

## Sample integration

As delivered (spec.md R6 amendment, 2026-10-06), extend
`samples/textured_mesh_demo` with two `draw_indexed` calls over separate
index ranges of the same cube, each selecting its own `MaterialInstance`.
Original planning proposed separate cubes or a new `materials_demo`;
neither was delivered. Existing camera/mesh/render-graph plumbing is
reused, and no general submesh-assignment system is introduced.

The sample also exercises R4's runtime create/destroy
requirement (a loop that creates and destroys a `MaterialInstance`
periodically while rendering, mirroring M4's texture-reload-loop
pattern) — not just two materials created once at startup and never
touched again, since that would under-test the actual TD-0002-class
hazard R4 exists to prevent.

## Testing strategy

GPU-independent unit tests (run in CI, consistent with
`docs/known-issues.md` KI-0001):
- `MaterialParams` struct size/layout assertions (compile-time, not a
  runtime test, but confirmed present).
- `MaterialSlotAllocator`'s allocate/free logic (mirrors
  `test_rhi_types.cpp`'s existing `BindlessSlotAllocator` coverage:
  sequential allocation, free-list reuse, allocated_count bookkeeping).
- Any new deferred-deletion scheduling behavior specific to materials
  (if it turns out to need logic beyond directly reusing
  `DeferredDeletionQueue` as-is, which is the expectation — no new
  scheduling logic is anticipated here, only a new callback body).

Manual/GPU-dependent validation (not CI): the two-materials sample's
visual output (RenderDoc capture), the runtime create/destroy loop
under Vulkan validation layers (R4/acceptance criteria), and the
deliberately-mismatched-binding negative-case test (R5, mirrors M5
T015's negative case).

## Risks / deviations to watch during implementation

- Persistently-mapped buffer writes from the CPU while the GPU may be
  reading a *different* slot of the same buffer are safe (no
  read/write hazard on the same memory), but writing into a slot that
  is about to be freed/reused needs the deferred-free ordering
  described above — do not skip R4's deferred-free path "because it's
  just a CPU write" reasoning; the hazard is about the *old* material's
  data being overwritten while its slot index is still referenced by
  an in-flight draw, not about the write mechanism itself.
- Watch for `std430`/storage-buffer alignment rules (16-byte struct
  alignment for arrays of structs) when finalizing `MaterialParams`'
  exact field order — the 32-byte, power-of-two-friendly layout above
  is chosen to sidestep this, but verify empirically (via `slangc
  -target glsl`, same technique M5's T012 used for the matrix bug) once
  a real shader consumes it, rather than assuming correctness from the
  C++ struct alone.
- Do not let `kMaxMaterials = 256` become a silent hard limit anyone
  hits without a clear error — R6/R4's sample should assert/log clearly
  if `MaterialSlotAllocator` exhausts its capacity, rather than
  wrapping/corrupting silently.

## Task breakdown

See `tasks.md`.
