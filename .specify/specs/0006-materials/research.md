# Research: 0006 — Materials (M6)

## GPU representation of per-material parameters — options considered

The human-approved constraint (see task prompt / spec.md R1-R2) is:
each material has a small set of scalar parameters plus texture
indices, bound to shaders via a bindless-style indexed mechanism, with
the existing push constant extended to carry a `material_index`. Three
concrete Vulkan mechanisms satisfy that constraint; this section
evaluates them against M6's actual scale (a handful of materials, not
thousands) and existing project precedent.

### Option A — Single storage buffer, array-of-structs, index = array subscript (CHOSEN)

One `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER` descriptor, bound once at
device-init time, backed by one persistently-mapped `VkBuffer` sized
`kMaxMaterials * sizeof(MaterialParams)`. `material_index` (from the
push constant) indexes directly into the array in the shader:
`materials[material_index].albedo`. Updating a material's parameters is
a plain CPU memory write into the mapped buffer at the material's
offset — no descriptor write, no new Vulkan object.

**Pros:**
- Exactly one descriptor allocated for the lifetime of the device,
  written once — no per-material `vkUpdateDescriptorSets` calls, no
  per-material `VkBuffer`/`VmaAllocation` lifetime to track beyond
  "which slot in the shared array."
- Matches the exact shape of `VulkanBindlessDescriptors`'
  `kMaxTextures = 1024` precedent ("generous fixed upper bound; cheap
  to allocate, avoids near-term reallocation," `vulkan_descriptors.hpp`
  comment) — same reasoning applies at `kMaxMaterials = 256`.
- GPU-cache-friendly: all material data is contiguous; a shader reading
  `materials[i]` for consecutive draw calls benefits from spatial
  locality that N independent small UBOs would not offer.
- Storage buffers do not require the 64KB-ish typical device limit that
  uniform buffers are commonly restricted to in practice (`maxUniform
  BufferRange` is often far smaller than `maxStorageBufferRange` on
  real hardware) — irrelevant at M6's tiny scale, but means growing
  `kMaxMaterials` later (Phase 7+) is not constrained by a uniform-
  buffer-specific device limit.
- Directly reuses the deferred-deletion pattern already proven for
  bindless texture slots (M4) for slot lifetime, with no new
  synchronization primitive.

**Cons:**
- All materials' data is one buffer; a single write to any material
  invalidates that whole buffer's residency from a caching perspective
  in the strictest sense (in practice, one 32-byte struct write is
  negligible compared to reading it in a fragment shader per pixel —
  not a real concern at M6's scale of tens of draws per frame, and
  moot at hundreds).
- Storage buffers require `readonly buffer`/`StructuredBuffer`-style
  shader syntax rather than a `cbuffer`/`ConstantBuffer` — a minor
  shader-authoring difference from a "true" per-material UBO, not a
  functional limitation.

### Option B — Bindless array of UNIFORM_BUFFER descriptors, one per material

Mirrors the *texture* bindless model exactly: a
`VARIABLE_DESCRIPTOR_COUNT` array of `VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER`
descriptors at one binding; each `MaterialInstance` gets its own small
`VkBuffer` + `VmaAllocation`, written into a bindless slot via
`vkUpdateDescriptorSets` (`UPDATE_AFTER_BIND`, same as
`VulkanBindlessDescriptors::write_texture`). `material_index` selects
the slot the same way `bindless_texture_index` already does.

**Pros:**
- Structurally identical to a pattern already implemented and proven
  (`VulkanBindlessDescriptors`) — lowest conceptual novelty.
- Each material's data genuinely is an independent GPU object, which
  would matter if materials needed independent lifetimes/residency
  decisions (e.g. streaming individual materials in/out of GPU memory)
  — not a real M6 need (see spec.md non-goals: no streaming yet,
  Phase 4b).

**Cons (why rejected for M6):**
- N materials means N `VkBuffer` + N `VmaAllocation` objects, each
  wrapping a handful of bytes of actual data (a 32-byte `MaterialParams`
  struct) — significant allocation/bookkeeping overhead per byte of
  useful data compared to Option A, with no offsetting benefit at M6's
  scale (a few materials in one sample).
- Every material parameter *edit* (not just creation) would need a
  `vkUpdateDescriptorSets` call if the underlying buffer is replaced,
  or a persistently-mapped-per-buffer write if not — either way, N
  small buffers to manage instead of one, for no capability M6 or the
  currently-known Phase 7 (PBR) roadmap actually needs.
- `VARIABLE_DESCRIPTOR_COUNT` + `UPDATE_AFTER_BIND` machinery for
  uniform buffers duplicates complexity the texture array already
  carries, applied to a case (tiny, fixed-shape structs) that doesn't
  need per-item independence.

