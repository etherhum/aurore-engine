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

## T000 findings (2026-12-06, main `2683bee`)

Re-verified against the source: the facts above hold at `2683bee`. Added facts: the aerial-perspective slices sit at 32 km x w^2 (`aerial_perspective_slice_distance`), so its first two slices end near 8 m and 70 m and cannot carry courtyard-scale fog; `SceneRenderer::record_prepasses` records the atmosphere lookups, the sky view and the aerial perspective before the shadow cascades and the light culling; the editor's Renderer tab writes an sRGB colour target, an R32G32_UINT entity-id target and a D32 depth (`editor/viewport_panel.cpp`), the asset previews an sRGB target (`editor/asset_preview.cpp`); exposure and ACES are applied at the end of `textured_mesh.frag.slang` and `environment_background.frag.slang`; `Scene::load` reads root entries by lookup, so unknown keys are ignored.

Reference findings (secondary summaries where the primary deck was not read in full):
- Wronski, SIGGRAPH 2014 ([slides](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)): compute shaders writing 3D textures aligned to the view frustum, separate passes for injection and integration.
- Hillaire, SIGGRAPH 2015 ([Frostbite page](https://www.ea.com/frostbite/news/physically-based-unified-volumetric-rendering-in-frostbite), [slides](https://www.slideshare.net/DICEStudio/physically-based-and-unified-volumetric-rendering-in-frostbite)): froxels sample the media then evaluate scattered light and extinction; one jittered (Halton) sample per froxel per frame, the same offset along a view ray, the previous frame reprojected; animated media leave trails. A later thesis on froxel temporal filtering ([GUPEA](https://gupea.ub.gu.se/items/e05613c2-e1d4-48b0-b41e-c32f4b0ecbae)) proposes variance clipping for dynamic lighting.
- Unreal Engine volumetric fog ([documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-fog-in-unreal-engine)): a heavy temporal reprojection filter with a per-frame sub-voxel jitter; fast-changing lights leave trails; the Z slice count is a quality/cost trade-off; community posts give grid defaults of 8 px and 128 slices (not confirmed by the official page).

Decisions are recorded in [ADR-0034](../../../docs/decisions/ADR-0034-volumetric-fog-hdr-post.md); the options above remain as the compared alternatives.
