#pragma once

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/weather.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>

#include "edit_history.hpp"

namespace aurore::editor {

class CommandRegistry;

// Authoring of the scene's weather (ADR-0055 Decision 7), behind the Inspector's "Weather" section
// and without ImGui, like cloud_authoring.

// Writes `after` (nullopt: no weather) as the scene's weather, each number brought into the range
// that the scene loader accepts. One undo step per change; inside an open environment interaction
// consecutive changes merge into one. Nothing is recorded when it equals the current value, it is
// not valid (world::weather_is_valid) or a number is not finite.
void set_scene_weather(scene_io::Scene& scene, EditHistory& history,
                       const std::optional<world::Weather>& after);

// Gives the scene the ready states (an existing weather is kept), or takes its weather away. The
// scene's own clouds, fog and wind stay for when it has none.
void enable_scene_weather(scene_io::Scene& scene, EditHistory& history, bool enabled);

// The edits of the scene's weather, each one undo step. They do nothing, and return false, without
// a weather, for an index out of range, and where noted.
// Only an empty name is refused: two states may share one.
bool rename_weather_state(scene_io::Scene& scene, EditHistory& history, std::size_t state,
                          std::string_view name);
bool choose_weather_state(scene_io::Scene& scene, EditHistory& history, std::size_t state);
// A copy of the current state, which becomes the current one.
bool add_weather_state(scene_io::Scene& scene, EditHistory& history);
// With the steps that name it. The last state stays.
bool remove_weather_state(scene_io::Scene& scene, EditHistory& history, std::size_t state);
// A step at the end of the sequence, in the state after the last step's.
bool add_weather_step(scene_io::Scene& scene, EditHistory& history);
bool remove_weather_step(scene_io::Scene& scene, EditHistory& history, std::size_t step);

// "weather.choose" by the name of a state, "weather.next" and "weather.previous". Refused without a
// weather, and in Play while a sequence sets it. Load, New and Play replace both scene and history,
// so they are resolved at dispatch.
void register_weather_commands(CommandRegistry& commands, std::function<scene_io::Scene&()> scene,
                               std::function<EditHistory&()> history,
                               std::function<bool()> playing);

} // namespace aurore::editor
