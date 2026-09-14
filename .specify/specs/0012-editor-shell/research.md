# Research: 0012 - Editor Shell (Phase 11a: dedicated editor executable, viewport, hierarchy panel, load/save UI)

Scope reminder: `ROADMAP.md` (updated this milestone, see spec.md) splits
Phase 11 ("Editor - viewport, hierarchy, inspector, gizmos - treated as
its own product") into **Phase 11a** (this milestone - editor shell,
viewport, hierarchy, load/save) and **Phase 11b** (inspector + gizmos,
deferred). This mirrors the Phase 4/4b and 8/8b splitting precedent
already applied twice in this project - both halves are concrete,
independently-demonstrable bodies of work, not a deferral of
uncertain-need work.

## Question 1 - UI toolkit for editor panels/widgets

Priority-ordered sources: Dear ImGui's own official repository/README
(github.com/ocornut/imgui - "Bloat-free Immediate Mode Graphical User
interface... designed for content creation and debug tools" - the
library's own stated design goal); vcpkg's official `imgui` port
listing (confirms `vulkan-binding`, `win32-binding`, and
`docking-experimental` features are all available, and that the port
is actively maintained - last updated 2026-06-12 at research time);
this project's own ADR-0002 (vcpkg manifest-mode dependency strategy);
this project's own precedent of using established libraries for
solved, non-differentiating problems (`nlohmann-json` for
serialization, `spdlog` for logging, `glm` for math) versus building
from scratch only for core/differentiating systems (RHI, render graph,
ECS) - Constitution Section 2's priority order places "development
speed" last, but does not mandate reinventing commodity infrastructure;
M5-M11's own research.md precedents (e.g. M11's Question 3 choosing
JSON via an already-vetted library over inventing a format) apply the
same reasoning.

**Finding:** an immediate-mode GUI toolkit purpose-built for exactly
this project's next need - engine-internal tool UI (docked panels,
debug widgets, property editors) rendered by the same graphics API the
engine already uses - is Dear ImGui's specific, stated niche, not a
general-purpose application UI framework being repurposed. It is the
de facto standard for this exact use case across the industry
(shipped inside numerous commercial and open-source engines' editor/
tooling layers) precisely because "engine editor tool UI" is a solved,
non-differentiating problem with one dominant, actively-maintained,
permissively-licensed (MIT) answer - the same shape of decision this
project already made for JSON serialization (M11) and math (`glm`,
post-M3). vcpkg's `imgui` port ships a `vulkan-binding` feature
(`imgui_impl_vulkan`) and a `win32-binding` feature
(`imgui_impl_win32`) matching this project's existing RHI backend and
platform layer exactly, plus a `docking-experimental` feature (Dear
ImGui's docking branch, stable and merged upstream for years despite
the "experimental" vcpkg feature-flag name) needed for a real
multi-panel editor layout (viewport + hierarchy + future inspector
docked together, not floating separately).

Building a custom immediate-mode UI framework from scratch was
considered and rejected: unlike the RHI/render graph/ECS (this
project's core, differentiating systems, per Constitution Section 2's
priority order placing architectural quality first), a UI *toolkit* is
infrastructure the editor is built *on top of*, not a system Aurore's
architecture depends on understanding at a low level - unlike the
render graph or ECS, there is no future milestone whose design
decisions hinge on having built the widget/docking/input-handling layer
in-house. This mirrors this project's own precedent for `nlohmann-json`
and `spdlog`: not everything gets built from scratch, only the
systems central to the engine's own architecture do.

**Decision: Dear ImGui via vcpkg**
(`imgui[vulkan-binding,win32-binding,docking-experimental]`), no
alternative UI toolkit vendored. Human-approved as a new major
dependency (AGENTS.md Section 7) - see spec.md's "Architecture decisions
requiring human approval."

**Rejected alternatives:**
- A custom hand-rolled immediate-mode UI framework: rejected per the
  finding above - solved, non-differentiating, non-core-architecture
  problem.
- A retained-mode/XML-driven UI framework (e.g. RmlUi, Noesis, Qt):
  rejected - these target application-style UI (data binding, complex
  layout/styling systems), a poor fit and much heavier dependency for
  engine-internal debug/tool panels than an immediate-mode toolkit
  purpose-built for exactly this use case.
