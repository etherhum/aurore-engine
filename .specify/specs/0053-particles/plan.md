# Plan: 0053 - Particles

Status: APPROVED (2026-12-27) — [decision batch](spec.md#decisions), [ADR-0056](../../../docs/decisions/ADR-0056-particles.md)

## Design

- **Settings.** `world::ParticleSettings` holds amounts from 0 to 1 for dust, pollen, leaves, rain and snow, and the leaves' colours. It is part of the scene and of each weather state. The migration sets every amount to 0. New scenes with the ready weather have rain in "Stormy" and a sixth state, "Snow".
- **State.** One buffer per kind with a fixed number of slots, from the quality level. A particle that ends, or that the camera leaves behind, starts again in its own slot from a hash of the slot and its count of lives. An amount decides how many slots are in use.
  On a load, a cut, Play and Stop all slots start spread over the volume, so rain never begins as a front.
- **Volume.** A box around the camera that wraps: 12 m for dust and 16 m for pollen, which are too small to see farther away, 22 m for rain, 60 m for leaves. These and the counts are working values that T009 sets.
- **Movement.** The wind and gusts of `wind.slang`, curl noise for turbulence, gravity and drag by kind. Steps of the clock are limited, so that a pause causes no jump.
- **Map from above.** A depth image straight down around the camera, snapped to its texels, with terrain, objects and plants. It is drawn again only when the camera has moved by a step or the scene changed. The culling of the plants gets one more view.
- **Drawing of dust, rain and snow.** After the clouds, into an image of their own at full size, with the scene's depth for a soft edge. The compute pass that moves them also computes their light and the fog in front of them, once per particle. The post pass puts the image over the scene before ACES.
  No sorting: they are small and nearly the same colour.
- **Drawing of leaves.** Opaque curved cards with the light of the other surfaces, in a pass right after the scene pass that keeps its colour and depth. It has no entity ids, so picking sees what is behind a leaf. Their outline and veins are computed, so no asset is needed. The CPU gives the shader the crowns near the camera.
- **Landing of leaves.** The map from above holds the crowns that leaves fall from. A scene with leaves therefore has a second image of the same view without the plants, drawn with the first.
- **Wet surfaces.** One value for the scene that follows the rain slowly and dries more slowly, times the openness from the map above. The lit shaders darken the diffuse colour and lower the roughness by it. Without rain a flag skips the read.
- **Editor.** A section "Particles" from a field table, the same fields in a weather state, and commands to set them.
- **Quality.** Slots per kind and the size of the map, from Low to Ultra.

## Order

1. T001 prepares the data. T002 draws dust and pollen: from here the result is visible.
2. T003 adds the map from above. T004 to T006 bring rain, wet surfaces and snow.
3. T007 and T008 bring the leaves. T009 sets the look with the human. T010 checks Windows. T011 converges.

## Risks

Those of [research.md](research.md#risks).

## Validation

- **M.** One `macos-debug` build, the affected tests once and the changed path once. CI proves the rest.
- **MG.** `aurore golden compare` on the M2 Pro. The twelve present cases change no pixel beyond KI-0029.
- **U.** One short editor session on a copy of the Sandbox ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **G.** All cases and U on Windows.
- **P.** State checks.

## Human demo

A Release editor on the particle scene, a small forest with a shelter. In calm weather dust shines between the trees and leaves fall. In Play a storm comes: rain leans in the wind, the ground turns dark and shiny, and under the shelter it stays dry. Then snow falls. Walking through leaves lifts them.

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/particle_scene.json
```
