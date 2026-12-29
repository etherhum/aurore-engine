# Plan: 0025 - Spotlights

Status: APPROVED (2026-12-28) — [decision batch](spec.md#decisions), [ADR-0058](../../../docs/decisions/ADR-0058-spotlights.md)

## Design

- **Component.** `Spot` is a third type of `world::Light`, with `outer_angle_degrees`, `inner_angle_degrees` and `fog_strength`. Angles are those of the whole cone. The light shines along the entity's -Z axis, as the sun does, and scale is ignored. The table in `fields.cpp` gives the Inspector, the limits and undo. The inner angle never exceeds the outer one.
- **First values.** White, 30 degrees inside and 45 outside, 10 m, with a shadow, above the ground and pointing down.
- **Scene version 10.** The migration removes stray values that a version 9 reader ignored. `fog_strength` is 1 where a scene has none.
- **Light record.** `LightData` grows from 48 to 64 bytes: a direction, the two cone terms, the fog strength and the index of a shadow map.
- **One law.** `shaders/punctual_light.slang` holds the falloff by distance and by angle for the lit shader, the fog and the particles, with a C++ twin in `engine/lighting`. The falloff by angle is that of glTF. Point lights keep their arithmetic.
- **Culling.** The test of the range stays. A spot also has to pass the test of its cone against the bounding sphere of the cluster. A C++ twin checks both. `cluster_range` counts spots.
- **Fog.** The loop over the cluster's lights takes spots, times their fog strength and their shadow.
- **Shadow maps.** `SpotShadowFeature` draws up to four depth layers through the draw functions that the cascades and the map from above use: meshes, characters, terrain and plants. The grass casts none. The four are the nearest whose cone the camera can see; a light keeps its map until another is clearly nearer. A map is drawn again only when its light or what it sees changes. The side of a map is 512, 1024, 1024 and 2048 texels from Low to Ultra: 16 MiB at High.
- **Filter.** 3 x 3 comparisons on surfaces and one in the fog, as for the sun.
- **Outline.** Line segments for the selected light: the outer cone up to the range and the inner circle, drawn as the collider outline is.
- **Content.** `spotlight_scene.json`: a small yard at night, with thin fog, pillars, a wall, the character and three spots. Every other scene stays as it is.

Angles, first values, map sizes and the choice of the four lights were working values. T006 kept them, and the human accepted the look on 2026-12-29.

## Files

| Part | Where |
| --- | --- |
| Component, fields, scene version 10 | `engine/world`, `engine/scene_io` |
| Light record, falloff, culling | `shaders/layouts/lighting.slang`, `shaders/punctual_light.slang` (new), `shaders/light_culling.comp.slang`, `engine/lighting` |
| Lit surfaces, fog, particles | `shaders/lit_common.slang`, `shaders/fog_inject.comp.slang`, `shaders/particles.comp.slang` |
| Shadow maps | `engine/scene_renderer/src/features/spot_shadow_feature.*` (new), `shaders/frame_block.slang`, `engine/scene_renderer/src/quality.cpp` |
| Editor | `editor/light_feed.*`, `editor/light_marker.*`, `editor/light_outline.*` (new), `editor/menu_bar.*`, `editor/entity_ops.*`, `editor/frame_selection.cpp` |
| Scene and golden cases | `projects/Sandbox/Assets/Scenes/spotlight_scene.json`, `tests/golden/suite.json` |

## Validation

- **M.** One `macos-debug` build, the affected tests once and the changed path once. CI proves the rest.
- **MG.** `aurore golden compare` on the M2 Pro. The nineteen present cases change no pixel beyond KI-0029.
- **U.** One short editor session on a copy of the Sandbox ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **G.** All cases and U on Windows.
- **P.** State checks.

## Human demo

A Release editor on the spotlight scene, at night. Create > Spot Light, move it up and turn it: the beam follows in the fog and the pool of light on the ground has a soft edge. In the Inspector, narrow the outer angle, then bring the inner one close to it: the edge gets sharp. Raise Fog Strength: the beam stands out and the ground stays as bright. Press Play and walk through a beam: the character's shadow falls on the ground and cuts the beam. Stop, undo, save and load: the lights are as they were.

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/spotlight_scene.json
```

## Convergence (T008)

The code of M23 was read against R1 to R10, this plan and ADR-0058. No behaviour is missing, and only two comments in the code changed. The architecture map had no row for M23. The readme, the roadmap and the feature list still called spotlights missing or deferred. All are corrected.

| Requirement | Evidence |
| --- | --- |
| R1 | T001, T007: created by menu, Hierarchy and command; one undo step per edit, alone and in a group; an inner angle above the outer one cannot be entered |
| R2 | T001: a cone as marker, which can be clicked; the outline of each selected spot follows its angles and range |
| R3 | T001, T007: save, load, duplicate, Play and Stop keep every value; the eight scenes of version 9 load with the same values; a broken value is refused with its cause |
| R4 | T002: floor, wall, terrain, grass, plants and the character are lit inside the cone only; the falloff on the GPU is that of its C++ twin at 4,096 places |
| R5 | T003, T005: the beam ends in the pool on the ground with the same edge; rain and dust, whose code snow shares, light up inside the cone only; a pillar cuts the beam |
| R6 | T004, T005: four spots have a shadow on surfaces and in the fog, and the editor names the others |
| R7 | T002: no lit place misses its cluster, for cones of 1 to 170 degrees; a cone of 15 degrees covers a small patch of the heat map; both limits give a warning |
| R8 | T006, T007: `spotlight_scene.json` and three golden cases on both hosts, accepted by the human |
| R9 | T006, T007: frame times on both hosts, shown to the human, no goal |
| R10 | T002 to T008: the nineteen earlier cases keep their image on both hosts (on the Mac within KI-0029), validation clean |

Limits:

- **A fifth spot in view has no shadow,** so its beam goes through walls. The editor says which one it is.
- **Thin and fast beams.** A cone of 5 degrees seen from 20 m is a soft line with small steps. A cone that moves at 6 m/s nearly loses its beam until it stops; its light on the ground follows at once.
- **Plants in the maps of the spots** hold still in the wind, and one beyond its draw distance still casts a shadow. Grass casts none.
- **A cone of 150 degrees** shows faint teeth in an inner corner (KI-0005).
- **A negative Z scale** turns a spot round, as it does the sun, together with its marker and outline (KI-0018).
- **A dark scene with fog** opens grey for a second and a half (KI-0034, older than M23).
- **One GPU timeout** on the Mac in T001 is not explained and was not seen again (KI-0033).
- **Not tried by hand:** the edits of the demo one after the other. The editor's CLI and tests made them.

For M25, the reference scene:

- **Room for lights:** 63 beside the sun, 32 in one place, four spots with a shadow. The nearest ones in view get the shadows, so a fixed lamp far away can lose its own as the camera moves.
- **Time:** 16 spots, four of them with a shadow, add 0.5 ms on the M2 Pro and 0.08 ms on the RX 7900 XTX at 1920x1080. The fog costs more than their light.
- **Golden cases of a dark scene with fog** capture frame 150, not frame 8 (KI-0034).
- **The strength in the fog** makes a beam stand out without thicker fog everywhere.
