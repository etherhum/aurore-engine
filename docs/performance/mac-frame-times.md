# Frame times on the Mac

0049:T007, 2026-12-24, revision `aa833f0c`. MacBook Pro M2 Pro (19 GPU cores, 16 GB) on battery, macOS 27.3.1, `macos-release`, validation off, quality High (`grass_low`: Low).

**All nine scenes stay under the 8.33 ms of 120 frames per second at full density.** The three vegetation scenes were 6 to 8 times slower before their plants had simplified versions
([0050:T004](../../.specify/specs/0050-vegetation-lod/tasks.md)): their rows are of 2026-12-26, on AC power, three runs per size. The others are unchanged.
With the plants that both hosts share since 0050:T005 they did not move: 3.31, 5.87 and 7.13 ms at 2462x1184, on battery (0050:T005a).

Median GPU time of a frame in ms, with the lowest and highest run in brackets. 2462x1184 is every pixel of the default viewport.

| Scene | 1920x1080 | 2462x1184 | Shadows, main pass at 2462x1184 | 120 fps |
| --- | --- | --- | --- | --- |
| noon | 0.95 (0.95-0.95) | 1.15 (1.15-1.15) | 0.0, 0.7 | yes |
| sunset | 0.86 (0.85-0.86) | 1.01 (1.01-1.01) | 0.0, 0.6 | yes |
| fog | 2.13 (2.12-2.14) | 2.85 (2.84-2.86) | 0.0, 0.7 | yes |
| clusters | 1.76 (1.75-1.77) | 2.33 (2.31-2.34) | 0.0, 0.3 | yes |
| courtyard | 1.03 (1.03-1.03) | 1.23 (1.23-1.23) | 0.1, 0.8 | yes |
| terrain | 3.62 (3.60-3.63) | 4.94 (4.91-5.14) | 0.0, 2.7 | yes |
| grass_low | 2.95 (2.90-2.98) | 3.31 (3.30-3.31) | 0.6, 1.7 | yes |
| grass | 5.07 (5.05-5.49) | 5.83 (5.82-6.56) | 1.4, 1.8 | yes |
| foliage | 6.34 (6.30-6.39) | 7.53 (7.02-7.60) | 1.2, 3.1 | yes |

- **Before the simplified versions**, `grass_low`, `grass` and `foliage` took 28.0, 47.1 and 43.7 ms at 2462x1184: 17 to 34 ms went to the shadows of the plants.
- **The limits** of a version's error are 2, 1.5, 1 and 0.5 pixels from Low to Ultra, and 1.5 shadow map texels (Ultra: 1). At High, 1 texel costs 0.7 ms more in `foliage`, where one run of three then missed the goal.
- **CPU:** 0.2 to 1.6 ms per frame, never the limit. Recording the indirect draws takes 8 to 12 µs for 53 to 64 draws (34 µs in `grass_low` at full density), so it needs no work.
- **GPU memory:** 406 to 696 MiB at 1080p, 454 to 757 MiB at full density. Measured before the plants had simplified versions, which add to the vegetation scenes.

## Under clouds

0052:T010, 2026-12-26, on AC power: median GPU time in ms of 350 frames at 1920x1080 with display sync off, two runs (they differ by 0.25 ms at most).

| View, at High | Frame | Clouds' own passes |
| --- | --- | --- |
| terrain, no weather | 5.2 | 0 |
| cloud scene: Clear, Few clouds | 4.6, 4.8 | 1.2, 2.0 |
| cloud scene: Scattered, Overcast, Stormy | 6.1, 5.7, 6.3 | 2.2, 1.9, 2.5 |
| cloud scene, beside a cloud | 6.1 | 2.9 |
| forest, no weather | 6.7 | 0 |
| forest: Few clouds, Scattered, Stormy | 8.2, 10.0, 10.5 | 1.5, 2.1, 2.4 |

- **Quality:** Scattered takes 4.6, 4.5, 6.1 and 7.6 ms from Low to Ultra.
- **The forest** also pays 1 ms in its main pass, where each plant reads the clouds' shadow.
- The view of the terrain is not the golden one, so its row does not compare with the table above.

## Wet ground

0053:T005, 2026-12-27, on `macos-release`: median time of the main pass in ms at 1920x1080, with 13 blocks of 120 frames in turn wet and dry in one run.

| View, at High | Dry | Wet |
| --- | --- | --- |
| foliage | 2.59 | 3.04 |
| grass | 1.41 | 1.72 |
| terrain | 2.01 | 2.20 |

## Particles

0053:T009, 2026-12-27, on AC power, `macos-release`: median GPU time of a frame in ms at 1920x1080 in `particle_scene.json`, among the trees, with and without all particles and the wet ground.

| Weather, quality | With | Without |
| --- | --- | --- |
| Few clouds, High | 17.1 | 16.9 |
| Stormy, High | 20.9 | 19.0 |
| Snow, High | 19.0 | 18.5 |
| Stormy, Low | 11.5 | 10.1 |
| Stormy, Medium | 16.3 | 14.4 |
| Stormy, Ultra | 32.4 | 27.7 |

- **The storm at High:** wet ground 1.4, leaves 0.5, rain 0.2. The maps from above take 0.4 when they are drawn, which is not every frame.
- **The scene misses the 8.33 ms goal without any particle.** Its leafy trees cost the time: with firs alone a frame takes 7.4 ms, and a forest of 108 trees took 26 ms.
- Taken from the passes' GPU timers over 240 to 300 frames of a scenario, one run each. The `foliage` view gives 6.7 ms this way, near the 6.3 ms of the first table.

