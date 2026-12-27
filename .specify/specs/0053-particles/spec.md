# Spec: 0053 - Particles (M37 / Phase 16a-particles)

Status: APPROVED (2026-12-27)

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-27):** "M37", the row that [ROADMAP](../../../ROADMAP.md) held as "GPU particles for the outdoor scene (dust, pollen, leaves)."
- **Restated:** the outdoor scene is alive with dust, pollen and leaves in its wind, and its weather can bring rain and snow.
- **Research:** [research.md](research.md); planner slices: none.
- **Out of scope:** lightning, puddles and running water, a cover of snow, particles that light the scene, particles in the physics, sound, the reference scene (M25).
- **Kept from M36:** no goal for the time of a frame (human, 2026-12-26). The times are recorded and shown.

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | What falls from the sky, besides dust, pollen and leaves? | (a) rain and snow, set by the weather; (b) rain; (c) nothing | (a): the weather of M36 has a storm without rain | "Rain and snow (Recommended)" (2026-12-27) |
| D2 | What does rain do to the ground? | (a) splashes and wet surfaces; (b) splashes; (c) nothing | (a): rain over dry ground looks false | "Splashes and wet surfaces (Recommended)" (2026-12-27) |
| D3 | What do leaves do? | (a) fall from the trees, lie, and rise with gusts and the character; (b) the same without the character; (c) only fly past | (a) | "Full life, and character (Recommended)" (2026-12-27) |
| D4 | What stops rain, snow and leaves? | (a) a map from above with terrain, objects and trees; (b) the terrain; (c) the depth image | (a): dry under roofs and trees, also off screen | "Map from above (Recommended)" (2026-12-27) |
| D5 | Can effects be placed by hand, such as smoke and fire? | (a) later, as their own milestone; (b) now | (a): large particles need another renderer | "Later, own milestone (Recommended)" (2026-12-27) |
| D6 | How are the amounts set and saved? | (a) in the scene and in each weather state, scene version 8; (b) the same as an optional key in version 7; (c) on entities, version 8 | (a) | "Scene and weather, version 8 (Recommended)" (2026-12-27) |

### Bundle

- **ADR:** [0056](../../../docs/decisions/ADR-0056-particles.md) (ACCEPTED 2026-12-27).
- **Milestone:** M37, one feature 0053-particles (F5301). [Plan and demo](plan.md#human-demo), [tasks](tasks.md).
- **First task for `/next`:** 0053:T001.
- **Still needs the human:** the look and the frame times in T009, the Windows PC in T010.

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or
irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two
failed diagnosis-and-fix cycles.

## Requirements

- **R1. Dust and pollen.** Fine specks float around the camera, drift with the wind and its gusts, and shine in the sun, most of all against it. In the shade they dim.
- **R2. Leaves.** Leaves fall from the trees near the camera, turn in the air, land on the ground and lie there. Gusts and the character lift them. They are lit and shaded like the plants.
- **R3. Rain.** Rain falls as streaks that lean with the wind, with splashes where it lands. Surfaces under the open sky grow darker and shinier, and dry again.
- **R4. Snow.** Flakes fall slowly and swirl in the wind.
- **R5. Cover.** Under a roof or a dense crown no rain or snow falls and the ground stays dry, also outside the view.
- **R6. Place in the scene.** Surfaces hide particles without hard edges. Fog, haze and exposure apply to each at its own distance.
- **R7. Settings.** The amounts can be edited with undo, saved and loaded. A weather sequence changes them smoothly. Play and Stop keep the authored ones.
- **R8. Repeatable.** The same clock gives the same particles. At rest nothing flickers but what moves.
- **R9. Time.** Each quality level has its own amounts. The times on both hosts are recorded and shown to the human.
- **R10. Nothing lost.** Scenes without particles keep their image and cost, on both hosts, with clean Vulkan and Metal validation.
