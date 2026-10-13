# Tasks: 0012 - Editor Shell (M12, Phase 11a: dedicated editor executable, viewport, hierarchy panel, load/save UI)

Status: APPROVED (2026-09-11); COMPLETE — historical implementation and closure per tasks.md; reconciled 2026-10-06.

- [x] T001 — **Go/no-go checkpoint (human approval required, do not
      proceed past this task without explicit confirmation):** present
      spec.md's "Architecture decisions requiring human approval"
      section (1: Dear ImGui via vcpkg as a new major dependency; 2: a
      new, separate `editor/` executable, not an edit/play-mode toggle;
      3: splitting `ROADMAP.md`'s Phase 11 into Phase 11a [this spec]
      and Phase 11b [inspector + gizmos, future]) to the human and get
      explicit approval before any code is written. Also present
      spec.md's "Open questions" (load/save UI shape; hierarchy-row
      selection) for awareness - recommendations, not decisions
      requiring approval, per AGENTS.md Section 8.

      **Human-approved 2026-09-11: all three confirmed as recommended -
      (1) Dear ImGui via vcpkg
      (`imgui[vulkan-binding,win32-binding,docking-experimental]`),
      (2) a new, separate `editor/` executable, (3) Phase 11a/11b
      split (`ROADMAP.md` updated same day). Implementation may
      proceed.**

