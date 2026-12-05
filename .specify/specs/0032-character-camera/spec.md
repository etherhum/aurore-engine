# Spec: 0032 - Character camera (M29 / Phase 13e-camera)

Status: COMPLETE (2026-12-04; T000-T005 delivered through PR#189-PR#195, T005 verified by 0033:T000; opened by 0032:T000 after M28's verified delivery; was DRAFT) — prepared by 0031:T005 from the approved M29 reservation ([ADR-0024](../../../docs/decisions/ADR-0024-playable-character-priority.md), [MILESTONES](../../../MILESTONES.md), [ROADMAP](../../../ROADMAP.md), [FEATURES](../../../FEATURES.md) F3201). Product scope is approved there. Every technical design (a saved camera component and its fields, the follow rules, the obstruction method and its physics query, which camera renders in Play, how the walking direction and `look` interact with the camera, the course) was approved by 0032:T000 on 2026-12-04 as [ADR-0029](../../../docs/decisions/ADR-0029-character-camera.md); the T000 delivery is verified before T001 starts.

## Purpose and ownership

Let the person watch and steer the character in Play through a third-person camera that follows it smoothly and does not clip through walls. This is the fifth stage of the playable-character block (collision data, editor Play mode, input, character controller, camera, walking skeleton). It builds on the character of [0031](../0031-character-controller/spec.md) ([ADR-0028](../../../docs/decisions/ADR-0028-character-controller.md): `ecs::CharacterController`, `simulation::CharacterSystem`, `move` relative to the view's yaw at Play start, the committed course `projects/Sandbox/Assets/Scenes/character_course.json`), the input actions of [0030](../0030-input-actions/spec.md) ([ADR-0027](../../../docs/decisions/ADR-0027-input-actions.md): `look` already exists and is read while the mouse is captured) and the editor Play mode of [0029](../0029-editor-play-stop/spec.md) ([ADR-0026](../../../docs/decisions/ADR-0026-editor-play-stop.md)). It gives the walking skeleton (M30) its view.

[ROADMAP](../../../ROADMAP.md) owns the priority; [MILESTONES](../../../MILESTONES.md) owns stage order and dependencies; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [FEATURES](../../../FEATURES.md) owns F3201. This spec owns requirements, [plan](plan.md) owns execution and design boundaries, [tasks](tasks.md) owns atomic state/evidence and [research](research.md) owns source facts and the unselected options. Accepted contracts stay unless a specifically approved amendment changes them (ADR-0004, ADR-0009, ADR-0013, ADR-0025, ADR-0026, ADR-0027, ADR-0028).

## Product approval source

ADR-0024 (2026-12-03) schedules the character camera as the fifth stage and records the reservation: a third-person follow camera without wall clipping, chosen as the scene camera. MILESTONES M29 adds the expected scope: a camera component and a third-person follow camera with obstruction handling, chosen as the scene's rendering camera in Play; its observable exit is "The camera follows the character smoothly and does not clip through walls; the editor camera is unchanged outside Play". M29 needs M27 and M28, both delivered.

## Requirements

- **R1 - A camera in the scene.** A camera can be authored in the editor (a component on an entity, or the approved equivalent) with a field of view and clip planes; whether it is saved with the scene (a serialization gate) and how many a scene may hold are T000 decisions.
- **R2 - A follow camera.** In Play, the chosen camera follows the character in third person at an approved distance and height, follows smoothly (no snapping on jumps or stops) and is frame-rate independent where the motion depends on time.
- **R3 - Looking around.** The `look` action orbits the camera around the character within approved limits; the approved relationship between the camera's yaw and the character's walking direction (M28 walks relative to the view at Play start) is a T000 decision and is tested.
- **R4 - Obstruction.** Walls and floors between the character and the camera do not hide the character or let the camera pass through geometry: the camera moves closer (or the approved alternative) and recovers smoothly.
- **R5 - The scene camera in Play.** In Play the scene renders through the chosen follow camera; outside Play and after Stop the editor camera is unchanged and Stop restores the scene exactly (ADR-0026). A scene without a character or camera plays as in M28.
- **R6 - The editor keeps its contracts.** Capture, release, routing, Pause/Step/Stop, picking, gizmos and the other editor behaviours keep working; Pause freezes the camera with the character; no ImGui in testable logic.
- **R7 - Behavioral and live acceptance.** CPU-testable parts (follow smoothing, orbit limits, obstruction against the real physics backend, the direction relationship, determinism over recorded actions) are tested window-free. The real editor runs on real hardware with validation on: Play the course, watch the follow, look around, walk beside and into walls, observe no clipping, Stop, with logs inspected. Record only measurements actually performed.
- **R8 - Gated one-task execution and convergence.** T000 researches and obtains explicit human architecture approval (a new ADR with the amendments it needs); T001-T003 implement only what T000 approved; T004 proves acceptance; T005 converges and prepares the next reservation (M30 / 0033 playable walking skeleton) as a documentation-only handoff. Every `/next` executes one task (or an ADR-0015 light batch). No implementation before T000's delivery is verified.

## Architecture approval boundary

T000 presents, per decision area, the viable options against the then-current source, a recommendation, rejected alternatives, consequences, costs as unmeasured hypotheses and revisit criteria; the human approves each material choice before T001+. Areas (the research file holds source facts and unselected options): (1) the camera data (a saved `Camera` component versus a runtime-only follow camera, fields, the scene-format gate under ADR-0009); (2) the follow and orbit rules and parameters (distance, height, smoothing, limits, `look` sensitivity) and their owner in `aurore_simulation` or the editor; (3) the obstruction method and the physics queries it needs on the Jolt-free boundary (a ray or sphere cast; an ADR-0013 amendment); (4) which camera renders in Play and how the renderer and the editor choose it (`core::Camera`, the editor view, the scene renderer); (5) the relationship between camera yaw, `look` and the character's walking direction (ADR-0028 amendment); (6) the demo and acceptance course.

## Bounded non-goals

- No walking-skeleton scene (M30), no interpolation, character mesh, facing or animation (M31, Phase 14).
- No first-person, cinematic, split-screen or multiple simultaneous cameras, no camera shake, post-process or cutscene system, no multiplayer.
- No general scene-query API beyond what the obstruction needs and T000 approves.
- No change to the editor's own camera, shortcuts, capture or routing outside what T000 approves.
- No spotlights (M23, deferred) and no reference-scene capstone (M25, deferred).
- No implementation, prototype or code change before T000's approved delivery.

## Feature exit criteria

R1-R7 work end-to-end through the designs approved in T000; R7 behavioral and live acceptance with durable evidence and an applicable quality pass; Code vs Spec vs Plan vs Tasks/DoD convergence is recorded and all ordered tasks have verified native delivery. Observable exit (MILESTONES M29): the camera follows the character smoothly and does not clip through walls; the editor camera is unchanged outside Play.
