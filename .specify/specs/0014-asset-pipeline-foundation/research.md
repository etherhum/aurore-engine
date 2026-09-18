# Research: 0014 - Asset Pipeline Foundation (Phase 12a)

## Question 1: What does "asset identity" look like, and where does it live?

Surveyed: Unity (`.meta` sidecar + random GUID), Unreal (`FAssetRegistry` +
package-embedded GUID), Godot (UID cache + resource path), and several
from-scratch/indie engines with public architecture docs - `distill`
(amethyst, Rust), a documented "Floptle" engine, "Renegade Engine", and
"SakuraEngine" (see below for links). Despite very different
implementations, every one of these converges on the same shape:

- A **stable identifier** (128-bit UUID, minted once on first import) is
  the thing scenes/materials reference - never a raw file path (paths
  are volatile: renames/moves must not break references).
- The identifier is stored **alongside the source file**, either in a
  sidecar file (Unity's `.meta`, distill's `.meta`, Floptle's
  `.meta.ron`) or in a central registry keyed by content hash +
  heuristics to survive moves (Unreal, Lumina). Sidecar-per-file is
  simpler to implement correctly and is what most non-AAA engines do;
  a central registry with move-recovery heuristics (content-hash
  matching, ambiguity detection) is real but is the kind of complexity
  Renegade Engine's docs show taking a dedicated subsystem
  (`AssetRegistryService`) to get right.
- **Recommendation:** a JSON sidecar (`<source>.meta.json`) per
  imported asset, containing the UUID + importer settings + a content
  hash for staleness detection - mirrors this project's own established
  M11 precedent (`nlohmann-json` for scene files) rather than inventing
  a new serialization format, and avoids the central-registry
  move-recovery complexity entirely for this first milestone (a moved/
  renamed source file's sidecar moves with it, since sidecars sit next
  to the file on disk - if the sidecar is lost, re-import mints a new
  UUID, an accepted simplification, not silently wrong).

Sources: `distill` (github.com/amethyst/distill, UUID + `.meta` +
LMDB-cached daemon), a documented "Floptle" engine (asset pipeline docs,
`.meta.ron` sidecars + `AssetId(u128)`), "Renegade Engine" docs
(`AssetRegistryService`, `StableId` UUID-v4 + central registry with
move-recovery), "SakuraEngine" docs (cooker framework, GLTF/FBX import
via `cgltf`/`tinygltf`), Unreal Engine's public `FAssetRegistry`/
`FAssetManager` architecture (GUID + package import table).

## Question 2: What external mesh format should the importer read?

glTF 2.0 is the closest thing the industry has to a universally-adopted,
openly-specified (Khronos Group ratified spec), JSON+binary interchange
format for meshes/materials/scenes - multiple surveyed engines (a
documented "Floptle" engine, gkNextEngine, SakuraEngine) either support
it as their *sole* runtime-adjacent import format or as the primary/
first-tier one, explicitly citing "one well-specified load path is worth
more than four half-supported ones" (Floptle's own documented rationale
for rejecting FBX/USD as import formats). Blender, the free/open DCC
tool most likely to be used for any of this project's own future test
assets, has first-class native glTF export.

**Recommendation:** glTF 2.0 (`.gltf`/`.glb`) as this milestone's sole
supported mesh import format - not because other formats (FBX, OBJ)
are bad, but because supporting one well-specified format correctly is
better than several partially, and every reasonable equivalent-scope
peer engine's public documentation reaches the same conclusion. Only
static (non-skinned, non-animated) mesh geometry - position, normal, UV
- is in scope; skinning/animation data is Phase 14's (Animation)
concern, not this milestone's.

## Question 3: Which glTF parsing library?

Checked vcpkg for available ports:

| Port | Version | Language | Dependencies (via vcpkg) |
|---|---|---|---|
| `cgltf` | 1.15 | C99, single-file | none |
| `fastgltf` | 0.9.0 | C++17 | `simdjson` (new), `vcpkg-cmake`/`-config` (build-only) |
| `tinygltf` | 3.0.0 | C++11, header-only | `nlohmann-json`, `stb` |

