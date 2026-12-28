# Plan: 0054 - Skeletal animation

Status: APPROVED (2026-12-28) — [decision batch](spec.md#decisions), [ADR-0057](../../../docs/decisions/ADR-0057-skeletal-animation.md)

## Design

- **Module.** `engine/animation` (`aurore_animation`) links `core` only: `Skeleton`, `Clip`, `Pose`, sampling, blending, joint matrices, bounds, and the locomotion rules. `assets` links it for the imported data, `simulation` for the state of a character. It knows no entity, file or GPU.
- **Import.** Joints and weights become a third vertex stream, which only skinned meshes have. Weights are brought to a sum of 1. A second set of joints is dropped with a warning. All three samplers are read. A skeleton has at most 256 joints. Morph targets stay refused. The nodes above the skeleton, such as a scale of 0.01, are joints without vertices and count towards the 256. The static streams hold the pose in which the mesh was bound, in the space of the model, so thumbnails need no skinning. A file has one skin, and every drawn mesh in it has weights; anything else is refused with its cause. Skeleton and clips stay on the CPU beside the mesh in `MeshResource`.
- **Entities.** An imported character is one entity, with a child for each part that has its own material. The bones are not entities. An `Animator` on the entity moves its own mesh and those of its children that name the same model.
- **`Animator`.** The model's clips by name for six roles: idle, walk, run, jump, fall and land. An empty role falls back: run to walk, walk to idle, land and jump to fall, fall to idle. A name that the file does not have is kept, reported and falls back too.
- **Skinning.** `SkinningFeature` in `scene_renderer`. The caller gives each skinned draw its joint matrices. One compute pass before all others writes positions, normals and tangents into buffers of the entity, in the layout of the static streams. All passes draw these. A frame without a skinned draw has no such pass. A preview and the unlit view have it too.
- **Bounds.** From the joints' boxes, each frame, before culling.
- **Map from above.** The pose counts as content. A change of the pose alone draws the map again at most ten times per second.
- **Speed.** The controller gets `run_speed` and `acceleration`. The new action `run` is held on Shift, or on the east button of a gamepad. A stick also gives every speed between. The migration sets `run_speed` to `walk_speed` and `acceleration` to 0, which means at once, so present scenes move as before.
- **Clip speed.** For each clip on the spot, the median speed at which the lowest joint moves back while it is on the ground. It is measured at import and shown in the Inspector.
- **Locomotion.** Walk and run share one phase from 0 to 1, in which the same foot lands. The weight between them follows the speed between the clips' own speeds, and the phase advances by the distance walked divided by the blended length of a cycle. Below the walk the cycle keeps its step length down to a limit and fades to the idle, which has its own time. The speed is the one the body had in the last tick, so a wall stops the legs.
- **Air.** Leaving the ground with a jump starts the jump clip at its take-off, then the fall loops. Without a jump the fall starts after 0.1 s in the air, so steps and slopes do not show it. A landing plays the land clip when the character stands, and only a short blend when it moves. Every change fades over 0.1 to 0.2 s.
- **Clock.** The state advances with the ticks of the simulation and the display blends the last two states, as for the body's position. Outside Play the character holds the first frame of its idle.
- **Preview.** The Inspector plays any clip of the selected model, with a time slider, on the scene's clock. It is state of the editor: not saved, without undo, and it ends with Play or another selection. A command `animation.preview` sets a clip and a time for the golden cases.
- **Content.** The file is committed as downloaded, with its licence in the Sandbox README, and two project materials with the colours of the file.

Clip choices, fades, limits and speeds are working values that T008 sets.

## Files

| Part | Where |
| --- | --- |
| Skeleton, clips, blending, locomotion | `engine/animation` (new) |
| Import and residency | `engine/assets/src/gltf_mesh_importer.cpp`, `engine/residency` |
| Component, controller values, scene version 9 | `engine/world`, `engine/scene_io` |
| Run action | `engine/platform`, `engine/input` |
| Movement and the state of the animation | `engine/simulation` |
| Skinning | `engine/scene_renderer/src/features/skinning_feature.*`, `shaders/skinning.comp.slang`, `shaders/layouts/skinning.slang` |
| Inspector, preview, draws | `editor/inspector_animator.cpp`, `editor/scene_draws.cpp`, `editor/play_session.*` |
| Golden cases with input | `tools/aurore_cli/golden.cpp`, `tests/golden/suite.json` |

## Validation

- **M.** One `macos-debug` build, the affected tests once and the changed path once. CI proves the rest.
- **MG.** `aurore golden compare` on the M2 Pro. The fifteen present cases change no pixel beyond KI-0029, except where T008 puts the character in view.
- **U.** One short editor session on a copy of the Sandbox ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **G.** All cases and U on Windows.
- **P.** State checks.

## Human demo

A Release editor on the particle scene. Press Play: the character breathes at rest. Walk with W, then hold Shift to run: the steps grow longer and faster, and the feet stay on the ground. Space jumps, and walking off an edge falls. Its shadow moves with it. In the storm, after some 40 s, its body gets shinier and a little darker, and the ground under it stays dry. Escape releases the mouse, and once more stops: the character stands where it was.

```bash
scripts/dev.sh build --preset macos-release
```

```bash
scripts/dev.sh editor --preset macos-release --scene Assets/Scenes/particle_scene.json
```

## Convergence (T010)

The code of M51 was read against R1 to R10, this plan and ADR-0057. No behaviour is missing, and no code changed. ADR-0019 and ADR-0031 did not name their amendment by ADR-0057, the architecture map had no row for M51, and the demo promised a darker wet body than the material gives. All are corrected.

| Requirement | Evidence |
| --- | --- |
| R1 | T001: skin, weights and named clips from fixtures and the committed file; 29 broken or unsupported files refused with their cause; static models unchanged |
| R2 | T005, T006, T008: idle, walk and run by the real speed, no jump of the pose; the look accepted by the human |
| R3 | T007: take-off without a crouch, a fall that repeats, landings at rest and at the run; no fall on steps, slopes and stairs |
| R4 | T006: a foot on the ground moves 1.0 cm at the walk, 0.5 cm at the run and at most 2.0 cm between |
| R5 | T003, T010: shadow, culling, picking, fog and the map from above follow the pose; in the storm the body is wet and shelters the ground under it |
| R6 | T002, T004, T009: clips and preview in the Inspector; undo, redo, duplicate, save, load, Play and Stop |
| R7 | T006, T008 to T010: two runs of the same input give the same poses, and the four cases with a character the same pixels on each host |
| R8 | T001, T008: the CC0 mannequin with its source and licence, in both scenes |
| R9 | T008, T009: frame times on both hosts, shown to the human, no goal |
| R10 | T009, T010: the fifteen earlier cases keep their image on both hosts (on the Mac within KI-0029), validation clean |

Limits:

- **Between the hosts** a running character ends about 1 mm apart on uneven ground (KI-0032).
- **Feet do not follow the ground.** On a slope one foot sinks in and the other floats, because the clips are made for flat ground. This needs inverse kinematics, which is out of scope. Between walk and run the feet sink up to 5 cm lower than at the walk.
- **One moving character:** only the one that Play controls walks. Every other `Animator` plays its idle.
- **Without an idle clip** a character outside Play shows the pose in which its mesh is stored.
- **Not tried by hand:** a drag of the character from the browser, a click on it in the live window, and a real gamepad on Windows. Tests cover the code behind them.

For the next milestones:

- **A model that looks along +Z**, as glTF files do, needs a half-turn of its parts under the player, who walks along -Z. The mannequin has it in both scenes.
- **The map from above** is drawn in each frame in which a character moves: 0.4 ms in the forest on the M2 Pro. Several moving characters share that cost.
- **Several characters** each have a dispatch of their own, and 48 bytes per vertex.
- **Temporal anti-aliasing** needs the moved positions of the frame before, which nothing keeps.
