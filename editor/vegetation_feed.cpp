#include "vegetation_feed.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/scene/terrain.hpp>
#include <aurore/scene/vegetation.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>

namespace aurore::editor {

namespace {

[[nodiscard]] core::Mat4 part_matrix(const ecs::PlantPart& part) {
    return glm::translate(core::Mat4{1.0F}, part.position) * glm::mat4_cast(part.rotation) *
           glm::scale(core::Mat4{1.0F}, part.scale);
}

// The largest distance from the origin of the part's box corners.
[[nodiscard]] float part_radius(const assets::MeshBounds& bounds, const core::Mat4& transform) {
    if (!bounds.valid) {
        return 1.0F;
    }
    float radius = 0.0F;
    for (int corner = 0; corner < 8; ++corner) {
        const core::Vec3 local{(corner & 1) != 0 ? bounds.max.x : bounds.min.x,
                               (corner & 2) != 0 ? bounds.max.y : bounds.min.y,
                               (corner & 4) != 0 ? bounds.max.z : bounds.min.z};
        radius = std::max(radius, glm::length(core::Vec3{transform * glm::vec4{local, 1.0F}}));
    }
    return radius;
}

[[nodiscard]] bool same_draw(const scene_renderer::VegetationDrawInput& a,
                             const scene_renderer::VegetationDrawInput& b) noexcept {
    return a.position_buffer == b.position_buffer && a.attribute_buffer == b.attribute_buffer &&
           a.index_buffer == b.index_buffer && a.first_index == b.first_index &&
           a.index_count == b.index_count && a.part_transform == b.part_transform &&
           a.material_index == b.material_index &&
           a.bindless_texture_index == b.bindless_texture_index &&
           a.alpha_masked == b.alpha_masked && a.double_sided == b.double_sided;
}

[[nodiscard]] bool same_type(const scene_renderer::VegetationTypeInput& a,
                             const scene_renderer::VegetationTypeInput& b) noexcept {
    return a.draw_distance == b.draw_distance && a.cast_shadows == b.cast_shadows &&
           a.radius == b.radius && a.stiffness == b.stiffness && a.first_draw == b.first_draw &&
           a.draw_count == b.draw_count;
}

} // namespace

float resolve_plant_type(const ecs::PlantType& type, const assets::AssetManager& assets,
                         const DrawMaterial& default_material, const DrawMaterial& error_material,
                         std::vector<scene_renderer::VegetationDrawInput>& out) {
    const assets::MeshAsset* mesh = type.mesh.is_null() ? nullptr : assets.find(type.mesh);
    if (mesh == nullptr) {
        return 0.0F;
    }
    float radius = 0.0F;
    const auto add = [&](const assets::SubMesh& range, const core::Mat4& transform,
                         const assets::AssetId& material_id) {
        scene_renderer::VegetationDrawInput draw;
        draw.position_buffer = mesh->vertex_buffer;
        draw.attribute_buffer = mesh->attribute_buffer;
        draw.index_buffer = mesh->index_buffer;
        draw.first_index = range.first_index;
        draw.index_count = range.index_count;
        draw.part_transform = transform;
        draw.material_index = default_material.material_index;
        draw.bindless_texture_index = default_material.bindless_texture_index;
        if (!material_id.is_null()) {
            if (const assets::ResidentMaterial* resident = assets.find_material(material_id)) {
                draw.material_index = resident->instance.material_index();
                draw.alpha_masked = resident->asset.alpha_mode == assets::AlphaMode::Mask;
                draw.double_sided = resident->asset.double_sided;
            } else {
                draw.material_index = error_material.material_index;
                draw.bindless_texture_index = error_material.bindless_texture_index;
            }
        }
        if (draw.index_count == 0 || !mesh->attribute_buffer.valid()) {
            return; // the lit pass needs the attribute stream (ADR-0020 section 3)
        }
        out.push_back(draw);
        radius = std::max(radius, part_radius(range.bounds, transform));
    };
    if (type.parts.empty()) {
        if (mesh->sub_meshes.empty()) {
            add(assets::SubMesh{.first_index = 0,
                                .index_count = mesh->index_count,
                                .bounds = mesh->bounds},
                core::Mat4{1.0F}, {});
        }
        for (const assets::SubMesh& range : mesh->sub_meshes) {
            add(range, core::Mat4{1.0F}, {});
        }
        return radius;
    }
    for (const ecs::PlantPart& part : type.parts) {
        if (const std::optional<assets::SubMesh> range =
                assets::find_sub_mesh(*mesh, part.first_index)) {
            add(*range, part_matrix(part), part.material);
        }
    }
    return radius;
}

const scene_renderer::VegetationInput*
VegetationFeed::update(ecs::Registry& registry, const assets::AssetManager& assets, ViewMode mode,
                       const DrawMaterial& default_material, const DrawMaterial& error_material,
                       const scene::WindSettings& wind, const GrassFrame& grass) {
    const scene::VegetationChoice choice = scene::choose_vegetation(registry);
    if (choice.ignored != ignored_) {
        ignored_ = choice.ignored;
        if (ignored_ > 0) {
            AURORE_LOG_WARN("Editor", "{} more vegetation component(s) ignored: a scene draws one",
                            ignored_);
        }
    }
    if (!choice.found) {
        if (has_input_) {
            has_input_ = false;
            types_.clear();
            draws_.clear();
            instances_.clear();
            source_instances_.clear();
        }
        return nullptr;
    }
    const ecs::Vegetation& vegetation = registry.get<ecs::Vegetation>(choice.entity);

    next_types_.clear();
    next_draws_.clear();
    for (const ecs::PlantType& type : vegetation.plant_types) {
        const auto first = static_cast<std::uint32_t>(next_draws_.size());
        const float radius =
            resolve_plant_type(type, assets, default_material, error_material, next_draws_);
        next_types_.push_back(
            {.draw_distance = type.draw_distance,
             .cast_shadows = type.cast_shadows,
             .radius = radius,
             .stiffness = type.stiffness,
             .first_draw = first,
             .draw_count = static_cast<std::uint32_t>(next_draws_.size()) - first});
    }

    const bool same_entity = has_input_ && entity_index_ == choice.entity.index &&
                             entity_generation_ == choice.entity.generation;
    const bool same_types = std::ranges::equal(next_types_, types_, same_type);
    const bool same_draws = std::ranges::equal(next_draws_, draws_, same_draw);
    const bool same_instances = same_entity && vegetation.instances == source_instances_;
    if (!same_entity || !same_types || !same_draws || !same_instances) {
        types_.swap(next_types_);
        draws_.swap(next_draws_);
        if (!same_instances) {
            source_instances_ = vegetation.instances;
            instances_.resize(source_instances_.size());
            static_assert(sizeof(ecs::PlantInstance) == sizeof(scene_renderer::VegetationInstance));
            if (!source_instances_.empty()) {
                std::memcpy(instances_.data(), source_instances_.data(),
                            instances_.size() * sizeof(scene_renderer::VegetationInstance));
            }
        }
        ++input_.revision;
        has_input_ = true;
        entity_index_ = choice.entity.index;
        entity_generation_ = choice.entity.generation;
    }
    input_.types = types_;
    input_.draws = draws_;
    input_.instances = instances_;
    input_.entity_index = entity_index_;
    input_.entity_generation = entity_generation_;
    input_.instance_flags = instance_flags(mode);
    // The scene's wind, per frame (ADR-0037 section 5, 0038:T003a).
    input_.wind_velocity = {wind.velocity[0], wind.velocity[1], wind.velocity[2]};
    input_.wind_gustiness = wind.gustiness;
    input_.grass = update_grass(registry, vegetation.grass, grass) ? &grass_input_ : nullptr;
    return &input_;
}

bool VegetationFeed::update_grass(ecs::Registry& registry, const ecs::GrassSettings& settings,
                                  const GrassFrame& frame) {
    const std::optional<ecs::Entity> terrain_entity =
        settings.enabled ? scene::colliding_terrain(registry) : std::nullopt;
    if (!terrain_entity) {
        grass_heights_.clear();
        grass_weights_.clear();
        grass_terrain_index_ = scene_renderer::kNoEntity;
        return false;
    }
    const ecs::Terrain& terrain = registry.get<ecs::Terrain>(*terrain_entity);
    const core::Vec3 translation = registry.get<ecs::Transform>(*terrain_entity).position;
    // A new revision whenever the data the grass buffer copies, or the terrain's placement, change.
    const bool same = grass_terrain_index_ == terrain_entity->index &&
                      grass_terrain_generation_ == terrain_entity->generation &&
                      grass_input_.sample_count == terrain.sample_count &&
                      grass_input_.spacing == terrain.spacing &&
                      grass_input_.height_scale == terrain.height_scale &&
                      grass_input_.translation == translation &&
                      grass_heights_ == terrain.heights && grass_weights_ == terrain.weights;
    if (!same) {
        grass_heights_ = terrain.heights;
        grass_weights_ = terrain.weights;
        grass_terrain_index_ = terrain_entity->index;
        grass_terrain_generation_ = terrain_entity->generation;
        ++grass_input_.terrain_revision;
    }
    grass_input_.heights = grass_heights_;
    grass_input_.weights = grass_weights_;
    grass_input_.sample_count = terrain.sample_count;
    grass_input_.spacing = terrain.spacing;
    grass_input_.height_scale = terrain.height_scale;
    grass_input_.translation = translation;
    grass_input_.layer_density = settings.layer_density;
    grass_input_.height_min = settings.height_min;
    grass_input_.height_max = settings.height_max;
    grass_input_.width_min = settings.width_min;
    grass_input_.width_max = settings.width_max;
    grass_input_.color_variation = settings.color_variation;
    grass_input_.draw_distance = settings.draw_distance;
    grass_input_.material_index = frame.material.material_index;
    grass_input_.bindless_texture_index = frame.material.bindless_texture_index;
    grass_input_.pushers = frame.pushers;
    return true;
}

} // namespace aurore::editor
