# ADR-0033: Physical sky, sun units and aerial perspective (M32)

Status: ACCEPTED (2026-12-05) — decisions of feature 0035 only. Implementation, acceptance and delivery belong to the [0035 task ledger](../../.specify/specs/0035-physical-sky/tasks.md); nothing here is observed behaviour. Amends [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene format version 2 with the first migration), [ADR-0023](ADR-0023-hdr-skylight.md) (the environment is either an HDR image or the computed sky; physical units) and the RHI contracts named in section 2.

## Context

M32 is the first stage of the nature and atmosphere block ([ADR-0032](ADR-0032-nature-atmosphere-priority.md)). At main `db825a2` (re-verified by 0035:T000):

- The scene renderer (`engine/scene_renderer`, [ADR-0020](ADR-0020-editor-lit-scene-rendering.md)) draws lit geometry in one forward shader (`shaders/textured_mesh.frag.slang`) with PBR, clustered point lights and the first directional light (the sun, `LightData[0]`) with four cascades. Each lit shader applies Narkowicz's ACES (`shaders/tone_mapping.slang`) and writes to an sRGB target (the editor viewport is `R8G8B8A8_SRGB`); there is no HDR target, post pass or exposure.
- Lights use relative intensities (`ecs::Light`: the starter scene's sun 0.6, point lights 6); the M22 environment (ADR-0023) is a Radiance `.hdr` built once on load by blocking compute jobs (`EnvironmentBuilder`, `Device::run_compute_job`) into a prefiltered specular cube, CPU diffuse spherical harmonics and a split-sum lookup, bound device-global at set 0 bindings 7-9 with the 176 B `EnvironmentParams`; the scene holds one optional root `environment` entry (asset, intensity, yaw, visible) and its background pass draws level 0 of the cube.
- The RHI has 2D, 2D-array and cube images (`ImageDesc` has no depth); compute that writes images exists only as blocking one-shot jobs with a dedicated set 1 (sampled array, sampled cube, one storage image); the per-frame compute dispatch (light culling) uses buffers only. Push constants are full at 128 B (KI-0004). The scene format is version 1 with no migration (ADR-0009, KI-0008).

Research (the [T000 research record](../../.specify/specs/0035-physical-sky/research.md#t000-research-record-2026-12-05-main-db825a2)): Hillaire 2020's reference implementation (`sebh/UnrealEngineSkyAtmosphere`, MIT) and Bruneton's 2017 implementation (BSD-3) were read through a web-fetch agent; the Earth parameters and the 192 x 108 sky-view lookup size below come from the reference source. The paper PDF could not be fetched, so the other lookup sizes are working values to confirm in T001a and no published timing is relied on.

## Decision

The human answered the decision forms on 2026-12-05 (AskUserQuestion; exact answers in the 0035 T000 ledger entry). Where the human delegated a choice, the resolution is marked "delegated".

### 1. Technique: Hillaire 2020 lookup tables on the GPU

Human: "GPU Hillaire LUTs per frame". The atmosphere is Hillaire's single-scattering ray march plus his isotropic multiple-scattering approximation, with Earth defaults from the reference source: ground radius 6360 km, top 6460 km; Rayleigh scattering (5.802, 13.558, 33.1) x 10^-6 /m, scale height 8 km; Mie scattering 3.996 x 10^-6 /m, extinction 4.440 x 10^-6 /m, scale height 1.2 km, Cornette-Shanks phase with g = 0.8; ozone absorption (0.650, 1.881, 0.085) x 10^-6 /m in a tent layer peaking at 25 km (zero at 10 and 40 km); ground albedo 0 by default; sun angular radius 0.004675 rad. No code is copied from either reference; a CPU reference integrator in the new code is the test oracle.

Lookup tables (sizes are working values except the sky view):
- **Transmittance** (256 x 64, RGBA16F) and **multiple scattering** (32 x 32, RGBA16F): depend only on the atmosphere settings; rebuilt when they change.
- **Sky view** (192 x 108, RGBA16F, Hillaire's latitude-compressed parameterization): rebuilt every frame from the camera altitude and the sun.
- **Aerial perspective** (section 3): rebuilt every frame from the camera.

Confirmed by 0035:T001a (no decision changed): transmittance 256 x 64 (40-step march; largest absolute difference to a 4000-step march 0.003 with the Earth defaults, 0.0075 with aerosol 3) and multiple scattering 32 x 32 (64 sphere directions of 20 steps) are kept; the record is the 144 B `AtmosphereParams` at set 0 binding 14 (Earth defaults in km and 1/km, the aerosol density and ground albedo applied, sun and camera rows reserved for T002); both lookups are built in-frame by `SceneRenderer::record_atmosphere_lookups` only when the medium changes, and the GPU result matched the CPU reference on real hardware (`samples/atmosphere_check`, evidence in the 0035 ledger).

The passes are recorded by the scene renderer as prepasses (added to `record_prepasses` on the direct path and exposed as individual `record_*` calls for the render-graph path, the existing pattern), before the shadow and lit passes. A scene without a sky records none of them.

### 2. RHI additions (public API, human-approved with the technique)

Human: "Add 3D images to RHI (Recommended)", and the technique above. The RHI gains, behind its existing abstraction and with Vulkan validation coverage:
- **3D images:** the sampled/storage image description (`SampledImageDesc`, the path of the environment images; clarified by 0035:T001, which found `ImageDesc` is the attachment path) gains a depth: depth > 1 is a 3D image, sampled with trilinear filtering and writable as storage images.
- **In-frame compute writing images:** a frame command list can bind storage images for a compute dispatch, with the barriers to fragment reads, so the per-frame lookups need no blocking job.
- **Device-global atmosphere bindings:** the transmittance, sky-view and aerial-perspective images and a new `AtmosphereParams` record (a seventh hand-kept layout under KI-0004: C++ struct, Slang mirror, stride constant, reflection-offset test) at new set-0 bindings, always valid (placeholders and a zeroed record without a sky, as the environment does). T001 adds the image bindings 10-13; the record (binding 14) comes with its layout in T001a (clarified by 0035:T001). Push constants stay unchanged.
- **Compute-job buffer output:** `ComputeJobDesc` can write a storage buffer, so the diffuse projection of section 4 runs on the GPU without readback.
- **Diffuse coefficients from a GPU buffer** (amendment, human-approved 2026-12-06 at the start of 0035:T002b: "GPU copy into the record"): the environment record is written only from the CPU (`update_environment`), so the buffer output above had no path into it. `Device::bind_environment_diffuse(buffer, offset)` names a storage buffer range holding the record's nine diffuse coefficients (144 B, the layout of `EnvironmentParams::diffuse_sh`); while it is bound, every frame copies that range over the record's coefficients on the GPU after the CPU record is applied, with the barriers to the shaders' reads. A null handle unbinds (the CPU coefficients apply again); destroying the bound buffer unbinds it. Rejected: a synchronous buffer readback to the CPU (offered as recommended) and a CPU projection.
- **3D-image edge limit raised to 2048** (amendment, human-approved 2026-12-07 in 0036:T002b, "Raise the limit (Recommended)", implemented by 0036:T002c, [KI-0021](../known-issues.md)): `rhi::kMaxVolumeExtent` goes from 256 to 2048 so ADR-0034's froxel volumes of 8 px tiles follow any view (the largest 2D target, `kMaxTextureExtent` 8192, needs 1024). Correction of the decision's rationale: the Vulkan specification guarantees only 256 for `maxImageDimension3D` (2048 is what desktop drivers report; the RX 7900 XTX reports 8192), so the Vulkan backend also refuses a 3D extent above the device's own `maxImageDimension3D` with a logged error, and a renderer whose volume is refused keeps the analytic fog.

### 3. Aerial perspective: a camera froxel volume

Human: "Froxel volume", with "Add 3D images to RHI (Recommended)". A 32 x 32 x 32 RGBA16F 3D image (working size) aligned to the camera frustum holds the in-scattered radiance (rgb) and the mean transmittance (a) from the camera to each slice, distributed over a fixed aerial-perspective range (working value 32 km, slices spaced quadratically). The lit shader samples it at the fragment and applies `color * T + inscatter` before exposure and ACES; the sky pass already includes its own atmosphere. Opaque geometry only (there is no transparency). An authored aerosol multiplier (section 5) scales the Mie density so haze is visible at courtyard scale. M33's volumetric fog reuses this volume or replaces it with its own froxels.

Implemented by 0035:T002a (2026-12-06): the volume is 32 x 32 x 32 RGBA16F, texel (x, y) the ray through that texel centre of the screen (the camera ray basis of the sky background), slice z at 32 km times ((z + 0.5) / 32)^2 (the first slice centre about 8 m away), marched 4 steps per slice; rgb is the in-scattered luminance per unit sun illuminance (single scattering and the multiple-scattering lookup) and a the mean transmittance. The march ignores the planet's ground (the scene's geometry ends the ray; below it the medium is taken at the ground) and stops at the top of the atmosphere. The lit shader reads it at the fragment's screen position and distance, fading to no effect nearer than the first slice centre, and applies `color * T + inscatter * sun illuminance` before exposure. Because push constants are full (KI-0004), the record's flags gain a per-frame bit (`kAtmosphereFlagAerialPerspective`, not part of the medium comparison) that the renderer sets, and binds the volume, only once a frame has written it, so the first frame with a sky draws no haze and nothing samples an undefined image. The GPU volume matched the CPU reference on real hardware within 5.1e-3 relative (`samples/atmosphere_check`). At courtyard scale (the editor camera's 100 m far plane) Earth's aerosol gives no visible haze; it shows at high `aerosol_density` values (hundreds to thousands).

### 4. Sky lighting: rebuild the environment from the sky on change

Human: "Rebuild cube on change (Recommended)". When the sun direction, the sun illuminance or the sky settings change (not every frame), blocking compute jobs render the sky radiance from the lookup tables into a cube (without the sun disc, which is the direct light), run the existing M22 prefilter chain for the specular cube and project the diffuse spherical harmonics on the GPU into the environment record. The lit shader's `environment_ambient` path is unchanged. When a scene has a sky, the sky replaces the HDR image as the environment (ambient and background); scenes with only an HDR image are unchanged. A change while the sun is dragged rebuilds at most once per frame.

Implemented by 0035:T002b (2026-12-06): the source cube (128 px, its mip 0 from the per-frame sky-view lookup times the sun's top-of-atmosphere illuminance, without the disc) is built from the previous frame's sky view, so a change lights the scene one frame later. A rebuild happens when the medium, the sun direction or the sun illuminance differ from the last attempt (`same_sky_lighting`); a failed build is not retried until one of them changes. The diffuse coefficients are projected from the cube's 32 px mip with exact texel solid angles into a 144-byte storage buffer that `Device::bind_environment_diffuse` copies into the record every frame (section 2 amendment); they matched the CPU projection of the same cube on real hardware within 3.1e-6 relative (`samples/atmosphere_check`). A sky that returns with other lighting drops the old sky's environment, and unbinding the buffer restores the CPU coefficients. A build takes 16 jobs (15 once the BRDF lookup exists), about 6 ms on the reference GPU.

### 5. Sun, units and exposure

Human: "Physical lux + EV". Light units become physical: a directional light's intensity is illuminance in lux, a point light's is luminous intensity in candela, an HDR environment's intensity is a radiance multiplier in cd/m² per unit. The scene has an exposure value `ev100` (manual; automatic exposure stays a non-goal); the lit and background shaders multiply radiance by `1 / (1.2 * 2^ev100)` before ACES (the saturation-based exposure of the Frostbite course), passed through the device-global records (no push-constant change). The lit shader's constant ambient fallback (no environment) is expressed in the same units, so it scales with the migration; the preview rig reads no device-global record and keeps its own fixed lighting.

The sun is the first directional light, as today: its rotation is the sun direction (gizmo, undo and persistence unchanged). With a sky, its illuminance and colour are the sun's illuminance at the top of the atmosphere; the light reaching the scene is multiplied by the atmosphere's transmittance at the camera for that direction (computed on the CPU by the reference integrator and uploaded with the light, so the direct light, the sky and the shadows change together). The sky pass draws the sun disc at the sun's direction with its angular radius, attenuated by the same transmittance. Below the horizon the disc and the direct light fade with the transmittance (no night sky, spec non-goal).

Implemented by 0035:T001b (2026-12-06): K and the default EV100 live in `core/light_units.hpp` (`kRelativeIntensityScale`, `kDefaultEv100`, `exposure_from_ev100`); the exposure travels in the environment record as `EnvironmentParams::ev100_offset` (EV100 minus 15, a former pad, so a zeroed record, as in a sample that never uploads one, is the default exposure), written by the scene renderer every frame that uploads the environment; the constant ambient term is the old value times K; the fresh-light and environment defaults are the old defaults times K, so a new light or environment looks as before; samples/lighting_demo and samples/pbr_demo carry their old intensities times K.

Implemented by 0035:T002 (2026-12-06): the sky view is recomputed every frame with a sky from the record's camera (scene metres above the planet's pole, only the altitude used) and sun rows; its mapping puts the horizon on the middle row with a square-root compression on both sides and the sun's azimuth at x 0. The sun's transmittance is computed on the CPU by `lighting::sun_transmittance_at` (the transmittance lookup's march) and multiplies the uploaded sun colour, while the record keeps the unattenuated top-of-atmosphere illuminance for the sky. The sun disc is a uniform disc whose luminance is the illuminance over its solid angle, attenuated by the transmittance lookup along each ray. With a sky the sky replaces the environment background; the HDR environment still lights the scene until 0035:T002b.

HDR target: human "Defer to M33 (Recommended)": the in-shader ACES stays; M33 decides the HDR target and any post pass.

### 6. Persistence: scene format version 2 with a migration

Human: "Scene version 2 + migration"; the conversion rule was delegated ("I don't know just do the option thats more likable for the long term / AAA aspect of the project ..."), resolved by Main as the offered recommendation "Preserve the look":
- `kSceneFileVersion` becomes 2. Loading a version 1 file migrates it in memory: every `Light` intensity and the `environment` intensity are multiplied by K = 1.2 * 2^15 (about 39,322) and the scene's `ev100` is set to 15, so the exposure cancels K and an old scene renders as before. Saving always writes version 2. A version above 2 is refused as today. This is the project's first migration: it is one pure, tested function from a version 1 document to a version 2 document, and later versions chain such functions.
- Version 2 adds two optional root entries beside `environment`: `exposure` (`{"ev100": number}`, default 15 when absent) and `sky` (`{"aerosol_density": number, "ground_albedo": [r, g, b]}`, Earth defaults otherwise; its presence turns the computed sky on). A malformed entry is cleared with one warning, as `environment` is.

Human: "Sun = light, `sky` entry (Recommended)": no time-of-day control and no full coefficient panel; the editor authors the `sky` and `exposure` entries in the scene settings with undo, and Play/Stop restores them exactly (they are scene data, ADR-0026).

Implemented by 0035:T003 (2026-12-06): the Scene panel's "Sky and exposure" section (EV100, the computed-sky switch, the aerosol density up to 10,000 and the ground albedo) edits through ImGui-free authoring functions that clamp to what the loader accepts, so an authored value saves and loads unchanged. The undo entries are new history kinds for the exposure and the sky that share the environment's drag bracket (a drag is one step). Play copies them with the scene and Stop restores the authored ones by construction. `projects/Sandbox/Assets/Scenes/sky_scene.json` is generated by a hidden test case from the starter layout (no environment, the `sky` entry with aerosol 1 and a 0.3 ground albedo, EV100 15, the starter's sun direction with a white 100,000 lux illuminance) and checked byte for byte, line endings aside (the repository stores LF).

### 7. Acceptance and content

Human: "Keep starter HDR, new sky scene". The starter scene keeps the Kloppenheim HDR environment (migrated to version 2 by regeneration). A new generated scene, `projects/Sandbox/Assets/Scenes/sky_scene.json` (the starter layout with the `sky` entry and physical lights instead of the HDR image), carries the sky acceptance; the HDR path stays covered by the starter scene. No measurement is approved (none was offered with this choice); timings observed in passing are notes, not budgets.

## Consequences

- Tasks re-split (spec R1-R8 preserved): T001 RHI additions; T001a atmosphere model, CPU reference and the transmittance and multiple-scattering lookups; T001b physical units, exposure and scene version 2 with its migration and the `sky`/`exposure` entries; T002 sky view, sky background, sun disc and sun transmittance; T002a aerial-perspective volume; T002b sky lighting rebuild; T003 editor authoring and the generated sky scene; T004 live acceptance; T005 convergence and the M33 bundle.
- Every existing scene file in the repository is re-saved as version 2 by its owning generator or by load-and-save; the rendered look must not change (a migration test compares shaded inputs before and after).
- The scene renderer gains per-frame compute work for a scene with a sky (sky view and aerial perspective) and on-change blocking jobs; scenes without a sky pay nothing new.
- KI-0004 gains a seventh layout; KI-0008's "no migration exists" ends; ADR-0009 and ADR-0023 carry amendment notes.

## Rejected alternatives

- CPU sky fed to the M22 builder (offered as recommended): no RHI change, but no per-frame aerial perspective and no reusable lookups for M33/M36; the human chose the GPU path.
- Bruneton 2008 precomputation: higher-dimensional tables, expensive to rebuild when settings change.
- Hosek-Wilkie or Preetham: sky colour only, no aerial perspective or physical basis for fog and clouds.
- Relative units with a manual exposure or without exposure; physical units without migration; a per-scene "sun = 100,000 lux" factor; refusing version 1.
- Aerial perspective in the forward shader from the cube; deferring it (would fail R3); a 2D-array volume with manual slice blending.
- A small sky cube every frame; blending the sky with an HDR image.
- Time-of-day control; a full atmosphere coefficient panel.
- An HDR colour target and post pass now (deferred to M33).

## Future reconsideration criteria

- Measured per-frame cost of the sky-view and aerial-perspective passes too high in Release: cache the sky view when the camera altitude and sun are unchanged, or lower the volume.
- M33 fog needs an HDR target or temporal filtering: decide there; revisit where the aerial perspective is applied.
- Night sky, moon, time of day, weather or planet-scale views become goals.
- A second migration is needed: chain a version 2 to 3 function rather than editing this one.

## As built (0035:T001-T004, 2026-12-06)

- RHI (T001, PR#210): 3D images, in-frame compute writes to storage images with the barriers to fragment reads, the device-global atmosphere bindings (set 0, 10-14) with placeholders and the compute-job storage-buffer output; the null and counting fakes follow.
- Atmosphere (T001a, PR#211): `AtmosphereParams` (C++ and Slang, reflection-offset test), the CPU reference integrator and the transmittance and multiple-scattering lookups, rebuilt on a settings change only.
- Units (T001b, PR#212): scene format version 2 with the pure version 1 migration (K = 1.2 x 2^15, EV100 15), the optional `exposure` and `sky` root entries, exposure applied before ACES through `EnvironmentParams::ev100_offset`.
- Sky (T002, PR#213; T002a, PR#214; T002b, PR#215): the 192 x 108 sky view, the sky background with the sun disc, the sun's transmittance on the uploaded light; the 32^3 aerial-perspective volume at binding 13; the sky environment rebuilt on a sun or settings change with the GPU diffuse projection copied into the record through `Device::bind_environment_diffuse` (the section 2 amendment).
- Editor (T003, PR#216): the Scene panel's "Sky and exposure" section through ImGui-free authoring with undo, Play/Stop restore, and the generated `projects/Sandbox/Assets/Scenes/sky_scene.json`.
- Live (T004, PR#217): the V-GUI matrix on the RX 7900 XTX with validation on, driven by the agent through computer use: sun sweep, haze, ambient, authoring, save/load, Play/Stop, the HDR path, a version 1 scene migrated, the editor regression; clean logs. No measurement was approved or recorded. At courtyard scale Earth aerosol gives no visible haze; dense haze needs aerosol densities in the hundreds, which also dims the sun through the whole atmosphere: a near-camera fog is M33's (0036).

## Amendment (2026-12-06): the aerial perspective and exposure move to the post pass (approved, not yet implemented)

Approved in [ADR-0034](ADR-0034-volumetric-fog-hdr-post.md) section 2 (0036:T000); to be implemented by 0036:T001. Sections 3 and 5 keep their models and records, but the aerial perspective and the EV100 exposure are applied in the new post pass over the HDR target instead of the lit and background shaders; the aerial-perspective volume's contract (binding 13, size, range, slices) is unchanged.

## Amendment (2026-12-29): a time of day can move the sun

[ADR-0059](ADR-0059-time-of-day.md) ends "no time-of-day control" in section 6. As implemented in 0055:T001: a scene with a `time_of_day` entry takes the direction of its sun, still the first directional light, from the hour. The entity keeps the rotation, colour and strength that it was given. Since 0055:T002 such a scene also has a night: the atmosphere takes a second source, the moon, which becomes the key light below a height of the sun of -6 degrees, and stars from a fixed seed. Since 0055:T003 its environment is rebuilt when the sun has turned by 0.1 degrees and fades in every sky. Since 0055:T004 the exposure of section 5 can adapt to the image ([ADR-0034](ADR-0034-volumetric-fog-hdr-post.md)).
