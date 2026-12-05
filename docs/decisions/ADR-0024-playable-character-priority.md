# ADR-0024: Playable character before the remaining authoring and visual stages

Status: ACCEPTED (2026-12-03) — product priority and scope only; every unchosen implementation architecture remains gated.
Approval evidence: the human's answer in the 2026-12-03 planning conversation, after the agent proposed splitting the playable character into smaller milestones and asked whether spotlights should drop to optional or stay first: "Alright, i think the priority for now should be to have this playable character and do the rest after". Recorded by [0026:T000](../../.specify/specs/0026-collision-authoring/tasks.md).
Amends: [ADR-0016](ADR-0016-scene-authoring-priority.md) item 1 (the order of the milestones after M22), and its statement that spotlights and the reference-scene capstone precede the controller. Everything else in ADR-0016 stands. [ROADMAP](../../ROADMAP.md) owns the revised ordering; [MILESTONES](../../MILESTONES.md) owns the work-item mapping.

## Context

M16-M22 and the MAINT-0028 import command are delivered: the editor selects, authors, imports, lights (directional and point), textures, browses and lights with an HDR skylight. The physics foundation (M15, [ADR-0013](ADR-0013-physics-foundation-integration.md)) is delivered but is a minimal rigid-body backend with box and sphere shapes, no queries and no character, and the editor uses none of it. ADR-0016 scheduled spotlights (M23), collision authoring (M24) and a reference-scene capstone (M25) before the playable character (Phase 13b, vertical slice #5). The human now wants the playable character first.

The facts that shape the breakdown (a read-only scout on main `a92e5b1`, 2026-12-03; details in the 0026 research file): the Jolt backend exposes `PhysicsBackend` with box and sphere bodies only (no capsule, ray or shape query, character, velocity or force API, collision filter or trigger); the entity-to-body synchronization is sample-local (`samples/physics_demo/physics_sync.*`) and not reusable engine code; `RigidBody`, `BoxCollider` and `SphereCollider` exist as components but are not in the scene serialization and the editor does not show them; the editor has no Play/Stop and no runtime state; input is keyboard keys, absolute mouse position, buttons and scroll with no gamepad, cursor capture or action mapping; `core::Camera` is a plain struct (no camera component) and the editor's orbit camera is inline in `editor/main.cpp`; Jolt 5.6.0's `CharacterVirtual` is installed but unused.

## Problem

A playable character is too large for one milestone: it needs collision data, a way to run the simulation in the editor, an input layer, a character controller, a camera and an integrated slice. Schedule it as small, demonstrable, dependency-ordered milestones without approving any unchosen design.

## Options

- Keep the ADR-0016 order (spotlights, collision authoring, reference scene, then the controller): finishes the visual block first; delays the playable slice by two large stages that nothing in it depends on.
- Controller first with no authoring or Play mode (a standalone sample): fastest to a moving capsule, but leaves colliders unauthorable and unpersisted and does not work in the editor the project is built around.
- Playable-character block first as demonstrable steps, then the deferred visual stages: selected.

## Decision

1. **The playable-character block comes first.** The order is M24 (collision authoring), M26 (editor Play/Stop), M27 (input), M28 (character controller), M29 (character camera), M30 (the playable walking skeleton), with M31 (character polish) after it. The milestone IDs M26-M31 and the feature numbers 0029-0034 are new reservations; the existing IDs M23-M25 and 0025-0027 are not renumbered.

   | Order | Milestone / phase | Feature path | Demonstrable outcome |
   |---|---|---|---|
   | 1 | M24 / 13a-authoring | 0026-collision-authoring | Add, edit, see, save and reload box and sphere colliders on scene entities |
   | 2 | M26 / 13c-playmode | 0029-editor-play-stop | Press Play: physics runs in the editor; press Stop: the scene returns exactly as it was |
   | 3 | M27 / 13d-input | 0030-input-actions | Named actions (move, look, jump) from keyboard, mouse and gamepad with cursor capture |
   | 4 | M28 / 13b-controller | 0031-character-controller | A capsule character walks, jumps, takes slopes and steps and is blocked by walls in Play |
   | 5 | M29 / 13e-camera | 0032-character-camera | A third-person follow camera that does not clip through walls, chosen as the scene camera |
   | 6 | M30 / 13f-walking-skeleton | 0033-playable-walking-skeleton | Walk, jump and look around a starter scene (floor and props) in Play, end to end: vertical slice #5 |
   | 7 | M31 / 13g-character-polish | 0034-character-polish | Smooth motion (interpolation), a character mesh and facing (animation stays Phase 14) |

   M26 and M27 do not depend on each other and may run in either order; M28 needs M24, M26 and M27; M29 needs M27 and M28; M30 needs all of them. M30 includes the minimal reference-scene content it needs (a floor and a few props from the existing import and material paths).
2. **Deferred, not cancelled:** M23 (unshadowed spotlights, bundle `0025-spotlights` stays DRAFT with nothing approved) and M25 (the reference-scene capstone, feature 0027) resume after M30; the order between M31 and them is the human's choice at M30's handoff. Their approved scope is unchanged.
3. **Planning conventions for the new bundles** (a planning choice inside this priority, not a change of the constitution, AGENTS or `/next`): name each milestone by what the user can do at its end; write requirements as player- or user-visible behaviour with observable acceptance; keep each bundle to about three to six tasks (convergence included); keep the research-and-approval first task only where a bundle has a real architecture or public-API decision (every bundle above does, and limits its decision packet to the few questions that gate the work); every milestone leaves the previous chain runnable and the next milestone's demo reachable (a thin end-to-end path before deepening any part).
4. **Product approval is not design approval.** Collider persistence and shapes beyond box and sphere, the ownership of the runtime simulation, the input API, the capsule and character API on `PhysicsBackend`, the scene-camera model, the physics interpolation and any ADR-0013 boundary change each need their own research and explicit human approval in the owning bundle's first task. ADR-0013's boundaries (root-only eligibility, meter dimensions, no runtime body id in serialization, the 1/60 s tick) stand until an approved amendment.

## Consequences

The playable slice is reachable after six bundles (M24 and M26-M30) of work that every part of it needs, without first finishing the two stages (spotlights and the reference-scene capstone) that nothing in it depends on. Spotlights and the reference-scene capstone wait; the editor keeps its current two light types and no spot shadows meanwhile. The new bundles are reservations, not plans: only M24's bundle (0026) is prepared now, and each milestone's final task prepares the next bundle as documentation, as in M16-M22. If the walking skeleton shows an earlier decision was wrong, the owning bundle is reopened through the normal protocol.

## Rejected alternatives

Renumbering the reserved milestones (breaks every cross-reference), a single "playable character" bundle, starting with a sample-only controller that bypasses the editor, replacing the specification-driven task protocol by an external tracker (a second source of truth), and approving designs implied by this priority are excluded.

## Future reconsideration criteria

Reorder only for explicit human product direction or a measured constraint (for example a physics or input design that forces a different dependency order). Revisit the milestone cut when a bundle's first task shows it is larger than about six tasks, and the deferral of M23/M25 when the walking skeleton is accepted.

## Amendment (2026-12-04, ADR-0030)

[ADR-0030](ADR-0030-playable-walking-skeleton.md) (human-approved in 0033:T000: "Oui, M31 = modèle + orientation") moves physics/render interpolation from M31 into M30 (0033 T002 and T003). M31 (0034) keeps the character mesh and its facing; animation stays Phase 14. The order of the block and the deferral of M23 and M25 are unchanged.
