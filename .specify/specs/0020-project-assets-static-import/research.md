# Research: 0020 - Project assets and static import

Source baseline: read 2026-10-15 at main `9ead54ad5c2f8c84b9125cb01991af04c1fe9c7b` by 0019:T007 while preparing this bundle. Nothing here is a measurement, a prototype result or an approval; T000 re-verifies the facts, researches official references (glTF 2.0 specification, tinygltf, peer-engine import/catalog behavior) with URLs and access dates, and obtains the human disposition recorded in the tasks ledger.

## Reading rules

Facts below cite current source files and are observations only. Every "option" is unselected analysis for T000's human gate. Costs are hypotheses; no benchmark exists. Peer-engine behavior must be re-researched with URLs and access dates in T000 rather than assumed from this file.

## Source facts (observed 2026-10-15)

### Identity and the asset manager

- `engine/assets/include/aurore/assets/asset_id.hpp`: `AssetId` is a random-v4 128-bit value (`generate`, `null`, hex-string JSON); only `load_or_create_sidecar` mints ids for source files.
- `engine/assets/include/aurore/assets/asset_metadata.hpp`: the sidecar `<source>.meta.json` holds `id`, FNV-1a64 `content_hash` (informational), `importer_name` and `importer_version`; `load_or_create_sidecar` **writes** a new sidecar next to the source when none exists (a read-only source directory fails). Deleting a sidecar mints a new id on the next import (ADR-0011: the sidecar is persistent reference data).
- `engine/assets/include/aurore/assets/asset_manager.hpp`/`src/asset_manager.cpp`: `load_mesh(path)` creates/reads the sidecar, imports through `import_gltf_mesh` when the id is not cached and returns the id; `register_procedural_mesh(MeshAsset)` mints a fresh random id with no sidecar; `find(id)` returns the cached `MeshAsset*` or null. There is no id-to-path resolver: an id is only resolvable after some code called `load_mesh` (or registered the procedural mesh) in the same session. GPU buffers live until device teardown; there is no unload.
- `engine/assets/include/aurore/assets/mesh_asset.hpp`: `MeshAsset {vertex_buffer, index_buffer, index_count, bounds}`; `MeshBounds` (local min/max + valid) was added by 0019:T002 and is filled by the importer and by the editor cube.

### Importer

- `engine/assets/src/gltf_mesh_importer.cpp`: tinygltf loads `.glb` (binary) or `.gltf`; the file must contain a mesh with a primitive; **only the first mesh's first primitive** is used (a warning is logged for more); only the POSITION attribute (VEC3/float, else a malformed-file error) and the index accessor (every index component type widened to `uint32`, indices required) are read; NORMAL/TEXCOORD_0, materials, textures, nodes and their transforms, cameras, skins, animations and `extensionsRequired` are neither read nor diagnosed. Vertices are a 12-byte position-only layout uploaded GPU-only through `rhi::Device`. tinygltf warnings are logged.
- `assets/README.md`/`assets/`: committed fixture `sphere.glb` (CC0 Khronos MetalRoughSpheresNoTextures, a grid of many spheres; only the first is imported) with its committed sidecar `sphere.glb.meta.json`, plus an empty `textures/` directory. Importer tests use a generated in-memory `.gltf` (data URI) with known positions (0019:T002) and the `NullDevice` test fake; no multi-primitive/transformed/normal/UV fixture exists.

### Scene and editor

- `engine/scene/src/component_serialization.cpp`: `MeshRenderer` persists the hex `AssetId` and `first_index` only (material null after load); entries are optional so a file may omit them; scene version is `1` (ADR-0009, 0019 amendment: additive entries need no bump).
- `editor/main.cpp`: builds the hardcoded cube buffers, registers them as a procedural mesh (fresh id each launch), loads `AURORE_ASSETS_DIR/sphere.glb` through `load_mesh` at startup (`AURORE_ASSETS_DIR` is a compile definition pointing at the source tree), builds the sample scene, and re-attaches a default cube `MeshRenderer`/`DemoColor` after a scene load only to entities lacking a `MeshRenderer`. There is no project-root concept; the scene path defaults to `current_path()/editor_scene.json`.
- Observed live (0019:T006): a saved scene whose entities reference a previous launch's procedural cube id loads, but those entities are not drawn (`AssetManager::find` returns null) while the imported sphere (stable sidecar id) draws and frames correctly; framing falls back to the world position. This is the session-scoped reference behavior of [KI-0010](../../../docs/known-issues.md#ki-0010--mesh-reference-resolution-is-session-scoped).
- `shaders/editor_viewport.vert.slang`/`editor_viewport.frag.slang` and the pipeline in `editor/main.cpp`: a single `float3 POSITION` vertex input (stride 12) plus push constants (MVP, colour, entity id); the pass also writes full entity ids for picking (ADR-0017). Any normal/UV vertex layout is therefore a pipeline/shader/stride change for the editor and for every other `MeshAsset` consumer (`ViewportPanel`, samples) — a renderer gate, not an importer-only change.
- `editor/entity_ops.*`/`edit_history.*` (0019): structural edits are `create/erase/duplicate/reparent` on `EditHistory`; an import/placement would be an `InsertEdit` of a new entity (a mesh reference is a value `AssetId` in a snapshot) — the history stores no asset pointers.

