# ADR-0061: The nature reference scene and colliders of a model's shape

Status: ACCEPTED (2026-12-29)

- **Research:** [0055 research](../../.specify/specs/0055-time-of-day/research.md).
- **Decision batch:** [0055 spec](../../.specify/specs/0055-time-of-day/spec.md#decisions), D3 and D5 to D8, answered by the human on 2026-12-29 and recorded there verbatim.
- **Amends:** [ADR-0032](ADR-0032-nature-atmosphere-priority.md) (M25 resumes, after M52 and M53), [ADR-0025](ADR-0025-collision-authoring.md) (a third shape), [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene version 13).

## Context

M25 closes the nature and atmosphere block with one place that uses all of it. The forest of today takes 17 to 21 ms per frame on the M2 Pro, and colliders are boxes and spheres.

## Problem

What is the place, what may it cost, and how does a character walk on rocks?

## Options

- **Place:** a forest valley with a camp, an open highland, or a dense forest.
- **Collision:** the model's own shape, or boxes and spheres.
- **Speed at 1080p and High on the M2 Pro:** 60 frames per second with the storm, 120, or no goal.
- **Content:** 14 CC0 models of about 120 MB, 13 of about 42 MB, or none.
- **Water:** later, or a still lake now.

## Decision

1. **A forest valley with a camp** and a viewpoint, about 500 m wide, with a dry hollow for a later lake.
2. **A collider can take the shape of the entity's own mesh**, for static bodies only.
3. **At most 16.7 ms of GPU time** everywhere on the path at 1920x1080 and High, storm included. Leafy trees get cheaper first, guided by a measurement.
4. **The 14 listed Poly Haven models** join the public repository as plain files, as the present ones did.
5. **Water is its own milestone**, without a date.
6. **Scene version 13** holds the new shape.

## Consequences

- Each clone grows by about 120 MB.
- A detailed model gives a detailed collider; the cost shows in memory and load time and is recorded.
- Things that move keep boxes and spheres.

## Rejected alternatives

- A convex hull per rock: closes the hollows that a cliff or a root has.
- A simplified mesh as the collider: feet would leave the surface that is drawn.

## Future reconsideration criteria

- Loading or memory of mesh colliders becomes a problem: then simplified ones.
- The scene needs water, streaming or sound.
