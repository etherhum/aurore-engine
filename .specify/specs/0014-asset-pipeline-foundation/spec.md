# Spec: 0014 - Asset Pipeline Foundation (Phase 12a: asset UUIDs, glTF mesh import, MeshRenderer serialization)

Status: APPROVED (2026-09-16); COMPLETE (2026-10-12) — human full-workflow acceptance and T011/T012 documentary convergence delivered in PR #62 with observed CI; implementation remains 260de38 / PR #61.

## As-delivered amendment and validation boundary (2026-10-06)

Authorized documentation reconciliation of merged implementation
`260de38` (PR #61), not retroactive approval or proof of live acceptance:
original R2 requested POSITION/NORMAL/UV under an assumed shared layout.
T005/T007 delivered POSITION-only (12-byte stride) plus uint32 indices
for the editor/scene_demo; richer layouts remain deferred. Tinygltf uses
`find_path` and the corrected-hash local overlay, not a CMake package target.
File-backed IDs remain sidecar-persistent; `register_procedural_mesh`
also mints IDs, valid only in the creating session, without sidecars.

At the 2026-10-06 reconciliation, R6 imported-mesh live save/reload and
T006 repeated-load upload-count evidence were absent. Registry-entry
serialization tests were not `Scene::save`/`load` file/UI evidence.
That historical finding remains true; the subsequent human receipt below
supplies current acceptance without rewriting the original evidence.

## Subsequent human acceptance receipt (2026-10-12)

In the current human/assistant conversation, the human selected **"Full
workflow manually verified"**: import → render → save → reload restored
the same mesh, Vulkan validation was clean, and repeated loading uploaded
only once. This is human manual attestation, not an agent-witnessed GPU
run or a serializer-test surrogate. It accepts R6 and the outstanding R3
observation for the as-delivered scope; T011/T012 completion and observed
documentary publication/CI are recorded in tasks.md.

The human expressly waived missing historical captures for pre-M15
acceptance. No new screenshot, raw validation log, runtime revision,
preset, GPU/driver, or saved-scene/sidecar identity was supplied or is
claimed. `e58d7e2` is only the repository revision reviewed for this
documentary receipt, not the attested runtime revision. Historical T009
rendering evidence remains separate. The waiver applies to historical
acceptance only, not future validation requirements; all delivered
boundaries and non-goals below remain unchanged. See tasks.md T011 for
the exact selected option and T012 for source/ledger convergence review.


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
  name/version that produced it. Non-file-backed procedural mesh IDs are
  minted by `register_procedural_mesh` without a sidecar and are only
  resolvable within the creating session (amendment 2026-10-06).
- R2: **glTF 2.0 mesh importer** (`engine/assets`, new module,
  `tinygltf` new dependency, research.md Question 3): reads a
  `.gltf`/`.glb` file's first mesh primitive's POSITION attribute (12-byte
  float3 stride) and indices (uint32 after widening), matching the
  delivered editor/scene_demo position-only shaders. Upload through
  existing `rhi::Device::create_buffer()` to produce
  `MeshAsset{vertex_buffer, index_buffer, index_count}`. NORMAL/UV import
  and skinning/animation are not delivered (amendment 2026-10-06).
- R3: **In-memory asset cache** - a simple `AssetId -> MeshAsset`
  cache (not the full dependency-graph/streaming system Phase 12b will
  need) so importing/referencing the same mesh UUID twice in one
  session reuses the already-uploaded GPU buffers rather than
  duplicating them.
- R4: **`ecs::MeshRenderer` becomes serializable** - gains an
  `assets::AssetId mesh` field replacing its former opaque
  `vertex_buffer_id`/`index_buffer_id`/`index_count` fields outright;
  `first_index`/`material` remain. A `to_json`/`from_json` +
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
  Only static POSITION/index geometry is imported; NORMAL/UV are deferred
  until a richer import target exists (amendment 2026-10-06).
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

- **MeshRenderer shape:** resolved by existing 2026-09-16 approval
  (tasks.md T001): replace buffer-id fields outright with `AssetId`.
- **Test asset location:** resolved as delivered (tasks.md T004): the
  existing `assets/` directory contains CC0 `sphere.glb`, attribution in
  `assets/README.md`, and its committed UUID sidecar.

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
