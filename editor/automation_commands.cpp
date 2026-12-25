#include "automation_commands.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/terrain_data.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <cmath>
#include <format>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "command_registry.hpp"
#include "edit_history.hpp"
#include "entity_commands.hpp"
#include "entity_name.hpp"
#include "frame_selection.hpp"
#include "selection_state.hpp"

namespace aurore::editor {

core::Vec3 OrbitCameraState::position() const {
    return target + distance * core::Vec3{std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                                          std::cos(pitch) * std::cos(yaw)};
}

namespace {

using nlohmann::json;

CommandResult query(ecs::Registry& registry, SelectionState& selection) {
    static_cast<void>(selection.selected(registry)); // without the destroyed ones
    auto entities = json::array();
    for (const auto& [entity, guid] : ecs::View<ecs::EntityGuid>(registry)) {
        entities.push_back({{"guid", std::format("{:016x}", guid.value)},
                            {"name", entity_label(registry, entity)},
                            {"selected", selection.contains(entity)}});
    }
    return CommandResult::success({}, {{"entities", std::move(entities)}});
}

bool coordinate(const json& value, float& out, float min = std::numeric_limits<float>::lowest(),
                float max = std::numeric_limits<float>::max()) {
    if (!value.is_number()) {
        return false;
    }
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < min || number > max) {
        return false;
    }
    out = static_cast<float>(number);
    return true;
}

CommandResult set_camera(OrbitCameraState& orbit, const json& args) {
    if (args.empty()) {
        return CommandResult::invalid_arguments("Expected at least one orbit camera field");
    }
    auto next = orbit;
    if (args.contains("target")) {
        const auto& target = args.at("target");
        if (target.size() != 3 || !coordinate(target.at(0), next.target.x) ||
            !coordinate(target.at(1), next.target.y) || !coordinate(target.at(2), next.target.z)) {
            return CommandResult::invalid_arguments("Expected three finite target coordinates");
        }
    }
    if (args.contains("distance") &&
        !coordinate(args.at("distance"), next.distance, kOrbitMinDistance, kOrbitMaxDistance)) {
        return CommandResult::invalid_arguments("Distance is outside the editor zoom range");
    }
    if (args.contains("pitch") &&
        !coordinate(args.at("pitch"), next.pitch, kOrbitMinPitch, kOrbitMaxPitch)) {
        return CommandResult::invalid_arguments("Pitch is outside the editor orbit range");
    }
    if (args.contains("yaw") && !coordinate(args.at("yaw"), next.yaw)) {
        return CommandResult::invalid_arguments("Expected a finite yaw");
    }
    // A very large target can round away both horizontal offsets. The view
    // direction would then be zero or parallel to the camera's up vector.
    const auto eye = next.position();
    if (eye.x == next.target.x && eye.z == next.target.z) {
        return CommandResult::invalid_arguments("Target is too large for this orbit distance");
    }
    orbit = next;
    return CommandResult::success("Updated orbit camera",
                                  {{"target", {orbit.target.x, orbit.target.y, orbit.target.z}},
                                   {"distance", orbit.distance},
                                   {"yaw", orbit.yaw},
                                   {"pitch", orbit.pitch}});
}

} // namespace

void register_automation_commands(CommandRegistry& commands,
                                  std::function<scene_io::Scene&()> scene,
                                  std::function<EditHistory&()> history, SelectionState& selection,
                                  OrbitCameraState& orbit,
                                  std::function<CommandResult()> frame_selected,
                                  std::function<bool()> interaction_active,
                                  std::function<bool()> playing) {
    const CommandArgument guid{.name = "guid",
                               .type = ArgumentType::String,
                               .required = true,
                               .description = "Entity GUID as 16 lowercase hexadecimal digits."};
    const auto busy = [active = std::move(interaction_active)]() -> std::optional<std::string> {
        if (active()) {
            return "Finish the gizmo drag or brush stroke first";
        }
        return std::nullopt;
    };
    commands.add(Command{.spec = {.name = "entity.query",
                                  .label = "Query Entities",
                                  .description = "List live GUIDs, hierarchy labels and selection.",
                                  .arguments = {}},
                         .disabled_reason = {},
                         .execute = [scene, &selection](const json&) {
                             return query(scene().registry(), selection);
                         }});
    commands.add(Command{
        .spec = {.name = "entity.delete",
                 .label = "Delete Entity",
                 .description = "Delete one entity and promote its children in one undo step.",
                 .arguments = {guid}},
        .disabled_reason = busy,
        .execute = [scene, history = std::move(history), &selection,
                    playing = std::move(playing)](const json& args) {
            auto& current = scene();
            auto& registry = current.registry();
            const auto entity = lookup_command_entity(registry, args);
            if (entity == ecs::kNullEntity) {
                return CommandResult::invalid_arguments("Unknown or invalid entity GUID");
            }
            if (playing() &&
                (registry.has<world::Terrain>(entity) || registry.has<world::Vegetation>(entity))) {
                return CommandResult::refused("Stop Play before deleting terrain or vegetation");
            }
            auto& edits = history();
            edits.finish_interactions(registry);
            if (!edits.erase(current, selection, entity)) {
                return CommandResult::failed("Could not delete the entity");
            }
            return CommandResult::success("Deleted entity", {{"guid", args.at("guid")}});
        }});
    commands.add(Command{
        .spec = {.name = "camera.frame",
                 .label = "Frame Entity",
                 .description = "Select an entity by GUID and frame it in the orbit camera.",
                 .arguments = {guid}},
        .disabled_reason = busy,
        .execute = [scene, &selection, frame = std::move(frame_selected)](const json& args) {
            auto& registry = scene().registry();
            const auto entity = lookup_command_entity(registry, args);
            if (entity == ecs::kNullEntity) {
                return CommandResult::invalid_arguments("Unknown or invalid entity GUID");
            }
            const auto selected = selection.all(registry);
            std::vector<ecs::Entity> prior(selected.begin(), selected.end());
            selection.select(registry, entity);
            auto result = frame();
            if (!result.ok()) {
                selection.select_all(registry, std::move(prior));
            }
            return result;
        }});
    commands.add(
        Command{.spec = {.name = "camera.set",
                         .label = "Set Camera",
                         .description = "Update one or more editor orbit camera fields.",
                         .arguments = {{.name = "target",
                                        .type = ArgumentType::Array,
                                        .description = "World-space [x, y, z]."},
                                       {.name = "distance",
                                        .type = ArgumentType::Number,
                                        .description = "Distance to the target in metres."},
                                       {.name = "yaw",
                                        .type = ArgumentType::Number,
                                        .description = "Yaw in radians."},
                                       {.name = "pitch",
                                        .type = ArgumentType::Number,
                                        .description = "Pitch in radians."}}},
                .disabled_reason = busy,
                .execute = [&orbit](const json& args) { return set_camera(orbit, args); }});
}

} // namespace aurore::editor
