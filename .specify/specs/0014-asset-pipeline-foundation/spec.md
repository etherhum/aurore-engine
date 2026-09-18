# Spec: 0014 - Asset Pipeline Foundation (Phase 12a: asset UUIDs, glTF mesh import, MeshRenderer serialization)

Status: APPROVED (2026-09-16). All three architecture decisions below
confirmed by the human. See tasks.md for implementation.

## Summary

Give Aurore its first real asset-identity system and its first external
mesh importer: every entity in every sample/demo/editor scene currently
renders a single hand-authored, hardcoded cube (or, for `pbr_demo`,
procedurally-generated spheres) - there is no way to load an actual
authored 3D model. This milestone adds **asset UUIDs** (a stable
identifier surviving file renames/moves, minted on first import and
recorded in a JSON sidecar), a **glTF 2.0 mesh importer** (`tinygltf`,
new dependency), and closes M11/M13's long-standing, explicitly-
documented gap: **`ecs::MeshRenderer` becomes serializable**, referencing
its mesh by asset UUID rather than being excluded from `Scene::save`/
`load` entirely.

This is `ROADMAP.md`'s Phase 12a, the first half of Phase 12 ("Asset
Pipeline"), split for the same reason Phase 4/4b, 8/8b, and 11a/11b were
each split - a real, concrete, independently-demonstrable slice now
(load one real mesh) rather than one giant milestone covering
dependency graphs, a cook/offline-processing pipeline, texture-asset
UUID-ification, and hot-reload all at once (Phase 12b, deferred,
unscheduled).

## Motivation

