# Research: 0026 - Collision authoring (M24 / Phase 13a-authoring)

Prepared 2026-12-03 by 0026:T000. This file records the source facts of main `a92e5b1` (a read-only scout and Main; nothing was built or run for it) and the unselected options. It selects nothing: 0026:T001 re-verifies the facts against the then-current source, presents the decisions and obtains the human's explicit approval. Facts marked [INFERENCE] were not confirmed by running code.

## Product scope (already approved)

Explicit collision authoring before the controller; visible imported meshes are not automatically physical; the root-entity, meter, box/sphere and runtime-id-nonserialization boundaries stay until an approved extension ([ROADMAP](../../../ROADMAP.md), [MILESTONES](../../../MILESTONES.md) M24, [FEATURES](../../../FEATURES.md) F2601/F2602, [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md), [ADR-0024](../../../docs/decisions/ADR-0024-playable-character-priority.md)).

## Starting facts (main `a92e5b1`)

### Physics backend

- `PhysicsBackend` (`engine/physics/include/aurore/physics/physics_backend.hpp`): `MotionType {Static, Kinematic, Dynamic}`; `BodyDesc` with motion type, position, rotation, mass, friction, restitution and exactly one of `optional<Vec3> box_half_extents` or `optional<float> sphere_radius`; opaque `BodyHandle`; `create_body`, `destroy_body`, `set_driven_transform`, `step(float)`, `get_transform`, `PhysicsBackend::create()`. There is no capsule, ray or shape query, overlap or contact query, character, velocity or force API, collision filter or trigger; a dynamic teleport is explicitly excluded.
- Jolt (`engine/physics/jolt/src/`): two object layers (`non_moving`, `moving`; moving collides with everything, static only with moving, `jolt_layers.hpp:11-55`); a kinematic target is re-submitted every tick; static pose edits apply immediately; a 1/60 s double accumulator with the frame delta clamped to 0.25 s, at most 15 ticks per call, no interpolation (ADR-0013); limits of 1024 bodies, body pairs and contact constraints; Jolt's own `JobSystemThreadPool` (at most 2 workers). Gravity is never set in the backend, so it is Jolt's default of -9.81 on Y [INFERENCE].
- Jolt 5.6.0 comes from vcpkg (`vcpkg.json:19`); `CharacterVirtual.h` and `Character.h` are installed and their sources compiled into `Jolt.lib`; `Jolt::Jolt` links PRIVATE into `aurore_physics`, so anything using it sits behind the Jolt-free interface. Nothing in the engine uses the character classes.

### Components, synchronization and the editor

- Components (`engine/ecs/include/aurore/ecs/components.hpp:30-47`): `RigidBody {motion_type, mass = 1, friction = 0.5, restitution = 0}`, `BoxCollider {half_extents = 0.5}`, `SphereCollider {radius = 0.5}`; meters, independent of `Transform` scale; `aurore_ecs` links `aurore_physics` for `MotionType`.
- Synchronization is sample-local, by ADR-0013 decision: `samples/physics_demo/physics_sync.{hpp,cpp}` (`aurore::samples::PhysicsSync`): eligible = a `Transform`, a `RigidBody`, exactly one collider, no `Parent`, finite valid fields (`physics_sync.cpp:54-98`); `step()` reconciles (delete ineligible, recreate on a changed configuration), adds new bodies, drives static and kinematic bodies from `Transform`, steps the backend and writes dynamic poses back to `Transform` position and rotation. It has no queries or character support. The tests compile `physics_sync.cpp` directly (`tests/CMakeLists.txt:75`), so it is not reusable engine code until it is moved. `physics_demo` calls it once per frame with a hardcoded scene.
- Serialization: `component_registry()` (`engine/scene/src/component_serialization.cpp`) holds only Transform, MeshRenderer, Name, Light and MaterialRef; `RigidBody` and the colliders are not serialized (ADR-0013: no runtime body id, persistence out of scope). The Inspector registry (`editor/inspector_panel.cpp:381-403`) lists only Transform, Light and Material. `capture_node_only` (`editor/entity_ops.cpp:29-41`) snapshots only registered components, and `tests/test_editor_entity_ops.cpp:164-190` asserts that duplicate drops `RigidBody` and the colliders. No editor code references physics (one comment in `editor/entity_ops.hpp` mentions the physics components).
- ADR-0013's out-of-scope list: the character controller, parented physics, extra shapes, queries, joints, CCD, physics serialization and a dynamic teleport; its reconsideration section allows expanding shapes, queries and the controller "only for the approved next gameplay slice".

