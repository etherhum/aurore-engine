# Research: 0007 — PBR (M7)

## Question 1 — Which BRDF/microfacet model for a 2026 real-time engine?

Priority-ordered sources consulted: Khronos/MaterialX AcademySoftwareFoundation
specification and reference GLSL (`mx_microfacet_specular.glsl`), Google
Filament's official PBR documentation (`Filament.md.html`, engineering-blog-
tier but treated by the industry as a de-facto reference implementation with
full derivations), Brian Karis' "Real Shading in Unreal Engine 4" (SIGGRAPH
2013 course notes — canonical industry reference for real-time Cook-Torrance
parameterization), Disney's "Physically-Based Shading at Disney" (Burley,
2012), the Dassault Systèmes Enterprise PBR Shading Model spec (2021x), the
OpenPBR 1.1 specification/implementation notes (Adobe/Autodesk, 2023-2025),
and LearnOpenGL's PBR theory chapter (community-tier, cross-checked against
the above rather than relied on alone).

**Finding: the Cook-Torrance microfacet BRDF — GGX/Trowbridge-Reitz normal
distribution function (D), Smith height-correlated masking-shadowing (G),
Schlick's Fresnel approximation (F), combined with a Lambertian diffuse term
— remains the universal real-time industry standard as of 2026.** Every
source consulted (Filament, MaterialX/OpenPBR, UE4/Karis, Disney/Burley,
Enterprise PBR) independently converges on this same D/G/F triple, differing
only in minor implementation details (e.g. Filament's `V_SmithGGXCorrelated`
folds the `4·NoV·NoL` denominator into the visibility term as an
optimization; Enterprise PBR generalizes to anisotropic GGX). Nothing found
in 2025-2026 sources supersedes this for direct/local illumination in a
rasterization pipeline. The only active research frontier (e.g. the 2026
arXiv "Hybrid Neural-Microfacet BRDF" paper) explicitly *builds on top of*
GGX as its analytical base rather than replacing it, confirming GGX/Smith/
Schlick's continued baseline status rather than displacing it.

More elaborate "uber-shader" models (OpenPBR, Autodesk Standard Surface,
Adobe Standard Material, Enterprise PBR) exist and are converging toward
standardization for *offline/DCC interchange* (multi-lobe layered materials:
coat, sheen, subsurface, thin-film) — explicitly out of scope for M7 (see
Non-goals): they are supersets built for authoring interoperability across
renderers, not a different core reflectance model. Aurore's single-lobe
metallic/roughness Cook-Torrance model is the same simplified subset UE4,
Unity (URP/HDRP "Lit" shader), Godot 4, and Filament all ship as their
default real-time material model — the right scope for an engine with one
mesh and no material graph yet.

**Decision:** Cook-Torrance BRDF, GGX (Trowbridge-Reitz) NDF, Smith
height-correlated visibility term (Filament's `V_SmithGGXCorrelated` form —
algebraically the same physical model as separable Smith G1×G1 but avoids a
redundant `4·NoV·NoL` division and is numerically documented/battle-tested),
Schlick Fresnel, Lambertian diffuse, standard metallic/roughness
parameterization (`F0` derived from `albedo`/`metallic` via the common
`mix(vec3(0.04), albedo, metallic)` dielectric-baseline approximation used
by UE4/Filament/glTF). Perceptual roughness remapped via `roughness^2` before
use in D/G (Disney/Burley's "square roughness" convention, adopted by UE4
and Filament) for a more perceptually linear artist-facing parameter.

**Rejected alternatives:**
- Blinn-Phong / Phong: not energy-conserving, not physically based, rejected
  by every source above as obsolete for a "PBR" claim — would contradict
  the milestone's own name.
- OpenPBR / Enterprise PBR / Autodesk Standard Surface (full multi-lobe uber
  shaders): correct direction for a mature content pipeline with a material
  graph and multiple shading needs (coat, sheen, subsurface, anisotropy),
  but far beyond what M6's single fixed `MaterialParams` schema or M7's
  scope needs; explicit non-goal (see spec.md). Revisit only if/when a
  material-graph-capable authoring system (Phase 11+) creates real demand
  for layered materials.
- Neural/hybrid BRDF (2026 research frontier): explicitly experimental,
  requires trained network weights and inference infrastructure with no
  existing precedent in this codebase; wrong tool for a from-scratch
  learning-focused engine's foundational PBR milestone regardless of
  eventual promise.

## Question 2 — Minimum lighting for M7 without anticipating Phase 8

