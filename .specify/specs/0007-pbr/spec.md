# Spec: 0007 — PBR (M7)

Status: DONE (2026-08-27). All requirements and acceptance criteria
met — see plan.md, research.md, and MILESTONES.md for full as-built
detail. One implementation refinement beyond R1's literal wording
(diffuse energy conservation also scaled by `(1-F)`, not just
`(1-metallic)`) — a strict improvement, not a scope deviation.

## Summary

Implement a physically-based Cook-Torrance BRDF (GGX distribution, Smith
height-correlated visibility, Schlick Fresnel, Lambertian diffuse) in the
existing Slang shading pipeline (`textured_mesh.frag.slang`, ported by M5),
consuming M6's already-present `MaterialParams::roughness`/`::metallic`
fields for the first time (M6 stored them but never used them for real
shading). Add exactly one hardcoded directional light and a minimal
constant ambient term — not a general lighting system (that is Phase 8) —
sufficient to visually demonstrate the BRDF's correct response to
roughness/metallic/view-angle. Add a small, standard tone-mapping step
(approximated ACES) so the result is display-correct. Prove it with a
sample showing several roughness/metallic combinations on real geometry
under the single light.

## Motivation

`ROADMAP.md` places Phase 7 (PBR) immediately after Phase 6 (Materials,
closed as M6) and explicitly before Phase 8 (Lighting: clustered/tiled,
shadows). `ROADMAP.md`'s vertical slice 2 ("Camera -> Mesh -> Texture ->
PBR", end of Phase 7) requires a demonstrable, visually-correct BRDF
response — not a full lighting system. M6's spec.md already anticipated
this exact boundary: "a correct physically-based BRDF consuming
[roughness/metallic] is explicitly Phase 7's job, not M6's." M6's shading
is currently just `sampled_texture_color * material.albedo` — no lighting
math exists in the engine at all yet, not even a light struct.

**Explicit Phase 7 / Phase 8 boundary (read this before questioning scope):**
M7 introduces the *reflectance model* (BRDF) and the smallest possible
amount of light data needed to exercise it — one hardcoded directional
light, no shadows, no multiple lights, no culling. Phase 8 is where the
engine gains a real, scalable, multi-light, clustered/tiled system with
shadow mapping. M7's directional light is deliberately not designed to
scale to Phase 8's needs and is expected to be replaced (not extended)
when Phase 8 starts — mirroring the same "small, scoped, not speculative"
precedent already used for Phase 4/4b's split and M6's material schema.

## Requirements

- R1: A Cook-Torrance BRDF is implemented in the fragment shader
  (`textured_mesh.frag.slang` or a successor), combining: GGX (Trowbridge-
  Reitz) normal distribution function, Smith height-correlated
  masking-shadowing/visibility term, Schlick Fresnel approximation, and a
  Lambertian diffuse term — weighted by the standard metallic/roughness
  workflow (`F0 = mix(0.04, albedo.rgb, metallic)`, diffuse contribution
  scaled by `(1 - metallic)`).
- R2: `MaterialParams::roughness`/`::metallic` (already present since M6)
  are consumed by this BRDF for the first time; `roughness` is remapped
  (squared) before use in D/G per the Disney/UE4 perceptual-roughness
  convention (see research.md).
- R3: Exactly one hardcoded directional light — direction, color,
  intensity — is added as new shader input data (exact mechanism, e.g.
  push constant field(s) vs. a small uniform buffer, decided in plan.md).
  No support for multiple lights, no shadows, no attenuation model (none
  applicable to directional lights), no light culling.
- R4: A minimal constant ambient term (a single RGB color, applied only
  to the diffuse contribution, scaled by `(1 - metallic)`) is added to
  avoid unlit surfaces rendering pure black, without building any
  image-based-lighting (prefiltered environment map, irradiance SH,
  BRDF LUT) infrastructure.
- R5: The final linear-space radiance is tone-mapped (approximated ACES
  curve, per research.md) before being written to the (sRGB) swapchain
  image; the shader must not double-apply gamma correction if the
  swapchain's own image format already performs linear-to-sRGB conversion
  on write (verified against `vulkan_swapchain.cpp` during implementation,
  not assumed).
- R6: `debug_uv.png` (or any texture read as albedo input to the BRDF)'s
  color-space handling (sRGB decode on sample vs. treated as linear) is
  verified and corrected if wrong — PBR math requires linear albedo input;
  an unverified/incorrect sRGB decode would silently distort every other
  requirement's visual correctness.
- R7: A sample demonstrates the BRDF's correct response across at least a
  3x3 (or similar) grid/set of distinct roughness x metallic combinations
  on real geometry (e.g. a grid of spheres or distinctly-parameterized
  cubes) under the single directional light from R3, confirmed by manual
  visual inspection (specular highlight sharpens with lower roughness,
  metals show colored/no-diffuse reflection, dielectrics show white
  specular + colored diffuse) and a RenderDoc/screenshot capture for the
  milestone's baseline record.
