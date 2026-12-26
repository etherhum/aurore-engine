# Research: 0052 - Volumetric clouds

Date: 2026-12-26. Revision `03169cc8`. Code read, nothing measured. Planner slices: none.

## What the engine has

- **Sky.** `AtmosphereFeature` writes a sky view each frame and a haze volume to 32 km (ADR-0033). The sun's transmittance is known on the CPU and in a lookup.
- **Fog.** `FogFeature` fills a volume each frame, lit by the sun through one shadow sample, and blends it with the last frame (ADR-0034). It is the model for a module with history.
- **Order of a frame.** Shadows, light culling, fog, opaque scene with the sky behind it, then `post_process.frag.slang`: fog, haze, exposure and ACES. Colour is pre-exposed RGBA16F and depth is reverse-Z, so clouds can be hidden by terrain and drawn before the fog.
- **Sky light.** `SkyEnvironmentFeature` rebuilds the light of the sky when the sun or the medium changes, in 5 steps over 5 frames, into a second copy that is swapped in. Clouds that move would need it repeatedly.
- **Wind.** One wind for the scene (`WindSettings`), already used by plants and fog.
- **Fields.** `world/fields.hpp` describes a setting once and the Inspector draws it (ADR-0054).

## What is missing

- **No repeating sampler.** `StaticSampler` has `LinearClamp` and `ShadowCompare`. Tiling 3D noise needs one that repeats.
- **3D images are RGBA16F only** (`sampled_image_desc_error`), 8 bytes per texel. A 128x128x128 noise takes 16 MiB, or 8 MiB with 8 bits per channel.
- **Scene format 6** has no `clouds` entry. Readers ignore keys they do not know, so an older build would drop the clouds on save.

## Time available on the M2 Pro

From [mac-frame-times.md](../../../docs/performance/mac-frame-times.md), High, 2462x1184, goal 8.33 ms:

| Scene | Now | Left for clouds |
| --- | --- | --- |
| noon | 1.15 | 7.2 |
| terrain | 4.94 | 3.4 |
| grass | 5.83 | 2.5 |
| foliage | 7.53 | 0.8 |

## External findings

