# Research: 0038 - Vegetation: alpha-tested foliage, instancing, wind and scattering

Status: T000 record added (2026-12-09) — the approved design is [ADR-0037](../../../docs/decisions/ADR-0037-vegetation-gpu-driven-foliage.md), not this file; baseline prepared by 0037:T005 at main `3c74542` (after M34's T004 delivery); T000 re-verifies every fact against the then-current source and completes the option comparison. Nothing here is approved design.

## Source facts at preparation (main `3c74542`, to re-verify in T000)

- No vegetation, foliage, wind-animation or scattering code exists in `engine`, `editor` or `shaders`.
- Alpha: ADR-0021 section 2 ignores base-colour alpha; `shaders/textured_mesh.frag.slang` has a `USE_ALPHA_TEST` permutation (a 0.5 cut-out `discard`) declared to prove the permutation mechanism, and the scene renderer always compiles it with `USE_ALPHA_TEST=0` (`engine/scene_renderer/src/scene_renderer.cpp`). The glTF importer does not read `alphaMode` or `alphaCutoff`. The shadow pipelines have no alpha test.
- Materials (ADR-0021): one `MaterialParams` per mesh (64 B, flags reserved at 0), a hand-kept layout (C++, Slang, stride constant, reflection test); 1024 bindless textures and 256 materials, no unload (KI-0010).
- Instancing (ADR-0020 section 3): an instanced permutation (`INSTANCED_TRANSFORM=1`) with a 96 B per-instance vertex stream (`scene_renderer::InstanceData`: model matrix, normal data, flags with bit 0 unlit and bit 1 preview rig) filled on the CPU per frame; no indirect draws, no GPU culling and no compute-written instance buffers in the RHI's draw path.
- Pipelines (`rhi/pipeline.hpp`): a `CullMode` per pipeline (default `None`), the additive `depth_compare` (ADR-0036); no multisampling and no alpha-to-coverage state.
- The scene renderer's main views use reverse-Z with a 5 km editor far plane; the sun's four cascades cover a 200 m shadow distance with a fade (ADR-0036). Push constants are full at 128 B (KI-0004); device-global state lives in `rhi::Device` with set 0 bindings up to 17 (`TerrainParams`).
- Terrain (ADR-0035): `ecs::Terrain` with CPU-side `uint16` heights (N = 2^k + 1), an RGBA8 splat map of up to four layers, normals, slope and height rules, chunks with CDLOD; sculpt, paint, regenerate and import edit it with dirty-rectangle undo; scene format version 4 with `.r16`/`.splat` sidecars.
- Wind exists only as the M33 fog's noise drift (`scene::FogSettings::wind`, a 3-vector).
- Physics: box and sphere `physics::Shape`, the private terrain height field and the character's capsule; the follow camera's sphere cast (ADR-0029).
- Content: Poly Haven and ambientCG CC0 sets are committed with their licences in `projects/Sandbox/Assets/README.md` (`Rock051`, `Ground048`, `Grass004`, props); no plant model.

## Primary references to read in T000

- K. Pelzer, "Rendering Countless Blades of Waving Grass", GPU Gems ch. 7 (2004); and the Ghost of Tsushima grass talk (E. Wohllaib, GDC 2021) for procedural grass blades, wind and LOD.
- T. Sousa, "Vegetation Procedural Animation and Shading in Crysis", GPU Gems 3 ch. 16 (2007): hierarchical bending, detail bending and leaf translucency.
- Unreal Engine Foliage and Procedural Foliage documentation, and the Landscape Grass Type (density from landscape layers), as state-of-the-art product behaviour; Unity Terrain details and trees.
- The Far Cry 5 procedural world talk (E. Carrier, GDC 2018) for rule-based scattering over terrain.
- Impostors: R. Brucks' octahedral impostors (2018) and Unreal's impostor baker, for distant trees.
- I. Castaño, "Computing Alpha Mipmaps" (2010) and alpha-to-coverage notes for stable cut-out foliage at distance.
- Official Vulkan documentation for indirect draws, `multiDrawIndirect`, alpha-to-coverage and multisampling; Slang documentation for the shader side.
- Poly Haven and ambientCG licence pages (CC0) for the proposed plant models and textures.

## Options to compare in T000 (unselected)

1. Representation: imported glTF plants with alpha-tested leaf cards (recommended direction to evaluate first: matches the existing import and material path), generated grass blades for the ground layer, billboard or octahedral impostors for distant large plants.
2. Alpha: a material alpha mode and cutoff (an ADR-0021 and glTF import change), alpha-tested shadow and entity-id pipelines, two-sided leaves with flipped normals, mip-preserving alpha coverage.
3. Instancing and culling: the existing CPU-filled 96 B instance stream with per-chunk culling, or GPU-generated instances with compute culling and indirect draws (RHI additions); distance fade and LOD.
4. Wind: a global wind direction and strength with per-instance phase, vertex bending in a shared Slang module used by the lit, shadow and entity-id passes, driven by the frame or Play clock.
5. Scattering: density rules from the terrain's layers, slope and height with a seed, optionally a painted density layer; per-chunk generation on the CPU, regenerated on terrain edits, stored or derived at load.
6. Interaction and collision: none for grass; colliders or none for larger plants; optional bending near the character.
7. Authoring and persistence: a vegetation component or terrain settings with plant types, rules and densities, undo, scene format version 5 or an additive entry.
8. Content: CC0 grass and plant models with licences and a generated vegetation scene beside the terrain scene.

## T000 record (2026-12-09, main `f569237`)

Re-verified against the source: every baseline fact above still holds at `f569237` (`frag_permutation` compiles `USE_ALPHA_TEST=0`; the importer reads no `alphaMode`, `alphaCutoff` or `doubleSided`; `MaterialParams` keeps `flags` reserved at 0 and two padding words; the shadow pipeline is depth-only with `CullMode::None` and the lit pipelines cull back faces; `CommandList` has `draw`, `draw_indexed` and `dispatch` and no indirect draw; `InstanceData` is 96 B; the only wind is `FogSettings::wind`; `SceneRenderer` takes `time_seconds`). Content: Poly Haven's licence page states that all its assets, models included, are CC0; its nature models include grass clumps (`grass_medium_01`, `grass_medium_02`, `grass_bermuda_01`), small plants (`fern_02`, `dandelion_01`, several flowers), shrubs (`shrub_01`-`shrub_04`) and trees and saplings (`tree_small_02`, `fir_sapling`, `pine_sapling_medium`, `pine_tree_01`, `fir_tree_01`, the last very high in polygons), read from the Poly Haven public API listing on 2026-12-09 (per-asset polygon counts are checked when each is downloaded). The human's decisions, the compared options and the rejected alternatives are in [ADR-0037](../../../docs/decisions/ADR-0037-vegetation-gpu-driven-foliage.md).
