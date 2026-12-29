# Spec: 0055 - Time of day (M52 / Phase 17f-time)

Status: APPROVED (2026-12-29)

## Objective and decision batch

- **Objective (human, verbatim, 2026-12-29):** "Go with M25", in answer to the proposal "Build M25, the nature reference scene: one outdoor place I can walk through, by day, at night and in a storm, using everything the engine has".
- **Restated:** a forest valley with a camp, saved as a scene, in which a person walks while day turns to night and a storm passes, at 60 frames per second on the M2 Pro.
- **Research:** [research.md](research.md); planner slices: none.
- **Out of scope:** water, sound, inverse kinematics, animals, shadows of point lights, seasons, real star charts, places larger than one terrain.

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | How does the scene get its day and night? | (a) a moving time of day; (b) separate day and night scenes; (c) day and storm only | (a): one place that changes while you walk; scene version 11 | "Moving time of day (Recommended)", 2026-12-29 |
| D2 | How does brightness adapt? | (a) to the image; (b) to the hour; (c) fixed | (a): also handles shade, storms and lamps; older scenes keep their value | "Adapts to the image (Recommended)", 2026-12-29 |
| D3 | What place is it? | (a) a forest valley with a camp; (b) an open highland; (c) a dense deep forest | (a): shows fog, light shafts, clouds and lights at night | "Forest valley with a camp (Recommended)", 2026-12-29 |
| D4 | Do lanterns and the fire pit glow and burn? | (a) glowing materials and a fire; (b) glowing materials only; (c) neither | (a): changes the material file format | "Glowing materials and a fire (Recommended)", 2026-12-29 |
| D5 | May the 14 models of [research.md](research.md#content) be downloaded into the public repository? | (a) base set and tall firs, about 120 MB; (b) base set only, about 42 MB; (c) none | (a): the present firs are 1.3 m high | "Base set and tall firs (Recommended)", 2026-12-29 |
| D6 | How does the character collide with rocks and trunks? | (a) the model's own shape, for things that never move; (b) boxes and spheres | (a): adds to the physics API and the scene format | "Use the model's own shape (Recommended)", 2026-12-29 |
| D7 | What speed at 1080p, High, on the M2 Pro? | (a) 60 fps, storm included; (b) 120 fps; (c) no goal | (a): at most 16.7 ms everywhere on the path | "60 fps, storm included (Recommended)", 2026-12-29 |
| D8 | Water? | (a) not now, its own milestone; (b) a simple still lake now | (a): leave a dry hollow for a later lake | "Not now, its own milestone (Recommended)", 2026-12-29 |

Derived from D4 and not asked on its own: a fire needs a place in the scene file, so a `Fire` component joins it (0056). The final report of the batch says so.

### Bundle

- **ADRs:** [0059](../../../docs/decisions/ADR-0059-time-of-day.md), [0060](../../../docs/decisions/ADR-0060-glow-and-fire.md), [0061](../../../docs/decisions/ADR-0061-nature-reference-scene.md) (ACCEPTED 2026-12-29).
- **Milestones, in order:** M52 [0055-time-of-day](tasks.md) (F5501), M53 [0056-glow-and-fire](../0056-glow-and-fire/tasks.md) (F5601), M25 [0027-reference-scene-acceptance](../0027-reference-scene-acceptance/tasks.md) (F2701, F2702). Each plan states its demo.
- **First task for `/next`:** 0055:T001.
- **Still needs the human:** the look and the references in 0055:T005, 0056:T004 and 0027:T005, and the Windows PC once per milestone (0055:T006, 0056:T005, 0027:T007).

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a material change to a decision above, a destructive or
irreversible action, a new dependency or public format change outside the batch, a GPU/UI check that needs the human, or two
failed diagnosis-and-fix cycles.

## Requirements

- **R1. Clock.** A scene can have a time of day: an hour, the length of a day and the path of the sun. The hour is set in the editor, with undo, and passes in Play. Stop brings back the authored hour.
- **R2. Sun.** The scene's sun follows the clock. Light, sky, clouds, fog and shadows agree with it at every hour.
- **R3. Night.** After dusk a moon lights the scene and casts shadows, and stars show in a clear sky. Clouds and fog cover both.
- **R4. No jump.** Over a whole day nothing flashes or steps: neither at the handover of sun and moon, nor in the light of the sky, nor in shadows.
- **R5. Exposure.** A scene can adapt its brightness to the image, within limits and at a speed that it sets. Fog and clouds do not pump while it adapts.
- **R6. Opening.** A dark scene with fog opens dark (KI-0034).
- **R7. Save.** Scene version 11 keeps all of it. Older scenes load with a fixed sun and a fixed exposure.
- **R8. Content.** One scene shows a day in two minutes, with golden cases at dawn and at night.
- **R9. Time.** What the clock, the night and the exposure cost is measured on both hosts and shown to the human.
- **R10. Nothing lost.** Scenes without a clock keep their image, except for the fog cases that R6 changes, with clean Vulkan and Metal validation.
