# ADR-0037: Vegetation with alpha-tested cards, procedural grass, GPU-driven instancing and wind (M35)

Status: ACCEPTED (2026-12-09) — decisions of feature 0038 only. Implementation, acceptance and delivery belong to the [0038 task ledger](../../.specify/specs/0038-vegetation/tasks.md); nothing here is observed behaviour. Amends [ADR-0009](ADR-0009-scene-serialization-hierarchy.md) (scene format version 5 with a chained migration), [ADR-0021](ADR-0021-textured-pbr-material-assets.md) (alpha mode, cutoff and double-sidedness in `MaterialParams`' reserved fields, size unchanged) and [ADR-0034](ADR-0034-volumetric-fog-hdr-post.md) (the fog's noise drift reads the new scene wind), and adds to the scene renderer ([ADR-0020](ADR-0020-editor-lit-scene-rendering.md)), the RHI draw API and the physics use of the simulation ([ADR-0025](ADR-0025-collision-authoring.md), [ADR-0026](ADR-0026-editor-play-stop.md)) as section 8 names.

## Context

At main `f569237` (M34 complete) there is no vegetation, foliage, wind-animation or scattering code in `engine`, `editor` or `shaders`. ADR-0021 ignores base-colour alpha; `textured_mesh.frag.slang` has a `USE_ALPHA_TEST` permutation (a 0.5 `discard`) that the scene renderer always compiles at 0 (`frag_permutation` in `scene_renderer.cpp`); the glTF importer reads neither `alphaMode`, `alphaCutoff` nor `doubleSided`; the shadow pipeline is depth-only with no fragment stage. `MaterialParams` is 64 B with `flags` (reserved, 0) and two padding words free. The scene renderer draws `Draw` records with a CPU-filled 96 B `InstanceData` stream (ADR-0020 section 3); the lit pipelines cull back faces, the shadow pipeline culls none. `rhi::CommandList` has `draw`, `draw_indexed` (instanced) and `dispatch`, no indirect draw; there is no multisampling. Push constants are full at 128 B (KI-0004); set 0 bindings run to 17 (`TerrainParams`); bindless capacity is 1024 textures and 256 materials with no unload (KI-0010). The terrain ([ADR-0035](ADR-0035-terrain-layered-materials.md)) keeps `uint16` heights and an RGBA8 four-layer splat map on the CPU, with sculpt, paint, regenerate and import editing dirty rectangles under undo; the scene format is version 4 with `.r16`/`.splat` sidecars. The only wind is `scene::FogSettings::wind`, a 3-vector velocity that drifts the M33 fog noise. Physics shapes are box and sphere; the terrain height field and the character capsule are private. Poly Haven publishes its models under CC0 site-wide (polyhaven.com/license), including `fern_02`, `dandelion_01`, `shrub_01`, `tree_small_02`, `fir_sapling` and `pine_sapling_medium`.

## Problem

Choose how M35 represents, shades, instances, culls, animates, places, collides with, authors and saves grass and plants over the M34 terrain (spec R1-R7), and what this changes in materials, the RHI, the renderer, physics, the editor and the scene format.

## Options

The T000 decision forms (two AskUserQuestion forms on 2026-12-09, recommendation first in each question; facts in [research](../../.specify/specs/0038-vegetation/research.md)):
1. Representation and leaves: imported alpha-tested cards only; cards plus procedural compute grass blades; cards plus octahedral impostors.
2. Instancing and culling: GPU-driven (compute culling per view and cascade, indirect draws); the existing CPU stream with per-chunk CPU culling.
3. Wind: Crysis-style hierarchical bending with a vegetation-only wind; the same bending with one scene wind shared with the fog.
4. Placement: layer rules derived at load; rules plus a painted density map; stored instances.
5. Authoring of stored instances: a rules fill plus add/erase brushes; brushes only.
6. Collision: trees only; trees plus grass bending near the character; none.
7. Persistence: version 5 with a binary `.veg` sidecar; version 5 with instances inline in JSON.
8. Content and acceptance: a small CC0 set with an informational measurement; the same without a measurement; a larger set.

## Decision

