# Research: 0023 - Asset browser and placement

Prepared 2026-11-05 by 0022:T007. This file records the source facts of main `7821a61` (observed by Main and a read-only scout; nothing was built or run for it), the consequences M20 hands over, the unselected options and the measurement scenarios. It selects nothing: T000 re-verifies the facts against the then-current source, researches the external references (Unity, Unreal, Godot asset browser, thumbnail and drag/drop behavior, each with URL and access date), and presents the decision packet.

## Reading rules

Line numbers drift; re-grep before relying on one. Sizes are approximate line counts. A fact marked [INFERENCE] was not verified by running code.

## Source facts (observed 2026-11-05)

### The catalog lists id, path and kind only
- `AssetCatalog` (`engine/assets/include/aurore/assets/asset_catalog.hpp`, `.cpp` 153 lines): `CatalogEntry {id, relative_path, kind}` with kinds Mesh/Texture/Material; `scan`, `find`, `find_path`, `entries_of_kind` (a sorted copy rebuilt on every call), `add`, `size`, `diagnostics`. No remove, no change notification, no display name, no search, no tags or folders, no thumbnail or dimension data. The sidecar holds `id`, `content_hash`, `importer_name`, `importer_version` and `kind` only.
- The only rescan is `AssetManager::open_project`, called once at start (`editor/main.cpp`); `add` is called only by `import_project_mesh`, `import_project_texture` and `create_material_asset`. Files added outside the editor appear after a restart.
- A model is one mesh entry; its primitives are not listed; `AssetManager::find_nodes(id)` exposes a loaded model's node tree. The Sandbox project holds 2 meshes, 3 materials and 18 textures.
- The only list surfaces are the Inspector's texture and material combos (`editor/inspector_panel.cpp`); nothing lists meshes; `MeshRenderer` has no Inspector entry. `platform::open_file_dialog`/`save_file_dialog` are modal and used for Import Mesh, scene load/save and Choose Texture; there is no OS file drag-and-drop (`WM_DROPFILES`/`IDropTarget` are absent).

### Drag/drop exists only for hierarchy reparenting
- `editor/hierarchy_panel.cpp` (191 lines): payload type `"AURORE_HIERARCHY_ENTITY"` carrying a raw `ecs::Entity`; every node is a source and a target; a blank area reparents to a root; `EditHistory::reparent` refuses cycles (KI-0016). No asset payload exists and the viewport image has no drop target. `admit_viewport_pick` rejects picks while any payload is active (`editor/viewport_pick.cpp`, `drag_drop_active` set by `viewport_panel.cpp`). `editor/dock_layout.cpp` docks only Hierarchy, Inspector, Scene, Renderer and Viewport.

### The scene renderer renders one view per frame
- `SceneRenderer` (`engine/scene_renderer`, about 520 + 138 + 131 lines): `begin_frame(FrameInput)` then `record_prepasses` and `draw` inside the `render_frame` callback; it holds exactly one frame state, so a second `begin_frame` before recording overwrites the first.
- Lights, shadow cascades and cluster data are device-global and queued (`device.update_lights`, `update_shadow_cascades`; the latest call before a frame wins); the shadow map is `device.shadow_map_image()` (4 cascades x 2048); the light array is capped at 64. ADR-0020 documents "only one view with shadows; M21 needs per-view resources and a new approval". `choose_rendered_view` and `main.cpp` enforce one rendered view per frame. An unshadowed preview still reads whatever lights the last `begin_frame` uploaded.
- Lit pipelines are fixed at construction to an `R8G8B8A8_SRGB` colour format plus a `D32_SFLOAT` depth target, and the editor sets `entity_id_output = true`, which adds an `R32G32_UINT` attachment to every lit pipeline; a preview pass needs colour, depth and an id image of those formats, or a second `SceneRenderer` created with `entity_id_output = false` (its own six lit pipelines, shadow/culling pipelines and instance buffers; `kInstanceSlots = 2` is not tied to frames in flight, KI-0018).
- Per-draw material data fits the 128 B push constant (KI-0004): `material_index` selects any resident material, so a material preview needs no new field. A texture preview needs no renderer: the resident `rhi::Texture` can be wrapped for ImGui.

