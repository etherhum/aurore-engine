#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16).

#include <aurore/assets/mesh_asset.hpp>
#include <aurore/rhi/device.hpp>

#include <filesystem>

namespace aurore::assets {

// Imports a static mesh from a `.gltf`/`.glb` file (spec.md R2): reads
// the file's first mesh's first primitive's POSITION attribute and
// index buffer via `tinygltf`, uploads both to the GPU via
// `device.create_buffer()`/`upload_buffer_data()` (existing public RHI
// API, unmodified - no new engine/rhi capability needed this
// milestone), and returns the resulting MeshAsset.
//
// Deliberately narrow, matching this project's actual current vertex
// pipeline layout exactly (`samples/scene_demo`'s and the editor's
// shared `Vertex{float pos[3]}`/12-byte-stride pipeline, spec 0011/
// 0012) - NORMAL/TEXCOORD_0 are not extracted or uploaded this
// milestone, even when present in the source file, since nothing in
// this project's current shader/pipeline set consumes them for a
// position-only-vertex-input draw. A richer vertex layout (normal/UV
// for lit/textured import) is real future work, not this milestone's
// scope (spec.md's non-goals - no glTF material/texture import at
// all yet).
//
// Only the first mesh's first primitive is imported (spec.md's
// documented limitation) - a source file with multiple meshes/
// primitives (e.g. this milestone's own committed `assets/sphere.glb`,
// which contains a whole grid of spheres) silently uses only the
// first one; not an error, but logged.
//
// Throws std::runtime_error if the file cannot be parsed, or if its
// first mesh primitive lacks a POSITION attribute or an index buffer.
[[nodiscard]] MeshAsset import_gltf_mesh(const std::filesystem::path& path, rhi::Device& device);

} // namespace aurore::assets
