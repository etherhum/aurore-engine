# Plan: 0013 - Editor Inspector & Gizmos (Phase 11b: component property editing, transform gizmos, hierarchy editing)

Status: APPROVED (2026-09-14); COMPLETE — historical implementation and closure per tasks.md; reconciled 2026-10-06.

## Approved scope addition (recorded 2026-10-06)

Original layout assumed all work was editor-local. Tasks.md T004b records
human approval on 2026-09-15 for viewport orbit/pan/zoom and additive
platform scroll input. This plan propagates that approval without
claiming an earlier camera design existed.

**Read `research.md` and `spec.md` first** - this plan implements
research.md's recommendations: ImGuizmo via vcpkg (Question 1), a
hand-written per-component inspector registry structurally separate
from M11's serialization registry (Question 2), including hierarchy
editing in this milestone (Question 3), and manipulating
`WorldTransform` with a parent-relative write-back conversion
(Question 4).

## Architecture approval gate (resolved)

Three independent confirmations were required before implementation,
all spelled out in spec.md's "Architecture decisions requiring human
approval" section - **all confirmed by the human on 2026-09-14:**

1. **Gizmo library:** ImGuizmo via vcpkg (depends only on `imgui`,
   already present).
2. **Inspector architecture:** hand-written per-component
   `draw_inspector` functions + an explicit registry, structurally
   separate from M11's serialization registry.
3. **Scope:** entity create/delete/reparent included in this milestone.

## Dependency addition

Add `imguizmo` to `vcpkg.json`:

```json
"imguizmo"
```

No features to select (the port has none). No other dependency
changes.

## Module/executable layout

Inspector/gizmo/hierarchy logic lives in `editor/`; the approved camera
addition also changes `engine/platform` input (spec.md R8, tasks.md T004b).
R6's named RHI/render-graph/ECS/scene boundaries remain unchanged.
New/changed files:

- `engine/platform` input headers/implementation: add per-frame
  `mouse_scroll_delta()`/`on_mouse_scroll()`, reset in `begin_frame()`,
  and `WM_MOUSEWHEEL` handling in `win32_window.cpp` (approved T004b).
- `editor/main.cpp`: file-local `OrbitCameraState{target, yaw, pitch,
  distance}` is authoritative; right-drag orbit, middle-drag pan, wheel
  zoom. Keep the delivered human-confirmed "grab the world" directions.
- `editor/viewport_panel.hpp`/`.cpp`: expose viewport hover state for
  camera input, following existing one-frame-latency panel-size state;
  Inspector/Hierarchy/Scene interaction does not move the camera.

