# Research: 0034 - Character polish (M31 / Phase 13g-character-polish)

Status: DRAFT (2026-12-05) — source facts and unselected options recorded by 0033:T005 so that T000 starts from a verified baseline. Nothing here is a decision or an approval; T000 re-verifies every fact against the then-current source.

## Source baseline (main after M30's T004, 2026-12-05)

- **Character.** `ecs::CharacterController` (radius 0.3 m, height 1.8 m total with the feet at the entity origin, walk speed 5 m/s, jump height 1 m, max slope 45 degrees, step height 0.3 m; saved, ADR-0028) drives Jolt `CharacterVirtual` behind the Jolt-free `physics` interface. `simulation::CharacterSystem` writes only the entity's Transform position back after each tick (`character_system.cpp`); the rotation is never written, so today the character's Transform rotation is its authored one.
- **No body.** The starter scene's `Player` (and the course's) has `Transform`, `Name` and `CharacterController` and no `MeshRenderer`: in M30's live acceptance the character drew nothing (0033:T004). The editor draws any entity with `Transform`, `MeshRenderer` and `DemoColor` (`editor/scene_draws.cpp`); children follow their root through `scene::propagate_world_transforms` and, while Play runs, through `editor::DisplayWorld`.
- **Display poses.** `simulation::DisplayPoses` (ADR-0030 section 5, 0033:T002) records the character's and dynamic bodies' position and rotation per tick and blends rotations by a normalized quaternion blend on the short arc; the editor draws the blend while running and the tick state while paused or after Step (0033:T003). A facing written into the character's Transform rotation would therefore already be interpolated for display; a display-only facing would need its own record.
- **Camera.** `simulation::CameraSystem` (ADR-0029) pulls the boom in with `PhysicsBackend::cast_sphere` against the physics bodies; the character is a `CharacterVirtual`, not a body. A drawn mesh without a collider is invisible to the cast.
- **Content.** The Sandbox has no character model (`projects/Sandbox/Assets/README.md`): `sphere.glb`, `Models/NormalTangentTest/`, four Poly Haven CC0 props (0033:T001), three ambientCG materials and the Kloppenheim sky; the built-in cube is always available. Poly Haven publishes no characters.
- **Importer.** The glTF importer is geometry only (KI-0011: materials and textures ignored, a `.material.json` assigns them) and has no skinning or animation; a static, unskinned mesh imports as sub-meshes.
- **Known limits.** Textures (1024) and materials (256) capped with no unload (KI-0010); scene schema version 1 without migration (ADR-0009, KI-0008); no GPU in CI (KI-0001); push constants full at 128 B (KI-0004).

## Unselected options (for T000; none chosen)

- **Body source:** (a) built-in shapes (a stretched cube or the `sphere.glb` sphere) as a placeholder body; (b) a procedural capsule mesh generated from radius and height (new built-in mesh code); (c) a static CC0 humanoid model (for example from a CC0 game-asset publisher), committed with its licence like the 0033 props, imported geometry-only with a `.material.json`. Costs, licences and sizes unmeasured.
- **Attachment:** a `MeshRenderer` on the character root (scale couples the body to the Transform, which also scales nothing physical since physics dimensions are meters, ADR-0013) or a child entity scaled to the capsule (children follow the root; only roots move in Play).
- **Facing:** (a) the character system writes a yaw rotation into the root's Transform each tick toward the horizontal velocity at a turn rate (saved scenes keep the authored rotation; Stop restores it; the display poses interpolate it); (b) a display-only yaw in the editor (no simulation change, but needs its own interpolation and is not visible to gameplay later); (c) a new saved field for the turn rate versus a constant.
- **Acceptance:** keyboard and mouse as in M30; gamepad availability to be asked.
