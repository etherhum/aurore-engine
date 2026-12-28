#pragma once

#include <aurore/core/asset_id.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/residency/mesh_asset.hpp>
#include <aurore/scene_io/scene.hpp>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "entity_ops.hpp"
#include "scene_assets.hpp"

namespace aurore::editor {

class EditHistory;
class SelectionState;

// The editor side of File > Import Mesh... (spec 0020 T003a, ADR-0019 section 5). ImGui-free so
// the whole import runs under CPU tests with a fake Device; nothing here keeps a Scene, Registry,
// component or asset observer after it returns.

// The entity subtree an imported model becomes (ADR-0019 section 3), as a snapshot that
// EditHistory::insert_subtree instantiates:
//  - one entity per model node, named through ecs::normalize_name (unnamed when the node has no
//    usable name), with the node's local TRS as its Transform;
//  - a node with one primitive carries the MeshRenderer {id, that sub-mesh's first_index}; a node
//    with several primitives gets one child "Primitive <k>" per primitive (children of the node
//    come after them), each with its own MeshRenderer;
//  - every entity with a MeshRenderer gets the default DemoColor (without it the viewport does
//    not draw it);
//  - a single root node is the subtree root (named from `file_stem` when it has no name); several
//    root nodes get one extra identity-transform root named `file_stem`.
// Returns an empty snapshot for a model without nodes. Throws std::out_of_range when a node names
// a sub-mesh the mesh does not have (a broken importer invariant, caught before any entity exists).
[[nodiscard]] EntitySnapshot build_model_snapshot(const assets::MeshAsset& mesh,
                                                  const std::vector<assets::ModelNode>& nodes,
                                                  core::AssetId id, std::string_view file_stem);

// The snapshot of the model `id` the manager holds (its mesh and node tree), named from
// `file_stem` like build_model_snapshot. The root of a model with clips gets an Animator without
// any chosen (ADR-0057). Shared by import_model and place_cataloged_mesh.
// Throws std::runtime_error when the model is not loaded or has no nodes to place.
[[nodiscard]] EntitySnapshot loaded_model_snapshot(const editor::SceneAssets& manager,
                                                   core::AssetId id, std::string_view file_stem);

// The outcome of one import: `message` is a single line for the status line (and was logged).
struct ImportResult {
    bool ok = false;
    std::string message;
    core::AssetId id = core::AssetId::null();
    ecs::Entity root = ecs::kNullEntity; // the placed subtree's root; kNullEntity on failure
};

// Imports the glTF file `source` into the manager's open project and places it in the scene:
//  1. the file is CPU-parsed and validated first (inspect_gltf_model); a refused file changes and
//     writes nothing;
//  2. a file already under the project's Assets/ is imported in place; any other file is copied to
//     Assets/Models/<stem>/ with the external buffers a .gltf names (relative paths inside the
//     model's folder only). An existing destination file is refused, never overwritten;
//  3. the sidecar is written (or reused: re-importing an in-project file keeps its id), the
//     catalog entry added and the GPU buffers uploaded (SceneAssets::import_project_mesh);
//  4. the model's node tree is instantiated as the last child of the current selection (a root
//     when nothing is selected) as ONE history entry, and its root is selected.
// Any failure through step 3 removes the files this call copied or created and leaves the scene,
// selection and history unchanged. Undo removes the placed subtree only; imported project files
// and the loaded asset stay (ADR-0019 section 5). Never throws.
ImportResult import_model(editor::SceneAssets& manager, scene_io::Scene& current_scene,
                          SelectionState& selection, EditHistory& history,
                          const std::filesystem::path& source);

// Places the cataloged mesh asset `id` (a browser drop, 0023:T004, ADR-0022 section 5) with the
// root entity's translation set to `position`; its rotation and scale stay the model's own (a
// multi-root model's identity group root takes the position, and a root node's own translation
// is replaced, not added). The parent is the scene root, never the selection. The asset is
// resolved first (loaded when it is not yet; it then stays resident like every scene asset), so
// an id that is not in the catalog, whose source is gone, that does not import or that is not a
// mesh places nothing; so does a non-finite position. Success is ONE history entry
// (insert_subtree) and selects the new root; every failure changes the scene, selection and
// history not at all and is logged once. The new entity has no WorldTransform until the next
// propagation. Never throws.
ImportResult place_cataloged_mesh(editor::SceneAssets& manager, scene_io::Scene& current_scene,
                                  SelectionState& selection, EditHistory& history, core::AssetId id,
                                  const core::Vec3& position);

} // namespace aurore::editor
