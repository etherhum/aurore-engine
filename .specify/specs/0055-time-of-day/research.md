# Research: M52, M53 and M25 - a nature scene by day, at night and in a storm

2026-12-29, `main` at `9b52a2a4`. One record for the three features of the objective.

## What the engine has

- **Sky:** Hillaire's lookup tables with one light, `LightData[0]`, which is the first directional light ([ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md)). Below the horizon it fades to nothing: no moon, no stars, no time of day.
- **Weather** moves clouds, fog, wind and particles on the clock of Play ([ADR-0055](../../../docs/decisions/ADR-0055-volumetric-clouds.md)). The sun stands still.
- **Light of the sky:** the environment is rebuilt when the sun changes (`same_sky_lighting`), spread over frames and faded under clouds, at once without them. A sun that always moves asks for it in every frame.
- **Exposure:** one `ev100` per scene. The lit shaders, the fog, the clouds and the particles multiply by it before they write, so the histories of the fog and the clouds hold exposed values.
- **Materials:** no glow (`MaterialParams` has no field for it, and no shader names one), and no bloom after the scene pass.
- **Colliders:** `physics::Shape` is a box or a sphere. The terrain has a height field.
- **KI-0034:** a dark scene with fog opens grey, since the fog starts before the light of the sky exists.

## What a forest costs

From [mac-frame-times.md](../../../docs/performance/mac-frame-times.md), M2 Pro, 1920x1080, High:

| View | Time in ms |
| --- | --- |
| `particle_scene`, calm, storm, snow | 17.1, 20.9, 19.0 |
| the same with firs alone | 7.4 |
| a forest of 108 trees | 26 |

The leafy tree has 2.06 million triangles, 1.94 million of them in 30,250 separate leaves. Each leaf pixel is alpha-tested in the main pass and in the shadow maps. Plants are drawn in order of type, not of distance, and there is no depth pass before the scene pass. Which part costs most is not measured.

## Methods