Phase 8 ("Lighting") is explicitly scoped in `ROADMAP.md` as clustered/tiled
lighting + shadows — a generalized multi-light system. M7 only needs *enough*
light to make a BRDF visually verifiable (i.e., show specular highlights
moving with view angle, roughness/metallic response, Fresnel grazing-angle
brightening). Every reference source above demonstrates its BRDF against
either a single analytic light (point or directional) or an environment map,
not a full clustered system — confirming a single hardcoded light is
standard practice for isolating and validating a BRDF implementation before
building a general lighting system on top of it.

**Decision:** exactly one hardcoded directional light (direction + color +
intensity), passed as a small uniform/push-constant-adjacent structure (see
plan.md), with no support for multiple lights, no per-light shadowing, no
attenuation model (directional lights have none), and no light culling. This
mirrors the project's established anti-speculative-engineering precedent
(Phase 4b deferral, job-system v0, `VK_EXT_descriptor_heap` rejection): Phase
8 does not yet exist to inform a scalable light-data design, so building one
now would be speculative. A directional light is also the cheapest way to
light an entire test object uniformly enough to see roughness/metallic
variation across its surface, which a single point light close to the object
would distort with strong falloff, complicating visual verification of the
BRDF's angular response — the exact thing M7 needs to demonstrate.

## Question 3 — IBL (image-based lighting): full, minimal, or none?

Physically, a real-time PBR renderer without *any* ambient/environment term
looks wrong specifically in shadowed/grazing regions — surfaces facing away
from the single directional light go pure black, which is visually
unconvincing and, more importantly, does not exercise metallic materials
correctly (a pure metal with zero diffuse response depends entirely on
specular reflection of *something* — with no environment and no ambient
term, unlit metal faces render as flat black regardless of roughness,
defeating the BRDF-validation purpose of the milestone for metallic values).

Full IBL (prefiltered environment cubemap + split-sum specular integration
+ irradiance convolution/SH, Karis 2013's classic technique) requires: an
HDR environment texture asset (none exists in the engine — the only texture
is `debug_uv.png`), a prefiltering compute/render pass (new render-graph
work), a BRDF LUT precompute pass, and non-trivial pipeline plumbing — a
significant chunk of new infrastructure with no current asset pipeline
(Phase 12) to source environment maps from.

**Decision: minimal constant ambient term, not full IBL.** A single
`vec3 ambient_color` (or equivalently a very low-frequency constant
irradiance approximating "flat gray sky") is added to the diffuse term only
(applied as `ambient_color * albedo * (1 - metallic)`, since metals have no
diffuse response) — enough to avoid pure-black unlit regions without
building any prefiltering/cubemap infrastructure. This is explicitly a
*placeholder*, not a designed feature: it has no directionality, no
image source, and is expected to be replaced by real IBL when Phase 17
("Advanced Rendering", where `ROADMAP.md` groups GI/probes) or an earlier
lighting pass provides one. Full IBL is listed as a non-goal (see spec.md).
This is a smaller, more conservative version of what Filament/UE4 both do by
default (they always combine direct lighting with at least some IBL/ambient
term) but scoped down to the constant-color minimum that still lets the BRDF
be judged correctly on both dielectric and metallic materials.

## Question 4 — Color space / gamma / tone mapping

All sources reviewed agree PBR lighting math (linear radiance, Fresnel,
GGX, light color/intensity) must be evaluated in **linear color space**;
outputting that directly to an 8-bit sRGB swapchain image without any
tone mapping or gamma-encoding produces visibly wrong (typically over-dark
midtones, blown/clipped highlights) results — a very common, well-documented
PBR pitfall (explicitly called out by LearnOpenGL's PBR chapter, Filament's
docs, and standard game-engine practice going back to at least Gritz/
d'Eon-era SIGGRAPH color-management courses). Skipping this would make the
milestone's own acceptance criteria ("BRDF responds visibly/correctly to
roughness/metallic") unverifiable by eye, since incorrect display encoding
distorts exactly the highlight/shadow falloff M7 exists to demonstrate.

Two sub-decisions:
1. **Working color space:** all lighting math in linear space (current
   engine state already matches this — M6's `MaterialParams::albedo` is not
   currently gamma-decoded on load, which must be checked/fixed for
   `debug_uv.png` if that texture was authored/loaded as sRGB; a concrete
   plan.md task addresses verifying/fixing this).
2. **Tone mapping:** a single, simple, well-known operator is applied to the
   final linear radiance before writing to the (sRGB) swapchain. Options
   considered: (a) clamp/no tone mapping — rejected, clips highlights
   harshly and was the exact failure mode motivating this question; (b)
   Reinhard (`color / (1 + color)`) — simplest, one-line, well documented,
   used historically as the default "good enough" operator in countless
   engines/tutorials; (c) Narkowicz's ACES approximation ("ACES Filmic Tone
   Mapping Curve", widely published/blogged, used as UE4's default until
   its more complex full ACES pipeline) — slightly more filmic-looking,
   still a single small formula, no LUACHtextures/curves needed.
   **Decision: Narkowicz's approximated ACES curve** — marginally more
   development cost than Reinhard (a few more multiply-adds, same "one
   function, no assets" cost profile) for meaningfully better highlight
   rolloff, and it is the same operator widely documented as the practical
   default in modern real-time engines; a straightforward small function,
   not scope creep, since without *some* tone-mapping step the BRDF's own
   acceptance criteria can't be visually verified as correct at all
   (highlights on low-roughness metal WILL exceed 1.0 in linear space —
   that is physically correct output, and something must decide how to
   display it). Simple Reinhard remains the documented fallback if ACES'
   approximation turns out to introduce any unexpected hue-shift artifact
   during implementation (both are single small functions; swapping is
   cheap and non-architectural).
   Gamma-encoding: the swapchain's own sRGB image format (if already
   `VK_FORMAT_B8G8R8A8_SRGB`/similar — to be confirmed against
   `vulkan_swapchain.cpp` during implementation) may already perform the
   linear-to-sRGB conversion in hardware on write; if so, the shader must
   NOT also apply `pow(color, 1/2.2)` manually (double gamma-correction is
   itself a well-documented, common PBR bug). This is a verify-before-code
   task, not a design decision requiring a tradeoff analysis of its own.

## Question 5 — `MaterialParams` extension for PBR

M6's existing `MaterialParams` (32 bytes: `albedo[4]`, `roughness`,
`metallic`, `albedo_texture_index`, padding) already carries the exact two
scalar parameters (`roughness`, `metallic`) the metallic/roughness workflow
above needs — M6's spec.md explicitly anticipated this ("scalar parameters
... are stored and plumbed through to the shader for M6's proof-of-concept,
but a correct physically-based BRDF consuming them is explicitly Phase 7's
job"). No structural change to existing fields is needed; the BRDF simply
starts *actually using* `roughness`/`metallic` instead of ignoring them.