- R8: Validation layers remain enabled unconditionally in Debug builds
  (same standard as M2-M6); zero unexplained Vulkan validation warnings
  introduced by this milestone's changes.
- R9: Unit tests cover what is reasonably GPU-independent and testable in
  CI (e.g. any CPU-side helper math ported/mirrored for verification,
  tone-mapping formula unit tests if implemented as a shared/testable
  function, struct layout `static_assert`s for any new light-data
  struct) — consistent with the project's existing GPU-in-CI limitation
  (`docs/known-issues.md` KI-0001). The core BRDF math itself lives in the
  shader and is validated empirically (visual inspection + `slangc
  -target glsl` layout verification, mirroring M5 T012/M6 T007's
  technique), not via a CPU-side unit test, since no CPU-side reference
  implementation is being built for this milestone.

## Non-goals (explicitly out of scope for this spec)

- **Multiple simultaneous lights / a general light list** — Phase 8. M7
  has exactly one hardcoded directional light.
- **Clustered/tiled lighting** — Phase 8.
- **Shadow mapping (any technique)** — Phase 8.
- **Image-based lighting (prefiltered environment maps, irradiance
  spherical harmonics, split-sum BRDF LUT, HDR environment textures)** —
  M7 uses only a minimal constant ambient color (R4); full IBL is deferred
  to Phase 17 ("Advanced Rendering", where `ROADMAP.md` groups GI-adjacent
  work) or an earlier point if a concrete need is diagnosed sooner.
- **Point/spot lights, area lights, any light type other than a single
  hardcoded directional light.**
- **Normal mapping** — requires per-vertex tangent data not currently
  present in the engine's vertex format; out of scope (see research.md
  Question 5). No `MaterialParams` field is added for it in M7.
- **Ambient occlusion (baked or computed, SSAO or otherwise)** — no field
  added, no algorithm implemented.
- **Emissive materials** — no field added.
- **Anisotropic BRDF, clearcoat, sheen, subsurface scattering, or any
  other OpenPBR/Enterprise-PBR-style layered-material lobe** — explicitly
  a superset for content-authoring interchange, not this milestone's
  scope (see research.md Question 1).
- **Material graph / node-based authoring, material editor UI** — same
  non-goals M6 already recorded; unaffected by M7.
- **HDR display output / real exposure control (physical camera
  exposure, auto-exposure)** — R5's tone mapping is a fixed, simple
  display-mapping step, not an exposure/auto-exposure system.
- **Texture streaming / async transfer at scale** — Phase 4b, unaffected.
- **New mesh/vertex-format changes beyond what R7's sample needs to
  render a grid of parameterized objects** — no new geometry importer, no
  tangent/bitangent generation.

## Open questions (require human decision before/while implementing)

None currently outstanding. The main point that could plausibly have gone
several ways — whether to include any form of ambient/IBL term at all —
is resolved in research.md/plan.md with a concrete recommendation (a
minimal constant ambient color, not full IBL and not zero ambient),
because zero ambient would leave metallic materials indistinguishable
from black in unlit regions, defeating R7's own acceptance criteria, while
full IBL has no supporting asset-pipeline/environment-texture
infrastructure yet. Flagged here per AGENTS.md Section 8 in case the human
disagrees with the recommendation before implementation starts.

## Acceptance criteria

- `textured_mesh.frag.slang` (or a clearly-named successor) implements
  Cook-Torrance GGX/Smith/Schlick + Lambertian diffuse, consuming
  `MaterialParams::roughness`/`::metallic`, verified via `slangc -target
  glsl` layout inspection (mirroring M5 T012/M6 T007) before trusting
  rendered output.
- A single hardcoded directional light (direction/color/intensity) and a
  constant ambient color are wired into the shader via a documented,
  concrete data layout (plan.md), with no multi-light/shadow/IBL
  machinery introduced.
- Tone mapping (approximated ACES) is applied before the swapchain write;
  no double gamma-correction (verified against the swapchain's actual
  Vulkan image format).
- Any texture read as PBR albedo input is confirmed correctly decoded
  from sRGB to linear (or already linear, if the texture's Vulkan image
  view format already performs this) before being used in lighting math.
- A sample renders a grid/set of objects spanning at least 3 distinct
  roughness values x 2 distinct metallic values (dielectric and metal),
  confirmed by manual run + screenshot showing visibly correct
  differentiation (sharper/tighter highlights at low roughness, colored
  non-diffuse reflectance for metals, view-angle-dependent Fresnel
  brightening at grazing angles).
- Zero Vulkan validation warnings introduced by this milestone overall.
- Unit tests added per R9's GPU-independent scope; `aurore_tests` remains
  green with no regressions.
- `PROJECT_STATUS.md`, `FEATURES.md`, `MILESTONES.md` updated per
  AGENTS.md Section 4 once implementation and convergence are complete
  (not part of this spec-authoring pass).
