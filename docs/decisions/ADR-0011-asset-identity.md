# ADR-0011: Sidecar asset identity and mesh-reference boundary

Status: ACCEPTED (original decision: 2026-09-16); full live/cache workflow human-confirmed 2026-10-12
Recorded: 2026-10-06 — retrospective indexing authorized by the current
architectural-audit maintenance request; no reapproval, identity change,
or claim that M14's outstanding live workflow was verified.
Approval evidence: [0014 spec](../../.specify/specs/0014-asset-pipeline-foundation/spec.md#architecture-decisions-requiring-human-approval)
and [0014 tasks T001](../../.specify/specs/0014-asset-pipeline-foundation/tasks.md),
recording human approval of all three decisions on 2026-09-16.
Acceptance receipt: 2026-10-12 — human attestation in 0014:T011; no identity,
format or ownership change, no new agent GPU observation.

## Context and problem

Scene persistence needs mesh references that survive process launches,
not transient GPU buffer IDs. Choose the first imported-mesh identity
format, importer dependency, and the existing `MeshRenderer` boundary change.

## Decision

- Imported meshes use a random-v4, 128-bit `assets::AssetId` recorded
  beside the source as `<source>.meta.json`. The JSON sidecar contains
  identity, content hash, and importer name/version. Source plus sidecar
  must move together to preserve identity; deleting the sidecar causes
  reimport to mint a new UUID, not recover the original.
- UUID is identity; content hash is informational staleness data, not a
  content-addressed key or automatic reimport/hot-reload trigger. The
  sidecar is persistent reference data, **not disposable build output**.
  Restore the original sidecar for referenced assets; see
  [asset handling instructions](../../assets/README.md).
- `tinygltf` is the approved importer dependency. Current support is
  static geometry from the first mesh's first primitive in `.gltf` /
  `.glb`, not all nodes/meshes/materials in a complete glTF scene.
  [0014 tasks T005](../../.specify/specs/0014-asset-pipeline-foundation/tasks.md)
  records the actual position-only vertex representation used by the
  editor/scene-demo integration; this ADR does not invent a universal
  position/normal/UV layout across existing samples.
- `AssetManager` holds an in-memory `AssetId -> MeshAsset` cache and
  resolves loaded mesh IDs to GPU buffers. It is not a persistent
  UUID-to-source resolver, dependency graph, or cook/streaming pipeline.
  The map owns CPU cache entries/handles, not an automatic GPU unload policy.
  GPU allocations remain Device/backend-owned; imported buffers live until
  Device teardown in the current implementation. Procedural callers explicitly
  destroy their buffers. See [resource ownership](ADR-0003-renderer-rhi-abstraction.md#resource-ownership-and-teardown)
  for observer lifetimes and teardown ordering; no unload/eviction API is added.
- `ecs::MeshRenderer` replaces raw buffer-ID fields with `AssetId mesh`
  and `first_index`, retaining a non-owning material pointer. The
  approved ECS -> assets dependency is implemented; the ECS storage
  contract still owns no GPU objects and has no direct RHI dependency.
- Scene serialization records mesh UUID and `first_index`, not the
  material observer. Loading code explicitly loads source assets and
  assigns materials; unknown IDs are skipped by render consumers.
  Procedural registrations mint session-only IDs with no source sidecar,
  so their references do not survive relaunch. See
  [KI-0010](../known-issues.md#ki-0010--mesh-reference-resolution-is-session-scoped).

As-built sources: [identity value](../../engine/assets/include/aurore/assets/asset_id.hpp),
[sidecar handling](../../engine/assets/src/asset_metadata.cpp),
[importer](../../engine/assets/src/gltf_mesh_importer.cpp),
[residency contract under ADR-0045](../../engine/residency/include/aurore/residency/residency_manager.hpp),
[component](../../engine/world/include/aurore/world/components.hpp),
[serializer](../../engine/scene/src/component_serialization.cpp), and
[ECS dependencies](../../engine/ecs/CMakeLists.txt).

## Consequences and rejected alternatives

Identity survives renames/moves only when the sidecar is preserved. A
central registry with move-recovery heuristics was not adopted; lost
sidecar recovery is an accepted limitation, not silently implemented.
`fastgltf` / `cgltf` were considered but not chosen for this bounded import
slice. CPU cache ownership is distinct from Device/backend GPU allocation
ownership, and material observers retain the existing lifetime model. No memory
model, scene schema migration,
texture/material identity format, or threading change is introduced here.

## Validation boundary and reconsideration criteria

Import/render evidence exists in 0014 tasks T009. The 2026-10-06/09 audit
correctly retained missing live/cache evidence; component JSON checks were
not substitutes. On 2026-10-12 the human confirmed the full import/render/
save/reload workflow, same mesh, clean Vulkan validation and single upload
on repeated loading in **0014:T011**. Missing historical captures are
accepted, not reported performed; no runtime metadata or raw logs are
fabricated. T012 records completed documentary delivery/CI and current closure
([KI-0002](../known-issues.md#ki-0002--m14-live-save-reload-verification-human-confirmed)).

Revisit identity recovery when a real asset-moving/lost-sidecar workflow
needs it; revisit persistent UUID resolution/procedural geometry when
cross-launch scenes require them. Multiple primitives, materials/textures,
cook, dependency graphs, and asset hot reload remain product features to
schedule through [ROADMAP](../../ROADMAP.md) / [FEATURES](../../FEATURES.md),
not newly approved implementation or blanket technical debt.

## Amendment (2026-10-15): bounds metadata on `MeshAsset`

Accepted by [ADR-0018](ADR-0018-editor-authoring-essentials.md) (0019:T000 human receipt). `assets::MeshAsset` gains a small retained local AABB (`MeshBounds`: min, max, valid flag) computed by the glTF importer from vertex positions and supplied by procedural registration callers (callers that supply none keep `valid=false`). It is metadata for framing only: no CPU vertex/triangle retention, no new asset identity, sidecar or serialization field. `AssetId`, cache ownership and the GPU-only buffer contract are unchanged.

## Amendment (2026-10-15): project folder, derived catalog, model import and split vertex streams

Accepted by [ADR-0019](ADR-0019-project-assets-static-import.md) (0020:T000 human receipt); this narrows the earlier "`AssetManager` is not a persistent UUID-to-source resolver" and "first mesh's first primitive" clauses only as follows. A **project** is a folder with `aurore.project.json` and an `Assets/` tree; an `assets::AssetCatalog` rebuilt from the `*.meta.json` sidecars under `Assets/` (derived in memory, no new persistent file) resolves an `AssetId` to a project-relative source path through `AssetManager::resolve`; sidecars remain persistent reference data and a lost sidecar is still not recoverable (now diagnosed). The editor cube gets a fixed built-in id via `register_builtin_mesh`; procedural session-only ids remain for samples/tests. An imported glTF is one asset: one `MeshAsset` with a sub-mesh table, an optional second GPU buffer of normals/UVs (the position stream is unchanged) and a retained CPU node list used to instantiate an entity hierarchy. Unsupported input is refused with `ImportError` and no partial import: skins, animations, morph targets, sparse accessors, non-triangle topologies and `extensionsRequired` entries; materials and textures are ignored (M20) with an info log, and cameras/lights only warn. `AssetId` generation, the sidecar format, GPU lifetime (no unload) and `MeshBounds` are unchanged. Implemented by 0020:T001-T003a; as built so far: T001 (project/catalog/resolution) and T002 (importer, sub-meshes, attribute stream, node list, diagnostics - see the ADR-0019 as-built notes); the dialogs, editor wiring and placement follow in T002a-T003a.

## Amendment (2026-11-03): optional sidecar `kind` and texture/material asset kinds

Accepted by [ADR-0021](ADR-0021-textured-pbr-material-assets.md) section 1 (0022:T000 human receipt). The sidecar gains one **optional** key `"kind"` (`"mesh"`, `"texture"`, `"material"`); an absent key means `"mesh"`, so every existing sidecar stays valid and byte-identical, the writer omits the key for meshes, and an unknown value is a catalog diagnostic. A texture asset is a PNG/JPEG file with a sidecar; a material asset is a `*.material.json` file with a sidecar; `AssetCatalog` entries carry the kind and `AssetManager` resolves by kind (a mismatch is a specific failure, never a mesh import). The id, hash and importer fields, the "lost sidecar is not recoverable" rule and the GPU-only buffer contract are unchanged.
