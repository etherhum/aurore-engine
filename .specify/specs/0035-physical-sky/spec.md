# Spec: 0035 - Physical sky and sun (M32 / Phase 17a-sky)

Status: COMPLETE (2026-12-06, PR#209-PR#218; opened by 0035:T000 after M31's verified delivery; was DRAFT; T000 obtained the human's decisions, recorded as [ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md) (ACCEPTED): Hillaire 2020 lookup tables on the GPU with RHI additions (3D images, in-frame compute image writes, device-global atmosphere bindings, compute-job buffer output), physical light units with a manual EV100 exposure and scene format version 2 with a look-preserving migration, a camera froxel volume for aerial perspective, the environment rebuilt from the sky on change, the sun as the first directional light with a `sky` entry, the starter scene kept on its HDR image and a new generated sky scene for the acceptance, no measurement, the HDR target deferred to M33; T001-T003 re-split) — prepared by 0034:T005 after the human chose a nature and atmosphere block as the next goal (recorded in [ADR-0032](../../../docs/decisions/ADR-0032-nature-atmosphere-priority.md)): "Sky first, clouds 5th (Recommended)" and "Merge M25, defer M23 (Recommended)". Product scope is approved there; no design is. T000 is the research and human approval gate.

## Purpose and ownership

Give the scene a real sky: a sky computed from a sun direction and an atmosphere, a visible sun, the distance haze it causes on the scene and the light it casts, instead of only the fixed HDR image of M22. It is the first stage of the nature and atmosphere block (M32-M37, then the M25 nature reference scene as the capstone, ADR-0032); volumetric fog (M33), terrain (M34), vegetation (M35), volumetric clouds (M36) and particles (M37) build on it.

[ROADMAP](../../../ROADMAP.md) owns the priority; [MILESTONES](../../../MILESTONES.md) owns stage order and dependencies; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [FEATURES](../../../FEATURES.md) owns F3501. This spec owns requirements, [plan](plan.md) owns execution and design boundaries, [tasks](tasks.md) owns atomic state/evidence and [research](research.md) owns source facts and the unselected options. Accepted contracts stay unless a specifically approved amendment changes them (ADR-0009 scene format, ADR-0020 scene renderer, ADR-0021 material/texture caps, ADR-0023 HDR skylight, ADR-0026 Play/Stop).

## Product approval source

On 2026-12-05 (0034:T005) the human set the new goal: "a realistic atmosphere with nature type of scene. With a real skybox; sun, clouds (... volumetric ...), realistic dirt, plants, particles with volumetric atmosphere", and approved the block order "Sky first, clouds 5th (Recommended)" with M25 merged as the capstone and M23 deferred after the block (ADR-0032). MILESTONES M32's observable exit: "The scene has a physically based sky and sun that light it and haze the distance, set by the sun's direction."

## Requirements

- **R1 - A computed sky.** The editor's views draw a sky computed from an atmosphere model and the sun direction (blue overhead, horizon brightening, sunset colours at low sun), replacing or coexisting with the M22 HDR image background as T000 decides.
- **R2 - The sun.** A visible sun disc and the scene's directional light (the sun) agree: direction, and colour/intensity attenuated through the atmosphere; changing the sun direction updates the sky, the light and the shadows together.
- **R3 - Aerial perspective.** Distant scene geometry is hazed and tinted by the atmosphere between it and the camera, consistent with the sky.
- **R4 - Sky lighting.** The sky lights the scene (ambient diffuse and specular), so a low sun gives warm, dim light and a high sun bright, neutral light; how this reuses or extends the M22 environment lighting is a T000 decision.
- **R5 - Authoring and persistence.** The sun direction (or a time-of-day control) and the approved atmosphere settings are authored in the editor, undoable, saved and loaded with the scene, and work in Play; any scene-format change is a T000 decision under ADR-0009.
- **R6 - The editor keeps its contracts.** Picking, gizmos, undo/redo, import, save/load, Play/Pause/Step/Stop with exact restore, previews and thumbnails keep working; no ImGui in testable logic.
- **R7 - Behavioral and live acceptance.** CPU-testable parts (the atmosphere maths against reference values, sun/light coupling, serialization, authoring) are tested window-free; the real editor runs on real hardware with validation on and a person sees the sky change with the sun on the starter scene, with full logs inspected. Record only measurements actually performed; a waived scenario is recorded as a waiver, not a pass.
- **R8 - Gated one-task execution and convergence.** T000 researches and obtains explicit human approval (a new ADR for the technical design); T001+ implement only what T000 approved (T000 may re-split them preserving IDs and R1-R7); a live acceptance task proves it; the final task converges and prepares the M33 bundle as a documentation-only handoff. Every `/next` executes one task (or an ADR-0015 light batch). No implementation before T000's delivery is verified.

## Architecture approval boundary

T000 presents, per decision area, the viable options against the then-current source, a recommendation, rejected alternatives, consequences, costs as unmeasured hypotheses and revisit criteria; the human approves each material choice before T001+. Areas: (1) the atmosphere technique (precomputed lookup tables in the style of Hillaire 2020 or Bruneton 2008, or an analytic sky model) and where it runs (compute passes in the scene renderer, per frame or on change); (2) the sun: units (physical illuminance or the current relative intensity), how the directional light and the sky share one sun, the sun disc, and the exposure/tonemapping consequence (M22 kept intensity as the only brightness control); (3) aerial perspective: where it is applied (the lit forward shader, a volume lookup) and its interaction with transparency (none today) and the later M33 fog; (4) sky lighting: regenerating the M22 environment maps from the sky, blending with an HDR image, or a separate ambient term, and when it is rebuilt; (5) authoring and persistence: a scene-level atmosphere entry next to the environment (ADR-0023) or a component, a time-of-day control, the scene format change and old-scene loading; (6) the render-graph, RHI, shader and push-constant consequences (KI-0004: push constants are full) and any new module; (7) the acceptance matrix, its regressions and whether any measurement is approved.

## Approved design (0035:T000)

[ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md) is the approved design for every decision area above (areas 1-7: sections 1, 5, 3, 4, 6, 2 and 7 of the ADR). It changes the renderer, the RHI public API, the scene format (version 2 with a migration) and the light units; each was approved by the human, the version 1 conversion rule by the human's delegation. R1-R8 stand; R5's "any scene-format change" is version 2.

## Bounded non-goals

- No clouds (M36), volumetric fog or light shafts (M33), terrain (M34), vegetation (M35) or particles (M37).
- No night sky, moon, stars or weather.
- No global illumination beyond the approved sky lighting; no ray tracing.
- No automatic exposure unless T000 obtains the human's approval for it.
- No change to the character, camera, physics or Play rules.
- No implementation, prototype or code change before T000's approved delivery.

## Feature exit criteria

R1-R7 work end-to-end through the designs approved in T000; R7 behavioral and live acceptance with durable evidence and an applicable quality pass; Code vs Spec vs Plan vs Tasks/DoD convergence is recorded and all ordered tasks have verified native delivery. Observable exit (MILESTONES M32): the scene has a physically based sky and sun that light it and haze the distance, set by the sun's direction; no screenshot-only or code-reading substitute.