The human answered on 2026-12-09: "Cards + procedural grass", "GPU-driven (Recommended)", "Crysis bending, one shared wind", "Stored instances"; then "Rules seed + brushes (Recommended)", "Trees + grass bending", "v5 + .veg sidecar (Recommended)", "Small set + measured (Recommended)". The RHI, binding and module consequences of section 8 were presented with those options. Numbers below are working values for the implementing task to confirm, not measurements.

### 1. Representation: imported alpha-tested cards, plus procedural grass blades

Plants other than the ground grass (ferns, flowers, shrubs, saplings, small trees) are imported CC0 glTF meshes whose leaves are alpha-tested cards. Each plant type has a draw distance and fades out by a dithered alpha-test threshold over the last 10 % of it (no cross-fade blending, no impostors in M35; revisit for trees beyond the shadow distance). The ground grass is procedural: blades generated on the GPU each frame by a compute pass from the terrain's splat layers (a per-layer density, working 0 for rock and dirt, up to about 40 blades per m² for grass near the camera, thinning with distance to a working 60 m end), so it always follows sculpt and paint without stored data. Each blade is a few-vertex curved strip with a width, height, lean and colour variation from a hash of its terrain-cell position (stable frame to frame, the Ghost of Tsushima approach), shaded by the lit shader's lighting with a grass normal tilted toward the terrain normal at distance.

### 2. Leaf materials: alpha mask, two sides and translucency

The glTF importer reads `alphaMode` (`MASK` honoured, `BLEND` imported as `MASK` with a logged diagnostic, `OPAQUE` unchanged), `alphaCutoff` (default 0.5) and `doubleSided`. `MaterialParams` keeps its 64 B and offsets: `flags` bit 0 = alpha mask, bit 1 = double-sided, bit 2 = foliage translucency; the first padding word becomes `alpha_cutoff` (float); the second stays padding. The C++ struct, the Slang mirror, the stride constant and the reflection test change together. Alpha-masked materials draw through `USE_ALPHA_TEST=1` permutations of the lit and entity-id pipelines and through a new alpha-tested shadow pipeline (the shadow vertex stage plus a fragment stage sampling the base-colour alpha); opaque materials keep their current pipelines. Double-sided materials draw with culling off and flip the normal on back faces. Leaf translucency is a wrap-diffuse transmission term lit by the sun from behind, weighted by a per-material factor (the Unreal "two-sided foliage" model, simplified). Base-colour mips of masked materials are generated with coverage preservation (Castaño 2010) at import so cut-out leaves do not thin out at distance; there is no alpha-to-coverage (no multisampling).

### 3. Instancing and culling: GPU-driven

The stored plant instances (section 4) live in one GPU storage buffer per scene, uploaded when they change. A compute pass per frame culls them for the main view (frustum, per-type draw distance) and for each sun cascade (x/y planes and distance, as the terrain does), and writes compacted 96 B `InstanceData` records (the ADR-0020 layout, so the existing lit and shadow vertex inputs read them) and indirect draw arguments, one per plant type and mesh primitive. The procedural grass is generated and culled by its own compute pass into a second compacted buffer with its own indirect arguments. The RHI gains, additively: an indirect usage for buffers, a storage usage readable by compute and bound as a vertex stream, and `CommandList::draw_indexed_indirect(buffer, offset, draw_count, stride)` (one call per draw where `multiDrawIndirect` is absent). A new `InstanceData` flag bit marks foliage for the wind (section 5). Working budget hypotheses (unmeasured): 20 k stored instances and 1-2 M grass blades in view on the RX 7900 XTX at the editor size.

### 4. Placement: stored instances, filled by rules and edited by brushes

A plant instance is a stored record (plant type, position, yaw, uniform scale; working 24 B). The editor fills an area by rules ("Scatter by rules": per plant type a density per terrain splat layer, slope and height limits, a scale range, a minimum spacing and a seed, deterministic on a jittered grid on the CPU) and stores the result; Add and Erase brushes (radius, density, plant type) edit them; each fill or stroke is one undo entry holding the affected instances. Sculpting, regenerating or importing the terrain re-snaps the instances' heights to the new surface and keeps their XZ; painting the splat map does not move or remove stored instances (the procedural grass follows paint by itself). Instances outside the terrain stay where they are.

### 5. Wind: one shared scene wind and hierarchical bending

