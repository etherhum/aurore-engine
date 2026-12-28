#include "scene_draws.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>

#include "demo_color.hpp"

namespace aurore::editor {

std::uint32_t instance_flags(ViewMode mode) noexcept {
    return mode == ViewMode::Unlit ? scene_renderer::kInstanceFlagUnlit : 0U;
}

bool shadows_for_view(ViewMode mode, bool sun_casts_shadows) noexcept {
    return mode == ViewMode::Lit && sun_casts_shadows;
}

std::span<const scene_renderer::SpotShadowRequest>
spot_shadows_for_view(ViewMode mode,
                      std::span<const scene_renderer::SpotShadowRequest> spots) noexcept {
    return mode == ViewMode::Lit ? spots : std::span<const scene_renderer::SpotShadowRequest>{};
}

bool background_for_view(ViewMode mode, bool scene_shows_background) noexcept {
    return mode == ViewMode::Lit && scene_shows_background;
}

scene_renderer::DrawBounds draw_bounds(const assets::MeshBounds& bounds) noexcept {
    return {.min = bounds.min, .max = bounds.max, .valid = bounds.valid};
}

void collect_scene_draws(ecs::Registry& registry, const editor::SceneAssets& assets, ViewMode mode,
                         const DrawMaterial& default_material, const DrawMaterial& error_material,
                         std::vector<scene_renderer::Draw>& out, const DisplayWorld* display) {
    out.clear();
    const std::uint32_t flags = instance_flags(mode);
    for (auto [entity, transform, mesh_renderer, color] :
         ecs::View<world::Transform, world::MeshRenderer, DemoColor>(registry)) {
        static_cast<void>(transform);
        if (!registry.has<world::WorldTransform>(entity)) {
            continue;
        }
        // A mesh id not loaded this session is a documented gap, not a crash: nothing is drawn.
        const assets::MeshAsset* mesh = assets.find(mesh_renderer.mesh);
        if (mesh == nullptr) {
            continue;
        }
        // An imported model draws the sub-mesh whose range starts at first_index; a reference
        // that selects none draws nothing (ADR-0019), never a different range.
        const std::optional<assets::SubMesh> sub_mesh =
            assets::find_sub_mesh(*mesh, mesh_renderer.first_index);
        if (!sub_mesh) {
            continue;
        }

        scene_renderer::Draw draw;
        draw.position_buffer = mesh->vertex_buffer;
        draw.attribute_buffer = mesh->attribute_buffer;
        draw.index_buffer = mesh->index_buffer;
        draw.first_index = sub_mesh->first_index;
        draw.index_count = sub_mesh->index_count;
        draw.bounds = draw_bounds(sub_mesh->bounds);
        const core::Mat4* display_matrix = display != nullptr ? display->find(entity) : nullptr;
        draw.model = display_matrix != nullptr ? *display_matrix
                                               : registry.get<world::WorldTransform>(entity).matrix;
        draw.color = {color.r, color.g, color.b, 1.0F};
        draw.entity_index = entity.index;
        draw.entity_generation = entity.generation;
        draw.flags = flags;
        draw.material_index = default_material.material_index;
        draw.bindless_texture_index = default_material.bindless_texture_index;

        // ADR-0021 section 6: an entity without a MaterialRef draws exactly as before (DemoColor
        // times the default material); a resolved reference lets the material own the colour
        // (instance colour white); an unresolved one draws the error material so the geometry
        // stays visible and pickable. A null id references nothing. Never logs: the scene load
        // reported each unresolved id once.
        if (registry.has<world::MaterialRef>(entity)) {
            const core::AssetId material_id = registry.get<world::MaterialRef>(entity).material;
            if (!material_id.is_null()) {
                draw.color = {1.0F, 1.0F, 1.0F, 1.0F};
                if (const residency::ResidentMaterial* resident =
                        assets.find_material(material_id)) {
                    draw.material_index = resident->instance.material_index();
                    // The material's render state (ADR-0037 section 2, 0038:T001).
                    draw.alpha_masked = resident->asset.alpha_mode == assets::AlphaMode::Mask;
                    draw.double_sided = resident->asset.double_sided;
                } else {
                    draw.material_index = error_material.material_index;
                    draw.bindless_texture_index = error_material.bindless_texture_index;
                }
            }
        }
        out.push_back(draw);
    }
}

const PosedModel* pose_of(const ecs::Registry& registry, std::span<const PosedModel> models,
                          ecs::Entity entity) {
    if (models.empty() || !registry.valid(entity) || !registry.has<world::MeshRenderer>(entity)) {
        return nullptr;
    }
    const core::AssetId mesh = registry.get<world::MeshRenderer>(entity).mesh;
    const ecs::Entity parent = registry.has<world::Parent>(entity)
                                   ? registry.get<world::Parent>(entity).parent
                                   : ecs::kNullEntity;
    const auto found = std::ranges::find_if(models, [&](const PosedModel& model) {
        return model.mesh == mesh && (model.entity == entity || model.entity == parent);
    });
    return found != models.end() ? &*found : nullptr;
}

void pose_scene_draws(const ecs::Registry& registry, const editor::SceneAssets& assets,
                      std::span<const PosedModel> models, std::vector<scene_renderer::Draw>& draws,
                      std::vector<scene_renderer::SkinnedMesh>& skinned) {
    skinned.clear();
    for (const PosedModel& model : models) {
        const assets::MeshAsset* mesh = assets.find(model.mesh);
        if (mesh == nullptr || !mesh->skin_buffer.valid()) {
            continue;
        }
        const auto index = static_cast<std::uint32_t>(skinned.size());
        skinned.push_back({.key = (std::uint64_t{model.entity.generation} << 32U) |
                                  std::uint64_t{model.entity.index},
                           .position_buffer = mesh->vertex_buffer,
                           .attribute_buffer = mesh->attribute_buffer,
                           .weight_buffer = mesh->skin_buffer,
                           .vertex_count = mesh->vertex_count,
                           .joints = model.joints});
        for (scene_renderer::Draw& draw : draws) {
            const ecs::Entity entity{.index = draw.entity_index,
                                     .generation = draw.entity_generation};
            if (pose_of(registry, models, entity) == &model) {
                draw.skinned = index;
                draw.bounds = {.min = model.bounds.min,
                               .max = model.bounds.max,
                               .valid = !model.bounds.empty()};
            }
        }
    }
}

} // namespace aurore::editor