- Vendoring ImGui directly (e.g. via `FetchContent` or a git submodule)
  instead of vcpkg: rejected - vcpkg already has a maintained, versioned
  port with exactly the binding features this project needs, matching
  ADR-0002's stated dependency strategy; no reason to special-case this
  one dependency outside the manifest.

## Question 2 - Editor process model: separate executable vs. integrated edit-mode toggle

Priority-ordered sources: `ROADMAP.md`'s own Phase 11 description
("Editor... treated as its own product" - an explicit, pre-existing
framing this research confirms rather than invents); this project's
existing `samples/` precedent (each sample is its own small, focused
executable linking `aurore_engine`, not a mode inside a shared runtime);
Dear ImGui's own Vulkan+Win32 example
(`imgui/examples/example_win32_vulkan/`) - demonstrates the toolkit is
designed to be integrated into an application's own render loop, not to
require a specific engine-runtime architecture.

**Finding:** Aurore currently has no single "runtime" executable at
all - every milestone's proof is a standalone sample
(`triangle_demo`, `pbr_demo`, `scene_demo`, etc.), each booting the
engine, doing its own thing, and exiting. There is no existing
edit/play-mode-toggle architecture to integrate into, and inventing one
now, as a side effect of adding an editor, would conflate two separate
concerns: (1) building the engine's first GUI editor tool, and (2)
designing a runtime/editor dual-mode application architecture (a real,
much larger decision Unity/Unreal/Godot each solve differently, and
one this project has no immediate second use case for - no shippable
game exists yet whose "play mode" the editor would need to toggle
into). A separate, dedicated `editor/` executable (mirroring the
`samples/` pattern exactly - link `aurore_engine`, boot a window/
device, drive its own loop) needs no such invention: it boots the
engine, constructs/loads a `Scene` (M11), renders the existing render
graph's output into a texture displayed inside an ImGui viewport panel,
and hosts docked hierarchy/(future inspector) panels alongside it -
directly matching `ROADMAP.md`'s own "treated as its own product"
framing, and requiring zero changes to any existing sample or engine
module's public API.

**Decision: a new, separate `editor/` executable**, structurally
alongside `samples/` (own `CMakeLists.txt`, own `main.cpp`), not an
edit/play-mode toggle added to the engine runtime or any existing
sample. Human-approved (AGENTS.md Section 7 - this is the first
addition of a fundamentally new *kind* of executable/product to the
repository, distinct from every prior "sample" - a structural decision
worth confirming even though it changes no existing public API).

**Rejected alternative:** an integrated edit/play-mode toggle inside
the engine runtime - rejected for now per the finding above (no
existing runtime/mode architecture to extend, and inventing one
un-scoped, ahead of a concrete "ship a playable game" milestone, would
be exactly the kind of speculative architecture this project has
consistently avoided - Phase 4b's streaming deferral, M8's async-compute
rejection, M10's job-system-iteration deferral all applied the same
"don't build ahead of a diagnosed need" reasoning). Revisit once a
concrete milestone (a shippable game vertical slice, per `ROADMAP.md`'s
vertical-slice list item 9) needs a real play-mode-in-editor experience.

## Question 3 - Viewport rendering integration (existing render graph -> ImGui panel)

Priority-ordered sources: Dear ImGui's official Vulkan backend
documentation (`imgui_impl_vulkan.h`'s header comments - describes the
standard "render to an offscreen image, register its `VkDescriptorSet`
via `ImGui_ImplVulkan_AddTexture`, display via `ImGui::Image()`" pattern
used by essentially every Dear-ImGui-based Vulkan editor); this
project's own render graph (`engine/render_graph/`, M3) - already
supports rendering into an arbitrary owned image via
`import_resource`/`ImageDesc`, exactly as M9's shadow-map render target
and every sample's depth buffer already do; this project's own
`rhi::Texture`/bindless-descriptor precedent (M3) for exposing a
GPU image to shader/UI-visible sampling.