A new scene setting `wind` (a velocity 3-vector in m/s, a gustiness 0-1) replaces `FogSettings::wind`: the fog noise drift uses its velocity exactly as before. Plants bend in the vertex stage through one shared Slang function used by the lit, shadow and entity-id passes, so shadows stay attached: a main bending of the whole plant along the horizontal wind (stiffness per plant type, height-weighted) and a detail bending of leaf edges (vertex-colour or UV-derived weights, Sousa 2007), both with a per-instance phase from a position hash and a low-frequency gust term. Grass blades use the same function. Time is the scene renderer's existing `time_seconds`: the editor clock outside Play and the Play clock in Play, so Pause and Step hold the plants steady. The wind, per-plant-type bending and grass parameters live in a new set 0 storage binding 18 (`VegetationParams`, a seventh hand-kept layout); push constants do not grow.

### 6. Collision and interaction: trees collide, grass bends around the character

Plant types flagged as trees carry a trunk collider (an existing box or sphere `physics::Shape` with a size and offset per type). On Play start the simulation creates one static body per tree instance from the stored instances (private to the simulation, not `ecs::Collider` entities, not saved); grass, flowers, ferns and shrubs have no collision. The procedural grass bends away from the character: the character's position and capsule radius are uploaded each frame in Play (in `VegetationParams`) and push blades outward with a falloff, recovering over about one second; there is no interaction outside Play and none for card plants.

### 7. Authoring and persistence: scene format version 5 with a `.veg` sidecar

A new `ecs::Vegetation` component (one per scene, like the terrain; a second is refused with a diagnostic) holds the plant types (mesh asset, draw distance, cast shadow, bending stiffness, tree flag and trunk collider, scatter rules) and the procedural grass settings (per-layer density, blade height and width ranges, colour variation, draw distance), edited in an Inspector "Vegetation" section with undo. Its instances are saved in a binary `.veg` sidecar beside the scene (little endian, a header with a version and count, then the records), like the terrain's `.r16`/`.splat`. Scene format version 5 adds the `vegetation` component, the `.veg` sidecar reference and the top-level `wind`; the v4 → v5 migration moves `fog.wind` into `wind.velocity` (gustiness 0), so v1-v4 scenes load and look as before. Save/load/save stays byte-identical; Play/Stop restores the vegetation exactly.

### 8. Consequences for modules, the RHI and the renderer

- No new module. Vegetation data, scattering, sidecar I/O and validation live in `ecs`/`scene` (window-free, CPU-tested); GPU culling, grass generation and drawing in `scene_renderer`; tree bodies in `simulation`; the Inspector section and brushes in `editor` (logic ImGui-free).
- RHI additions are additive only (section 3); the Vulkan backend enables `multiDrawIndirect` and `drawIndirectFirstInstance` when present.
- New shaders: the vegetation culling and grass generation compute shaders, a shared `wind.slang`, the alpha-tested shadow fragment stage; new permutations of `textured_mesh` (`USE_ALPHA_TEST=1`, a `FOLIAGE` wind permutation).
- Set 0 binding 18 `VegetationParams`; bindless budget: the small content set (section 9) adds about 15 textures and 6 materials.

### 9. Content and acceptance

Poly Haven CC0 models `fern_02`, `dandelion_01`, `shrub_01`, `tree_small_02` and `fir_sapling` or `pine_sapling_medium`, each downloaded with the human's approval at the task that commits it and recorded with its licence in `projects/Sandbox/Assets/README.md`; a generated `vegetation_scene.json` derived from `terrain_scene.json`. The ground grass needs no content. Acceptance follows the plan's V-GUI matrix; one measurement is approved, for information and not as a gate: the GPU frame time of `vegetation_scene.json` with and without its vegetation at the editor's size on the acceptance machine.

## Consequences

- Plants and grass become first-class scene content with a heavier renderer: two compute passes per frame and indirect draws, the first GPU-driven path in the engine, which later features (particles, M37) can reuse.
- `MaterialParams`' reserved fields are used; any further material feature needs a layout change.
- The scene format moves to version 5; tooling that reads `fog.wind` must read `wind`.
- Stored instances make vegetation scenes larger on disk (working 24 B per plant) and need the re-snap path on every terrain height edit.
- Tree colliders are built at Play start; very large forests make Play start slower (revisit with streaming).

