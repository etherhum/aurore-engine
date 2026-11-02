# Research: 0022 - Textured PBR material assets

Status: DRAFT (2026-11-02) — source facts only. This file records what the repository does today (observed 2026-11-02 on main after PR#120, M19 delivered through T006), the gaps between the approved roadmap text and that source, the inherited constraints, the unselected options and the measurement scenarios that T000 must re-verify and decide. It selects nothing and approves nothing.

## Reading rules

Line numbers drift: re-verify every fact against the then-current source before relying on it (T000 does). "Not found" means a search returned nothing on the observation date. Official references are listed as to-collect; none has been collected for this bundle.

## Source facts (observed 2026-11-02)

### Materials today: one 32 B record, one texture slot

- `aurore::materials::MaterialParams` (`engine/materials/include/aurore/materials/material_params.hpp`) is 32 B: `float albedo[4]`, `float roughness` (0.5), `float metallic` (0), `uint32_t albedo_texture_index` (`kInvalidBindlessIndex`) and 4 B padding, with `static_assert`s on size and offsets. There is no normal, roughness/metallic, AO or emissive slot, no factor/scale field and no flags field. Its header comment says it is revisited when real PBR parameters are defined.
- `MaterialInstance` (header-only, `material_instance.hpp`; `material_instance.cpp` is an empty stub) takes a device slot with `Device::create_material`, rewrites it in place with `update_material` and returns it through the deferred deletion queue in its destructor. It is move-only and not thread-safe; its `PipelineHandle` is stored and unused (the editor passes an empty handle). `MaterialSlotAllocator` is a copy of the RHI allocator that is not wired into the production path.
- RHI storage: the `materials` storage buffer is set 0 / binding 1, `kMaxMaterials = 256`, `kMaterialParamsStride = 32`; bindless texture capacity `kMaxTextures = 1024` (`engine/rhi/vulkan/src/vulkan_descriptors.hpp`). The 32 B layout is kept in three places by hand: the C++ struct, the Slang `MaterialParams` mirror in `shaders/textured_mesh.frag.slang` and `kMaterialParamsStride`.
- `shade()` in `textured_mesh.frag.slang` takes `material.albedo_texture_index` when valid, else `pc.bindless_texture_index`, and samples that one texture with `Sample(uv)`; `albedo = sampled.rgb * material.albedo.rgb` (times the instance colour in the editor), roughness is squared (perceptual remap), metallic is used as is. No normal, roughness/metallic or AO map is read and there is no tangent input: normals come from the vertex stage.
- The 128 B push constant (KI-0004) is full: view-projection (64 B), `bindless_texture_index`, `material_index`, camera position/forward, screen size, near/far, only padding left (8 B at offset 72 and two 4 B pads). Its layout is kept in four places by hand (`vulkan_pipeline.cpp`, `LitPushConstants` in `engine/scene_renderer/src/scene_renderer.cpp`, and the two Slang `PushConstants` blocks). KI-0004 says new per-draw payloads should use a uniform/storage path.

### Textures in the RHI: files only, one format, one mip, one sampler

- `Device::create_texture_from_file(path)` and `destroy_texture` (`engine/rhi/include/aurore/rhi/device.hpp`); `Texture{ImageHandle image; uint32_t bindless_index}`. There is no create-from-memory call, no format/colour-space parameter, no mip-level parameter and no per-texture sampler. `ImageDesc` has no `mip_levels` field and `create_image` has no initial-data path.
- `VulkanDevice::create_texture_from_file` decodes with `stbi_load(..., STBI_rgb_alpha)` and uploads through `create_texture_image`, which hard-codes `VK_FORMAT_R8G8B8A8_SRGB`, `mipLevels = 1`, view `levelCount = 1`, usage `SAMPLED | TRANSFER_DST` (no `TRANSFER_SRC`, so no blit-based mip generation) and a synchronous staging copy with a fence wait. The `Format` enum has `R8G8B8A8_UNORM` and `R8G8B8A8_SRGB` but no compressed formats.
- The single shared bindless sampler is linear/linear, `mipmapMode = LINEAR`, repeat addressing, no anisotropy and `minLod = maxLod = 0`, so it clamps to mip 0 even if mips existed. `samplerAnisotropy` and `vkCmdBlitImage` are not used anywhere in the backend.
- Lifetime: `destroy_texture` retires the image and schedules a deletion-queue callback that frees the bindless slot and the image together (the TD-0002/spec 0004 fix). Callers today: the editor's 1x1 white default texture and three samples. A new `Device` virtual or changed signature touches `VulkanDevice` and the three test fakes (`tests/counting_device.hpp`, `tests/null_device.hpp`, the fake in `tests/test_material_instance.cpp`).
- stb is a vcpkg dependency (`stb_image_impl.cpp` is the single implementation unit); tinygltf is built without stb and the glTF importer installs a no-op image loader, so images are never decoded.

### Assets and the project catalog: meshes only

- `AssetId` is a 128-bit UUIDv4; the sidecar `<source>.meta.json` holds exactly `id`, `content_hash`, `importer_name` and `importer_version`; `load_or_create_sidecar` is the only minting point. There is no asset-kind field anywhere: `AssetCatalog::scan` treats every `*.meta.json` as resolvable and `AssetManager::resolve`/`import_project_mesh` hard-code the glTF importer. Mesh is the only asset kind.
- `AssetManager` has no unload or eviction API (KI-0010); the Device keeps GPU buffers until teardown. One project per process; project descriptor `aurore.project.json` (`format_version` 1) and `Assets/`.
- `MeshAsset`: `vertex_buffer` (12 B position), `attribute_buffer` (20 B: normal[3], uv[2], no tangent), `index_buffer`, `sub_meshes` (`SubMesh{first_index,index_count,bounds}` carries no material reference), nodes. The renderer fixes the strides (`kPositionStride = 12`, `kAttributeStride = 20`); the vertex shader's instanced layout has no tangent location.
- The glTF importer reads POSITION, NORMAL (flat normals generated when absent) and TEXCOORD_0; it neither reads nor generates tangents, ignores materials, textures and images (one info line, "N material(s), M texture(s) and K image(s) ignored; materials and textures are not imported yet") and keeps no primitive-to-material mapping. `inspect_gltf_model` reports external buffers only, not images. ADR-0019 records the deferral ("materials/textures/images are ignored (M20)", "per-primitive materials at M20").
- `projects/Sandbox/Assets/` holds `sphere.glb` (CC0, 123 sub-meshes, 98 materials ignored), its sidecar and a README with its provenance. No licensed rock/wood/metal PNG/JPEG exists in the repository; `assets/textures/white_1x1.png` is project-generated CC0 and `assets/textures/debug_uv.png` has no recorded provenance (a pre-existing gap, `assets/README.md`).

### The editor today: one session-only material, no assignment

- `editor/main.cpp` builds one `MaterialInstance` (roughness 0.5, metallic 0, white albedo) and loads `assets/textures/white_1x1.png` as the bindless fallback; `DrawMaterial{material_index, bindless_texture_index}` (`editor/scene_draws.hpp`) is shared by every draw and the light markers. `DemoColor` (editor-local, not serialized, KI-0009) tints it per entity and is re-attached after every load. Nothing reads `MeshRenderer::material`.
- `ecs::MeshRenderer` is `{AssetId mesh; uint32_t first_index; MaterialInstance* material = nullptr}`; the material is a non-owning runtime pointer that is never serialized (`component_serialization.cpp` writes `mesh` and `first_index` only and sets `material = nullptr` on load). `ecs` already depends on `engine/materials` through that header.
- Scene schema: `kSceneFileVersion` 1; additive optional registry entries are the established pattern (`Name`, `Light`; ADR-0009 amendment), unknown/absent entries load tolerantly.
- The Inspector registry (`component_inspector_registry()`) holds `Transform` and `Light` only; a header comment still says MeshRenderer is deliberately not registered. The history `Entry` variant has `TransformEdit`, `NameEdit`, `ReparentEdit`, `InsertEdit`, `DeleteEdit`, `LightEdit`; `LightEdit` (value edit with drag coalescing, byte accounting, handle rewriting) is the closest precedent; limits 256 entries / 16 MiB. Duplicate and delete snapshots are driven by `scene::component_registry()`, so a new serialized component is captured automatically.
- The Viewport tab (unlit, albedo only) and the Renderer tab (lit, the sun's shadows) draw through one `scene_renderer`; the output colour target is `R8G8B8A8_SRGB` with linear shader output (ADR-0020); a texture sampled through an `_SRGB` view is decoded to linear by the hardware, which is why albedo is correct today and a data map would not be.

### Delivered by M19 and relevant here

- The renderer binds three vertex streams (position, normal/UV attribute, per-instance 96 B) with additive RHI calls; per-draw material index and bindless texture index travel in the push constant; `Draw` mirrors that. The instance stream has room only in its `reserved` word (92 B offset).
- Light and cascade GPU structs were found to have std430 stride defects (fixed with reflection tests in M19: `LightData` by 0021:T004, `ShadowCascadeData` by 0021:T005). Any new GPU struct M20 adds must be covered by a reflection-offset test of the same kind.
- Measured by 0021:T006 (Debug build, validation on, idle-clock GPU, recorded not judged): GPU 0.062-0.107 ms for the default scene, 0.64 ms (shadows on) / 0.18 ms (off) for the 145-entity `rock.glb` hierarchy, 0.19 / 0.16 ms with 64 lights; per-tab images about 16.4 MB; shadow map 64 MiB. These are the baseline against which M20's per-draw texture sampling cost can be compared.

## Gaps and mismatches the roadmap text does not state

- "Stable material/texture assets" needs an asset-kind notion the catalog does not have; whether a material or texture is a sidecar-identified file, a JSON file, a section of the project descriptor or something else is undecided, as is where a texture's colour-space role lives (sidecar, referencing material or file).
- Channel-packed glTF maps (metallic in B, roughness in G, occlusion in R) have no representation: `stbi_load` forces RGBA8 and `MaterialParams` has no texture or factor slots beyond albedo.
- Normal mapping needs a tangent basis that neither the importer, the attribute stream (20 B) nor the vertex shader provides; where tangents come from (importer, stream, or derived in the shader from derivatives) is open and touches the ADR-0019 mesh layout.
- Data maps need UNORM views while the loader is `_SRGB` only; mipmaps need a creation path (`mipLevels`, `TRANSFER_SRC` or precomputed uploads) and a sampler with `maxLod > 0`; per-texture sampler state (glTF samplers) has no representation.
- The push constant cannot carry any new per-draw field, so every new binding must go through the material record or another storage path (KI-0004); the caps (256 materials, 1024 textures) become real limits once assets reference them.
- Per-primitive materials need the importer to keep primitive-to-material indices, a `SubMesh`/`ModelNode` reference or an entity-level assignment, and a per-draw resolution step in place of the single global `DrawMaterial`; the placement of an imported hierarchy (one entity per primitive, ADR-0019) makes an entity-level assignment natural but is undecided.
- The runtime `MeshRenderer::material` pointer versus an `AssetId` reference: which is serialized, which is resolved when, and how a failed resolution draws (the mesh rule today is "nothing drawn", logged once per id).
- No asset browser exists before M21: assignment must not assume one (a path field, a catalog list and a file dialog are the only existing selection surfaces).
- No licensed rock/wood/metal maps exist; adding any needs a recorded licence before it is committed.

## Known issues touching this stage

- KI-0004 (full push constant), KI-0008 (scene persistence boundaries: derived data and runtime observers are not serialized), KI-0009 (`DemoColor` is session-local), KI-0010 (mesh references resolve per session, no unload, the M20 material/texture resolution after restart is approved as scheduled work), KI-0011 (glTF import is a geometry slice), KI-0005 (flat shadow bias, unchanged), TD-0002 (bindless slot reuse, resolved) and the M19 remnants below.

## Inherited M19 consequences the T000 packet must answer

1. **Shading-input source versus persistent materials.** Albedo is `DemoColor` times a session-only default material; M20 decides what replaces it and what becomes of `DemoColor` (KI-0009).
2. **Per-primitive materials** (ADR-0019, ADR-0020 section 4): sub-mesh or entity level.
3. **Tangents and UV use.** The attribute stream has UV0 and a normal only.
4. **sRGB versus linear maps.** The colour targets are `_SRGB` with linear shader output; albedo sampling through an `_SRGB` view is correct, data maps need UNORM.
5. **The renderer's material binding.** One material index and one bindless index per draw in the push constant; the 128 B limit.
6. **Pipeline count.** ADR-0020 deferred dynamic front-face state "when the pipeline count grows (M20)"; permutations for alpha test or map presence are the likely trigger.
7. **Limits recorded by M19:** one shadowed view at a time, default instance buffer 1024 draws (growth by recreation was not exercised live), display scale other than 100% not exercised.

## Unselected option analysis (T000 re-verifies and decides)

- **Asset form.** Sidecar-identified files with a kind field (additive sidecar schema) versus a separate material/texture JSON format with its own identity versus embedding in the project descriptor. Each changes the catalog scan and the sidecar compatibility rule.
- **Texture colour space.** Role in the sidecar versus in the referencing material slot versus inferred from the file: affects reuse of one image as colour and data and the failure when a role is wrong.
- **RHI texture path.** Extend `create_texture_from_file` with a descriptor (format role, mips) versus add a create-from-memory/descriptor call and decode in `engine/assets` versus a separate texture-upload object; blit-generated mips versus offline mips; shared sampler with raised `maxLod` versus per-texture samplers. A public RHI change is a human gate (ADR-0003, ADR-0016).
- **GPU material layout.** Grow `MaterialParams` (new ABI, reflection-tested) versus a second storage record versus indexing a texture-set table; fixed texture slots versus a variable list; fallback textures per slot.
- **Tangents.** Generate in the importer into a wider attribute record or a third stream (mesh format change, ADR-0019) versus derive in the fragment shader from screen-space derivatives (no asset change, lower quality on mirrored or degenerate UVs) versus MikkTSpace at import.
- **Assignment model.** A new additive scene component (e.g. a material reference per entity) versus fields on `MeshRenderer` versus per-sub-mesh arrays on the mesh asset; additive optional entries keep `kSceneFileVersion` 1.
- **glTF material import.** Ignore (status quo, assign in the editor only) versus import base colour/normal/metal-rough/AO references and factors into material assets with their images copied beside the model versus import on demand.
- **Lifetime.** Keep the no-unload asset cache and let textures/materials live to device teardown (consistent with KI-0010) versus reference-counted texture/material ownership; the 256/1024 caps and slot reuse under TD-0002 decide how soon this matters.
- **Authoring UI.** Inspector entry with path/catalog pickers and undo through a new value-edit history entry (the `LightEdit` pattern) versus waiting for the M21 browser.

## Measurement scenarios (to be run only when a design is approved; nothing is measured yet)

- GPU time of the recorded frame (the M19 timestamp method, recorded with its exact environment) for the default scene, the 145-entity `rock.glb` hierarchy and a textured scene with all five maps on a representative number of draws, maps off versus on, mips off versus on.
- Texture memory per map set (RGBA8 with and without a full mip chain) and the number of bindless slots and material records consumed; sampler/filtering cost only as a measured comparison, not a budget.
- Import/load time of a project with several 2k-4k PNG/JPEG maps (one synchronous staging upload per texture today).

## Official references to collect in T000 (not collected here)

glTF 2.0 specification (materials, `pbrMetallicRoughness`, `normalTexture`, `occlusionTexture`, texture/sampler objects, colour-space rules, tangent generation rule when `TANGENT` is absent, MikkTSpace), the Khronos glTF-Sample-Assets materials models, Vulkan specification (format features and sRGB/UNORM views, mip level and blit requirements, sampler `maxLod`/anisotropy, `VK_EXT_descriptor_indexing` bindless limits), stb_image documentation, and the material/texture asset behaviour of Unity (Material and Texture import settings, sRGB flag), Unreal (Texture sRGB and compression settings, material parameters) and Godot (StandardMaterial3D), each with URL and access date.