## The animated character

0054:T008, 2026-12-28, while charging, `macos-release`: median GPU time of a frame in ms at 1920x1080, High, in Play, with the mannequin and without its two meshes.
Two runs of 300 frames each.

| Scene | With | Without |
| --- | --- | --- |
| `particle_scene.json`, at rest | 15.9, 16.0 | 15.6, 15.7 |
| `particle_scene.json`, walking and running | 16.4, 16.6 | 15.9, 15.9 |
| `character_course.json`, walking and running | 3.1, 3.1 | 2.8, 2.9 |

- **The character** takes 0.2 to 0.3 ms at rest in the forest and 0.5 to 0.7 ms when it moves. Its compute pass takes 0.06 ms at most.
- **The map from above** is most of it in the forest: 0.38 ms in each frame in which the character moves, and ten times per second at rest. The boxes before it moved the map too.
- **CPU and wait** of a frame grow by 0.1 ms on the course.

## Method

A temporary patch logged the CPU and GPU times of each frame and drew into a texture instead of the window, so that nothing waited for the display.
The GPU then stayed at its top clock, 1398 MHz, in every run (read from IOReport). Each run is a fresh hidden editor that replays a case of
[suite.json](../../tests/golden/suite.json); after a warm-up of about 1.8 s it measures 58 to 1886 frames. Series A has three runs per case, series B one or two:
their medians differ by at most 10%, within the ranges above.

The patch is not in the repository. To see the same passes, open the Renderer tab of a Release editor, which lists their GPU times:

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/vegetation_scene.json
```

## Spots

0025:T006, 2026-12-29, on battery, `macos-release`: median GPU time of a frame in ms at 1920x1080, High, in the yard of `spotlight_scene.json` with its three spots replaced by a grid of spots of 80 degrees, 3.4 m high.
Two runs of 320 frames each, which differ by 0.05 ms at most, with the method below the first table.

| Spots | Without shadows | With shadows | With shadows, the character moving |
| --- | --- | --- | --- |
| 0 | 2.3 | - | - |
| 4 | 2.4 | 2.5 | 2.6 |
| 16 (four have a shadow) | 2.7 | 2.8 | 2.9 |

- **The scene as committed**, three spots with shadows: 2.5 ms at rest and 2.7 ms in Play, where its view is another one.
- **Drawing the maps again** takes 0.01 ms for this character. At rest none is drawn.
- **The fog** is a third of each frame (its injection takes 0.7 to 0.9 ms), more than the light of 16 spots on the surfaces adds.

## A moving sun

0055:T003, 2026-12-30, on battery, `macos-release`: median GPU time in ms per frame of the passes that build the light of the sky ("Sky light" in the Renderer tab), in Play in `fog_scene.json`, two runs that differ by 0.03 ms at most.

| Clock | Light of the sky |
| --- | --- |
| none, or an hour that stands still | 0 |
| a day of an hour | 0.15 |
| a day of two minutes, by day or at night | 0.6 |

- **Why it varies:** the light is built again when the sun has turned by 0.1 degrees, a fifth of it in each frame, and fades in every frame. In a day of two minutes one build follows the other.
- **Under clouds** it is built all the time anyway. There a day of two minutes adds about half as much again, and a day of an hour nothing.
- **Method:** the GPU lowers its clock under the light load of 1920x1080, where the same passes read 1.0 ms. So the scene was drawn at 4096x4096, with display sync off, by a temporary patch that logged the averages of the tab. The light of the sky does not depend on the size.

## An exposure that adapts

0055:T004, 2026-12-30, on AC power, `macos-release`: median GPU time in ms per frame of the three passes that measure the image and set its exposure, in Play, two runs that differ by 0.01 ms at most. A fixed exposure has none of them.

| Scene | 4096x4096 | 1920x1080 |
| --- | --- | --- |
| `fog_scene.json` | 1.5 | 0.2 |
| `cloud_scene.json` | 1.1 | not measured |

- **Nearly all of it** is the histogram, which reads one pixel in sixteen and so follows the size of the image.
- **Method** as for the moving sun. The value at 1920x1080 comes from one run, with the GPU at a lower clock.

## A day outdoors

0055:T005, 2026-12-30, on battery, `macos-release`: median GPU time of a frame in ms at 1920x1080, High, in Play in `day_scene.json` with its clock stopped, one run of 720 frames per hour of the day.

| Hour | Frame | Shadow map of the clouds |
| --- | --- | --- |
| 12:00 | 13.7 | 0.2 |
| 17:24, a low sun | 15.1 | 0.9 |
| 22:00, by the moon | 13.9 | 0.3 |

- **The trees cost the most:** the pass that draws the scene takes about 6.3 ms. With 1.6 instead of 0.9 leafy trees per 100 m² the frame took 15.0 to 17.1 ms, so the grove was thinned.
- **A low sun looks far through the clouds.** Their shadow map takes up to 64 steps per layer under a clock, 20 without one. With 20 the shadows of whole clouds came and went from frame to frame at dusk. The difference is 0.6 ms at 17:24 and nothing at noon.
- **Method** as for the moving sun, at 1920x1080.