- `editor/CMakeLists.txt` - add `imguizmo::imguizmo` (or the vcpkg
  port's actual exported target name, confirmed during T002) to
  `aurore_editor`'s link libraries.
- `editor/inspector_panel.hpp`/`.cpp` (new) - the inspector registry
  (`ComponentInspectorEntry{name, has, draw}`, structurally parallel to
  but a separate type from `engine/scene/component_serialization.hpp`'s
  `ComponentTypeEntry` - R1) and `draw_inspector_panel(scene::Scene&,
  ecs::Entity selected)`. `Transform`'s `draw` function: `ImGui::
  DragFloat3` for position/scale; rotation via `glm::eulerAngles`/
  `glm::quat(glm::vec3(...))` conversion (degrees for display, mirrors
  ImGuizmo's own `DecomposeMatrixToComponents`/
  `RecomposeMatrixFromComponents` convention of "Euler degrees are more
  suitable for human editing" - research.md Question 2).
- `editor/gizmo.hpp`/`.cpp` (new) - `draw_viewport_gizmo(scene::Scene&,
  ecs::Entity selected, const core::Mat4& view, const core::Mat4&
  projection, const ViewportPanel& viewport)`: calls
  `ImGuizmo::BeginFrame()` (once per frame, immediately after `ImGui::
  NewFrame()` - T002's existing per-frame flow), `ImGuizmo::SetDrawlist()`
  redirected into the viewport panel's own window (so the gizmo draws
  correctly positioned within the docked panel, not the whole screen -
  ImGuizmo's documented pattern for "gizmo inside a specific ImGui
  window"), `ImGuizmo::SetRect(...)` matching the viewport panel's
  screen-space rectangle, then `ImGuizmo::Manipulate(view, projection,
  operation, ImGuizmo::WORLD, world_matrix, ...)` operating on the
  selected entity's current `WorldTransform` (read fresh each frame,
  after `propagate_world_transforms()`). On a detected change
  (`ImGuizmo::IsUsing()`), converts `world_matrix` back to the entity's
  local `Transform` (research.md Question 4:
  `local = inverse(parent_world) * new_world` if the entity has a
  `Parent`, otherwise `local = new_world` directly) via
  `glm::decompose()` (already part of the `glm` dependency, no new
  library needed for this specific step) and writes the result into
  the entity's `Transform` component.
- `editor/hierarchy_panel.cpp` (M12, extended) - add: a "Create Entity"
  button/menu (R3, `Registry::create()` + `Registry::emplace<Transform>()`
  + `Scene::set_parent()` if a selection exists), a right-click context
  menu with "Delete" (R4), and `ImGui::BeginDragDropSource()`/
  `BeginDragDropTarget()`/`AcceptDragDropPayload()` wired to
  `Scene::set_parent()` on drop (R5) - all using already-public M10/M11
  APIs, no `engine/ecs`/`engine/scene` changes.
- `editor/main.cpp` - wires the new panels into the per-frame flow
  (draw inspector panel and viewport gizmo alongside T003/T004's
  existing viewport/hierarchy panels; the gizmo must be drawn as part
  of the same ImGui frame, inside/after the viewport panel's `ImGui::
  Begin("Viewport")`/`End()` block per ImGuizmo's documented
  `SetDrawlist()` requirement).

## Entity-deletion child-reparenting algorithm (R4)

```
delete_entity(Scene& scene, Entity e):
    if scene.registry().has<Parent>(e):
        grandparent = scene.registry().get<Parent>(e).parent
    else:
        grandparent = kNullEntity  # e was a root

    if scene.registry().has<Children>(e):
        for child in scene.registry().get<Children>(e).children (a copy,
                     not a live reference - set_parent/clear_parent
                     below mutate the same Children list mid-iteration
                     otherwise):
            if grandparent valid:
                scene.set_parent(child, grandparent)
            else:
                scene.clear_parent(child)  # child becomes a root

    scene.clear_parent(e)  # detach e from its own parent's Children first
    scene.registry().destroy(e)
```

This is `editor/`-local logic built entirely on M11's already-public
`Scene::set_parent`/`clear_parent` and M10's `Registry::destroy` - no
new engine-level capability (R6).

## Testing strategy

Per spec.md R7, ImGui/ImGuizmo panel interaction is not meaningfully
unit-testable (mirrors M12 R9's identical framing). The one genuinely
pure, CPU-only piece of new logic - the parent-relative world-to-local
matrix conversion (research.md Question 4) - should be factored into a
standalone, unit-testable function if practical (e.g. `Transform
world_to_local(const core::Mat4& new_world, const core::Mat4&
parent_world)`) and unit-tested per this project's general testing
philosophy (not a hard requirement if it turns out awkward to isolate
from ImGuizmo's own matrix-decomposition helpers - a judgment call for
implementation).

Verification is real-hardware-run-based otherwise (rebuild success,
zero Vulkan validation warnings, a full manual create/edit/gizmo/
reparent/delete/save/reload session), mirroring M12's precedent
exactly.

## Risks / open watch-items during implementation

- **Confirm ImGuizmo's exported vcpkg CMake target name** during T002
  (likely `imguizmo::imguizmo`, following the project's existing
  `imgui::imgui` naming precedent, but not yet verified against the
  actual port - a small, expected implementation-detail confirmation,
  not an architecture question).
- **Gizmo `SetRect`/`SetDrawlist` must track the viewport panel's own
  screen position/size** (not the whole application window) - get this
  wrong and the gizmo will render in the wrong place or respond to
  input events belonging to a different panel; verify carefully during
  T003's viewport-gizmo integration.
- **Scope discipline:** no `MeshRenderder`/asset inspector, no undo/
  redo, no multi-selection, no entity renaming, no reflection system -
  all explicit non-goals in spec.md; treat any of these feeling "easy
  to just add while I'm in here" as a scope-creep signal (AGENTS.md
  Section 9), not an opportunity.

## Task breakdown

See `tasks.md`.
