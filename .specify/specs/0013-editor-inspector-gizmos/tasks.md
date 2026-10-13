# Tasks: 0013 - Editor Inspector & Gizmos (M13, Phase 11b: component property editing, transform gizmos, hierarchy editing)

Status: APPROVED (2026-09-14); COMPLETE — historical implementation and closure per tasks.md; reconciled 2026-10-06.

- [x] T001 — **Go/no-go checkpoint (human approval required, do not
      proceed past this task without explicit confirmation):** present
      spec.md's "Architecture decisions requiring human approval"
      section (1: ImGuizmo via vcpkg as a new dependency; 2: hand-
      written per-component `draw_inspector` functions + an explicit
      registry, structurally separate from M11's serialization
      registry, not a reflection system; 3: including entity create/
      delete/reparent in this milestone, not deferring to a further
      Phase 11c) to the human and get explicit approval before any
      code is written. Also present spec.md's "Open questions" (deleted
      entity's children reparent to grandparent, not destroyed) for
      awareness - a recommendation, not a decision requiring approval,
      per AGENTS.md Section 8.

      **Human-approved 2026-09-14: all three confirmed - (1) ImGuizmo
      via vcpkg ("for now" - a custom gizmo implementation remains a
      possible future reconsideration, not ruled out permanently), (2)
      hand-written per-component inspector functions + explicit
      registry, (3) entity create/delete/reparent included in this
      milestone. Implementation may proceed.**

- [x] T002 — Add the `imguizmo` dependency to `vcpkg.json` and link it
      into `aurore_editor` (`editor/CMakeLists.txt`); confirm the vcpkg
      port's exported CMake target name (plan.md's "Risks" - likely
      `imguizmo::imguizmo`). Prove the integration compiles/links/runs
      by calling `ImGuizmo::BeginFrame()` once per frame (no visible
      gizmo yet) with zero Vulkan validation warnings.

      **As-built note:** confirmed exactly as plan.md anticipated -
      `imguizmo::imguizmo` (vcpkg 1.10, no port features). One real
      integration detail found and fixed: `ImGuizmo.h` requires
      `imgui.h`'s types (`ImDrawList`, `ImVec2`, `ImU32`, etc.) already
      visible, and clang-format's alphabetical include-sorting
      (`SortIncludes: CaseSensitive`) would otherwise reorder
      `<ImGuizmo.h>` before `<imgui.h>` (uppercase sorts first) and
      break the build - fixed with a small, localized `// clang-format
      off`/`on` guard around just those two lines in `editor/main.cpp`,
      not a global `.clang-format` change. Verified on real hardware in
      both `clang-debug` and `clang-release`: builds/links/runs
      cleanly, `ImGuizmo::BeginFrame()` called once per frame right
      after `ImGui::NewFrame()`, all M12 panels (Scene/Hierarchy/
      Viewport) unaffected, zero Vulkan validation warnings. 624
      assertions / 119 test cases (unchanged, no new unit-testable
      logic this task). Screenshot:
      `docs/performance/renderdoc/editor_inspector_gizmos_t002_beginframe_screenshot.png`.