- **Rockstar, Red Dead Redemption 2** ([Bauer 2019](https://advances.realtimerendering.com/s2019/index.htm), slides and notes read): the reference chosen by the human (D1). One system draws clouds and fog, with one model of light:
  - **Placement:** a 512² map seen from above, over 32x32 km, holds the density of two cloud layers. It is made from masks, noise, weather and time of day.
  - **Shape:** a small table gives the profile over the height for each kind of cloud. Weather changes blend two tables. 3D Perlin-Worley noise, moved by the wind and a 2D displacement, carves the detail.
  - **Near and far:** a volume of 160x88x64 before the camera, up to 160 m, holds clouds and fog. A ray march starts where it ends, up to the scene's depth, with steps that are halved at the edge of a cloud.
  - **March:** half resolution, 1 ray in 4 per frame. The others come from the last frame, limited to their 3x3 neighbours without those at another depth. Rays are placed so that near and far depths are both covered.
  - **Light:** two octaves of the Henyey-Greenstein phase for multiple scattering (g 0.8 for clouds), a floor for light scattered back, and one density sample towards the sun on top of the shadow map.
  - **Shadows:** a 768² map with 6 blurred levels stores the depth weighted by transmittance (an exponential shadow map). It serves the ground, the volume and the march.
  - **Haze:** applied once, at the weighted depth of the ray.
  - **Thin high clouds:** one flat texture at 8 km, with the same light.
  - **Sky light:** probes and a small cube around the camera, from a simpler march without detail noise.
  - **Not repeated here:** no history on the scattered light, because moving lights left trails (our fog has one, ADR-0034).
  - **Time on a PlayStation 4:** 1.31 ms for the march, 0.23 for its history, 0.16 for the shadow map, 2.6 in all.
- **Guerrilla, Horizon Zero Dawn** ([Schneider and Vos 2015](https://www.advances.realtimerendering.com/s2015/The%20Real-time%20Volumetric%20Cloudscapes%20of%20Horizon%20-%20Zero%20Dawn%20-%20ARTR.pdf), read):
  - clouds from 1,500 to 4,000 m, drawn in a radius of 35 km;
  - a 128³ noise with four channels (Perlin-Worley and Worley), a 32³ one with three for detail, and a map of coverage, rain and type;
  - 64 steps overhead and 128 at the horizon, long steps in empty air, 6 samples towards the sun;
  - 20 ms at first. Updating 1 pixel in 16 per frame and reusing the last frame made it 10 times faster or more. The target was about 2 ms on a PlayStation 4.
- **Studio Gobo** ([Toft and others 2016](https://arxiv.org/pdf/1609.05344.pdf), read): exact integration over a step keeps brightness independent of the step length. On a GTX 1080 at 1080p, 8 jittered steps take 7.5 ms at half resolution and 2.4 ms at quarter resolution.
- **Unreal** ([component](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-cloud-component-in-unreal-engine), [properties](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-cloud-component-properties-in-unreal-engine), read):
  - the default mode traces at quarter resolution, rebuilds at half and enlarges to full; it handles clouds crossed by opaque surfaces;
  - a shadow map around the camera (base size 512) puts cloud shadows on the world and in the light shafts;
  - the sky light captures the clouds in slices over 9 frames;
  - one extra octave of multiple scattering is advised for games.
- **Guerrilla, Nubis Cubed** ([page](https://www.guerrilla-games.com/read/nubis-cubed), summary only): clouds as voxels to fly through, modelled from fluid simulations, with compressed distance fields. Third-party notes give a grid of 512x512x64.
- **Not read:** the slides of [Frostbite 2016](https://www.ea.com/news/physically-based-sky-atmosphere-and-cloud-rendering), Nubis Evolved and Nubis Cubed, which were too large for the tool. No decision rests on them alone.

## Risks

- **Trails** where the camera turns fast or a mountain uncovers cloud. The history needs the clouds' depth, and a rule to reject what no longer fits.
- **Cost of shadows and light.** Both read the noise again. Each has its own size and rate in the quality level.
- **Two hosts.** Noise from integer hashes gives the same clouds; small float differences stay under the FLIP limit of ADR-0052.
- **Metal has no second queue** (deferred in M48), so clouds run in line with the rest on the Mac.
- **No temporal anti-aliasing.** RDR2 leaves noise for it to remove. Our enlargement must give a clean image by itself.
- **Weather that changes breaks two present rules:**
  - `fog_history_usable` drops the fog's history when a setting differs, so in a transition it would be dropped every frame;
  - `fog_noise_offset` is the wind times the whole time, so a change of wind would make the fog jump. The drift must add up frame by frame.

## On Windows (T011)

2026-12-27, RX 7900 XTX, Windows 11, `msvc-release`, 1920x1080. Median GPU time of a frame in ms over 351 frames, two runs, which differ by 0.01 ms at most. A temporary patch logged the times and presented without waiting for the display.
The clouds' own passes are the means of the march, history, shadow map with its blur and sky cube. The GPU clock was not fixed.

| View, at High | Frame | Clouds' own passes |
| --- | --- | --- |
| terrain, no weather | 0.67 | 0 |
| cloud scene: Clear, Few clouds | 0.59, 0.73 | 0.10, 0.25 |
| cloud scene: Scattered, Overcast, Stormy | 1.03, 0.97, 1.05 | 0.34, 0.26, 0.35 |
| cloud scene, beside a cloud | 0.88 | 0.40 |
| forest, no weather | 1.22 | 0 |
| forest: Few clouds, Scattered, Stormy | 1.43, 1.74, 1.73 | 0.23, 0.32, 0.31 |

Scattered takes 0.50, 0.69, 1.03 and 1.62 ms from Low to Ultra. The Mac's times are in [mac-frame-times.md](../../../docs/performance/mac-frame-times.md#under-clouds); the views may differ slightly, so compare the size, not the digits.

Worst FLIP tile of the Windows images against the Mac set (limit 0.075): `clouds_noon` 0.061, `clouds_sunset` 0.030, `clouds_inside` 0.028.