Candidate additions considered: normal mapping (`normal_texture_index`),
ambient occlusion (`ao_texture_index` or scalar `ao`), emissive
(`emissive[3]`). **Decision: none of these are added in M7.** Rationale,
mirroring M6's own "single simple schema, no speculative fields" precedent:
- Normal mapping requires per-vertex tangent data, which does not currently
  exist anywhere in the engine's vertex format (`textured_mesh_demo`'s cube
  has position/UV only, per M3) — adding it is a vertex-format change
  bigger than "add a struct field," out of scope for a spec whose job is
  the BRDF, not the mesh pipeline.
  AO and emissive are real, common PBR extensions but have no concrete
  demonstrated need yet (a single cube test object doesn't benefit from
  baked AO; nothing in the engine emits light yet) — same
  anti-speculative-engineering rationale used throughout this project.
  These are documented as explicit non-goals/future extension points, to be
  added when a concrete asset/content need justifies them (most likely
  once real authored assets exist, Phase 12).

## Prior art referenced

- Google Filament: `Filament.md.html` (PBR theory section) — GGX/Smith/
  Schlick reference GLSL, tone-mapping and color-management sections.
- Brian Karis, "Real Shading in Unreal Engine 4", SIGGRAPH 2013 Physically
  Based Shading in Theory and Practice course notes — metallic/roughness
  parameterization, F0 dielectric baseline (0.04), roughness remapping.
- Brent Burley, "Physically-Based Shading at Disney", SIGGRAPH 2012 —
  roughness-squared perceptual remapping, principled parameterization
  origin.
- Krzysztof Narkowicz, "ACES Filmic Tone Mapping Curve" (2016, widely
  referenced/blogged since, still cited as a standard lightweight ACES
  approximation as of 2026 sources reviewed).
- AcademySoftwareFoundation/MaterialX `mx_microfacet_specular.glsl` and the
  OpenPBR 1.1 specification/implementation notes (2025-2026) — cross-check
  that GGX/Smith/Schlick remains the shared foundation even in the most
  recent standardization efforts, and confirmation that fuller uber-shader
  models are a superset for authoring interchange, not a replacement core
  model.
- Dassault Systèmes Enterprise PBR Shading Model spec (2021x) — anisotropic
  GGX generalization, confirms same D/G/F structure at a more complex tier.
- LearnOpenGL PBR chapter — community-tier cross-check/teaching reference,
  used only to corroborate the above primary/official sources, not as a
  standalone justification.
