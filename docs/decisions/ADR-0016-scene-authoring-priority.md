# ADR-0016: Scene authoring and visual quality before the playable character

Status: ACCEPTED (2026-10-13) — product scope and execution priority only; unchosen implementation architecture remains gated.
Approval evidence: [0018:T000](../../.specify/specs/0018-editor-viewport-selection/tasks.md) records the user's acceptance of the proposed sequence and instruction: "Alright seems good to me, document all of this (roadmap, project status, ETC) so we can start work on it at the next /new and /next."
Amended by: [ADR-0024](ADR-0024-playable-character-priority.md) (2026-12-03): the playable-character block now precedes spotlights and the reference-scene capstone; the rest of this ADR stands. [ADR-0058](ADR-0058-spotlights.md) (2026-12-28): spotlights have shadows from the start, and item 7 is answered for their GPU layout.
Amends: [ADR-0013](ADR-0013-physics-foundation-integration.md)'s immediate-next-physics scheduling statement, not its delivered M15 API, threading, memory, lifetime, shape or timing contract. [ROADMAP](../../ROADMAP.md) owns the revised ordering; [MILESTONES](../../MILESTONES.md) owns active/reserved work-item mapping.

## Context

M15/Phase 13a is delivered with actual CPU/quality/live GPU acceptance and final convergence, supplemented by its verified [native closure receipt](https://github.com/etherhum/aurore-engine-archive/releases/tag/evidence-0015-T007). The editor can display a hardcoded imported mesh, select through the hierarchy and edit transforms/gizmos, but its viewport remains unlit and position-only. General asset discovery/relaunch resolution, user-facing import, richer mesh attributes, persistent materials/textures/lights, browser previews/placement, skylight and spotlights are not delivered editor capabilities.

The human prefers a scene that can be composed and visually inspected before implementing the playable character, and explicitly approves the preceding recommendation. This is new product priority, not evidence that missing functionality exists.

## Problem

Make that approval recoverable in a fresh session, schedule every requested capability and addition, and expose the first executable task without inventing renderer/public API/data-format decisions or reopening completed physics work.

## Options

- Keep the controller immediately next: follows the earlier 2026-10-12 priority, but leaves content authoring and editor visuals too limited for the desired reference scene.
- Insert bounded scene-authoring/visual-quality milestones before the controller: reuse delivered foundations while scheduling missing integration and persistence; selected.
- Build every import format, streaming/cook system, terrain and advanced GI first: broad unrelated scope; not selected.

## Decision

1. Execute viewport click selection/default layout, authoring essentials (names, duplicate, frame-selection, undo/redo), usable static import/project catalog, lit editor scene rendering, textured PBR material assets, visual asset browser/placement, HDR skylight/IBL, unshadowed spotlights, collision authoring and final persistent reference-scene acceptance before Phase 13b. Preserve the seven primary feature orderings; authoring/collision/reference additions are explicit bounded stages, not hidden scope.
2. Prefer self-contained glTF 2.0 GLB for static opaque models, retaining `.gltf` and the approved tinygltf/sidecar identity foundation. Initial ordinary material images are PNG/JPEG. Normal/roughness/metallic/AO data must remain linear; base colour uses sRGB; HDR environments require preserved floating-point radiance. Normals/UVs/tangents, mipmaps and stable scene asset/material/light resolution are real requirements, not inferred from existing position-only/RGBA8 loader support.
3. Reuse and integrate PBR/directional/point/directional-shadow capability already demonstrated in samples; do not duplicate a separate sample renderer or claim it already exists in the editor. Browser previews reuse the scene renderer. A visible sky alone is not environment illumination; skylight acceptance includes diffuse and roughness-dependent specular IBL.
4. Optional spot shadows, point shadows and editor Play/Stop physics preview remain separately gated follow-ons, not mandatory additions smuggled into controller readiness. Imported visible meshes do not automatically become collision shapes. Root-only/meter-dimensioned box/sphere and runtime-ID nonserialization contracts remain until an explicitly approved amendment supplies broader collision/preview/persistence behavior.
5. Use one persistent reference scene (floor, rocks/props, dielectric/metal and controlled lighting) incrementally; final import/place/edit/save/restart/reload must preserve authored content and references. Keep full real-hardware logs and acceptance where applicable. No screenshot, build or serializer test substitutes for the whole workflow.
6. Only M16/feature 0018 gets the complete active spec/plan/tasks/research bundle now. Its T000 delivers this approved documentation; the next `/next` verifies T000's linked native receipt and then executes T001's picking research/architecture-approval checkpoint. Future stage IDs/scope/exit conditions are reserved explicitly in the milestone queue; current-stage convergence prepares the next approved bundle before activation. No global first-unchecked selection or nonexistent-file handoff.
7. Product approval is not approval of CPU geometry retention versus GPU-ID/readback picking, public RHI changes, shared renderer ownership, asset catalog formats/import ownership, scene schema migrations, material/texture identity, undo storage/lifecycle, HDR resource processing, spotlight GPU layout, collision extension or physics preview ownership. Research and record the necessary scoped human decisions before those implementation tasks. Existing constitution, one-task invocation, exact-head CI/merge, durable evidence and ownership rules are unchanged.

## Consequences

The character controller remains the later playable physics vertical slice, not cancelled or replaced by falling boxes or a pretty scene. Bounded authoring work now has an approved priority; broad Phase 12b cooking/streaming/hot reload and Phase 17+ GI/ray tracing remain deferred. Additional public API/data-model changes will be deliberate feature decisions, not an implication of this scheduling ADR.

M15's committed prepublication snapshot is reconciled only from actual verified terminal evidence in this ordinary documentation task's PR. No extra M15 closure PR, direct main bookkeeping or repeated physics implementation is needed. This task changes no engine source or renderer behavior and creates no new runnable demo.

## Rejected alternatives

Silent roadmap reordering, treating samples as editor integration, physics-collider-only viewport picking, a sky image masquerading as IBL, RGBA8/sRGB decoding masquerading as HDR/linear data maps, runtime GPU IDs/pointers persisted as asset identity, and one unreviewable implementation task for the entire block are excluded.

## Future reconsideration criteria

Revisit priorities only for explicit human product direction or measured constraints. Expand formats, streaming/cooking, shadows, physics preview or advanced rendering only for a concrete approved need. Do not infer new architecture approval or skip an incomplete gate from this precedent.
