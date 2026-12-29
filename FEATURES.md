# Aurore Engine — Feature Catalog

Status legend: `[ ]` Planned · `[~]` In Progress · `[x]` Implemented ·
`[!]` Blocked · `[-]` Deferred/Rejected

IDs are stable once assigned. Never renumber/rename an existing ID.

Markers describe **implementation**, not feature/milestone acceptance.
Current closure is in `MILESTONES.md`'s execution index; atomic evidence is
in feature task ledgers. Sections below are as-delivered historical
snapshots unless explicitly amended. Follow resolution links for today's
API instead of interpreting old fields/non-goals as current constraints.


## M0 — Project Foundation

- [x] F0001 — Repository structure & documentation system
- [x] F0002 — Constitution & ADR process (constitution done, process live)
- [x] F0003 — CMake + CMakePresets + vcpkg skeleton (configure/build/test verified locally with MSVC)
- [x] F0004 — Environment diagnostic script (`verify_environment.ps1`)
- [x] F0005 — GitHub Actions CI skeleton (MSVC/Clang x Debug/Release) — verified green (run 32147713431)
- [x] F0006 — Code quality tooling (clang-format, clang-tidy, warnings-as-errors)
- [x] F0007 — Test framework wired (Catch2) with one smoke test (passing locally)
- [x] F0008 — opencode agent/skill wiring (`.opencode/`)
- [x] F0009 — First feature spec (M1 Platform Layer) authored
- [x] F0010 — Technical debt & known issues registries created

## M1 — Platform Layer

- [x] F0101 — Win32 window creation & message pump
- [x] F0102 — Input abstraction (keyboard/mouse baseline)
- [x] F0103 — Application/engine loop skeleton
- [x] F0104 — Logging system (spdlog)
- [x] F0105 — Job system v0 (thread pool, no dependency graph)
- [x] F0106 — Allocator scaffolding (frame allocator + Debug-only tracked allocator)

*(Further phases intentionally left un-detailed until their milestone is
current — see ROADMAP.md and MILESTONES.md.)*

## M2 — Vulkan RHI

- [x] F0201 — RHI public interface (device/buffer/image/command
      list/sync/swapchain types, Vulkan-free)
- [x] F0202 — Vulkan instance + validation layers
- [x] F0203 — Physical/logical device + queue selection
- [x] F0204 — Swapchain (+ recreation)
- [x] F0205 — Per-frame command buffers, fences, acquire/present sync
- [x] F0206 — Synchronization2 barrier API
- [x] F0207 — VMA-backed buffer/image creation
- [x] F0208 — First triangle (dynamic rendering, hand-compiled SPIR-V,
      `samples/triangle_demo`)

## M3 — Rendering Foundation

- [x] F0301 — Device-feature verification (`vkGetPhysicalDeviceFeatures2`)
      before device creation
- [x] F0302 — Bindless descriptor model (Descriptor Indexing, Vulkan
      1.2 core, update-after-bind)
- [x] F0303 — 2D texture loading/upload (stb_image + VMA staging path)
- [x] F0304 — Render graph v0 (topological sort, compiled barrier
      schedule, per ADR-0006)
- [x] F0305 — Transient resource management (depth buffer)
- [x] F0306 — Minimal camera (view/projection matrices)
- [x] F0307 — First textured mesh (hardcoded cube, `samples/
      textured_mesh_demo`)

## M4 — Resource Lifetime Correctness

- [x] F0401 — Generic, Vulkan-free `DeferredDeletionQueue` (fence-gated,
      per-frame-slot deferred deletion)
- [x] F0402 — Deferred destruction for textures, buffers, images, and
      pipelines (resolves TD-0002)

## M5 — Shader System

- [x] F0501 — Slang-to-SPIR-V build-time compilation pipeline
      (`slangc` via CMake, per ADR-0007)
- [x] F0502 — Reflection JSON validates hand-maintained descriptor binding
      constants at sample startup; layouts are not reflection-generated
      (0005 spec's dated amendment, T015).
- [x] F0503 — `#define`-based shader permutation mechanism (CMake
      build-time enumeration + C++ runtime enumeration for hot reload)
- [x] F0504 — Build-tree shader artifact caching with depfile-based
      invalidation (imported-module aware)
- [x] F0505 — Debug-only shader hot reload (background-thread
      recompilation, file watcher + pipeline swap), wired into
      `samples/textured_mesh_demo`
- [x] F0506 — Port existing GLSL shaders (triangle, textured mesh) to
      Slang; legacy GLSL/`.spv` files removed from version control

## M6 — Materials

- [x] F0601 — `engine/materials/` module: `MaterialInstance` data type
      (pipeline reference + scalar parameters + bindless texture
      indices)
- [x] F0602 — GPU-side material parameter buffer: single fixed-capacity
      storage buffer (`kMaxMaterials = 256`), indexed by `material_index`
      carried in the existing push constant
- [x] F0603 — Safe runtime material create/destroy via M4's
      `DeferredDeletionQueue` (mirrors bindless texture slot lifetime). Since 0044:T008
      a CPU `MaterialTable` holds the records and each frame draws with its own copy
- [x] F0604 — Reflection-validated material buffer binding (mirrors M5's
      bindless texture binding validation)
- [x] F0605 — Sample proves two material draws over one cube's index ranges
      sharing one pipeline, including runtime create/destroy (0006 amendment).

## M7 — PBR

- [x] F0701 — Cook-Torrance BRDF (GGX distribution, Smith
      height-correlated visibility, Schlick Fresnel, Lambertian diffuse)
      in `textured_mesh.frag.slang`, consuming `MaterialParams::
      roughness`/`::metallic` for the first time
- [x] F0702 — One hardcoded directional light + constant ambient term
      via a new `LightParams` uniform buffer (`Device::update_light`)
- [x] F0703 — Approximated ACES tone mapping + verified texture/
      swapchain color-space (sRGB/linear) correctness
- [x] F0704 — Reflection-validated light buffer binding (mirrors M5/M6's
      texture/material binding validation)
- [x] F0705 — `samples/pbr_demo`: 6-sphere roughness x metallic grid
      proving the BRDF's physically correct response (metals vs.
      dielectrics, roughness-dependent highlight sharpness)

## M8 — Lighting (Phase 8: multi-light storage + culling)

- [x] F0801 — GPU-resident `LightData` storage buffer (up to
      `kMaxLights = 64`, directional + point), replacing M7's
      single-instance `LightParams` (removed, not kept alongside)
- [x] F0802 — Clustered forward-shading light culling: engine's first
      compute pipeline (RHI `create_compute_pipeline`/`dispatch`,
      human-approved new public API), a 16x9x24 screen-tile x
      logarithmic-depth cluster grid, `light_culling.comp.slang`
      building per-cluster point-light index lists once per frame
- [x] F0803 — New `CommandList::memory_barrier()` global
      Synchronization2 primitive for the compute-write -> fragment-read
      hazard (render graph doesn't track buffer resources; compute pass
      scheduled first via declaration-order tie-breaking, not a
      graph-derived edge - documented deviation from a generic
      buffer-tracking render-graph extension)
- [x] F0804 — `textured_mesh.frag.slang` extended: per-fragment cluster
      lookup (screen tile x reconstructed view-space depth), always-on
      directional light + culled point lights accumulated through the
      existing M7 Cook-Torrance BRDF, windowed inverse-square point-light
      attenuation
- [x] F0805 — `DEBUG_HEATMAP` shader permutation: per-cluster
      light-count heatmap visualization, toggled at runtime (new `H`
      key) in `samples/lighting_demo` - concrete, inspectable proof that
      culling is live and non-uniform per-cluster
- [x] F0806 — `samples/lighting_demo`: 3x3 PBR sphere grid lit by 32
      animated orbiting point lights + one directional light, proving
      end-to-end clustered culling on real hardware with zero Vulkan
      validation warnings

## M9 — Shadows (Phase 8b: cascaded shadow mapping)

- [x] F0901 — New `engine/shadows/` module: `ShadowCascadeData`
      (80-byte std430 GPU struct), `compute_cascade_splits()` (practical
      split scheme, lambda-weighted uniform/logarithmic blend),
      `compute_cascade_view_projection()` (frustum-corner bounding-sphere
      framing + texel-snapped light-space view-projection) - both pure,
      GPU-independent, unit-tested functions
- [x] F0902 — RHI depth-only offscreen render target capability
      (human-approved new public API, mirrors M8's compute-pipeline
      precedent): `ImageDesc::array_layers` (image arrays),
      `GraphicsPipelineDesc::depth_only` (no color attachment/blend
      state, optional fragment stage), `CommandList::
      begin_shadow_rendering()` (depth-only rendering into one array
      layer at an explicit resolution, independent of the swapchain)
- [x] F0903 — Shadow map hardware-PCF comparison sampler
      (`VK_COMPARE_OP_LESS`, `CLAMP_TO_BORDER` max-depth border) + a
      dedicated descriptor binding, separate from the bindless texture
      array's default sampler (`StaticSampler::ShadowCompare` since 0044:T007)
- [x] F0904 — Render graph `Usage::DepthAttachmentLayer`/`SampledArray`
      (image-array layer-write / whole-array-read resource access,
      `ResourceAccess::layer`) - N sequential layer writes followed by
      one array read derive a correct, minimal barrier schedule from
      the existing whole-resource state-tracking model, no new
      scheduling logic needed