### Option C — Single uniform buffer + `vkCmdBindDescriptorSets` with dynamic offset per draw

A `VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC` descriptor bound once,
with a per-draw dynamic offset (`vkCmdBindDescriptorSets`'s
`pDynamicOffsets`) selecting which material's data is visible,
instead of an explicit `material_index` shader-side array subscript.

**Cons (why rejected):** requires an actual `vkCmdBindDescriptorSets`
call per draw with a different dynamic offset — this reintroduces
exactly the per-draw descriptor-set-binding-call overhead the project's
existing single-global-bindless-set model (spec 0003 Q2, ADR-adjacent
decision to use classic Descriptor Indexing) was chosen specifically to
avoid. It also doesn't naturally extend to letting a shader read
*multiple* materials' data in the same invocation (e.g. blending) the
way an explicit array index does, and it conflicts with the "no new
descriptor set per material" requirement (spec.md R2) more directly
than Options A/B, since dynamic-offset descriptors are conventionally
paired with re-binding per draw rather than a single bind for the whole
frame.

### Decision

**Option A** (single fixed-capacity storage buffer, array-of-structs,
`material_index` as array subscript). It is the simplest mechanism that
satisfies spec.md's requirements, has the fewest new Vulkan objects,
directly extends an already-proven precedent
(`VulkanBindlessDescriptors`'s fixed-capacity-array philosophy) instead
of introducing a structurally new one, and defers any actual need for
per-material independent GPU objects until a concrete use case (e.g.
per-material streaming) is diagnosed — consistent with the project's
established anti-speculative-engineering stance (see
`PROJECT_STATUS.md`'s Phase 4b/job-system-v0/`VK_EXT_descriptor_heap`
precedents).

## Push constant budget check

Vulkan guarantees `maxPushConstantsSize >= 128` bytes
(`VkPhysicalDeviceLimits::maxPushConstantsSize`, core spec minimum,
unchanged since M2/M3's original 80-byte push constant was sized
against this same guarantee — see spec 0003). The current struct:

```
offset  0, size 64: mat4 view_projection
offset 64, size  4: uint32 bindless_texture_index
offset 68, size 12: padding
total: 80 bytes
```

Adding a 4-byte `material_index` at offset 68 (replacing 4 of the
existing 12 padding bytes, leaving 8 bytes padding to keep the struct's
overall 16-byte alignment) keeps the total at exactly 80 bytes — no
increase at all, and 48 bytes of headroom remain below the 128-byte
guaranteed minimum for any future push-constant field (e.g. a second
texture index, a per-draw flags word) without needing to query
`maxPushConstantsSize` at runtime or fall back to a non-push-constant
path. This was confirmed by direct arithmetic against the existing
`static_assert(sizeof(PushConstants) == 80)` — no new tooling or
empirical measurement needed (unlike M5's matrix-layout finding, which
required empirical `slangc -target glsl` inspection because compiler
behavior, not arithmetic, was in question).

## Deferred-deletion reuse for material slots

M4's `DeferredDeletionQueue` (`engine/rhi/vulkan/src/
vulkan_deletion_queue.hpp`) is generic over "what to run once eligible"
via `std::function<void()>` — it has no concept of textures, buffers,
or pipelines baked in; `VulkanDevice::destroy_texture`'s existing
callback (bindless slot free + image destroy, bundled) is exactly the
shape a material-slot-free callback needs (slot free + optionally a
texture destroy if the material owns one), confirming R4 requires zero
new mechanism, only a new callback body reusing the exact same queue
instance already owned by `VulkanDevice`. This was verified by reading
`VulkanDevice::destroy_texture` (`vulkan_device.cpp:189-202`) directly
rather than assumed from the M4 spec/plan alone.

## Prior art referenced

- Existing repository precedent: `VulkanBindlessDescriptors`/
  `BindlessSlotAllocator` (M3, `engine/rhi/vulkan/src/
  vulkan_descriptors.hpp`) — the fixed-capacity-array, allocate/free
  slot-index pattern this milestone's `MaterialSlotAllocator` and
  material buffer directly extend.
- `DeferredDeletionQueue` (M4, `engine/rhi/vulkan/src/
  vulkan_deletion_queue.hpp`) — reused verbatim, no modification
  needed.
- General industry practice of a single "material/object data" SSBO
  indexed by an integer ID passed via push constant or instance data
  (a widely-used bindless-rendering pattern, e.g. as described in
  public bindless-rendering engineering blog posts and GDC/SIGGRAPH
  bindless-texturing talks already referenced by M3's research.md) —
  used here as a validation that Option A is a known-sound pattern at
  small-to-large scale, not as a specific citation this milestone
  depends on.