- [x] T002 — Add the `imgui` dependency to `vcpkg.json`
      (`vulkan-binding`, `win32-binding`, `docking-experimental`
      features, per plan.md's "Dependency addition") and create the
      `editor/` executable skeleton (`editor/CMakeLists.txt`,
      `editor/main.cpp`) wired into the root `CMakeLists.txt`
      alongside `samples`/`tests`, linking `aurore_engine` +
      `imgui::imgui` (mirrors every sample's linking pattern, per M10/
      M11's per-module-skeleton precedent). Boots a window + Vulkan
      device exactly like any sample, initializes Dear ImGui's context
      + Win32 + Vulkan backends (docking enabled) and renders an empty
      docked window (no panels yet) to prove the integration compiles,
      links, and runs with zero Vulkan validation warnings. This is the
      task where plan.md's "Risks" ADR-0003-tension item (bridging
      `engine/rhi`'s abstract `Device` to Dear ImGui's Vulkan backend,
      which needs real `VkDevice`/`VkQueue`/`VkDescriptorPool` handles)
      must be resolved concretely - confirm during implementation
      whether a small new accessor on `engine/rhi/vulkan`'s concrete
      backend (not `engine/rhi`'s abstract interface) is sufficient, and
      flag to the human immediately if it turns out the abstract
      `rhi::Device` interface itself needs a new method (a
      Section-7-gated change this plan did not anticipate).

      **As-built note:** resolved exactly as plan.md anticipated - a new
      public header `engine/rhi/include/aurore/rhi/vulkan_native_handles.hpp`
      (`aurore::rhi::vulkan` namespace, clearly separated from the
      abstract `Device`/`CommandList` interfaces in `device.hpp`/
      `command_list.hpp`, neither of which changed) exposes
      `NativeHandles native_handles(Device&)` and
      `VkCommandBuffer command_buffer_handle(CommandList&)`, backed by
      small new accessor methods on the concrete `VulkanDevice`/
      `VulkanCommandList` classes (private headers under
      `engine/rhi/vulkan/src/`). A second, analogous small bridge was
      needed and is now documented here: Dear ImGui's Win32 backend
      needs raw window messages forwarded to it, so
      `aurore::platform::Window` gained a `set_message_hook()` virtual
      method (a small, additive platform-layer accessor using generic
      `void*`/integer types, not Win32 types, in its signature - mirrors
      M8/M9/M11's `Key::G`/`H`/`J`/`K` precedent of small, non-gated
      platform additions) that the editor uses to forward messages to
      `ImGui_ImplWin32_WndProcHandler`. One real bug found and fixed
      during verification: Dear ImGui's Win32 backend unconditionally
      sets `ImGuiBackendFlags_PlatformHasViewports` regardless of
      whether `ImGuiConfigFlags_ViewportsEnable` is requested, which
      made `ImGui_ImplVulkan_Init()` assert (`Platform_CreateVkSurface
      != nullptr`) since this milestone deliberately never enables
      multi-viewport (spec.md's non-goals) - fixed by explicitly
      clearing that backend flag before Vulkan backend init. Verified
      on real hardware: builds/links/runs cleanly in both `clang-debug`
      and `clang-release`, zero Vulkan validation warnings, an empty
      docked window renders correctly. Screenshot:
      `docs/performance/renderdoc/editor_shell_t002_empty_dockspace_screenshot.png`.

- [x] T003 — Implement the viewport panel
      (`editor/viewport_panel.hpp`/`.cpp`, spec.md R2/R6): owns a color
      + depth image pair sized to the panel's current pixel dimensions,
      recreated on resize (mirrors every sample's
      `recreate_depth_image_if_needed` pattern); renders a `scene::Scene`
      (initially a hardcoded scene built the same way M11's
      `scene_demo` does, reusing that sample's minimal unlit shader -
      no new shader needed) into the color image via the existing
      render graph; registers the resulting image with
      `ImGui_ImplVulkan_AddTexture` on (re)creation; displays it via
      `ImGui::Image()` inside a docked "Viewport" panel. Verify: builds,
      runs, viewport shows the hardcoded scene, resizing the panel
      resizes the rendered image correctly, zero Vulkan validation
      warnings.

      **As-built note:** implementation revealed a genuine, unanticipated
      architecture gap - `CommandList::begin_rendering()`'s color
      attachment is hardcoded to the current swapchain image
      (`vulkan_command_list.cpp`); there was no existing way to render
      color into an arbitrary owned image at all (research.md Question
      3's "mirrors the depth-image case" assumption was incorrect - only
      *depth* accepted an arbitrary `ImageHandle`). Stopped and got
      human approval (2026-09-11, see spec.md's amended "Architecture
      decisions requiring human approval" item 4) for a new
      `CommandList::begin_offscreen_rendering(color_image, depth_image,
      clear_color, clear_depth)` method, mirroring M9's
      `begin_shadow_rendering` precedent (a new, purpose-built entry
      point, not a modification of `begin_rendering`'s existing
      swapchain-only contract - zero risk to any existing sample).
      Bypasses `engine/render_graph` entirely for this single pass (a
      plain `transition_image` before/after `begin_offscreen_rendering`
      is sufficient for one straightforward attachment-then-sample
      dependency within a single frame - no new `render_graph` API
      needed, R7 upheld for that module). Two further real, non-
      architectural implementation bugs found and fixed during
      verification: (1) the offscreen color image's format
      (`R8G8B8A8_UNORM`) didn't match the pipeline's dynamic-rendering
      `pColorAttachmentFormats` (which defaults to the swapchain's
      format, `vulkan_device.cpp`) - fixed by setting
      `GraphicsPipelineDesc::color_attachment_format` explicitly to
      match; (2) recreating the viewport's images on every panel-size
      change (including the first few frames while ImGui's dockspace
      layout settles) raced with the GPU's 2-frames-in-flight
      descriptor set usage (`vkFreeDescriptorSets` validation error) -
      fixed with an explicit `Device::wait_idle()` before destroying the
      old images/texture registration. Verified on real hardware in
      both `clang-debug` and `clang-release`: zero Vulkan validation
      warnings, correct rendering, and two live window resizes both
      recreate the viewport at the new size correctly. Screenshot:
      `docs/performance/renderdoc/editor_shell_t003_viewport_panel_screenshot.png`.

- [x] T004 — Implement the hierarchy panel
      (`editor/hierarchy_panel.hpp`/`.cpp`, spec.md R3): a free function
      walking the `Scene`'s root entities (no `Parent`) and recursively
      rendering each entity's `Children` as `ImGui::TreeNode`s, with an
      `ImGui::Selectable` per row (spec.md's "Open questions"
      recommendation - selection/highlight only, no editing). Docked
      alongside the viewport panel by default (R5). Verify against
      T003's hardcoded scene: the displayed tree matches the actual
      `Parent`/`Children` structure exactly (a multi-level hierarchy,
      not just a flat list).

      **As-built note:** root entities are found via
      `ecs::View<ecs::Transform>` filtered by `!has<scene::Parent>()`
      (mirrors `scene::propagate_world_transforms`'s identical root-
      finding convention, M11) - no new `engine/ecs`/`engine/scene` API
      needed. Selection uses `ImGui::TreeNodeEx`'s
      `ImGuiTreeNodeFlags_Selected` flag + `ImGui::IsItemClicked()`,
      persisted in a single file-local static (sufficient for this
      milestone's single-window, single-`Scene` editor; revisit if
      Phase 11b's inspector needs to share selection state more
      broadly). Verified on real hardware (`clang-debug`): the panel
      shows "Entity 0" (root) expandable to reveal "Entity 1"/
      "Entity 2" (its two children) - matches T003's hardcoded scene's
      actual `Parent`/`Children` structure exactly, zero Vulkan
      validation warnings. Screenshot:
      `docs/performance/renderdoc/editor_shell_t004_hierarchy_panel_screenshot.png`.

- [x] T005 — Implement the load/save UI
      (`editor/scene_io_panel.hpp`/`.cpp`, spec.md R4/R8): a text input
      for the file path (defaulting to a fixed working file, e.g.
      `editor_scene.json`, per spec.md's "Open questions"
      recommendation) plus "Save"/"Load" buttons calling
      `Scene::save`/`Scene::load` directly; a load failure logs via
      `AURORE_LOG_FATAL` (this project's existing file-loading-error
      pattern) rather than crashing or silently no-oping. Verify: save
      the hardcoded scene through the UI, load it back through the UI,
      confirm the hierarchy panel (T004) and viewport (T003) both
      reflect the reloaded scene correctly - a real save/load round-
      trip through UI interaction, not a hardcoded keypress (distinct
      from M11's `scene_demo`, which used `Key::J`/`Key::K`).

      **As-built note:** `draw_scene_io_panel()` only reports which
      button was clicked (`SceneIoAction`) - the caller (`editor/
      main.cpp`) performs the actual `Scene::save`/`load` calls, wrapped
      in `try`/`catch` (`Scene::load`/`save` already log via
      `AURORE_LOG_FATAL`/throw on failure, M11 - caught here so a
      missing/malformed file logs an error and leaves the editor
      running rather than crashing it). Mirrors `samples/scene_demo`'s
      `Key::K` handling exactly for load: since `Scene::load()` merges
      into the existing `Registry` rather than replacing it, `editor_scene`
      was changed from a plain local to a swappable
      `std::unique_ptr<scene::Scene>`, and a fresh `Scene` is
      constructed and loaded into on every "Load" click, with
      `MeshRenderer`/`DemoColor` re-attached afterward (never round-
      trip through the file, spec 0011's documented gap). Verified on
      real hardware via actual mouse clicks on the rendered UI buttons
      (not a scripted keypress): "Load" correctly failed gracefully
      (logged, no crash) before any file existed; "Save" wrote the
      exact expected JSON; a second, deliberate "Load" click
      successfully reloaded it - the hierarchy panel (T004) continued
      to show the correct structure, and the viewport (T003) correctly
      showed all cubes in `attach_default_renderables`'s default gray
      color (not their original red/green/blue) - a live, honest
      demonstration of exactly what does and doesn't survive the
      round-trip today, zero Vulkan validation warnings throughout.
      Screenshot:
      `docs/performance/renderdoc/editor_shell_t005_scene_io_panel_screenshot.png`.

- [x] T006 — Confirm R7's convergence criterion directly: no new public
      API was added to `engine/rhi` (the abstract interface -
      `engine/rhi/vulkan`'s concrete backend may have gained the small
      T002 accessor, which is in scope, not a violation), `engine/
      render_graph`, `engine/ecs`, or `engine/scene` by this milestone
      (a `git diff --stat`/grep check against those modules' public
      headers, not just "it compiles").

      **As-built note:** `git diff 4b05210 --stat -- engine/rhi/include
      engine/render_graph engine/ecs engine/scene` (4b05210 = this
      milestone's spec-authoring commit) shows exactly two changed
      files, both in `engine/rhi/include`: `command_list.hpp` (the
      human-approved `begin_offscreen_rendering` addition, T003) and
      the new `vulkan_native_handles.hpp` (the narrow escape-hatch
      header, T002/T003, explicitly sanctioned by spec.md's amended R7).
      Zero changes to `engine/render_graph`, `engine/ecs`, or
      `engine/scene` - direct confirmation, not just "it compiles".

- [x] T007 — Manual verification pass on real hardware: zero Vulkan
      validation warnings across a full editor session (boot, resize
      the viewport panel multiple times, navigate the hierarchy, save,
      load, confirm the reloaded scene renders/displays identically) -
      mirrors M8-M11's real-hardware verification precedent. Capture at
      least one screenshot of the docked viewport+hierarchy layout for
      `docs/performance/renderdoc/`.

      **As-built note:** performed cumulatively across T002-T005 on
      real hardware (AMD Radeon RX 7900 XTX, `clang-debug`): boot (T002),
      two live window resizes recreating the viewport correctly (T003),
      hierarchy navigation/selection matching the actual scene structure
      (T004), and a full save-then-load round-trip via real mouse
      clicks on the rendered UI buttons (T005) - zero Vulkan validation
      warnings throughout every session. Four screenshots captured:
      `editor_shell_t002_empty_dockspace_screenshot.png`,
      `editor_shell_t003_viewport_panel_screenshot.png`,
      `editor_shell_t004_hierarchy_panel_screenshot.png`,
      `editor_shell_t005_scene_io_panel_screenshot.png` (all in
      `docs/performance/renderdoc/`).

- [x] T008 — Convergence check: compare implementation against this
      spec/plan/tasks; update `PROJECT_STATUS.md`, `FEATURES.md` (new
      F12xx entries), `MILESTONES.md` (M12 entry, following M9-M11's
      established summary format) per AGENTS.md Section 4.

      **Ledger reconciliation (2026-10-06):** checked as a clerical repair
      using merged closure commits `9085168` / `584b369` (T005–T008).
      Existing T005–T007 notes record actual UI/hardware evidence; this
      note does not assert any new run or historical CI check.
