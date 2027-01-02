# ADR-0034: Volumetric fog, light shafts and the HDR target (M33)

Status: ACCEPTED (2026-12-06) — decisions of feature 0036 only. Implementation, acceptance and delivery belong to the [0036 task ledger](../../.specify/specs/0036-volumetric-fog/tasks.md); nothing here is observed behaviour. Amends [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene format version 3 with a chained migration), [ADR-0023](ADR-0023-hdr-skylight.md) section 7 and [ADR-0033](ADR-0033-physical-sky-atmosphere.md) sections 3 and 5 (exposure, ACES and the aerial perspective move from the lit and background shaders into a post pass over an HDR colour target), and the RHI contracts named in section 6.

## Context

At main `2683bee` (M32 complete) the scene renderer (`engine/scene_renderer`, [ADR-0020](ADR-0020-editor-lit-scene-rendering.md)) draws lit geometry in one forward shader (`shaders/textured_mesh.frag.slang`): PBR, clustered point lights (unshadowed), the sun as the first directional light with four shadow cascades, the environment (an HDR image or the M32 sky-built cube). Each lit shader and the background shader apply the M32 aerial perspective (a 32 x 32 x 32 froxel volume over 32 km with quadratic slices: the first slice ends near 8 m, the second near 70 m), then EV100 exposure and Narkowicz's ACES, and write to an sRGB target; the editor's Renderer tab also writes an entity-id target (R32G32_UINT) for picking, and the asset previews and the samples render through the same renderer. There is no HDR colour target, no post pass, no history buffer, no motion vectors and no temporal filtering; ADR-0033 deferred the HDR target to this stage. In `record_prepasses` the atmosphere passes run before the shadow cascades. The scene format is version 2 (ADR-0033); unknown root keys are ignored. Push constants are full at 128 bytes in the lit shader (KI-0004). At courtyard scale the M32 atmosphere gives no visible near haze (0035:T002a, T004).

## Problem

Choose how M33 produces volumetric fog lit by the sun, the sky and point lights, with light shafts from the sun's shadows and a stable image (spec R1-R4), how the fog is authored and saved (R5), and what this changes in the renderer, the RHI, the shaders and the scene format, without breaking the editor's contracts (R6).

## Options

Per decision area the T000 decision forms offered (recommendation first in each form; exact answers in the 0036 T000 ledger entry and [research](../../.specify/specs/0036-volumetric-fog/research.md)):
1. Technique: a dedicated froxel volume; re-slicing the M32 aerial-perspective volume; an analytic height fog with screen-space shafts.
2. Stability and the HDR target: temporal reprojection inside the volume with no HDR target yet; an HDR target and a post pass now; brute force without history.
3. Media: height fog only; height fog plus local fog boxes; height fog plus 3D noise.
4. Lights in the fog: the sun and the sky; also point lights.
5. Temporal on top of the HDR target: both; the HDR target only.
6. Persistence: version 3 with a migration; an optional key in version 2.
7. Acceptance scene: a new `fog_scene.json`; fog added to `sky_scene.json`.
8. Measurement: none; Release GPU timings.

## Decision

The human answered on 2026-12-06 (AskUserQuestion, two forms). Where the human delegated a choice, the resolution is marked "delegated".

### 1. Technique: a dedicated camera froxel volume, AAA style

Human: "Try using a AAA / Rockstar / Unreal style approach state of the art". Resolved as the state-of-the-art froxel approach shared by Unreal's volumetric fog, Frostbite (Hillaire 2015) and Wronski 2014, which is also the recommended option: a camera-frustum-aligned volume of 8 x 8 pixel tiles by 128 slices (working values, Unreal's defaults), slice depths distributed exponentially from a near distance (working 0.5 m) to the volumetric fog distance (an authored setting, default 128 m). Per frame, compute passes (a) inject the media and the lighting into a scattering/extinction volume and (b) integrate it front to back into an in-scattering/transmittance volume with Frostbite's energy-conserving segment integral. Beyond the volumetric distance the same height fog is applied analytically (closed-form integral along the view ray), as Unreal's exponential height fog does, so the two meet without a seam. The M32 aerial-perspective volume keeps its role and its contract for the planet-scale haze.

### 2. HDR colour target and post pass

Human: "HDR target + post pass now". The scene renderer renders lit geometry and the sky/environment background as linear HDR radiance (before exposure) into an RGBA16F colour target it owns per output size, with the depth target made sampleable; the entity-id target is unchanged. A new full-screen post pass reads the HDR colour and the depth and, per pixel, applies (in this order) the volumetric fog from the integrated volume, the analytic height fog beyond it, the M32 aerial perspective (moved here from the lit and background shaders), the EV100 exposure and ACES, then writes the caller's existing sRGB output. Every client of the scene renderer goes through it: the editor's Renderer and Viewport tabs (the direct pass of KI-0003 records the extra transitions), the asset previews and thumbnails, and the samples. A scene without fog and without a sky must look as before (same shading, exposure and ACES; only the order of operations moves). No bloom, no auto exposure, no screen-space anti-aliasing in this stage.