- [x] F0905 — Device-owned shadow map depth image array (4 layers,
      2048x2048, D32_SFLOAT) + `ShadowCascadeData` storage buffer,
      created and bound automatically at device-init time. 0044:T007 moved
      both to `SceneRenderer` (`frame_block()`)
- [x] F0906 — Shadow-casting depth-only pipeline + minimal vertex-only
      shader (`shaders/shadow_depth.vert.slang`, no fragment stage);
      4 sequential shadow-cascade render-graph passes wired into
      `samples/lighting_demo`, executing before the M8 compute pass and
      the color pass, using each cascade's real per-frame-computed
      view-projection matrix
- [x] F0907 — Ground plane in `samples/lighting_demo` (hardcoded quad,
      tiled UVs), the shadow-receiving surface needed to visually judge
      shadow correctness (the sphere grid alone has no such surface)
- [x] F0908 — `textured_mesh.frag.slang` extended: per-fragment cascade
      selection (`far_split_depth` linear scan), light-space transform
      with normal offset + slope-scaled bias, 3x3 (9-tap) hardware PCF
      via Slang's combined `Sampler2DArrayShadow` type, multiplying only
      the directional light's BRDF contribution - the milestone's first
      actual visible shadow
- [x] F0909 — Runtime shadow on/off toggle (`Key::G`, new platform-layer
      key mirroring `Key::H`'s M8 precedent): `ENABLE_SHADOWS` shader
      permutation compiles the shadow-sampling code (and its descriptor
      bindings) in or out entirely, not just multiplied by a flag -
      `samples/textured_mesh_demo`/`samples/pbr_demo` explicitly load
      the disabled variant (stronger "not extended with shadows"
      guarantee than relying on a safe-fallback default)

## M10 - ECS (Phase 9: entity/component architecture)

- [x] F1001 — `Entity` handle (`engine/ecs/entity.hpp`): packed
      `index`/`generation` (`std::uint32_t` each) + `kNullEntity`
      sentinel, mirrors this project's existing handle-type conventions
      (e.g. `rhi::ImageHandle`)
- [x] F1002 — `SparseSet<T>` (`engine/ecs/sparse_set.hpp`): paged sparse
      array + packed dense arrays, O(1) `emplace`/`erase` (swap-and-pop)/
      `contains`/`get`, page-boundary-safe for far-apart entity indices
      without allocating up to the largest index ever seen
- [x] F1003 — `Registry` (`engine/ecs/registry.hpp`): entity create/
      destroy/recycling via a LIFO free-list + generation bump on reuse
      (stale-handle detection after index recycling), type-erased
      per-component-type `SparseSet<T>` pools keyed by
      `std::type_index` - a from-scratch scheme, no vendored EnTT code
- [x] F1004 — `View<Ts...>` query mechanism (`engine/ecs/view.hpp`):
      drives iteration from whichever requested component pool is
      currently smallest, testing membership in the rest per candidate
      entity; `begin()`/`end()` yield `(Entity, T1&, T2&, ...)` tuples -
      no archetype-style "groups" optimization in this first cut
- [x] F1005 — `Transform` component (`glm`-backed position/rotation-
      quaternion/scale) and `MeshRenderer` component (opaque
      `std::uint64_t` vertex/index-buffer-id references + a non-owning
      `aurore::materials::MaterialInstance*`) - `engine/ecs` has no
      dependency on `engine/rhi`/`engine/render_graph` (R6); its only
      dependency beyond `aurore_core` is `aurore_materials`, reusing
      M6's `MaterialInstance` type unmodified
      As delivered in M10; buffer identity was subsequently replaced by
      F1405 / ADR-0011. `engine/ecs` now also depends on `engine/assets`.
- [x] F1006 — Deferred-destruction discipline (R5) confirmed by
      construction + targeted tests: `MeshRenderer::material` being a
      raw, non-owning pointer means `Registry::remove<T>`/
      `destroy(Entity)` never dereference or free a component's
      referenced external resource - that resource's actual (deferred,
      `DeferredDeletionQueue`-based) destruction stays entirely the
      owning code's responsibility, unchanged from pre-ECS per-sample
      hand-rolled object destruction
- [x] F1007 — `samples/pbr_demo` migrated to be ECS-backed (R7's demo/
      proof): one `Registry` entity per sphere (`Transform` +
      `MeshRenderer`) replaces the sample's previous hand-rolled
      parallel `sphere_index_offsets`/`sphere_index_counts`/`materials`
      arrays; an inline per-frame `View<Transform, MeshRenderer>` render-
      sync loop issues the identical push-constant upload + draw call as
      before - a pure data-source swap, zero render graph/RHI change

## M11 - Scene System (Phase 10: serialization, scene graph, save/load)

- [x] F1101 — `Parent(Entity)`/`Children(std::vector<Entity>)`
      component pair (`engine/scene/hierarchy_components.hpp`),
      exclusively maintained by `Scene::set_parent`/`clear_parent` -
      O(1) child enumeration, needed for Phase 11 Editor's hierarchy
      panel
- [x] F1102 — `WorldTransform` component +
      `propagate_world_transforms(Registry&)`: a depth-first walk from
      every root entity composing `parent_world * child_local`,
      unconditional every-frame recomputation (no dirty-flag
      optimization in this first cut) - `Transform` (M10) is now the
      parent-relative **local** transform
- [x] F1103 — Hand-written `Transform` `to_json`/`from_json` (nlohmann-
      json ADL convention) + an explicit component-type registry
      `Scene::save`/`load` iterate over - no reflection/introspection
      system; adding a new serializable component type means writing
      its `to_json`/`from_json` pair and one registry entry
- [x] F1104 — `Scene::save(path)`/`load(path)` (JSON via the already-
      linked `nlohmann-json` dependency, no new dependency): entities
      persisted as file-local sequential IDs (not raw `Entity::index`/
      `generation`, unstable across a round-trip) with `"parent_ref"`
      remapping via a two-pass load algorithm; malformed input
      (non-contiguous ids, out-of-range `parent_ref`, unsupported
      version) produces a clear load error, not undefined behavior
- [x] F1105 — `samples/scene_demo`: a 5-cube hierarchy (root + 3
      children + 1 grandchild) with the root's local rotation animated
      every frame - a live proof that children move with their parent -
      the first ECS-backed sample to use a real per-object
      `WorldTransform`-derived model matrix (M10's `pbr_demo` migration
      bakes world position into vertex data and uses no model matrix at
      all). New minimal unlit `shaders/scene_demo.vert/frag.slang`
      (flat per-object color via push constant) - a new shader rather
      than extending `textured_mesh.frag.slang`, already at Vulkan's
      128-byte push-constant ceiling
- [x] F1106 — `Key::J`/`Key::K` (save/load, mirrors `Key::G`/`Key::H`'s
      M8/M9 precedent) trigger a real `Scene::save`/`load` round-trip
      at runtime in `samples/scene_demo`; `MeshRenderer` (deliberately
      not serialized, no asset-UUID system exists until Phase 12) is
      re-attached by the sample after load so the reloaded hierarchy
      stays visible - an honest demonstration of exactly what does/
      doesn't survive the round-trip at M11 close. Mesh persistence was
      subsequently added by F1405; procedural IDs still have KI-0002's
      cross-launch limitation.

## M12 - Editor Shell (Phase 11a: dedicated editor executable, viewport, hierarchy panel, load/save UI)

- [x] F1201 — New `editor/` executable (human-approved: a separate,
      dedicated product mirroring `samples/`, not an edit/play-mode
      toggle inside the engine runtime) - boots a window + Vulkan
      device + Dear ImGui (human-approved first UI toolkit,
      `imgui[vulkan-binding,win32-binding,docking-experimental]` via
      vcpkg) with docking enabled. Since 0047:T013 the editor draws
      ImGui through its own RHI renderer (`editor/ui`) and vcpkg drops
      `vulkan-binding`
- [x] F1202 — `aurore::rhi::vulkan::native_handles()`/
      `command_buffer_handle()`/`image_view_handle()`
      (`engine/rhi/include/aurore/rhi/vulkan_native_handles.hpp`) - a
      narrow, clearly-scoped escape hatch bridging the abstract
      `Device`/`CommandList` to Dear ImGui's Vulkan backend, which
      needs real Vulkan handles; the abstract RHI interfaces themselves
      are unchanged. Removed by 0047:T013 with the ImGui Vulkan backend:
      the editor names images by UI tokens (`editor/ui/image_registry.hpp`)
      and no code reads a native graphics handle
- [x] F1203 — `aurore::platform::Window::set_message_hook()` - forwards
      raw Win32 messages to Dear ImGui's Win32 backend (mirrors the
      `Key::G`/`H`/`J`/`K` precedent of small, non-gated platform
      additions). Replaced by 0047:T008: the private
      `platform::win32::set_ui_message_hook()` and the editor's
      `ImGuiPlatform` bridge; `Window` no longer exposes raw messages
- [x] F1204 — `CommandList::begin_offscreen_rendering()` (human-approved
      2026-09-11, discovered during implementation:
      `begin_rendering()`'s color attachment was hardcoded to the
      swapchain - there was no way to render color into an arbitrary
      owned image at all) - mirrors M9's `begin_shadow_rendering`
      precedent, a new purpose-built entry point with zero change to
      `begin_rendering()`'s existing contract
