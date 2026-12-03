# Research: 0029 - Editor Play/Stop (M26 / Phase 13c-playmode)

Status: DRAFT (2026-12-03) — source facts and unselected options recorded by 0026:T005 so that T000 starts from a verified baseline. Nothing here is a decision or an approval; T000 re-verifies every fact against the then-current source and presents the options to the human.

## Source baseline (main `17db530`, 2026-12-03, after M24's T004)

- **Physics backend.** `physics::PhysicsBackend` (`engine/physics/include/aurore/physics/physics_backend.hpp`, 69 lines) is Jolt-free: `create_body(BodyDesc)`, `destroy_body`, `set_driven_transform`, `step(float)`, `get_transform`. `BodyDesc` carries a `Shape` variant (box, sphere) and a `shape_offset` (0026:T002). Fixed 1/60 s tick inside `step` (ADR-0013). No velocity, force, ray or shape query, collision filter, trigger or capsule.
- **Synchronization is sample-local.** `samples/physics_demo/physics_sync.{hpp,cpp}` (`aurore::samples::PhysicsSync`, 150 lines in the .cpp): owns `unordered_map<Entity, BodyRecord{body, RigidBody, Collider}>`, `step(frame_delta)` creates/destroys/reconfigures bodies from the registry through `scene::classify_physics_body` (ADR-0025, the one eligibility rule), drives Static/Kinematic bodies from the Transform, writes Dynamic bodies' pose back to the Transform. `reset()` destroys all bodies; the helper must be destroyed before the registry or backend. Not reusable engine code, no editor use.
- **Components and eligibility are engine code** (M24): `ecs::RigidBody`, `ecs::Collider{center, shape}`, `scene::classify_physics_body` with reasons, scene entries `RigidBody`/`Collider` at schema version 1 (ADR-0009, ADR-0025). Editor Inspector authoring, history entry `PhysicsEdit`, outlines and the loaded-scene-drives-bodies proof exist.
- **The editor does not simulate.** `editor/main.cpp` has no physics reference. Its frame loop renders, picks (entity-id target), draws gizmos and ImGui. There is no fixed-timestep accumulator in the editor today.
- **Scene copy for restore.** `scene::Scene::save/load` are file-only (JSON path); there is no in-memory serialize/deserialize API. `editor::entity_ops::capture_subtree/capture_entity` (`EntitySnapshot`) and `instantiate_subtree` are editor-side and snapshot the registered components one entity at a time (used by Duplicate and undo). The ECS `Registry` has no copy/clone. Entity handles are index+generation; a recreated entity gets a new handle (history keeps old handles as plain values).
- **Edit history.** `editor/edit_history.hpp` holds entries as plain values with caps; undo/redo rewrite handles through recreation. History is not aware of any simulation state.
- **Selection** is a handle held by the editor; picking reads the entity-id render target.
- **Rendering.** The viewport (unlit) and Renderer (lit) tabs read the Transform; nothing else changes when a Transform changes during a frame. Collider outlines are ImGui lines (0026:T003a).
- **Tooling for measurement.** The editor has no frame-timing log; the 2026-12 environment baseline used a temporary patch. M24's T004 skipped the frame-cost measurement by the human's decision.

## Candidate options per decision area (unselected)

1. **Where the synchronization lives.** (a) A new engine module over `ecs`, `scene` and `physics` (for example `engine/physics_sync` or inside `scene`), moved from the sample with its tests; (b) into `aurore_physics` with an `ecs` dependency (breaks ADR-0013's ECS -> physics direction); (c) keep it sample-local and duplicate in the editor (two owners of the eligibility-to-body rule). ADR-0025 section 9 recorded that the move is mechanical now and that the name and Play/Stop ownership are T000 gates.
2. **How Stop restores the scene exactly.** (a) Whole-scene snapshot taken at Play (a new in-memory scene serialization or a registry-wide capture of all entities and parent links), restore on Stop; (b) save to a temporary file and reload; (c) record only the Transforms of simulated bodies and write them back (not exact if anything else is edited during Play); (d) run the simulation on a duplicated registry and keep the authored registry untouched (no restore needed, but every consumer must read the runtime registry). Open: exactness for floats, parent links, component order and entity handles/selection after restore.
3. **Editing during Play.** (a) Authoring is disabled in Play (Inspector/hierarchy read-only, gizmo off); (b) edits are allowed and discarded at Stop; (c) edits are allowed and applied live to the simulation. The choice drives the undo-history rule (history frozen, cleared, or untouched across Play/Stop).
4. **Time stepping.** A fixed-step accumulator in the editor frame loop (the backend ticks at 1/60 s), the maximum catch-up per frame, and pause/step controls (in or out of scope).
5. **Editor surface.** Play/Stop controls (toolbar or menu, shortcut), a visible mode indicator (the viewport tint/border), what happens on scene load, import or save while playing (refuse, stop first, or allow), and the outlines/gizmos in Play.
6. **Runtime-state ownership.** The body map is runtime state that must never reach serialization or history (ADR-0013); where it lives (engine module instance owned by the editor), when it is created and destroyed (Play/Stop, scene replacement, application exit) and the destruction order against the registry and backend.
7. **Validation and measurement.** CPU contract (create/destroy/reconfigure bodies, restore exactness, determinism of a fixed number of steps, Stop after load), the live protocol (Play, fall, settle, Stop, repeat, large scene) and measurement scenarios as unmeasured hypotheses (frame cost with N simulated bodies; Play/Stop latency for N entities); a frame-timing log may be an approved measurement mechanism or remain out.

## Known constraints and risks to carry

- ADR-0013: eligibility root-only with exactly one collider; no runtime body id in components or serialization; meters independent of render scale; the 1/60 s tick; sample behaviour must be preserved when the helper moves (the physics sample and `tests/test_physics_sync.cpp` are the regression).
- ADR-0009/KI-0008: scene schema version 1 without migration; a save during Play must never write simulated poses unless approved.
- ADR-0018: history entries and snapshots are plain values; Play must not add entries and Stop must not leave stale handles.
- The backend's body limit is 1024 (research of M24); behaviour at the limit under Play is a T000 question (refuse with a diagnostic, partial, or raise the limit).
- KI-0001: GPU/editor behaviour is validated live on the real editor, not in CI.
- No character controller, input, camera, queries, joints, triggers or collision layers in this stage (M27-M30).

## Measurement scenarios (unmeasured hypotheses)

Frame cost of the editor with N dynamic bodies in Play against the same scene in edit mode; Play and Stop latency for N entities (snapshot and restore); memory held by the snapshot for N entities. No budget exists; any figure is recorded only when actually measured.