**Amendment (2026-12-06, 0036:T001, before any code).** RGBA16F holds at most 65504, and the physical units of ADR-0033 exceed it (the sun disc is about 1.5e9 cd/m2; sunlit specular highlights at 100,000 lux overflow too), so radiance written "before exposure" would become inf, then NaN after ACES. Human: "Chose what a state of the art engine would do" (delegated), resolved as the pre-exposure of Frostbite and Unreal: the lit and background shaders write radiance multiplied by the scene's exposure (`core::exposure_from_ev100`), and the post pass multiplies the aerial-perspective in-scattering (and, from T002, the fog's) by the same exposure before ACES. The result is the order of this section exactly (exposure is linear), so the look is unchanged; only where the multiplication happens moves. Human: "Alpha mask (Recommended)": the HDR target's alpha marks the pixel kind, 1 for scene radiance (fog, aerial perspective and ACES apply) and 0 for colours that are already display-referred (unlit draws such as the Viewport tab and the light markers, the asset-preview rig, which tone-maps itself, the debug heatmap and the clear colour), which the post pass passes through unchanged; the alpha written to the caller's output stays 1.

### 3. Media: exponential height fog with animated noise (delegated)

Human: "Just chose the most fitted answer for state of the art approach". Resolved by the agent as the medium Unreal and RDR2 both use for an outdoor scene: one scene-wide exponential height fog (extinction at a base height, falling off exponentially with altitude above it, constant below it), a scattering albedo (rgb), a Henyey-Greenstein anisotropy g, and an animated tiling 3D noise modulating the density (strength, scale, wind velocity) sampled only inside the volumetric distance. Local fog volumes (boxes as entities, a new component) are not part of M33; revisit with M35 vegetation or the M25 reference scene.

### 4. Lights in the fog: sun with shadows, sky, point lights

Human: "Also point lights". Each froxel receives: the sun (the first directional light, its illuminance attenuated by the M32 transmittance when the scene has a sky), shadowed by one comparison sample of the cascaded shadow map at the froxel's jittered position (the light shafts), with the Henyey-Greenstein phase; the sky or environment ambient from the environment record's diffuse coefficients with the isotropic phase; and the point lights from the existing light clusters (froxel to cluster cell), unshadowed like their surface lighting, with their physical candela intensity and the Henyey-Greenstein phase. The shadow cascades are recorded before the fog injection pass.

**Amendment (2026-12-28, [ADR-0058](ADR-0058-spotlights.md) Decisions 3 and 5, 0025:T003).** Spots light the froxels too, with the falloff of the surfaces. Each point light and spot has a strength in the fog, 1 by default, which scales what it adds to the fog and to the clouds near the camera. The particles do not read it: they are lit as surfaces are. A spot with a shadow map lights neither the froxels nor the particles behind what it holds, with one comparison for each (0025:T005).

### 5. Temporal reprojection inside the volume

Human: "Yes, both (Recommended)". Each frame jitters the sample position inside every froxel (a Halton sequence, the same offset along a view column) and blends the new scattering/extinction with the previous frame's value reprojected through the previous view-projection (a second, ping-pong volume; exponential blend, working weight 0.05 for the new frame), rejecting samples that reproject outside the volume. History resets on a scene load, a camera cut (a jump larger than a working threshold), a resize, Play start and Stop, and a fog-settings change. Trails behind fast-moving point lights are an accepted, known artifact of the technique (Unreal documents the same).

### 6. Renderer, RHI and shader consequences

Approved as consequences of sections 1-5 (exact signatures belong to the implementation tasks, reviewed against this list): the RHI gains a sampleable depth target and the HDR colour target as inputs of a full-screen pass (a per-pass input set or bindless slots, the choice recorded by T001), and the fog volumes as compute-written 3D images reusing M32's 3D-image and in-frame compute support; the device-global set 0 gains the integrated fog volume and a `FogParams` record (new bindings after 14), placeholders when there is no fog; the lit shader's push constants do not grow. The fog passes take their own push constants. No new engine module: the fog lives in `lighting` (parameters and CPU reference) and `scene_renderer` (passes and the post pass), and its record follows the hand-kept layout rule with a reflection-offset test (like `MaterialParams` and `AtmosphereParams`).

