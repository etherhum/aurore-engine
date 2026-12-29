# Research: 0027 - The nature reference scene

The [research of 0055](../0055-time-of-day/research.md) covers the whole objective: [the cost of a forest](../0055-time-of-day/research.md#what-a-forest-costs), [the models](../0055-time-of-day/research.md#content) and the risks. For this feature:

- **Colliders.** `physics::Shape` (`engine/physics/types/include/aurore/physics/types.hpp`) is a box or a sphere. The Jolt backend also builds compounds, a height field for the terrain and a capsule for the character.
- **The shape comes from the mesh** that the renderer draws, so what the feet touch is what the eye sees. The largest approved rock, `boulder_01`, has about 124,000 polygons by Poly Haven's count.
- **Not measured yet:** the memory and load time of such a collider (T001), and which part of a forest frame costs most (T002).
