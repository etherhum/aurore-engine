# ADR-0058: Spotlights

Status: ACCEPTED (2026-12-28)

- **Research:** [0025 research](../../.specify/specs/0025-spotlights/research.md).
- **Decision batch:** [0025 spec](../../.specify/specs/0025-spotlights/spec.md#decisions), D1 to D6, answered by the human on 2026-12-28 and recorded there verbatim.
- **Amends:** [ADR-0032](ADR-0032-nature-atmosphere-priority.md) (M23 before M25), [ADR-0016](ADR-0016-scene-authoring-priority.md) (its "unshadowed first" and the approval of the light's GPU layout, item 7), [ADR-0020](ADR-0020-editor-lit-scene-rendering.md) section 5 (a third light type), [ADR-0034](ADR-0034-volumetric-fog-hdr-post.md) (spots in the fog, a strength per light), [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene version).

## Context

The engine has a sun with shadows and point lights without. M23 was drafted on 2026-12-01 and deferred twice. Since then came physical units, fog lit by the clusters, generated GPU layouts, a second backend and field tables in the editor.

## Problem

How does a cone light enter the light list, the clusters, the fog, the particles, the shadows, the editor and the scene file without a second path beside the point lights?

## Options

- **Shadows:** up to four spots at a time, or none in this milestone.
- **Edge:** an outer and an inner angle, or one angle and a softness.
- **Intensity:** candela, or lumens spread over the cone.
- **Editing in the view:** an outline, or an outline with handles.
- **Fog:** a strength for each light, or none.
- **Storage:** scene version 10, or a new type in version 9.

## Decision

1. **A third type of the one `Light` component.** It shines along the entity's -Z axis. It has an outer and an inner angle, both of the whole cone, and candela as its unit.
2. **One light record of 64 bytes** for all types, in the one list of 64 lights that the clusters index.
3. **One falloff** in one shader file for surfaces, fog and particles, with a C++ twin: the windowed inverse square of the point lights, times the angular falloff of glTF.
4. **Culling** tests the range, then the cone against the bounding sphere of the cluster. It may keep a cluster too many, never one too few.
5. **A strength in the fog** for spot and point lights, 1 by default. It changes the beam and not the surfaces.
6. **Up to four shadow maps** for the nearest visible spots that ask for one, drawn as the map from above is and only when something changes. The others light without a shadow, and the editor says so.
7. **The editor** draws the cone of the selected light. Its values are edited in the Inspector.
8. **Scene version 10.** Present scenes keep their values.
9. **Order:** M23 comes before M25.

## Consequences

- Every reader of the clusters gets spots from one function, and a later light type has one place to go.
- The light list grows by 1 KiB, and the shadow maps take 16 MiB at High.
- A fifth spot has no shadow, so its beam goes through walls.
- A fast light leaves a trail in the fog, as point lights do today.
- An older build refuses a version 10 scene.

## Rejected alternatives

- A separate `SpotLight` component: a second path through feed, history, markers and file for two more numbers.
- A separate GPU list for spots: two loops in each of three shaders.
- The sphere of the range alone for culling: a narrow cone would fill the clusters of its whole range and use up their 32 places.

## Future reconsideration criteria

- A scene needs more than four shadowed spots, or shadows of point lights: then one atlas for all of them.
- Light textures or IES profiles become a goal.
- The 32 lights of a cluster or the 63 of a frame are reached in a real scene.
