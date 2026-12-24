# ADR-0010: Separate ImGui editor and explicit inspector registry

Status: ACCEPTED (original decisions: 2026-09-11 and 2026-09-14)
Amended: 2026-12-24 — [ADR-0054](ADR-0054-editor-interface.md): an interface framework of our own in stages, one view, a table of fields for the inspector, several selected entities.
Recorded: 2026-10-06 — retrospective indexing authorized by the current
architectural-audit maintenance request; no reapproval or new editor scope.
Approval evidence: [0012 spec](../../.specify/specs/0012-editor-shell/spec.md#architecture-decisions-requiring-human-approval)
and [0012 tasks T001/T003](../../.specify/specs/0012-editor-shell/tasks.md)
(2026-09-11); [0013 spec](../../.specify/specs/0013-editor-inspector-gizmos/spec.md#architecture-decisions-requiring-human-approval)
and [0013 tasks T001](../../.specify/specs/0013-editor-inspector-gizmos/tasks.md)
(2026-09-14). The camera addition's separate approval is recorded in
0013 tasks T004b (2026-09-15), not inferred from the original spec.
Amended: 2026-10-09 — approved 0016 audit reconciliation corrects the
viewport graph claim and records the bounded exception/provenance below;
no renderer scheduling or public API change.
Amended: 2026-10-13 — explicit [0018:T001 human receipt](../../.specify/specs/0018-editor-viewport-selection/tasks.md#t001-architecture-approval-receipt-2026-10-13)
accepts [ADR-0017](ADR-0017-viewport-picking.md)'s bounded full-handle GPU IDs,
synchronous readback, logical submitted-frame/texel/input policies and one
editor-local main-owned selection/scene-epoch authority. No implementation,
GPU acceptance, serialization change or new toolkit dependency is claimed.

## Context and problem

Build an interactive scene authoring tool above the delivered engine
rather than embedding edit/play behavior into gameplay. Choose UI/gizmo
dependencies and component-inspector extensibility while retaining narrow
engine interfaces.

## Decision

- `editor/` is a separate executable consuming `aurore_engine`, not an
  engine runtime mode. Dear ImGui with docking and Win32/Vulkan bindings
  is the UI toolkit. Phase 11a delivered viewport/hierarchy/save-load;
  Phase 11b delivered inspector/gizmos/create-delete-reparent, through
  feature bundles [0012](../../.specify/specs/0012-editor-shell/) and
  [0013](../../.specify/specs/0013-editor-inspector-gizmos/).
- The viewport owns offscreen color/depth images and registers its color
  view with ImGui. Actual scene rendering uses **direct CommandList
  recording and manual image transitions**, not the render graph; the
  Device callback renders the viewport before the ImGui draw pass.
  [ADR-0006](ADR-0006-render-graph-synchronization.md) owns this bounded
  synchronization exception and its revisit criteria.
- The missing offscreen-color capability was separately human-approved
  on 2026-09-11 in 0012 T003: `CommandList::begin_offscreen_rendering`.
  This is the bounded RHI addition, not authorization for arbitrary API
  expansion or a general graph-bypass policy.
- Dear ImGui's Vulkan backend needs native handles. The isolated
  `aurore::rhi::vulkan` bridge is tool-only backend integration; the
  backend-agnostic RHI and engine/gameplay contracts remain free of
  Vulkan types ([ADR-0003](ADR-0003-renderer-rhi-abstraction.md)).
- Inspectors are hand-written per-component draw functions in an
  editor-local explicit registry, **separate** from scene serialization.
  There is no shared reflection system. Current inspection edits
  `Transform`; this record does not add asset/material inspector scope.
- ImGuizmo is the approved transform gizmo dependency **for now**, not a
  permanent rejection of custom gizmos. World-space edits convert back
  into local space for parented entities. Hierarchy changes use the Scene
  API; deleting a selected entity reparents its children to its parent
  (or roots), rather than recursively deleting the subtree.
- The approved M16 extension is defined solely by
  [ADR-0017](ADR-0017-viewport-picking.md): T003a implements color/depth plus one unsigned ID
  attachment in the same draw; main-owned selection with generation/scene
  identity; synchronous read-before-overwrite on the last submitted logical
  viewport frame, not physical compositor scanout. Preserve current controls,
  explicit unavailable-versus-background behavior and saved docking. This is
  a scoped expansion of the retained viewport exception, not a blanket bypass.
  T004 still owns image-click/input integration and T006 complete live GUI/DPI
  acceptance; the implementation does not imply those future scenarios passed.

As-built sources: [editor target](../../editor/CMakeLists.txt),
[viewport](../../editor/viewport_panel.cpp),
the native bridge `vulkan_native_handles.hpp` (removed by 0047:T013, when
the editor moved to its RHI UI renderer, ADR-0047 Decision 3),
[inspector registry](../../editor/inspector_panel.cpp),
[gizmo](../../editor/gizmo.cpp), and
[hierarchy panel](../../editor/hierarchy_panel.cpp).
Historical UI evidence stays in [0012 tasks](../../.specify/specs/0012-editor-shell/tasks.md)
and [0013 tasks](../../.specify/specs/0013-editor-inspector-gizmos/tasks.md);
this record makes no new live-verification claim.

### Viewport deviation and approval boundary

[0012's original spec R2](../../.specify/specs/0012-editor-shell/spec.md) and
[plan](../../.specify/specs/0012-editor-shell/plan.md) described rendering
through the existing graph. [T003's dated as-built note](../../.specify/specs/0012-editor-shell/tasks.md)
instead explicitly records the single-pass bypass, the approved offscreen
RHI entry point, format correction, and idle wait needed for safe resize.
[Viewport recording](../../editor/viewport_panel.cpp) and
[editor frame/teardown](../../editor/main.cpp) match that note.

The historical approval wording establishes the new RHI capability, not
separate approval of the bypass as a durable general architecture rule.
No separate historical bypass approval is reachable in those records;
that provenance remains unestablished, rather than invented from the
as-built note or closure. On **2026-10-09**, after being presented with
conserving this bounded path versus leaving the discrepancy open, the human
selected **“Conserver et documenter”** in the audit-maintenance conversation.
This is current approval to retain direct recording for this simple
viewport, not retrospective approval or a general graph-bypass policy.
The accepted editor/toolkit/inspector decisions above are unchanged.
Expanding or migrating viewport synchronization still requires a concrete,
human-approved boundary decision; no implementation change is scheduled.

**Closed (2026-12-19):** [ADR-0044](ADR-0044-graph-frame-pipeline.md) Decision 2
is that decision. Since 0045:T002 both views render through the graph.

## Consequences and rejected alternatives

A standalone tool keeps UI/tool dependencies out of gameplay execution.
Explicit serializers and inspectors can evolve independently, at the cost
of intentional per-component registration. A generic reflection framework,
edit/play runtime integration, and a custom gizmo implementation were not
adopted for these approved slices. Single-window/single-scene operation
and text-path save/load remain accepted bounds
([KI-0009](../known-issues.md#ki-0009--editor-working-scope)).

## Future reconsideration criteria

Revisit native integration when a second RHI backend is actually needed;
do not expose Vulkan in generic contracts to anticipate it. Revisit toolkit,
gizmos, registry design, or editor process boundaries only when concrete
authoring requirements demonstrate a gap. Picking, undo/redo, multi-select,
renaming, asset browsing, and edit/play are product scope to schedule in
[ROADMAP](../../ROADMAP.md) / [FEATURES](../../FEATURES.md), not automatically
technical debt or newly approved work.

Revisit the viewport exception when postprocessing or multiple dependent
offscreen passes are required, or graph/frame orchestration changes. Keep
exactly one transition owner and an explicit attachment-to-ImGui-sampling
handoff; a graph migration must remove the corresponding manual barriers,
not layer new ones on top. Cache/GPU teardown ownership is indexed in
[ADR-0003](ADR-0003-renderer-rhi-abstraction.md#resource-ownership-and-teardown).


## Amendment (2026-10-15): editor-local entity operations, history and input gating

Accepted by [ADR-0018](ADR-0018-editor-authoring-essentials.md) (0019:T000 human receipt). The editor gains editor-local `entity_ops` (snapshot capture/instantiate, create/delete/duplicate), `EditHistory` (undo/redo with value and snapshot entries, handle rewrite on restore, bounded) and `frame_selection`, all owned by Main beside the single `SelectionState`; none enters generic engine APIs. Editor shortcuts (`T/E/R`, `Escape`, `Ctrl+Z/Y/D`, `F`) are ignored while an ImGui text field, active item, popup or gizmo interaction owns input. The explicit inspector registry stays; renaming now exists as an Inspector field outside it. Multi-select, persistent history and a general command framework remain unapproved.

## Amendment (2026-10-15): editor menu bar, project argument and import action

Accepted by [ADR-0019](ADR-0019-project-assets-static-import.md) (0020:T000 human receipt). The editor gains a main menu bar (File: Import Mesh…, Load Scene…, Save Scene, Save Scene As…, Quit; Edit: Undo, Redo, Duplicate, Frame Selected) that calls the same operations as today's buttons and shortcuts under the existing input gating; the optional `--project <dir>` argument (default: the committed `projects/Sandbox` project) selecting one project per process; editor-local `asset_import`/`asset_resolution` code and a Scene-panel status text (last import result, unresolved mesh reference count). Generic engine APIs stay free of editor concepts. No implementation exists at the time of this amendment (0020:T002b, T003, T003a).

### As-built note (0020:T002b, 2026-10-16; no clause changed)

The File/Edit menu bar is implemented without Import Mesh… (0020:T003a adds it): command layer in `editor/menu_bar.{hpp,cpp}` (ImGui-free, CPU-tested), drawing in `editor/menu_bar_draw.cpp`, routed to the same operations as the shortcuts and buttons. Details and the live observations are in the [ADR-0019 as-built note](ADR-0019-project-assets-static-import.md). `--project`, `asset_import`/`asset_resolution` and the status text remain unimplemented (T003, T003a).

### As-built note (0020:T003, 2026-10-16; no clause changed)

`--project <dir>` (default `projects/Sandbox`), `editor/asset_resolution.{hpp,cpp}` and the Scene-panel unresolved-reference status text are implemented; `asset_import` and the Import Mesh… item remain for 0020:T003a. Details are in the [ADR-0019 as-built note](ADR-0019-project-assets-static-import.md).

### As-built note (0020:T003a, 2026-10-16; no clause changed)

`File > Import Mesh...` (the first File item), `editor/asset_import.{hpp,cpp}`, `EditHistory::insert_subtree` and the Scene-panel import status line (red on failure) are implemented; the import places the model as one undoable `InsertEdit`. Details are in the [ADR-0019 as-built note](ADR-0019-project-assets-static-import.md).

## Amendment (2026-10-16): lit viewport, Create/View menus, light markers

Approved in [ADR-0020](ADR-0020-editor-lit-scene-rendering.md) (0021:T000); implementation and acceptance are owned by 0021:T002 and T004. The viewport is drawn by the `engine/scene_renderer` module (the flat `editor_viewport.*` shaders and pipeline are deleted when T002 migrates it); the existing direct viewport pass and its manual transitions stay the owner of the editor's colour/depth/id images (KI-0003, ADR-0006 amendment of the same date). The File/Edit menu bar gains a **Create** menu (Empty Entity, Directional Light, Point Light; the Hierarchy panel's buttons mirror it) and a **View** menu with a transient **Lit/Unlit** setting (default Lit, not saved); the Inspector gains a `Light` entry. Every light entity shows a small unlit 3D marker (a fixed-id built-in mesh per type, scaled with camera distance) drawn with the entity id so it can be picked; markers are not assets, not serialized and not optional in M19. No change to the editor-local ownership of selection, history and scene replacement.

## Amendment (2026-10-16, second): Viewport and Renderer tabs replace the Lit/Unlit view setting

Human-approved in the [ADR-0020 amendment](ADR-0020-editor-lit-scene-rendering.md) of the same date; implementation and acceptance are owned by 0021:T002 and T004. The editor has two docked windows, **Viewport** (unlit) and **Renderer** (lit, with the sun's shadows from T005), one panel implementation instantiated twice; only the selected tab renders and takes input, and both share the single orbit camera, `SelectionState` and `EditHistory`. The View menu and the transient Lit/Unlit setting of the preceding amendment are removed; the Create menu and the light markers stay. A fresh dock layout docks Renderer beside Viewport; an existing ini is never replaced.
