#pragma once

#include <aurore/lighting/night_sky.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/time_of_day.hpp>

#include <functional>
#include <optional>
#include <string>

#include "edit_history.hpp"

namespace aurore::editor {

class CommandRegistry;

// Authoring of the scene's time of day (ADR-0059), behind the Inspector's "Time of day" section and
// without ImGui, like sky_authoring.

// Writes `after` (nullopt: the sun stands still) as the scene's time of day, each number brought
// into the range that the scene loader accepts. One undo step per change; inside an open
// environment interaction consecutive changes merge into one. Nothing is recorded when it equals
// the current value or a number is not finite.
void set_scene_time_of_day(scene_io::Scene& scene, EditHistory& history,
                           const std::optional<world::TimeOfDay>& after);

// Gives the scene a time of day (an existing one is kept), or takes it away: the sun is then again
// as its entity is turned.
void enable_scene_time_of_day(scene_io::Scene& scene, EditHistory& history, bool enabled);

// The hour that a frame shows: the authored one, or `play_seconds` after it in Play. Nullopt
// without a time of day.
[[nodiscard]] std::optional<double> scene_hour(const scene_io::Scene& scene,
                                               std::optional<double> play_seconds = {}) noexcept;

// The moon and the stars at `hour`, FrameInput::night. The stars turn with the sun.
[[nodiscard]] lighting::NightSky night_sky_at(const world::TimeOfDay& time, double hour) noexcept;

// "06:30", rounded down to the minute.
[[nodiscard]] std::string hour_text(double hour);

// "time.set" with any of the fields, which gives the scene a time of day if it has none, and
// "time.remove". Load, New and Play replace both scene and history, so they are resolved at
// dispatch.
void register_time_commands(CommandRegistry& commands, std::function<scene_io::Scene&()> scene,
                            std::function<EditHistory&()> history);

} // namespace aurore::editor
