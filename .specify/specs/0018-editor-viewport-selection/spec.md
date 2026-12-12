# Spec: 0018 - Editor viewport selection (M16 / Phase 11c)

Status: COMPLETE (2026-10-15) — product/architecture scope remains accepted in ADR-0017. T000-T007 terminal delivery is verified (T005-T007 through the one-time ADR-0015 close-out PR#93 and published `evidence-0018-T007`); full status history in Git)

## Purpose and ownership

Make the existing editor usable for selecting a visible object directly in its viewport, with one selection shared by Hierarchy, Inspector and transform gizmos, plus a usable first-launch dock layout. This is the first executable bundle in the approved scene-authoring/visual-quality sequence, after delivered M15 physics foundation and before the M17 authoring-essentials reservation.

[ROADMAP](../../../ROADMAP.md) owns the complete priority amendment; [MILESTONES](../../../MILESTONES.md) owns ordered stages/dependencies; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the selected checkpoint. This spec owns viewport requirements, [plan](plan.md) owns execution/design boundaries, [tasks](tasks.md) owns atomic state/evidence, and [research](research.md) owns source facts and future option analysis. [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the product-priority approval; it does not approve an unchosen picking architecture.

## T000 product approval receipt

- Date: **2026-10-13**.
- Source: the user's response to the preceding scene-authoring/visual-quality recommendation: **"Alright seems good to me, document all of this (roadmap, project status, ETC) so we can start work on it at the next /new and /next."** The identical duplicate message is one approval/request.
- Approved disposition: document the recommended product scope and ordered scene-authoring/visual-quality stages, make this first bounded feature recoverable in a fresh session, and retain actual human architecture gates before implementation. This invocation is documentation only.
- Not approved: a CPU or GPU picking mechanism, public API/data-model changes, retained CPU geometry or other memory ownership, asynchronous scheduling/readback policy, renderer/pass migration, new dependencies, or serialization changes. Prior editor/asset/physics approvals do not supply these decisions.
- T000 delivery is recorded in [tasks](tasks.md#atomic-tasks). Its declared release destination is not published proof; only actual local acceptance and verified native delivery qualify completion.

## Requirements

- **R1 — Visible-mesh left-click selection.** An unconsumed left click inside the displayed viewport image selects the single visible mesh entity hit at that location. The path must operate on the geometry actually drawn by the current opaque viewport, for both current procedural and imported meshes and their world transforms, without requiring or creating physics colliders. Selecting empty or nonrendered bounds is not a substitute for selecting mesh geometry. No hardcoded cube/sphere case, collider-only implementation, or special-case fallback can satisfy this requirement.
- **R2 — Depth and occlusion.** For overlapping current opaque geometry, choose the surface visible nearest the camera at the clicked location, not hierarchy order, draw order alone, or a hidden entity behind it. Account for current clipping, depth, projection, mesh index ranges, world/parent transforms and face-culling policy. T001 must establish the edge/tie and displayed-frame consistency contract, rather than claiming arbitrary CPU intersections and rendered pixel coverage are interchangeable. Transparent/alpha-tested/skinned geometry is outside this milestone.
- **R3 — One shared selection.** Hierarchy clicks and viewport picks update the same editor selection. Hierarchy highlight, Inspector contents and gizmo target converge to that entity without a second panel-owned selection or persistent mismatch. Hierarchy-selected entities without visible mesh geometry remain inspectable/manipulable under existing rules; they are not made viewport-pickable by inventing proxy geometry. Existing create/delete actions also use this selection.
- **R4 — Background deselection.** A valid left click on empty background inside the displayed image clears the shared selection, Hierarchy highlight and gizmo and shows the Inspector's no-selection state. An excluded click or invalid/unavailable/stale picking result is not a background hit and must not spuriously clear a newer selection.
- **R5 — Input ownership.** Gizmo hover/interaction, right-drag orbit, middle-drag pan and wheel zoom retain their existing controls and do not also select/deselect. Clicks on panel titles, dock tabs, resize handles, Inspector/Hierarchy/Scene widgets, menus/popups or other UI are excluded from viewport picking. A pointer entering the viewport during a gesture owned elsewhere must not become a pick. The click location is the image item, not just a hovered window or previous frame's hover flag.
- **R6 — Coordinates and frame safety.** Use the actual image rectangle and matching rendered extent/camera snapshot so DPI scaling, translated dock position, changed panel size and projection conventions do not offset picks or access out-of-range pixels. Safely handle first frame, hidden/collapsed/minimized/zero-area images, resize and image recreation; never use an old extent/frame as though it were current. The exact pixel-boundary and freshness policy is an explicit T001 decision to be tested, not a numeric default chosen in this bundle.
- **R7 — Entity and scene lifetime.** Selection and result application validate full entity index plus generation and current scene identity. Deleting the selected entity clears selection; slot reuse must not select the replacement. Successful scene replacement clears old selection and invalidates old requests even if the new scene happens to contain the same numeric handle. Failed load preserves the current scene's valid selection. Delayed/asynchronous results, if the chosen path has them, cannot resurrect deleted entities, cross a scene replacement, target an obsolete image/frame, or overwrite a newer Hierarchy/viewport/background selection. Never retain unsafe Registry/component/asset pointers across invalidation.
- **R8 — Fresh dock layout without user-layout loss.** A genuinely fresh editor settings state opens a usable docked workspace: a substantial visible Viewport plus accessible Hierarchy, Inspector and Scene save/load panel, with no first-frame collapse or overlapping floating-panel pile. Existing saved docking, sizes and user rearrangements survive launch/relaunch unchanged. Apply the initial arrangement only to the fresh state, not every frame or every launch. Exact ratios and initialization technique are not prescribed here; no automatic reset/migration or deletion of user settings is approved.
- **R9 — Behavioral and live acceptance.** Test actual selection/lifetime and coordinate/input boundaries as behavior, not source text, wiring, field defaults or documentation wording. Run the real editor GUI on real Vulkan hardware and inspect actual editor/Vulkan logs through pick/edit/delete/reload/resize/DPI/layout scenarios. Compilation, a window launch alone or screenshots without logs are not smoke/acceptance substitutes. Record any latency/resource measurements actually performed; do not present estimates or planned measurements as results.
- **R10 — Gated one-task execution and convergence.** T000 documents product approval; T001 researches and records explicit human architecture disposition; T002-T005 including decomposed T003a implement only accepted ADR-0017; T006 proves live acceptance; T007 converges and prepares the approved M17 bundle. Preserve original T000-T007 identities and all criteria; the accepted T003/T003a split yields nine ordered atomic tasks. Every `/next` executes one task, including T001 even when approval is received now. No T002 code occurs in T001; verified native delivery precedes successor readiness.

## Architecture approval boundary

T001 must compare viable CPU-geometry and GPU-visible-ID/readback approaches against the current source, resolve the GPU-only `MeshAsset` constraint, and present a concrete proposal with rejected alternatives and consequences. The human must explicitly approve the chosen mechanism and every consequential API/data model, memory/threading/module ownership, renderer/synchronization and dependency change before T002+. T001 must record the exact date, accepted/rejected scope and approval reference in the task ledger and reconcile plan/ADRs/task read sets. Product approval above is not that receipt.

Retain existing accepted contracts unless a specifically approved amendment changes them: [editor ADR-0010](../../../docs/decisions/ADR-0010-editor-architecture.md), [asset ADR-0011](../../../docs/decisions/ADR-0011-asset-identity.md), [RHI ADR-0003](../../../docs/decisions/ADR-0003-renderer-rhi-abstraction.md), [viewport synchronization ADR-0006](../../../docs/decisions/ADR-0006-render-graph-synchronization.md), [ECS ADR-0008](../../../docs/decisions/ADR-0008-ecs-storage.md) and [scene ADR-0009](../../../docs/decisions/ADR-0009-scene-serialization-hierarchy.md). No blanket RHI expansion or general render-graph bypass is approved.

2026-10-13 separate T001 architecture receipt: the human selected **Approve GPU
synchronous packet** and **Approve submitted-frame contract** after reviewing
the concrete proposal. [Accepted ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md)
owns exact bounded API/memory/transition/frame/texel/input/selection/lifetime
clauses and rejected alternatives; the [task receipt](tasks.md#t001-architecture-approval-receipt-2026-10-13)
owns exact source/date/scope. Costs remain unmeasured; physical compositor
scanout assurance is not part of the accepted submitted-frame contract.
Existing requirements/GUI acceptance remain, with T003/T003a scoped decomposition
preserving every original ID/criterion. T001 does not implement this design.


## Bounded non-goals

- No multi-select, marquee, selection outline requirement, editor Play/Stop or physics integration; imported visual meshes remain independent of collision authoring.
- No entity naming, duplicate, frame-selection or undo/redo here. These belong to **M17 / Phase 11d / reservation `0019-editor-authoring-essentials`**, including separate architecture gates and an explicit duplication/parent-child policy before implementation.
- No new import formats, richer glTF import, catalog/relaunch resolution, asset browser/drag placement, lit renderer, material/texture authoring, HDR/skylight, spotlights or collision-authoring implementation. Those remain ordered approved reservations in the global roadmap/index, not nonexistent linked feature bundles.
- No serialization of transient selection, picking requests/results or docking internals into scene files; no unrelated ECS/scene/physics redesign, renderer replacement, global hot reload or generalized acceleration/streaming framework.
- No mechanism-specific implementation, source/test/build/instruction changes or prototypes in T000. T001 is research/approval, not an implementation task.

## Feature exit criteria

R1-R8 work end-to-end through accepted ADR-0017; R9 behavioral/live GUI/full-log matrix and applicable quality pass with durable evidence; full Code vs Spec vs Plan vs Tasks/DoD convergence is recorded and all nine ordered tasks have verified delivery. T007 prepared the real 0019 bundle from approved M17 with its own research/human architecture task and no authoring code. No stage or future design approval was invented. This feature is COMPLETE (2026-10-15); documentary T000/T001 created no runnable picking improvement.
