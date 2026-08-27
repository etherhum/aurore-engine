# Spec: 0006 — Materials (M6)

Status: DONE (2026-08-27). All requirements and acceptance criteria
met — see plan.md, research.md, and MILESTONES.md for full as-built
detail, including two real Vulkan validation bugs found and fixed
while adding the material descriptor binding (T005), and two
documented, deliberate deviations from plan.md's original wording
(T006: `MaterialSlotAllocator` implemented but not wired into the
production path — slot ownership had to move behind `Device` instead;
T009: the two-material sample splits one mesh's draw calls rather
than using two separate mesh objects, since no per-object model matrix
exists in this sample yet).

## Summary

Build a minimal material data model (Phase 6 per `ROADMAP.md`) on top of
M5's shader system (`engine/shader_system`) and M3/M4's bindless
texture + deferred-deletion RHI: a new `engine/materials/` module
providing `MaterialInstance` — a shader/pipeline reference plus a small
set of scalar parameters (albedo color, roughness, metallic) and zero
or more bindless texture indices — bound to shaders via one additional
bindless-indexable GPU buffer and a `material_index` field added to the
existing push constant. Prove the model with a sample rendering two or
more objects with distinct materials sharing one pipeline.

## Motivation

`ROADMAP.md` places Phase 6 (Materials) immediately after Phase 5
(Shader System, done as M5) and before Phase 7 (PBR). M5's spec and
`PROJECT_STATUS.md` both recorded Materials as the reason the shader
system needed reflection and permutations in the first place: "Materials
(Phase 6) will need multiple shader variants (permutations) and a way to
bind per-material parameters." M4 (Resource Lifetime Correctness) was
itself pulled forward specifically because Phase 6 was diagnosed as
needing safe runtime texture/buffer create-destroy (TD-0002, resolved).
M6 is the first milestone that actually spends both of those
investments: it introduces the first per-object data that varies at
runtime (previously the engine had exactly one static mesh and one
static texture) and the first non-trivial reuse of M4's
`DeferredDeletionQueue` outside of texture reload.

**Correction to a `PROJECT_STATUS.md` ambiguity:** `PROJECT_STATUS.md`'s
M5 entry describes M5 as having delivered "reflection-driven descriptor-
layout validation" — accurate — but this must not be read as "dynamic
descriptor layout generation from reflection." M5's actual, verified
mechanism (T015) is: the Vulkan descriptor/pipeline layout is still
hand-maintained C++ (`vulkan_pipeline.cpp`, `vulkan_descriptors.hpp`),
and reflection data is used only to *validate*, at shader-load time,
that a compiled shader's actual (set, binding) for a given named
resource matches the RHI's hand-maintained constants — failing loudly
on mismatch instead of silently mis-rendering. M6 continues this exact
model: any new material-parameter binding is hand-added to the Vulkan
layout code, then validated against reflection the same way M5's T015
validated the bindless texture binding. Full reflection-driven dynamic
layout generation remains explicitly out of scope (see Non-goals).

## Requirements

- R1: A new `MaterialInstance` data type (in `engine/materials/`)
  holding: a reference to a compiled shader/pipeline, a fixed small set
  of scalar parameters (albedo color as `vec3`/`vec4`, roughness as
  `float`, metallic as `float` — exact packing decided in plan.md), and
  zero or more bindless texture indices (reusing M3's existing
  `Texture`/bindless-index mechanism, not a new texture system).
- R2: Material parameters are uploaded to the GPU in a form indexable
  by a single small integer (`material_index`) from shaders, using one
  additional GPU-side buffer binding (mechanism decided in plan.md/
  research.md) — not a new descriptor set per material, and not a
  full descriptor-set-per-material-instance model.
- R3: The existing push constant (`vulkan_pipeline.cpp`,
  currently 80 bytes: `view_projection` + `bindless_texture_index` +
  padding) is extended with a `material_index` field, staying within
  Vulkan's guaranteed minimum push constant size (128 bytes) — the
  exact new layout is specified in plan.md, including a size/alignment
  check (`static_assert`) mirroring the existing one.
- R4: Creating and destroying `MaterialInstance`s at runtime (assigning
  a new material, unloading one) must be safe under Vulkan validation
  with frames actively in flight — reusing M4's `DeferredDeletionQueue`
  for freeing a material's parameter-buffer slot, mirroring
  `VulkanDevice::destroy_texture`'s existing pattern (bindless slot free
  bundled with underlying resource release in a single deferred
  callback).
- R5: Any new Vulkan descriptor/pipeline-layout binding introduced for
  material parameters is hand-written (not generated from reflection,
  per the Motivation correction above) but validated against the
  compiled shader's own reflection data at load time, the same way M5's
  T015 validated the bindless texture binding — mismatches fail loudly
  at startup, not silently at render time.
- R6: At least one sample demonstrates two or more objects, sharing the
  same pipeline/shader, rendered with distinct `MaterialInstance`s
  (different scalar parameters and/or different bound textures) in the
  same frame — proving `material_index` actually selects distinct data
  per draw call, not just a single hardcoded material.
