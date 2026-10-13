# Plan: 0012 - Editor Shell (Phase 11a: dedicated editor executable, viewport, hierarchy panel, load/save UI)

Status: APPROVED (2026-09-11); COMPLETE — historical implementation and closure per tasks.md; reconciled 2026-10-06.

The original plan followed research.md: Dear ImGui, a separate executable,
graph-rendered offscreen content, hierarchy navigation and the 11a/11b split.
The delivered viewport records one offscreen pass directly through
`CommandList`. Human disposition on 2026-10-09 (“Conserver et documenter”)
approves retention of this bounded path without a renderer change; it does
not backdate approval. See spec.md R2 and
[ADR-0010](../../../docs/decisions/ADR-0010-editor-architecture.md#viewport-deviation-and-approval-boundary).

## Architecture approval gate (resolved)

Three independent confirmations were required before implementation,
all spelled out in spec.md's "Architecture decisions requiring human
approval" section - **all confirmed by the human on 2026-09-11:**

1. **UI toolkit:** Dear ImGui via vcpkg
   (`imgui[vulkan-binding,win32-binding,docking-experimental]`).
2. **Editor process model:** a new, separate `editor/` executable.
3. **Phase 11 scope split:** Phase 11a (this spec) + Phase 11b
   (inspector + gizmos, future, not yet spec'd).

## Dependency addition

Add `imgui` to `vcpkg.json` with the `vulkan-binding`, `win32-binding`,
and `docking-experimental` features:

```json
{
  "name": "imgui",
  "features": ["vulkan-binding", "win32-binding", "docking-experimental"]
}
```

No other dependency changes.

## Module/executable layout

**New `editor/` top-level directory** (sibling to `samples/`, `engine/`,
`tests/`), added to the root `CMakeLists.txt`'s existing
`add_subdirectory(...)` list guarded the same way `samples`/`tests`
already are.

Contents:
- `editor/CMakeLists.txt` - `add_executable(aurore_editor ...)`,
  `target_link_libraries(aurore_editor PRIVATE aurore_engine
  aurore_compiler_options imgui::imgui)`. vcpkg's `imgui` port with the
  three features above provides `imgui::imgui` plus the
  `imgui_impl_vulkan`/`imgui_impl_win32` backend sources compiled into
  the same target (per the port's own CMake config - these backend
  files are part of the imgui port's install, included directly, no
  extra vcpkg wiring needed beyond the manifest features).
- `editor/main.cpp` - entry point: boots `Application`/`Device` exactly
  like any sample, initializes Dear ImGui context + Vulkan/Win32
  backends, owns one `scene::Scene`, and drives the main loop (input ->
  ImGui new frame -> panels -> render viewport -> render ImGui draw
  data -> present).
- `editor/viewport_panel.hpp`/`.cpp` - owns the viewport's color+depth
  images (recreated on panel resize, mirrors every sample's
  `recreate_depth_image_if_needed` pattern exactly), renders the
  `Scene`'s `Transform`+`MeshRenderer`+`WorldTransform` entities into
  them through the delivered direct `CommandList` offscreen pass (the
  bounded exception above, reusing the same minimal unlit shader from M11's
  `shaders/scene_demo.vert/frag.slang` - no new shader needed for this
  milestone, since R2 does not require materials/PBR, only a correct,
  visible viewport), registers the resulting image with
  `ImGui_ImplVulkan_AddTexture` once per resize, and exposes an
  `ImTextureID` for the panel to `ImGui::Image()`.
- `editor/hierarchy_panel.hpp`/`.cpp` - a free function
  `draw_hierarchy_panel(scene::Scene&)`: walks root entities (no
  `Parent`) and recursively renders each one's `Children` as
  `ImGui::TreeNode`s, with an `ImGui::Selectable` per row (spec.md's
  "Open questions" recommendation - selection highlight only, no
  editing).
- `editor/scene_io_panel.hpp`/`.cpp` - a free function
  `draw_scene_io_panel(scene::Scene&, std::string& path_buffer)`: a
  text input (path) + "Save"/"Load" buttons calling
  `Scene::save`/`Scene::load` directly (R4/R8) - errors surface via
  `AURORE_LOG_FATAL`'s existing pattern (a load/save failure is logged,
  not silently swallowed; not required to show an in-UI error dialog
  this first cut).

No further engine API expansion: the delivered RHI offscreen-color entry
point is the separately approved addition in spec.md R7/T003.

## Dear ImGui integration details

- **Context/backend init** (`editor/main.cpp`): `ImGui::CreateContext()`,
  `ImGuiIO& io = ImGui::GetIO(); io.ConfigFlags |=
  ImGuiConfigFlags_DockingEnable;`, `ImGui_ImplWin32_Init(hwnd)` (the
  `Application`/`Window`'s existing native handle, already exposed per
  `rhi::DeviceDesc::native_window_handle`'s existing precedent),
  `ImGui_ImplVulkan_Init(...)` (device/instance/queue/descriptor-pool
  handles - the RHI's `Device` does not expose raw Vulkan handles
  directly per ADR-0003, so the editor talks to the *Vulkan backend*
  through whatever minimal accessor is needed; if no such accessor
  exists yet, add the smallest possible one scoped to
  `engine/rhi/vulkan` specifically for this purpose - see "Risks"
  below, this is the one spot requiring care not to leak Vulkan through
  the backend-agnostic `engine/rhi` public interface, ADR-0003).
- **Per-frame flow:** `ImGui_ImplVulkan_NewFrame()`,
  `ImGui_ImplWin32_NewFrame()`, `ImGui::NewFrame()`, build a full-window
  docking host (`ImGui::DockSpaceOverViewport()`) so the viewport/
  hierarchy panels dock together by default (R5), draw panels, `ImGui::
  Render()`, then record ImGui's draw data into the same command buffer
  used for the swapchain-present pass via `ImGui_ImplVulkan_RenderDrawData()`
  (mirrors every Dear-ImGui-Vulkan-backend sample's standard integration
  shape). The actual callback records the direct viewport pass first,
  transitions its color image for sampling, then renders ImGui into the
  Device-owned swapchain rendering pass; it does not compile a viewport graph.
- **Texture registration:** `ImGui_ImplVulkan_AddTexture(sampler,
  image_view, layout)` returns a `VkDescriptorSet` usable directly as
  an `ImTextureID` - called once whenever the viewport image is
  (re)created (panel resize), not per-frame.

## Risks / open watch-items during implementation

- **ADR-0003 (no Vulkan outside `engine/rhi`) tension:** Dear ImGui's
  Vulkan backend (`imgui_impl_vulkan.h`) fundamentally requires real
  `VkDevice`/`VkQueue`/`VkDescriptorPool`/`VkImageView` handles - these
  cannot be obtained through the backend-agnostic `engine/rhi` public
  API (`rhi::Device` et al. deliberately expose no Vulkan types, per
  ADR-0003). This is not a violation of ADR-0003's *intent* (no
  gameplay/engine code may call Vulkan directly) - the editor
  executable is not gameplay/engine code, it is a tool consuming the
  engine, exactly as this project's own Vulkan-specific backend code
  (`engine/rhi/vulkan/`) already does internally. The cleanest resolution:
  add one minimal, clearly-scoped accessor (e.g.
  `vulkan::VulkanDevice`'s already-existing concrete type, or a small
  new `rhi::vulkan_handles(Device&)`-style function in
  `engine/rhi/vulkan`'s own public surface, not `engine/rhi`'s
  backend-agnostic headers) that the editor alone uses to bridge to
  Dear ImGui's Vulkan backend. This is a new public API surface, but on
  `engine/rhi/vulkan` (the concrete backend), not `engine/rhi` (the
  abstraction) - confirm during implementation this distinction holds,
  and flag to the human if it turns out `engine/rhi`'s abstraction
  itself needs a new method (that would be a Section-7-gated change
  this plan did not anticipate).
- **Viewport image format/usage must satisfy both the render graph's
  color-attachment requirements and Vulkan's sampled-image requirements
  for ImGui to sample it** - `ImageUsage::ColorAttachment |
  ImageUsage::Sampled` (already an available `ImageUsage` combination
  per the existing `ImageDesc`/`ImageUsage` type, no RHI change needed).
- **Scope discipline:** no inspector, no gizmos, no entity editing, no
  file-picker dialog, no edit/play-mode toggle - all explicit non-goals
  in spec.md; treat any of these feeling "easy to just add while I'm in
  here" as a scope-creep signal (AGENTS.md Section 9), not an
  opportunity.

## Testing strategy

Per spec.md R9, ImGui panel layout/rendering is not meaningfully
unit-testable (GPU-dependent, UI-layout-dependent) - mirrors this
project's existing precedent for BRDF (M7)/shadow (M9) visual
correctness having no CPU-side unit test. Any genuinely pure, CPU-only
helper logic extracted during implementation (e.g. a hierarchy-tree-
flattening function, if the panel code factors one out for testability)
should still be unit-tested per this project's general testing
philosophy - not a specific requirement of this plan, an opportunistic
one if such a helper naturally emerges.

Verification is real-hardware-run-based (rebuild success, zero Vulkan
validation warnings, visual/interactive confirmation of R2/R3/R4/R6/R8),
mirroring M9's shadow-bias-tuning and M10/M11's sample-migration
verification precedent exactly.

## Task breakdown

See `tasks.md`.