**Pass-input mechanism (recorded by 0036:T001, 2026-12-06).** A per-pass input set, not bindless slots: every graphics pipeline layout is {set 0, set 1}, set 1 (`rhi::kPassInputDescriptorSet`) holding two fragment-stage combined image samplers (nearest, clamp-to-edge, partially bound), the colour input at binding 0 and an optional `D32_SFLOAT` depth input at binding 1. `CommandList::bind_pass_inputs(pipeline, PassInputs)` validates the images (`rhi::pass_inputs_error`: live `create_image` images with Sampled usage, one layer, a matching depth extent), takes a fresh set from the frame slot's pool (at most `kMaxPassInputBindsPerFrame` = 16 per frame) and binds it, mirroring the compute set of `bind_compute_resources`. Rationale: the bindless texture array holds sRGB/UNORM material textures with a linear sampler and a fixed 1024-slot budget (KI-0010); a depth image needs a nearest sampler and a depth-aspect view, and per-size render targets would churn slots. The scene renderer owns its RGBA16F colour and `D32_SFLOAT` depth targets per output size (an LRU cache of two sizes, the editor's two tabs and a preview's pane and thumbnail sizes) and their transitions: `record_scene` renders the scene into them and leaves them in ShaderReadOnly, `draw_post` runs the post pass inside the caller's rendering scope on its output; `draw` is removed and `SceneRendererDesc::color_format` now names the post pass's output format.

### 7. Persistence: scene format version 3

Human: "Version 3 + migration (Recommended)". `kSceneFileVersion` becomes 3 with an optional `fog` root entry (density at the base height, base height, height falloff, albedo, anisotropy, noise strength, scale and wind, volumetric distance); the version 2 to 3 migration is the identity (no fog), chained after the version 1 to 2 migration as ADR-0033's revisit criterion requires; a missing `fog` means no fog. The committed scenes are regenerated at version 3 by their generators. Malformed `fog` entries fail the load with a message, like `sky`. *Clarification (0036:T001a, 2026-12-06): `sky` does not fail the load; ADR-0033 section 6 clears a malformed `sky` with one warning and the rest of the scene loads. The governing words are "like `sky`", so a malformed `fog` is cleared with one warning (no fog) and the scene loads; a stray `fog` key in a version 2 file is dropped by the migration.*

### 8. Acceptance scene and measurement

Human: "New fog_scene.json (Recommended)": a generated `projects/Sandbox/Assets/Scenes/fog_scene.json`, the sky scene's courtyard with height fog, a low sun placed to cast shafts through the arch, and a couple of point lights; `sky_scene.json` keeps its look. Human: "No measurement (Recommended)": no performance measurement is approved; the volume and history sizes above are unmeasured working values (about 0.3 M froxels per 1080p frame, three RGBA16F volumes) to revisit only if the editor becomes visibly slow.

### 9. Task split

