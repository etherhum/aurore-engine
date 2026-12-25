# ADR-0026: Editor Play/Stop (M26)

Status: ACCEPTED (2026-12-03) — architecture of feature 0029 only. Implementation, acceptance and delivery belong to the [0029 task ledger](../../.specify/specs/0029-editor-play-stop/tasks.md); nothing here is observed behaviour.
Amended 2026-12-24 by [ADR-0054](ADR-0054-editor-interface.md): section 5, Escape no longer closes the editor outside Play, from 0051:T007.
Approval evidence: the human's answers to the two 0029:T000 decision forms on 2026-12-03, recorded exactly in the 0029 T000 receipt: restore "Runtime copy (Recommended)"; editing in Play "Edits discarded at Stop"; controls "Play/Pause/Step/Stop (Recommended)"; module "New 'simulation' module (Recommended)"; materials in Play "Refused in Play (Recommended)"; file operations in Play "Refuse file ops (Recommended)"; body limit "Refuse Play (Recommended)"; measurement "One line per session (Recommended)".
Amends: nothing. Builds on [ADR-0013](ADR-0013-physics-foundation-integration.md) (Jolt-free backend, its fixed step, no runtime body id in components, serialization or history), [ADR-0025](ADR-0025-collision-authoring.md) (one `Collider`, `scene::classify_physics_body`; its section 9 Play-mode link is resolved here), [ADR-0018](ADR-0018-editor-authoring-essentials.md) (snapshots, history, shortcuts; the Escape rule gains a Play exception), [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (no format change), [ADR-0024](ADR-0024-playable-character-priority.md) (M26 is the second stage of the playable-character block).

## Context

M24 delivered authored rigid bodies and colliders, saved with the scene, but the editor never simulates: the entity-to-body synchronization `aurore::samples::PhysicsSync` lives in `samples/physics_demo`. M26 must let a user press Play, watch bodies fall and settle, and press Stop to get the scene back exactly. Source facts of main `0838719` are in the [0029 research record](../../.specify/specs/0029-editor-play-stop/research.md#t000-research-record-2026-12-03-main-0838719-accessed-2026-12-03): the backend already owns a fixed 1/60 s accumulator (0.25 s clamp, at most 15 ticks per call) and a fixed 1024-body capacity; the editor holds the scene as one swappable `std::unique_ptr<scene::Scene>`; `capture_subtree`/`instantiate_subtree` copy every registered component with a handle map; the history names entities by handle.

## Problem

Where the synchronization lives; how Stop restores exactly (values, hierarchy, entity handles, selection, history); what the user may do in Play; how time advances; the controls; who owns runtime state and in which order it is destroyed; what happens at the body limit; how the stage is measured.

## Options

Per decision area, the options, recommendation and costs (unmeasured hypotheses) are in the research record's "Decision packet". Unity resets Play-mode edits on exit; Unreal duplicates the level for a session and keeps the editor's copy untouched unless the user keeps simulation changes explicitly; Godot runs the game in a separate process and discards remote edits.

## Decision

1. **Engine home.** A new engine module `engine/simulation` (target `aurore_simulation`, namespace `aurore::simulation`) links `ecs`, `scene` and `physics` only, with no editor, ImGui or renderer concept. `PhysicsSync` moves there from `samples/physics_demo` unchanged in behaviour (same eligibility rule, same write-back of Dynamic poses, same destruction-order contract) with its tests; the physics sample and the editor both use it. It is the one owner of the entity-to-body rule. The future runtime systems of the playable-character block (input, controller) are expected to live in this module, each with its own approval. It is added to the `aurore_engine` umbrella.
2. **Exact restore by a runtime copy.** Play builds a runtime `scene::Scene` from the authored one (every root subtree through the editor's `capture_subtree`/`instantiate_subtree` in hierarchy order, the environment, then `prepare_editor_scene`), keeps the authored `Scene` object parked and untouched, and makes the runtime copy the scene every panel, the renderer and picking use. Stop destroys the runtime state and swaps the authored `Scene` back. Exactness is by construction: the same object, entity handles, component values (bit for bit), hierarchy and environment. Each swap calls `SelectionState::scene_replaced()`. The selection is translated authored-to-runtime through the copy's handle map at Play and runtime-to-authored at Stop (cleared when the runtime entity has no authored origin, for example one created in Play). The authored `EditHistory` is untouched during Play and valid again after Stop.
3. **Editing in Play: allowed on the copy and discarded at Stop.** Scene authoring (Transform gizmo and fields, names, create, delete, duplicate, reparent, physics, light and environment authoring, material assignment to entities, placing an already-imported asset by drag and drop) works on the runtime copy through the existing authoring paths, recorded in a separate Play `EditHistory` that is created at Play and destroyed at Stop; undo/redo during Play act on that history only. Refused while playing, each with a visible reason and no change: Save, Load and Import (mesh and environment) ("Stop Play first"), and material asset editing (parameters, texture slots: "Stop Play to edit materials"), because materials are shared asset files outside the scene copy. Nothing done in Play reaches the authored scene, its history, a scene file or an asset file.
4. **Time stepping.** The backend's accumulator is the only one: while playing and not paused the editor passes its frame delta to `PhysicsSync::step` once per frame (no step while minimized; the 0.25 s clamp and 15-tick cap bound catch-up). Pause stops stepping; Step, available while paused, advances exactly one 1/60 s tick.
5. **Editor surface.** Play, Pause, Step and Stop controls in the main menu bar and a Play menu; Ctrl+P toggles Play/Stop (gated like every shortcut, ADR-0018 section 3). Escape while playing stops Play instead of closing the editor; in edit mode it closed the editor until 0051:T007 and does nothing since (amends the ADR-0018 section 1 behaviour for Play only). Both views show a coloured border and a "PLAYING" or "PAUSED" label; collider outlines follow the simulated poses; the gizmo stays available for edits on the copy.
6. **Runtime-state ownership.** An ImGui-free editor `PlaySession` (`editor/play_session.*`) owns, during Play only, the parked authored `Scene`, the runtime `Scene`, its own `physics::PhysicsBackend`, the `simulation::PhysicsSync`, the Play history and the handle map. Destruction order: sync, backend, Play history, runtime scene; then the authored scene is restored. Quitting while playing stops (restores) first, then closes. No runtime body id, Play history entry or runtime handle is serialized or reaches the authored history (ADR-0013).
7. **Body limit.** Play counts the eligible bodies of the copy first and is refused above the backend capacity (1024) with the count in the message. A capacity or backend failure during Play (for example a duplicate on the copy) stops Play, restores the authored scene and reports the error.
8. **Validation and measurement.** CPU tests (ImGui-free): the moved sync's lifecycle and determinism over a fixed number of steps; copy completeness over every `component_registry()` entry plus hierarchy and environment; Stop returns the identical authored scene (object, handles, values); selection translation both ways; the authored history unchanged and usable after a cycle with Play edits; Play undo/redo; each refusal; the body-limit refusal; Stop after a load; repeated cycles; Pause and Step tick counts. Live V-GUI per the 0029 plan. One log line per session at Stop (bodies, frames, physics ticks, mean and maximum frame time, Play copy time, Stop time); no per-frame log.

## Consequences

- One engine module and public header are added (`aurore_simulation`); the sample's local copy disappears. No scene-format change, no new third-party dependency, no backend API change.
- Two scenes coexist during Play (memory and copy time grow with the entity count; unmeasured). The per-session log line produces the first real numbers.
- Editing in Play needs every authoring path to accept the active scene and history rather than assume the authored ones; material asset editing and file operations gain a Play refusal.
- The editor's Escape behaviour differs in Play.
- Implementation split (0029 tasks): T001 the module and the sample migration; T002 `PlaySession` (copy, swap, restore, selection translation, stepping, Pause/Step, body limit, measurement line); T002a editing on the copy (Play history, refusals); T003 the controls and the mode indication; T004 live acceptance; T005 convergence.

## Rejected alternatives

- Restoring saved Transforms at Stop: exact only while physics is the only writer; fails with gameplay or any edit in Play.
- A temporary file reload: new handles, cleared history, file I/O per cycle.
- Read-only Play: simpler, but the human chose Unity/Unreal-style discarded edits.
- Keeping edits made in Play by default: risks the exact-restore guarantee.
- Synchronization inside `aurore_scene` (mixes a runtime system into the data module) or `aurore_physics` (breaks ECS-free physics), or duplicated in the editor (two owners).
- Material edits kept after Play (Unity behaviour): breaks "everything done in Play is discarded".
- Stopping Play automatically for Save/Load/Import: an implicit restore on a file command is surprising.
- Partial simulation or a raised capacity at the body limit.

## Convergence notes (0029:T005, 2026-12-04)

As built, with no deviation from the decisions above: `engine/simulation` (`aurore_simulation`, links ecs, scene and physics only) holds `PhysicsSync`, used by the physics sample and the editor (T001, PR#168); the ImGui-free `editor/play_session.*` owns the parked authored scene, the runtime copy, its backend, the sync, the Play history and the handle map in the decided destruction order (T002, PR#169); every authoring path records into the active history and the Save, Load, Import and material-asset refusals show their reasons (T002a, PR#170, the re-split of T002 recorded by T000); the Play menu, the bar's Play/Pause/Step/Stop, Ctrl+P, Escape in Play, the green/amber border and the "PLAYING"/"PAUSED" label (T003, PR#171). T004 (PR#172) proved V-GUI 1-6 live and found one defect inside section 7's limit: Jolt's body-pair and contact-constraint buffers, sized equal to the 1024-body capacity, overflowed with about 1000 bodies resting on one floor; the human approved raising them to 65536 and 10240 (about +9.5 MB per backend, which exists only during Play; recorded in ADR-0013), with a full-world regression test. The first per-session lines measured a Play copy of 4.3-4.6 ms and a Stop of 1.7-1.9 ms for 5 bodies, and 84 ms and 8.3 ms for 1024 bodies (Debug, validation on, one machine): the 1024-body copy time is the first data point for the incremental-copy criterion below, not a budget.

## Future reconsideration criteria

- A standalone game runtime (no editor) needs a scene copy or session owner outside the editor: move the copy into engine code with its own approval.
- Play-time tuning needs to keep changes: a "Keep changes" command (Unreal's K) as its own approval.
- Material tuning in Play becomes necessary: a material override layer for the copy.
- Scenes approach the 1024-body capacity in practice, or the measured Play copy time is noticeable: revisit capacity or an incremental copy.
- Gameplay systems need variable-rate or substepped time.

## Amendment (2026-12-04, ADR-0027)

[ADR-0027](ADR-0027-input-actions.md) (human-approved in 0030:T000) amends section 4 (the Play session drives the simulation tick clock instead of passing the frame delta to `PhysicsSync::step`, with the same tick, clamp, Pause and Step behaviour) and section 5 (in Play, Escape first releases a captured mouse, and stops Play only when the mouse is not captured). Implementation is 0030:T001a and T003. Clerical consequence recorded by 0030:T001a: because the tick clock in `aurore_simulation` takes one action snapshot per tick (ADR-0027 section 5), section 1's link list for `aurore_simulation` now also includes `aurore_input` (which links only core and platform); no other module link changes.

## Amendment (2026-12-04, ADR-0028)

[ADR-0028](ADR-0028-character-controller.md) (human-approved in 0031:T000) adds the first per-tick system to the Play session: a `simulation::CharacterSystem` reads the tick's actions before `PhysicsSync::tick()` and writes its character's position back after it, created on the runtime copy at Play and destroyed with it at Stop; the session takes the view's horizontal yaw at Play start as the movement reference. The exact restore, Pause and Step are unchanged. Not yet implemented (0031 T002, T003).

## Amendment (2026-12-04, ADR-0029)

[ADR-0029](ADR-0029-character-camera.md) (human-approved in 0032:T000) adds a second per-tick system to the Play session: a `simulation::CameraSystem` created on the runtime copy at Play and destroyed with it at Stop, run in the order camera `look`, character velocity, `PhysicsSync::tick()`, character write-back, camera follow. While Play runs (paused or not) with a character and an eligible camera, the editor renders, picks and places gizmos through the follow camera; the editor's orbit state is not touched by Play, so after Stop the view is exactly as before. The exact restore is unchanged: the camera state is runtime-only. Not yet implemented (0032 T002, T003).

## Amendment (2026-12-04, ADR-0030)

[ADR-0030](ADR-0030-playable-walking-skeleton.md) (human-approved in 0033:T000) section 5: while Play runs, the editor draws the Play-moved root entities and renders through the follow camera at the blend of their last two tick states; paused or right after Step it shows the exact tick state. The blended poses are runtime-only display data in `aurore_simulation`; the ticks, the registry, picking, gizmos and the exact restore at Stop are unchanged. Not yet implemented (0033 T002, T003).

## Amendment (2026-12-20, ADR-0045)

[ADR-0045](ADR-0045-jobs-physics-scale-asset-residency.md) Decision 3 (implemented in 0046:T003) replaces section 7's fixed 1024-body capacity. The backend is sized from the copy's bodies with headroom, and Play is refused above `physics::kMaxBodies` (65,536), a limit the physics module owns. Exhausting the headroom during Play still stops it and restores the authored scene.
