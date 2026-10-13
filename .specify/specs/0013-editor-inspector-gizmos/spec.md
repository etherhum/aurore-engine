# Spec: 0013 - Editor Inspector & Gizmos (Phase 11b: component property editing, transform gizmos, hierarchy editing)

Status: APPROVED (2026-09-14); COMPLETE — historical implementation and closure per tasks.md; reconciled 2026-10-06.

## Approved scope addition (recorded 2026-10-06)

Tasks.md T004b records human approval on 2026-09-15 for a viewport orbit
camera: right-drag orbit, middle-drag pan, wheel zoom, viewport-hover
gated, with no fly/WASD mode. It also records the additive
`engine/platform` scroll-input APIs and `WM_MOUSEWHEEL` handler.
This dated propagation preserves that existing approval rather than
inventing one today; the original design omitted camera controls.
R6's named RHI/render-graph/ECS/scene exclusions remain unchanged.

## Summary

Complete the "create/edit/save a scene" vertical slice `ROADMAP.md` has
targeted since Phase 9's inception: add an **inspector panel** (edits
the selected entity's `Transform` via ImGui widgets), **viewport
gizmos** (translate/rotate/scale handles via ImGuizmo, human-approved
new dependency), and **hierarchy editing** (create/delete entities,
drag-and-drop reparenting) to M12's editor shell. This is `ROADMAP.md`'s
Phase 11b, the second half of the Phase 11 split M12 introduced.

## Motivation

