#define GLM_ENABLE_EXPERIMENTAL
#include "vegetation_authoring.hpp"

#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/procedural/vegetation_scatter.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/terrain_data.hpp>
#include <aurore/world/vegetation.hpp>

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/matrix_decompose.hpp>
#include <span>
#include <utility>

#include "edit_history.hpp"
#include "entity_name.hpp"
#include "entity_ops.hpp"
#include "terrain_sculpt.hpp"

namespace aurore::editor {

namespace {

// `value` clamped into [low, high], or `fallback` clamped when it is not finite.
float clamp_or(float value, float fallback, float low, float high) noexcept {
    return std::clamp(std::isfinite(value) ? value : fallback, low, high);
}

// A range [min, max] inside [low, high]; the min wins.
void clamp_range(float& min_value, float& max_value, float default_min, float default_max,
                 float low, float high) noexcept {
    min_value = clamp_or(min_value, default_min, low, high);
    max_value = clamp_or(max_value, default_max, min_value, high);
}

VegetationAuthoringResult refused(std::string message) {
    return VegetationAuthoringResult{.ok = false, .message = std::move(message)};
}

VegetationAuthoringResult done(std::string message) {
    return VegetationAuthoringResult{.ok = true, .message = std::move(message)};
}

bool has_vegetation(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.valid(entity) && registry.has<world::Vegetation>(entity);
}

// The entity that has a vegetation other than `except`, if any (one per scene).
std::optional<ecs::Entity> other_vegetation(ecs::Registry& registry, ecs::Entity except) {
    for (auto [entity, vegetation] : ecs::View<world::Vegetation>(registry)) {
        (void)vegetation;
        if (entity != except) {
            return entity;
        }
    }
    return std::nullopt;
}

std::string one_per_scene(ecs::Entity holder) {
    return "Refused: entity " + std::to_string(holder.index) +
           " already has the scene's vegetation (one vegetation per scene)";
}

// The local matrix of world::propagate_world_transforms (translate, rotate, scale).
core::Mat4 local_matrix(const world::Transform& transform) {
    core::Mat4 matrix{1.0F};
    matrix = glm::translate(matrix, transform.position);
    matrix *= glm::mat4_cast(transform.rotation);
    matrix = glm::scale(matrix, transform.scale);
    return matrix;
}

bool subtree_has_mesh(const ecs::Registry& registry, ecs::Entity entity, int depth) {
    constexpr int kMaxDepth = 64;
    if (depth > kMaxDepth || !registry.valid(entity)) {
        return false;
    }
    if (registry.has<world::MeshRenderer>(entity)) {
        return true;
    }
    if (registry.has<world::Children>(entity)) {
        for (const ecs::Entity child : registry.get<world::Children>(entity).children) {
            if (subtree_has_mesh(registry, child, depth + 1)) {
                return true;
            }
        }
    }
    return false;
}

// Appends the parts of `entity` and its descendants (hierarchy order) whose MeshRenderer draws
// `mesh` (the first one found sets it), `relative` being the entity's transform relative to the
// model. False once more than kMaxPlantParts parts were found.
bool collect_parts(const ecs::Registry& registry, ecs::Entity entity, const core::Mat4& relative,
                   core::AssetId& mesh, std::vector<world::PlantPart>& parts, int depth) {
    constexpr int kMaxDepth = 64;
    if (depth > kMaxDepth || !registry.valid(entity)) {
        return true;
    }
    if (registry.has<world::MeshRenderer>(entity)) {
        const world::MeshRenderer& renderer = registry.get<world::MeshRenderer>(entity);
        if (mesh.is_null()) {
            mesh = renderer.mesh;
        }
        if (renderer.mesh == mesh && !mesh.is_null()) {
            if (parts.size() >= world::kMaxPlantParts) {
                return false;
            }
            glm::vec3 scale{1.0F};
            glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
            glm::vec3 translation{0.0F};
            glm::vec3 skew{0.0F};
            glm::vec4 perspective{0.0F};
            if (!glm::decompose(relative, scale, rotation, translation, skew, perspective)) {
                scale = glm::vec3{1.0F};
                rotation = glm::quat{1.0F, 0.0F, 0.0F, 0.0F};
                translation = glm::vec3{relative[3]};
            }
            parts.push_back(
                world::PlantPart{.first_index = renderer.first_index,
                                 .material = registry.has<world::MaterialRef>(entity)
                                                 ? registry.get<world::MaterialRef>(entity).material
                                                 : core::AssetId::null(),
                                 .position = translation,
                                 .rotation = glm::normalize(rotation),
                                 .scale = scale});
        }
    }
    if (registry.has<world::Children>(entity)) {
        for (const ecs::Entity child : registry.get<world::Children>(entity).children) {
            if (!registry.valid(child) || !registry.has<world::Transform>(child)) {
                continue;
            }
            const core::Mat4 child_relative =
                relative * local_matrix(registry.get<world::Transform>(child));
            if (!collect_parts(registry, child, child_relative, mesh, parts, depth + 1)) {
                return false;
            }
        }
    }
    return true;
}

// The drawn terrain's world XZ rectangle, nullopt without one.
std::optional<procedural::ScatterArea> terrain_area(const world::Terrain& terrain,
                                                    core::Vec3 translation) {
    const core::Vec3 origin = world::terrain_origin(terrain, translation);
    const float extent = world::terrain_extent(terrain);
    if (!std::isfinite(origin.x) || !std::isfinite(origin.z) || !std::isfinite(extent)) {
        return std::nullopt;
    }
    // Plants exactly on the far edge stay inside (the area excludes its max).
    const float margin = std::max(1e-3F, extent * 1e-6F);
    return procedural::ScatterArea{.min_x = origin.x,
                                   .min_z = origin.z,
                                   .max_x = origin.x + extent + margin,
                                   .max_z = origin.z + extent + margin};
}

} // namespace

void clamp_vegetation_settings(world::Vegetation& vegetation) noexcept {
    const world::PlantType type_defaults;
    for (world::PlantType& type : vegetation.plant_types) {
        type.draw_distance = clamp_or(type.draw_distance, type_defaults.draw_distance,
                                      kMinAuthoredPlantDrawDistance, world::kMaxPlantDrawDistance);
        type.stiffness = clamp_or(type.stiffness, type_defaults.stiffness, 0.0F, 1.0F);
        for (int axis = 0; axis < 3; ++axis) {
            type.trunk.center[axis] = clamp_or(type.trunk.center[axis], 0.0F,
                                               -kMaxAuthoredTrunkSize, kMaxAuthoredTrunkSize);
        }
        if (auto* box = std::get_if<physics::BoxShape>(&type.trunk.shape); box != nullptr) {
            for (int axis = 0; axis < 3; ++axis) {
                box->half_extents[axis] = clamp_or(box->half_extents[axis], 0.5F,
                                                   kMinAuthoredTrunkSize, kMaxAuthoredTrunkSize);
            }
        } else if (auto* sphere = std::get_if<physics::SphereShape>(&type.trunk.shape);
                   sphere != nullptr) {
            sphere->radius =
                clamp_or(sphere->radius, 0.5F, kMinAuthoredTrunkSize, kMaxAuthoredTrunkSize);
        }
        world::PlantScatterRules& rules = type.scatter;
        const world::PlantScatterRules& rule_defaults = type_defaults.scatter;
        for (float& density : rules.layer_density) {
            density = clamp_or(density, 0.0F, 0.0F, world::kMaxPlantDensity);
        }
        clamp_range(rules.slope_min_degrees, rules.slope_max_degrees,
                    rule_defaults.slope_min_degrees, rule_defaults.slope_max_degrees, 0.0F, 90.0F);
        clamp_range(rules.height_min, rules.height_max, rule_defaults.height_min,
                    rule_defaults.height_max, 0.0F, 1.0F);
        clamp_range(rules.scale_min, rules.scale_max, rule_defaults.scale_min,
                    rule_defaults.scale_max, world::kMinPlantScale, world::kMaxPlantScale);
        rules.min_spacing =
            clamp_or(rules.min_spacing, rule_defaults.min_spacing, 0.0F, world::kMaxPlantSpacing);
    }
    world::GrassSettings& grass = vegetation.grass;
    const world::GrassSettings grass_defaults;
    for (float& density : grass.layer_density) {
        density = clamp_or(density, 0.0F, 0.0F, world::kMaxGrassDensity);
    }
    clamp_range(grass.height_min, grass.height_max, grass_defaults.height_min,
                grass_defaults.height_max, kMinAuthoredGrassBladeSize, world::kMaxGrassBladeSize);
    clamp_range(grass.width_min, grass.width_max, grass_defaults.width_min,
                grass_defaults.width_max, kMinAuthoredGrassBladeSize, world::kMaxGrassBladeSize);
    grass.color_variation =
        clamp_or(grass.color_variation, grass_defaults.color_variation, 0.0F, 1.0F);
    grass.draw_distance = clamp_or(grass.draw_distance, grass_defaults.draw_distance,
                                   kMinAuthoredGrassDrawDistance, world::kMaxGrassDrawDistance);
}

ecs::Entity create_vegetation_entity(scene_io::Scene& current_scene, EditHistory& history,
                                     SelectionState& selection) {
    if (other_vegetation(current_scene.registry(), ecs::kNullEntity).has_value()) {
        return ecs::kNullEntity;
    }
    // Built in a scratch scene and inserted as one snapshot, so the creation is one undo entry.
    scene_io::Scene scratch;
    ecs::Registry& scratch_registry = scratch.registry();
    const ecs::Entity built = scratch_registry.create();
    scratch_registry.emplace<world::Transform>(built, world::Transform{});
    static_cast<void>(set_entity_name(scratch_registry, built, kVegetationEntityName));
    scratch_registry.emplace<world::Vegetation>(built, world::Vegetation{});
    return history.insert_subtree(current_scene, selection, capture_entity(scratch_registry, built),
                                  ecs::kNullEntity);
}

VegetationAuthoringResult add_vegetation(ecs::Registry& registry, EditHistory& history,
                                         ecs::Entity entity) {
    if (!registry.valid(entity)) {
        return refused("Refused: no entity selected");
    }
    if (registry.has<world::Vegetation>(entity)) {
        return refused("Refused: the entity already has a vegetation");
    }
    if (const std::optional<ecs::Entity> holder = other_vegetation(registry, entity)) {
        return refused(one_per_scene(*holder));
    }
    registry.emplace<world::Vegetation>(entity, world::Vegetation{});
    history.record_vegetation(entity, std::nullopt, world::Vegetation{});
    return done("Vegetation added");
}

VegetationAuthoringResult remove_vegetation(ecs::Registry& registry, EditHistory& history,
                                            ecs::Entity entity) {
    if (!has_vegetation(registry, entity)) {
        return refused("Refused: the entity has no vegetation");
    }
    world::Vegetation before = std::move(registry.get<world::Vegetation>(entity));
    registry.remove<world::Vegetation>(entity);
    history.record_vegetation(entity, std::move(before), std::nullopt);
    return done("Vegetation removed");
}

std::vector<PlantModelCandidate> plant_model_candidates(ecs::Registry& registry) {
    std::vector<PlantModelCandidate> candidates;
    for (auto [entity, transform] : ecs::View<world::Transform>(registry)) {
        (void)transform;
        if (registry.has<world::Parent>(entity) || registry.has<world::Terrain>(entity) ||
            registry.has<world::Vegetation>(entity) || !subtree_has_mesh(registry, entity, 0)) {
            continue;
        }
        candidates.push_back(
            PlantModelCandidate{.entity = entity, .label = entity_label(registry, entity)});
    }
    return candidates;
}

std::optional<world::PlantType> plant_type_from_model(const ecs::Registry& registry,
                                                      ecs::Entity model) {
    if (!registry.valid(model)) {
        return std::nullopt;
    }
    world::PlantType type;
    if (!collect_parts(registry, model, core::Mat4{1.0F}, type.mesh, type.parts, 0) ||
        type.parts.empty()) {
        return std::nullopt;
    }
    type.name = registry.has<ecs::Name>(model) ? registry.get<ecs::Name>(model).value
                                               : std::string("Plant");
    if (type.name.empty()) {
        type.name = "Plant";
    }
    return type;
}

VegetationAuthoringResult add_plant_type(ecs::Registry& registry, EditHistory& history,
                                         ecs::Entity vegetation, ecs::Entity model) {
    if (!has_vegetation(registry, vegetation)) {
        return refused("Refused: the entity has no vegetation");
    }
    world::Vegetation& current = registry.get<world::Vegetation>(vegetation);
    if (current.plant_types.size() >= world::kMaxPlantTypes) {
        return refused("Refused: the vegetation already has " +
                       std::to_string(world::kMaxPlantTypes) + " plant types");
    }
    std::optional<world::PlantType> type = plant_type_from_model(registry, model);
    if (!type.has_value()) {
        return refused("Refused: the model has no mesh to draw, or more than " +
                       std::to_string(world::kMaxPlantParts) + " parts");
    }
    const world::Vegetation before = vegetation_settings(current);
    const std::string name = type->name;
    const std::size_t parts = type->parts.size();
    current.plant_types.push_back(std::move(*type));
    history.record_vegetation_settings(vegetation, before, current);
    return done("Plant type \"" + name + "\" added (" + std::to_string(parts) + " parts)");
}

VegetationAuthoringResult remove_plant_type(ecs::Registry& registry, EditHistory& history,
                                            ecs::Entity vegetation, std::uint32_t plant_type) {
    if (!has_vegetation(registry, vegetation)) {
        return refused("Refused: the entity has no vegetation");
    }
    world::Vegetation& current = registry.get<world::Vegetation>(vegetation);
    if (plant_type >= current.plant_types.size()) {
        return refused("Refused: no plant type " + std::to_string(plant_type));
    }
    world::Vegetation after = current;
    const std::string name = after.plant_types[plant_type].name;
    after.plant_types.erase(after.plant_types.begin() + plant_type);
    std::size_t removed = 0;
    std::vector<world::PlantInstance> kept;
    kept.reserve(after.instances.size());
    for (world::PlantInstance instance : after.instances) {
        if (instance.plant_type == plant_type) {
            ++removed;
            continue;
        }
        if (instance.plant_type > plant_type) {
            --instance.plant_type;
        }
        kept.push_back(instance);
    }
    after.instances = std::move(kept);
    world::Vegetation before = std::move(current);
    current = after;
    history.record_vegetation(vegetation, std::move(before), std::move(after));
    return done("Plant type \"" + name + "\" removed with its " + std::to_string(removed) +
                " plants");
}

VegetationAuthoringResult scatter_by_rules(ecs::Registry& registry, EditHistory& history,
                                           ecs::Entity vegetation,
                                           std::optional<std::uint32_t> plant_type) {
    if (!has_vegetation(registry, vegetation)) {
        return refused("Refused: the entity has no vegetation");
    }
    if (const world::VegetationChoice choice = world::choose_vegetation(registry);
        choice.entity != vegetation) {
        return refused("Refused: another entity has the scene's vegetation");
    }
    const std::optional<ecs::Entity> terrain_entity = world::colliding_terrain(registry);
    if (!terrain_entity.has_value()) {
        return refused("Refused: the scene has no drawn terrain to scatter on");
    }
    world::Vegetation& current = registry.get<world::Vegetation>(vegetation);
    std::vector<std::uint32_t> types;
    if (plant_type.has_value()) {
        if (*plant_type >= current.plant_types.size()) {
            return refused("Refused: no plant type " + std::to_string(*plant_type));
        }
        types.push_back(*plant_type);
    } else {
        for (std::uint32_t i = 0; i < current.plant_types.size(); ++i) {
            types.push_back(i);
        }
    }
    if (types.empty()) {
        return refused("Refused: the vegetation has no plant type to scatter");
    }
    const world::Terrain& terrain = registry.get<world::Terrain>(*terrain_entity);
    const core::Vec3 translation = registry.get<world::Transform>(*terrain_entity).position;
    const std::optional<procedural::ScatterArea> area = terrain_area(terrain, translation);
    if (!area.has_value()) {
        return refused("Refused: the terrain has no usable extent");
    }
    const std::vector<world::PlantInstance> before = current.instances;
    const std::expected<procedural::VegetationEdit, std::string> edit =
        procedural::scatter_vegetation(current, terrain, translation, *area,
                                       std::span<const std::uint32_t>(types));
    if (!edit) {
        return refused("Refused: " + edit.error());
    }
    history.record_vegetation_instances(vegetation, before, current.instances);
    return done("Scattered " + std::to_string(edit->added) + " plants (replaced " +
                std::to_string(edit->removed) + ")");
}

std::size_t resnap_plants(ecs::Registry& registry, EditHistory& history,
                          std::uint64_t pushes_before) {
    const std::optional<ecs::Entity> terrain_entity = world::colliding_terrain(registry);
    const world::VegetationChoice choice = world::choose_vegetation(registry);
    if (!terrain_entity.has_value() || !choice.found) {
        return 0;
    }
    std::vector<world::PlantInstance>& instances =
        registry.get<world::Vegetation>(choice.entity).instances;
    std::vector<float> heights;
    heights.reserve(instances.size());
    for (const world::PlantInstance& instance : instances) {
        heights.push_back(instance.position[1]);
    }
    const std::size_t moved =
        procedural::resnap_vegetation(registry.get<world::Vegetation>(choice.entity),
                                      registry.get<world::Terrain>(*terrain_entity),
                                      registry.get<world::Transform>(*terrain_entity).position);
    if (moved == 0) {
        return 0;
    }
    std::vector<PlantHeightChange> changes;
    changes.reserve(moved);
    for (std::size_t i = 0; i < instances.size(); ++i) {
        if (instances[i].position[1] != heights[i]) {
            changes.push_back(PlantHeightChange{.index = static_cast<std::uint32_t>(i),
                                                .before = heights[i],
                                                .after = instances[i].position[1]});
        }
    }
    if (history.pushes() != pushes_before) {
        history.attach_plant_heights(choice.entity, std::move(changes));
    }
    return moved;
}

PlantBrushSettings clamp_plant_brush(PlantBrushSettings settings) noexcept {
    const PlantBrushSettings defaults;
    settings.radius =
        clamp_or(settings.radius, defaults.radius, kMinPlantBrushRadius, kMaxPlantBrushRadius);
    settings.density = clamp_or(settings.density, defaults.density, 0.01F, world::kMaxPlantDensity);
    if (settings.mode != PlantBrushMode::Add && settings.mode != PlantBrushMode::Erase) {
        settings.mode = PlantBrushMode::Add;
    }
    return settings;
}

PlantStrokeEnd finish_plant_stroke(PlantToolState& state) {
    PlantStrokeEnd end{};
    if (!state.stroke.has_value()) {
        return end;
    }
    end.ended = true;
    const PlantStroke stroke = std::move(*state.stroke);
    scene_io::Scene* scene = state.stroke_scene;
    EditHistory* history = state.stroke_history;
    state.stroke.reset();
    state.stroke_scene = nullptr;
    state.stroke_history = nullptr;
    if (scene == nullptr || history == nullptr ||
        !has_vegetation(scene->registry(), stroke.vegetation)) {
        return end;
    }
    const std::vector<world::PlantInstance>& after =
        scene->registry().get<world::Vegetation>(stroke.vegetation).instances;
    if (after == stroke.before) {
        return end;
    }
    // Brush strokes only remove plants and append new ones, so the counts are exact.
    std::size_t kept = 0;
    for (const world::PlantInstance& instance : stroke.before) {
        if (kept < after.size() && instance == after[kept]) {
            ++kept;
        }
    }
    end.removed = stroke.before.size() - kept;
    end.added = after.size() - kept;
    const std::uint64_t pushes = history->pushes();
    history->record_vegetation_instances(stroke.vegetation, stroke.before, after);
    end.recorded = history->pushes() != pushes;
    return end;
}

PlantToolFrame update_plant_tool(PlantToolState& state, scene_io::Scene& scene,
                                 EditHistory& history, const std::optional<CursorRay>& ray,
                                 bool pressed, bool down) {
    PlantToolFrame frame{};
    ecs::Registry& registry = scene.registry();
    const std::optional<ecs::Entity> terrain_entity = world::colliding_terrain(registry);
    if (terrain_entity.has_value() && ray.has_value()) {
        if (const std::optional<TerrainHit> hit =
                raycast_terrain(registry.get<world::Terrain>(*terrain_entity),
                                registry.get<world::Transform>(*terrain_entity).position,
                                ray->origin, ray->direction, kTerrainToolRayRange)) {
            frame.hover = hit->world;
        }
    }
    const world::VegetationChoice choice = world::choose_vegetation(registry);

    if (state.stroke.has_value()) {
        // The stroke's scene or history may be gone (Play stopped by a failure): it is dropped
        // without touching them.
        if (state.stroke_scene != &scene || state.stroke_history != &history) {
            frame.end.ended = true;
            state.stroke.reset();
            state.stroke_scene = nullptr;
            state.stroke_history = nullptr;
            return frame;
        }
        const bool keep = state.active && down && terrain_entity.has_value() && choice.found &&
                          choice.entity == state.stroke->vegetation;
        if (!keep) {
            frame.end = finish_plant_stroke(state);
            return frame;
        }
    } else {
        if (!(state.active && pressed && down && frame.hover.has_value() && choice.found &&
              terrain_entity.has_value())) {
            return frame;
        }
        state.stroke =
            PlantStroke{.vegetation = choice.entity,
                        .before = registry.get<world::Vegetation>(choice.entity).instances,
                        .last_dab = *frame.hover,
                        .dabs = 0};
        state.stroke_scene = &scene;
        state.stroke_history = &history;
    }
    if (!frame.hover.has_value()) {
        return frame;
    }

    state.settings = clamp_plant_brush(state.settings);
    PlantStroke& stroke = *state.stroke;
    const glm::vec2 travel{frame.hover->x - stroke.last_dab.x, frame.hover->z - stroke.last_dab.z};
    if (stroke.dabs > 0 && glm::length(travel) < kPlantDabSpacing * state.settings.radius) {
        return frame;
    }
    stroke.last_dab = *frame.hover;
    ++stroke.dabs;
    world::Vegetation& vegetation = registry.get<world::Vegetation>(stroke.vegetation);
    if (state.settings.mode == PlantBrushMode::Add) {
        const std::expected<procedural::VegetationEdit, std::string> edit =
            procedural::add_plants(vegetation, registry.get<world::Terrain>(*terrain_entity),
                                   registry.get<world::Transform>(*terrain_entity).position,
                                   procedural::PlantBrush{.center_x = frame.hover->x,
                                                          .center_z = frame.hover->z,
                                                          .radius = state.settings.radius,
                                                          .density = state.settings.density,
                                                          .plant_type = state.settings.plant_type,
                                                          .seed = state.next_seed++});
        frame.changed = edit.has_value() && edit->added > 0;
    } else {
        const procedural::VegetationEdit edit = procedural::erase_plants(
            vegetation, frame.hover->x, frame.hover->z, state.settings.radius,
            state.settings.erase_all_types
                ? std::nullopt
                : std::optional<std::uint32_t>(state.settings.plant_type));
        frame.changed = edit.removed > 0;
    }
    return frame;
}

} // namespace aurore::editor
