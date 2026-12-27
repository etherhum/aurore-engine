#include "particle_authoring.hpp"

#include <aurore/scene_io/particle_settings.hpp>
#include <aurore/world/fields.hpp>

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "clamp_numbers.hpp"
#include "command_registry.hpp"
#include "weather_authoring.hpp"

namespace aurore::editor {

void set_scene_particles(scene_io::Scene& scene, EditHistory& history,
                         const world::ParticleSettings& after) {
    world::ParticleSettings clamped = after;
    if (!clamp_numbers(clamped)) {
        return;
    }
    const world::ParticleSettings before = scene.particles();
    if (before == clamped) {
        return;
    }
    scene.set_particles(clamped);
    history.record_particles(before, clamped);
}

void register_particle_commands(CommandRegistry& commands, std::function<scene_io::Scene&()> scene,
                                std::function<EditHistory&()> history,
                                std::function<bool()> playing) {
    std::vector<CommandArgument> arguments;
    for (const auto& field : world::fields_of<world::ParticleSettings>()) {
        const bool amount = std::holds_alternative<float world::ParticleSettings::*>(field.member);
        arguments.push_back({.name = field.name,
                             .type = amount ? ArgumentType::Number : ArgumentType::Array,
                             .required = false,
                             .description = field.help});
    }
    commands.add(Command{
        .spec = {.name = "particles.set",
                 .label = "Set Particles",
                 .description = "Sets the given amounts and colours of the scene's particles, in "
                                "the current state of its weather if it has one",
                 .arguments = std::move(arguments)},
        .disabled_reason = [scene, playing = std::move(playing)]() -> std::optional<std::string> {
            const std::optional<world::Weather>& weather = scene().weather();
            if (playing() && weather.has_value() && !weather->sequence.empty()) {
                return "The sequence sets the weather in Play";
            }
            return std::nullopt;
        },
        .execute =
            [scene = std::move(scene), history = std::move(history)](const nlohmann::json& given) {
                scene_io::Scene& target = scene();
                std::optional<world::Weather> weather = target.weather();
                nlohmann::json wanted = scene_io::particle_settings_to_json(
                    weather ? weather->states[weather->current].conditions.particles
                            : target.particles());
                wanted.update(given);
                const auto parsed = scene_io::particle_settings_from_json(wanted);
                if (!parsed.settings.has_value()) {
                    return CommandResult::failed(parsed.error);
                }
                if (weather.has_value()) {
                    weather->states[weather->current].conditions.particles = *parsed.settings;
                    set_scene_weather(target, history(), weather);
                } else {
                    set_scene_particles(target, history(), *parsed.settings);
                }
                return CommandResult::success("Particles set", std::move(wanted));
            }});
}

} // namespace aurore::editor