### Images in ImGui and the offscreen pass
- `editor/viewport_panel.cpp` (290 lines) creates colour, depth and id images with `device.create_image`, registers the colour image with `ImGui_ImplVulkan_AddTexture` and draws it with `ImGui::Image`; recreation on a size change calls `wait_idle`; teardown removes the set before `ImGui_ImplVulkan_Shutdown`. The ImGui descriptor pool holds 16 sets (the font plus two view images today). The offscreen pass is a direct command pass with manual transitions (KI-0003: an approved out-of-graph exception a preview pass would extend). KI-0015 (minimize and zero extent) must hold for any new image-owning panel.

### Resident assets have caps and no unload
- `AssetManager` keeps meshes, node trees, textures (keyed by id and role) and materials in no-unload caches (KI-0010); `update_material` leaves a replaced texture resident; the only free is `~AssetManager`. Caps: 1024 bindless textures and 256 material slots (64 B each). The editor holds 2 materials (default, error) and 1 texture (white) at start. A previewed material takes one slot and resolves up to five maps (the same image in colour and data roles makes two GPU textures; a 1K RGBA8 texture with a full chain is about 5.3 MiB [INFERENCE: arithmetic]; the measured ten textures of two five-map materials cost 40.6 MiB, `docs/performance/textured-material-baseline.md`).
- The RHI supports transient resources: `destroy_texture`, `destroy_material`, `destroy_buffer`, `destroy_image` are deferred by two frames through the deletion queue (TD-0002 resolved). What is missing is an `AssetManager` eviction path (ADR-0021 section 8 rejected unload for M20 and says to revisit when M21 previews create many transient materials or a cap becomes limiting).

### Entity creation and placement plumbing
- `EditHistory::insert_subtree(scene, selection, snapshot, parent)` instantiates a snapshot, selects its root and records one `InsertEdit` (undo removes the subtree); entries are capped at 256 and 16 MiB. `editor/asset_import.cpp` `build_model_snapshot` builds one entity per model node (a node with one primitive carries `MeshRenderer{id, first_index}`, several get "Primitive k" children, every drawable gets `kDefaultDemoColor`); `import_model` places the result as a child of the current selection, else a root, at the node transforms: there is no world-position rule. A browser placing an already-cataloged mesh needs the resolve/find/`find_nodes`/`build_model_snapshot` part split from the file-copy part.
- `collect_scene_draws` draws only entities with `Transform`, `MeshRenderer` and `DemoColor` (and a `WorldTransform`); `prepare_editor_scene` re-attaches `DemoColor` after a load. `assign_material` resolves before it records its `MaterialAssignmentEdit`.
- No ray, unproject or ray-plane helper exists in `editor` or `engine/core`; `core::perspective` has the Vulkan Y flip (`gizmo.cpp` undoes it for ImGuizmo). Placement signals that exist: the id-target texel under the cursor (`ViewportPanel::read_pixel`, valid for a submitted frame with a matching epoch), `viewport_texel_at`, the orbit camera target/distance, and `frame_entity` bounds (`MeshBounds`/`SubMesh` in `mesh_asset.hpp`).

## What M20 hands over (the handoff duty of 0022:T007)

