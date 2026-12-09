# Spec: 0036 - Volumetric fog and light shafts (M33 / Phase 17b-fog)

Status: COMPLETE (2026-12-07, PR#219-PR#228: T000-T005 delivered, T005 converged M33 and prepared the 0037 M34 bundle; opened 2026-12-06 by 0036:T000 after M32's verified delivery; was DRAFT) — prepared by 0035:T005 from the approved M33 reservation of [ADR-0032](../../../docs/decisions/ADR-0032-nature-atmosphere-priority.md) (the nature and atmosphere block, order "Sky first, clouds 5th (Recommended)"). Product scope and order are approved there; no design is. T000 is the research and human approval gate.

## Purpose and ownership

Give the outdoor scene a volumetric atmosphere near the camera: fog that has density and depth, is lit by the sun and the sky, and shows light shafts where the sun passes geometry and casts shadow into it. It is the second stage of the nature and atmosphere block (M32-M37, then the M25 nature reference scene as the capstone, ADR-0032) and builds on M32's physical sky and sun ([ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md)); volumetric clouds (M36) and particles (M37) are expected to reuse what it decides.

[ROADMAP](../../../ROADMAP.md) owns the priority; [MILESTONES](../../../MILESTONES.md) owns stage order and dependencies; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [FEATURES](../../../FEATURES.md) owns F3601. This spec owns requirements, [plan](plan.md) owns execution and design boundaries, [tasks](tasks.md) owns atomic state/evidence and [research](research.md) owns source facts and the unselected options. Accepted contracts stay unless a specifically approved amendment changes them (ADR-0009 scene format, ADR-0020 scene renderer, ADR-0023 HDR skylight, ADR-0026 Play/Stop, ADR-0033 physical sky and sun).

## Product approval source

On 2026-12-05 (0034:T005) the human set the goal of the block: "a realistic atmosphere with nature type of scene. With a real skybox; sun, clouds (... volumetric ...), realistic dirt, plants, particles with volumetric atmosphere", and approved the block order with M33 as volumetric fog and light shafts (ADR-0032). ADR-0033 deferred the HDR colour target and any post pass to this stage ("Defer to M33 (Recommended)"). Observable exit (MILESTONES M33, fixed by this bundle): in the editor, the outdoor scene shows sunlit volumetric fog with visible light shafts behind occluders, consistent with the M32 sky and sun and changing with them.

## Requirements

- **R1 - Volumetric fog.** The scene has participating media near the camera (a height fog, a global density, or local volumes as T000 decides) that scatters and absorbs light, so geometry is hidden progressively by depth and density, consistent with the M32 aerial perspective where the two meet.
- **R2 - Lit by the sun and the sky.** The fog is lit by the M32 sun (its transmittance-attenuated colour) and by the sky's ambient, with a phase function giving forward scattering toward the sun; changing the sun changes the fog's colour and brightness together with the sky.
- **R3 - Light shafts.** The sun's cascaded shadows apply inside the fog, so occluders cast visible shafts and shadowed volumes are darker; whether point lights scatter in the fog is a T000 decision.
- **R4 - Stable image.** The fog does not flicker, band or swim visibly when the camera or the sun moves; whether this needs temporal filtering (history, reprojection, jitter), an HDR colour target or a post pass is a T000 decision (ADR-0033 deferred the HDR target here).
- **R5 - Authoring and persistence.** The approved fog settings are authored in the editor, undoable, saved and loaded with the scene, and work in Play; any scene-format change is a T000 decision under ADR-0009 (version 2 since ADR-0033).
- **R6 - The editor keeps its contracts.** Picking, gizmos, undo/redo, import, save/load, Play/Pause/Step/Stop with exact restore, previews and thumbnails keep working; scenes without fog, the M32 sky scene and the M22 HDR environment path look as before; no ImGui in testable logic.
- **R7 - Behavioral and live acceptance.** CPU-testable parts (the fog density and scattering maths against reference values, serialization, authoring) are tested window-free; the real editor runs on real hardware with validation on and a person sees the fog and the light shafts change with the sun, with full logs inspected. Record only measurements actually performed; a waived scenario is recorded as a waiver, not a pass.
- **R8 - Gated one-task execution and convergence.** T000 researches and obtains explicit human approval (a new ADR for the technical design); T001+ implement only what T000 approved (T000 may re-split them preserving IDs and R1-R7); a live acceptance task proves it; the final task converges and prepares the M34 bundle as a documentation-only handoff. Every `/next` executes one task (or an ADR-0015 light batch). No implementation before T000's delivery is verified.

## Architecture approval boundary

T000 presents, per decision area, the viable options against the then-current source, a recommendation, rejected alternatives, consequences, costs as unmeasured hypotheses and revisit criteria; the human approves each material choice before T001+. Areas: (1) the fog technique: a camera froxel volume with in-scattering and integration passes (Wronski 2014, Hillaire 2015), reuse or extension of the M32 aerial-perspective volume, or an analytic height fog with screen-space shafts; its resolution and range; (2) the media model: a global or height-exponential density, local fog volumes as entities, noise, and units shared with ADR-0033's atmosphere; (3) lighting inside the fog: the sun with its cascaded shadows, the sky ambient, point lights and the phase function; (4) image stability: temporal reprojection and jitter, history buffers, an HDR colour target and a post pass versus applying the fog in the forward lit shader as M32 does, and the consequence for the in-shader exposure and ACES (ADR-0023 section 7, ADR-0033); (5) authoring and persistence: a scene-level fog entry beside `sky` and `exposure`, or a component, and the scene-format consequence; (6) the render-graph, RHI, shader, set 0 binding and push-constant consequences (KI-0004: push constants are full) and any new module; (7) the acceptance matrix, its regressions and whether any measurement is approved.

## Bounded non-goals

- No volumetric clouds (M36), terrain (M34), vegetation (M35) or particles (M37).
- No weather (rain, snow); no night, moon or stars.
- No global illumination beyond the approved fog lighting; no ray tracing.
- No automatic exposure unless T000 obtains the human's approval for it.
- No change to the M32 sky model, the character, camera, physics or Play rules beyond what T000 approves.
- No implementation, prototype or code change before T000's approved delivery.

## Feature exit criteria

R1-R7 work end-to-end through the designs approved in T000; R7 behavioral and live acceptance with durable evidence and an applicable quality pass; Code vs Spec vs Plan vs Tasks/DoD convergence is recorded and all ordered tasks have verified native delivery. Observable exit (MILESTONES M33): the outdoor scene shows sunlit volumetric fog with visible light shafts behind occluders, consistent with the sky and sun and changing with them; no screenshot-only or code-reading substitute.
