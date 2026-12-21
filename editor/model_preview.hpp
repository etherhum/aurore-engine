#pragma once

// Device-free planning of a model asset preview (ADR-0022 section 2): which
// index ranges to draw, with which matrices, and the bounding sphere used to
// frame them.

#include <aurore/core/math.hpp>
#include <aurore/residency/mesh_asset.hpp>

#include <cstdint>
#include <optional>
#include <vector>

namespace aurore::editor {

// One sub-mesh range to draw with a model matrix.
struct ModelPreviewDraw {
    std::uint32_t first_index = 0; // first index of the range in the mesh's index buffer
    std::uint32_t index_count = 0; // number of indices (never 0 in a plan)
    core::Mat4 model{1.0F};        // node world matrix (identity for a node-less mesh)
};

// The plan for drawing one model.
struct ModelPreview {
    std::vector<ModelPreviewDraw> draws; // node order, then each node's sub_meshes order
    core::Vec3 center{0.0F};             // midpoint of the world-space box of all drawn ranges
    float radius = 0.0F;                 // half the box diagonal; the containing sphere
};

// Plans how to draw `mesh`. `nodes` is the model's node hierarchy
// (SceneAssets::find_nodes) or nullptr for a built-in/procedural mesh. Returns
// nullopt when nothing can be drawn or no drawn range has finite valid bounds
// to frame; a radius of 0 (a point) is allowed.
[[nodiscard]] std::optional<ModelPreview>
plan_model_preview(const assets::MeshAsset& mesh, const std::vector<assets::ModelNode>* nodes);

} // namespace aurore::editor
