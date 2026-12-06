# Research: 0036 - Volumetric fog and light shafts

Status: DRAFT (2026-12-06) — baseline prepared by 0035:T005 at main `700aad5` (after M32's T004 delivery); T000 re-verifies every fact against the then-current source and completes the option comparison. Nothing here is approved design.

## Source facts at preparation (main `700aad5`, to re-verify in T000)

- The scene renderer (`engine/scene_renderer`, ADR-0020) draws lit geometry in one forward shader (`shaders/textured_mesh.frag.slang`): PBR, clustered point lights (`light_culling.comp.slang`), the first directional light as the sun with four shadow cascades, and the environment (an HDR image or, since M32, the sky-built cube) from device-global set 0.
- Exposure (EV100, ADR-0033) and Narkowicz's ACES (`shaders/tone_mapping.slang`) are applied inside each lit shader and the background shader before writing to an sRGB colour target; there is still no HDR colour target, no post pass, no depth prepass, no history buffer, no motion vectors and no temporal filtering (ADR-0033 deferred the HDR target to M33).
- M32 added (ADR-0033): the RHI's 3D images, storage images written by in-frame compute dispatches with barriers to fragment reads, and compute-job storage-buffer output; device-global atmosphere bindings at set 0 (10 transmittance, 11 multiple scattering, 12 sky view, 13 aerial-perspective volume, 14 `AtmosphereParams`); a 32 x 32 x 32 RGBA16F camera froxel volume over 32 km with quadratic slices (in-scattering rgb, transmittance a) written every frame with a sky and applied by the lit shader before exposure; the environment rebuilt from the sky on change.
- At courtyard scale, Earth aerosol gives no visible haze (0035:T002a); dense haze needed aerosol densities in the hundreds (0035:T004), which also dims the sun through the whole atmosphere, not only near the camera.
- Push constants are full at 128 bytes (KI-0004); device-global light, shadow and cluster state lives in `rhi::Device`. The scene format is version 2 with optional `exposure` and `sky` root entries (ADR-0009, ADR-0033).

## Primary references to read in T000

- B. Wronski, "Volumetric Fog: Unified compute shader based solution to atmospheric scattering", SIGGRAPH 2014 (Advances in Real-Time Rendering): a camera-aligned froxel volume, in-scattering then front-to-back integration, temporal reprojection.
- S. Hillaire, "Towards Unified and Physically-Based Volumetric Lighting in Frostbite", SIGGRAPH 2015 (Advances): participating media volumes, energy-conserving integration, shadows and temporal filtering; and the 2016 Frostbite sky, atmosphere and cloud course for the link with ADR-0033's atmosphere.
- S. Hillaire, EGSR 2020 (already the M32 basis): how its aerial-perspective volume and the fog volume can share or split work.
- Official Vulkan and Slang documentation for 3D storage images, image layout transitions and any history-buffer or HDR-target change.

## Options to compare in T000 (unselected)

1. Technique: a dedicated fog froxel volume (recommended direction to evaluate first: shadows and lights per froxel, reusable by M36/M37), extending the M32 aerial-perspective volume with near-field media, or an analytic height fog plus screen-space shafts.
2. Media: global and height-exponential density first, local fog volumes as entities later, noise or none.
3. Lighting: the sun with cascaded-shadow lookups per froxel, the sky ambient from the environment's diffuse coefficients, point lights from the clusters or not, Henyey-Greenstein phase.
4. Stability and targets: temporal reprojection with jitter and a history volume, an HDR colour target with a post pass (moving exposure and ACES out of the lit shaders), or neither, keeping the in-shader application.
5. Authoring: a scene-level `fog` entry beside `sky` and `exposure` (a scene-format addition), or a component; how a fog entry interacts with a scene without `sky`.