- [x] F1205 — Viewport panel (`editor/viewport_panel.hpp`/`.cpp`):
      renders a `Scene`'s `Transform`+`MeshRenderer`+`WorldTransform`
      entities into an owned, resizable color+depth image pair via
      `begin_offscreen_rendering`, displayed through
      `ImGui_ImplVulkan_AddTexture`/`ImGui::Image()` inside a docked
      "Viewport" panel - recreated correctly on panel resize. Since
      0047:T013 the image is registered as a UI token instead
- [x] F1206 — Hierarchy panel (`editor/hierarchy_panel.hpp`/`.cpp`): a
      free function walking the `Scene`'s root entities and
      recursively rendering `Parent`/`Children` as `ImGui::TreeNode`s
      with click-to-select highlighting (selection only, no
      editing - Phase 11b's territory) - no new `engine/ecs`/
      `engine/scene` API, reuses `scene::propagate_world_transforms`'s
      existing root-finding convention
- [x] F1207 — Load/save UI (`editor/scene_io_panel.hpp`/`.cpp`): a text
      input (defaulting to a fixed working file) + "Save"/"Load"
      buttons wired to `Scene::save`/`load` (errors caught and logged
      via `AURORE_LOG_FATAL`/`AURORE_LOG_ERROR`, never crash); verified
      via real mouse clicks on the rendered UI - a full save/load
      round-trip through actual user interaction, not a scripted
      keypress, with `MeshRenderer`/color correctly *not* surviving the
      round-trip (spec 0011's documented gap) visibly demonstrated
      Historical M12 evidence; F1405 subsequently added mesh persistence.
      M14's newer imported-mesh workflow is human-confirmed in spec 0014 T011
      (2026-10-12); this old M12 UI run is not that newer-path evidence.

## M13 - Editor Inspector & Gizmos (Phase 11b: component property editing, transform gizmos, hierarchy editing)

- [x] F1301 — Inspector panel (`editor/inspector_panel.hpp`/`.cpp`): a
      hand-written `ComponentInspectorEntry{name, has, draw}` registry
      (human-approved: structurally separate from M11's serialization
      registry, not a reflection system), with one entry for
      `Transform` (`ImGui::DragFloat3` for position/scale, quaternion-
      to-Euler-and-back for rotation) - shows and edits the Hierarchy
      panel's currently-selected entity
- [x] F1302 — `imguizmo` dependency (human-approved new dependency,
      vcpkg `imguizmo::imguizmo`) - the engine/editor's first transform-
      gizmo library
- [x] F1303 — Viewport gizmo (`editor/gizmo.hpp`/`.cpp`): ImGuizmo
      translate/rotate/scale handles on the selected entity's
      `WorldTransform`, `T`/`E`/`R` keys toggle mode, parent-relative
      world-to-local write-back via `glm::decompose` when the entity
      has a `Parent` (research.md Question 4's algorithm)
- [x] F1304 — Orbit camera controller (`editor/main.cpp`, added
      mid-session, human-approved 2026-09-15 - not in the original
      plan, a real gap found during manual verification): right-drag
      orbit, middle-drag pan, scroll-wheel zoom for the Viewport panel;
      `engine/platform` gained its first scroll-wheel input support
      (`InputState::mouse_scroll_delta()`, `WM_MOUSEWHEEL`)
- [x] F1305 — Hierarchy panel entity editing
      (`editor/hierarchy_panel.cpp`, extends M12's F1206): "Create
      Entity"/"Create Child Entity" actions, right-click "Delete"
      implementing plan.md's child-reparenting algorithm (a deleted
      entity's children are reparented to its own parent, or become
      roots, never silently destroyed alongside it), and drag-and-drop
      reparenting (including dropping onto empty space to become a
      root) wired to `Scene::set_parent()`/`clear_parent()`
- [x] F1306 — Two real, unplanned bugs found and fixed during this
      milestone's manual verification (documented in tasks.md's T004
      as-built note, not silently absorbed into "it works now"): (1) a
      pre-existing (since M12) Viewport-window auto-collapse bug on a
      truly fresh `imgui.ini`-less launch, fixed with an explicit
      `ImGuiCond_FirstUseEver` size hint; (2) inverted/distorting gizmo
      drag traced to `core::perspective()`'s Vulkan Y-flip being fed
      unmodified into ImGuizmo (which assumes a standard projection) -
      fixed by giving ImGuizmo a locally un-flipped copy, rendering's
      own projection untouched

## M14 - Asset Pipeline Foundation (Phase 12a: asset UUIDs, glTF mesh import, MeshRenderer serialization)

Implementation delivered; full live/cache acceptance is human-confirmed in
0014:T011 (2026-10-12). T012 records documentary convergence; current closure
and publication state remain owned by its ledger and the milestone index.

- [x] F1401 — `assets::AssetId` (`engine/assets`, new module): a
      128-bit UUID (random v4, RFC 4122 version/variant bits set),
      `null()` sentinel, `to_string()`/`from_string()` (canonical
      hex form) + `to_json`/`from_json`, and a `std::hash`
      specialization for use as an `unordered_map`/`set` key
- [x] F1402 — `assets::AssetMetadata` sidecar (`<source>.meta.json`,
      human-approved UUID+JSON-sidecar identity model): mints a new
      `AssetId` + FNV-1a64 content hash on first import, otherwise
      reads the existing sidecar unmodified - the UUID-minting site for
      file-backed imports. Procedural registration (F1404) mints
      session-only IDs separately; see KI-0002 / ADR-0011.
- [x] F1403 — `tinygltf` dependency (human-approved, vcpkg, zero new
      transitive dependency surface - depends only on already-vendored
      `nlohmann-json`/`stb`) and a glTF 2.0 mesh importer
      (`gltf_mesh_importer.cpp`): reads a `.gltf`/`.glb` file's first
      mesh primitive's POSITION + index buffer, uploads via the
      existing `rhi::Device::create_buffer()` API - no new `engine/rhi`
      capability needed
- [x] F1404 — `assets::AssetManager`: ties the sidecar + importer
      together with an `AssetId -> MeshAsset` in-memory cache (R3);
      `register_procedural_mesh()` additionally adopts an already-built
      `MeshAsset` with no source file (found necessary migrating
      procedurally-generated meshes - `samples/pbr_demo`'s sphere grid,
      the editor's/`scene_demo`'s hardcoded cube)
- [x] F1405 — `ecs::MeshRenderer` gains an `assets::AssetId mesh` field
      (human-approved, replaces its opaque `vertex_buffer_id`/
      `index_buffer_id`/`index_count` fields outright) and becomes
      serializable (`to_json`/`from_json` + registry entry) - closes
      M11/M13's long-documented `MeshRenderer`-serialization gap.
      Migrated every existing call site (`pbr_demo`, `scene_demo`, the
      editor)
- [x] F1406 — The editor's demo scene loads and renders a real,
      committed `.glb` file (`assets/sphere.glb`, CC0) via
      `AssetManager` - the concrete, demonstrable proof this milestone
      exists to produce, adding an actually-imported sphere alongside
      the pre-existing hardcoded cube hierarchy
- [x] F1407 — Two real, unplanned issues found and fixed during this
      milestone (documented in tasks.md's T002/T005/T007/T009 as-built
      notes): (1) `tinygltf`'s vcpkg registry SHA512 was stale, fixed
      with a minimal local overlay port; (2) a real regression in
      `attach_default_renderables` (both `scene_demo` and the editor) -
      once `MeshRenderer` correctly round-trips through save/load on
      its own, gating `DemoColor` re-attachment behind "this entity is
      missing a `MeshRenderer`" would have silently left every reloaded
      entity colorless/invisible, found and fixed before it shipped

## M15 - Physics Foundation (Phase 13a)

Architecture and scope approved 2026-10-12 in `0015:T001` / ADR-0013;
T001 delivered in PR #63 with observed CI. T002's pinned Jolt dependency/private
registration owner is delivered in PRs #67/#68. T003 delivers the approved
Jolt-free public types/abstract interface in PRs #72/#73 with full source CI
and documentary receipt CI. T004 implements the concrete factory/body/solver,
independent workers and approved driving/fixed-step policies with complete
local CPU/quality and fresh full CI acceptance. T004 source/receipt delivered
in PRs #76/#77 after verified bridge shutdown/replacement (KI-0014); owned
cleanup observed. T005 ECS components/sample sync are delivered in PRs #80/#81
with actual local/full source CI and lightweight receipt acceptance, exact-head
merges and owned cleanup. T006 actual physics_demo/live acceptance is delivered
in PR#84 with verified native evidence-0015-T006. All F15xx implementation
and required CPU/quality/live acceptance are delivered; final architecture/
code/spec/plan/tasks/DoD convergence passes. M15 is COMPLETE (2026-10-13):
consolidated T007 (including former T008 acceptance/provenance) delivered
in PR #85, reviewed at `138169d50de38e5f438b05a153e72145c853ce83`, tested
at `33d289c9f9b37caa4f79fc5df22b54c220a24b8a`, merged at
`987bb32504e45ef8911a77cafac70b9a0559f2b0`. Documentation CI run
38421987761 observed applicable scope/state/gate success; engine/Tidy/Format
were NOT_APPLICABLE/skipped, not newly exercised engine checks. Published
prerelease/nonlatest [evidence-0015-T007](https://github.com/etherhum/aurore-engine-archive/releases/tag/evidence-0015-T007)
matches the merge; re-downloaded assets' native identities, jobs/gate,
owned cleanup, SHA256 and recursive CRC were verified. Its task ledger owns
the complete receipt/digests; the earlier validation-pending header was a
prepublication snapshot, not current closure.

- [x] F1501 — Jolt-backed, Jolt-free physics module/API and independent
      workers, with opaque backend-owned body handles (R1/R2; T004 delivered
      in PRs #76/#77, not feature/milestone acceptance).
- [x] F1502 — Public RigidBody/BoxCollider/SphereCollider components and
      approved ECS -> physics dependency (R3). As amended by ADR-0025 (0026:T002):
      one `Collider` component (box or sphere shape and a centre) replaces
      BoxCollider/SphereCollider.
- [x] F1503 — Sample-owned generation-aware root-entity synchronization,
      body lifetime/configuration reconciliation and motion driving (R4).
- [x] F1504 — Real-hardware falling/collision/settling physics_demo with
      clean validation/shutdown logs and screenshot evidence (R5/R6). T006
      actual local GPU/quality/review and full run38412500293 all11 checks pass;
      PR#84 exact-head merged at2b63a8b1, owned cleanup and published native
      evidence-0015-T006 receipt/assets/digests/CRC verified before closure.
- [x] F1505 — Real-Jolt CPU behavior validation for fixed accumulation,
      bounded delta, invalid input, sync lifetime and driving (R7). T004 backend
      smoke/regressions plus T005 sync17 cases/262 assertions and independent
      CPU smoke pass with observed protected source/receipt delivery in #80/#81.

Owning requirements/design/evidence: `.specify/specs/0015-physics-foundation/`.
Phase 13b playable controller remains an approved later physics milestone;
the older immediate-next wording is historical. Approved M16-M25 authoring,
visual quality and collision authoring precede it ([ROADMAP](ROADMAP.md) /
[ADR-0016](docs/decisions/ADR-0016-scene-authoring-priority.md)). Controller
is not delivered by these foundation features.

## Development protocol maintenance (0016; not engine milestone M16)

- [x] F1601 — Evidence-backed task/requirement/architecture reconciliation.
- [x] F1602 — Preserved coherent, explicitly unapproved M15 drafts at maintenance delivery; subsequently approved separately in 0015:T001 on 2026-10-12.
- [x] F1603 — OMP one-task resume protocol and minimal task template.
- [x] F1604 — Compact checkpoint/index and read-only state consistency.
- [x] F1605 — Executable quality gates, explicit blocking/advisory policy and native adapter safety.
- [x] F1606 — Scoped verification/review and convention-compliant PR #62; nine CI checks observed green at a88205b.
- [x] F1607 — Active main ruleset24792104 requires PR/nine strict checks, blocks force push/deletion and has no administrator bypass.

Owning requirements/evidence: `.specify/specs/0016-development-protocol/`.

## Task-final CI and clean delivery maintenance (0017; not engine M17)

Original two-runner/applicable CI and guarded merge delivered2026-10-12 in
T001-T005/PRs#64-#71. Human-approved2026-10-13 T006 changes publication
to one PR plus same-private-repository durable evidence release (ADR-0015),
preserving all actual acceptance/approval/CI/merge/cleanup gates. T001-T006
remain COMPLETE (2026-10-13), with verified evidence and convergence.
Human-approved2026-10-14 T007 is COMPLETE: focused local validation and
single-pass context/evidence handling, unchanged full protected CI/delivery.
Local contract review plus observed terminal delivery converge the amendment.
No engine/physics change or new product approval.

- [x] F1701 — Draft-gated task-final CI without duplicate main push runs.
- [x] F1702 — Conservative documentation applicability and mandatory
      fail-closed quality-gate; retain all existing full-code checks.
- [x] F1703 — Two isolated local NETWORK SERVICE runners and measured
      overlapping jobs, with eight build workers per runner job.
- [x] F1704 — Native protected exact-head merge and remote/local branch
      cleanup; T001-T005's historical receipt deliveries remain preserved.
- [x] F1705 — One PR per atomic task with durable same-repository final CI/
      actual delivery receipt; verify terminal proof before successor recovery.
      No receipt/closure PR, direct main bookkeeping or fabricated future pass.
      T006 PR#83 MERGED at f3b01e82; full run38404578817 all11 jobs/gate
      accepted; owned cleanup observed. Published prerelease/nonlatest
      evidence-0017-T006 assets/native identities/digests/CRC independently
      re-downloaded and verified twice; exact tag/merge match.
- [x] F1706 — Focused local build/tests/real smoke with risk-triggered
      expansion; unchanged full protected CI, live acceptance and approvals.
      T007 PR#90 reviewed2b14b509 merged07d7b870; full run38569639917 all11
      checks/gate accepted, owned cleanup and published re-downloaded
      evidence-0017-T007 native identities/assets/digests/CRC verified.
      Exact identities and convergence are owned by the task ledger; these
      observed late facts travel only on ordinary0018:T003a.

Delivery/convergence recovery (2026-10-13): archived review and verified
T001-T006 evidence establish code/spec/plan/tasks convergence. The former
[v]/pending record was a prepublication snapshot. Late clerical rollups are
carried in the next ordinary0015:T006 PR under ADR-0015, not a closure PR or
direct main write. No GPU demo applies to maintenance; M15 remains incomplete
and no T007/T008 completion or new product approval is implied.
This paragraph is the older maintenance-delivery record: “M15 remains
incomplete” described that checkpoint, not today's state. M15 T007 is now
complete as recorded above; the original maintenance proof is unchanged.

Owning requirements/evidence: `.specify/specs/0017-ci-task-delivery/`.

## Approved scene-authoring catalog — pending implementation (2026-10-13)

Human approval: “Alright seems good to me, document all of this (roadmap,
project status, ETC) so we can start work on it at the next /new and /next.”
This approves product scope/order, not unchosen API, memory/ownership,
renderer or serialization designs. [ROADMAP](ROADMAP.md) owns ordering and
long-term non-goals; [ADR-0016](docs/decisions/ADR-0016-scene-authoring-priority.md)
records approval boundaries. Each future bundle must preserve explicit human
design gates. No entry below is implemented. Historical catalog counts/IDs
above remain as delivered; maintenance features 0016/0017 are not engine M16/M17.

### M16 / Phase 11c — Viewport selection (feature 0018)

- [x] F1801 — Real viewport click picking and one shared entity selection
      synchronized with hierarchy, inspector and transform gizmo.
- [x] F1802 — Exclude gizmo/UI/camera input; stale entity and scene-change
      guards; no collider-only selection or mock hit-test substitute.
- [x] F1803 — Sane fresh default dock layout; real GUI/edge acceptance.

First executable bundle: [0018 spec](.specify/specs/0018-editor-viewport-selection/spec.md).
T000 documentation/handoff delivery is independently verified through PR#86
and evidence-0018-T000. T001's exact human receipt accepts ADR-0017's bounded
GPU synchronous packet/submitted-frame behavior; PR#87/evidence-0018-T001
terminal delivery is independently verified before T002. Shared-selection/
lifecycle and corrected gizmo interaction are delivered through sole PR#88,
reviewed8e62e9c/merge6e5cefa, full run38551236589 all11 checks and verified
published evidence-0018-T002 receipt/assets/owned cleanup. [Owning acceptance receipt](.specify/specs/0018-editor-viewport-selection/tasks.md#t002-final-local-acceptance-receipt-2026-10-14)
qualifies only T002, not whole-feature completion. T003 bounded RHI capability
is delivered through sole PR#89, reviewed16d3ca89/mergeae35a075, full
run38562528464 all11 checks and verified evidence-0018-T003 receipt/assets/
owned cleanup. T003a's production full-handle ID mesh/frame path is delivered
through sole PR#91, reviewed7b916915/merge5334025a, full run38582024166 all11
checks and verified evidence-0018-T003a receipt/assets/owned cleanup. T004's
image-local left-click routing is delivered through sole PR#92, reviewed
49fa0746/merge480501ea, full run38591956291 all11 checks and verified
evidence-0018-T004 receipt/assets/owned cleanup. T005 (fresh dock layout that
never replaces an existing ini), T006 (live acceptance, KI-0015 minimize fix) and
T007 (convergence, 0019 bundle) were delivered on the one-time ADR-0015 close-out
PR#93 (reviewed bd781ac3, merge 8696fff3, full run38598090298 all11 checks) with
verified published evidence-0018-T007 receipt/assets/owned cleanup (2026-10-15);
M16 is COMPLETE and F1801-F1803 are checked by this observed delivery.

### M17 / Phase 11d — Authoring essentials (feature 0019 reservation)

- [x] F1901 — Persistent entity names, duplicate and frame selection.
- [x] F1902 — Undo/redo covering create/delete/transform edits, split into
      bounded tasks with explicit architecture gates; duplication's
      parent-child policy is not silently selected.

Bundle (COMPLETE 2026-10-15): `.specify/specs/0019-editor-authoring-essentials/`. 0019:T000 (the human's exact 2026-10-15 approval of [ADR-0018](docs/decisions/ADR-0018-editor-authoring-essentials.md): optional Name, subtree duplicate, editor-local command+snapshot history, retained MeshBounds, shortcut/Hierarchy surface) is delivered (PR#94, evidence-0019-T000 verified 2026-10-15). T001 (persistent names: `ecs::Name`, optional `"Name"` scene entry, Inspector field, Hierarchy label) is delivered (PR#95 merged at `c7ebc3d0`, run 38707293834). T002 (frame selection: retained `MeshBounds`, `editor/frame_selection`, `F` key and Hierarchy `Frame Selected`) is delivered (PR#98 merged at `3b2ec817`, run 38716894838). T003 (subtree duplicate: `editor/entity_ops`, `Ctrl+D`, Hierarchy `Duplicate`) is delivered (PR#99 merged at `ff9a5d90`, run 38720618437). T004 (undo/redo history core: `editor/edit_history`, bounded linear history with handle rewrite, cleared by a committed scene load) is delivered (PR#100 merged at `09ef2187`, run 38728131298). T005 (every editor edit recorded; `Ctrl+Z`/`Ctrl+Y`/`Ctrl+Shift+Z` and Hierarchy Undo/Redo; reparent refuses cycles, KI-0016) is delivered (PR#101 merged at `9ead54ad`, run 38733768096). T006 (the complete live GUI/log matrix, no defect found) and T007 (convergence record and the prepared 0020 bundle) are delivered through sole PR#102 under the one-time ADR-0015 exception (merged at `5f29fe1b`, documentary run 38741481615; verified 2026-10-15). F1901/F1902 are checked by this observed delivery.

### M18 / Phase 12b-import — Project assets/static import (feature 0020 reservation)

- [x] F2001 — User-facing import/project-managed external files; UUID→path
      catalog and restart resolution, including built-in assets.
- [x] F2002 — Richer static opaque glTF 2.0, preferred self-contained GLB
      with .gltf/tinygltf and sidecar identity retained; node transforms,
      multiple needed primitives, normals/UVs; explicit unsupported
      input/extension diagnostics. No FBX/OBJ/skinning/animation.

Bundle (COMPLETE 2026-10-16): `.specify/specs/0020-project-assets-static-import/` (spec, plan, research, tasks T000, T001, T002, T002a, T002b, T003, T003a, T004, T005). T000 recorded the human's architecture approval ([ADR-0019](docs/decisions/ADR-0019-project-assets-static-import.md): project folder + derived catalog, built-in cube id, model asset with sub-meshes/split vertex streams/node hierarchy, OS file dialogs, File/Edit menu bar, eager resolution) and is delivered (PR#103). T001 (engine `Project`/`AssetCatalog`/`AssetManager::{resolve, resolve_path, register_builtin_mesh}`, the cube's fixed built-in id, the `projects/Sandbox` default project) is delivered (PR#104); T002 (the static glTF model importer: sub-mesh table, normal/UV attribute stream, node hierarchy, diagnostics) is delivered (PR#105); T002a (platform `open_file_dialog`/`save_file_dialog`) is delivered (PR#106); T002b (the editor File/Edit menu bar with Load/Save/Save As through the OS dialogs, Quit, Undo, Redo, Duplicate, Frame Selected) is delivered (PR#107); T003 (`--project`, eager catalog resolution of scene mesh references that keeps unresolved ones, the Scene panel unresolved count, the default `Assets/Scenes` folder) is delivered (PR#108); T003a (`File > Import Mesh...`: validate first, import in place or copy into `Assets/Models/<stem>/` without overwriting, sidecar and catalog entry, the node hierarchy placed as one undoable entry, specific refusal messages) is delivered (PR#109); T004 (the complete live V-GUI acceptance matrix on the real editor, no source change) is delivered (PR#110); T005 (final convergence/DoD and the prepared M19 bundle) is delivered (PR#111, reviewed 71f9d6ec, merge af7aabd2). F2001/F2002 are checked by this observed delivery.

### M19 / Phase 12c-lit — Editor lit scenes (feature 0021 reservation)

- [x] F2101 — Reusable editor scene-rendering integration of delivered
      sample PBR/directional/point/clustered-light/directional-CSM capability,
      not a duplicate sample renderer or claim it is already in the editor.
- [x] F2102 — Editor light authoring and persistent lights.

Bundle (COMPLETE 2026-11-03): `.specify/specs/0021-editor-lit-scene-rendering/` (spec, plan, research, tasks T000, T001, T001a, T002-T007). T000 recorded the human's architecture approval ([ADR-0020](docs/decisions/ADR-0020-editor-lit-scene-rendering.md): `engine/scene_renderer` module extracted from `lighting_demo` with that sample migrated, additive RHI calls, three vertex streams, per-draw winding variants, `ecs::Light` with an optional additive scene entry, one shadowed directional light, Create/View menus, light markers) and is delivered (PR#112); T001 (the additive RHI calls) is delivered (PR#114); T001a (the `engine/scene_renderer` module extracted from `lighting_demo`, the shader permutations and the in-backend fix for the light/cascade upload race) is delivered (PR#115); T002 (the editor's Viewport (unlit) and Renderer (lit) tabs drawn by the scene renderer, ambient only until a light exists) is delivered (PR#116); T003 (the `ecs::Light` component and its optional scene entry) is delivered (PR#117); T004 (the per-frame light feed, the demo `Sun`, the Create menu and Hierarchy buttons, the Inspector entry, the undoable `LightEdit`, the pickable light markers and the `LightData` shader padding fix) is delivered (PR#118); T005 (the sun's shadows in the Renderer tab only, and the `ShadowCascadeData` shader padding fix) is delivered (PR#119); T006 (the live acceptance and the measurements) is delivered (PR#120); T007 (the Code vs Spec vs Plan vs Tasks/DoD convergence, the demo and the prepared 0022 bundle) is delivered (PR#121, reviewed 818e1f1b, merge acddab52, run 41457896572; verified 2026-11-03 with gh/git). F2101/F2102 are checked on that observed delivery (the M18 precedent).

### M20 / Phase 12d-materials — Textured PBR assets (feature 0022 reservation)

- [x] F2201 — Persistent material/texture references, assignment/inspector;
      base-color, normal, roughness, metallic and AO maps.
- [x] F2202 — Normals/UVs/tangents, sRGB color versus linear data maps and
      mipmaps; PNG/JPEG/u8 ordinary-image path distinguished from float HDR
      IBL. An RGBA8-sRGB source path is not HDR/linear-data support.
- [x] F2203 — Small real licensed rock/wood/metal/calibration content;
      CC0 recommended, not automated website import or assumed permission.

Bundle (COMPLETE 2026-11-06): `.specify/specs/0022-textured-pbr-material-assets/` (spec, plan, research, tasks T000, T001, T002, T003, T003a, T004-T007). T000 recorded the human's architecture approval ([ADR-0021](docs/decisions/ADR-0021-textured-pbr-material-assets.md): sidecar `kind` and `*.material.json`/PNG/JPEG asset kinds, the colour-space role on the material slot, an additive `Device::create_texture` with blit mips, a 64 B `MaterialParams`, import-time MikkTSpace tangents, the optional `MaterialRef` scene component, no glTF material import in M20) and is delivered (PR#122); T001 (the additive RHI texture path: `Device::create_texture`, bounded slot allocators, the trilinear/anisotropic shared sampler) is delivered (PR#123); T002 (the optional sidecar `kind`, the texture and material assets, the catalog enumeration, the resident texture/material caches and the licensed ambientCG/Khronos content) is delivered (PR#124); T003 (import-time MikkTSpace tangents with the `mikktspace` dependency, the 36 B mesh attribute record and the instanced vertex shader's world tangent) is delivered (PR#125); T003a (the 64 B `MaterialParams`, the fragment shader's five runtime-branched map slots and the frame-synchronized `update_material`) is delivered (PR#126); T004 (the optional `MaterialRef` scene component, per-entity material draws and the removal of `MeshRenderer::material`) is delivered (PR#127); T005 (the Inspector Material entry, undoable assignment and material edits, texture slots and saving dirty materials) is delivered (PR#128, reviewed f1f377f8, merge d366bcd5, run 41818876943; verified 2026-11-05 with gh/git, branch absent) and T006 (the complete real-editor material and persistence acceptance, a documentation-only delta) is delivered (PR#129, reviewed 2fac7f6e, merge 7821a61a, run 42029286955; verified 2026-11-05 with gh/git, branch absent) and T007 (the M20 convergence, three convergence fixes and the documentation-only M21 bundle) is delivered (PR#130, reviewed a4a552cf, merge 7516dc4f, full run 42062427167 with all 11 jobs success including `quality-gate`; verified 2026-11-06 with gh/git, branch absent). F2201-F2203 were checked on the ordinary 0023:T000 branch once the delivery of T007 was verified (the 0021 pattern); the editor draws persistent material and texture assets, and an entity without a `MaterialRef` keeps the session-only default material and `DemoColor`.

### M21 / Phase 12b-browser — Asset browser placement (feature 0023 reservation)

- [x] F2301 — Searchable mesh/material/texture catalog, renderer-backed
      thumbnails and preview pane; basic lists may appear earlier.
- [x] F2302 — Asset drag/drop into viewport, explicit placement rule and
      create-selected entity; hierarchy reparenting is not asset instancing.

Bundle (COMPLETE 2026-11-28): `.specify/specs/0023-asset-browser-placement/` (spec, plan, research, tasks T000-T006). T000 recorded the human's architecture approval ([ADR-0022](docs/decisions/ADR-0022-asset-browser-placement.md): an editor browsing model with an additive catalog revision/cached view and rescan and the sidecar unchanged, a second preview-only scene renderer with a fixed light rig and no RHI change, transient preview loads, an in-memory thumbnail LRU, ground-plane-else-orbit-distance placement at the scene root, an `AURORE_ASSET` payload with mesh drop and material-on-entity drop, a bottom Assets dock) and is delivered (PR#131, reviewed 2532d0cd, merge 3c19ef1c, run 42209915582; verified 2026-11-06 with gh/git, branch absent); T001 (the `AssetCatalog` revision/cached view/`replace`, `AssetManager::rescan_project`, the ImGui-free browsing model and the dockable Assets panel with View > Assets: a basic list of the project's meshes, materials and textures with search and kind filter, no previews yet) is delivered (PR#132, reviewed 37dfc5ca, merge 06710f8d, run 42220698815; verified 2026-11-06 with gh/git, branch absent); T002 (`AssetManager::begin_preview()` and the move-only `PreviewScope`: textures, materials and meshes loaded for a preview outside the resident caches, resident assets reused, one transient load per frame, released at scope end; the resident resolve paths share its decode and creation code; no RHI change) is delivered (PR#133, reviewed 01d7b03f, merge a73df1a4, run 42227343678; verified 2026-11-06 with gh/git, branch absent); T003 (the second preview-only `SceneRenderer` with the additive `FrameInput::upload_lights`/`SceneRendererDesc::light_culling` options and the preview-rig instance flag, the in-memory 256-entry thumbnail LRU with pooled images and ImGui sets, the sphere/quad previews, the 256 px preview pane and placeholders in the Assets window, invalidation on material edit, rescan and project change; no RHI change) is delivered (PR#134, reviewed e18fe7c0, merge c3e6d617, run 42236937057; verified 2026-11-06 with gh/git, branch absent); T004 (the `AURORE_ASSET` payload from the Assets rows, the Viewport and Renderer image drop targets with the hover marker, the ImGui-free cursor ray and drop rule, the cataloged-mesh placement helper as one selected undoable step at the scene root, the material drop on the entity under the drop texel; no RHI, schema or dependency change) is delivered (PR#135, reviewed 5f59e552, merge 4ea3b01b, run 42257507726; verified 2026-11-09 with gh/git, branch absent); T005 (the complete live acceptance and the measurements, `docs/performance/asset-browser-baseline.md`; no product code change) is delivered (PR#136, reviewed dd7d9a97, merge 42f1c75a, run 42596970967; verified 2026-11-09 with gh/git, branch absent); T005a (the preview slot reserve: two additive read-only `Device` free-slot queries and a reserve of 32 texture and 8 material slots for the scene, approved by the human on 2026-11-09 after the convergence review) is delivered (PR#137, reviewed 10ee5dda, merge 9ca0972d, run 42604058913; verified 2026-11-09 with gh/git, branch absent); T006 (the M21 convergence with the independent review, the `AssetPreview` policy extracted into the device-free `PreviewState` with CPU tests, four review fixes, TD-0009, the DoD record, the demo and the documentation-only M22 bundle) is delivered (PR#138, reviewed 591029cd, merge 2c6ac946, run 42608656024; verified 2026-11-28 with gh/git, branch absent) and M21 is COMPLETE (T002 transient loading and T003 renderer/cache/UI were swapped from the draft).

### M22 / Phase 12e-skylight — HDR skylight (feature 0024 reservation)

- [x] F2401 — Float-preserving HDR load and actual diffuse/specular IBL,
      roughness filtering/BRDF support; optional visible environment is not
      a substitute for lighting.
- [x] F2402 — Environment intensity/orientation authoring; exposure-control
      scope at human design gate, no mandatory autoexposure/full GI.

Bundle (COMPLETE 2026-12-01): `.specify/specs/0024-hdr-skylight/` (spec R1-R10, plan, research with the T000 decision packet, tasks T000, T001, T001a, T002, T003, T003a, T004-T007). T000 recorded the human's architecture approval ([ADR-0023](docs/decisions/ADR-0023-hdr-skylight.md): Radiance `.hdr` only through stb with no new dependency, a fourth `environment` asset kind, a GPU compute build of the specular chain and the BRDF lookup in a blocking one-shot job with the 9 diffuse numbers on the CPU, additive RHI calls and device-global set-0 bindings 7-9, previews isolated from the environment, one optional scene-level environment entry with yaw only, intensity as the only brightness control and an opt-in background, no new module) and is delivered (PR#139, reviewed b943854a, merge 1f9aab3c, run 46156159264; verified 2026-11-28 with gh/git, branch absent); T001 (the sampled-image RHI path: `Format::R16G16B16A16_SFLOAT`, `Device::create_sampled_image`, `bind_environment`/`update_environment`, set-0 bindings 7-9 with placeholders) is delivered (PR#140), T001a (the compute side: `Device::run_compute_job` over a second descriptor set, the subresource-range `transition_image` and `ResourceState::ComputeShaderReadOnly`) is delivered (PR#141), T002 (the `environment` asset kind, the Radiance decoder and the licensed sample sky) is delivered via PR#142; T003 (the GPU environment build, the CPU diffuse projection and the resource owner) is delivered via PR#143; T003a (the lit shader lights with a bound environment through `FrameInput`) is delivered via PR#144; T004 (the scene-level environment authored in the Scene window, undoable, saved with the scene and built on load, no background pass yet) is delivered via PR#145; T005 (the optional environment background in the Renderer tab, never picked, and the preview isolation proof) is delivered via PR#146; T006 (the full live acceptance) is delivered via PR#147; T007 (the convergence, the DoD record and the M23 handoff: the 0025 spotlights bundle and the MAINT-0028 environment import command, which closes KI-0020) is delivered via PR#148.

### M23 / Phase 8c — Spotlights (feature 0025)

- [x] F2501 — Cone lights with a soft edge, placed and edited in the editor and
      saved with the scene: on surfaces, in the fog and on particles, with
      shadows for up to four at a time.

Bundle (APPROVED 2026-12-28, [ADR-0058](docs/decisions/ADR-0058-spotlights.md)): [0025-spotlights](.specify/specs/0025-spotlights/spec.md) with R1-R10 and tasks T001-T008. Shadows of point lights remain unscheduled.

### M24 / Phase 13a-authoring — Collision authoring (feature 0026 reservation)

- [x] F2601 — Explicit collision authoring before controller; visible
      imported meshes are not automatically physical. Preserve root-entity,
      meter, box/sphere and runtime-ID nonserialization boundaries.
- [x] F2602 — Approve broader collider/physics-component persistence designs
      explicitly before implementing them; final reference acceptance must
      exercise preserved collider references under the approved design.

Bundle (COMPLETE 2026-12-03, the first stage of the playable-character block, ADR-0024): `.specify/specs/0026-collision-authoring/` (spec R1-R8, plan, research with the source facts, tasks T000, T001, T002, T002a, T003, T003a, T004, T005; T000 recorded the priority and opened the bundle, T001 obtained the human's architecture approval recorded as [ADR-0025](docs/decisions/ADR-0025-collision-authoring.md): one `Collider` component with a shape variant and a centre, saved with the scene, an ImGui outline overlay, capsule with M28; T000-T005 are delivered (PR#150, #151, #152, #161, #162, #164, #165, #166); T005 converged the stage and prepared the M26 bundle). The editor Play/Stop preview is M26, not this stage.

### M25 / Phase 12f-reference — Reference scene acceptance (feature 0027 reservation)

- [ ] F2701 — Incrementally developed persistent floor/rocks/props scene,
      dielectric/metal materials and controlled lighting; use it throughout
      earlier stage acceptance, not only at the capstone.
- [ ] F2702 — Import/place/edit/save/restart/reload preserves mesh/material/
      texture/light/collider references; inspect actual logs, final capstone
      (after the playable walking skeleton, ADR-0024).

Bundle (APPROVED 2026-12-29, [ADR-0061](docs/decisions/ADR-0061-nature-reference-scene.md)): [0027-reference-scene-acceptance](.specify/specs/0027-reference-scene-acceptance/spec.md) with R1-R9 and tasks T001-T008, after M52 and M53. The scene is a forest valley with a camp; the floor and props came with M30 and the metals with M20. M17–M25
paths are reservations, not existing implementation plans. M16's final
handoff prepares the real 0019 bundle. Phase 12b cooking/streaming/broad hot
reload, terrain, full GI, ray tracing and all-format import remain deferred;
Phase 14+ direction and historical acceptance are unchanged.

### M26-M31 / Phases 13c-13g — The playable-character block (reservations from ADR-0024, 2026-12-03)

- [x] F2901 — M26 editor Play/Stop: the physics synchronization becomes engine
      code; Play runs authored bodies in the editor and Stop restores the scene
      exactly. Reserved path: `.specify/specs/0029-editor-play-stop/`.

Bundle (COMPLETE 2026-12-04, prepared by 0026:T005): `.specify/specs/0029-editor-play-stop/` (spec R1-R8, plan, research with the source facts, tasks T000, T001, T002, T002a, T003-T005; T000 obtained the architecture approval, [ADR-0026](docs/decisions/ADR-0026-editor-play-stop.md): an `aurore_simulation` module, a runtime copy restored by swap at Stop, edits discarded at Stop, Play/Pause/Step/Stop; T000-T005 are delivered (PR#167-PR#173); T005 prepared the M27 bundle).

- [x] F3001 — M27 input actions: named move/look/jump actions over keyboard,
      mouse and gamepad, cursor capture. Reserved path:
      `.specify/specs/0030-input-actions/`.

Bundle (COMPLETE 2026-12-04, prepared by 0029:T005): `.specify/specs/0030-input-actions/` (spec R1-R8, plan, research with the source facts, tasks T000, T001, T001a, T002, T003-T005; T000 obtained the architecture approval, [ADR-0027](docs/decisions/ADR-0027-input-actions.md): a new `aurore_input` module, GameInput gamepads from vcpkg, click-to-capture with Escape releasing first, fixed default bindings, one tick clock in `aurore_simulation`, an Input panel; T000-T005 are delivered (PR#174-PR#180; T004 proved the live matrix with a PS5 DualSense); T005 prepared the M28 bundle).

- [x] F3101 — M28 character controller (Phase 13b proper): a capsule character
      on the Jolt character support behind the Jolt-free interface. Reserved
      path: `.specify/specs/0031-character-controller/`.

Bundle (COMPLETE 2026-12-04, prepared by 0030:T005): `.specify/specs/0031-character-controller/` (spec R1-R8, plan, research with the source facts, tasks T000, T001, T002, T002a, T003-T005; T000 obtained the architecture approval, [ADR-0028](docs/decisions/ADR-0028-character-controller.md): Jolt `CharacterVirtual` behind a Jolt-free character API with a private capsule, a `CharacterSystem` in `aurore_simulation`, a saved `CharacterController` component with tunable fields, `move` relative to the view's yaw at Play start, a committed course scene; T000-T005 are delivered (PR#181-PR#188; T004's live matrix was partly executed and the rest waived by the human); T005 prepared the M29 bundle).

- [x] F3201 — M29 character camera: a camera component and a third-person follow
      camera with obstruction handling. Reserved path:
      `.specify/specs/0032-character-camera/`.

Bundle (COMPLETE 2026-12-04, prepared by 0031:T005): `.specify/specs/0032-character-camera/` (spec R1-R8, plan, research with the source facts, tasks T000, T001, T001a, T002-T005; T000 obtained the architecture approval, [ADR-0029](docs/decisions/ADR-0029-character-camera.md): a saved `Camera` component, a per-tick `CameraSystem` in `aurore_simulation`, a Jolt-free sphere cast pulling the camera in, the follow camera rendering in Play, `move` relative to the live camera yaw, the extended character course; T000-T005 are delivered (PR#189-PR#195; T004's unexecuted live matrix waived by the human, not passed); T005 prepared the M30 bundle).
- [x] F3301 — M30 playable walking skeleton: vertical slice #5 on a starter scene
      in Play, with smooth (interpolated) motion. Reserved path: `.specify/specs/0033-playable-walking-skeleton/`.

Bundle (COMPLETE 2026-12-05, prepared by 0032:T005): `.specify/specs/0033-playable-walking-skeleton/` (spec R1-R6, plan, research with the source facts, tasks T000-T005; T000 obtained the decisions, [ADR-0030](docs/decisions/ADR-0030-playable-walking-skeleton.md): a generated starter scene with the sky, four committed Poly Haven CC0 props, static colliders plus pushable crates, File > Load, render interpolation of everything that moves in Play; T000 delivered (PR#196), T001 delivered (PR#197), T001a delivered (PR#198), T002 delivered (PR#199), T003 delivered (PR#200), T004 delivered (PR#201), T005 converged M30 and prepared the M31 bundle (PR#202); the human chose M31 as the next stage on 2026-12-05).
- [x] F3401 — M31 character polish: a character mesh and facing (interpolation moved to M30 by ADR-0030, 2026-12-04).
      Bundle (COMPLETE 2026-12-05, prepared by 0033:T005 after the human chose M31 next): `.specify/specs/0034-character-polish/` (spec R1-R6, plan, research, tasks T000-T005; T000 obtained the decisions, [ADR-0031](docs/decisions/ADR-0031-character-body-facing.md): a blocky body of three built-in cubes as children of the player with a Steel visor, the simulation turning the root's yaw toward the move direction at 720°/s, no editor rule change; T000-T004 delivered (PR#203-PR#207); T005 converged M31 and prepared the M32 bundle (PR#208)).

These paths are reservations, not plans; each milestone's final task prepares
the next real bundle, and every design stays gated in that bundle's first task.

### M32-M37 / Phases 17a-17e and 16a — The nature and atmosphere block (ADR-0032, 2026-12-05)

- [x] F3501 — M32 physical sky and sun: an atmosphere-model sky set by the sun
      direction, a sun disc agreeing with the directional light, aerial perspective,
      sky lighting, authoring and persistence.

Bundle (COMPLETE 2026-12-06, PR#209-PR#218; prepared by 0034:T005 after the human chose the nature and atmosphere block): `.specify/specs/0035-physical-sky/` (spec R1-R8, plan, research, tasks T000, T001, T001a, T001b, T002, T002a, T002b, T003, T004, T005; T000 obtained the decisions, [ADR-0033](docs/decisions/ADR-0033-physical-sky-atmosphere.md): Hillaire 2020 lookup tables on the GPU with RHI additions, physical light units with EV100 and scene format version 2 with a look-preserving migration, a froxel aerial-perspective volume, the environment rebuilt from the sky on change, a `sky` entry, a new generated sky scene; T001-T003 implemented the design, T004 proved it live (PR#210-PR#217); T005 converged M32 (PR#218)).

- [x] F3601 — M33 volumetric fog and light shafts: participating media near the
      camera lit by the sun and the sky, light shafts from the sun's shadows, a
      stable image, authoring and persistence.

Bundle (COMPLETE 2026-12-07, PR#219-PR#228; opened 2026-12-06 by 0036:T000; prepared by 0035:T005 from the ADR-0032 reservation): `.specify/specs/0036-volumetric-fog/` (spec R1-R8, plan, research, tasks T000, T001, T001a, T002, T002a, T002b, T002c, T003, T004, T005; T000 obtained the decisions, [ADR-0034](docs/decisions/ADR-0034-volumetric-fog-hdr-post.md): an AAA-style froxel volume with analytic height fog beyond, an HDR target and post pass, height fog with animated noise, sun shafts, sky ambient and point lights, temporal reprojection, scene format version 3, a generated fog scene; T001-T003 implemented the design (PR#220-PR#226), T004 proved it live (PR#227); T005 converged M33 (PR#228)).

- [x] F3701 — M34 terrain: a ground surface with relief, dirt, grass and rock
      materials blended by approved rules, collision the character walks on,
      authoring and persistence.

Bundle (COMPLETE 2026-12-09, PR#229-PR#241; opened 2026-12-07 by 0037:T000; prepared by 0036:T005 from the ADR-0032 reservation): `.specify/specs/0037-terrain/` (spec R1-R8, plan, research, tasks T000, T001, T001a, T002, T002a, T002b (split from T003 on 2026-12-08), T003, T003a, T003b, T003c, T003d (added 2026-12-09 for KI-0022, [ADR-0036](docs/decisions/ADR-0036-reverse-z-view-range.md)), T004, T005; T000 obtained the decisions, [ADR-0035](docs/decisions/ADR-0035-terrain-layered-materials.md): a chunked height field with CDLOD morphing, a height-blended splat map with triplanar rock, a private Jolt height field, generate/import plus sculpt and paint brushes, scene format version 4; T001-T003d implemented the design (PR#230-PR#239), T004 proved it live (PR#240); T005 converged M34 (PR#241)).

- [x] F3801 — M35 vegetation: grass and plants scattered over the terrain by
      approved rules, alpha-tested leaves with shadows, instancing, wind,
      authoring and persistence.

Bundle (COMPLETE 2026-12-11, PR#242-PR#255; opened 2026-12-09 by 0038:T000; prepared by 0037:T005 from the ADR-0032 reservation): `.specify/specs/0038-vegetation/` (spec R1-R9, plan, research, tasks T000, T001, T002, T002a, T003, T003a, T003b, T004, T004a, T004b, T005, T005a, T005b (added 2026-12-11 for the grass shadows), T006; T000 obtained the decisions, [ADR-0037](docs/decisions/ADR-0037-vegetation-gpu-driven-foliage.md): imported alpha-tested cards plus procedural grass blades, GPU-driven culling with indirect draws, Crysis-style bending with one scene wind shared with the fog, stored instances filled by rules and edited by brushes, tree collision and grass bending around the character, scene format version 5 with a `.veg` sidecar, a small CC0 set with an informational measurement); T000-T005 delivered (PR#242-PR#252: the decisions, alpha-tested, double-sided, translucent foliage materials, the vegetation data, the scene wind and scene format version 5, then the scatter-by-rules fill, the Add/Erase brushes and the terrain re-snap, then the GPU culling and indirect drawing of the stored plants, then their bending in the shared wind, then the procedural grass with character bending, then the vegetation authoring in the editor, then the tree trunks colliding in Play, then the five CC0 plant models and the generated vegetation scene, then the live acceptance on the real editor); T006's convergence review found that the grass casts no shadows and the human chose a fix task (T005a records it, T005b implements it with the per-cascade texel shadow offset, PR#253-PR#254); T006 converges M35 without an M36 bundle (deferred by the human 2026-12-11).

Deferred after it (2026-12-11, ADR-0032 amendment: the human will choose the next milestone), in order when the block resumes: M36 volumetric clouds; M37 GPU particles; then M25 (F2701, F2702) as the nature reference-scene capstone. M23 (F2501) was deferred until after the block; the human resumed it before M25 (2026-12-28).

### M38+ / Phase 0b — The agentic and cross-platform foundation program (ADR-0038, 2026-12-11)

- [x] F3901 — M38 audit: a read-only, evidence-backed audit of code, build,
      tests, CI and protocol, and the human-approved re-plan of the program.

Bundle (COMPLETE 2026-12-11, PR#256-PR#257; opened by 0039:T000): `.specify/specs/0039-agentic-audit/` (spec R1-R5, plan, research, tasks T000, T001). T000 delivered (PR#256); T001 records the human's re-plan (ADR-0038 amendment). The later stages (agent tooling, architecture and cleanup, cross-platform base, native Metal backend, editor UI) are reserved in [ROADMAP](ROADMAP.md); their features are created when each stage is prepared.

- [x] F4001 — M39 workflow v2: same-PR delivery with one command, generated
      status and rollups, an evidence lint, a reduced per-PR CI with a nightly
      full matrix, CTest labels, `/objective` with one decision batch per
      objective, shorter instructions.

Bundle (COMPLETE 2026-12-12, opened by 0040:T000; prepared by 0039:T001): `.specify/specs/0040-workflow-v2/` (spec R1-R8, plan, research, tasks T000-T005); T005 converged M39 through the first `/objective` run.

- [x] F4101 — M40 agent harness: the editor's logic as a library, its state in
      `EditorApp`, a command registry, `--scene`/New Scene/`--log-file`, an
      agent-agnostic workflow (`.agents/`, `scripts/dev.ps1`).

Bundle (COMPLETE 2026-12-13, [demo](.specify/specs/0041-agent-harness/plan.md#human-demo), [ADR-0040](docs/decisions/ADR-0040-agent-tooling.md)): `.specify/specs/0041-agent-harness/` (spec R1-R8 with the objective's decision batch, plan, research, tasks T001-T004b and T008; R5-R7 and T005-T007 moved to 0042 by [ADR-0041](docs/decisions/ADR-0041-agent-agnostic-workflow.md)).

- [x] F4201 — M41 editor automation: persistent entity GUIDs (scene v6),
      component JSON get/set, a current-user endpoint, the `aurore` tool with
      its `aurore mcp` bridge, deterministic frames, colour capture, per-pass
      GPU timings, scenario replay, pixel-based reference checks (1080p, Git LFS),
      unattended runs.

Bundle (COMPLETE 2026-12-17, [demo](.specify/specs/0042-editor-automation/plan.md#human-demo), ADR-0040 as amended): `.specify/specs/0042-editor-automation/` (spec R1-R11, plan, research, tasks T001-T009 with T005a-T005c from 0041 by ADR-0041).

- [x] F4301 — M42 layering and hygiene: an `ecs` kernel on `core`, `world`,
      `procedural` and `scene_io` modules, `core::AssetId`, `expected` at module
      boundaries, crash-safe saves, a logging facade, UTF-8 paths, legacy samples
      retired, shared RHI test fakes.

Bundle (APPROVED 2026-12-17, [ADR-0042](docs/decisions/ADR-0042-layering-and-hygiene.md)): `.specify/specs/0043-architecture-layering/` (spec R1-R7 with the M42-M45 objective's decision batch, plan, research, tasks T001-T008 with T004b).

- [x] F4401 — M43 backend-neutral RHI: capabilities, per-pipeline push
      constants, safe frames, shader blobs and library with a Metal probe, GPU
      layouts generated from Slang, an upload service, a bindless table plus
      typed parameter blocks, renderer features out of `rhi::Device`.

Bundle (APPROVED 2026-12-17, [ADR-0043](docs/decisions/ADR-0043-backend-neutral-rhi.md)): `.specify/specs/0044-backend-neutral-rhi/` (spec R1-R9, plan, research, tasks T001-T009).

- [x] F4501 — M44 graph-built frame pipeline: a complete render graph
      (buffers, compute, load/store, transient aliasing, async compute where
      faster), feature modules, CPU culling, quality profiles, an in-frame
      time-sliced sky rebuild.

Bundle (APPROVED 2026-12-17, [ADR-0044](docs/decisions/ADR-0044-graph-frame-pipeline.md)): `.specify/specs/0045-graph-frame-pipeline/` (spec R1-R7 with R3a-R3b, plan, research, tasks T001-T009 with T005a-T005b).

- [x] F4601 — M45 jobs and data at scale: enkiTS jobs shared with Jolt,
      settings-driven physics capacity with per-tile tree compounds, an asset
      database and budgeted residency with scene and preview handles,
      [world partition design](docs/decisions/ADR-0046-world-partition.md)
      and [load measurements](docs/performance/residency-load-baseline.md).

Bundle (APPROVED 2026-12-17, [ADR-0045](docs/decisions/ADR-0045-jobs-physics-scale-asset-residency.md)): `.specify/specs/0046-jobs-and-scale/` (spec R1-R7, plan, research, tasks T001-T008).

- [x] F4701 — M46 cross-platform foundations with Windows as primary, Apple Silicon
      CPU tests and tooling, native windows and input, ImGui via RHI, task selection
      by host and protected delivery from either machine.

Bundle (APPROVED 2026-12-21, [ADR-0047](docs/decisions/ADR-0047-cross-platform-foundations.md) and [ADR-0048](docs/decisions/ADR-0048-host-aware-delivery.md)) in [0047-cross-platform](.specify/specs/0047-cross-platform/spec.md) with R1–R7 and 22 tasks.

- [x] F4801 — M47 native Metal backend: the RHI on Metal 4 with metal-cpp, one layout
      for push constants, one GPU conformance suite for both backends and the first
      triangle on Apple Silicon.

Bundle (APPROVED 2026-12-23, [ADR-0051](docs/decisions/ADR-0051-metal-backend.md)): [0048-metal-backend](.specify/specs/0048-metal-backend/spec.md) with R1-R7 and tasks T001-T011.

- [x] F4901 — M48 the Mac editor and image parity: the editor, its automation and
      the samples on macOS, nine golden scenes compared with FLIP between backends,
      full Retina density and measured frame times.

Bundle (APPROVED 2026-12-24, [ADR-0052](docs/decisions/ADR-0052-mac-editor-and-image-parity.md)): [0049-mac-editor](.specify/specs/0049-mac-editor/spec.md) with R1-R8 and tasks T001-T012.

- [x] F5101 — M49 the editor's interface: our own widgets, style, font and icons,
      one view and a new arrangement, one table of keys, tools with local axes and
      snapping, a question before unsaved work is lost, several entities, described
      fields, a command palette.

Bundle (APPROVED 2026-12-24, [ADR-0054](docs/decisions/ADR-0054-editor-interface.md)): [0051-editor-ui](.specify/specs/0051-editor-ui/spec.md) with R1-R11 and tasks T001-T013.

- [x] F5001 — M50 simplified plants: automatic versions of each plant, cached on the
      machine, chosen on the GPU for each view and shadow cascade, with a dithered
      cross-fade.

Bundle (APPROVED 2026-12-24, [ADR-0053](docs/decisions/ADR-0053-plant-levels-of-detail.md)): [0050-vegetation-lod](.specify/specs/0050-vegetation-lod/spec.md) with R1-R7 and tasks T001-T006 and T005a.

- [x] F5201 — M36 volumetric clouds and weather: two layers of clouds and thin
      high clouds in one system with the fog, their inside, shadows and sky light,
      and weather states with a sequence.

Bundle (APPROVED 2026-12-26, [ADR-0055](docs/decisions/ADR-0055-volumetric-clouds.md)): [0052-volumetric-clouds](.specify/specs/0052-volumetric-clouds/spec.md) with R1-R10 and tasks T001-T012.

- [x] F5301 — M37 particles: dust, pollen and leaves in the wind, rain and snow from
      the weather, a map from above for cover, and wet surfaces.

Bundle (APPROVED 2026-12-27, [ADR-0056](docs/decisions/ADR-0056-particles.md)): [0053-particles](.specify/specs/0053-particles/spec.md) with R1-R10 and tasks T001-T011.

- [x] F5401 — M51 skeletal animation: a skinned character that idles, walks, runs,
      jumps and falls as its controller moves, with its clips chosen in the editor.

Bundle (APPROVED 2026-12-28, [ADR-0057](docs/decisions/ADR-0057-skeletal-animation.md)): [0054-skeletal-animation](.specify/specs/0054-skeletal-animation/spec.md) with R1-R10 and tasks T001-T010.

- [ ] F5501 — M52 time of day: a clock that moves the sun, a moon and stars at
      night, and an exposure that adapts to the image.

Bundle (APPROVED 2026-12-29, [ADR-0059](docs/decisions/ADR-0059-time-of-day.md)): [0055-time-of-day](.specify/specs/0055-time-of-day/spec.md) with R1-R10 and tasks T001-T007.

- [ ] F5601 — M53 glow and fire: glowing materials with a soft halo, and a
      campfire with embers, smoke and a flickering light.

Bundle (APPROVED 2026-12-29, [ADR-0060](docs/decisions/ADR-0060-glow-and-fire.md)): [0056-glow-and-fire](.specify/specs/0056-glow-and-fire/spec.md) with R1-R10 and tasks T001-T006.