## What the playable-character block needs from this stage

- Colliders must be authorable and persistable before any Play mode can simulate a scene (M26) and before a character can stand on authored ground (M28, M30).
- A capsule is the usual character shape and does not exist in `BodyDesc`; whether it is introduced here (as authored data and a backend shape) or with the controller (M28) is a T001 decision, and it is an ADR-0013 boundary change either way.
- The future editor Play mode needs the synchronization to become engine code; this stage records that need and must not make the move harder (for example by tying new authoring data to the sample's `PhysicsSync`).

## Candidate options per decision area (nothing is selected; T001 re-verifies and presents them)

1. **Component form and format.** (a) Serialize the existing three components as optional keys of the entity (`rigid_body`, `box_collider`, `sphere_collider`) through `component_registry()` (the existing tolerant-loader and default pattern of `Light`); (b) one `Collider` component with a shape tag replacing the two; (c) keep the data editor-side only. Older binary: an unknown component key is dropped on re-save (as unknown root keys are) [INFERENCE: confirm for entity-level keys].
2. **Duplicate and copy.** Include the components in `EntitySnapshot` (so a duplicate keeps them) and update the test that pins the opposite; or keep dropping them for a reason T001 must give.
3. **Shapes.** Box and sphere only now and capsule with M28; capsule authored here (a `CapsuleCollider` with radius and half height, a `BodyDesc` capsule, the sync and tests); or a shape-tagged collider that makes later shapes additive.
4. **Eligibility.** Keep root-only with exactly one collider and report the reasons in the Inspector; or approve parented bodies (an ADR-0013 change that touches hierarchy, transforms and the sync).
5. **Inspector.** A "Rigid Body" and a "Collider" section with the Light-widget history bracket (`track_light_widget` pattern) and an add/remove button each; limits and units text.
6. **Visualisation.** ImGui foreground line drawing of the shapes projected to screen (no renderer change), built-in wire meshes drawn like the light markers (`editor/light_marker.*`: pickable, unlit, distance-scaled), or a dedicated debug-line pass (an RHI and renderer change, a gate).
7. **Play mode link.** Record where `PhysicsSync` would live (an engine module over `ecs` and `physics`, a dependency-direction question) without moving it here.
8. **Validation.** CPU: round trip with exact floats, malformed values, history one-step-per-edit, duplicate, eligibility reasons, and a loaded scene driving `PhysicsSync` to the expected bodies and a falling box; live: V-GUI scenarios in the plan.

## Measurement scenarios (nothing is measured; hypotheses only)

Editor frame cost with N visualised colliders (the M19-M22 timestamp method and the [environment baseline](../../../docs/performance/environment-baseline.md) as the comparison), scene load time with N authored bodies, and the number of eligible bodies against the backend's 1024-body limit. No budget is approved; TD-0007's gaps apply.

## Risks carried forward

KI-0008 (scene schema and `Transform`), KI-0018 (editor hazards: the light feed pattern is the model for a collider feed), KI-0001 (live GPU acceptance is mandatory), KI-0003 (out-of-graph passes if a debug pass is chosen), TD-0007, ADR-0013's boundaries, and the sample-local synchronization that M26 must relocate.

## T001 research record (2026-12-03, main `91aabed`)

Prepared by 0026:T001. It re-verified the starting facts above against the then-current source and added the official references below (a read-only scout read them; Main read the source). The decision is [ADR-0025](../../../docs/decisions/ADR-0025-collision-authoring.md); this section is the evidence and the option comparison, not a second decision.

### Source facts re-verified or added

- One registry drives everything: `Scene::save` and `Scene::load` iterate `scene::component_registry()` (`engine/scene/src/scene.cpp:56,136`) and the editor's `capture_node_only` and `instantiate_subtree` iterate the same list (`editor/entity_ops.cpp:32,80`; `editor/entity_ops.hpp:30` states the copier cannot diverge from serialization). A new registry entry therefore gives save, load, Duplicate, delete-undo and redo together.
- Older-binary behaviour (the open [INFERENCE] above, now confirmed from code): the loader tests `components_json.contains(entry.name)` per registered entry (`scene.cpp:136-139`) so unknown entries are never read, and the saver writes only registered components (`scene.cpp:56-60`), so an older binary drops them silently on re-save. Same behaviour as `Light`/`MaterialRef` (ADR-0020/0021).
- `Scene::save` writes only entities that have a `Transform` (`scene.cpp:28-33`).
- The tolerant loader pattern is `light_from_json` (`engine/scene/src/component_serialization.cpp:73-134`): defaults for absent keys, an `std::expected<..., std::string>` for unusable values and a registry `load` that logs one warning and skips the component (`:246-268`).
- The eligibility rule is at `samples/physics_demo/physics_sync.cpp:41-86` (Transform, RigidBody, a non-null `Parent` excludes, `has_box == has_sphere` excludes, finite and valid values, positive mass for dynamic, friction >= 0, restitution in [0, 1]); the sync is not reusable engine code and no editor code references physics.
- The editor history has one typed entry per component (`TransformEdit`, `LightEdit`, `MaterialAssignmentEdit`, ... `editor/edit_history.hpp:189-244`) with begin/end coalescing and handle rewriting; the Inspector's component registry lists Transform, Light and Material (`editor/inspector_panel.cpp:384-403`) and tracks widgets by id with `g_open_widget` (Light uses 10-13, Material 20-24).
- Overlays: the editor already draws ImGui primitives over the viewport image (`editor/viewport_panel.cpp:105-120` the drop marker) and the ImGuizmo gizmo with the view and the un-flipped projection (`editor/gizmo.cpp:57-75`); the picking request is admitted separately (`viewport_panel.cpp:243-255`) so an overlay does not touch the entity-id target. The RHI has `PrimitiveTopology::LineList` and `PolygonMode` (`engine/rhi/include/aurore/rhi/pipeline.hpp:25-80`) but no pass uses them for the scene.
- The Jolt backend builds the box with `convex_radius = min(cDefaultConvexRadius, min half extent)` and a sphere shape, and refuses non-finite or non-positive input (`engine/physics/jolt/src/jolt_physics_backend.cpp:59-104`); there is no capsule anywhere in the repository (a grep over engine, editor, samples and tests).
- Churn of replacing the two collider components and `BodyDesc`'s optionals: about 100 references in nine files (tests/test_physics_sync.cpp 53, test_physics_backend.cpp 14, physics_sync.cpp 11, test_editor_entity_ops.cpp 6, samples/physics_demo/main.cpp 4, physics_sync.hpp 4, components.hpp 2, physics_backend.hpp 2, jolt_physics_backend.cpp 7).

### Official references (accessed 2026-12-03)

Unity 6000.6 (`docs.unity.com/en-us/engine/6000.6/manual/...`): Collider and Rigidbody are separate components and a collider without a Rigidbody is static (`physics-section/collision-section/collider-types-introduction`); primitive colliders Box, Sphere and Capsule with `Center` and `Size`/`Radius`/`Height` in Unity units (`.../primitive-colliders/class-box-collider` and siblings); several colliders per body through child objects (`.../compound-colliders/introduction`); the Physics Debug window draws collision geometry with filters and a Force Overdraw toggle (`physics-section/physics-debug-visualization`); gizmos are per component type (`unity-editor/.../gizmos-introduction`); scenes are text YAML with one document per component, including `m_Size`, `m_Center` for `BoxCollider`; `CharacterController` is "simply a capsule shaped Collider" with its own Center, Radius and Height and no separate Capsule Collider (`character-control-section/class-character-controller`). Not confirmed: Unity's size-times-scale formula and any editor warning for a Rigidbody without a collider.

Unreal 5.9 (`dev.epicgames.com/documentation/unreal-engine/...`): shapes belong to the body (Spheres, Boxes, Capsules/Sphyl, Convex) with per-shape properties (`physics-bodies-reference-for-unreal-engine`); simple versus complex collision (`simple-versus-complex-collision-in-unreal-engine`); Show > Collision toggles collision drawing in the viewport (`viewport-show-flags-in-unreal-engine`); Map Check warns of non-uniformly scaled simple collision and zero-radius collision (`map-check-errors-in-unreal-engine`); `ACharacter` owns a `CapsuleComponent` (`characters-in-unreal-engine`). Not confirmed: whether collision is drawn only when selected and how it is serialized in `.uasset`.

Godot 4.7 (`docs.godotengine.org/en/stable/...`): `CollisionShape3D` supplies a `Shape3D` to a `CollisionObject3D` parent and has `debug_color`/`debug_fill` (`classes/class_collisionshape3d.html`); box `size` (full extents) default 1, capsule height 2 and radius 0.5; non-uniform scale is unsupported and warns; text `.tscn` stores a shape as a sub-resource (`engine_details/file_formats/tscn.html`); `CharacterBody3D` takes its shape from an ordinary child `CollisionShape3D` (`classes/class_characterbody3d.html`); node configuration warnings for a missing shape come from engine source (`scene/3d/physics/collision_object_3d.cpp`, `collision_shape_3d.cpp`).

Jolt 5.6.0 (`build/msvc-debug/vcpkg_installed/x64-windows/include/Jolt/...` and the Architecture page `jrouwe.github.io/JoltPhysics/`): `BoxShape` takes half extents and a convex radius (`BoxShape.h:44`); `CapsuleShape(halfHeightOfCylinder, radius)` (`CapsuleShape.h:48`) centred on its origin; sphere and capsule need uniform scale, box any scale (`Shape.h:426-445`); a static body needs no mass (`BodyCreationSettings.h:56`); `CharacterVirtual` is the advanced character (queries only, not in the world, `ExtendedUpdate` with stairs and stick-to-floor, `CharacterVirtual.h:395-451`) versus the rigid-body `Character` that the docs call usually not the best choice for a player; shape debug drawing exists through `DebugRenderer` (`Shape::Draw`), compiled only with `JPH_DEBUG_RENDERER` and not used by Aurore. Not stated by the docs: how to author collision in an editor, and how a translated shape is positioned [INFERENCE for the offset: Jolt's `RotatedTranslatedShape` is the usual wrapper; T002 verifies behaviour with a CPU test].

### Option comparison (summary; the decision and rejected alternatives are in the ADR)

| Area | Options compared | Selected |
|---|---|---|
| Component form | three components as they are / one `Collider` with a shape variant / editor-only | one `Collider` with a shape variant (human: long-term option at high cost) |
| Centre | none / `center` on the collider | `center`, with a one-time fit to the mesh on Add |
| Capsule | now / with M28 | with M28, additive |
| Eligibility | keep / collider-only is static / parented bodies | keep, reasons shown, one shared function in `engine/scene` |
| Visualisation | ImGui overlay / mesh markers / depth-tested line pass | ImGui overlay, selected always plus a session-only "Show all colliders" |

### Cost hypotheses and real later scenarios (nothing measured)

Outline cost per frame grows with the number of outlined colliders (12 box lines, three 32-segment circles per sphere); the later scenario is the editor frame time with 1, 100 and 1000 outlined colliders using the M19-M22 timestamp method against `docs/performance/environment-baseline.md`; scene load time with N authored bodies; the count of eligible bodies against the backend's 1024-body limit (a diagnostic when exceeded is a T002 question if the limit is reached).

### Human receipt

The five decisions and the answers are recorded exactly in the [tasks receipt](tasks.md) of T001 and in the ADR's approval evidence.
