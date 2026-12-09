# Research: 0037 - Terrain with layered dirt, grass and rock materials

Status: T000 record added (2026-12-07) — the approved design is [ADR-0035](../../../docs/decisions/ADR-0035-terrain-layered-materials.md), not this file; baseline prepared by 0036:T005 at main `77c7a34` (after M33's T004 delivery); T000 re-verifies every fact against the then-current source and completes the option comparison. Nothing here is approved design.

## Source facts at preparation (main `77c7a34`, to re-verify in T000)

- No terrain, height-field or splat code exists in `engine`, `editor` or `shaders`. Ground is drawn as imported glTF meshes or built-in cubes (the courtyard floor of `sky_scene.json` and `fog_scene.json`).
- Materials (ADR-0021): one `MaterialParams` per mesh (64 B: albedo factor, roughness, metallic, normal scale, occlusion strength, five bindless texture indices, flags reserved at 0), a fifth hand-kept layout (C++, Slang, stride constant, reflection test). Bindless capacity: 1024 textures and 256 materials (`vulkan_descriptors.hpp`), no unload (KI-0010). There is no layered or blended material, no texture array and no triplanar path.
- RHI formats (`rhi/types.hpp`): RGBA8 UNORM/SRGB, BGRA8, RG32F, RGB32F, RGBA32F, D32F, RG32UI and RGBA16F; no single-channel 16-bit format and no block-compressed format. 3D images and in-frame compute exist since M32/M33; `rhi::kMaxVolumeExtent` is 2048.
- The scene renderer draws lit meshes in one forward pass with an instanced permutation, clustered point lights, four sun cascades, writing pre-exposed radiance to an RGBA16F target; the post pass applies the fog, the aerial perspective, exposure and ACES (ADR-0034). Push constants are full at 128 B (KI-0004); device-global light, shadow, cluster, atmosphere and fog state lives in `rhi::Device` (set 0 bindings up to 16).
- Physics (`engine/physics`, Jolt behind `PhysicsBackend`): `physics::Shape` is `std::variant<BoxShape, SphereShape>`; the character's capsule is private to the character; one sphere-cast query serves the follow camera (ADR-0029). Jolt provides `HeightFieldShape` and `MeshShape`, not yet used.
- Scene format version 3 with optional `exposure`, `sky` and `fog` root entries and migrations from versions 1 and 2 (ADR-0009, ADR-0033, ADR-0034). Committed Sandbox textures include Poly Haven CC0 sets (`Rock051`, `WoodFloor043`, `CorrugatedSteel009`); no grass or dirt set yet.

## Primary references to read in T000

- F. Losasso and H. Hoppe, "Geometry Clipmaps: Terrain Rendering Using Nested Regular Grids", SIGGRAPH 2004; and the GPU Gems 2 chapter on GPU geometry clipmaps.
- F. Strugar, "Continuous Distance-Dependent Level of Detail for Rendering Heightmaps (CDLOD)", Journal of Graphics, GPU and Game Tools, 2009.
- A. Andersson, "Terrain Rendering in Frostbite Using Procedural Shader Splatting", SIGGRAPH 2007 course; and later Frostbite and Far Cry 5 terrain talks (GDC 2018) for virtual texturing and height-based blending.
- Unreal Engine Landscape documentation (layer blending, weight maps, height-blended layers) and Unity Terrain documentation, as state-of-the-art product behaviour.
- B. Golus, "Normal Mapping for a Triplanar Shader" (2017), for triplanar normals on steep slopes.
- Jolt Physics documentation for `HeightFieldShape` (block size, bits per sample, materials) and `MeshShape`.
- Official Vulkan and Slang documentation for any new image formats, texture arrays and sampling.
- Poly Haven and ambientCG licence pages (CC0) for the proposed dirt, grass and rock texture sets.

## Options to compare in T000 (unselected)

1. Representation: a regular height field (a component referencing a height asset) with chunked or CDLOD level of detail (recommended direction to evaluate first: matches Unreal's Landscape and Jolt's height field), an imported terrain mesh with no special path, or GPU geometry clipmaps.
2. Height data: a 16-bit height image imported as an asset (needs a single-channel 16-bit format or CPU-side decoding), procedural generation with noise, or editor sculpting; its scale and resolution.
3. Materials: a weight map for painted layers, slope and height rules, height-based blending between layers, triplanar projection on steep rock, stochastic or macro-variation tiling breakup; texture arrays versus bindless indices; a dedicated terrain material record versus extending `MaterialParams`.
4. Collision: Jolt `HeightFieldShape` through a new `physics::Shape` alternative (a public API and scene-format change), or a `MeshShape` from the rendered triangles.
5. Authoring: import plus parameters only, a procedural generator with parameters, or sculpt and paint brushes with undo of large data; whether the terrain is pickable.
6. Content: CC0 dirt, grass and rock sets with recorded licences, their resolution, and a generated terrain scene beside the fog scene.

## T000 record (2026-12-07, main `ba9b343`)

Source facts re-verified at `ba9b343` (after M33's delivery): no terrain, height-field or splat code; `Draw` = 12 B position stream, 36 B attribute stream (normal, uv, tangent), `uint32` indices, per-instance model/colour/entity/flags; `MaterialParams` 64 B with no free field; push constants full (KI-0004); bindless 1024 textures and 256 materials (KI-0010); RHI formats unchanged from the baseline above; sampled image arrays (up to 64 layers, `kMaxSampledImageLayers`) only for RGBA16F; stb_image linked for decoding (`stbi_load`, `stbi_loadf_from_memory` in use; `stbi_load_16` in the same header), no image writer in `engine` or `editor`; `physics::Shape` = `std::variant<BoxShape, SphereShape>` in `ecs::Collider`; Jolt (vcpkg `joltphysics`) behind `engine/physics/jolt`; only `CorrugatedSteel009`, `Rock051` and `WoodFloor043` texture sets committed.

References: the primary references listed above were used from the agent's existing knowledge of them and were not re-fetched in this session (CDLOD morphing, Unreal Landscape layer and height blending, Frostbite procedural shader splatting, Golus whiteout triplanar normals, Jolt `HeightFieldShape`); the implementing tasks verify the version-specific details they depend on (Jolt's sample-count/block-size rule, Slang module sharing) against the official documentation of the versions in use. No CC0 set was chosen yet: T003 chooses ambientCG or Poly Haven dirt and grass sets and records their licences.

Decision form (AskUserQuestion, 2026-12-07, recommendation first): representation (chunked height field with CDLOD; GPU geometry clipmaps; imported glTF only; single mesh without LOD), materials (splat with height blend, triplanar and tiling breakup; rules only; plain splat), collision (private Jolt height field; public `physics::Shape` alternative; `MeshShape`), authoring (generate/import plus paint; full sculpt and paint; generate/import only). Answers: "Chunked heightfield (Recommended)", "Splat + height blend (Recommended)", "Jolt HeightFieldShape (Recommended)" and "I would chose a full sculpt and paint, with the generate / importe / paint option to generate quickly a procedural terrain but the possiblity to create / edit one". The resulting design and its rejected alternatives are in ADR-0035.

