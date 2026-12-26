#include "cloud_authoring.hpp"

#include <aurore/world/fields.hpp>

#include <algorithm>
#include <cmath>

namespace aurore::editor {

void set_scene_clouds(scene_io::Scene& scene, EditHistory& history,
                      const std::optional<world::CloudSettings>& after) {
    std::optional<world::CloudSettings> clamped = after;
    if (clamped.has_value()) {
        for (const auto& field : world::fields_of<world::CloudSettings>()) {
            for (float& number : world::field_numbers(field, *clamped)) {
                if (!std::isfinite(number)) {
                    return;
                }
                number = std::clamp(number, field.valid.low, field.valid.high);
            }
        }
    }
    const std::optional<world::CloudSettings> before = scene.clouds();
    if (before == clamped) {
        return;
    }
    scene.set_clouds(clamped);
    history.record_clouds(before, clamped);
}

void enable_scene_clouds(scene_io::Scene& scene, EditHistory& history, bool enabled) {
    if (!enabled) {
        set_scene_clouds(scene, history, std::nullopt);
    } else if (!scene.clouds().has_value()) {
        set_scene_clouds(scene, history, world::CloudSettings{});
    }
}

} // namespace aurore::editor