`tinygltf` is the standout fit for this project specifically: both of
its dependencies (`nlohmann-json` - M11's scene-serialization
dependency; `stb` - M3's texture-loading dependency) are **already
vendored**, so adding `tinygltf` introduces **zero new transitive
dependency surface** - the best-case outcome for AGENTS.md Section 7's
"adding a major new dependency" approval gate. `fastgltf` is reportedly
faster but pulls in `simdjson`, a genuinely new dependency for a
performance benefit this milestone (small, static, editor-authored test
meshes) does not need. `cgltf`'s C99 API is serviceable but more
manual (index-based iteration, no `std::vector`/exceptions) for no
compensating benefit over `tinygltf` given this project's dependencies.

**Recommendation:** `tinygltf` via vcpkg.

## Question 4: How does mesh data reach the GPU, and where is the runtime cache?

`engine/rhi`'s existing public API (`Device::create_buffer`,
unmodified since M2) is sufficient - a mesh importer reads a `.gltf`/
`.glb` file, extracts interleaved position/normal/UV vertex data plus
an index buffer (matching the vertex layout every existing sample/
shader already expects, `textured_mesh.vert.slang` unchanged), and
uploads via the same `create_buffer` path every sample already uses.
No RHI change needed (unlike M8's compute-pipeline or M9's depth-only-
target additions) - this milestone is the first to *not* require a
human-approved RHI/render-graph addition.

An in-memory `AssetManager`-equivalent (this milestone: a simple
UUID -> `MeshAsset{vertex_buffer, index_buffer, index_count}` cache,
not the full dependency-graph/hot-reload/streaming system Phase 12b
will eventually need) avoids re-importing/re-uploading the same mesh
twice if two entities reference the same asset UUID in one session -
the minimum viable version of "asset caching," not the full system.

## Question 5: Where does `ecs::MeshRenderer` fit, given R6-style module
boundaries established by prior milestones?

M10 (ECS) explicitly established `engine/ecs` has zero dependency on
`engine/rhi` (mesh buffers referenced by opaque `std::uint64_t` id, not
`rhi::BufferHandle`) but *does* already depend on `engine/materials`
(`MeshRenderer::material` is a raw `MaterialInstance*`) - M6/M10 already
crossed this exact kind of boundary once. Introducing a new
`engine/assets` dependency into `engine/ecs::MeshRenderer` (storing an
`assets::AssetId` for the mesh, resolved to buffer ids by an asset-
aware render-sync step outside `engine/ecs`, mirroring T009's existing
buffer-id-resolution pattern from M10) is the same *kind* of boundary
decision M6 already made, not a new category of exception - but it does
change `MeshRenderer`'s public shape (a real "public API change" per
Constitution Section 7), so it is called out explicitly for human
approval below rather than silently decided.

## Question 6: Scope - how much of "Phase 12 (Asset Pipeline)" belongs
in this first milestone?

`ROADMAP.md`'s one-line Phase 12 description ("importers, UUIDs,
dependency graph, cook") bundles at least four separable concerns.
Following this project's own repeated precedent (Phase 4/4b, 8/8b,
11a/11b - each split into two independently-demonstrable milestones
rather than one giant one), this spec proposes **Phase 12a - Asset
Pipeline Foundation** (asset UUIDs + sidecar metadata, a glTF mesh
importer, `MeshRenderer` becoming serializable via asset UUID - closing
M11/M13's long-documented `MeshRenderer`-serialization gap) now, with
**Phase 12b** (a real dependency graph for multi-asset/multi-reference
tracking, a cook/offline-processing step producing an optimized binary
runtime format distinct from the source `.gltf`, texture-asset
UUID-ification, file-watching hot-reload) deferred, unscheduled, and
explicitly *not* speculative - every one of those is real, cited-by-
every-surveyed-engine work, just not needed until this milestone's
concrete "load one real mesh, not a hardcoded cube" goal is achieved
and demonstrated first.

## Sources consulted (priority order per AGENTS.md Section 6)

1. Khronos Group glTF 2.0 specification (the format itself).
2. `distill` (github.com/amethyst/distill) - official repo/README,
   UUID + `.meta` + daemon architecture.
3. vcpkg port manifests (`cgltf`, `fastgltf`, `tinygltf`) - authoritative
   for this project's actual dependency-resolution mechanism.
4. Public architecture documentation for several from-scratch/indie
   engines with asset-pipeline write-ups (a documented "Floptle" engine,
   "Renegade Engine," "SakuraEngine," "gkNextEngine," "Lumina Engine") -
   credible community/practitioner analysis, treated as illustrative
   precedent rather than authoritative spec, per AGENTS.md's source-
   priority ordering.
