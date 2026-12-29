#include "time_authoring.hpp"

#include <aurore/scene_io/sky_settings.hpp>
#include <aurore/world/fields.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <nlohmann/json.hpp>
#include <utility>
#include <variant>
#include <vector>

#include "clamp_numbers.hpp"
#include "command_registry.hpp"

namespace aurore::editor {

void set_scene_time_of_day(scene_io::Scene& scene, EditHistory& history,
                           const std::optional<world::TimeOfDay>& after) {
    std::optional<world::TimeOfDay> clamped = after;
    if (clamped.has_value() && !clamp_numbers(*clamped)) {
        return;
    }
    const std::optional<world::TimeOfDay> before = scene.time_of_day();
    if (before == clamped) {
        return;
    }
    scene.set_time_of_day(clamped);
    history.record_time_of_day(before, clamped);
}

void enable_scene_time_of_day(scene_io::Scene& scene, EditHistory& history, bool enabled) {
    if (!enabled) {
        set_scene_time_of_day(scene, history, std::nullopt);
    } else if (!scene.time_of_day().has_value()) {
        set_scene_time_of_day(scene, history, world::TimeOfDay{});
    }
}

std::optional<double> scene_hour(const scene_io::Scene& scene,
                                 std::optional<double> play_seconds) noexcept {
    const std::optional<world::TimeOfDay>& time = scene.time_of_day();
    return time.has_value() ? std::optional(world::hour_at(*time, play_seconds.value_or(0.0)))
                            : std::nullopt;
}

lighting::NightSky night_sky_at(const world::TimeOfDay& time, double hour) noexcept {
    return {.to_moon = world::direction_to_moon(time, hour),
            .stars = world::sun_rotation(time, hour)};
}

std::string hour_text(double hour) {
    // A little more than the noise of a float, so that 18.4 h is 18:24.
    constexpr double kNoise = 1.0e-4;
    constexpr int kMinutes = 60;
    const int minutes = static_cast<int>(std::floor((hour * kMinutes) + kNoise)) % (24 * kMinutes);
    return std::format("{:02}:{:02}", minutes / kMinutes, minutes % kMinutes);
}

void register_time_commands(CommandRegistry& commands, std::function<scene_io::Scene&()> scene,
                            std::function<EditHistory&()> history) {
    std::vector<CommandArgument> arguments;
    for (const auto& field : world::fields_of<world::TimeOfDay>()) {
        const bool flag = std::holds_alternative<bool world::TimeOfDay::*>(field.member);
        arguments.push_back({.name = field.name,
                             .type = flag ? ArgumentType::Boolean : ArgumentType::Number,
                             .required = false,
                             .description = field.help});
    }
    commands.add(Command{
        .spec = {.name = "time.set",
                 .label = "Set Time of Day",
                 .description = "Sets the given values of the scene's time of day, which moves its "
                                "sun, and gives it one if it has none",
                 .arguments = std::move(arguments)},
        .disabled_reason = {},
        .execute = [scene, history](const nlohmann::json& given) {
            scene_io::Scene& target = scene();
            nlohmann::json wanted =
                scene_io::time_of_day_to_json(target.time_of_day().value_or(world::TimeOfDay{}));
            wanted.update(given);
            const auto parsed = scene_io::time_of_day_from_json(wanted);
            if (!parsed.settings.has_value()) {
                return CommandResult::failed(parsed.error);
            }
            set_scene_time_of_day(target, history(), parsed.settings);
            return CommandResult::success("Time of day: " + hour_text(parsed.settings->hour),
                                          std::move(wanted));
        }});
    commands.add(Command{
        .spec = {.name = "time.remove",
                 .label = "Remove Time of Day",
                 .description = "Takes the time of day from the scene; its sun is again as its "
                                "entity is turned",
                 .arguments = {}},
        .disabled_reason = [scene]() -> std::optional<std::string> {
            return scene().time_of_day().has_value()
                       ? std::nullopt
                       : std::optional<std::string>("The scene has no time of day");
        },
        .execute =
            [scene, history](const nlohmann::json&) {
                enable_scene_time_of_day(scene(), history(), false);
                return CommandResult::success("The time of day is removed");
            }});
}

} // namespace aurore::editor
