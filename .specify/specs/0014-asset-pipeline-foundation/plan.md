# Plan: 0014 - Asset Pipeline Foundation (Phase 12a)

Status: APPROVED (2026-09-16); COMPLETE (2026-10-12) — human full-workflow acceptance and T011/T012 documentary convergence delivered in PR #62 with observed CI; implementation remains 260de38 / PR #61.

## As-delivered amendment (2026-10-06)

Original planning guessed a tinygltf CMake package/target and a shared
POSITION/NORMAL/UV layout. Tasks.md T002/T005 record the delivered
`find_path`/corrected-hash overlay and POSITION-only importer. T006/T007
also required procedural mesh registration with session-only minted IDs.
This authorized reconciliation records those actual boundaries without
inventing historical approval. At that reconciliation, T011 live
save/reload/cache-count evidence and T012 closure remained pending;
merge `260de38` (#61) was not that evidence.

## Subsequent human acceptance (2026-10-12)

The human selected "Full workflow manually verified" in the current
conversation: import → render → save → reload showed the same mesh,
clean Vulkan validation, and only one upload on repeated loading.
Tasks.md T011 records the exact selected option and its description.
This human attestation, not a new agent run or component-serializer test,
satisfies current live-workflow/cache acceptance. Missing historical
captures are expressly waived for historical pre-M15 acceptance only;
future validation requirements and this plan's scope are unchanged.
No runtime revision, preset, machine/driver, saved scene/sidecar identity,
raw log, or new capture was supplied. `e58d7e2` is the repository revision
reviewed, not an asserted human-run revision. Existing historical
rendering/test evidence remains distinct and unchanged.

T012's source/ledger review confirms POSITION-only first-primitive import,
sidecar-backed file IDs, session-only procedural IDs/cache, and serialization
of `mesh`/`first_index` without material persistence or automatic asset
loading. T011/T012 are complete with observed documentary delivery/CI;
no M15 task is authorized or started by this receipt.


## Decisions confirmed (approved 2026-09-16, see spec.md/tasks.md T001)

1. `tinygltf` via vcpkg for glTF 2.0 parsing (research.md Question 3).
2. UUID + JSON sidecar (`<source>.meta.json`) for asset identity
   (research.md Question 1).
3. `ecs::MeshRenderer` gains an `assets::AssetId mesh` field, replacing
   its existing opaque buffer-id fields outright (spec.md's "Open
   questions" recommendation) - a new `engine/ecs` -> `engine/assets`
   dependency, the same kind M6 already established for `::material`.

## Dependency addition

`vcpkg.json`:

```json
"tinygltf"
```

No port features needed - `tinygltf`'s own `vcpkg.json` already
pulls in `nlohmann-json`/`stb`, both already present.

## New module: `engine/assets`

Mirrors `engine/scene`'s existing structure/CMake pattern exactly:

```
engine/assets/
  CMakeLists.txt
  include/aurore/assets/
    asset_id.hpp          - AssetId (128-bit UUID) type
    mesh_asset.hpp         - MeshAsset{vertex_buffer, index_buffer, index_count}
    asset_manager.hpp      - AssetManager: UUID -> MeshAsset cache + import entry point
    asset_metadata.hpp     - sidecar read/write (AssetMetadata{id, content_hash, importer_name, importer_version})
  src/
    asset_id.cpp           - UUID generation (random v4) + to_json/from_json
    asset_metadata.cpp     - sidecar JSON read/write + content-hash computation
    gltf_mesh_importer.cpp - tinygltf-backed import: file -> MeshAsset
    asset_manager.cpp      - AssetManager::load_mesh(path, Device&) -> AssetId
                             (mints/reads sidecar, imports if not cached,
                             returns the UUID; a second call with the
                             same path/UUID returns the cached MeshAsset
                             without re-importing/re-uploading - R3)
```

`CMakeLists.txt` mirrors `engine/scene`'s:

```cmake
find_package(nlohmann_json CONFIG REQUIRED)
find_path(TINYGLTF_INCLUDE_DIR NAMES tiny_gltf.h)
if(NOT TINYGLTF_INCLUDE_DIR)
    message(FATAL_ERROR "tinygltf headers not found")
endif()

add_library(aurore_assets STATIC
    src/asset_id.cpp
    src/asset_metadata.cpp
    src/gltf_mesh_importer.cpp
    src/asset_manager.cpp
)
target_include_directories(aurore_assets
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${TINYGLTF_INCLUDE_DIR}
)
target_link_libraries(aurore_assets
    PUBLIC
        aurore_core
        aurore_rhi        # create_buffer() for GPU upload - existing public API
        nlohmann_json::nlohmann_json
)
target_compile_features(aurore_assets PUBLIC cxx_std_23)
target_link_libraries(aurore_assets PRIVATE aurore_compiler_options)
```

Tinygltf's raw headers are a private include path, not a link target.
`gltf_mesh_importer.cpp` provides its implementation with
`TINYGLTF_NO_STB_IMAGE` / `TINYGLTF_NO_STB_IMAGE_WRITE` to avoid duplicating
the existing stb implementation. `vcpkg-overlays/tinygltf/` corrects the
pinned archive SHA512 and is wired by `vcpkg-configuration.json`; revisit
the overlay once upstream registry metadata is fixed (tasks.md T002).
No tinygltf type appears in public asset headers.

The importer reads only POSITION plus indices: float3 / 12-byte vertex
stride and uint32 indices, matching editor/scene_demo's delivered layout.
NORMAL/TEXCOORD_0 are not extracted; richer targets remain deferred
(spec.md R2 amendment, 2026-10-06).

## Data layout

```cpp
// aurore/assets/asset_id.hpp
namespace aurore::assets {
struct AssetId {
    std::array<std::uint8_t, 16> bytes{};
    friend bool operator==(const AssetId&, const AssetId&) = default;
    static AssetId generate();          // random UUIDv4 (mirrors ecs::Entity's
                                         // "strongly-typed handle" precedent,
                                         // not a bare integer/string)
    static AssetId null();              // all-zero sentinel, mirrors
                                         // ecs::kNullEntity's precedent
};
void to_json(nlohmann::json&, const AssetId&);   // hex string, e.g.
void from_json(const nlohmann::json&, AssetId&); // "3fa85f64-5717-...-...-..."
}

// aurore/assets/mesh_asset.hpp
namespace aurore::assets {
struct MeshAsset {
    rhi::BufferHandle vertex_buffer;
    rhi::BufferHandle index_buffer;
    std::uint32_t index_count = 0;
};
}

// aurore/assets/asset_metadata.hpp
namespace aurore::assets {
struct AssetMetadata {
    AssetId id;
    std::string content_hash;      // e.g. FNV-1a64 hex, mirrors research.md's
                                    // surveyed engines' own hash-format precedent
    std::string importer_name;     // "gltf_mesh_importer"
    int importer_version = 1;
};
// Reads <path>.meta.json if present (returns it); otherwise mints a new
// AssetId, computes content_hash, writes a fresh sidecar, and returns
// new metadata - the UUID-minting path for file-backed import only.
AssetMetadata load_or_create_sidecar(const std::filesystem::path& source_path,
                                    const std::string& importer_name,
                                    int importer_version);
}

// aurore/assets/asset_manager.hpp
namespace aurore::assets {
class AssetManager {
public:
    explicit AssetManager(rhi::Device& device);
    // Mints/reads the sidecar, imports via gltf_mesh_importer if this
    // AssetId isn't already cached, uploads via device_.create_buffer(),
    // returns the AssetId (spec.md R1/R2/R3).
    AssetId load_mesh(const std::filesystem::path& gltf_path);
    // Adopts a procedural mesh under a fresh, session-only UUID; no sidecar.
    AssetId register_procedural_mesh(MeshAsset asset);
    // Looks up an already-loaded mesh by id - used by the render-sync
    // step (mirrors M10 T009's existing MeshRenderer-buffer-id-resolution
    // pattern) to get actual rhi::BufferHandles to bind/draw. Returns
    // nullptr if the id is unknown (e.g. a Scene::load() reference to an
    // asset not loaded this session or a procedural ID from a previous
    // session). Callers skip drawing; find() does not log per occurrence.
    // The sidecar path is NOT the only UUID-minting site (amended 2026-10-06).
    const MeshAsset* find(AssetId id) const;
private:
    rhi::Device& device_;
    std::unordered_map<AssetId, MeshAsset> cache_; // R3
};
}
```

## `ecs::MeshRenderer` change

```cpp
// Before (M10):
struct MeshRenderer {
    std::uint64_t vertex_buffer_id = 0;
    std::uint64_t index_buffer_id = 0;
    std::uint32_t index_count = 0;
    std::uint32_t first_index = 0;
    materials::MaterialInstance* material = nullptr;
};

// After (this milestone):
struct MeshRenderer {
    assets::AssetId mesh;                          // replaces the three
                                                     // buffer-id fields
    std::uint32_t first_index = 0;                  // kept - a sub-range
                                                     // into the mesh's own
                                                     // index buffer remains
                                                     // meaningful
    materials::MaterialInstance* material = nullptr; // unchanged
};
```

A render-sync step (every sample/the editor's own per-frame loop,
mirroring M10 T009's existing pattern exactly) resolves `mesh` to actual
`rhi::BufferHandle`s via `AssetManager::find()` immediately before
binding/drawing - `engine/ecs` itself still has zero dependency on
`engine/rhi` (only on the new `engine/assets`, which itself already
depends on `engine/rhi` - `engine/ecs` never includes an RHI header
directly, matching R6's "no RHI header in ecs" rule in spirit even
though the transitive dependency chain now reaches RHI through
`engine/assets`).

`engine/scene/component_serialization.cpp` gains a `MeshRenderer`
entry (mirrors `Transform`'s existing entry exactly): `to_json`/
`from_json` serialize `mesh`'s `AssetId` (as a hex string) and
`first_index`; `material` is never serialized (spec.md's explicit
non-goal - materials have no asset-file representation yet) - a
loaded `MeshRenderer` always gets `material = nullptr` until the
loading code (sample/editor) explicitly assigns one, mirroring
`Scene::load()`'s existing documented pattern of re-attaching
non-serializable data after load (M11's `attach_default_renderables`
precedent in `editor/main.cpp`/`samples/scene_demo`).

## Test asset

The existing top-level `assets/` directory contains `sphere.glb`
(Khronos `MetalRoughSpheresNoTextures.glb`, CC0), its committed
`.meta.json` sidecar, and attribution in `assets/README.md` (T004).
The earlier plan to create a new directory was corrected during delivery.

## Testing strategy

Per spec.md R7, mirroring this project's established GPU-vs-CPU testing
split (M8-M13's identical framing): `AssetId` generation/equality/JSON
round-trip, `AssetMetadata` sidecar JSON round-trip, and content-hash
computation are all pure, CPU-only, and unit-tested. The glTF-parsing-
to-GPU-upload path (`gltf_mesh_importer.cpp`, `AssetManager::load_mesh`)
requires a real `rhi::Device` and is verified via real-hardware manual
verification instead (R6), matching M8-M13's precedent for any
GPU-touching code.

## Risks / open watch-items during implementation

- **Resolved tinygltf integration:** no exported CMake package/target;
  `find_path(TINYGLTF_INCLUDE_DIR NAMES tiny_gltf.h)` plus private include
  path and the corrected-SHA512 overlay are the delivered solution
  (tasks.md T002; amendment 2026-10-06).
- **glTF coordinate/winding conventions**: glTF uses a right-handed,
  Y-up coordinate system with counter-clockwise front-facing winding -
  matches this project's existing `core::Mat4`/`glm` conventions
  (confirmed already right-handed, ADR/M3 precedent), but must be
  verified carefully against actual rendered output during T004/T005,
  not just assumed correct from the spec text.
- **Content-hash algorithm choice**: FNV-1a64 (matches several surveyed
  engines' own documented choice, simple, no new dependency - a
  `constexpr`-friendly hash, not a cryptographic one - collision
  resistance is not a security requirement here, only staleness
  detection).
- **License clarity for the committed test asset**: whatever `.glb` is
  committed to `assets/` must have an unambiguous, permissive license
  (CC0 strongly preferred) recorded in a comment/README next to it -
  verified during T004, not assumed.

## Convergence check (mirrors M12/M13's R6/R7 precedent)

No changes to `engine/rhi`'s abstract interface, `engine/render_graph`,
or `engine/materials`'s public APIs this milestone - the only public-
API changes are the new `engine/assets` module itself and
`ecs::MeshRenderer`'s field shape (both explicitly human-approved per
spec.md). Verified via `git diff --stat` against those three modules'
public headers at convergence time, mirroring M12 R7/M13 R6's identical
convergence-check pattern.