- **Night sky.** [Jensen et al. 2001](https://graphics.ucsd.edu/~henrik/papers/nightsky/) model the moon as a body lit by the sun, and stars by position, magnitude and temperature. Starlight matters as a light source mainly without a moon. The moon's light can go through the same atmosphere as the sun's.
- **Exposure.** [Unreal's automatic exposure](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine) builds a histogram of log luminance with 64 bins and offers limits, speeds and a compensation curve.
- **Foliage.** Secondary sources describe a depth pass with the alpha test, and drawing from near to far, as the usual cures for overdraw ([overview](https://app.cinevva.com/blog/2026-05-11-foliage-overdraw)). Reports about Apple's tile-based GPUs disagree on how much alpha-tested leaves gain. So T002 of 0027 measures before it chooses.

- **Strength of moonlight (0055:T002).** The magnitude of the moon is -12.73 + 0.026 a + 4e-9 a^4 for a phase angle of a degrees (Krisciunas and Schaefer 1991, equation 9; read in the [code of specsim](https://specsim.readthedocs.io/en/latest/_modules/specsim/atmosphere.html), which cites it, since the paper could not be opened). Against the sun's -26.74 a full moon has 2.49e-6 of its light, 0.31 lux above the air, and a half moon a twelfth of that. [Kyba, Mohar and Posch 2017](https://doi.org/10.1093/astrogeo/atx025) give 0.32 lux as the most and 0.05 to 0.1 lux as usual in a temperate summer (read in extracts). The moon's light follows the sun that the scene sets.
- **Stars.** The same scale gives a star of magnitude 0 an illuminance of 2.54e-6 lux. About 8,500 stars are brighter than magnitude 6.5, and their number triples with each magnitude.

- **Shadows under a turning light (0055:T003).** The maps were snapped to a grid through the world's origin. When the light turns, that grid slides past the camera, and each time it passes half a texel the whole map slips by one: up to 1,715 pixels changed in one frame under a sun that hardly moved. Now the grid turns about the map's own centre, by the smallest rotation that follows the light. Pixels that flicker by more than 8 levels, mean per frame of `fog_scene` at rest: 1,787 to 152 in a day of two minutes, 72 to 1 in a day of an hour. The rest is the shadows' own movement. Turning the light in small steps, the other way, would move every edge at once at each step.
- **Light of the sky under a clock (0055:T003).** At dusk the ground went down by 0.8% in every fifth frame and by 0.1% in between. With the fade each frame takes about 0.3% at first, and less as it gets dark, without a step.

## Content

[Poly Haven](https://polyhaven.com/license) models, CC0, 1k glTF. Sizes from its API on 2026-12-29:

| Model | MB | Model | MB |
| --- | --- | --- | --- |
| `rock_face_01` | 3.0 | `tree_stump_01` | 3.9 |
| `rock_face_02` | 3.5 | `dry_branches_medium_01` | 3.3 |
| `boulder_01` | 5.8 | `stone_fire_pit` | 2.5 |
| `namaqualand_boulder_04` | 3.7 | `wooden_lantern_01` | 3.8 |
| `rock_moss_set_01` | 1.9 | `shrub_02` | 2.0 |
| `rock_moss_set_02` | 1.9 | `shrub_04` | 1.9 |
| `dead_tree_trunk_02` | 4.9 | `fir_sapling_medium` (+ alpha image) | 78.1 |

The `.bin` of the tall firs has 74.2 MB, under GitHub's limit of 100 MB for one file; the present small tree has one of 95.1 MB. The firs we have are about 1.3 m high, the new ones up to about 9 m.

## Risks

- **Exposure and histories.** When the exposure changes, the fog and cloud histories hold values of the old one. They must be scaled, or the image pumps.
- **A moving sun** may make the edges of cascaded shadows crawl and the light of the sky step.
- **Handover of sun and moon.** One light slot, one set of cascades: the change must happen when neither gives visible light.
- **Repository size:** about 120 MB more in each clone.
- **60 frames per second** in the storm asks for some 4 ms less than the present forest, in a bigger place.

## On Windows (0055:T006)

2027-01-02, RX 7900 XTX, Windows 11, `msvc-release`, 1920x1080, High, in Play. Median GPU time of a frame in ms over 721 frames (7,201 for the moving day), two runs each, which differ by 0.01 ms at most. A temporary patch logged the times and presented without waiting for the display. Vulkan validation was on and the GPU clock was not fixed.

| `day_scene.json` | Frame | Shadow map of the clouds |
| --- | --- | --- |
| 12:00, clock stopped | 2.34 | 0.03 |
| 17:24, a low sun | 2.58 | 0.15 |
| 22:00, by the moon | 2.37 | 0.04 |
| a whole day of two minutes | 2.56 | 0.03 |

| `fog_scene.json` | Frame | Light of the sky, mean |
| --- | --- | --- |
| no clock | 0.50 | 0 |
| a day of an hour | 0.54 | 0.03 |
| a day of two minutes | 0.65 | 0.18 |

- **The exposure that adapts** takes 0.05 to 0.06 ms in `day_scene`. The slowest frame of the moving day took 3.3 ms.
- **Worst FLIP tile** of the Windows images against the Mac set (limit 0.075): `particles_calm` 0.064, `clouds_noon` 0.061, `spot_beam` 0.051, `grass_low` 0.049, `particles_snow` 0.046, `grass` 0.042, `day_dawn` 0.041, `foliage` and `terrain` 0.039, `particles_rain` 0.037, `spot_edge` 0.034, `day_night` and `fog` 0.033, `clouds_sunset` 0.032.
- **Dawn turns pink** between 5:04 and 5:20, in about a second of a day of two minutes, without a step between frames. The evening has the same hue at the same height of the sun. The human saw it and wants it so.
- The Mac's times are in [mac-frame-times.md](../../../docs/performance/mac-frame-times.md#a-day-outdoors).
