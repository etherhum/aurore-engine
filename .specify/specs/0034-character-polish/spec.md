# Spec: 0034 - Character polish (M31 / Phase 13g-character-polish)

Status: COMPLETE (2026-12-05, PR#203-PR#208; opened by 0034:T000 after M30's verified delivery; was DRAFT; T000 obtained the human's decisions, recorded as [ADR-0031](../../../docs/decisions/ADR-0031-character-body-facing.md) (ACCEPTED): a blocky body of three built-in cubes as children of the player with a Steel visor at the front, the simulation turning the root's yaw toward the move direction at 720°/s, no editor rule change, keyboard and mouse only, no measurement; T001-T003 re-scoped to it) — prepared by 0033:T005 after the human chose M31 as the stage after M30 ("M31 character (Recommended)", 2026-12-05), from the approved M31 reservation ([ADR-0024](../../../docs/decisions/ADR-0024-playable-character-priority.md), amended by [ADR-0030](../../../docs/decisions/ADR-0030-playable-walking-skeleton.md) section 7: interpolation moved to M30, M31 keeps the character mesh and facing; [MILESTONES](../../../MILESTONES.md), [ROADMAP](../../../ROADMAP.md), [FEATURES](../../../FEATURES.md) F3401). Product scope is approved there; no design is. T000 is the research and human approval gate.

## Purpose and ownership

Give the Play character a visible body that faces where it walks. After M30 a person walks, jumps and looks around the starter scene, but the character draws nothing: only the follow camera shows where it is. M31 adds the body and its facing on top of the delivered stages: colliders ([ADR-0025](../../../docs/decisions/ADR-0025-collision-authoring.md)), Play/Stop ([ADR-0026](../../../docs/decisions/ADR-0026-editor-play-stop.md)), input ([ADR-0027](../../../docs/decisions/ADR-0027-input-actions.md)), the character ([ADR-0028](../../../docs/decisions/ADR-0028-character-controller.md)), the follow camera ([ADR-0029](../../../docs/decisions/ADR-0029-character-camera.md)) and the starter scene with Play interpolation (ADR-0030).

[ROADMAP](../../../ROADMAP.md) owns the priority; [MILESTONES](../../../MILESTONES.md) owns stage order and dependencies; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [FEATURES](../../../FEATURES.md) owns F3401. This spec owns requirements, [plan](plan.md) owns execution and design boundaries, [tasks](tasks.md) owns atomic state/evidence and [research](research.md) owns source facts and the unselected options. Accepted contracts stay unless a specifically approved amendment changes them (ADR-0009, ADR-0013, ADR-0025, ADR-0026, ADR-0027, ADR-0028, ADR-0029, ADR-0030).

## Product approval source

ADR-0024 (2026-12-03) reserves M31 as character polish after M30; ADR-0030 section 7 (human: "Oui, M31 = modèle + orientation (Recommandé)", 2026-12-04) fixes its content as the character mesh and its facing, animation staying Phase 14. On 2026-12-05 (0033:T005) the human chose M31 as the next stage, before the deferred M23 (spotlights) and M25 (reference scene). MILESTONES M31's observable exit: "The character has a visible body that faces its walking direction."

## Requirements

- **R1 - A visible body.** The Play character draws a body that matches its capsule (radius and height, feet at the entity origin) in the editor's views, in edit mode and in Play, from the existing import and material paths or new content the human approves; it loads and saves with the scene without warnings it does not explain. Its source and form are T000 decisions.
- **R2 - Facing.** In Play the body turns toward the character's horizontal walking direction at a bounded rate, keeps its last facing when the character stops or is in the air without input, and is smooth at any display rate through the M30 display poses (ADR-0030 section 5); where facing lives (simulation state, Transform rotation or display only) is a T000 decision.
- **R3 - Rules unchanged.** The character's movement, collision and jump rules (ADR-0028), the follow camera's rules and obstruction (ADR-0029) and the Play interpolation (ADR-0030) are unchanged; the body never blocks the camera or the character itself.
- **R4 - The editor keeps its contracts.** Authoring, picking, gizmos, undo/redo, import, save/load, Play/Pause/Step/Stop with exact restore, capture and routing keep working with the body; no ImGui in testable logic.
- **R5 - Behavioral and live acceptance.** CPU-testable parts (the body's placement and size against the capsule, facing toward the walking direction, the turn rate, keeping the facing at rest, save/load, exact restore) are tested window-free; the real editor runs on real hardware with validation on and a person sees the body walk and turn on the starter scene, with full logs inspected. Record only measurements actually performed; a waived scenario is recorded as a waiver, not a pass.
- **R6 - Gated one-task execution and convergence.** T000 researches and obtains explicit human approval (a new ADR only if a technical decision needs one); T001-T003 implement only what T000 approved (T000 may re-split them preserving IDs and R1-R5); T004 proves acceptance; T005 converges and records the human's choice of the next stage (the deferred M23 or M25, or another approved stage) as a documentation-only handoff. Every `/next` executes one task (or an ADR-0015 light batch). No implementation before T000's delivery is verified.

## Architecture approval boundary

T000 presents, per decision area, the viable options against the then-current source, a recommendation, rejected alternatives, consequences, costs as unmeasured hypotheses and revisit criteria; the human approves each material choice before T001+. Areas (the research file holds source facts and unselected options): (1) the body's source (built-in shapes, a procedural capsule mesh, or a static CC0 character model with its licence and storage) and its material; (2) how the body attaches to the character (a MeshRenderer on the character root or a child entity, its scaling from the capsule's radius and height, what is saved); (3) facing (where it is computed and stored, the turn rate and whether it is authored, its interaction with the M30 display poses and with Stop's exact restore); (4) the body and the camera's obstruction cast, picking and gizmos on the character in edit mode; (5) the acceptance matrix, its regressions and whether any measurement is approved; (6) whether a gamepad is available for T004.

## Bounded non-goals

- No skeletal animation, skinning, blend trees or animation import (Phase 14); a static body only.
- No change to the character's movement rules, collision shape or the follow camera's rules beyond what R2 and an approved amendment need.
- No standalone game executable, packaging or runtime outside the editor's Play mode.
- No spotlights (M23) and no reference-scene capstone (M25), both deferred.
- No new asset format, importer or material model unless T000 obtains the human's approval for one.
- No audio, UI/HUD, gameplay rules, enemies, pickups or multiplayer.
- No implementation, prototype or code change before T000's approved delivery.

## Feature exit criteria

R1-R5 work end-to-end through the designs approved in T000; R5 behavioral and live acceptance with durable evidence and an applicable quality pass; Code vs Spec vs Plan vs Tasks/DoD convergence is recorded and all ordered tasks have verified native delivery. Observable exit (MILESTONES M31): the character has a visible body that faces its walking direction; no screenshot-only or code-reading substitute.
