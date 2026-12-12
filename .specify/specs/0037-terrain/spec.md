# Spec: 0037 - Terrain with layered dirt, grass and rock materials (M34 / Phase 17c-terrain)

Status: COMPLETE (2026-12-09, PR#229-PR#241: T000-T005 delivered, T005 converged M34 and prepared the 0038 M35 bundle; full status history in Git)

## Purpose and ownership

Give the outdoor scene real ground: a terrain surface with relief, covered by dirt, grass and rock materials that blend believably, that the character walks on and that the M32 sky and sun and the M33 fog light and surround. It is the third stage of the nature and atmosphere block (M32-M37, then the M25 nature reference scene as the capstone, ADR-0032), builds on M32's physical sky ([ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md)) and M33's volumetric fog and HDR post pass ([ADR-0034](../../../docs/decisions/ADR-0034-volumetric-fog-hdr-post.md)); M35 vegetation is expected to scatter plants over what it decides.

[ROADMAP](../../../ROADMAP.md) owns the priority; [MILESTONES](../../../MILESTONES.md) owns stage order and dependencies; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [FEATURES](../../../FEATURES.md) owns F3701. This spec owns requirements, [plan](plan.md) owns execution and design boundaries, [tasks](tasks.md) owns atomic state/evidence and [research](research.md) owns source facts and the unselected options. Accepted contracts stay unless a specifically approved amendment changes them (ADR-0009 scene format, ADR-0020 scene renderer, ADR-0021 materials and textures, ADR-0025, ADR-0028 and ADR-0029 collision, the character and its camera, ADR-0026 Play/Stop, ADR-0033 sky, ADR-0034 fog and post pass).

## Product approval source

On 2026-12-05 (0034:T005) the human set the goal of the block: "a realistic atmosphere with nature type of scene. With a real skybox; sun, clouds (... volumetric ...), realistic dirt, plants, particles with volumetric atmosphere", and approved the block order with M34 as terrain with layered dirt, grass and rock materials (ADR-0032), which also notes that real outdoor content needs licensed assets with recorded licences (CC0 recommended), approved per stage. Observable exit (MILESTONES M34, fixed by this bundle): in the editor an outdoor terrain with visible relief shows dirt, grass and rock blended by the approved rules under the M32 sky and the M33 fog, and the character walks on it in Play.

## Requirements

- **R1 - Terrain surface.** The scene can hold a terrain with relief (a height field, an imported mesh or another representation as T000 decides) large enough for an outdoor scene, drawn by the scene renderer with its lighting, the sun's cascaded shadows cast onto and by it, the sky ambient, the fog and the aerial perspective; its resolution and level of detail are T000 decisions.
- **R2 - Layered materials.** The terrain shows at least dirt, grass and rock, blended by rules T000 decides (painted weights, slope, height or a combination), without visible tiling repetition at the approved viewing distances and without stretching on steep slopes; the textures are licensed content with recorded licences (ADR-0032).
- **R3 - Collision.** The character stands, walks and jumps on the terrain and the follow camera's obstruction query sees it, consistent with what is drawn; the physics representation is a T000 decision.
- **R4 - Integration.** The terrain works with the M32 sky and sun, the M33 fog and post pass, picking, gizmos on other entities, previews and Play; whether the terrain itself is pickable or selectable is a T000 decision.
- **R5 - Authoring and persistence.** The approved terrain data and material settings are created or imported in the editor, undoable where edited, saved and loaded with the scene, and work in Play; any scene-format or asset-format change is a T000 decision under ADR-0009 (version 3 since ADR-0034).
- **R6 - The editor keeps its contracts.** Picking, gizmos, undo/redo, import, save/load, Play/Pause/Step/Stop with exact restore, previews and thumbnails keep working; scenes without terrain, the M32 sky scene, the M33 fog scene and the M22 HDR environment path look as before; no ImGui in testable logic.
- **R7 - Behavioral and live acceptance.** CPU-testable parts (the height data, normals, the blend rules, the collision shape, serialization, authoring) are tested window-free; the real editor runs on real hardware with validation on and a person sees the terrain, its materials and the character walking on it, with full logs inspected. Record only measurements actually performed; a waived scenario is recorded as a waiver, not a pass.
- **R8 - Gated one-task execution and convergence.** T000 researches and obtains explicit human approval (a new ADR for the technical design); T001+ implement only what T000 approved (T000 may re-split them preserving IDs and R1-R7); a live acceptance task proves it; the final task converges and prepares the M35 bundle as a documentation-only handoff. Every `/next` executes one task (or an ADR-0015 light batch). No implementation before T000's delivery is verified.

## Architecture approval boundary

T000 presents, per decision area, the viable options against the then-current source, a recommendation, rejected alternatives, consequences, costs as unmeasured hypotheses and revisit criteria; the human approves each material choice before T001+. Areas: (1) the representation: a regular height field as a component or asset, an imported mesh, or chunks; its size, resolution and level of detail (none, chunked, CDLOD, geometry clipmaps), and whether the vertices are generated on the CPU or displaced on the GPU; (2) the height data: its source (a 16-bit height image, generation, sculpting), its asset or scene format, and the RHI formats it needs (the RHI has no single-channel 16-bit or compressed formats); (3) the materials: a weight (splat) map, slope and height rules, height-based blending, triplanar projection on steep rock, tiling breakup, texture arrays versus the bindless table (1024 textures, 256 materials, KI-0010 caps) and the consequence for `MaterialParams` (64 B, the fifth hand-kept layout) and the lit shader; (4) collision: a Jolt height-field shape, a mesh shape or another, and the consequence for the public `physics::Shape` (box and sphere only), `ecs::Collider` and the scene format; (5) authoring: import only, procedural generation, or sculpt and paint brushes, and undo of large data; (6) the render-graph, RHI, shader, set 0 binding and push-constant consequences (KI-0004: push constants are full) and any new module; (7) content: which CC0 textures (Poly Haven, ambientCG) and their licence records, and a generated terrain scene; (8) the acceptance matrix, its regressions and whether any measurement is approved.

## Bounded non-goals

- No vegetation, grass blades or scattering (M35), clouds (M36), particles (M37) or the reference scene (M25).
- No water, rivers, roads, holes, caves or overhangs unless T000 obtains the human's approval for them.
- No world streaming, world partition, cooking or runtime terrain destruction; no erosion simulation unless T000 approves it.
- No change to the M32 sky, the M33 fog, the character, camera or Play rules beyond what T000 approves.
- No implementation, prototype or code change before T000's approved delivery.

## Feature exit criteria

R1-R7 work end-to-end through the designs approved in T000; R7 behavioral and live acceptance with durable evidence and an applicable quality pass; Code vs Spec vs Plan vs Tasks/DoD convergence is recorded and all ordered tasks have verified native delivery. Observable exit (MILESTONES M34): an outdoor terrain with visible relief shows dirt, grass and rock blended by the approved rules under the sky and the fog, and the character walks on it in Play; no screenshot-only or code-reading substitute.