**Finding:** no new RHI or render-graph capability is required. The
editor's viewport is: (1) an owned color image (`ImageDesc`, same
shape as any sample's depth image) sized to the viewport panel's
current pixel dimensions, (2) the render graph's existing color pass
writes into that image instead of (or in addition to) the swapchain
image, (3) the resulting `VkImageView` is registered once with Dear
ImGui's Vulkan backend (`ImGui_ImplVulkan_AddTexture`, an ImGui-backend-
level operation, not an engine/RHI API addition) to obtain an
`ImTextureID`, and (4) `ImGui::Image(texture_id, size)` displays it
inside the viewport panel each frame. This is architecturally identical
to how every existing sample already renders into an owned, non-
swapchain image (the depth buffer) via the render graph - the editor
simply also targets an owned *color* image instead of presenting
directly to the swapchain, then hands that image to ImGui's own
Vulkan backend for display. No new `engine/rhi` or `engine/render_graph`
public API is needed.

**Decision:** the editor's viewport renders the scene into an owned
color image via the existing render graph (no new render-graph
capability), and displays it via Dear ImGui's own Vulkan backend
texture-registration mechanism (an editor-local concern, not an engine
module change).

**Rejected alternative:** adding a new `engine/rhi`/`engine/render_graph`
"render to ImGui" capability - rejected as unnecessary; this is purely
a consumption-side (editor) concern using an already-existing engine
capability (owned image rendering) plus Dear ImGui's own documented
integration pattern.

## Question 4 - Hierarchy panel data source

**Finding:** M11's `Scene` (owning one `ecs::Registry`) plus `Parent`/
`Children` components (M11) already provide everything a hierarchy
panel needs: root entities (no `Parent`) and, for each, its `Children`
list, recursively - exactly the tree structure `ImGui::TreeNode`-based
hierarchy panels are built from in every researched Dear-ImGui-based
editor precedent. No new `engine/scene` or `engine/ecs` API is needed;
the editor reads `Scene::registry()` directly (already public, M11).

**Decision:** the hierarchy panel is editor-local code that walks
`Scene::registry()`'s root entities and `Children` lists directly via
already-public M10/M11 APIs - no engine module changes required.

## Question 5 - Scope boundary with Phase 11b (Inspector & Gizmos)

**Finding:** `ROADMAP.md`'s original Phase 11 description bundles
"viewport, hierarchy, inspector, gizmos" as one phase. Per the
Phase 4/4b and 8/8b precedent, this research confirms a split is
warranted: the editor shell (a runnable window with a 3D viewport +
hierarchy panel + load/save, this milestone) is a materially different,
independently-valuable, and independently-demonstrable capability from
component property editing (inspector) and transform-manipulation
widgets (gizmos, likely via the `imguizmo` vcpkg port - a decision left
to Phase 11b's own spec, not pre-decided here). Attempting both in one
milestone would produce a much larger, harder-to-review unit of work
than this project's established milestone size (M8-M11 were each one
focused capability).

**Decision (recommended, human-confirmed per spec.md):** split into
Phase 11a (this milestone: editor shell, viewport, hierarchy, load/save)
and Phase 11b (a future milestone: inspector, gizmos - not yet spec'd).

## Prior art referenced

- ocornut/imgui - official repository, README, and
  `imgui_impl_vulkan.h`/`imgui_impl_win32.h` backend headers (Vulkan/
  Win32 integration pattern).
- vcpkg's official `imgui` port page (feature list: `vulkan-binding`,
  `win32-binding`, `docking-experimental`) and `imguizmo` port
  (available for Phase 11b, not decided here).
- This project's own M3 render graph/RHI (`engine/render_graph/`,
  `engine/rhi/`), M10 ECS (`engine/ecs/`), and M11 Scene System
  (`engine/scene/`) - the existing capabilities this milestone builds
  the editor directly on top of, unmodified.
- `ROADMAP.md`'s Phase 4/4b and Phase 8/8b splitting precedent, and
  this project's repeated "don't build ahead of a diagnosed need"
  reasoning (Phase 4b deferral, M8 async-compute rejection, M10
  job-system-iteration deferral) - applied to Question 2's editor-
  process-model decision and Question 5's scope split.
