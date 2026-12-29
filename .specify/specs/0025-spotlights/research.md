# Research: 0025 - Spotlights

2026-12-28, read on `d21db850`. It replaces the notes of 2026-12-01, which Git keeps. Nothing was built or measured for it.

## What changed since the draft of 2026-12-01

| The draft said | Today |
| --- | --- |
| The light record is copied by hand in C++, two shaders and the RHI | One definition, `shaders/layouts/lighting.slang`; the C++ header is generated (ADR-0043) |
| A second backend is not a subject | Vulkan and Metal, with golden cases on both hosts |
| Fog is a non-goal | `fog_inject.comp.slang` already lights the fog with the point lights of each cluster |
| Inspector fields, limits and undo are written per widget | One table, `engine/world/src/fields.cpp`, gives the Inspector, its limits, undo and group edits |
| Intensities are relative | Physical units: lux for the sun, candela for points (ADR-0033) |
| Scene version 1 with optional keys | Version 9 with chained migrations |
| The cluster range is the far plane | It ends at the farthest point light, at least 100 m (ADR-0036) |

## What the engine has

- **Light record:** `LightData` is 48 bytes, of which 12 are free. A direction and a cone need 20, so it grows. 64 bytes hold position, range, colour, intensity, direction, type, two cone terms, a fog share and a shadow index, with nothing left over.
- **Culling:** a sphere against the box of each of 16 x 9 x 24 clusters, at most 32 lights in each and 63 beside the sun. Lights over 32 are dropped without a word. There is no C++ twin of the test.
- **Three readers of the clusters:** the lit shader, the fog and the particles. Each has its own copy of the loop, and two copies of the falloff exist. The particles take every entry as a point light, so a cone would light them as a sphere.
- **Shadows:** only the sun has them. The map from above (`kAboveView`, ADR-0056) shows how one more depth view gets meshes, terrain and plants, and `CoverFeature` how a map is drawn again only when its content changes.
- **Fog volume:** cells of 8 x 8 pixels by 128 slices, blended over time with 5% of the new frame. A light that moves fast leaves a trail for some 20 frames. The two point lights of `fog_scene` have the same trail.
- **Editor:** markers for points and the sun, creation by command, menu and Hierarchy button. `collider_outline` draws line segments in the view, for the selected entity.
- **Old builds:** the version 9 reader refuses the light type `spot`, drops that light with a warning and loses it on the next save.
- **`engine/lighting/src/light_data.cpp`** is empty (TD-0011).

## How others do it

- **glTF** ([KHR_lights_punctual](https://github.com/KhronosGroup/glTF/blob/main/extensions/2.0/Khronos/KHR_lights_punctual/README.md)): the light shines along the local -Z axis, scale is ignored, intensity is in candela and is the brightness inside the inner cone. The falloff between the cones is `saturate(cos * scale + offset)` squared, with both terms computed on the CPU.
- **Filament** ([Spot lights](https://google.github.io/filament/Filament.md.html)) uses the same formula, on top of the windowed inverse square that our point lights have.
- **Angles:** glTF, Filament and [Unity](https://docs.unity3d.com/Packages/com.unity.render-pipelines.universal@15.0/api/UnityEngine.Rendering.Universal.UniversalRenderPipeline.GetLightAttenuationAndSpotDirection.html) have an inner and an outer angle. [Godot](https://docs.godotengine.org/en/3.4/classes/class_spotlight.html) has one angle and the exponent of a curve.
- **Fog:** [Unreal](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-fog-in-unreal-engine) and [Godot](https://docs.godotengine.org/en/stable/tutorials/3d/volumetric_fog.html) give each light a factor for its share in the fog. Unreal says that a point or spot light with shadows costs about three times as much in the fog as one without, and that fast lights leave trails.
- **Culling:** Wronski ([Cull that cone!](https://bartwronski.com/2017/04/13/cull-that-cone/)) tests the cone against the bounding sphere of a cluster: a few instructions, never a false rejection, few false hits. The sphere of the whole range is far too wide for a narrow cone.

## Risks

- **A thin beam in the fog** can be narrower than a cell of 8 pixels when it is far away. It then looks soft or flickers. T003 looks at a cone of 5 degrees at 20 m.
- **Shadows of the plants** need one more culling view for each map. The forest already takes 16 ms on the M2 Pro.
- **A rounding change** in the shared falloff would change golden cases, as in 0053:T010. The point lights must keep their pixels.
- **KI-0018:** a negative Z scale turns a light round. Spots share this rule with the sun and with their marker, so what is drawn and what is lit agree.

## On Windows (T007)

2026-12-29, RX 7900 XTX, Windows 11, `msvc-release`, 1920x1080, High, in the yard of `spotlight_scene.json` with its three spots replaced by a grid of spots of 80 degrees, 3.4 m high.
Median GPU time of a frame in ms over 321 frames, two runs each, which differ by 0.001 ms at most. A temporary patch logged the times and presented without waiting for the display. The GPU clock was not fixed.

| Spots | Without shadows | With shadows | With shadows, in Play with the character moving |
| --- | --- | --- | --- |
| 0 | 0.42 | - | - |
| 4 | 0.43 | 0.46 | 0.47 |
| 16 (four have a shadow) | 0.47 | 0.50 | 0.52 |

- **The scene as committed**, three spots with shadows: 0.45 ms at rest and 0.46 ms in Play. Play has another view, so its column does not compare exactly with the others.
- **Drawing the maps again** takes 0.004 to 0.02 ms for this character. At rest none is drawn.
- The Mac's times are in [mac-frame-times.md](../../../docs/performance/mac-frame-times.md#spots). Its grid and view are not the same to the centimeter.
- **Worst FLIP tile** of the Windows images against the Mac set (limit 0.075): `spot_beam` 0.051, `spot_edge` 0.034, `spot_character` 0.028.
