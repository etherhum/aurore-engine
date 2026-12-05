# Research: 0035 - Physical sky and sun

Status: DRAFT (2026-12-05) — baseline prepared by 0034:T005 at main `934e66e`; T000 re-verifies every fact against the then-current source and completes the option comparison. Nothing here is approved design.

## Source facts at preparation (main `934e66e`, to re-verify in T000)

- The scene renderer (`engine/scene_renderer`, ADR-0020) draws lit geometry with a forward shader (`shaders/textured_mesh.frag.slang`): PBR, clustered point lights (`light_culling.comp.slang`), one directional light with cascaded shadows, and the M22 environment read from device-global set-0 bindings 7-9 (`environmentSpecular`, `environmentBrdf` and a record pinned in `environment_params.slang`).
- Tone mapping is applied inside each lit shader (`shaders/tone_mapping.slang`, Narkowicz's ACES approximation, ADR-0023 section 7) before writing to the sRGB colour target; there is no separate HDR colour target or post-processing pass. The visible environment background (`environment_background.*.slang`) uses the same include so the two cannot drift.
- The M22 environment (ADR-0023) is built once on load from a Radiance `.hdr` by compute passes (`environment_equirect_to_cube`, `environment_cube_downsample`, `environment_prefilter`, `environment_brdf_lookup`; `engine/scene_renderer/include/aurore/scene_renderer/environment_builder.hpp`) as a blocking one-shot job, with the diffuse term as CPU spherical-harmonic numbers; the scene holds one optional environment entry with yaw, intensity and a background toggle; intensity is the only brightness control and there is no exposure control.
- Push constants are full at 128 bytes (KI-0004); device-global light, shadow and cluster state lives in `rhi::Device`.
- The scene format is version 1 without migration (ADR-0009, KI-0008).

## Primary references to read in T000

- S. Hillaire, "A Scalable and Production Ready Sky and Atmosphere Rendering Technique", EGSR 2020 (Computer Graphics Forum 39(4)), and its reference implementation: transmittance, multiple-scattering, sky-view and aerial-perspective lookup tables recomputed per frame at low cost.
- E. Bruneton and F. Neyret, "Precomputed Atmospheric Scattering", EGSR 2008, and Bruneton's 2017 reference implementation: higher-dimensional precomputed tables, expensive to rebuild when atmosphere parameters change.
- Analytic sky models (Preetham 1999; Hosek and Wilkie 2012): cheap, sky colour only, no aerial perspective or arbitrary viewpoint in the atmosphere.
- Frostbite "Physically Based Sky, Atmosphere and Cloud Rendering" (Hillaire, SIGGRAPH 2016 course) for the sun units, exposure and the later volumetric fog and clouds that M33 and M36 must reuse.

## Options to compare in T000 (unselected)

1. Technique: Hillaire 2020 lookup tables (recommended direction to evaluate first: per-frame, any sun angle, provides aerial perspective and feeds clouds and fog later); Bruneton precomputation; an analytic model.
2. Sun units and exposure: physical illuminance with a new exposure control (a scene-format and authoring change) versus the current relative intensity scaled to today's look.
3. Aerial perspective: a 3D lookup sampled in the forward shader versus a later full-screen pass (needs an HDR target that does not exist today).
4. Sky lighting: rebuilding the M22 environment maps from the computed sky when the sun moves (reusing the existing builder) versus a separate ambient term, and its coexistence with an HDR image environment.
5. Authoring: a scene-level atmosphere entry beside the environment, or a component; sun direction versus time of day; the directional light as the sun.
6. Whether this stage should introduce an HDR colour target and a post pass now, since M33 fog and M36 clouds will need one (a renderer decision for the human).
