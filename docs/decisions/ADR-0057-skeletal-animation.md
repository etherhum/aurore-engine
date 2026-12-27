# ADR-0057: Skeletal animation

Status: ACCEPTED (2026-12-28)

- **Research:** [0054 research](../../.specify/specs/0054-skeletal-animation/research.md).
- **Decision batch:** [0054 spec](../../.specify/specs/0054-skeletal-animation/spec.md#decisions), D1 to D7, answered by the human on 2026-12-28 and recorded there verbatim.
- **Amends:** [ADR-0032](ADR-0032-nature-atmosphere-priority.md) (Phase 14 before M25 and M23), [ADR-0019](ADR-0019-project-assets-static-import.md) section 3 (skins and animations are read, bones are not entities), [ADR-0028](ADR-0028-character-controller.md) sections 4 and 5 (two speeds and an acceleration), [ADR-0027](ADR-0027-input-actions.md) (the action `run`), [ADR-0031](ADR-0031-character-body-facing.md) section 1 (the body in two scenes), [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene version).

## Context

Since M31 the character is three grey boxes that glide. The importer refuses every file with a skin, so no humanoid could replace them.

## Problem

How does the engine import, move, save and draw a skinned character that follows the character controller, without a special case in each pass of the renderer?

## Options

- **Code:** our own small module, or ozz-animation.
- **Bones:** inside the asset, or one entity each.
- **Skinning:** once per frame in a compute pass, or in the vertex stage of every pass.
- **Movement:** a speed that is reached with an acceleration, or at once.
- **Storage:** scene version 9, or optional keys in version 8.

## Decision

1. **A module `engine/animation`** on `core` holds skeletons, clips, sampling, blending, bounds and the rules of locomotion. It knows no entity, file or GPU. There is no new dependency.
2. **The model stays one asset.** Skeleton and clips are part of the imported file, beside the mesh. Clips are named, and come from the file of the model.
3. **An `Animator` component** names the clips for idle, walk, run, jump, fall and land. Bones are not entities.
4. **Skinning is one compute pass** before all others. It writes the moved vertices in the layout of the static streams, so every pass draws them unchanged. Only frames with a skinned mesh have it. Four joints per vertex, linear blending.
5. **Bounds follow the pose:** the box around the moved boxes of the joints. The map from above counts the pose as content, at most ten times per second when nothing else changes.
6. **The controller has two speeds and an acceleration.** The action `run` is held to run.
7. **The picture follows the body.** Walk and run share a phase that advances with the distance walked, by the speed measured in each clip. The state advances with the simulation's ticks and is never saved.
8. **Scene version 9.** The migration keeps the movement of present scenes: both speeds are the old one, reached at once.
9. **Order:** M51 comes before M25 and M23, which stay deferred.

## Consequences

- Every present and later pass draws characters without knowing it. Each skinned entity costs 48 bytes per vertex of GPU memory.
- An object cannot be attached to a hand yet.
- Two models cannot share clips, even with equal skeletons.
- Many characters would need one dispatch for several of them.
- An older build refuses a version 9 scene.

## Rejected alternatives

- ozz-animation: good, but it has no vcpkg port and brings its own file formats for a need of a few hundred lines.
- One entity per bone: 53 entities per character in the hierarchy, the scene file and the undo history.
- Skinning in the vertex stage: a second version of each mesh shader, and the same work again in each cascade.
- A speed typed by hand for each clip: easy to get wrong, and the feet then slide.

## Future reconsideration criteria

- Inverse kinematics, root motion, an animation graph or shared clips become a goal.
- A scene needs more than some twenty characters.
- Temporal anti-aliasing arrives: it needs the positions of the frame before.
