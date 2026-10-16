# Research: 0021 - Editor lit scene rendering

Source baseline: read 2026-10-16 at main `9155cdd7696bfb0054638fad3987ca48a6d07db2` (after PR#110) by 0020:T005 while preparing this bundle. Nothing here is a measurement, a prototype result or an approval; T000 re-verifies the facts, researches the official references (Vulkan specification, the Slang/shader documentation already used by the repository, peer-engine editor lighting/shadow behavior) with URLs and access dates, and obtains the human disposition recorded in the tasks ledger.

## Reading rules

Facts below cite current source files and are observations only. Every "option" is unselected analysis for T000's human gate. Costs are hypotheses; no benchmark exists for the editor. Peer-engine behavior must be re-researched with URLs and access dates in T000 rather than assumed from this file. A fact marked NOT OBSERVED was looked for and not found; it is not evidence of absence elsewhere.

## Source facts (observed 2026-10-16)

### Delivered lighting capability: data and math only, orchestration is sample-local

- No ADR owns the PBR, light, culling or cascaded-shadow contracts; their owning documents are the specs `.specify/specs/0006-materials`, `0007-pbr`, `0008-lighting`, `0009-shadows` and the related ADRs ADR-0003 (RHI layering), ADR-0006 (render-graph synchronization), ADR-0007 (Slang), ADR-0009 (scene serialization), ADR-0010 (editor) and ADR-0017 (picking offscreen MRT).
- `engine/lighting`: `LightData` (48 B std430: `type` Directional=0 / Point=1, position-or-direction, range, color, intensity), `ClusterLightRange` (8 B) and the cluster constants (`kMaxLights` 64, grid 16x9x24, `kMaxLightsPerCluster` 32). `engine/shadows`: `ShadowCascadeData` (80 B), `kCascadeCount` 4, `kShadowMapResolution` 2048, `compute_cascade_splits`, `compute_frustum_corners`, `compute_bounding_sphere`, `compute_cascade_view_projection`. `engine/materials`: `MaterialInstance`, `MaterialParams` (albedo, roughness, metallic, albedo texture index), `MaterialSlotAllocator`. `engine/render_graph`: graph/pass/resource. These are data structs, constants and math; none of them is a renderer.
- The RHI `Device` exposes device-global lighting state (`engine/rhi/include/aurore/rhi/device.hpp`): `create/update/destroy_material` (one material storage buffer), `update_lights(const void*, count)` (line 115: one dense array, no slot allocator), `update_shadow_cascades`, `shadow_map_image()` (one permanent 4-layer 2048 D32 array) and `bind_shadow_map_array`. Descriptor set 0 has fixed bindings (`engine/rhi/include/aurore/rhi/descriptor.hpp`): 0 bindless textures, 1 materials, 2 lights, 3 cluster ranges, 4 light index list, 5 shadow cascades, 6 shadow map array. There is one set of these per device; nothing is per view.
- Shaders: `shaders/textured_mesh.vert.slang` / `textured_mesh.frag.slang` (GGX/Smith/Schlick BRDF, `lights[0]` is the always-on directional light, 3x3 PCF cascade shadow, cluster lookup, windowed point attenuation, constant ambient, ACES tonemap, permutations `DEBUG_HEATMAP`, `ENABLE_SHADOWS`, `USE_ALPHA_TEST`), `shaders/light_culling.comp.slang` (point lights only) and `shaders/shadow_depth.vert.slang` (depth only, 64-byte light view-projection push constant).
- Orchestration lives only in `samples/lighting_demo/main.cpp` (902 lines): per-frame cascade computation (about lines 720-729), a render graph of four `shadow_cascade_N` passes then `light_culling` (compute dispatch plus a manual compute-to-fragment barrier, a recorded deviation because the graph does not model it) then `color_depth` then `present` (about lines 731-878), the five pipelines (about 357-469), light population of one directional and 32 animated point lights (about 567-600), an interleaved 32-byte `Vertex{pos, uv, normal}` and a CCW front face with back-face culling. `samples/pbr_demo` and `samples/textured_mesh_demo` use the `ENABLE_SHADOWS=0` permutation; `scene_demo` and `physics_demo` use position-only shaders.
- Tests cover the data/math (`test_light_data`, `test_shadow_cascade_data`, `test_cascade_math`, `test_cascade_view_projection`, `test_material_instance`, `test_material_params`, `test_render_graph`, `test_shader_ports`, `test_shader_reflection`, `test_shader_permutation`). There is no CPU or integration test of the culling shader, the shadow pass or the clustered lookup; they were validated by sample runs and recorded waivers (KI-0001, KI-0012).
- Module layering (`docs/architecture/overview.md`; ADR-0003): Engine -> Renderer (render graph, materials, GPU scene, passes) -> RHI -> backend; `lighting`, `shadows`, `materials`, `render_graph` depend on `rhi`; `ecs` depends on core/materials/assets/physics, with no direct link to `rhi`, `lighting` or `render_graph` (it reaches `rhi` only transitively through `materials`/`assets`); `scene` depends on core and `ecs`; `assets` on core and `rhi`; `editor` links the `aurore_engine` umbrella, whose member list in `engine/CMakeLists.txt` is explicit (a new module needs `add_subdirectory` and umbrella wiring).

### Current editor rendering: flat, position-only

- Pipeline (`editor/main.cpp` about lines 237-265): one vertex binding with one attribute (location 0, `R32G32B32_SFLOAT`), `cull_mode = None`, CCW front face, depth test and write on, D32 depth, colour `R8G8B8A8_UNORM` plus an auxiliary `R32G32_UINT` attachment for the entity id (ADR-0017).
- Shaders: `editor_viewport.vert.slang` takes only `float3 POSITION` and a push constant (`mat4 mvp`, `float4 color`, entity index/generation, 88 B); `editor_viewport.frag.slang` writes the flat colour and the entity id. There are no normals, lights, materials or textures; `editor/main.cpp` has no light usage.
- Frame structure (`editor/viewport_panel.cpp` about lines 204-296): `ViewportPanel::render` records a direct `CommandList` pass (not a render-graph pass) with manual image transitions, iterates `ecs::View<Transform, MeshRenderer, DemoColor>` with a `WorldTransform`, resolves the mesh through `AssetManager::find`, picks the sub-mesh range with `assets::find_sub_mesh`, pushes `mvp` and colour and issues one `bind_vertex_buffer(mesh->vertex_buffer)` (position stream only) and `draw_indexed(count, first_index)`. This is the documented synchronization exception of KI-0003 (ADR-0006/ADR-0010); it is not a general graph-bypass approval.
- The colour source is the editor-local `DemoColor` (never serialized; `entity_ops` carries it in the snapshot). `MeshRenderer` persists only the mesh id and `first_index`; `MeshRenderer::material` is a non-owning observer that is never serialized and is null after a load.
- `MeshAsset` (`engine/assets/include/aurore/assets/mesh_asset.hpp`): `vertex_buffer` (12 B position), `index_buffer`, `bounds`, a sorted `SubMesh` table, a CPU `ModelNode` list and an optional `attribute_buffer` of 20-byte `MeshAttributeVertex{normal[3], uv[2]}` parallel to the position stream. The header comment says nothing binds it until the lit editor stage. The built-in cube and procedural meshes have no `attribute_buffer`; whether a lit editor needs normals generated for them is a T000 decision.
- RHI vertex binding: `CommandList::bind_vertex_buffer(BufferHandle)` (`command_list.hpp:68`) takes one buffer; the Vulkan implementation binds binding 0, count 1, offset 0 (`engine/rhi/vulkan/src/vulkan_command_list.cpp` about 219-225). `VertexInputDesc` (`pipeline.hpp`) already describes several bindings and attributes, so only the bind call lacks a slot or multi-buffer form.

### Constraints inherited from M18 (ADR-0019)

- Binding the second vertex stream needs its own ADR-0003 RHI gate (ADR-0019 sections 3 and 7, 0020 plan T005 bullet); M18 deliberately added no RHI change.
- Imported mirrored nodes are plain negative-scale entities; a negative determinant of the world transform reverses triangle winding, so enabling back-face culling needs a front-face flip. The editor currently uses `CullMode::None`; `front_face` is baked into the pipeline at creation, so a flip needs two pipeline variants or a dynamic/per-draw state that the RHI does not offer today.
- The asset system has no unload and one project per process; per-mesh GPU resources cached by a renderer would live until device teardown.
- An unresolved reference or an unmatched `first_index` draws nothing; the renderer must keep that behavior.
- glTF cameras and `KHR_lights_punctual` are warnings only; the importer does not import lights.

### Scene, ECS, editor authoring

- Components (`engine/ecs/include/aurore/ecs/components.hpp`): `Transform`, `RigidBody`, `BoxCollider`, `SphereCollider`, `MeshRenderer`; `Name` (`name.hpp`), `Parent`/`Children`, `WorldTransform`. No light component exists; `lighting::LightData` is only a GPU layout.
- Serialization (`engine/scene/src/component_serialization.cpp`): `component_registry()` entries for Transform, MeshRenderer and Name; ADR-0009's 2026-10-15 amendment lets a new component be an optional additive registry entry without a version bump (old files load with the component absent); scene save enumerates only entities that have `Transform` (KI-0008). Scene version stays `1` with no migration.
- A light component is not currently placeable in `ecs` without a new dependency on `lighting`, or a new header in `ecs`; where it lives is a layering decision.
- Inspector (`editor/inspector_panel.cpp`): a `ComponentInspectorEntry` registry (currently Transform only; MeshRenderer, Name and DemoColor are drawn or hidden individually). A light inspector would be a new entry.
- History (`editor/edit_history.hpp`): `Entry = variant<TransformEdit, NameEdit, ReparentEdit, InsertEdit, DeleteEdit>`. Create, duplicate and delete are driven by `EntitySnapshot` and `component_registry()`, so a registered light component is captured automatically; a value edit of a light's parameters (with drag coalescing like `begin_transform_edit`) needs a new entry type, byte accounting, handle rewriting and replay. ADR-0018's 256 entries / about 16 MiB caps are unmeasured.

### Gaps and mismatches the roadmap text does not state

1. The reusable renderer does not exist; "no duplicate sample renderer" means the orchestration in `lighting_demo` must become shared code (or the editor must reuse it in place), and the samples that use it must either migrate or be explicitly excluded by an approval.
2. Shaders assume world-space geometry with no model matrix; push constants are full (128 B, KI-0004). A per-entity model/normal matrix path for ECS `WorldTransform` entities exists nowhere and cannot fit in push constants, so it needs a storage/uniform/instance-data design.
3. Vertex layout: the lit sample path expects interleaved 32 B pos/uv/normal; imported assets have a split 12 B position stream plus a 20 B attribute stream (the single-slot bind is the ADR-0003 gate).
4. Built-in cube/procedural meshes have no normals.
5. The editor has no materials: the sample pipeline needs a material index and an albedo texture index (a fallback bindless texture). What supplies albedo/roughness/metallic for an editor entity before M20 (a default material, `DemoColor` as albedo, a per-entity constant) is open and must not pre-empt M20's persistent material assets.
6. Camera: the shaders need camera position/forward, screen size and near/far; cluster bounds and cascade fitting assume `core::Camera`; the editor orbit camera has a custom projection with the Vulkan Y-flip baked in (`editor/gizmo.cpp` comment) that was not checked against that math.
7. Output colour space: the lit fragment shader tonemaps (ACES) and relies on an sRGB swapchain for gamma; the editor viewport target is `R8G8B8A8_UNORM` shown through ImGui. A convention is needed.
8. MRT: the lit fragment shader writes only colour; the editor pass also writes the entity id (`SV_Target1`), so a new combined permutation/shader is needed and picking (ADR-0017) must keep working.
9. Device-global lighting state: one light buffer (64), one 4x2048 shadow map, one cluster-buffer set per device, mutated in place each frame. Multiple views (the M21 thumbnails that ADR-0016 says reuse the scene renderer) would conflict; "reuse for previews" has no RHI support today.
10. The directional light is hard-wired to `lights[0]` and is the only shadow caster; the culling pass handles point lights only; behavior with zero directional lights is NOT OBSERVED.
11. `update_lights` has no slot allocator ("the set of active lights doesn't grow/shrink at runtime in this milestone"); authored add/remove/edit implies rebuilding the dense array each frame from the registry, which is feasible but undesigned.
12. Direction of a directional light derived from the entity transform is NOT OBSERVED as decided anywhere.

### Known issues touching this stage

- KI-0003 (ACTIVE): the editor viewport is a direct command pass with manual transitions; shadow and culling passes feeding the viewport are the revisit trigger and need one owner and an initial/final state contract with human approval; graph swapchain import and Present are unsupported.
- KI-0004: the 128 B push-constant range is full; per-draw additions must use another representation.
- KI-0005: shadow bias is not cascade-scale aware; point/spot shadows are out of scope.
- KI-0008: scene version 1, no migration, only `Transform` entities saved.
- KI-0001 (OPEN): no automated GPU coverage; rendering features need real-hardware checks with full logs. KI-0012 records the waiver of the historical pre-M15 RenderDoc captures (including the M8/M9 pass captures), so the lighting/shadow passes have no retained capture.
- KI-0015 (RESOLVED): minimize created a zero-extent swapchain; the correction is in the Vulkan backend and the editor loop, and new render targets must still survive resize/minimize.
- TD-0001 (ADR-0006) and TD-0002 (bindless slot reuse and in-flight lifetime) matter to any new GPU-owning renderer.

## Unselected option analysis (T000 re-verifies and decides)

- **Renderer placement.** (a) New engine renderer module above `rhi`/`render_graph`/`lighting`/`shadows`/`materials` (ADR-0003's Renderer layer) used by the editor, with `lighting_demo` migrated or explicitly left as is; (b) extract the sample orchestration into the `lighting`/`shadows` modules (they would then depend on more); (c) an editor-local renderer that copies the sample (rejected on its face by ADR-0016 item 3 unless the human changes it). Consequences: module wiring, who owns the cascade/cluster passes and the device-global buffers, whether the samples keep their own code.
- **Pass orchestration.** Render-graph passes for shadow/culling/colour versus a direct command sequence like today's viewport: interacts with KI-0003 ownership and the manual compute-to-fragment barrier.
- **Per-entity transforms.** Storage-buffer instance data, a per-draw dynamic offset or a second small push; KI-0004 rules out growing the push constants.
- **Vertex streams.** A second-stream bind on `CommandList` (RHI/ADR-0003 gate), a CPU-built interleaved copy per asset (memory cost, rejected by ADR-0019's earlier decision against interleaving), or a storage-buffer pull in the shader (no RHI vertex-bind change but a shader/descriptor change).
- **Culling mode and mirrored transforms.** Keep `CullMode::None` for the editor (no flip needed, double-sided cost and shadow-acne behavior to decide) versus back-face culling with two pipeline variants chosen by the sign of the world-matrix determinant, or a dynamic front-face state in the RHI.
- **Light model.** Components for directional and point lights as optional additive scene entries (no version bump per ADR-0009's amendment) with the direction derived from the transform, versus a separate light list in the scene file (a schema decision), versus editor-local lights that are not persisted (contradicts the approved exit condition).
- **Light authoring surface.** Hierarchy create menu plus Inspector fields plus a viewport gizmo/icon for picking lights; whether a light entity is pickable in the viewport (ADR-0017 reads the entity-id render target, so a light needs a drawn proxy) is an authoring decision.
- **Undo.** A value-edit history entry with drag coalescing versus snapshot-only replacement.
- **Shadows.** Reuse the device-global 4x2048 cascade map for the single directional shadow caster in the editor and accept that views cannot share it (documented limit for M21) versus per-view shadow resources (RHI change); bias handling (KI-0005).

## Measurement scenarios (to be run only when a design is approved; nothing is measured yet)

- Editor frame time and GPU time for a representative scene (for example the 145-entity imported `rock.glb` hierarchy plus 64 lights) with shadows off/on, recorded with the environment (GPU/driver/resolution); the Constitution DoD asks for benchmarks where performance-relevant.
- Memory of per-view lighting state and the shadow map; the no-unload asset lifetime with a renderer cache.
- Light-edit coalescing cost in the undo history (entries/bytes) under a slider drag.

## Official references to collect in T000 (not collected here)

Vulkan specification sections on dynamic state/`VK_EXT_extended_dynamic_state` front face, vertex input binding, storage buffers and push constant limits; glTF `KHR_lights_punctual` (units and cone definitions, relevant to light intensity conventions even though import is out of scope); peer-engine editor behavior (Unity/Unreal directional light direction from transform, light gizmos, shadow cascade settings). Access dates and URLs are recorded at T000, with the dated findings.
