#include "asset_import.hpp"

#include <aurore/assets/gltf_mesh_importer.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "demo_color.hpp"
#include "edit_history.hpp"
#include "menu_bar.hpp"
#include "project_files.hpp"
#include "selection_state.hpp"

namespace aurore::editor {

namespace {

nlohmann::json transform_json(const assets::ModelNode& node) {
    nlohmann::json json;
    world::to_json(json, world::Transform{.position = node.translation,
                                          .rotation = node.rotation,
                                          .scale = node.scale});
    return json;
}

nlohmann::json mesh_renderer_json(core::AssetId id, std::uint32_t first_index) {
    nlohmann::json json;
    world::to_json(json, world::MeshRenderer{.mesh = id, .first_index = first_index});
    return json;
}

void set_name(EntitySnapshot& snapshot, std::string_view raw) {
    std::string name = ecs::normalize_name(raw);
    if (!name.empty()) {
        snapshot.components["Name"] = std::move(name);
    }
}

// The snapshot of node `index` and everything below it. `children_of` lists each node's children
// in node order.
EntitySnapshot build_node(const assets::MeshAsset& mesh,
                          const std::vector<assets::ModelNode>& nodes,
                          const std::vector<std::vector<std::size_t>>& children_of,
                          core::AssetId id, std::size_t index) {
    const assets::ModelNode& node = nodes[index];
    EntitySnapshot snapshot;
    snapshot.components["Transform"] = transform_json(node);
    set_name(snapshot, node.name);

    if (node.sub_meshes.size() == 1) {
        snapshot.components["MeshRenderer"] =
            mesh_renderer_json(id, mesh.sub_meshes.at(node.sub_meshes.front()).first_index);
        snapshot.color = kDefaultDemoColor;
    } else {
        for (std::size_t k = 0; k < node.sub_meshes.size(); ++k) {
            EntitySnapshot primitive;
            primitive.components["Transform"] = transform_json(assets::ModelNode{});
            set_name(primitive, "Primitive " + std::to_string(k));
            primitive.components["MeshRenderer"] =
                mesh_renderer_json(id, mesh.sub_meshes.at(node.sub_meshes[k]).first_index);
            primitive.color = kDefaultDemoColor;
            snapshot.children.push_back(std::move(primitive));
        }
    }
    for (const std::size_t child : children_of[index]) {
        snapshot.children.push_back(build_node(mesh, nodes, children_of, id, child));
    }
    return snapshot;
}

std::size_t count_entities(const EntitySnapshot& snapshot) {
    std::size_t count = 1;
    for (const EntitySnapshot& child : snapshot.children) {
        count += count_entities(child);
    }
    return count;
}

// A buffer path from a .gltf that may be copied: relative, inside the model's own folder.
bool copyable_relative(const std::filesystem::path& relative) {
    if (relative.empty() || relative.is_absolute() || relative.has_root_name() ||
        relative.has_root_directory()) {
        return false;
    }
    const std::filesystem::path normal = relative.lexically_normal();
    return !normal.empty() && *normal.begin() != ".." && *normal.begin() != ".";
}

// Copies the model and its external buffers to <assets>/Models/<stem>/ and returns the copied
// model file. Refuses (throws) before writing anything when a destination file already exists.
std::filesystem::path copy_model(const std::filesystem::path& source,
                                 const std::vector<std::filesystem::path>& external_files,
                                 const std::filesystem::path& assets_dir, CopyLedger& ledger) {
    const std::filesystem::path stem = source.stem();
    if (stem.empty()) {
        throw std::runtime_error("the file name has no stem to name a project folder after");
    }
    const std::filesystem::path destination = assets_dir / "Models" / stem;

    std::vector<std::pair<std::filesystem::path, std::filesystem::path>> files; // from, to
    files.emplace_back(source, destination / source.filename());
    for (const std::filesystem::path& relative : external_files) {
        if (!copyable_relative(relative)) {
            throw std::runtime_error(
                "the buffer '" + core::to_utf8(relative) +
                "' lies outside the model's folder and cannot be copied; place the model and "
                "its buffers together or import it from inside the project");
        }
        files.emplace_back(source.parent_path() / relative,
                           destination / relative.lexically_normal());
    }
    std::error_code ec;
    for (const auto& file : files) {
        if (std::filesystem::exists(file.second, ec)) {
            throw std::runtime_error(core::to_utf8(file.second) +
                                     " already exists; nothing was overwritten or imported");
        }
    }
    for (const auto& file : files) {
        ledger.make_directories(file.second.parent_path());
        ledger.copy_file(file.first, file.second);
    }
    return files.front().second;
}

} // namespace

EntitySnapshot build_model_snapshot(const assets::MeshAsset& mesh,
                                    const std::vector<assets::ModelNode>& nodes, core::AssetId id,
                                    std::string_view file_stem) {
    std::vector<std::vector<std::size_t>> children_of(nodes.size());
    std::vector<std::size_t> roots;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const std::int32_t parent = nodes[i].parent;
        if (parent < 0) {
            roots.push_back(i);
        } else {
            children_of.at(static_cast<std::size_t>(parent)).push_back(i);
        }
    }
    if (roots.empty()) {
        return {};
    }
    if (roots.size() == 1) {
        EntitySnapshot root = build_node(mesh, nodes, children_of, id, roots.front());
        if (!root.components.contains("Name")) {
            set_name(root, file_stem);
        }
        return root;
    }
    EntitySnapshot group;
    group.components["Transform"] = transform_json(assets::ModelNode{});
    set_name(group, file_stem);
    for (const std::size_t root : roots) {
        group.children.push_back(build_node(mesh, nodes, children_of, id, root));
    }
    return group;
}

