# Research: 0032 - Character camera (M29 / Phase 13e-camera)

Status: DRAFT (2026-12-04) — source facts and unselected options recorded by 0031:T005 so that T000 starts from a verified baseline. Nothing here is a decision or an approval; T000 re-verifies every fact against the then-current source and the official references.

## Source baseline (main after M28's T004, 2026-12-04)

- **Camera type.** `engine/core/include/aurore/core/camera.hpp`: `core::Camera` is a plain struct (position, target, up, fov, aspect, near/far) with `view()` and `view_projection()`; no component, controller or smoothing. The editor owns its orbit/view camera (`editor/` view code); the scene renderer and shadows take a `core::Camera`.
- **No camera component.** `engine/ecs/include/aurore/ecs/components.hpp` has no camera; a scene has no camera entry (scene schema version 1 without migration, ADR-0009, KI-0008).
- **Character.** `ecs::CharacterController` (radius, height, walk speed, jump height, max slope, step height) and `simulation::CharacterSystem` (ADR-0028) read the per-tick `input::ActionState`; `move` is walked relative to a reference yaw fixed at Play start (`editor::reference_yaw_from_view`, `PlaySession::play`); the view does not follow. `look` exists in the action layer (two axes) and is delivered while the mouse is captured, but nothing consumes it yet.
- **Play.** `editor/play_session.*` owns the per-tick slot and Stop (exact restore, ADR-0026); the editor's capture/release/routing (ADR-0027) suspend the orbit camera and ImGui while the mouse is captured.
- **Physics boundary.** `PhysicsBackend` has bodies, the character surface from ADR-0028 and `step_one_tick`; it has no ray, shape cast or overlap query for general use (ADR-0028 added only what the character needs). The obstruction needs at least one query.
- **Course.** `projects/Sandbox/Assets/Scenes/character_course.json` (floor, ledge over a lower floor, walls and a corner, slopes, steps, a crate, one character) is the natural acceptance scene.
- **Measured facts from 0031:T004 (2026-12-04, partial, keyboard/mouse).** Walking was observed at 5.0 m/s, the walls stopped the character at the face plus the 0.3 m radius, and the live editor logs were clean; the gamepad and several scenarios were waived by the human (see the 0031 ledger).

## Candidate options per decision area (unselected)

- **Camera data.** (a) A saved `Camera` component (fov, near/far, follow fields) on an entity, chosen as the scene camera; touches ADR-0009/0025 (a scene change). (b) A runtime-only follow camera created by Play from editor settings; no scene change but nothing to author. (c) A component for authoring plus follow parameters in a separate approved structure.
- **Follow and orbit.** Spring-arm/boom (a target point behind and above the character with exponential smoothing, orbit by `look` yaw/pitch with limits); fixed offset in the character's frame; free orbit around the character. All numbers (distance about 3-5 m, height about 1.5 m, smoothing time constants, pitch limits, sensitivity) are hypotheses for T000. The owner: a system in `aurore_simulation` called with the tick, or an editor-side per-frame update with interpolation of the character's pose (interpolation is M31).
- **Obstruction.** A sphere cast or ray from the character's head toward the desired camera position, pulling the camera in front of the hit and recovering smoothly (Unity Cinemachine's collider extension and Unreal's `USpringArmComponent` probe are the usual references); an alternative is fading obstructing geometry (renderer work, not recommended for the minimal path). Needs a Jolt-free query on `PhysicsBackend` (a boundary amendment to ADR-0013/0028) and eligibility rules for which bodies obstruct (all colliders, the character excluded).
- **Which camera renders.** The editor swaps its `core::Camera` for the follow camera while Play runs and restores the editor view on Stop; or the scene renderer takes an explicit camera source; the viewport framing, picking and gizmos in Play must be defined.
- **Yaw relationship.** Keep M28's fixed reference yaw (the character walks relative to the Play-start view, the camera orbits independently) or walk relative to the live camera yaw (the usual third-person feel, an ADR-0028 amendment that changes section 6 and `reference_yaw`).
- **Course.** Reuse `character_course.json` or add an obstruction-oriented scene (a tunnel, a low ceiling, a pillar) in `projects/Sandbox`.

## Known constraints and risks to carry

- ADR-0013: no Jolt type in engine headers; meters; root-only eligibility; one tick owner (ADR-0027).
- ADR-0026: Stop restores the authored scene exactly; a runtime camera must not mutate the authored scene.
- A scene-format change touches ADR-0009 (version 1, no migration); a runtime-only camera avoids it.
- KI-0001: no GPU in CI; the live acceptance needs a real GPU and, for the gamepad path, a gamepad (a PS5 DualSense over USB was available on 2026-12-04 and drifts intermittently).
- Smoothness cannot be judged by a still screenshot; evidence needs logged camera/character positions per frame or tick plus a person's observation, and the human may waive scenarios.
- The computer-use driving of the editor cannot hold two keys at once or a gamepad; those checks need the human.

## Measurement scenarios (unmeasured hypotheses)

- Camera update and obstruction query cost per frame is expected to be small; not measured. The only committed timing is ADR-0026's per-session Play line.
- Smoothness and non-clipping are acceptance properties (logged positions, observation), not benchmarks.