### Constraints inherited

- ADR-0011: sidecar is persistent reference data; UUID is identity; `AssetManager` is a session cache, not a persistent resolver; Phase 12b features are scheduled through ROADMAP/FEATURES, not blanket approval.
- ADR-0003: GPU resources are Device-owned; observers must not outlive teardown; ADR-0017: picking snapshot contract; ADR-0010: editor-local code stays out of generic engine APIs.
- tinygltf is the approved importer dependency; a native file dialog or any other new dependency needs its own approval.

## Option analysis (unselected)

### Catalog (R1, R2)

| Option | Shape | Consequences (hypotheses) |
|---|---|---|
| C1 | One project catalog file at a project root (`AssetId -> relative path`, importer, hash), written by the editor. | One load at startup, easy relocation story (relative paths), explicit; a second source of truth next to the sidecars that must agree. |
| C2 | Scan `*.meta.json` sidecars under a project root and build the map in memory. | No new file; sidecar stays the only identity record; cost grows with file count; renames orphan nothing but moves require rescan; no place for built-ins. |
| C3 | Catalog embedded in the scene file. | Self-contained scenes; duplicates data across scenes, couples scene schema to import policy. |

### Built-in content (R3)

| Option | Shape | Consequences |
|---|---|---|
| B1 | Well-known fixed UUIDs for the cube/sphere, registered at startup. | Stable ids with no files; the id constants become part of the persistent contract. |
| B2 | Built-ins as catalog entries backed by committed assets (a generated cube GLB). | Uniform with imported content; the cube stops being procedural. |
| B3 | Keep procedural ids session-only and strip/redirect them on save. | Smallest; saved scenes lose the cube reference. |

### Importer scope and layout (R4, R5)

Questions rather than options: bake node transforms into vertices versus keep the hierarchy as entities; combine several primitives into one buffer with per-slice ranges versus several assets; keep position-only plus an optional second stream versus a fixed interleaved position/normal/UV layout; generate normals when absent versus reject; the exact unsupported list (skins, animations, morph targets, sparse accessors, non-triangle topology, unsupported `extensionsRequired`, missing/oversized buffers). Each answer changes the viewport pipeline and shader, so the renderer-gate consequences must be presented with the options.

### Import entry point (R6)

Path field in the existing Scene panel versus a Hierarchy/menu action versus a native file dialog (dependency approval); reference in place versus copy into a project folder (sidecar and catalog location follow); whether import also creates an entity.

### Resolution policy (R2)

Lazy resolution through the catalog on first `find` versus eager resolution at scene load; what a missing file, lost sidecar or stale id does (placeholder mesh, entity left unrendered with a diagnostic, load failure); how it composes with failed-load preservation and the undo history (a scene load clears history; an import must not retain asset observers).

## Measurement scenarios to prescribe in T000 (none run)

Import time and memory for a representative multi-primitive asset; catalog load time at 1000 entries; scene-load resolution time for a scene of 1000 mesh references; peak GPU buffer use after repeated import of the same asset. Real hardware and logs belong to the live-acceptance task.

## Unresolved questions for T000

Project-root definition and where `AURORE_ASSETS_DIR`-style paths stop being compile-time; sidecar recovery for a lost `.meta.json` (re-mint breaks references, ADR-0011); whether built-in content may require committing a generated asset; the minimum KHR extension set, if any; the fixture set (self-contained GLB with known geometry, `.gltf` with external buffer, transformed/multi-primitive model, one asset per rejection class) and their licenses (`assets/README.md` requires a recorded license).

## T000 research (2026-10-15)

Recorded by 0020:T000 at main `5f29fe1b`. Source facts cite repository files at that revision; official references were accessed 2026-10-15. `[INFERENCE]` marks anything not verified from a primary source. These are observations; the decision taken from them is [ADR-0019](../../../docs/decisions/ADR-0019-project-assets-static-import.md) (the option analyses in the baseline section above are historical, unselected analysis). Nothing here is a measurement. The independent T000 review corrected two facts below (u8 indices are accepted today; the Hierarchy context popup exists).

### Additional source facts (beyond the baseline above)

