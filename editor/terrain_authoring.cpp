#include "terrain_authoring.hpp"

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/scene/terrain.hpp>

#include <algorithm>
#include <cmath>
#include <expected>
#include <utility>

#include "edit_history.hpp"
#include "entity_name.hpp"
#include "entity_ops.hpp"

namespace aurore::editor {

namespace {

// `value` clamped into [low, high], or `fallback` clamped when it is not finite.
float clamp_or(float value, float fallback, float low, float high) noexcept {
    return std::clamp(std::isfinite(value) ? value : fallback, low, high);
}

// A rule range [min, max] inside [low, high] with max - min >= gap; the min wins.
void clamp_range(float& min_value, float& max_value, float default_min, float default_max,
                 float low, float high, float gap) noexcept {
    min_value = clamp_or(min_value, default_min, low, high - gap);
    max_value = clamp_or(max_value, default_max, min_value + gap, high);
}

TerrainAuthoringResult refused(std::string message) {
    return TerrainAuthoringResult{.ok = false, .message = std::move(message)};
}

TerrainAuthoringResult done(std::string message) {
    return TerrainAuthoringResult{.ok = true, .message = std::move(message)};
}

bool has_terrain(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.valid(entity) && registry.has<ecs::Terrain>(entity);
}

// The entity that has a terrain other than `except`, if any (one terrain per scene).
std::optional<ecs::Entity> other_terrain(ecs::Registry& registry, ecs::Entity except) {
    for (auto [entity, terrain] : ecs::View<ecs::Terrain>(registry)) {
        (void)terrain;
        if (entity != except) {
            return entity;
        }
    }
    return std::nullopt;
}

std::string one_per_scene(ecs::Entity holder) {
    return "Refused: entity " + std::to_string(holder.index) +
           " already has the scene's terrain (one terrain per scene)";
}

// The component defaults with generated data.
ecs::Terrain default_terrain() {
    return scene::make_generated_terrain(ecs::Terrain{});
}

// Replaces the entity's terrain with `after` and records one data entry.
void replace_terrain(ecs::Registry& registry, EditHistory& history, ecs::Entity entity,
                     ecs::Terrain after) {
    ecs::Terrain& terrain = registry.get<ecs::Terrain>(entity);
    ecs::Terrain before = std::move(terrain);
    terrain = after;
    history.record_terrain(entity, std::move(before), std::move(after));
}

// The entity's settings, clamped and validated, ready for a data action.
std::expected<ecs::Terrain, std::string> usable_settings(const ecs::Terrain& terrain) {
    ecs::Terrain settings = terrain_settings(terrain);
    clamp_terrain_settings(settings);
    if (auto valid = scene::validate_terrain_settings(settings); !valid) {
        return std::unexpected("Refused: " + valid.error());
    }
    return settings;
}

} // namespace

const assets::AssetId& terrain_layer_map(const ecs::TerrainLayer& layer,
                                         TerrainLayerMap map) noexcept {
    switch (map) {
    case TerrainLayerMap::Normal:
        return layer.normal;
    case TerrainLayerMap::Roughness:
        return layer.roughness;
    case TerrainLayerMap::Height:
        return layer.height;
    case TerrainLayerMap::BaseColor:
        break;
    }
    return layer.base_color;
}

void clamp_terrain_settings(ecs::Terrain& terrain) noexcept {
    const ecs::Terrain defaults;
    terrain.spacing = clamp_or(terrain.spacing, defaults.spacing, scene::kMinTerrainSpacing,
                               scene::kMaxTerrainSpacing);
    terrain.height_scale = clamp_or(terrain.height_scale, defaults.height_scale,
                                    kMinAuthoredTerrainHeightScale, scene::kMaxTerrainHeightScale);
    for (ecs::TerrainLayer& layer : terrain.layers) {
        const ecs::TerrainLayer layer_defaults;
        layer.tiling_meters = clamp_or(layer.tiling_meters, layer_defaults.tiling_meters,
                                       kMinAuthoredTerrainTiling, kMaxAuthoredTerrainTiling);
        layer.blend_contrast =
            clamp_or(layer.blend_contrast, layer_defaults.blend_contrast, 0.0F, 1.0F);
    }
    ecs::TerrainRules& rules = terrain.rules;
    const ecs::TerrainRules& rule_defaults = defaults.rules;
    clamp_range(rules.rock_slope_min_degrees, rules.rock_slope_max_degrees,
                rule_defaults.rock_slope_min_degrees, rule_defaults.rock_slope_max_degrees, 0.0F,
                90.0F, kMinTerrainSlopeGapDegrees);
    clamp_range(rules.grass_slope_min_degrees, rules.grass_slope_max_degrees,
                rule_defaults.grass_slope_min_degrees, rule_defaults.grass_slope_max_degrees, 0.0F,
                90.0F, kMinTerrainSlopeGapDegrees);
    clamp_range(rules.grass_height_min, rules.grass_height_max, rule_defaults.grass_height_min,
                rule_defaults.grass_height_max, 0.0F, 1.0F, kMinTerrainHeightGap);
    ecs::TerrainGenerator& generator = terrain.generator;
    const ecs::TerrainGenerator& generator_defaults = defaults.generator;
    generator.octaves = std::clamp(generator.octaves, 1U, scene::kMaxTerrainOctaves);
    generator.wavelength_meters =
        clamp_or(generator.wavelength_meters, generator_defaults.wavelength_meters,
                 kMinAuthoredTerrainWavelength, kMaxAuthoredTerrainWavelength);
    generator.persistence =
        clamp_or(generator.persistence, generator_defaults.persistence,
                 kMinAuthoredTerrainPersistence, kMaxAuthoredTerrainPersistence);
    generator.lacunarity = clamp_or(generator.lacunarity, generator_defaults.lacunarity,
                                    kMinAuthoredTerrainLacunarity, kMaxAuthoredTerrainLacunarity);
}

ecs::Entity create_terrain_entity(scene::Scene& current_scene, EditHistory& history,
                                  SelectionState& selection) {
    if (other_terrain(current_scene.registry(), ecs::kNullEntity).has_value()) {
        return ecs::kNullEntity;
    }
    // Built in a scratch scene and inserted as one snapshot, so the creation is one undo entry.
    scene::Scene scratch;
    ecs::Registry& scratch_registry = scratch.registry();
    const ecs::Entity built = scratch_registry.create();
    scratch_registry.emplace<ecs::Transform>(built, ecs::Transform{});
    static_cast<void>(set_entity_name(scratch_registry, built, kTerrainEntityName));
    scratch_registry.emplace<ecs::Terrain>(built, default_terrain());
    return history.insert_subtree(current_scene, selection, capture_entity(scratch_registry, built),
                                  ecs::kNullEntity);
}

TerrainAuthoringResult add_terrain(ecs::Registry& registry, EditHistory& history,
                                   ecs::Entity entity) {
    if (!registry.valid(entity)) {
        return refused("Refused: no entity selected");
    }
    if (registry.has<ecs::Terrain>(entity)) {
        return refused("Refused: the entity already has a terrain");
    }
    if (const std::optional<ecs::Entity> holder = other_terrain(registry, entity)) {
        return refused(one_per_scene(*holder));
    }
    ecs::Terrain terrain = default_terrain();
    registry.emplace<ecs::Terrain>(entity, terrain);
    history.record_terrain(entity, std::nullopt, std::move(terrain));
    return done("Terrain added");
}

TerrainAuthoringResult remove_terrain(ecs::Registry& registry, EditHistory& history,
                                      ecs::Entity entity) {
    if (!has_terrain(registry, entity)) {
        return refused("Refused: the entity has no terrain");
    }
    ecs::Terrain before = std::move(registry.get<ecs::Terrain>(entity));
    registry.remove<ecs::Terrain>(entity);
    history.record_terrain(entity, std::move(before), std::nullopt);
    return done("Terrain removed");
}

TerrainAuthoringResult regenerate_terrain(ecs::Registry& registry, EditHistory& history,
                                          ecs::Entity entity) {
    if (!has_terrain(registry, entity)) {
        return refused("Refused: the entity has no terrain");
    }
    std::expected<ecs::Terrain, std::string> settings =
        usable_settings(registry.get<ecs::Terrain>(entity));
    if (!settings) {
        return refused(std::move(settings.error()));
    }
    ecs::Terrain after = scene::make_generated_terrain(std::move(*settings));
    if (after == registry.get<ecs::Terrain>(entity)) {
        return done("The terrain already matches its generator");
    }
    replace_terrain(registry, history, entity, std::move(after));
    return done("Terrain regenerated");
}

TerrainAuthoringResult set_terrain_sample_count(ecs::Registry& registry, EditHistory& history,
                                                ecs::Entity entity, std::uint32_t sample_count) {
    if (!has_terrain(registry, entity)) {
        return refused("Refused: the entity has no terrain");
    }
    if (!scene::valid_terrain_sample_count(sample_count)) {
        return refused("Refused: " + std::to_string(sample_count) +
                       " samples is not 2^k + 1 in [65, 2049]");
    }
    if (registry.get<ecs::Terrain>(entity).sample_count == sample_count) {
        return done("The terrain already has " + std::to_string(sample_count) + " samples");
    }
    std::expected<ecs::Terrain, std::string> settings =
        usable_settings(registry.get<ecs::Terrain>(entity));
    if (!settings) {
        return refused(std::move(settings.error()));
    }
    settings->sample_count = sample_count;
    replace_terrain(registry, history, entity, scene::make_generated_terrain(std::move(*settings)));
    return done("Terrain regenerated at " + std::to_string(sample_count) + " x " +
                std::to_string(sample_count) + " samples");
}

TerrainAuthoringResult import_terrain_heights(ecs::Registry& registry, EditHistory& history,
                                              ecs::Entity entity,
                                              const assets::HeightImage& image) {
    if (!has_terrain(registry, entity)) {
        return refused("Refused: the entity has no terrain");
    }
    std::expected<ecs::Terrain, std::string> settings =
        usable_settings(registry.get<ecs::Terrain>(entity));
    if (!settings) {
        return refused(std::move(settings.error()));
    }
    std::expected<ecs::Terrain, std::string> imported =
        scene::make_imported_terrain(std::move(*settings), image);
    if (!imported) {
        return refused("Import refused: " + imported.error());
    }
    const std::uint32_t side = imported->sample_count;
    replace_terrain(registry, history, entity, std::move(*imported));
    return done("Height map imported (" + std::to_string(side) + " x " + std::to_string(side) +
                " samples)");
}

TerrainAuthoringResult import_terrain_file(ecs::Registry& registry, EditHistory& history,
                                           ecs::Entity entity, const std::filesystem::path& file) {
    if (!has_terrain(registry, entity)) {
        return refused("Refused: the entity has no terrain");
    }
    std::expected<assets::HeightImage, std::string> image = assets::load_height_image(file);
    if (!image) {
        return refused("Import refused: " + image.error());
    }
    return import_terrain_heights(registry, history, entity, *image);
}

TerrainAuthoringResult apply_terrain_rules_action(ecs::Registry& registry, EditHistory& history,
                                                  ecs::Entity entity) {
    if (!has_terrain(registry, entity)) {
        return refused("Refused: the entity has no terrain");
    }
    const ecs::Terrain& current = registry.get<ecs::Terrain>(entity);
    if (auto valid = scene::validate_terrain(current); !valid) {
        return refused("Refused: " + valid.error());
    }
    ecs::Terrain after = current;
    scene::apply_terrain_rules(after);
    if (after.weights == current.weights) {
        return done("The weights already match the rules");
    }
    replace_terrain(registry, history, entity, std::move(after));
    return done("Rules applied to the layer weights");
}

TerrainAuthoringResult set_terrain_layer_texture(ecs::Registry& registry, EditHistory& history,
                                                 ecs::Entity entity, std::uint32_t layer,
                                                 TerrainLayerMap map,
                                                 const assets::AssetId& texture) {
    if (!has_terrain(registry, entity)) {
        return refused("Refused: the entity has no terrain");
    }
    if (layer >= ecs::kTerrainLayerCount) {
        return refused("Refused: no layer " + std::to_string(layer));
    }
    ecs::Terrain& terrain = registry.get<ecs::Terrain>(entity);
    const ecs::Terrain before = terrain_settings(terrain);
    ecs::TerrainLayer& target = terrain.layers.at(layer);
    switch (map) {
    case TerrainLayerMap::BaseColor:
        target.base_color = texture;
        break;
    case TerrainLayerMap::Normal:
        target.normal = texture;
        break;
    case TerrainLayerMap::Roughness:
        target.roughness = texture;
        break;
    case TerrainLayerMap::Height:
        target.height = texture;
        break;
    }
    history.record_terrain_settings(entity, before, terrain);
    return done(texture.is_null() ? "Layer map cleared" : "Layer map set");
}

std::optional<std::string> terrain_status_message(ecs::Registry& registry, ecs::Entity entity) {
    if (!has_terrain(registry, entity)) {
        return std::nullopt;
    }
    const scene::TerrainChoice choice = scene::choose_terrain(registry);
    if (choice.entity != entity) {
        return "Not drawn: entity " + std::to_string(choice.entity.index) +
               " has the scene's terrain (one terrain per scene)";
    }
    if (scene::colliding_terrain(registry).has_value()) {
        return std::nullopt;
    }
    if (!registry.has<ecs::Transform>(entity)) {
        return std::string("Not drawn: the terrain needs a Transform");
    }
    if (registry.has<scene::Parent>(entity) &&
        registry.get<scene::Parent>(entity).parent != ecs::kNullEntity) {
        return std::string("Not drawn: a terrain must be a root entity (not a child)");
    }
    if (auto valid = scene::validate_terrain(registry.get<ecs::Terrain>(entity)); !valid) {
        return "Not drawn: " + valid.error();
    }
    return std::string("Not drawn: the Transform position is not finite");
}

} // namespace aurore::editor