EntitySnapshot loaded_model_snapshot(const editor::SceneAssets& manager, core::AssetId id,
                                     std::string_view file_stem) {
    const assets::MeshAsset* mesh = manager.find(id);
    const std::vector<assets::ModelNode>* nodes = manager.find_nodes(id);
    if (mesh == nullptr || nodes == nullptr) {
        throw std::runtime_error("the model is not available (it has no node hierarchy)");
    }
    EntitySnapshot snapshot = build_model_snapshot(*mesh, *nodes, id, file_stem);
    if (snapshot.components.empty()) {
        throw std::runtime_error("the model has no nodes to place");
    }
    if (const SceneAssets::Animation animation = manager.find_animation(id);
        animation.clips != nullptr && !animation.clips->empty()) {
        world::to_json(snapshot.components["Animator"], world::Animator{});
    }
    return snapshot;
}

ImportResult import_model(editor::SceneAssets& manager, scene_io::Scene& current_scene,
                          SelectionState& selection, EditHistory& history,
                          const std::filesystem::path& source) {
    ImportResult result;
    CopyLedger ledger;
    const std::string file_text = core::to_utf8(source.filename());
    try {
        const std::optional<assets::Project>& project = manager.database.project();
        if (!project.has_value()) {
            throw std::runtime_error("no project is open");
        }
        // Step 1: every refusal happens here, before a file is written or a buffer created.
        const std::vector<std::filesystem::path> external_files =
            assets::inspect_gltf_model(source);

        // Step 2: in place, or copied into the project.
        std::filesystem::path model_file = source;
        if (!is_inside(project->assets_dir(), source)) {
            model_file = copy_model(source, external_files, project->assets_dir(), ledger);
        }

        // Step 3: sidecar, catalog entry and GPU buffers.
        const assets::ProjectImport imported = manager.import_project_mesh(model_file);

        // Everything that can still fail short of the placement itself is done before the copy is
        // released, so a failure here still removes the files this call created.
        const EntitySnapshot snapshot =
            loaded_model_snapshot(manager, imported.id, core::to_utf8(model_file.stem()));
        const assets::MeshAsset* mesh = manager.find(imported.id);
        std::string message = "Imported " + file_text + ": " +
                              std::to_string(count_entities(snapshot)) + " entities, " +
                              std::to_string(mesh->sub_meshes.size()) + " mesh primitive(s)";
        if (!imported.warnings.empty()) {
            message +=
                ", " + std::to_string(imported.warnings.size()) + " warning(s) (see the log)";
        }

        // From here the files belong to the asset, which is loaded and cataloged.
        ledger.release();

        // Step 4: the entity subtree, one history entry.
        const ecs::Entity parent = selection.selected(current_scene.registry());
        result.root = history.insert_subtree(current_scene, selection, snapshot, parent);
        result.id = imported.id;
        result.ok = true;
        result.message = std::move(message);
    } catch (const std::exception& ex) {
        ledger.rollback();
        result.ok = false;
        result.id = core::AssetId::null();
        result.root = ecs::kNullEntity;
        result.message = "Import failed: " + std::string(ex.what());
    }

    if (result.ok) {
        AURORE_LOG_INFO("Editor", "{}", result.message);
    } else {
        AURORE_LOG_ERROR("Editor", "{}", result.message);
    }
    return result;
}

ImportResult place_cataloged_mesh(editor::SceneAssets& manager, scene_io::Scene& current_scene,
                                  SelectionState& selection, EditHistory& history, core::AssetId id,
                                  const core::Vec3& position) {
    ImportResult result;
    std::string label = id.to_string();
    try {
        std::string stem;
        if (const assets::CatalogEntry* entry = manager.database.catalog().find(id)) {
            label = core::to_generic_utf8(entry->relative_path);
            stem = core::to_utf8(entry->relative_path.stem());
        }
        if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
            !std::isfinite(position.z)) {
            throw std::runtime_error("the drop position is not finite");
        }
        // Everything that can fail happens before the scene is touched.
        const assets::ResolveResult resolved = manager.resolve(id);
        if (!resolved.ok()) {
            throw std::runtime_error(std::string(assets::to_string(resolved.status)) + ": " +
                                     resolved.detail);
        }
        EntitySnapshot snapshot = loaded_model_snapshot(manager, id, stem);
        world::Transform transform = snapshot.components.at("Transform").get<world::Transform>();
        transform.position = position;
        world::to_json(snapshot.components["Transform"], transform);

        result.root = history.insert_subtree(current_scene, selection, snapshot, ecs::kNullEntity);
        result.id = id;
        result.ok = true;
        result.message = std::format("Placed {} at ({:.2f}, {:.2f}, {:.2f})", label, position.x,
                                     position.y, position.z);
    } catch (const std::exception& ex) {
        result.ok = false;
        result.id = core::AssetId::null();
        result.root = ecs::kNullEntity;
        result.message = "Not placed: " + label + ": " + ex.what();
    }

    if (result.ok) {
        AURORE_LOG_INFO("Editor", "{}", result.message);
    } else {
        AURORE_LOG_ERROR("Editor", "{}", result.message);
    }
    return result;
}

} // namespace aurore::editor
