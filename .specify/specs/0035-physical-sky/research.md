# Research: 0035 - Physical sky and sun

Status: T000 record added (2026-12-05) — baseline prepared by 0034:T005 at main `934e66e`, re-verified and completed by 0035:T000 at main `db825a2`; the approved design is [ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md), not this file.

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

## T000 research record (2026-12-05, main `db825a2`)

Source facts re-verified by Main at `db825a2` (the baseline above holds), plus:
- `rhi::ImageDesc` (`engine/rhi/include/aurore/rhi/types.hpp`) has width, height, format, usage, memory and `array_layers`: no depth or 3D image. Compute that writes images exists only as blocking `Device::run_compute_job` jobs with set 1 (`kComputeJobSampledArrayBinding`, `kComputeJobSampledCubeBinding`, `kComputeJobStorageBinding`, one storage image per job, no buffer output); the per-frame light-culling dispatch writes buffers only.
- The editor viewport colour target is `R8G8B8A8_SRGB` (`editor/viewport_panel.hpp` `kViewportColorFormat`), previews too (`editor/asset_preview.cpp`).
- `ecs::Light` intensities are relative (directional default 0.6, point 6); the sun is the first directional light (`LightData[0]`); the starter scene's sun is 0.6 with colour (1, 0.97, 0.92) and its environment the Kloppenheim HDR at intensity 1, visible.
- The scene's `environment` entry is `scene::EnvironmentSettings` (`engine/scene/include/aurore/scene/environment_settings.hpp`): asset, intensity, yaw_degrees, visible.
- M22's measured build (0024 ledger, Debug, one run): 15 blocking jobs in 6 to 7 ms, about 9.5 ms with the first lookup; the CPU half about 54 ms on a full-size HDR.

External sources, read through a web-fetch agent (no file downloaded, no code copied):
- `github.com/sebh/UnrealEngineSkyAtmosphere` (Hillaire 2020's reference): MIT licence. `Application/SkyAtmosphereCommon.cpp` (`SetupEarthAtmosphere`) gives the Earth defaults recorded in ADR-0033 section 1; `Resources/RenderSkyCommon.hlsl` hard-codes the 192 x 108 sky-view parameterization and uses the Cornette-Shanks phase; the transmittance, multiple-scattering and aerial-perspective sizes are runtime settings not read, so ADR-0033's sizes are working values to confirm in T001a.
- `github.com/ebruneton/precomputed_atmospheric_scattering`: BSD-3 licence; not chosen.
- The EGSR 2020 paper PDF could not be fetched (the author's copy exceeded the fetch size, the Eurographics copy answered 403); no timing from it is relied on.

Options offered, the human's answers and the delegated resolution are in ADR-0033 and the 0035 T000 ledger entry. Cost hypotheses (unmeasured, no measurement approved): the per-frame sky-view and aerial-perspective dispatches cost well under a millisecond on the RX 7900 XTX in Release and some milliseconds in Debug; an on-change sky rebuild costs about what an M22 build's GPU half does (under about 10 ms) plus the GPU diffuse projection. The real later scenario that would show them is T004's live run on the sky scene.