T001 HDR colour target and post pass (exposure, ACES and the aerial perspective moved, all clients, the look unchanged); T001a fog data and maths (`FogSettings`, scene format version 3 with its migration, `FogParams` C++/Slang with the reflection test, the CPU reference of the height fog, its analytic integral, the phase function, the slice mapping and the integration); T002 the froxel volume with the sun, its shadows and the sky ambient, the integration and the analytic fog beyond, applied in the post pass; T002a temporal reprojection, jitter and the animated noise; T002b point lights in the fog; T002c (added 2026-12-07 by the human's decision on KI-0021: the fog volume was not created for a view wider or taller than 2048 px because the RHI capped 3D images at 256 per edge; "Raise the limit (Recommended)", keeping the 8 px tiles of section 1 and amending ADR-0033 section 2 when implemented) the fog volume sized to any view; T003 editor authoring and the generated `fog_scene.json`; T004 live acceptance; T005 convergence and the M34 bundle.

## Consequences

- Every client of the scene renderer changes its frame: one more colour target and a post pass. The look of fog-free scenes must be proved unchanged (T001), in the editor's tabs, the previews, the thumbnails and the samples.
- The lit and background shaders lose their in-shader exposure, ACES and aerial perspective; ADR-0023 section 7 ("tone mapping inside each lit shader") and ADR-0033 sections 3 and 5 are amended accordingly.
- Scene files become version 3; older builds refuse them rather than silently dropping the fog.
- The shadow cascades move before the fog injection inside `record_prepasses`.
- Memory grows by three camera-sized RGBA16F volumes plus the HDR target; the per-frame cost is an unmeasured hypothesis.
- Temporal filtering adds history state that must reset on loads, cuts, resizes and Play/Stop, or the fog smears.

## Rejected alternatives

- Re-slicing the M32 aerial-perspective volume: would amend an accepted contract and trade far-haze resolution for near fog.
- An analytic height fog with screen-space shafts: shafts only with the sun on screen, no shadowed volumes, nothing reusable for clouds or particles.
- Keeping fog in the lit shader without an HDR target: declined by the human in favour of the post pass.
- Brute force without history: likely banding and noise flicker.
- Local fog boxes and an optional `fog` key in version 2: see sections 3 and 7.

## Future reconsideration criteria

- The editor becomes visibly slow with fog on: lower the slice count or tile resolution, or measure in Release with a budget the human sets.
- Visible trails or ghosting the human objects to: tune the blend weight or add variance clipping (a known froxel-TAA improvement).
- M36 volumetric clouds or M37 particles need to composite with the fog or need screen-space anti-aliasing, bloom or auto exposure: extend the post pass under their own gates.
- Transparency arrives: transparent surfaces need the fog applied per surface, not only in the post pass.
- Local fog volumes become a goal (M35 or M25).

## As built (0036:T001-T004, 2026-12-06 to 2026-12-07)

- HDR target and post pass (T001, PR#220): the RHI pass-input set (`CommandList::bind_pass_inputs`, set 1 of every graphics layout, section 6); `SceneRenderer::record_scene` and `draw_post` with renderer-owned RGBA16F colour and D32 depth targets; `post_process.frag.slang` applying the aerial perspective, exposure and ACES with the alpha mask for display-referred pixels (section 2 amendment: pre-exposed radiance); every client moved (editor viewport, asset previews, `lighting_demo`).
- Fog data (T001a, PR#221): `lighting::FogSettings`, `FogParams` (64 B, C++ and Slang with the reflection test) and the CPU reference of the height fog, its closed-form optical depth, the Henyey-Greenstein phase, the exponential slice mapping and the Frostbite integration; scene format version 3 with the version 2 migration and the `fog` root entry (a malformed entry cleared with a warning, section 7 clarification).
- Froxel volume (T002, PR#222): `fog_inject` and `fog_integrate` compute passes after the cascades and light culling, volumes ceil(w/8) x ceil(h/8) x 128 RGBA16F at set 0 bindings 15 and 16, the sun through one cascade sample per froxel, the sky ambient, the analytic height fog beyond the volumetric distance, applied in the post pass.
- Temporal reprojection and noise (T002a, PR#223): Halton jitter over 16 frames, reprojection of the previous injected volume with rejection, the temporal blend, animated tiling value noise with wind.
- Point lights (T002b, PR#224): the clustered point lights scattered per froxel, unshadowed, in candela, with the same phase.
- Volume size (T002c, PR#225): `rhi::kMaxVolumeExtent` 2048 with the backend's `maxImageDimension3D` check and a refused size logged once (KI-0021 resolved; ADR-0033 section 2 amendment).
- Editor and scene (T003, PR#226): the Scene window's "Volumetric fog" section through ImGui-free `editor/fog_authoring.*` with clamping and one undo step per drag, Play/Stop carrying the fog, the generated `projects/Sandbox/Assets/Scenes/fog_scene.json`.
- Live (T004, PR#227): the V-GUI matrix on the RX 7900 XTX with validation on, driven by the agent through computer use (the person's observation delegated by the human): shafts through the arch with the sun behind it, the fog following the sun, lamp halos (visible with the sun off; negligible against daylight at EV100 12), stability at rest, dollying and orbiting, authoring, Play/Stop, save equality, fog-free and migrated scenes, the editor regression; clean logs. No measurement was approved or recorded.

## Amendment (2026-12-09): the fog drift reads the scene wind

Approved in [ADR-0037](ADR-0037-vegetation-gpu-driven-foliage.md) section 5 (0038:T000); to be implemented by 0038:T002. `FogSettings::wind` moves to a scene-level `wind` (velocity, gustiness) shared with the vegetation; the noise drift uses its velocity exactly as before, and the scene format version 5 migration carries existing values over, so fog scenes keep their look.

## Amendment (2026-12-30): the exposure can change from frame to frame

[ADR-0059](ADR-0059-time-of-day.md) Decisions 5 and 6. As implemented in 0055:T003 and T004: with `adaptive` in the scene's `exposure` entry, `ExposureFeature` builds a histogram of the image that the post pass is about to show and moves the exposure of the next frame towards its target, within the scene's limits and speeds. The value stays on the GPU, and every pass that pre-exposes its light (section 2) reads it from the `exposure` record. The histories of the fog and the clouds are scaled by the ratio of the two exposures, and dropped after a cut. The fog also starts a new history when the light of the sky appears or jumps ([KI-0034](../known-issues.md)). A fixed exposure has no pass of its own.
