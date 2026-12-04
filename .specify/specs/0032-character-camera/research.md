# Research: 0032 - Character camera (M29 / Phase 13e-camera)

Status: IN_PROGRESS (2026-12-04) — source facts and options recorded by 0031:T005; 0032:T000 re-verified them and added the [T000 research record](#t000-research-record-2026-12-04-main-998f45c-accessed-2026-12-04). The baseline and candidate sections below are not decisions; the approved choices are in [ADR-0029](../../../docs/decisions/ADR-0029-character-camera.md).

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

## T000 research record (2026-12-04, main 998f45c, accessed 2026-12-04)

### Source re-verified (main `998f45c`)

- `engine/core/include/aurore/core/camera.hpp`: `core::Camera` {position, target, up, fov_radians, aspect, near_plane, far_plane} with `view()`/`view_projection()`; unchanged since M3 apart from `view()`.
- `engine/physics/include/aurore/physics/physics_backend.hpp`: bodies (box, sphere), `step`, `step_one_tick`, `get_transform` and the five ADR-0028 character calls; the comment states "Queries do not see characters" but no query is public. `character.hpp` holds the private capsule.
- `engine/simulation/include/aurore/simulation/character_system.hpp`: `set_reference_yaw`/`reference_yaw`, `before_tick(actions)`, `after_tick()`; `planar_move_direction` defines yaw 0 as forward -Z, positive yaw counter-clockwise seen from above.
- `engine/input/include/aurore/input/actions.hpp`: `ActionState::look` is a delta in mouse device counts (+x right, +y up), the stick integrated at `kStickLookCountsPerSecond` = 1000; "turning it into an angle (sensitivity) belongs to the camera"; `TickActionBuffer` gives each tick the look added since the previous one.
- `editor/play_session.{hpp,cpp}`: `PlaySession::play(..., reference_yaw_radians)` creates `PhysicsSync` and `CharacterSystem` on the runtime copy and sets the yaw once; `reference_yaw_from_view` returns `atan2(-x, -z)` of the view forward. `editor/main.cpp` (about lines 995-1048 and 1238-1257): the orbit state (yaw, pitch clamped to ±1.5 rad, distance) builds the one `core::Camera` used for the views, gizmos, picking and the rendered view; orbit input is suspended while the mouse is captured.
- `engine/ecs/include/aurore/ecs/components.hpp` has no camera; `engine/scene/src/component_serialization.cpp` lists the optional entries `Light`, `RigidBody`, `Collider`, `CharacterController` (tolerant, version 1).
- Installed Jolt 5.6.0 (`build/msvc-debug/vcpkg_installed/vcpkg/blds/joltphysics/src/v5.6.0-58760e711a.clean/Jolt`): `Physics/Collision/NarrowPhaseQuery.h` declares `CastRay` (single closest hit and collector forms) and `CastShape(const RShapeCast&, const ShapeCastSettings&, RVec3Arg inBaseOffset, CastShapeCollector&, filters...)`; `Physics/Collision/ShapeCast.h`: `ShapeCastSettings` defaults to `EBackFaceMode::IgnoreBackFaces`, `ShapeCastResult::mFraction` is the fraction along the cast at the hit (`CenterOfMassOnHit = Start + mFraction * (End - Start)`), and `GetEarlyOutFraction` uses the negative penetration depth when the fraction is 0 (a start overlap).

### Official references (accessed 2026-12-04)

- Unity Cinemachine 3.1, Third Person Follow — https://docs.unity3d.com/Packages/com.unity.cinemachine@3.1/manual/CinemachineThirdPersonFollow.html : a shoulder pivot offset from the target, a camera distance from the "hand" to the camera, per-axis damping described as the approximate time to catch up with the target, and obstacle avoidance with a camera radius and separate damping into and out of collision.
- Unity Cinemachine 3.1, Deoccluder — https://docs.unity3d.com/Packages/com.unity.cinemachine@3.1/manual/CinemachineDeoccluder.html : strategies "Pull Camera Forward", "Preserve Camera Height" and "Preserve Camera Distance"; separate damping when occluded and when returning; obstacles need colliders.
- Jolt Physics `NarrowPhaseQuery` — https://jrouwe.github.io/JoltPhysics/class_narrow_phase_query.html : `CastRay` finds the closest hit and treats convex objects as solid (a ray starting inside hits at fraction 0); `CastShape` casts a shape and reports hits to a collector. The installed headers above are the authority for the 5.6.0 settings.
- Unreal Engine `USpringArmComponent` (https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/GameFramework/USpringArmComponent) returned no readable content (client-rendered page); it is not used as evidence.

### Decision packet (options, recommendation, consequences)

1. **Camera data.** (a, recommended) a saved `ecs::Camera` component with the lens and follow fields, an additive tolerant scene entry (version 1), authored through Add Component and the Inspector — meets R1, one more ADR-0009/0025 entry; (b) a runtime-only camera from code defaults — no format change, nothing to author, R1 unmet; (c) camera fields on `CharacterController` — one entity but mixes concerns and changes an M28 contract. Revisit: several cameras or switching (cutscenes, split-screen).
2. **Follow rule and owner.** (a, recommended) a per-tick `simulation::CameraSystem`: deterministic, CPU-testable on the real backend, Pause/Step follow the tick for free; moves in 1/60 s steps until M31's interpolation; (b) a per-frame editor update: smoother at high refresh rates but frame-rate dependent, not deterministic, and the direction rule would read a per-frame value. Defaults (distance 4 m, pivot 1.6 m, pitch -60..70 degrees, 0.0025 rad per count, follow damping 0.1 s) are hypotheses to be judged live in T004. Revisit: M31 interpolation.
3. **Obstruction.** (a, recommended) one Jolt-free `cast_sphere` on `PhysicsBackend` (Jolt `CastShape` with a sphere), pull in at once and return with damping (Cinemachine's "Pull Camera Forward" with separate damping); (b) a ray — misses edges the near plane still cuts; (c) fading obstacles — renderer/material work. Consequence: the first public scene query, kept to one call. Revisit: a general query API when gameplay needs it; filters if clutter pulls the camera in.
4. **Play view.** (a, recommended) the follow camera renders, picks and places gizmos while Play runs with a character and a camera, the editor orbit state untouched so Stop shows the editor view exactly; (b) the same plus an eject key — more editor behaviour to define now. Revisit: an eject/free camera for gameplay debugging.
5. **Walking direction.** (a, recommended) the live camera yaw each tick (ADR-0028 section 6 amendment; the fixed yaw stays when there is no camera); (b) keep the Play-start yaw — W stops meaning "away from the camera" after looking around.
6. **Course.** (a, recommended) extend `character_course.json` with a camera, a low-ceiling tunnel and a pillar; (b) a separate camera course.
7. **Gamepad for T004.** Asked; the human answered "No / waive".

Every cost above is an unmeasured hypothesis; the only timing record is ADR-0026's Play line. The human's answers and Main's resolutions are recorded in [ADR-0029](../../../docs/decisions/ADR-0029-character-camera.md).