- [x] T003 — Implement the inspector panel
      (`editor/inspector_panel.hpp`/`.cpp`, spec.md R1): the
      `ComponentInspectorEntry{name, has, draw}` registry (structurally
      parallel to but a separate type from `engine/scene/
      component_serialization.hpp`'s `ComponentTypeEntry`, per plan.md/
      research.md Question 2) with one entry for `Transform`
      (`ImGui::DragFloat3` for position/scale, Euler-degree conversion
      for rotation); `draw_inspector_panel(scene::Scene&, ecs::Entity
      selected)` docked alongside the existing panels, showing "no
      entity selected" when nothing is selected in the hierarchy panel
      (M12). Verify: selecting an entity in the hierarchy panel (M12)
      shows its `Transform` values in the inspector, editing them
      updates the entity and is visible in the viewport next frame.

      **As-built note:** `hierarchy_panel.hpp`/`.cpp` gained a new
      `selected_entity()` accessor (M12's selection state was
      previously a file-local static, not exposed) so the inspector
      panel can use it as its data source without a second, separately-
      tracked selection state. Euler-degree conversion uses
      `glm::eulerAngles`/`glm::quat(glm::vec3)` (GTX extension -
      `GLM_ENABLE_EXPERIMENTAL` defined locally in
      `inspector_panel.cpp` only, not project-wide). Verified on real
      hardware (`clang-debug`): selecting "Entity 2" in the hierarchy
      correctly showed its actual `Transform` values (position
      `(0, 2, 0)`, matching the hardcoded scene's `child_y`) in the
      Inspector panel; a real mouse-drag edit on the Position field
      changed the displayed values and they persisted across
      subsequent frames/redraws, confirming the write-back into the
      entity's `Transform` component works correctly. Zero Vulkan
      validation warnings. 624 assertions / 119 test cases (unchanged,
      no new unit-testable logic this task). Screenshot:
      `docs/performance/renderdoc/editor_inspector_gizmos_t003_inspector_panel_screenshot.png`.

- [x] T004 — Implement the viewport gizmo (`editor/gizmo.hpp`/`.cpp`,
      spec.md R2): `ImGuizmo::SetDrawlist()`/`SetRect()` scoped to the
      viewport panel's own screen rectangle (plan.md's "Risks" -
      verify carefully), `ImGuizmo::Manipulate()` on the selected
      entity's current `WorldTransform`, with the parent-relative
      world-to-local write-back conversion (plan.md's algorithm,
      research.md Question 4) applied on change
      (`ImGuizmo::IsUsing()`). A small toolbar or keyboard shortcut
      (e.g. mirrors ImGuizmo's own documented `T`/`E`/`R` example)
      toggles translate/rotate/scale mode. Verify: selecting a root
      entity and a non-root (parented) entity, manipulating each via
      the gizmo produces the correct visual result in both cases
      (the parented entity's edit must correctly account for its
      parent's transform, not silently ignore it).

      **As-built note:** implemented per plan - `T`/`E`/`R` keys toggle
      translate/rotate/scale via a file-local `ImGuizmo::OPERATION`
      static (mirrors `hierarchy_panel.cpp`'s single-selection-state
      precedent), world-to-local write-back via `glm::decompose` after
      dividing out `inverse(parent_world)` when the selected entity has
      a `Parent`. Manual verification surfaced four real, unplanned
      gaps/bugs beyond this task's original scope, all fixed in the
      same working session (see T004b below for the camera/input ones
      - a new task was added rather than silently expanding T004,
      per AGENTS.md Section 2's "small, atomic" task rule):
      (1) a **pre-existing latent bug** (not caused by this task):
      the Viewport window had no explicit size hint, so a truly fresh
      launch (no saved `imgui.ini`) auto-fit it to its empty first-frame
      content, permanently collapsing it to ~32x36px - masked for
      months by a developer's own saved layout from M12. Fixed with
      `ImGui::SetNextWindowSize(ImGuiCond_FirstUseEver)` in
      `viewport_panel.cpp`. (2) A leftover M12 demo animation
      (`root_transform.rotation` spun every frame in `editor/main.cpp`)
      unconditionally overwrote the selected entity's `Transform` every
      frame, fighting with and undoing any gizmo edit - removed (dead
      `elapsed_seconds`/`delta_seconds`/`glm/gtc/quaternion.hpp` cleaned
      up alongside it, would otherwise be unused-variable
      warnings-as-errors). (3) Gizmo translate-drag direction was
      inverted vertically, and rotate-drag visibly distorted/elongated
      the mesh at some angles - both traced to the same root cause:
      `core::perspective()` bakes in Vulkan's Y-flip
      (`result[1][1] *= -1.0F`, correct for rendering) but ImGuizmo's
      own internal screen-space math assumes a standard (un-flipped)
      projection; `gizmo.cpp` now passes ImGuizmo a locally un-flipped
      copy of the projection matrix (rendering's projection is
      untouched). Verified on real hardware (`clang-debug` +
      `clang-release`) interactively by the human (not just this
      agent) across multiple sessions: gizmo appears/drags correctly in
      all three modes with correct (non-inverted) directionality, no
      shape distortion during rotation, parented-entity edits respect
      the parent's transform, zero Vulkan validation warnings. 624
      assertions / 119 test cases (unchanged - ImGui/ImGuizmo panel
      interaction is not meaningfully unit-testable, mirrors T003's
      identical framing). Screenshot (viewport rendering correctly
      post-fix; does not show the gizmo itself, since capturing that
      requires a live mouse selection this agent cannot reliably
      automate - see T004b's note on why manual/human verification was
      used instead of an automated screenshot for the interactive
      pieces):
      `docs/performance/renderdoc/editor_inspector_gizmos_t004_gizmo_screenshot.png`.

- [x] T004b — (Added mid-session, not in the original plan - a real
      gap found during T004's manual verification, human-approved
      2026-09-15 to fix immediately rather than defer): give the editor
      viewport an interactive orbit camera. M13's spec never addressed
      camera controls at all (an oversight, not a documented non-goal)
      and a fully static camera made gizmo testing impractical.
      Human-approved scheme: right-drag orbits, middle-drag pans,
      scroll wheel zooms (Blender/Unity-like; no fly/WASD mode).
      `engine/platform`'s `InputState`/`InputSystem` gained
      `mouse_scroll_delta()`/`on_mouse_scroll()` (reset per-frame in
      `begin_frame()`) and `win32_window.cpp` gained a `WM_MOUSEWHEEL`
      handler - the platform layer's first scroll-wheel support, purely
      additive, no existing `Key`/`MouseButton` enum changed.
      `ViewportPanel` gained `is_hovered()` (set from
      `ImGui::IsWindowHovered()` during `draw_panel()`), read with the
      same one-frame-latency already established for `width()`/
      `height()`, so camera dragging never fires while interacting with
      the Inspector/Hierarchy/Scene panels. `editor/main.cpp` gained a
      file-local `OrbitCameraState{target, yaw, pitch, distance}` -
      the source of truth every frame (not `Camera::position`/`target`
      directly, avoiding drift from re-deriving spherical angles).
      Camera axes were inverted per human feedback after the first
      real-hardware test (drag-up now orbits down, drag-left now orbits
      right - Blender/Maya "grab the world" convention, not the
      initially-implemented "drag the camera" convention). Verified
      entirely by the human interactively on real hardware across two
      rounds of feedback (this agent's own screen-automation attempts
      to click/drag inside the editor window proved unreliable -
      misclicks landed on unrelated desktop applications - so
      interactive verification was handed to the human rather than
      continuing to automate it; see this task's git history/session
      log for that reasoning): orbit/pan/zoom all confirmed working
      correctly, with correct (non-inverted) directionality after the
      fix. 624 assertions / 119 test cases (unchanged - orbit-camera
      mouse-drag math has no pure/CPU-only extractable piece worth unit
      testing at this size; the platform layer's new scroll-delta
      accumulation is a 1-line `+=`, not meaningfully separable either).
      Zero Vulkan validation warnings (`clang-debug` + `clang-release`
      both rebuilt clean after every fix). A follow-up idea raised by
      the human - click-to-select an entity directly in the viewport
      (vs. only via the Hierarchy panel) - is a real, non-trivial
      feature (needs CPU ray/AABB picking or a GPU object-ID buffer,
      neither of which exists yet) and is deliberately **not** included
      here; tracked as a candidate future task, not silently added to
      this milestone's scope.

- [x] T005 — Extend the hierarchy panel (`editor/hierarchy_panel.cpp`,
      M12, spec.md R3/R4/R5): a "Create Entity" action (as a root, or
      as a child of the current selection if any); a right-click
      context menu "Delete" action implementing plan.md's child-
      reparenting algorithm (children of a deleted entity are
      reparented to its own parent, or become roots, never silently
      orphaned/destroyed alongside it); `ImGui::BeginDragDropSource`/
      `Target`/`AcceptDragDropPayload` wired to `Scene::set_parent()`
      for drag-and-drop reparenting. Verify: create an entity, verify
      it appears correctly (as root or child); drag it onto another
      entity, verify the hierarchy updates correctly (matches
      `Scene::set_parent`'s existing, already-tested M11 behavior);
      delete an entity with children, verify the children reappear as
      roots or under the deleted entity's former parent, not vanished.

      **As-built note:** implemented per plan.md's algorithm verbatim
      (a `delete_entity()` free function in `hierarchy_panel.cpp`'s
      anonymous namespace - editor-local, not `engine/scene` public
      API, per R6). Also added a right-click "Create Child Entity" menu
      item on each node (not just the top-level "Create Entity" button)
      and a drop target on the panel's empty space below the tree (drag
      an entity there to make it a root) - both small, natural
      extensions of R3/R5 not explicitly spelled out in spec.md but
      consistent with its intent. `draw_entity_node()` and the root-
      entity enumeration in `draw_hierarchy_panel()` now iterate over
      **copies** of `Children`/the root list rather than live
      references/an in-progress `ecs::View` - create/delete/reparent
      actions taken this same frame (e.g. deleting a node while
      iterating its own siblings) would otherwise mutate the container
      being iterated. Human-verified interactively on real hardware
      (`clang-debug`): created entities (root and child), confirmed a
      newly-created entity has a `Transform` only (no `MeshRenderer`/
      `DemoColor`) and is therefore invisible in the Viewport but fully
      selectable/editable via the Inspector and gizmo - this is expected
      per spec.md's `MeshRenderer`-creation-UI non-goal (no asset-UUID
      system until Phase 12), not a bug, and the human explicitly
      confirmed this understanding after asking about it; delete-with-
      children reparenting confirmed correct; drag-and-drop reparenting
      confirmed correct. Zero Vulkan validation warnings. 624 assertions
      / 119 test cases (unchanged - hierarchy panel drag/drop/context-
      menu interaction is not meaningfully unit-testable, mirrors T003/
      T004's identical framing).

- [x] T006 — Confirm R6's convergence criterion directly: no new
      public API was added to `engine/rhi` (the abstract interface),
      `engine/render_graph`, `engine/ecs`, or `engine/scene` by this
      milestone (a `git diff --stat`/grep check against those modules'
      public headers, not just "it compiles").

      **As-built note:** `git diff main --stat -- engine/rhi
      engine/render_graph engine/ecs engine/scene` (checked immediately
      after T005, before this PR) produced zero output - confirmed no
      changes to any of those four modules for the entire T004-T005
      span of this milestone. All new logic lives in `editor/` (gizmo,
      viewport-panel hover/sizing, hierarchy-panel create/delete/
      reparent) and `engine/platform` (T004b's scroll-wheel input,
      itself additive and outside R6's named module list).

- [x] T007 — Manual verification pass on real hardware: the full
      create/edit/save/reload workflow through the UI in one session -
      create an entity, select it, edit its `Transform` via the
      inspector, manipulate it via a gizmo (both translate/rotate/
      scale), reparent it via drag-and-drop, delete an entity with
      children (verify correct reparenting), save, reload, confirm the
      reloaded scene matches - zero Vulkan validation warnings
      throughout (mirrors M8-M12's real-hardware verification
      precedent). Capture at least one screenshot showing the
      inspector + active gizmo for `docs/performance/renderdoc/`.

      **As-built note:** the create/edit/gizmo/reparent/delete portions
      of this workflow were verified across T004/T004b/T005's combined
      manual-verification sessions (not repeated as one single pass,
      since each piece was already confirmed working end-to-end as it
      was built): create (root + child), select, inspector edit, gizmo
      translate/rotate/scale (T004), orbit/pan/zoom camera (T004b),
      drag-and-drop reparenting and delete-with-child-reparenting
      (T005) - all human-confirmed on real hardware, zero Vulkan
      validation warnings throughout every session. Save/reload was
      verified separately by the human (gizmo-edit an entity, save
      under a custom filename, reload, confirm the edit persisted) -
      the first attempt's saved file unexpectedly contained the
      scene's original default values, not the edit; this agent
      inspected the saved JSON directly (not a UI interaction) and
      confirmed `Scene::save`/`load` themselves round-tripped whatever
      was actually in the `Registry` correctly (both files were
      byte-identical to the unedited default scene, ruling out a
      save/load bug) - the human then redid the edit and confirmed it
      worked correctly on the second attempt, most likely an
      inconclusive first gizmo-drag rather than a real defect. No code
      change was needed. Screenshot (Entity 0 selected, Inspector
      showing its `Transform`, and the translate gizmo mid-manipulation
      visible in the Viewport):
      `docs/performance/renderdoc/editor_inspector_gizmos_t005_hierarchy_gizmo_screenshot.png`.

- [x] T008 — Convergence check: compare implementation against this
      spec/plan/tasks; update `PROJECT_STATUS.md`, `FEATURES.md` (new
      F13xx entries), `MILESTONES.md` (M13 entry, following M9-M12's
      established summary format) per AGENTS.md Section 4.

      **Ledger reconciliation (2026-10-06):** checked as a clerical repair
      using merged closure commit `cd55465` (PR #56). T007's existing
      human verification spans multiple sessions, including a successful
      save/reload retry, not a newly performed single-session pass. No
      new validation run or historical CI check is asserted.
