#pragma once

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/particle_settings.hpp>

#include <functional>

#include "edit_history.hpp"

namespace aurore::editor {

class CommandRegistry;

// Authoring of the scene's particles (ADR-0056), behind the Inspector's "Particles" section and
// without ImGui, like cloud_authoring. Those of a weather state are part of the weather
// (set_scene_weather).

// Writes `after` as the scene's own particles, each number brought into the range that the scene
// loader accepts. One undo step per change; inside an open environment interaction consecutive
// changes merge into one. Nothing is recorded when it equals the current value or a number is not
// finite.
void set_scene_particles(scene_io::Scene& scene, EditHistory& history,
                         const world::ParticleSettings& after);

// "particles.set": the given members of world::ParticleSettings, in the current state of the
// scene's weather, or in the scene without a weather. Its data is the particles after it. Refused
// in Play while a sequence sets them. Load, New and Play replace both scene and history, so they
// are resolved at dispatch.
void register_particle_commands(CommandRegistry& commands, std::function<scene_io::Scene&()> scene,
                                std::function<EditHistory&()> history,
                                std::function<bool()> playing);

} // namespace aurore::editor