1. **The asset kinds a browser lists:** mesh (a model, primitives unlisted), material (`*.material.json`), texture (PNG/JPEG with `kind: texture`); materials cannot be renamed or deleted from the editor; created or copied files stay when their assignment is undone; picking the same outside file twice is refused by the second copy (ADR-0021 section 9 as built).
2. **Preview rendering through the scene renderer and its one-shadowed-view limit** (above): a preview must not disturb the scene's lights and cascades; per-view state or a second renderer, with the device-global light/shadow/cluster state, is the central design question and may need a public RHI change (ADR-0003 gate).
3. **Material and texture lifetime under many previews:** the no-unload caches and the 1024/256 caps are the budget; a browser over hundreds of assets cannot make everything resident. Eviction or transient previews need a design (revisit of KI-0010/ADR-0021 section 8).
4. **The unscheduled glTF material/image import** (the importer logs "N material(s), M texture(s) and K image(s) ignored"; ADR-0021 section 7): sections 1-2 of ADR-0021 make it lossless to add; it needs its own approval.
5. **Observed M20 limits:** the Inspector status line persists after the selection changes; a material undo selects nothing; the Inspector panel is narrow (sidebar fraction 0.22); only 100% display scale was exercised in T006 and the minified-texture shimmer is recorded by an indicative measurement only (human dispositions of 2026-11-05); the default and error materials count against the caps.
6. **Convergence fixes made by 0022:T007:** undo of an edit that replaced an unresolvable texture slot no longer clears the history (`ResidentMaterial::unresolved_textures`); the base-colour alpha no longer reaches the viewport target (the shader writes alpha 1); a throwing `create_texture_image` no longer leaks its image, view, staging buffer, pool or fence.

## Known issues and debt touching this stage

KI-0003 (the viewport's out-of-graph offscreen pass), KI-0004 (128 B push constants), KI-0010 (no unload, session-scoped caches), KI-0015 (minimize/zero extent), KI-0016 (reparent cycles), KI-0017 (resolved cascade stride, relevant to any new shadowed view), KI-0018 (instance slots not tied to frames in flight, uploads not flushed, light feed lag, untested growth beyond 1024 draws), TD-0002 (resolved deferred deletion), TD-0005 (Windows ASan exception cleanup: throw outside catch handlers), TD-0007 (no many-texture or per-view cost measurement; M21 previews are a natural trigger).

## Unselected option analysis (T000 re-verifies and decides)

- **Catalog browsing.** (a) Editor-side index built from `entries_of_kind` with names from the path; (b) an engine `AssetCatalog` query API (filter, sorted view, change counter); (c) display names or tags in sidecars (a sidecar format change, needs approval). Rescan: on demand, on window focus, or never (restart).
- **Preview rendering.** (a) A second `SceneRenderer` with `entity_id_output = false` and its own unshadowed light feed; (b) per-view light/shadow/cluster state in the RHI (public API change); (c) a CPU/software or flat-shaded thumbnail (not "reusing the renderer", needs a product disposition); (d) render previews between scene frames with a save/restore of the device-global state. Preview scene: a lit sphere or the asset on a plinth with a fixed rig and bounds-based framing.
- **Thumbnail cache.** In-memory per session (simple, lost at exit), on-disk beside the project (needs a location and invalidation rule), or rendered lazily when visible with a small pool.
- **Resident lifetime.** Keep the no-unload caches and cap previews; reference-count textures/materials with eviction; transient preview materials created and freed per preview; texture thumbnails without bindless residence.
- **Placement.** Ray to a ground plane, to the first hit (id-target readback), to the orbit target, or the camera's forward point at a fixed distance; keep the node transform of the model; parent root versus selection; optional grid snapping.
- **Drag/drop.** An ImGui payload (`AURORE_ASSET`) with the asset id; drop targets on both tab images; OS file drops via a platform-layer addition (a new platform API).

## Measurement scenarios (nothing is measured; hypotheses only)

GPU and CPU time per preview render and per frame with N visible thumbnails (the M19 timestamp method; `docs/performance/textured-material-baseline.md` records the M20 method and its limits), memory per thumbnail and per cached preview, resident texture/material consumption during a scroll through a catalog of hundreds of assets, ImGui descriptor-set consumption, catalog scan and filter time at 100/1000/5000 entries, time to place an asset, and a minimize/restore soak with previews present. No budget is approved.