Every sample and the editor itself currently hand-builds mesh geometry
in C++ (a hardcoded cube's vertex/index arrays, copy-pasted across
`textured_mesh_demo`, `materials_demo`, `lighting_demo`, `shadows_demo`,
`scene_demo`, and the editor's own hardcoded scene). M11's scene
serialization explicitly excluded `MeshRenderer` for exactly this reason
("no asset-UUID system exists" - spec 0011's documented gap, reconfirmed
by M13's spec.md non-goals). There is no path today from "an artist (or
this project's own future self) authors a real 3D model in Blender" to
"it appears in the editor" - this milestone builds that path's first,
foundational piece.

## Requirements

- R1: **Asset UUID** - a 128-bit UUID type (`assets::AssetId`), minted
  once when a source file is first imported and persisted in a JSON
  sidecar (`<source-file>.meta.json`, e.g. `cube.gltf.meta.json`)
  alongside the source file. The sidecar also records a content hash
  (staleness detection - informational only this milestone, no
  automatic reimport-on-change/hot-reload, Phase 12b) and the importer
  name/version that produced it.
- R2: **glTF 2.0 mesh importer** (`engine/assets`, new module,
  `tinygltf` new dependency, research.md Question 3): reads a
  `.gltf`/`.glb` file's first mesh primitive (position + normal + UV,
  matching every existing sample shader's vertex layout unchanged -
  `textured_mesh.vert.slang` is not modified), uploads vertex/index
  data via `rhi::Device::create_buffer()` (existing public API,
  unmodified), and produces a `MeshAsset{vertex_buffer, index_buffer,
  index_count}`. Static geometry only - skinning/animation data is
  explicitly out of scope (Phase 14).
- R3: **In-memory asset cache** - a simple `AssetId -> MeshAsset`
  cache (not the full dependency-graph/streaming system Phase 12b will
  need) so importing/referencing the same mesh UUID twice in one
  session reuses the already-uploaded GPU buffers rather than
  duplicating them.
- R4: **`ecs::MeshRenderer` becomes serializable** - gains an
  `assets::AssetId mesh` field (replacing or alongside its existing
  opaque `vertex_buffer_id`/`index_buffer_id`/`index_count` fields, a
  design detail for plan.md) and a `to_json`/`from_json` +
  `component_registry()` entry (mirrors `Transform`'s existing M11
  pattern exactly) so `Scene::save`/`load` can persist it. This is the
  human-approved boundary change from research.md Question 5:
  `engine/ecs` gains a dependency on the new `engine/assets` module
  (the same *kind* of cross-module dependency M6/M10 already
  established for `MeshRenderer::material`, not a new category of
  exception).
- R5: At least one sample or the editor demonstrably loads a real
  `.gltf`/`.glb` file (not a hand-authored cube) and renders it
  correctly - the concrete, demonstrable proof this milestone exists to
  produce.
- R6: Manual verification on real hardware: import a real glTF asset
  (e.g. a simple Blender-exported cube/sphere, or a suitable CC0 test
  asset from Khronos's own `glTF-Sample-Assets` repository), confirm
  its UUID sidecar is created correctly, confirm it renders correctly,
  confirm a `Scene::save`/`load` round-trip correctly persists/restores
  a `MeshRenderer` referencing it (closing M11's documented gap for
  real) - zero Vulkan validation warnings (mirrors M8-M13's precedent).
- R7: Unit tests for all genuinely pure, CPU-only logic - `AssetId`
  equality/serialization, sidecar JSON round-trip, content-hash
  computation - per this project's general testing philosophy. The
  glTF-parsing-to-GPU-upload path itself is not meaningfully unit-
  testable without a real device (mirrors this project's existing
  GPU-dependent-code precedent, `docs/known-issues.md` KI-0001).

## Architecture decisions requiring human approval

Three decisions in this spec are gated per AGENTS.md Section 7 /
Constitution Section 7 and must be confirmed by the human before
implementation begins:

1. **New dependency: `tinygltf` via vcpkg** (research.md Question 3) -
   depends only on `nlohmann-json` and `stb`, both already vendored
   (M11, M3 respectively) - zero new transitive dependency surface.
   Alternatives considered: `fastgltf` (adds `simdjson`, a genuinely
   new dependency, for a performance benefit this milestone's small
   editor-authored test assets don't need), `cgltf` (C99 API, more
   manual, no compensating benefit given `tinygltf`'s dependency fit).
2. **Asset identity format: UUID + JSON sidecar** (research.md
   Question 1) - `<source>.meta.json` per imported asset, mirroring
   this project's own M11 precedent (`nlohmann-json`) rather than a
   central registry-with-move-recovery-heuristics (Unreal/Renegade-
   Engine-style) - simpler, sufficient for this milestone's scope,
   with the accepted limitation that a lost/deleted sidecar mints a
   new UUID on reimport rather than being recovered.
3. **`ecs::MeshRenderer` public shape changes** (research.md Question
   5) - gains an `assets::AssetId` field, a real public API change to
   an existing M10 component, and a new `engine/ecs` -> `engine/assets`
   module dependency (the same kind of cross-module dependency M6
   already established for `MeshRenderer::material`, not a new
   category of exception, but still a public-API change requiring
   explicit sign-off per Constitution Section 7).

Also flagged, not requiring a decision (research-backed
recommendation, AGENTS.md Section 8): **glTF 2.0 as the sole supported
mesh import format** this milestone (research.md Question 2) - no FBX/
OBJ support, matching several surveyed peer engines' explicit
rationale ("one well-specified load path is worth more than four
half-supported ones").

## Non-goals (explicitly out of scope for this spec)

- **Dependency graph / reverse-dependency tracking** - Phase 12b. This
  milestone's asset cache (R3) is a flat `AssetId -> MeshAsset` map,
  not a graph; nothing yet needs "what references this asset."
- **A cook / offline-processing step producing an optimized binary
  runtime format** distinct from the source `.gltf`/`.glb` - Phase 12b.
  This milestone imports directly from the source file at load time
  every time (cached in-memory per R3, not cached to disk in any
  engine-native format).
- **File-watching / hot-reload on asset change** - Phase 12b. Mirrors
  M5's shader-hot-reload precedent existing as a *separate*, later
  capability, not bundled with the first import capability.
- **Texture assets gaining UUIDs / sidecars** - textures continue to
  load exactly as `textured_mesh_demo` (M3) already does (a hardcoded
  path, `stb_image`, no asset-identity wrapper) - Phase 12b's scope,
  not this one's. Only mesh geometry gets the new asset-identity
  treatment this milestone.
- **Materials gaining an asset-file representation** - a glTF file's
  material data (base color, metallic/roughness factors, texture
  references) is not imported or converted to `materials::
  MaterialInstance` this milestone; an imported mesh renders with
  whatever default/existing material the calling sample/editor already
  assigns, exactly as the hardcoded cube does today. A real "glTF
  material -> Aurore MaterialInstance" import path is real, cited work
  (research.md's surveyed engines all do this) but is out of scope
  here - flagged explicitly so it is a documented gap, not a silent
  omission.
- **Skinning / animation import** - Phase 14 (Animation)'s territory.
  Only static mesh geometry (position/normal/UV) is imported.
- **A visual asset browser / drag-and-drop-into-editor UI** - this
  milestone's import path is programmatic (a function call given a
  file path), not an editor panel. A future editor-facing "Assets"
  panel (mirrors M12/M13's panel precedent) is real future work, not
  built here.
- **Multiple mesh primitives / multiple meshes per glTF file** - only
  the first mesh's first primitive is imported this milestone; a glTF
  file containing multiple sub-meshes (e.g. a multi-material model)
  is a documented, accepted limitation, not silently mishandled (the
  importer logs which primitive it picked).
- **Any changes to `engine/rhi`'s abstract interface,
  `engine/render_graph`, or `engine/materials`'s public APIs** - this
  milestone's only public-API change is to `engine/ecs::MeshRenderer`
  (explicitly called out above) plus the new `engine/assets` module
  itself; no other existing module's public surface changes.

## Open questions

- **Exact `MeshRenderer` field shape** (replace `vertex_buffer_id`/
  `index_buffer_id`/`index_count` outright with just an `AssetId`, or
  keep both and let a render-sync step resolve one from the other?) -
  a plan.md-level implementation detail, not requiring further human
  input per AGENTS.md Section 8 - recommendation: replace outright: an
  entity's `MeshRenderer` should mean "render this asset," with buffer
  ids becoming the asset cache's internal concern, not the component's
  public shape (cleaner, and every other component in this project
  favors "least data needed to express intent" - e.g. `Transform`
  stores position/rotation/scale, not a precomputed matrix).
- **Where do imported/cached test assets live on disk for samples/
  editor to reference?** Recommendation: a new top-level `assets/`
  directory (mirrors `samples/`, `editor/`, `docs/` as a top-level,
  clearly-named concern), containing at least one small, real,
  license-clear `.glb` test file (a CC0 asset from Khronos's own
  `glTF-Sample-Assets` repository, or a Blender-exported primitive
  authored for this project) plus its `.meta.json` sidecar (committed
  to version control, per every surveyed engine's own documented
  convention of committing sidecars alongside source assets).

## Acceptance criteria

- `assets::AssetId` exists, is unit-tested (equality, JSON round-trip).
- A glTF mesh importer exists, reads a real `.gltf`/`.glb` file's first
  mesh primitive, uploads vertex/index data via the existing
  `rhi::Device::create_buffer()` API, and produces a `MeshAsset` (R2).
- A sidecar `.meta.json` is created/read correctly, recording a UUID +
  content hash + importer name/version (R1).
- Re-referencing the same asset UUID within one session reuses cached
  GPU buffers, not a duplicate upload (R3).
- `ecs::MeshRenderer` has a `to_json`/`from_json` + registry entry;
  `Scene::save`/`load` correctly round-trips a `MeshRenderer`
  referencing a real imported mesh (R4, R6) - the M11/M13-documented
  gap is closed.
- At least one sample or the editor renders a real, non-hardcoded,
  imported `.gltf`/`.glb` mesh (R5) - zero Vulkan validation warnings
  on real hardware (R6).
- `PROJECT_STATUS.md`, `FEATURES.md`, `MILESTONES.md` updated per
  AGENTS.md Section 4 once implementation and convergence are complete.

## Future reconsideration criteria

- **Revisit FBX/OBJ import support:** if a concrete future need (e.g.
  a purchased/downloaded asset pack only available in FBX) makes
  glTF-only a real blocker - not yet the case; every current/planned
  test asset can be authored/exported as glTF.
- **Revisit the flat in-memory asset cache (R3) for a real dependency
  graph:** once Phase 12b's cook/streaming/hot-reload work begins, or
  once a concrete scenario needs "what else references this asset"
  (e.g. safe-delete-with-usage-check in the editor's asset browser, not
  yet built).
- **Revisit the JSON-sidecar identity model for a central registry:**
  if sidecar loss/corruption becomes a real, observed problem (not
  hypothetical) - central-registry-with-move-recovery is real,
  cited-by-multiple-engines work, just unneeded complexity until a
  concrete pain point exists.