M12 shipped a real, working editor shell - a viewport, a read-only
hierarchy, and load/save - but deliberately deferred all *editing*
capability ("Phase 11b's territory," per M12's spec.md non-goals). A
scene can currently be viewed and persisted, but not authored: there is
no way to create a new entity, move one via the viewport, tweak its
properties, or reorganize the hierarchy. This milestone closes that
gap, completing the vertical slice.

## Requirements

- R1: An **inspector panel** displays the currently-selected entity's
  (from M12's hierarchy panel selection state) registered components,
  with editable widgets for `Transform` (position/scale via
  `ImGui::DragFloat3`, rotation via a quaternion-to-Euler-and-back
  conversion, research.md Question 2) - a hand-written per-component
  `draw_inspector` function + an explicit registry, mirroring M11's
  serialization-registry pattern structurally (a separate registry, not
  a shared one - research.md Question 2).
- R2: **Viewport gizmos** (ImGuizmo, human-approved new dependency):
  when an entity is selected, a translate/rotate/scale gizmo is drawn
  over the viewport at that entity's current world position; dragging
  it updates the entity's `Transform` (converting the gizmo's world-
  space result back to the parent-relative local space if the entity
  has a `Parent`, research.md Question 4). A keyboard shortcut or small
  toolbar toggles between translate/rotate/scale modes (mirrors
  ImGuizmo's own documented example pattern).
- R3: **Entity creation**: a "Create Entity" action (button/menu item)
  in the hierarchy panel creates a new entity with a default `Transform`
  (and no other components) as a root, or as a child of the currently
  selected entity if one is selected.
- R4: **Entity deletion**: a "Delete" action (context menu or keyboard)
  on a hierarchy row destroys that entity (and, per M11's `Registry`
  semantics, its component data) - if it has children, they are
  reparented to the deleted entity's own parent (or become roots if it
  had none), not silently orphaned/destroyed alongside it (a
  deliberate, documented choice - see "Open questions").
- R5: **Drag-and-drop reparenting**: dragging one hierarchy row onto
  another calls `Scene::set_parent` to reparent it (`ImGui::TreeNode`'s
  standard `BeginDragDropSource`/`Target` APIs - no new engine-level
  capability, `Scene::set_parent` already exists and already handles
  re-parenting correctly, M11).
- R6: No new public API added to `engine/rhi` (the abstract interface),
  `engine/render_graph`, `engine/ecs`, or `engine/scene` - all of R1-R5
  are `editor/`-local inspector/gizmo/hierarchy code using existing
  M10/M11 APIs (`Registry::create`/`destroy`/`emplace`,
  `Scene::set_parent`/`clear_parent`). The separately approved camera
  addition also changes `engine/platform` scroll-input APIs, outside
  this exclusion list (tasks.md T004b, approved 2026-09-15).
- R7: Manual verification on real hardware: create an entity, select
  it, edit its `Transform` via the inspector, manipulate it via a
  gizmo, reparent it via drag-and-drop, delete it (with children
  correctly reparented, not orphaned/destroyed), save, and reload -
  all through the UI, zero Vulkan validation warnings (mirrors M12's
  real-hardware verification precedent). No unit tests are required
  for ImGui/ImGuizmo panel interaction itself (not meaningfully
  unit-testable/CI-runnable, mirrors M12 R9's identical framing) -
  any genuinely pure, CPU-only helper (e.g. the world-to-local
  matrix conversion in research.md Question 4, if factored into a
  standalone function) should still be unit-tested per this project's
  general testing philosophy.
- R8: Viewport-hover-gated orbit/pan/zoom camera controls as approved in
  tasks.md T004b; right-drag orbits, middle-drag pans, wheel zooms. Input
  over other editor panels must not move the camera; no fly/WASD mode.

## Architecture decisions requiring human approval

Three decisions in this spec are gated per AGENTS.md Section 7 /
Constitution Section 7 and were confirmed by the human before
implementation began:

1. **Gizmo library: ImGuizmo via vcpkg** - a new dependency (depends
   only on `imgui`, already present since M12). See research.md
   Question 1. The human noted this is the choice "for now" - a custom
   gizmo implementation remains a possible future reconsideration, not
   ruled out permanently.
2. **Inspector architecture: hand-written per-component
   `draw_inspector` functions + an explicit registry**, structurally
   separate from M11's serialization registry, not a reflection system.
   See research.md Question 2.
3. **Scope: entity create/delete/reparent included in this milestone**
   (not deferred to a further Phase 11c) - completes `ROADMAP.md`'s
   long-standing "create/edit/save a scene" vertical slice. See
   research.md Question 3.

## Non-goals (explicitly out of scope for this spec)

- **`MeshRenderer` inspector/creation UI** - no asset-UUID system
  exists yet (Phase 12); the inspector edits `Transform` only this
  milestone, matching M11's identical `MeshRenderer`-serialization
  exclusion for the same underlying reason.
- **Undo/redo** - a real, substantial feature or a genuine editing
  workflow, explicitly out of scope; entity creation/deletion/edits are
  immediate and permanent within a session (until the next load).
- **Multi-entity selection/editing** - the inspector/gizmo operate on
  exactly one selected entity, matching M12's hierarchy panel's
  existing single-selection model.
- **Renaming entities** - entities have no `Name` component yet (still
  displayed as "Entity N" per M12); adding one is a small, real, but
  separate feature not required for this milestone's vertical-slice
  goal, and would itself need a serialization-registry entry (M11) -
  flagged as a natural near-future addition, not built here.
- **A generic reflection/introspection system** - research.md Question
  2's explicit non-goal, the third consecutive milestone (M10, M11, M12)
  to reconfirm this.
- **Multi-viewport / multiple simultaneous cameras** - unchanged from
  M12's identical non-goal.
- **Any changes to `engine/rhi`'s abstract interface,
  `engine/render_graph`, `engine/ecs`, or `engine/scene`'s public APIs**
  - R6 makes this an explicit non-goal.

## Open questions

- **Deleted entity's children: reparent to grandparent, or destroy
  recursively?** Recommendation (not requiring further human decision,
  consistent with AGENTS.md's "research before asking" rule):
  reparent to the deleted entity's own parent (or make them roots),
  per R4 - destroying an entire subtree because one entity in the
  middle was deleted would be surprising/destructive UX with no
  corresponding "undo" safety net (an explicit non-goal here), and no
  researched editor (Unity, Unreal, Godot) recursively destroys
  children on a single-entity delete by default.
- Everything else (inspector widget layout, gizmo mode-toggle
  shortcut, drag-and-drop visual feedback) is a research-backed/
  ImGui-precedented recommendation the architect is comfortable
  defending without further human input, per AGENTS.md Section 8.

## Acceptance criteria

- Inspector panel shows and allows editing the selected entity's
  `Transform` (R1).
- Viewport gizmos (translate/rotate/scale) correctly manipulate the
  selected entity's `Transform`, correctly accounting for a non-root
  entity's parent transform (R2).
- Entities can be created (as root or child of selection), deleted
  (with children correctly reparented, not orphaned/destroyed), and
  reparented via hierarchy drag-and-drop (R3, R4, R5).
- No new public API added to `engine/rhi` (abstract), `engine/
  render_graph`, `engine/ecs`, or `engine/scene` (R6) - a convergence
  check.
- Real-hardware manual verification of the full create/edit/save/reload
  workflow through the UI, zero Vulkan validation warnings (R7).
- `PROJECT_STATUS.md`, `FEATURES.md`, `MILESTONES.md` updated per
  AGENTS.md Section 4 once implementation and convergence are complete.

## Future reconsideration criteria

- **Revisit ImGuizmo vs. a custom gizmo implementation:** if ImGuizmo's
  documented limitations (non-standard camera/projection edge cases,
  per its own issue tracker) become a concrete blocker for this
  project's actual camera/rendering model - not yet the case.
- **Revisit hand-written per-component inspector functions:** once the
  registered-component surface grows large enough that per-component
  inspector code becomes a measured maintenance burden - the fourth
  time this exact reflection question would need re-raising (after
  M10, M11, this spec), a real signal if it ever happens.
- **Revisit deferring `Name`/multi-selection/undo-redo:** once a
  concrete milestone (e.g. a real content-creation session for a
  shippable game) surfaces a genuine need for any of them.
