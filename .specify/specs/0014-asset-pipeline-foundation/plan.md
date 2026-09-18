# Plan: 0014 - Asset Pipeline Foundation (Phase 12a)

## Decisions confirmed (pending human approval, see spec.md)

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
find_package(tinygltf CONFIG REQUIRED) # exact target name confirmed during T002

add_library(aurore_assets STATIC
    src/asset_id.cpp
    src/asset_metadata.cpp
    src/gltf_mesh_importer.cpp
    src/asset_manager.cpp
)
target_include_directories(aurore_assets PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(aurore_assets
    PUBLIC
        aurore_core
        aurore_rhi        # create_buffer() for GPU upload - existing public API
        nlohmann_json::nlohmann_json
    PRIVATE
        tinygltf::tinygltf # confirm exact target name during T002
)
target_compile_features(aurore_assets PUBLIC cxx_std_23)
target_link_libraries(aurore_assets PRIVATE aurore_compiler_options)
```

`tinygltf` is a `PRIVATE` link - only `gltf_mesh_importer.cpp` includes
`tiny_gltf.h`; the public `MeshAsset`/`AssetId`/`AssetManager` headers
never expose tinygltf's own types, matching this project's existing
"vendored parser stays an implementation detail" precedent (M5's Slang
compiler, M11's `nlohmann::json` usage inside `.cpp` files only where
avoidable).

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
// the new metadata - this is the ONLY place a new AssetId is minted.
AssetMetadata load_or_create_sidecar(const std::filesystem::path& source_path);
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
    // Looks up an already-loaded mesh by id - used by the render-sync
    // step (mirrors M10 T009's existing MeshRenderer-buffer-id-resolution
    // pattern) to get actual rhi::BufferHandles to bind/draw. Returns
    // nullptr if the id isn't loaded (e.g. a Scene::load() referenced an
    // asset never explicitly load_mesh()'d this session - a documented
    // gap, not silently handled: the render-sync step skips drawing that
    // entity and logs a warning, mirrors this project's general
    // fail-loud-not-silent discipline).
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

A new top-level `assets/` directory (spec.md's "Open questions"
recommendation), containing one small `.glb` file (a CC0 primitive,
either hand-authored via Blender's native glTF export or sourced from
Khronos's own `glTF-Sample-Assets` repository - license-clear,
verified during T004) plus its committed `.meta.json` sidecar.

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

- **Confirm `tinygltf`'s exported vcpkg CMake target name** during T002
  (likely `tinygltf::tinygltf` following this project's existing
  `imgui::imgui`/`imguizmo::imguizmo` naming precedent, but not yet
  verified against the actual port).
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