## Rejected alternatives

- Octahedral impostors for distant trees: an impostor baker and atlas pipeline for a small gain at M35's view ranges; revisit with large forests or the M25 reference scene.
- Card-only grass: a dense meadow from imported grass clumps costs more stored instances and overdraw than generated blades.
- CPU chunk culling with the existing stream: CPU cost grows with plants times cascades, and a GPU path would redo it later.
- A vegetation-only wind: two winds in one scene could disagree; the human chose one shared wind.
- Derived (rule-only) or painted-density placement: the human chose stored instances for per-plant control; rules remain as the fill tool.
- No collision, or collision for every plant: trees are the plants a character should not walk through.
- Instances inline in JSON: large, slow scene files.

## Future reconsideration criteria

Revisit when measured frame time with the approved content misses the editor's interactive target (then LOD meshes, impostors or lower grass density); when M37 particles or streaming need a shared GPU-driven framework; when multisampling arrives (alpha-to-coverage); when a plant type needs branch-level animation or destruction; or when scenes exceed the working instance budget.

## Amendment (2026-12-09, 0038:T001): the alpha settings live in the material file, and mips are sharpened in the shader

0038:T001 found that the glTF importer imports no materials at all (M20; materials are `.material.json` files assigned per primitive entity through `ecs::MaterialRef`, ADR-0021 section 6), so section 2's importer reading does not apply, and that mips are built on the GPU by the backend for textures that opaque and masked materials can share. The human answered on 2026-12-09 (AskUserQuestion): "Material file keys (Recommended)" and "Shader mip sharpening (Recommended)". Section 2 is amended: the material file gains optional keys `alpha_mode` (`"opaque"` default or `"mask"`), `alpha_cutoff` (default 0.5, in [0, 1]), `double_sided` (default false) and `translucency` (default 0, in [0, 1]); `format_version` stays 1 (absent keys keep today's opaque behaviour; older builds ignore unknown keys); the editor's material panel edits them with undo; plant materials are authored as material files (T004b writes them from each glTF's own values); there is no glTF material import. `MaterialParams` carries them as section 2 says (`flags` bits 0-2, `alpha_cutoff` in the first padding word) plus `translucency` in the second padding word, so the record stays 64 B with no free word left. Instead of coverage-preserving mips at import, the alpha-tested shaders scale the sampled alpha by the mip level computed from the UV derivatives before the cutoff test (the Golus mip-sharpening approach), which needs no texture-pipeline change and holds for any shared texture and cutoff.

## Amendment (2026-12-11, 0038:T005a/T005b): the grass casts the sun's shadows, and shadow receivers offset by cascade texels

0038:T006's convergence review found that the procedural grass received the sun's shadows but cast none (an autonomous cost choice of T003b), while spec R1 requires plants to cast and receive them; the human answered "Add a fix task" (0038:T005a). 0038:T005b draws the blades the main view keeps into each cascade that can reach them, through a depth-only grass caster stage with the same blade shape, wind and character push (`shaders/grass_shadow.vert.slang`), the view culling growing each blade's sphere by the tallest blade's horizontal shadow length under the sun (at most 4 m, `VegetationParams::grass_shadow_margin` in the former padding word, 656 B kept). It then found that the lit receivers' fixed 1.0 m shadow normal offset (KI-0005) kept every caster shorter than about 1 m off the ground; the human answered "Per-cascade texel offset (Recommended)" (AskUserQuestion, 2026-12-11): `ShadowCascadeData` gains `texel_world_size` in a former padding word (80 B kept) and receivers offset by 2 texels of their cascade. The informational GPU frame time of section 9 was not measured (no GPU timestamps; the human answered "Leave it as a gap").

## Amendment (2026-12-20, ADR-0045 Decision 3)

[ADR-0045](ADR-0045-jobs-physics-scale-asset-residency.md) Decision 3 (approved 2026-12-17, implemented in 0046:T003) supersedes section 6's "one static body per tree instance". Play start groups the trunks by the 64 m tile that holds each tree's position and creates one static compound body per tile. A hit on a tile still leads to its tree (`PhysicsSync::tree_instance`). What collides, the trunk shapes and the private, unsaved bodies are unchanged.
