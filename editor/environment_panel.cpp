#include "environment_panel.hpp"

#include <optional>
#include <string>

#include "environment_authoring.hpp"
#include "inspector_fields.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

void draw_environment_section(scene_io::Scene& scene, EditHistory& history,
                              const assets::AssetCatalog& catalog,
                              const EnvironmentStatus& status) {
    if (!kit::section("Environment")) {
        return;
    }
    const kit::Scope id = kit::ids("environment");
    const std::optional<world::EnvironmentSettings> current = scene.environment();
    const std::string preview =
        current.has_value() ? environment_asset_label(catalog, current->asset) : "None";
    if (const kit::Scope list = kit::combo("Asset", preview)) {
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

    if (scene.environment().has_value()) {
        draw_setting_fields<world::EnvironmentSettings>(
            scene, history, [&] { return *scene.environment(); }, &set_scene_environment);
    }

    switch (status.state) {
    case EnvironmentStatus::State::None:
        kit::hint("No environment: the constant ambient light is used");
        break;
    case EnvironmentStatus::State::Ready:
        kit::hint("The environment lights the scene");
        break;
    case EnvironmentStatus::State::Failed:
        kit::paragraph("Not used (constant ambient light): " + std::string(status.message),
                       kit::style().warning);
        break;
    }
}

} // namespace aurore::editor
