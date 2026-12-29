# Plan: 0027 - The nature reference scene

Status: APPROVED (2026-12-29) — [decisions](../0055-time-of-day/spec.md#decisions), [ADR-0061](../../../docs/decisions/ADR-0061-nature-reference-scene.md)

## Design

- **Collider.** `physics::Shape` gains a third kind, the mesh. The component stores only that kind, since the mesh is the entity's own. The physics backend gets triangles and a scale and builds Jolt's mesh shape. Only static bodies may have it; another body with it is refused with its cause.
- **Cheaper plants.** T002 measures first where the time goes: leaves in the main pass, in the cascades, or vertices. Candidates are near-to-far order, a depth pass with the alpha test, coarser versions of leaves in the far cascades, and less light work per leaf. Only what the measurement supports is built.
- **Terrain.** One terrain of about 500 m, made by the generator and shaped by the test that writes the scene: valley, path, clearing, viewpoint, hollow.
- **Plants.** Tall firs make the forest, with some leafy trees near the camp. Plants keep off the path and the clearing.
- **Rocks and trunks** are placed by hand along the path as entities with a collider of their own shape.
- **Light.** The sun and moon of 0055, four lanterns and a fire of 0056. Lanterns are spots or points; at most four spots cast shadows.
- **Clock and weather.** A day of some ten minutes, and a weather sequence with one storm. Both are working values.
- **Generator.** `tests/test_nature_scene.cpp` rebuilds the scene byte for byte, as for the others.

Working values that T005 sets: the numbers of trees, distances, times, colours.

## Files

| Part | Where |
| --- | --- |
| Mesh collider | `engine/physics/types`, `engine/physics`, `engine/physics/jolt`, `engine/simulation`, `engine/scene_io`, `editor/physics_authoring.*`, `editor/collider_outline.*` |
| Plants | `engine/scene_renderer/src/vegetation_logic.cpp`, `vegetation_feature.*`, `scene_opaque_feature.*`, `shaders/vegetation_cull.comp.slang` |
| Models | `projects/Sandbox/Assets/Props`, `projects/Sandbox/Assets/Vegetation` |
| Scene | `projects/Sandbox/Assets/Scenes/nature_scene.json`, `tests/test_nature_scene.cpp` (new), `tests/golden/suite.json` |

## Validation

M, MG, U, G and P are those of [0055](../0055-time-of-day/plan.md#validation).

## Human demo

A Release editor on the nature scene. Press Play and follow the path: through the firs, over a boulder, past the camp and up to the viewpoint, while the sun goes down, the lanterns take over and a storm crosses the valley. Stop, move a boulder, save, close the editor and open the scene again: everything is where it was.

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/nature_scene.json
```