- `MeshAsset`/`MeshRenderer` (`engine/assets/include/aurore/assets/mesh_asset.hpp:18-35`, `engine/ecs/include/aurore/ecs/components.hpp:82-86`): no stride, index-type or per-slice count. `ViewportPanel` draws `draw_indexed(asset.index_count, first_index)` (`editor/viewport_panel.cpp:271-273`), so a mesh with several slices would overrun; `samples/pbr_demo/main.cpp:395-405` works only because all slices have equal index counts. An entity without `DemoColor` is not drawn (`viewport_panel.cpp:240-241`).
- Importer: `import_gltf_mesh` (`gltf_mesh_importer.cpp:140-194`) uses `model.meshes.front().primitives.front()`, never reads `nodes`/`scenes`; `extract_indices` accepts u8/u16/u32 and widens them to u32 (other component types throw, :110-112); `load_or_create_sidecar` (`asset_metadata.cpp:72-110`) returns an existing sidecar unmodified (no hash/version check), writes a new one non-atomically and throws in a read-only directory.
- 32-byte layout `pos3, uv2, normal3` is already the layout of `samples/pbr_demo` (via `AssetManager`), `lighting_demo`, `textured_mesh_demo` (`offsetof` attributes at locations 0/1/2). `editor_viewport.vert.slang`, `scene_demo.vert.slang`, `shadow_depth.vert.slang` read only `float3 POSITION`. `bind_vertex_buffer` binds one buffer (`engine/rhi/include/aurore/rhi/command_list.hpp:67-69`, Vulkan `vulkan_command_list.cpp:219-222`); `VertexInputDesc` already supports several bindings (`pipeline.hpp:56-64`). A second stream therefore needs an RHI change; one interleaved buffer does not.
- Scene load (`engine/scene/src/scene.cpp:76-137`) resolves no assets; `load_scene_preserving_selection` (`editor/selection_state.hpp:65-75`) runs a `prepare(candidate)` callback before the swap (a throw aborts the load with scene/selection/history untouched). `EditHistory::create`/`duplicate` push an `InsertEdit` whose `EntitySnapshot` stores JSON components (ids, no pointers), so an import can be one `InsertEdit`.
- UI: panels Hierarchy/Inspector/Scene/Viewport; no menu bar (the only popup is the Hierarchy row context menu, `hierarchy_panel.cpp:71-89`); `scene_io_panel` returns `SceneIoAction{save_clicked, load_clicked}` for a path field and two buttons; errors are log-only (`editor/main.cpp:514-541`). `AURORE_ASSETS_DIR` is a compile definition for the source tree (`editor/CMakeLists.txt:39`, `tests/CMakeLists.txt:79`); `main()` takes no arguments (:147). `attach_default_renderables` (`editor/main.cpp:124-142`, called from the load `prepare` callback) gives a cube `MeshRenderer` to every `Transform` entity lacking one; `draw_indexed` passes `vertexOffset=0` (`vulkan_command_list.cpp:239`).
- Tests: single `aurore_tests` executable with hand-listed sources (`tests/CMakeLists.txt:21-73`); `NullDevice` returns default handles and records nothing (`tests/null_device.hpp:17-71`) so upload counting needs a counting fake `Device`; `ScopedGltf` in `tests/test_mesh_bounds.cpp:43-72` is the inline-glTF helper pattern; `test_component_serialization.cpp:58-64` pins the registry size at 3 (unaffected by this design).
- Dependencies: windowing is a hand-written Win32 window (`engine/platform/src/win32_window.cpp:76`), `native_handle()` returns the HWND; ADR-0001 allows direct OS calls only inside `engine/platform` and scopes platform work to Windows 11; no COM/dialog code exists. tinygltf is pinned to port 3.0.0 through `vcpkg-overlays/tinygltf` (baseline `b81cab76…`); the repo uses the v2-style `tiny_gltf.h` API and defines `TINYGLTF_NO_STB_IMAGE`.

### glTF 2.0 specification (https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html, v2.0.1)

