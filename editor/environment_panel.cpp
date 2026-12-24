#include "environment_panel.hpp"

#include <aurore/core/light_units.hpp>

#include <algorithm>
#include <string>

#include "environment_authoring.hpp"
#include "kit/input.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

namespace {

constexpr float kMaxIntensity =
    100.0F * core::kRelativeIntensityScale; // cd/m2 per unit, 100 x the default
constexpr float kMaxYawDegrees = 360.0F;

// Applies one widget's result: a drag or a typed value brackets a history interaction so it is
// one undo step; `apply` runs after the interaction was opened.
template <typename Apply>
void drag_edit(scene_io::Scene& scene, EditHistory& history, bool changed, Apply&& apply) {
    if (kit::item_activated()) {
        history.begin_environment_edit(scene.registry());
    }
    if (changed) {
        apply();
    }
    if (kit::item_deactivated()) {
        history.end_environment_edit();
    }
}

} // namespace

void draw_environment_section(scene_io::Scene& scene, EditHistory& history,
                              const assets::AssetCatalog& catalog,
                              const EnvironmentStatus& status) {
    const kit::Scope window = kit::window("Scene");
    if (window && kit::section("Environment")) {
        const std::optional<world::EnvironmentSettings> current = scene.environment();
        const std::string preview =
            current.has_value() ? environment_asset_label(catalog, current->asset) : "None";
        if (const kit::Scope list = kit::combo("Asset##environment", preview)) {
            if (kit::option("None", !current.has_value())) {
                clear_scene_environment(scene, history);
            }
            for (const EnvironmentChoice& choice : environment_choices(catalog)) {
                const bool selected = current.has_value() && current->asset == choice.id;
                if (kit::option(choice.name, selected)) {
                    assign_scene_environment(scene, history, choice.id);
                }
            }
        }

        if (current.has_value()) {
            world::EnvironmentSettings edited = *current;

            float intensity = edited.intensity;
            const bool intensity_changed =
                // Physical values are large (ADR-0033 section 5): the drag speed follows the value.
                kit::drag("Intensity##environment", intensity,
                          {.speed = std::max(1.0F, intensity * 0.005F),
                           .limits = kit::Limits{0.0F, kMaxIntensity},
                           .decimals = 0,
                           .keep_precision = true});
            drag_edit(scene, history, intensity_changed, [&] {
                edited.intensity = std::max(intensity, 0.0F);
                set_scene_environment(scene, history, edited);
            });

            float yaw = edited.yaw_degrees;
            const bool yaw_changed =
                kit::drag("Yaw (degrees)##environment", yaw,
                          {.speed = 0.5F,
                           .limits = kit::Limits{-kMaxYawDegrees, kMaxYawDegrees},
                           .decimals = 1});
            drag_edit(scene, history, yaw_changed, [&] {
                edited.yaw_degrees = yaw;
                set_scene_environment(scene, history, edited);
            });

            bool visible = edited.visible;
            if (kit::checkbox("Show as background##environment", visible)) {
                edited.visible = visible;
                set_scene_environment(scene, history, edited);
            }
            kit::tooltip("Draws the environment behind the scene in the Renderer tab "
                         "(the Viewport tab keeps its flat background).");
        }

        switch (status.state) {
        case EnvironmentStatus::State::None:
            kit::hint("No environment: the constant ambient light is used");
            break;
        case EnvironmentStatus::State::Ready:
            kit::hint("Environment built and lighting the Renderer view");
            break;
        case EnvironmentStatus::State::Failed:
            kit::paragraph("Not used (constant ambient light): " + std::string(status.message),
                           kit::style().warning);
            break;
        }
    }
    // A safety net for the history bracket: no widget is held, so no drag can still be open.
    if (history.environment_edit_open() && !kit::any_item_active()) {
        history.end_environment_edit();
    }
}

} // namespace aurore::editor
