# Plan: 0056 - Glow and fire

Status: APPROVED (2026-12-29) — [decisions](../0055-time-of-day/spec.md#decisions), [ADR-0060](../../../docs/decisions/ADR-0060-glow-and-fire.md)

## Design

- **Material.** `MaterialParams` gains a glow colour, a strength in cd/m² and a texture index. The lit shader adds it after the light, times the exposure and before fog. The shaders of terrain and grass have no glow.
- **Halo.** A chain of smaller images, made and added up again after the scene pass, before tone mapping. The first step limits single bright pixels so that they do not flicker. No threshold: the strength mixes the halo in. Strength 0 adds no pass.
- **Fire.** `world::Fire`: height, radius, brightness, amount of embers and smoke, and how far rain lowers it. Flames are drawn as a few camera-facing sheets with moving noise, and embers and smoke are two more kinds of the present particles.
- **Flicker.** A function of the clock and the entity's id scales the light on the same entity. The authored value does not change.
- **Order.** Flames join the particles' image, so fog, haze and clouds treat them as they treat rain.
- **Content.** `camp_scene.json`: a small clearing at night with a fire pit, lanterns and the character. The models `stone_fire_pit` and `wooden_lantern_01` are the first of the approved downloads (0055 D5).

Working values that T004 sets: sizes, colours, speeds, the strength of halo and flicker.

## Files

| Part | Where |
| --- | --- |
| Material format 2 | `shaders/layouts/material.slang`, `engine/materials`, `engine/assets` (`material_asset.*`), `editor/material_authoring.*` |
| Glow | `shaders/lit_common.slang`, `shaders/textured_mesh.frag.slang` |
| Halo | `engine/scene_renderer/src/features/bloom_feature.*` (new), `shaders/post_process.frag.slang` |
| Fire | `engine/world` (`components.hpp`, `fields.cpp`), `engine/scene_io`, `particle_feature.*`, `shaders/particles.comp.slang`, `shaders/fire.*` (new) |

## Validation

M, MG, U, G and P are those of [0055](../0055-time-of-day/plan.md#validation).

## Human demo

A Release editor on the camp scene. Press Play and walk around the fire: flames bend with the wind, sparks rise, and light flickers on the stones and the character. Stop, select a lantern's glass and raise its glow: the halo grows. Turn the weather to Stormy: the fire burns lower.

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/camp_scene.json
```
