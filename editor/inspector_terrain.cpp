#include <aurore/core/logging.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>

#include "edit_history.hpp"
#include "inspector_fields.hpp"
#include "inspector_panel.hpp"
#include "inspector_sections.hpp"
#include "kit/input.hpp"
#include "kit/widgets.hpp"
#include "material_authoring.hpp"
#include "terrain_authoring.hpp"
#include "vegetation_authoring.hpp"

namespace aurore::editor {

namespace {

constexpr std::array<TerrainLayerMap, 4> kTerrainMaps = {
    TerrainLayerMap::BaseColor, TerrainLayerMap::Normal, TerrainLayerMap::Roughness,
    TerrainLayerMap::Height};
constexpr std::array<const char*, 4> kTerrainMapNames = {"Base Color", "Normal", "Roughness",
                                                         "Height"};

// The terrain's action chosen this frame, run after its widgets so no widget holds a reference to
// a replaced component.
struct TerrainActionRequest {
    enum class Kind : std::uint8_t { None, Resize, Regenerate, ApplyRules, ClearMap, Remove };
    Kind kind = Kind::None;
    std::uint32_t sample_count = 0;
    std::uint32_t layer = 0;
    TerrainLayerMap map = TerrainLayerMap::BaseColor;
};

// The tool mode and its brush (0037:T003a, Paint 0037:T003b): editor state, not scene data, so
// not undoable.
void draw_sculpt_part(TerrainToolState& tool) {
    if (const kit::Scope part = kit::tree("Sculpt and Paint")) {
        kit::checkbox("Brush Tool", tool.active);
        std::size_t brush = static_cast<std::size_t>(tool.settings.brush);
        if (kit::choice("brush", kSculptBrushNames, brush)) {
            tool.settings.brush = static_cast<SculptBrush>(brush);
        }
        if (tool.settings.brush == SculptBrush::Paint) {
            std::size_t layer = tool.settings.layer;
            if (kit::choice("layer", kTerrainLayerNames, layer)) {
                tool.settings.layer = static_cast<std::uint32_t>(layer);
            }
        }
        kit::drag("Brush Radius (m)", tool.settings.radius,
                  {.speed = 0.1F,
                   .limits = kit::Limits{kMinSculptRadius, kMaxSculptRadius},
                   .decimals = 1});
        kit::slider("Brush Strength", tool.settings.strength,
                    {.limits = kit::Limits{kMinSculptStrength, kMaxSculptStrength}, .decimals = 2});
        kit::slider("Brush Falloff", tool.settings.falloff,
                    {.limits = kit::Limits{0.0F, 1.0F}, .decimals = 2});
        tool.settings = clamp_sculpt_settings(tool.settings);
        kit::hint("With the tool on, left-drag in a view sculpts or paints the chosen "
                  "layer (one undo step per stroke) instead of selecting.");
    }
}

} // namespace

void log_terrain_result(const TerrainAuthoringResult& result) {
    if (result.ok) {
        AURORE_LOG_INFO("Editor", "Terrain: {}", result.message);
    } else {
        AURORE_LOG_WARN("Editor", "Terrain: {}", result.message);
    }
}

// The terrain (ADR-0035 sections 4 and 5): why it is not drawn, its size and spacing, the
// generator with Regenerate and Import Height Map, the slope and height rules with Apply Rules, the
// four layers (maps, tiling, contrast, triplanar) and its removal. The data actions are disabled
// with the Play refusal while playing (Play never changes terrain data).
bool draw_terrain_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                            EditHistory& history, MaterialInspectorContext& context) {
    const ecs::Entity entity = entities.back(); // a scene uses one
    if (const std::optional<std::string> message = terrain_status_message(registry, entity)) {
        kit::paragraph(*message, kit::style().warning);
    }
    const bool data_locked = context.terrain_refusal.has_value();
    bool changed = false;
    TerrainActionRequest action;
    world::Terrain& terrain = registry.get<world::Terrain>(entity);

    // One settings entry per interaction. A height scale or spacing change moves the surface: the
    // plants follow it on the same entry (0038:T004).
    const auto track = [&](const char* label, const world::Terrain& before, bool edited) {
        const WidgetEdit edit = last_widget_edit(label, edited);
        if (edit.begins) {
            history.begin_edit<world::Terrain>(registry, entity, before);
        }
        if (edit.ends) {
            const std::uint64_t pushes = history.pushes();
            history.end_edit<world::Terrain>(registry);
            static_cast<void>(resnap_plants(registry, history, pushes));
        }
        changed |= edited;
    };
    const auto float_widget = [&](const char* label, float* value, float speed, float low,
                                  float high, int decimals) {
        const world::Terrain before = terrain_settings(terrain);
        const bool edited =
            kit::drag(label, *value,
                      {.speed = speed, .limits = kit::Limits{low, high}, .decimals = decimals});
        if (edited) {
            clamp_terrain_settings(terrain);
        }
        track(label, before, edited);
    };

    kit::text(std::format("{0} x {0} samples, {1:.1f} m wide", terrain.sample_count,
                          world::terrain_extent(terrain)));
    {
        const kit::Scope off = kit::disabled(data_locked);
        const std::string current_count = std::to_string(terrain.sample_count);
        if (const kit::Scope list = kit::combo("Samples", current_count)) {
            for (const std::uint32_t count : kAuthoredTerrainSampleCounts) {
                const std::string label = std::to_string(count);
                if (kit::option(label, count == terrain.sample_count)) {
                    action = {.kind = TerrainActionRequest::Kind::Resize, .sample_count = count};
                }
            }
        }
    }
    float_widget("Spacing (m)", &terrain.spacing, 0.01F, world::kMinTerrainSpacing,
                 world::kMaxTerrainSpacing, 2);
    float_widget("Height Scale (m)", &terrain.height_scale, 0.1F, kMinAuthoredTerrainHeightScale,
                 world::kMaxTerrainHeightScale, 1);

    if (context.terrain_tool != nullptr) {
        draw_sculpt_part(*context.terrain_tool);
    }
    if (const kit::Scope part = kit::tree("Generator")) {
        world::TerrainGenerator& generator = terrain.generator;
        {
            const world::Terrain before = terrain_settings(terrain);
            track("Seed", before, kit::number("Seed", generator.seed));
        }
        {
            const world::Terrain before = terrain_settings(terrain);
            const bool edited =
                kit::slider("Octaves", generator.octaves, 1, world::kMaxTerrainOctaves);
            if (edited) {
                clamp_terrain_settings(terrain);
            }
            track("Octaves", before, edited);
        }
        float_widget("Wavelength (m)", &generator.wavelength_meters, 1.0F,
                     kMinAuthoredTerrainWavelength, kMaxAuthoredTerrainWavelength, 0);
        float_widget("Persistence", &generator.persistence, 0.005F, kMinAuthoredTerrainPersistence,
                     kMaxAuthoredTerrainPersistence, 3);
        float_widget("Lacunarity", &generator.lacunarity, 0.01F, kMinAuthoredTerrainLacunarity,
                     kMaxAuthoredTerrainLacunarity, 2);
        {
            const kit::Scope off = kit::disabled(data_locked);
            if (kit::button("Regenerate")) {
                action = {.kind = TerrainActionRequest::Kind::Regenerate};
            }
            kit::same_line();
            if (kit::button("Import Height Map...")) {
                context.terrain_pick = TerrainPickRequest{.entity = entity, .height_map = true};
            }
        }
        kit::hint("Regenerate and Import replace the heights and the weights.");
    }

    if (const kit::Scope part = kit::tree("Layer Rules")) {
        world::TerrainRules& rules = terrain.rules;
        float_widget("Rock Slope Min (deg)", &rules.rock_slope_min_degrees, 0.1F, 0.0F,
                     90.0F - kMinTerrainSlopeGapDegrees, 1);
        float_widget("Rock Slope Max (deg)", &rules.rock_slope_max_degrees, 0.1F,
                     rules.rock_slope_min_degrees + kMinTerrainSlopeGapDegrees, 90.0F, 1);
        float_widget("Grass Slope Min (deg)", &rules.grass_slope_min_degrees, 0.1F, 0.0F,
                     90.0F - kMinTerrainSlopeGapDegrees, 1);
        float_widget("Grass Slope Max (deg)", &rules.grass_slope_max_degrees, 0.1F,
                     rules.grass_slope_min_degrees + kMinTerrainSlopeGapDegrees, 90.0F, 1);
        float_widget("Grass Height Min", &rules.grass_height_min, 0.002F, 0.0F,
                     1.0F - kMinTerrainHeightGap, 3);
        float_widget("Grass Height Max", &rules.grass_height_max, 0.002F,
                     rules.grass_height_min + kMinTerrainHeightGap, 1.0F, 3);
        {
            const kit::Scope off = kit::disabled(data_locked);
            if (kit::button("Apply Rules")) {
                action = {.kind = TerrainActionRequest::Kind::ApplyRules};
            }
        }
        kit::hint("Apply Rules refills the layer weights from these rules.");
    }

    for (std::uint32_t layer_index = 0; layer_index < world::kTerrainLayerCount; ++layer_index) {
        const kit::Scope id = kit::ids(static_cast<int>(layer_index));
        if (const kit::Scope part = kit::tree(kTerrainLayerNames.at(layer_index), false)) {
            world::TerrainLayer& layer = terrain.layers.at(layer_index);
            for (std::size_t map_index = 0; map_index < kTerrainMaps.size(); ++map_index) {
                const TerrainLayerMap map = kTerrainMaps.at(map_index);
                const core::AssetId& texture = terrain_layer_map(layer, map);
                const kit::Scope map_id = kit::ids(static_cast<int>(map_index));
                const std::string label =
                    texture.is_null() ? std::string("None") : asset_label(context.assets, texture);
                kit::text(std::string(kTerrainMapNames.at(map_index)) + ": " + label);
                {
                    const kit::Scope off = kit::disabled(data_locked);
                    if (kit::button("Choose...")) {
                        context.terrain_pick = TerrainPickRequest{.entity = entity,
                                                                  .height_map = false,
                                                                  .layer = layer_index,
                                                                  .map = map};
                    }
                }
                if (!texture.is_null()) {
                    kit::same_line();
                    if (kit::button("Clear")) {
                        action = {.kind = TerrainActionRequest::Kind::ClearMap,
                                  .layer = layer_index,
                                  .map = map};
                    }
                }
            }
            float_widget("Tiling (m)", &layer.tiling_meters, 0.05F, kMinAuthoredTerrainTiling,
                         kMaxAuthoredTerrainTiling, 2);
            float_widget("Blend Contrast", &layer.blend_contrast, 0.005F, 0.0F, 1.0F, 3);
            const world::Terrain before = terrain_settings(terrain);
            if (kit::checkbox("Triplanar", layer.triplanar)) {
                history.record_terrain_settings(entity, before, terrain);
                changed = true;
            }
        }
    }

    {
        const kit::Scope off = kit::disabled(data_locked);
        if (kit::button("Remove Terrain")) {
            action = {.kind = TerrainActionRequest::Kind::Remove};
        }
    }
    if (data_locked) {
        kit::hint(*context.terrain_refusal);
    }

    // `terrain` is not used below: an action may replace or remove the component.
    std::optional<TerrainAuthoringResult> result;
    const std::uint64_t pushes = history.pushes();
    switch (action.kind) {
    case TerrainActionRequest::Kind::Resize:
        result = set_terrain_sample_count(registry, history, entity, action.sample_count);
        break;
    case TerrainActionRequest::Kind::Regenerate:
        result = regenerate_terrain(registry, history, entity);
        break;
    case TerrainActionRequest::Kind::ApplyRules:
        result = apply_terrain_rules_action(registry, history, entity);
        break;
    case TerrainActionRequest::Kind::ClearMap:
        result = set_terrain_layer_texture(registry, history, entity, action.layer, action.map,
                                           core::AssetId::null());
        break;
    case TerrainActionRequest::Kind::Remove:
        result = remove_terrain(registry, history, entity);
        break;
    case TerrainActionRequest::Kind::None:
        break;
    }
    if (result.has_value()) {
        log_terrain_result(*result);
        context.report_terrain(result->ok, result->message);
        changed |= result->ok;
        // Regenerate and a new size move the surface; the plants follow on the same entry.
        if (result->ok) {
            static_cast<void>(resnap_plants(registry, history, pushes));
        }
    }
    if (!context.terrain_status.empty() && registry.has<world::Terrain>(entity)) {
        kit::paragraph(context.terrain_status,
                       context.terrain_status_ok ? kit::style().text : kit::style().warning);
    }
    return changed;
}

} // namespace aurore::editor