- `primitive.mode` defaults to 4 (TRIANGLES); strips/fans/lines/points are valid topologies. No `indices` means non-indexed (implied `0..count-1`); index types are UNSIGNED_BYTE/SHORT/INT and the maximum value of each type is reserved (primitive restart).
- POSITION VEC3 float; NORMAL VEC3 float; TEXCOORD_n VEC2 float or normalized unsigned byte/short. **When NORMAL is missing the client MUST compute flat normals** (and ignore provided tangents).
- A sparse accessor starts as zeros (or the `bufferView` data) and substitutes values; reading `bufferView` directly gives wrong data, hence rejection.
- `extensionsRequired` lists extensions required to load/render and is a subset of `extensionsUsed`; the specification's wording for unsupported required extensions is that an asset SHOULD NOT be loaded, so refusal is Aurore policy (R5), not a literal MUST.
- Nodes form disjoint trees; transform is `matrix` or TRS composed `T*R*S`; a negative determinant of the **global** node transform reverses winding (mirroring); a skinned mesh's node transform is ignored.
- `KHR_mesh_quantization` is always required when used (https://raw.githubusercontent.com/KhronosGroup/glTF/main/extensions/2.0/Khronos/KHR_mesh_quantization/README.md); `KHR_draco_mesh_compression` is required only without an uncompressed fallback (…/KHR_draco_mesh_compression/README.md); `EXT_meshopt_compression` has an optional fallback (…/Vendor/EXT_meshopt_compression/README.md); `KHR_materials_*` touch materials only. Bevy supports none of quantization/Draco/meshopt (https://docs.rs/bevy/0.19.1/bevy/gltf/index.html), a precedent for a narrow importer.

### tinygltf v3.0.0 header (https://raw.githubusercontent.com/syoyo/tinygltf/v3.0.0/tiny_gltf.h; read, not run)

- `extensionsRequired`/`extensionsUsed` are parsed into `Model` and **never validated**; sparse accessors are parsed (`accessor.sparse.isSparse`) but **not applied**; errors/warnings are free text returned in `std::string*` (no codes); external buffers load relative to the file through FsCallbacks; data URIs are decoded.
- Images are parsed unconditionally: with `TINYGLTF_NO_STB_IMAGE` and no loader, an image that exists on disk or is embedded fails the whole load ("No LoadImageData callback specified."); a missing external image is only a warning. A no-op `SetImageLoader` that returns true avoids this (compile/behavior to be verified in T002).

### Peer engines (identity and multi-mesh files)

- Godot 4: sibling `.import` files (committed) plus a derived `.godot/imported/` cache; `uid://` ids stored with the path; a centralized UID file was rejected (https://docs.godotengine.org/en/stable/tutorials/assets_pipeline/import_process.html, https://godotengine.org/article/uid-changes-coming-to-godot-4-4/). Unity: `.meta` GUID sidecar next to the asset, derived `Library`; a lost `.meta` generates a new GUID and breaks references; references are `{guid, fileID}` with sub-objects addressed by fileID (https://docs.unity3d.com/Manual/AssetMetadata.html, https://docs.unity3d.com/6000.3/Documentation/Manual/assets-direct-reference.html). Unreal: identity is the package path; the Asset Registry scans headers into an in-memory index; redirectors keep moved assets resolvable (https://dev.epicgames.com/documentation/en-us/unreal-engine/asset-registry-in-unreal-engine). Bevy: runtime ids are not stable across runs; persistent identity is `AssetPath` with a `#label` sub-asset (https://docs.rs/bevy_asset/latest/bevy_asset/struct.AssetPath.html). O3DE: `AssetId = source UUID + sub ID`, optional `.meta` sidecar for move safety (https://docs.o3de.org/docs/user-guide/assets/pipeline/product-assets, …/metadata).
- Cross-engine pattern `[INFERENCE]`: a sidecar next to the source for identity plus a derived, rebuildable index/cache; one source file keeps one identity with addressable sub-items. Unreal's exact glTF importer output, Unity's built-in glTF handling, Godot's UID cache file name and O3DE's mesh-to-product mapping were not verified.

### File dialogs (Windows-first, Win32 window, Dear ImGui Win32 backend)

- Win32 `IFileOpenDialog` (https://learn.microsoft.com/en-us/windows/win32/shell/common-file-dialog): no third-party dependency (ole32/shell32), Windows-only, modal (blocks the frame loop); `GetOpenFileName` is legacy. Placing it in the editor would violate ADR-0001's OS-calls-in-`platform/` rule, so it would be a new platform API.
- nativefiledialog-extended: Zlib, parent window handle, vcpkg 1.3.0 at the pinned baseline (https://raw.githubusercontent.com/microsoft/vcpkg/b81cab76a175645e047601da8f982ad86bff1cc3/ports/nativefiledialog-extended/vcpkg.json). tinyfiledialogs: Zlib, vcpkg 3.21.3, no parent-window parameter, one filter list. ImGuiFileDialog: MIT, in-ImGui, no vcpkg port found (404) `[INFERENCE]`, would conflict with ADR-0002's vcpkg-default policy.

### Fixture sourcing

No multi-node/multi-primitive/normal/UV/rejection fixture exists in the repository; `assets/sphere.glb` is CC0 (Khronos MetalRoughSpheresNoTextures). A previously considered Khronos `Box.glb` was rejected for CC-BY (0014 history). Project-authored hand-computed fixtures avoid third-party licensing and give independently known geometry; a third-party live-acceptance model needs its license verified from its source repository first.
