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
