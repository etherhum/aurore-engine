# Research: 0034 - Character polish (M31 / Phase 13g-character-polish)

Status: COMPLETE (2026-12-05, PR#203-PR#208; opened by 0034:T000 after M30's verified delivery; was DRAFT; T000 added the [research record](#t000-research-record-2026-12-05-main-53ba575); the approved choices are in [ADR-0031](../../../docs/decisions/ADR-0031-character-body-facing.md)) — source facts and unselected options recorded by 0033:T005 so that T000 starts from a verified baseline. Nothing here is a decision or an approval; T000 re-verifies every fact against the then-current source.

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

## T000 research record (2026-12-05, main 53ba575)

Re-verified by 0034:T000 against main `53ba575` (after M30's PR#202). The approved choices are in [ADR-0031](../../../docs/decisions/ADR-0031-character-body-facing.md); this section keeps the facts and the options as offered.

### Source facts

- `CharacterSystem` writes only `Transform::position` back (`character_system.cpp` line 169, `registry_.get<ecs::Transform>(entity_).position = feet`); no rotation write anywhere in the system. ADR-0028 section 3 says "rotation unchanged: facing is M31".
- The move convention: at reference yaw 0 forward is -Z and right is +X (`character_system.hpp` comment, `character_system.cpp` line 39, `forward{-sine, 0, -cosine}`); the editor's reference yaw is `atan2(-x, -z)` of the view direction (ADR-0028 as built).
- `CameraSystem::pivot_target` reads only the character's `Transform` position (`camera_system.cpp` lines 167-178); its sphere cast (`backend_.cast_sphere`, line 156) sees physics bodies only, and the character is a `CharacterVirtual`, not a body. A drawn entity without a collider is invisible to it.
- `DisplayPoses` records position and rotation of the character root and dynamic roots per tick and blends rotations by a normalized quaternion blend on the shorter arc (`display_poses.cpp` lines 16, 36-40, 62-70); scale is taken from the live Transform. `editor::DisplayWorld` skips entities with `scene::Parent` ("only roots move in Play") and composes children below their root (`display_world.cpp` lines 48-67). A yaw written to the root's Transform is therefore interpolated for display with no further change, and children follow it.
- The editor draws `View<Transform, MeshRenderer, DemoColor>` (`scene_draws.cpp` line 29). `DemoColor` is never serialized (`editor/demo_scene.hpp`, `asset_resolution.hpp`): after a load, every entity with a `MeshRenderer` gets the default `{0.6, 0.6, 0.7}` (`demo_color.hpp`). A `MaterialRef` is saved and overrides the tint (ADR-0021 section 6).
- The built-in unit cube (+-0.5) has the fixed persistent id `555c2936-7c82-4d9a-87d6-af13f7122587` (`editor/builtin_assets.hpp`, ADR-0019 section 2); the other built-ins (markers, preview sphere and quad) are session-only and never saved.
- The starter scene's `Player` (`tests/test_starter_scene.cpp` line 384) and the course's are roots with an identity rotation, `Name` and the default `CharacterController` (radius 0.3, height 1.8, feet at the origin). Crate lids and the plaque are already children of their body in the starter scene.
- The glTF importer refuses a file with a skin or animations (`gltf_mesh_importer.cpp` lines 720-726: `ImportErrorKind::Skin` "the file contains a skin", `ImportErrorKind::Animation`).

### CC0 character sources (read 2026-12-05 through a web-fetch agent; no file downloaded)

- [Quaternius Universal Base Characters](https://quaternius.com/packs/universalbasecharacters.html): CC0, FBX/OBJ/Blend/glTF listed, "Average 13k triangle count", humanoid rig; whether the free part includes glTF is not confirmed.
- [Quaternius Ultimate Modular Men](https://quaternius.com/packs/ultimatemodularcharacters.html) and [Ultimate Animated Character Pack](https://quaternius.com/packs/ultimatedanimatedcharacter.html): CC0, animated, glTF not in their format lists.
- [Kenney Mini Characters](https://kenney.nl/assets/mini-characters) and [Animated Characters](https://kenney.nl/assets/animated-characters-1): CC0 ([kenney.nl/support](https://kenney.nl/support)), tagged animated; formats and sizes not shown on the pages.
- Khronos glTF-Sample-Assets `CesiumMan` is CC-BY 4.0 (skinned, animated), `BrainStem` a Poser EULA; neither is CC0.
- [Poly Haven models](https://polyhaven.com/models): no character or human category.
- Every CC0 humanoid found is rigged, so it would hit the importer's skin refusal; a static import would need an importer amendment (ignore the skin, use the bind pose) and would show a T- or A-pose until animation.

### Options offered and answers (2026-12-05)

| Area | Options offered (first = Main's recommendation) | Human's answer |
|---|---|---|
| Body | blocky figure from the built-in cube; procedural capsule plus a front marker; CC0 humanoid model with an importer amendment | Blocky figure (Recommended) |
| Attachment and look | children tinted by `DemoColor`; children with a new material; children with Sandbox materials | Children, DemoColor (Recommended) |
| Facing | the simulation writes the root's yaw toward the input direction; toward the velocity; editor display-only | Sim writes root yaw (Recommended) |
| Turn rate | constant 720°/s; saved field; instant snap | Constant 720°/s (Recommended) |
| Camera, picking, gizmos | no change; picks select the root; hide the body when close | No change (Recommended) |
| Gamepad for T004 | keyboard and mouse only; gamepad | Keyboard+mouse only |
| Measurement | none; frame time with and without the body | None (Recommended) |
| Visor look (asked after `DemoColor` was found unsaved) | the visor in the Sandbox Steel material; all default grey-blue; a new visor material | Visor in Steel material (Recommended) |

Costs remain unmeasured hypotheses: three extra cube draws per frame and one yaw per tick.
