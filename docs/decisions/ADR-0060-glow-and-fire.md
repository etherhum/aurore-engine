# ADR-0060: Glowing materials, a halo and fire

Status: ACCEPTED (2026-12-29)

- **Research:** [0055 research](../../.specify/specs/0055-time-of-day/research.md).
- **Decision batch:** [0055 spec](../../.specify/specs/0055-time-of-day/spec.md#decisions), D4, answered by the human on 2026-12-29 and recorded there verbatim. The `Fire` component of Decision 3 follows from D4 and was not a question of its own.
- **Amends:** [ADR-0021](ADR-0021-textured-pbr-material-assets.md) (material format 2), [ADR-0056](ADR-0056-particles.md) (flames, embers and smoke), [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene version 12).

## Context

A lamp lights its surroundings and looks dark itself. The camp of the nature scene needs lanterns and a fire.

## Problem

How does a surface give off light, how does it look bright, and where does a fire live in a scene?

## Options

- **Scope:** glowing materials and a fire, glowing materials only, or neither.

## Decision

1. **Glow belongs to the material:** a colour, a strength in cd/m² and a texture, in material format 2. It does not light other surfaces; a light beside it does.
2. **A halo after the scene pass**, without a threshold, with its strength in the scene. Strength 0 has no pass.
3. **A `Fire` component** holds size, brightness, embers and smoke. A light on the same entity flickers with it.
4. **Flames, embers and smoke join the particles**, so fog, clouds and surfaces treat them alike.
5. **Scene version 12** holds the fire and the halo.

## Consequences

- The material record grows, and its generated layouts and tests change with it.
- A fire's light casts no shadow, since point lights have none.
- Older builds refuse version 2 materials and version 12 scenes.

## Rejected alternatives

- A general particle editor with free emitters: a project of its own for one fire.
- A fire as a filmed texture: new content, and it would not follow the wind.

## Future reconsideration criteria

- A second effect of this kind (a waterfall, a torch in the hand) asks for general emitters.
- Surfaces must light their surroundings by themselves: that is global illumination.
