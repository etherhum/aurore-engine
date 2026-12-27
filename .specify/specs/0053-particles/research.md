# Research: 0053 - Particles

Date: 2026-12-27. Code of `533ecd7b` (M36). Code read, nothing measured. Planner slices: none.

## What the engine has

- **Generated instances.** `GrassFeature` fills a buffer in a compute pass and draws it with one indirect call (ADR-0037). It appends blades in the order in which threads finish, one cause of KI-0029.
- **One module per feature** with `prepare` and `add_passes` (ADR-0044). `FrameInput::time_seconds` is the clock, with fixed steps in scenarios.
- **Weather.** A state sets clouds, fog and wind (ADR-0055). `weather_at` blends numbers, so an amount of rain blends as they do.
- **Light.** `frame_block.slang` gives any pass the sun, the cascades, the clouds' shadows, the light clusters, the sky's light and the fog volume.
- **Wind and character.** One wind for the scene. `GrassPusher` already follows the character's feet.
- **Trees.** The scene stores each tree with its plant type, size and place.

## What is missing

- **Blending.** The scene pass has an entity-id target, and a pipeline with one cannot blend (`blend_mode_error`). The post pass applies fog by the depth of the surface behind, which is wrong for what floats in front. Particles need their own image.
- **`BlendMode::StraightAlpha` is enough.** Over an image cleared to 0 it leaves premultiplied light and coverage. The RHI does not change.
- **No view from above.** Nothing tells whether a roof or a crown covers a place.
- **No wet surface** in `lit_common.slang` or the terrain shader.
- **Scene version 7** has no entry for particles.

## External findings

- **Rockstar.** Two articles on Red Dead Redemption 2 were read ([frame study](https://imgeself.github.io/posts/2020-06-19-graphics-study-rdr2), [summary of Bauer's talk](https://dtf.ru/id17412/62607-kak-v-red-dead-redemption-2-ustroeny-vizualnye-effekty)). Neither says how rain, snow, dust or leaves are made. The second says that rain fog forms under clouds. No decision here can claim to be Rockstar's way.
- **Sucker Punch, Ghost of Tsushima** ([studio article](https://blog.playstation.com/2021/01/12/how-stunning-visual-effects-bring-ghost-of-tsushima-to-life/), [summary of the 2021 talk](https://gamedeveloper.com/design/using-vorticles-to-simulate-wind-in-i-ghost-of-tsushima-i-), read):
  - tens of thousands of leaves on screen;
  - one system that follows the camera replaced hundreds of emitters placed in trees;
  - one wind for all effects, with noise for turbulence;
  - leaves are small models that turn when they touch the ground, whose height they read from the terrain;
  - in duels leaves use the data with which characters push the grass.
  - Neither article gives times, or says how the particles are lit.
- **Lagarde, Remember Me** ([rain](https://seblagarde.wordpress.com/2012/12/27/water-drop-2a-dynamic-rain-and-its-effects/), [wet surfaces](https://seblagarde.wordpress.com/2013/01/03/water-drop-2b-dynamic-rain-and-its-effects/), read):
  - drops of 0.5 to 10 mm fall at 3 to 9 m/s;
  - a depth map from above, 256² over 20 m, stops the rain under cover and places the splashes;
  - a wet surface has a darker diffuse colour (down to 0.3) and a higher gloss (up to 2.5 times);
  - all of it takes 2.8 ms on a PlayStation 3 at 720p. Drops as particles were rejected there because their cost grows with the rain.
- **AMD** ([Thomas 2014](https://www.slideshare.net/slideshow/holy-smoke-faster-particle-rendering-using-direct-compute-by-gareth-thomas/35656271), slides read):
  - collisions against the depth image are cheap, but particles off screen or behind an object do not collide well;
  - large particles that overlap are what costs: 35,000 take 5.2 ms on an R9 290X, and 27.3 ms inside smoke, 6.2 ms with a tiled method.
- **Not read:** Tatarchuk 2006 (the PDF gave no text to the tool).

## What follows

- **Small particles near the camera** cost little. Smoke and fire are large, overlap and need sorting: another renderer, not a setting of this one.
- **Fixed places in the buffer.** Each particle keeps its slot and renews itself. No list to append to, so the same clock gives the same image.
- **A map from above** serves rain, snow, splashes, wet ground and leaves. Unlike the depth image it also covers what the camera does not see.

## Risks

- **Time.** The forest under clouds already takes 10.5 ms at 1920x1080 on the M2 Pro. The map from above draws the plants once more, but only when it moves.
- **Flicker.** Thin streaks and specks are smaller than a pixel, and there is no temporal anti-aliasing. They keep a width of at least one pixel and fade instead.
- **Every lit pixel reads the wetness.** Without rain a flag skips it.
- **Two hosts.** Particles that carry a state can drift apart in floating point. The FLIP limit of ADR-0052 decides.

## On Windows (T010)

2026-12-27, RX 7900 XTX, Windows 11, `msvc-release`, 1920x1080, `particle_scene.json` among the trees. Median GPU time of a frame in ms over 351 frames, with and without all particles and the wet ground.
The rows at High have two runs, which differ by 0.02 ms at most. A temporary patch logged the times and presented without waiting for the display. The GPU clock was not fixed.

| Weather, quality | With | Without |
| --- | --- | --- |
| Few clouds, High | 3.07 | 3.09 |
| Stormy, High | 3.58 | 3.39 |
| Snow, High | 3.32 | 3.32 |
| Stormy, Low | 1.70 | 1.52 |
| Stormy, Medium | 2.88 | 2.61 |
| Stormy, Ultra | 6.21 | 5.90 |

- `foliage` and `terrain`, which have no particles, take 1.23 and 0.68 ms. M36 recorded 1.22 and 0.67 ms.
- The Mac's times are in [mac-frame-times.md](../../../docs/performance/mac-frame-times.md#particles).
- Worst FLIP tile of the Windows images against the Mac set (limit 0.075): `particles_calm` 0.064, `particles_snow` 0.042, `particles_rain` 0.033.
- **Dry and wet surfaces have a call each** in `lit_common.slang`. With one for both, the AMD driver rounded one pixel of `noon` differently, by one level. The Mac has not drawn its cases with this change yet.
