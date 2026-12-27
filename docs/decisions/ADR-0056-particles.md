# ADR-0056: Particles

Status: ACCEPTED (2026-12-27)

- **Research:** [0053 research](../../.specify/specs/0053-particles/research.md).
- **Decision batch:** [0053 spec](../../.specify/specs/0053-particles/spec.md#decisions), D1 to D6, answered by the human on 2026-12-27 and recorded there verbatim.
- **Amends:** [ADR-0032](ADR-0032-nature-atmosphere-priority.md) (M37 resumes).
- **Extends:** [ADR-0055](ADR-0055-volumetric-clouds.md) Decision 7 (weather), [ADR-0034](ADR-0034-volumetric-fog-hdr-post.md) section 2 (post pass), [ADR-0037](ADR-0037-vegetation-gpu-driven-foliage.md) (one more culling view), [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene version).

## Context

M32 to M36 gave the scene a sky, fog, terrain, plants, clouds and weather. Nothing floats in its air, and its storm is dry. M37 is the sixth stage of ADR-0032.

## Problem

How does the engine move and draw many small particles that follow the wind and the weather, take the light and fog of the scene, and repeat exactly for a given clock, on both hosts?

## Options

- **Kinds:** dust, pollen and leaves, with rain and snow, with rain only, or alone.
- **Ground:** splashes and wet surfaces, splashes only, or nothing.
- **Leaves:** with a life on the ground and a push from the character, without the push, or only in the air.
- **Cover:** a map from above, the terrain's heights, or the depth image.
- **Effects placed by hand:** later or now.
- **Storage:** scene version 8, an optional key in version 7, or components on entities.

## Decision

1. **One system around the camera, on the GPU.** Dust, pollen, leaves, rain and snow live in boxes that follow the camera. The scene and its weather set their amounts. No emitters are placed by hand.
2. **Fixed slots.** Each particle keeps its slot and renews itself there. No lists and no sorting: the same clock gives the same image.
3. **A map from above** holds the highest surface around the camera: terrain, objects and plants. It stops rain, snow and leaves, places splashes and keeps covered ground dry. It is drawn again only when it moves or the scene changes.
4. **Dust, rain and snow have an image of their own**, drawn after the clouds with soft edges. Each particle takes light, fog and haze at its own distance, and the post pass puts the image over the scene before ACES.
5. **Leaves are opaque surfaces** in the scene pass with the light of the plants. They fall from the crowns near the camera, land, lie, and rise with gusts and the character.
6. **Rain wets surfaces.** One wetness for the scene follows the rain and dries slowly. Under the open sky it darkens the diffuse colour and lowers the roughness.
7. **Scene version 8.** An optional entry `particles` in the scene and in each weather state. The migration from 7 adds nothing, so present scenes stay without particles.
8. **One module.** `ParticleFeature` in `scene_renderer`, settings in `world`, and a `particles` group in the quality profile. The RHI does not change, and there is no new dependency or asset.

## Consequences

- A scene without particles keeps its image and its cost.
- The lit shaders read one more record, and one more image while it is wet.
- Weather states carry one more group of numbers that blend.
- An older build refuses a version 8 scene.
- Smoke and fire still have no home: large particles that overlap need sorting and a cheaper way to draw them.

## Rejected alternatives

- Lists of dead and living particles, as AMD and others use: they serve emitters whose number changes, and their order differs from run to run.
- Collision with the depth image: it knows nothing outside the view, so a turn would show rain under a roof.
- Rain as scrolling layers: cheap, but it cannot stop under a tree or land on what it hits.

## Future reconsideration criteria

- A game needs smoke, fire or sparks: emitters on entities, with sorting.
- Puddles, running water or a cover of snow become a goal.
- Temporal anti-aliasing arrives: streaks may then be thinner than a pixel.
