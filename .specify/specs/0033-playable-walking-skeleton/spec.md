# Spec: 0033 - Playable walking skeleton (M30 / Phase 13f-walking-skeleton)

Status: COMPLETE (2026-12-05; full status history in Git)

## Purpose and ownership

Prove the playable-character block end to end: a person opens a starter scene in the editor, presses Play and walks, jumps and looks around it with the follow camera, on real hardware with clean logs. This is the sixth and last stage of the block (collision data, editor Play mode, input, character controller, camera, walking skeleton) and the project's vertical slice #5. It integrates what [0026](../0026-collision-authoring/spec.md) (colliders), [0029](../0029-editor-play-stop/spec.md) (Play/Stop, [ADR-0026](../../../docs/decisions/ADR-0026-editor-play-stop.md)), [0030](../0030-input-actions/spec.md) (actions, [ADR-0027](../../../docs/decisions/ADR-0027-input-actions.md)), [0031](../0031-character-controller/spec.md) (character, [ADR-0028](../../../docs/decisions/ADR-0028-character-controller.md)) and [0032](../0032-character-camera/spec.md) (follow camera, [ADR-0029](../../../docs/decisions/ADR-0029-character-camera.md)) delivered; it is expected to be mostly content and acceptance, with engine or editor changes only where integration shows a real gap that T000 gets approved.

[ROADMAP](../../../ROADMAP.md) owns the priority; [MILESTONES](../../../MILESTONES.md) owns stage order and dependencies; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [FEATURES](../../../FEATURES.md) owns F3301. This spec owns requirements, [plan](plan.md) owns execution and design boundaries, [tasks](tasks.md) owns atomic state/evidence and [research](research.md) owns source facts and the unselected options. Accepted contracts stay unless a specifically approved amendment changes them (ADR-0009, ADR-0013, ADR-0025, ADR-0026, ADR-0027, ADR-0028, ADR-0029).

## Product approval source

ADR-0024 (2026-12-03) schedules the playable walking skeleton as the sixth stage: walk, jump and look around a starter scene (floor and props) in Play, end to end, vertical slice #5; M30 includes the minimal reference-scene content it needs (a floor and a few props from the existing import and material paths). MILESTONES M30's observable exit: "A person walks, jumps and looks around the starter scene in the editor's Play mode; no screenshot-only or code-reading substitute." M30 needs M24 and M26-M29, all delivered or delivering. ADR-0024 leaves the order between M31 (character polish) and the deferred M23 (spotlights) and M25 (reference-scene capstone) to the human at M30's handoff (0033:T005).

## Requirements

- **R1 - A starter scene.** A committed scene in `projects/Sandbox` with a floor and a few props built from the existing import and material paths (imported meshes and/or the built-in cube with the Sandbox materials), colliders that match what is drawn, lighting and an environment, one Play character and one follow camera; it loads in the editor without warnings it does not explain. Its content and layout are T000 decisions.
- **R2 - End to end in Play.** In the editor's Play mode the person walks, jumps and looks around the starter scene through the follow camera, with the M28 character rules and the M29 camera rules unchanged; Stop restores the scene and the editor view exactly (ADR-0026).
- **R3 - Integration gaps closed, not hidden.** Anything the slice shows missing or broken in the delivered stages (for example a prop whose collider does not match its mesh, a material path that cannot be used for props, a camera or character edge on real content) is recorded; a fix within an approved contract is done in this feature, anything else goes to the human as an explicit decision (ADR amendment, deferral or debt entry), never silently.
- **R4 - The editor keeps its contracts.** Authoring, picking, gizmos, undo/redo, import, save/load, capture, routing, Pause/Step/Stop and the other editor behaviours keep working with the starter scene open; no ImGui in testable logic.
- **R5 - Behavioral and live acceptance.** CPU-testable parts (the committed scene loads, its bodies and character are eligible, a walk across it on the real physics backend reaches the intended places, the camera is chosen) are tested window-free. The real editor runs on real hardware with validation on and the person walks, jumps and looks around the starter scene, with full logs inspected. Record only measurements actually performed; a waived scenario is recorded as a waiver, not a pass.
- **R6 - Gated one-task execution and convergence.** T000 researches and obtains explicit human approval (a new ADR only if a technical decision needs one, otherwise the recorded answers); T001-T003 implement only what T000 approved (re-split by T000: T001 props, T001a scene, T002 simulation interpolation, T003 editor interpolated rendering); T004 proves acceptance; T005 converges, closes the playable-character block and records the human's choice of the next stage (M31 versus the deferred M23/M25) as a documentation-only handoff. Every `/next` executes one task (or an ADR-0015 light batch). No implementation before T000's delivery is verified.
- **R7 - Smooth motion in Play (added 2026-12-04 by the human's T000 answer, ADR-0030 section 5).** While Play runs, the view shows the character, the dynamic bodies and the follow camera blended between their last two tick states, so motion is smooth at any display rate; the simulation, its determinism, the saved scene and the exact restore are unchanged; paused or right after Step the view shows the exact tick state.

## Architecture approval boundary

T000 presents, per decision area, the viable options against the then-current source, a recommendation, rejected alternatives, consequences, costs as unmeasured hypotheses and revisit criteria; the human approves each material choice before T001+. Areas (the research file holds source facts and unselected options): (1) the starter scene's content and layout (a new scene versus growing the character course; which props, imported meshes or built-in boxes, which materials, the environment); (2) how props get colliders that match their meshes with the existing authoring (ADR-0025 shapes; no mesh colliders unless approved); (3) whether the editor should open the starter scene for a fresh project or by a menu entry (an editor behaviour change needs approval); (4) any engine or editor gap found during research and its disposition; (5) the acceptance matrix, its regressions and whether any measurement is approved; (6) whether a gamepad is available for T004.

## Bounded non-goals

- No character mesh, facing or animation (M31, Phase 14); interpolation is in scope only as R7 and ADR-0030 section 5 (moved from M31 by the human on 2026-12-04); no new character or camera rules beyond ADR-0028/0029/0030.
- No standalone game executable, packaging or runtime outside the editor's Play mode.
- No spotlights (M23, deferred) and no final reference-scene capstone (M25, deferred); only the minimal floor and props the slice needs.
- No new asset format, importer or material model; no mesh or convex-hull colliders. New content is limited to the four Poly Haven CC0 props approved in ADR-0030 section 2.
- No audio, UI/HUD, gameplay rules, enemies, pickups or multiplayer.
- No implementation, prototype or code change before T000's approved delivery.

## Feature exit criteria

R1-R5 and R7 work end-to-end through the designs approved in T000 (ADR-0030); R5 behavioral and live acceptance with durable evidence and an applicable quality pass; Code vs Spec vs Plan vs Tasks/DoD convergence is recorded and all ordered tasks have verified native delivery. Observable exit (MILESTONES M30): a person walks, jumps and looks around the starter scene in the editor's Play mode; no screenshot-only or code-reading substitute.
