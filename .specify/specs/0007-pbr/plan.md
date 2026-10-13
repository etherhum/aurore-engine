# Plan: 0007 — PBR (M7)

Status: COMPLETE — historical implementation and closure per tasks.md; approval records remain below (reconciled 2026-10-06).

## As-delivered amendment (2026-10-06)

The original leading decision sentence selected push constants, but the
same section's size analysis rejected that choice and selected a UBO.
Reconciled to the delivered UBO design below; no new API or historical
approval is claimed.

## Module layout — where new code lives

**Decision: no new `engine/lighting/` module for M7.** The single
hardcoded directional light + ambient color is treated as shader input
data owned by the same layer that already owns per-draw shader inputs —
the RHI's small light uniform buffer (see below), wired
up from sample code (`samples/pbr_demo` or extended `textured_mesh_demo`)
— exactly the same pattern M3's camera (view/projection) and M6's
material buffer already use. A dedicated `engine/lighting/` module is
deliberately deferred to Phase 8, when a real `Light` type, multi-light
storage, and clustering/culling logic will need a proper home; creating
that module now, for one hardcoded direction/color/intensity triple,
would be exactly the kind of speculative-module creation this project's
established precedent avoids (mirrors the Phase 4b/job-system-v0
reasoning). If Phase 8 later decides the light-data struct defined here is
worth keeping, it will be *moved* into `engine/lighting/` at that point,
not designed today to anticipate that move.

