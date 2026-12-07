# Research: 0037 - Terrain with layered dirt, grass and rock materials

Status: DRAFT (2026-12-07) — baseline prepared by 0036:T005 at main `77c7a34` (after M33's T004 delivery); T000 re-verifies every fact against the then-current source and completes the option comparison. Nothing here is approved design.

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
