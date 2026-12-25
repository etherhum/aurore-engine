#include <aurore/core/logging.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <variant>

#include "edit_history.hpp"
#include "inspector_fields.hpp"
#include "inspector_panel.hpp"
#include "inspector_sections.hpp"
#include "kit/input.hpp"
#include "kit/widgets.hpp"
#include "vegetation_authoring.hpp"

namespace aurore::editor {

namespace {

// The vegetation's action chosen this frame, run after its widgets so no widget holds a reference
// to a replaced plant type list.
struct VegetationActionRequest {
    enum class Kind : std::uint8_t { None, AddType, RemoveType, Scatter, Remove };
    Kind kind = Kind::None;
    std::optional<std::uint32_t> plant_type = std::nullopt; // Scatter: nullopt is every type
    ecs::Entity model = ecs::kNullEntity;
};

// The plant brush: editor state, not scene data, so not undoable; its strokes are.
void draw_plant_brush_part(PlantToolState& tool, const world::Vegetation& vegetation,
                           bool data_locked) {
    if (const kit::Scope part = kit::tree("Plant Brush")) {
        {
            const kit::Scope off = kit::disabled(data_locked);
            kit::checkbox("Brush Tool##plants", tool.active);
        }
        if (data_locked) {
            tool.active = false;
        }
        static constexpr std::array<const char*, 2> kModes = {"Add", "Erase"};
        std::size_t mode = tool.settings.mode == PlantBrushMode::Erase ? 1 : 0;
        if (kit::choice("mode", kModes, mode)) {
            tool.settings.mode = mode == 1 ? PlantBrushMode::Erase : PlantBrushMode::Add;
        }
        const bool all_types =
            tool.settings.mode == PlantBrushMode::Erase && tool.settings.erase_all_types;
        const std::string current_type = all_types ? std::string("All types")
                                         : tool.settings.plant_type < vegetation.plant_types.size()
                                             ? vegetation.plant_types[tool.settings.plant_type].name
                                             : std::string("None");
        if (const kit::Scope list = kit::combo("Plant Type##plants", current_type)) {
            if (tool.settings.mode == PlantBrushMode::Erase &&
                kit::option("All types", all_types)) {
                tool.settings.erase_all_types = true;
            }
            for (std::uint32_t i = 0; i < vegetation.plant_types.size(); ++i) {
                const kit::Scope id = kit::ids(static_cast<int>(i));
                if (kit::option(vegetation.plant_types[i].name,
                                !all_types && tool.settings.plant_type == i)) {
                    tool.settings.plant_type = i;
                    tool.settings.erase_all_types = false;
                }
            }
        }
        kit::drag("Brush Radius (m)##plants", tool.settings.radius,
                  {.speed = 0.1F,
                   .limits = kit::Limits{kMinPlantBrushRadius, kMaxPlantBrushRadius},
                   .decimals = 1});
        if (tool.settings.mode == PlantBrushMode::Add) {
            kit::drag("Density (per 100 m²)##plants", tool.settings.density,
                      {.speed = 0.1F,
                       .limits = kit::Limits{0.01F, world::kMaxPlantDensity},
                       .decimals = 2,
                       .logarithmic = true});
        }
        tool.settings = clamp_plant_brush(tool.settings);
        kit::hint("With the tool on, left-drag on the terrain in a view adds or erases "
                  "plants (one undo step per stroke) instead of selecting.");
    }
}

} // namespace

void log_vegetation_result(const VegetationAuthoringResult& result) {
    if (result.ok) {
        AURORE_LOG_INFO("Editor", "Vegetation: {}", result.message);
    } else {
        AURORE_LOG_WARN("Editor", "Vegetation: {}", result.message);
    }
}

// The vegetation (ADR-0037 sections 4-7): why it is not drawn, its counts, the scene wind, the
// grass, the plant brush, the plant types with their rules, the scatter actions and its removal.
// The data actions are disabled with the Play refusal while playing.
bool draw_vegetation_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                               EditHistory& history, MaterialInspectorContext& context) {
    const ecs::Entity entity = entities.back(); // a scene uses one
    if (const world::VegetationChoice choice = world::choose_vegetation(registry);
        choice.entity != entity) {
        kit::paragraph(
            std::format(
                "Entity {} has the scene's vegetation (one per scene): this one is not drawn.",
                choice.entity.index),
            kit::style().warning);
    }
    const bool data_locked = context.vegetation_refusal.has_value();
    bool changed = false;
    VegetationActionRequest action;
    world::Vegetation& vegetation = registry.get<world::Vegetation>(entity);

    // One settings entry per interaction.
    const auto track = [&](const char* label, const world::Vegetation& before, bool edited) {
        const WidgetEdit edit = last_widget_edit(label, edited);
        if (edit.begins) {
            history.begin_edit<world::Vegetation>(registry, entity, before);
        }
        if (edit.ends) {
            history.end_edit<world::Vegetation>(registry);
        }
        changed |= edited;
    };
    const auto float_widget = [&](const char* label, float* value, float speed, float low,
                                  float high, int decimals) {
        const world::Vegetation before = vegetation_settings(vegetation);
        const bool edited =
            kit::drag(label, *value,
                      {.speed = speed, .limits = kit::Limits{low, high}, .decimals = decimals});
        if (edited) {
            clamp_vegetation_settings(vegetation);
        }
        track(label, before, edited);
    };
    const auto checkbox = [&](const char* label, bool* value) {
        const world::Vegetation before = vegetation_settings(vegetation);
        if (kit::checkbox(label, *value)) {
            history.record_vegetation_settings(entity, before, vegetation);
            changed = true;
        }
    };

    kit::text(std::format("{} plants, {} plant types", vegetation.instances.size(),
                          vegetation.plant_types.size()));

    kit::hint("The wind is a setting of the scene: select Scene in the Hierarchy.");

    if (const kit::Scope part = kit::tree("Grass")) {
        world::GrassSettings& grass = vegetation.grass;
        checkbox("Enabled##grass", &grass.enabled);
        for (std::uint32_t layer = 0; layer < world::kTerrainLayerCount; ++layer) {
            const std::string label =
                std::string(kTerrainLayerNames.at(layer)) + " (blades/m²)##grass";
            float_widget(label.c_str(), &grass.layer_density.at(layer), 0.5F, 0.0F,
                         world::kMaxGrassDensity, 1);
        }
        float_widget("Height Min (m)##grass", &grass.height_min, 0.005F, kMinAuthoredGrassBladeSize,
                     world::kMaxGrassBladeSize, 3);
        float_widget("Height Max (m)##grass", &grass.height_max, 0.005F, grass.height_min,
                     world::kMaxGrassBladeSize, 3);
        float_widget("Width Min (m)##grass", &grass.width_min, 0.001F, kMinAuthoredGrassBladeSize,
                     world::kMaxGrassBladeSize, 3);
        float_widget("Width Max (m)##grass", &grass.width_max, 0.001F, grass.width_min,
                     world::kMaxGrassBladeSize, 3);
        float_widget("Colour Variation##grass", &grass.color_variation, 0.005F, 0.0F, 1.0F, 2);
        float_widget("Draw Distance (m)##grass", &grass.draw_distance, 0.5F,
                     kMinAuthoredGrassDrawDistance, world::kMaxGrassDrawDistance, 1);
        kit::hint("The grass grows from the terrain's layers; paint them to move it.");
    }

    if (context.plant_tool != nullptr) {
        draw_plant_brush_part(*context.plant_tool, vegetation, data_locked);
    }

    if (const kit::Scope types = kit::tree("Plant Types")) {
        for (std::uint32_t i = 0; i < vegetation.plant_types.size(); ++i) {
            world::PlantType& type = vegetation.plant_types[i];
            const kit::Scope id = kit::ids(static_cast<int>(i));
            const std::size_t count = static_cast<std::size_t>(std::ranges::count_if(
                vegetation.instances,
                [i](const world::PlantInstance& instance) { return instance.plant_type == i; }));
            const std::string node = type.name + " (" + std::to_string(count) + " plants)###type";
            if (const kit::Scope type_part = kit::tree(node.c_str(), false)) {
                kit::text_muted(std::format("{} parts", type.parts.size()));
                float_widget("Draw Distance (m)", &type.draw_distance, 0.5F,
                             kMinAuthoredPlantDrawDistance, world::kMaxPlantDrawDistance, 1);
                checkbox("Cast Shadows", &type.cast_shadows);
                float_widget("Stiffness", &type.stiffness, 0.005F, 0.0F, 1.0F, 2);
                checkbox("Tree (trunk collides in Play)", &type.tree);
                if (type.tree) {
                    if (auto* box = std::get_if<physics::BoxShape>(&type.trunk.shape)) {
                        const world::Vegetation before = vegetation_settings(vegetation);
                        const bool edited = kit::drag3(
                            "Trunk Half Extents (m)", xyz(box->half_extents),
                            {.speed = 0.01F,
                             .limits = kit::Limits{kMinAuthoredTrunkSize, kMaxAuthoredTrunkSize},
                             .decimals = 2});
                        if (edited) {
                            clamp_vegetation_settings(vegetation);
                        }
                        track("Trunk Half Extents (m)", before, edited);
                    } else if (auto* sphere =
                                   std::get_if<physics::SphereShape>(&type.trunk.shape)) {
                        float_widget("Trunk Radius (m)", &sphere->radius, 0.01F,
                                     kMinAuthoredTrunkSize, kMaxAuthoredTrunkSize, 2);
                    }
                    const world::Vegetation before = vegetation_settings(vegetation);
                    const bool edited = kit::drag3(
                        "Trunk Centre (m)", xyz(type.trunk.center),
                        {.speed = 0.01F,
                         .limits = kit::Limits{-kMaxAuthoredTrunkSize, kMaxAuthoredTrunkSize},
                         .decimals = 2});
                    if (edited) {
                        clamp_vegetation_settings(vegetation);
                    }
                    track("Trunk Centre (m)", before, edited);
                }
                if (const kit::Scope rules_part = kit::tree("Scatter Rules")) {
                    world::PlantScatterRules& rules = type.scatter;
                    for (std::uint32_t layer = 0; layer < world::kTerrainLayerCount; ++layer) {
                        const std::string label =
                            std::string(kTerrainLayerNames.at(layer)) + " (per 100 m²)";
                        float_widget(label.c_str(), &rules.layer_density.at(layer), 0.1F, 0.0F,
                                     world::kMaxPlantDensity, 2);
                    }
                    float_widget("Slope Min (deg)", &rules.slope_min_degrees, 0.1F, 0.0F, 90.0F, 1);
                    float_widget("Slope Max (deg)", &rules.slope_max_degrees, 0.1F,
                                 rules.slope_min_degrees, 90.0F, 1);
                    float_widget("Height Min", &rules.height_min, 0.002F, 0.0F, 1.0F, 3);
                    float_widget("Height Max", &rules.height_max, 0.002F, rules.height_min, 1.0F,
                                 3);
                    float_widget("Scale Min", &rules.scale_min, 0.005F, world::kMinPlantScale,
                                 world::kMaxPlantScale, 2);
                    float_widget("Scale Max", &rules.scale_max, 0.005F, rules.scale_min,
                                 world::kMaxPlantScale, 2);
                    float_widget("Min Spacing (m)", &rules.min_spacing, 0.05F, 0.0F,
                                 world::kMaxPlantSpacing, 2);
                    {
                        const world::Vegetation before = vegetation_settings(vegetation);
                        track("Seed", before, kit::number("Seed", rules.seed));
                    }
                }
                {
                    const kit::Scope off = kit::disabled(data_locked);
                    if (kit::button("Scatter This Type")) {
                        action = {.kind = VegetationActionRequest::Kind::Scatter, .plant_type = i};
                    }
                    kit::same_line();
                    if (kit::button("Remove Type")) {
                        action = {.kind = VegetationActionRequest::Kind::RemoveType,
                                  .plant_type = i};
                    }
                }
            }
        }

        {
            const kit::Scope off = kit::disabled(data_locked);
            if (const kit::Scope list =
                    kit::combo("Add Plant Type", "From a model in the scene...")) {
                for (const PlantModelCandidate& candidate : plant_model_candidates(registry)) {
                    const kit::Scope id = kit::ids(static_cast<int>(candidate.entity.index));
                    if (kit::option(candidate.label)) {
                        action = {.kind = VegetationActionRequest::Kind::AddType,
                                  .model = candidate.entity};
                    }
                }
            }
            if (kit::button("Scatter All by Rules")) {
                action = {.kind = VegetationActionRequest::Kind::Scatter};
            }
        }
        kit::hint("A plant type draws like the model it was taken from (its meshes and "
                  "materials); Scatter replaces that type's plants over the terrain.");
    }

    {
        const kit::Scope off = kit::disabled(data_locked);
        if (kit::button("Remove Vegetation")) {
            action = {.kind = VegetationActionRequest::Kind::Remove};
        }
    }
    if (data_locked) {
        kit::hint(*context.vegetation_refusal);
    }

    // `vegetation` is not used below: an action may replace or remove the component.
    std::optional<VegetationAuthoringResult> result;
    switch (action.kind) {
    case VegetationActionRequest::Kind::AddType:
        result = add_plant_type(registry, history, entity, action.model);
        break;
    case VegetationActionRequest::Kind::RemoveType:
        result = remove_plant_type(registry, history, entity, action.plant_type.value_or(0));
        break;
    case VegetationActionRequest::Kind::Scatter:
        result = scatter_by_rules(registry, history, entity, action.plant_type);
        break;
    case VegetationActionRequest::Kind::Remove:
        result = remove_vegetation(registry, history, entity);
        break;
    case VegetationActionRequest::Kind::None:
        break;
    }
    if (result.has_value()) {
        log_vegetation_result(*result);
        context.report_vegetation(result->ok, result->message);
        changed |= result->ok;
    }
    if (!context.vegetation_status.empty() && registry.has<world::Vegetation>(entity)) {
        kit::paragraph(context.vegetation_status,
                       context.vegetation_status_ok ? kit::style().text : kit::style().warning);
    }
    return changed;
}

} // namespace aurore::editor
