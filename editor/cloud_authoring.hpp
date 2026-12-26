#pragma once

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/cloud_settings.hpp>

#include <optional>

#include "edit_history.hpp"

namespace aurore::editor {

// Authoring of the scene's volumetric clouds (ADR-0055), behind the Inspector's "Clouds" section
// and without ImGui, like fog_authoring.

// Writes `after` (nullopt: no clouds) as the scene's clouds, each number brought into the range
// that the scene loader accepts. One undo step per change; inside an open environment interaction
// consecutive changes merge into one. Nothing is recorded when it equals the current value or a
// number is not finite.
void set_scene_clouds(scene_io::Scene& scene, EditHistory& history,
                      const std::optional<world::CloudSettings>& after);

// Turns the clouds on (with the defaults; existing clouds are kept) or off.
void enable_scene_clouds(scene_io::Scene& scene, EditHistory& history, bool enabled);

} // namespace aurore::editor