**BRDF math itself lives entirely in the shader** (`engine/shaders/` —
wherever M5/M6's Slang shaders already live), not in a new C++ module —
there is no CPU-side BRDF evaluation anywhere in this milestone. This
mirrors M6's shading logic living in the shader, not in `engine/materials`.

**`engine/materials/`** is touched only if a struct (e.g. a new
`LightParams`-style POD for the light/ambient data) needs a C++-side home
for `static_assert`/reflection-validation purposes, mirroring
`MaterialParams`'s existing treatment — the delivered `LightParams` POD
uses the UBO mechanism selected below.

## Light + ambient data — mechanism and layout

**Decision: a dedicated light/ambient UBO, not an expanded push constant.**
Baseline push constant (post-M6, `vulkan_pipeline.cpp`,
80 bytes, 48 bytes of headroom below Vulkan's guaranteed 128-byte
minimum):

```cpp
struct PushConstants {
    float view_projection[16];              // offset  0, size 64
    std::uint32_t bindless_texture_index;   // offset 64, size  4
    std::uint32_t material_index;           // offset 68, size  4
    std::uint32_t _padding[2];               // offset 72, size  8
};
static_assert(sizeof(PushConstants) == 80);
```

A directional light needs: direction (`vec3`), color (`vec3`), intensity
(`float`), plus an ambient color (`vec3`) — 10 floats, 40 bytes if packed
tightly (`vec3`s padded to 16 bytes each under std140/push-constant rules
add up fast: 3 `vec3`s at 16-byte alignment = 48 bytes, plus 4 bytes
intensity = potentially 52-64 bytes depending on packing). Adding this to
the push constant would push the total from 80 bytes toward ~140-144
bytes, **exceeding** the 128-byte guaranteed minimum — not safely doable
within existing headroom, unlike M6's 4-byte `material_index` addition.

**Therefore: light + ambient data is NOT added to the push constant.**
Instead, a new small `VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER` (not storage
buffer — this data changes at most once per frame, not per-material, and
a plain UBO is the conventional choice for small, uniformly-broadcast
per-frame data such as this) is added at a new, dedicated (set, binding),
mirroring the exact pattern M6 used for the material buffer (new
constants alongside `kBindlessDescriptorSet`/`kMaterialBufferDescriptorSet`):

```cpp
// engine/rhi/include/aurore/rhi/descriptor.hpp
inline constexpr std::uint32_t kLightBufferDescriptorSet = 0;
inline constexpr std::uint32_t kLightBufferDescriptorBinding = 2;
```

```cpp
// engine/materials/include/aurore/materials/light_params.hpp
// (name TBD during implementation: LightParams vs. SceneLightingParams —
//  decide based on whether this struct plausibly grows before Phase 8
//  replaces it; default to the smaller, more honest LightParams name)
struct LightParams {
    float direction[3];      // offset  0, size 12 — world-space, normalized
    float _pad0 = 0.0F;      // offset 12, size  4
    float color[3];          // offset 16, size 12 — light color, unmultiplied
    float intensity = 1.0F;  // offset 28, size  4
    float ambient_color[3];  // offset 32, size 12 — constant ambient term
    float _pad1 = 0.0F;      // offset 44, size  4
};
static_assert(sizeof(LightParams) == 48);
```

This buffer is a single instance (not an array indexed per-material/
per-object — there is exactly one light for the whole scene in M7),
created once at device-init time (mirroring the material buffer's
creation timing), persistently mapped, and updated by a plain CPU memcpy
whenever the (currently hardcoded, e.g. sample-code-constant) light
values change — which, for M7, is never at runtime (no light-editing UI;
Phase 11 territory), only once at startup. A `Device`-level
`update_light(const LightParams&)` (or equivalent name) mirrors
`update_material`'s existing shape, decided during implementation.

**Why not just extend `MaterialParams`/the material buffer instead of a
new binding?** Light data is per-scene/per-frame, not per-material — it
would be semantically wrong to duplicate one light's data into every
material's 32-byte slot, and would break M6's "one buffer written once
per material edit" model by needing every material's copy updated in
lockstep whenever the light changes. A dedicated single-instance uniform
buffer is the correct, minimal-surface-area mechanism, and previews
(without committing to) the shape Phase 8's eventual multi-light storage
will need to replace this with — this decision does not lock in that
future shape, since a single hardcoded struct is trivially different
from whatever Phase 8 designs (likely a light *array* + tile/cluster
index buffers).

## BRDF implementation

`textured_mesh.frag.slang` gains (all per-invocation, in the fragment
shader, exactly where M6's simple `albedo` multiply currently lives):

```
// Pseudocode / real Slang, verified via slangc -target glsl before trusting output.
float3 N = normalize(input.world_normal);
float3 V = normalize(camera_position - input.world_position); // needs camera_position; see note below
float3 L = normalize(-light.direction);
float3 H = normalize(V + L);

float NoV = max(dot(N, V), 1e-4);
float NoL = max(dot(N, L), 0.0);
float NoH = max(dot(N, H), 0.0);
float VoH = max(dot(V, H), 0.0);

float roughness = material.roughness * material.roughness; // perceptual remap
float3 albedo = material.albedo.rgb * sampled_texture_color.rgb; // or however texture/albedo combine, per M6

float3 F0 = lerp(float3(0.04), albedo, material.metallic);
float3 F = F0 + (1.0 - F0) * pow(1.0 - VoH, 5.0);           // Schlick

float a2 = roughness * roughness;
float d_denom = (NoH * NoH * (a2 - 1.0) + 1.0);
float D = a2 / (PI * d_denom * d_denom);                     // GGX

float V_vis = 0.5 / (NoL * sqrt(NoV * NoV * (1.0 - a2) + a2)
                    + NoV * sqrt(NoL * NoL * (1.0 - a2) + a2)); // Smith height-correlated (Filament form)

float3 specular = D * V_vis * F;
float3 kd = (1.0 - material.metallic);
float3 diffuse = kd * albedo / PI;

float3 direct = (diffuse + specular) * light.color * light.intensity * NoL;
float3 ambient = kd * albedo * light.ambient_color;
float3 color = direct + ambient;

color = aces_approx(color);   // R5 tone mapping
```

**New requirement surfaced by this shader: world-space position and
normal, and a camera/eye world-space position, must be available in the
fragment shader.** Verify during implementation whether M3/M6's existing
vertex format and push constant already carry these (the current
`PushConstants` has `view_projection` only — no separate `view` or
camera-position field, and it is not yet confirmed whether the vertex
shader passes a world-space normal/position to the fragment stage, or
only a clip-space position). **This is flagged as a concrete
implementation task (see tasks.md T00X), not assumed already available.**
If camera world-space position is missing, it is added as a new push
constant field (there is still ~44 bytes of headroom after M6's
80-byte struct, before the light-buffer decision above — 3 floats/12
bytes for `camera_position` fits comfortably within the 128-byte
guarantee: 80 + 12 = 92 bytes) or reconstructed from the inverse
view-projection matrix (rejected: unnecessary matrix inverse per-pixel
for data trivially available at draw-record time). If per-vertex
world-space normal is missing from the current vertex format, it is
added as a new vertex attribute (this is geometry-format-adjacent but
NOT the same as adding tangent/bitangent for normal *mapping*, which
remains out of scope — a per-vertex normal is the minimum requirement
for *any* real-time lighting model, PBR or otherwise, and its absence
would block Phase 8 too, so adding it now is not scope creep specific to
PBR).

## Tone mapping

Narkowicz's approximated ACES curve (single small function, per
research.md):

```
float3 aces_approx(float3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}
```

Applied last, before the final `float4` write. Verify (T0xx) whether the
swapchain image format is already `*_SRGB` (linear-to-sRGB conversion
happens automatically on write) — if so, do NOT also apply
`pow(color, 1.0/2.2)`; if the swapchain format is UNORM (not SRGB), an
explicit gamma-encode step is needed after tone mapping. This is a
concrete verify-then-fix task, not a design choice with tradeoffs (see
research.md Question 4).

## Texture color-space verification

`debug_uv.png` (M3) is loaded via stb_image (per M3's spec) — verify
whether its Vulkan image view is created with an `_SRGB` format
(automatic sRGB-to-linear decode on sample) or a plain `_UNORM` format
(no decode, texture treated as already-linear, which would be wrong for
an 8-bit authored-as-sRGB PNG). Fix if wrong (change the image view
format at texture creation, `vulkan_resource_manager.cpp` or equivalent)
— a one-line-ish fix if wrong, but must be verified empirically (e.g.
compare a known mid-gray patch in the texture against expected linear
value), not assumed either way.

## Sample integration

**Decision: new `samples/pbr_demo`**, not a further extension of
`samples/textured_mesh_demo` (which already carries M4's texture-reload
loop, M5's hot-reload wiring, and M6's two-material + create/destroy
loop — adding a roughness/metallic grid on top would make its `main.cpp`
unreasonably mixed-concern, crossing the same threshold M6's plan.md
flagged as the reason to prefer a new sample over further extension).
`pbr_demo` renders a grid of spheres (or cubes, if a sphere mesh
generator does not yet exist in the engine and adding one is judged out
of scope — decide pragmatically during implementation; a UV sphere
generator is a small, self-contained addition if needed, not a new mesh
*system*) spanning at least 3 roughness values x 2 metallic values (a
2x3 or 3x2 grid, at minimum 6 objects, one `MaterialInstance` each,
reusing M6's `MaterialInstance`/material-buffer machinery unchanged) lit
by the single hardcoded directional light + ambient color from a fixed
camera angle chosen to show specular highlights clearly.

## Testing strategy

GPU-independent unit tests (CI, per KI-0001):
- `LightParams` struct size/layout `static_assert` + `offsetof`-based
  layout tests, mirroring `test_material_params.cpp`'s existing coverage
  style for `MaterialParams`.
- If the ACES tone-mapping function is also implemented/mirrored in
  testable C++ (e.g. for a future CPU-side comparison tool, not required
  for M7) — not planned as a requirement; the shader-only implementation
  is acceptable per spec.md R9, since introducing a CPU mirror only to
  test it would be speculative extra surface area with no consumer.

Manual/GPU-dependent validation (not CI): `slangc -target glsl` layout
verification of `LightParams`/`MaterialParams` against the generated
GLSL struct (mirrors M5 T012/M6 T007), the `pbr_demo` sample's visual
output (screenshot/RenderDoc capture) confirming roughness/metallic
differentiation and correct Fresnel/tone-mapping behavior, and Vulkan
validation-layer-clean startup/run.

## Risks / deviations to watch during implementation

- Do not let the "verify camera world-space position / per-vertex
  normal availability" task get skipped or assumed — this is the one
  point in this plan most likely to reveal that M3's vertex
  format/push constant needs a real (if small) extension before any BRDF
  code can even compile meaningfully.
- Watch `std140`/uniform-buffer alignment rules (stricter than `std430`
  storage buffers — `vec3`s must be padded to 16-byte boundaries) when
  finalizing `LightParams`' exact field layout; the struct above already
  anticipates this with explicit padding floats, but verify empirically
  via `slangc -target glsl`, the same way M6 T007 verified `MaterialParams`.
- Do not skip R6's texture color-space verification "because the
  existing shading looked fine before" — M6's shading multiplied albedo
  by a texture color with no lighting math at all, so an sRGB/linear
  mismatch would not have been visually obvious before; it will become
  visible once real lighting math is introduced.
- If a sphere mesh generator turns out to be more than a small,
  self-contained addition (e.g. requires new importer/asset-pipeline
  work), fall back to a grid of cubes for R7's sample instead — the
  requirement is "distinct roughness/metallic combinations visibly
  differentiated," not specifically spheres; do not let mesh-generation
  scope creep into this milestone.

## Task breakdown

See `tasks.md`.