- R7: Validation layers remain enabled unconditionally in Debug builds
  (same standard as M2-M5); zero unexplained validation warnings caused
  by this milestone's changes.
- R8: Unit tests cover what is reasonably testable without a GPU/without
  a live Vulkan device (e.g. material parameter packing/layout logic,
  slot allocation logic if a new allocator is introduced, any pure
  scheduling logic added on top of `DeferredDeletionQueue`) —
  consistent with the project's existing GPU-in-CI limitation
  (`docs/known-issues.md` KI-0001).

## Non-goals (explicitly out of scope for this spec)

- **Material graph / node-based material authoring** — materials remain
  a fixed, hand-defined struct of scalar parameters and texture
  indices; no expression graph, no node editor, no user-authorable
  parameter schema.
- **Material editor UI** — no editor exists yet (Phase 11 per
  `ROADMAP.md`); materials are constructed in C++ for M6.
- **Multiple material "types"/templates/schemas** — M6 defines exactly
  one material parameter layout (see plan.md); different shading models
  with different parameter sets are future work, not M6.
- **Dynamic/reflection-generated descriptor layouts** — see the
  Motivation correction above. M6 continues M5's hand-maintained-layout-
  plus-reflection-validation model; generating the Vulkan descriptor/
  pipeline layout dynamically from `ReflectionData` remains deferred to
  a future phase, only if a concrete need for it is later diagnosed
  (mirrors the same "no speculative engineering" rationale
  `PROJECT_STATUS.md` already used for Phase 4b/job-system-v0/
  `VK_EXT_descriptor_heap`).
- **Full PBR / lighting model** — Phase 7. M6's shading remains whatever
  simple (currently unlit/minimally-lit) shading M5 already ported to
  Slang; scalar parameters (albedo/roughness/metallic) are stored and
  plumbed through to the shader for M6's proof-of-concept, but a
  correct physically-based BRDF consuming them is explicitly Phase 7's
  job, not M6's.
- **Texture streaming / async transfer at scale** — Phase 4b, deferred
  per `PROJECT_STATUS.md`'s 2026-08-26 roadmap-change note; unaffected
  by M6.
- **Multi-material meshes / per-submesh material assignment** — M6
  assigns exactly one `MaterialInstance` per draw call (one mesh, one
  material). Splitting a single mesh into submeshes each with their own
  material is deferred; the sample proving R6 uses two *separate*
  drawable objects (e.g. two cubes), not one mesh with mixed materials,
  to keep this milestone's scope to the material-binding mechanism
  itself rather than mesh/submesh data structures. Revisit if a
  concrete asset/content need for multi-material meshes arises (likely
  around Phase 9/asset pipeline work).
- **Material parameter hot-reload as a first-class feature** — M5's
  shader hot reload continues to work unmodified underneath (a
  recompiled shader still reads `material_index` and the parameter
  buffer the same way); M6 does not add a *parameter*-value hot-reload/
  live-tweak workflow (e.g. no runtime UI slider) — that is editor
  territory (Phase 11).

## Open questions (require human decision before/while implementing)

None currently outstanding. The one point that could plausibly have
gone either way — the GPU-side representation of per-material
parameters (per-material descriptor array entry vs. one shared indexed
buffer) — is resolved in plan.md/research.md with a concrete
recommendation (single fixed-capacity indexed storage buffer, mirroring
the existing `kMaxTextures`-style fixed-upper-bound precedent) rather
than left open, since it follows directly from precedent already set by
M3's `BindlessSlotAllocator`/`VulkanBindlessDescriptors` and does not
change public API, threading, or serialization format. Flagged here per
AGENTS.md Section 8 in case the human disagrees with the recommendation
before implementation starts.

## Acceptance criteria

- `engine/materials/` builds as a new module, depending on
  `aurore_shader_system`, `aurore_rhi`, and `aurore_render_graph` (not
  the reverse — those modules do not depend on `engine/materials`).
- A sample (extended `textured_mesh_demo` or a new sample) renders 2+
  objects sharing one pipeline with visibly distinct materials
  (different color and/or different bound texture), confirmed by
  manual run + screenshot/RenderDoc capture.
- The extended push constant's `static_assert`-checked size stays
  within Vulkan's guaranteed 128-byte minimum push constant size,
  documented alongside the existing 80-byte assertion's comment style.
- Destroying and recreating `MaterialInstance`s at runtime, with frames
  actively in flight (mirroring M4's acceptance-criteria pattern: a
  loop that creates/destroys materials while rendering, not just once
  at shutdown), produces zero Vulkan validation warnings.
- A deliberately-mismatched material-parameter binding (temporarily
  changed hand-maintained constant, mirroring M5 T015's negative-case
  test) is caught at shader-load time with a clear diagnostic, not a
  silent mis-render — verified manually, then reverted.
- Unit tests cover material parameter packing/layout and any new slot-
  allocation/scheduling logic, GPU-independent, consistent with
  KI-0001.
- Zero Vulkan validation warnings introduced by this milestone overall.
- `PROJECT_STATUS.md`, `FEATURES.md`, `MILESTONES.md` updated per
  AGENTS.md Section 4 once implementation and convergence are complete
  (not part of this spec-authoring pass).
