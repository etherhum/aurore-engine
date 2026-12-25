#include "asset_resolution.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <algorithm>
#include <unordered_set>
#include <utility>

#include "demo_scene.hpp"

namespace aurore::editor {

namespace {

// Distinct non-null mesh ids: those of plants first, then the others, each in first-seen (View)
// order. A mesh that is both is loaded as a plant.
struct MeshIds {
    std::vector<core::AssetId> ids;
    std::size_t plants = 0; // how many of them, from the start
};

MeshIds distinct_mesh_ids(ecs::Registry& registry) {
    MeshIds found;
    std::unordered_set<core::AssetId> seen;
    // The plant types' models (0038:T003): a stored plant draws its type's mesh.
    for (const auto& [entity, vegetation] : ecs::View<world::Vegetation>(registry)) {
        static_cast<void>(entity);
        for (const world::PlantType& type : vegetation.plant_types) {
            if (!type.mesh.is_null() && seen.insert(type.mesh).second) {
                found.ids.push_back(type.mesh);
            }
        }
    }
    found.plants = found.ids.size();
    for (const auto& [entity, renderer] : ecs::View<world::MeshRenderer>(registry)) {
        static_cast<void>(entity);
        if (!renderer.mesh.is_null() && seen.insert(renderer.mesh).second) {
            found.ids.push_back(renderer.mesh);
        }
    }
    return found;
}

} // namespace

MeshResolution resolve_mesh_references(ecs::Registry& registry, editor::SceneAssets& assets) {
    MeshResolution resolution;
    const MeshIds found = distinct_mesh_ids(registry);
    resolution.distinct_ids = found.ids.size();
    for (std::size_t i = 0; i < found.ids.size(); ++i) {
        const core::AssetId id = found.ids[i];
        assets::ResolveResult result =
            i < found.plants ? assets.stream_plant(id) : assets.stream(id);
        if (result.ok()) {
            continue;
        }
        AURORE_LOG_WARN("Editor",
                        "Mesh {} is unresolved ({}: {}); entities keep the reference and are not "
                        "drawn",
                        id.to_string(), assets::to_string(result.status), result.detail);
        resolution.unresolved.push_back(
            UnresolvedMesh{.id = id, .status = result.status, .detail = std::move(result.detail)});
    }
    return resolution;
}

void simplify_plants(ecs::Registry& registry, editor::SceneAssets& assets) {
    for (const auto& [entity, vegetation] : ecs::View<world::Vegetation>(registry)) {
        static_cast<void>(entity);
        for (const world::PlantType& type : vegetation.plant_types) {
            assets.simplify(type.mesh);
        }
    }
}

std::size_t count_unresolved_meshes(ecs::Registry& registry, const editor::SceneAssets& assets) {
    // Runs every frame for the status line: only ids that are NOT loaded are remembered, so the
    // common all-resolved case allocates nothing.
    std::vector<core::AssetId> unresolved;
    for (const auto& [entity, renderer] : ecs::View<world::MeshRenderer>(registry)) {
        static_cast<void>(entity);
        if (renderer.mesh.is_null() || assets.find(renderer.mesh) != nullptr) {
            continue;
        }
        if (std::find(unresolved.begin(), unresolved.end(), renderer.mesh) == unresolved.end()) {
            unresolved.push_back(renderer.mesh);
        }
    }
    return unresolved.size();
}

MaterialResolution resolve_material_references(ecs::Registry& registry,
                                               editor::SceneAssets& assets) {
    MaterialResolution resolution;
    std::vector<core::AssetId> ids;
    std::unordered_set<core::AssetId> seen;
    for (const auto& [entity, ref] : ecs::View<world::MaterialRef>(registry)) {
        static_cast<void>(entity);
        if (!ref.material.is_null() && seen.insert(ref.material).second) {
            ids.push_back(ref.material);
        }
    }
    // The plant parts' materials (0038:T003).
    for (const auto& [entity, vegetation] : ecs::View<world::Vegetation>(registry)) {
        static_cast<void>(entity);
        for (const world::PlantType& type : vegetation.plant_types) {
            for (const world::PlantPart& part : type.parts) {
                if (!part.material.is_null() && seen.insert(part.material).second) {
                    ids.push_back(part.material);
                }
            }
        }
    }
    resolution.distinct_ids = ids.size();
    for (const core::AssetId id : ids) {
        assets::ResolveResult result = assets.stream_material(id);
        if (result.ok()) {
            continue;
        }
        AURORE_LOG_WARN("Editor",
                        "Material {} is unresolved ({}: {}); entities keep the reference and draw "
                        "the error material",
                        id.to_string(), assets::to_string(result.status), result.detail);
        resolution.unresolved.push_back(UnresolvedMaterial{
            .id = id, .status = result.status, .detail = std::move(result.detail)});
    }
    return resolution;
}

SceneResolution prepare_editor_scene(ecs::Registry& registry, editor::SceneAssets& assets) {
    SceneResolution resolution;
    resolution.meshes = resolve_mesh_references(registry, assets);
    AURORE_LOG_INFO("Editor", "Scene references {} mesh(es), {} unresolved",
                    resolution.meshes.distinct_ids, resolution.meshes.unresolved.size());
    resolution.materials = resolve_material_references(registry, assets);
    AURORE_LOG_INFO("Editor", "Scene references {} material(s), {} unresolved",
                    resolution.materials.distinct_ids, resolution.materials.unresolved.size());
    // Mesh-less entities stay mesh-less (imported groups); only DemoColor, which is never
    // serialized, is re-attached.
    attach_demo_colors(registry);
    return resolution;
}

} // namespace aurore::editor
