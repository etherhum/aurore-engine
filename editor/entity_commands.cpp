#include "entity_commands.hpp"

#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/scene_io/scene.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <utility>

#include "command_registry.hpp"
#include "edit_history.hpp"
#include "entity_name.hpp"
#include "vegetation_authoring.hpp"

namespace aurore::editor {

using nlohmann::json;

ecs::Entity lookup_command_entity(const ecs::Registry& registry, const json& arguments) {
    const auto& text = arguments.at("guid").get_ref<const std::string&>();
    if (text.size() != 16 || text.find_first_not_of("0123456789abcdef") != std::string::npos) {
        return ecs::kNullEntity;
    }
    ecs::EntityGuid guid;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), guid.value, 16);
    if (parsed.ec != std::errc{}) {
        return ecs::kNullEntity;
    }
    return registry.find(guid);
}

namespace {
CommandResult get_components(const ecs::Registry& registry, const json& arguments) {
    const auto entity = lookup_command_entity(registry, arguments);
    if (entity == ecs::kNullEntity) {
        return CommandResult::invalid_arguments("Unknown or invalid entity GUID");
    }
    json components = json::object();
    for (const auto& entry : scene_io::component_registry()) {
        if (entry.has(registry, entity)) {
            components[entry.name] = entry.save(registry, entity);
        }
    }
    return CommandResult::success(
        {}, {{"guid", arguments.at("guid")}, {"components", std::move(components)}});
}

// Terrain and Vegetation use binary values in memory. Accept exactly the object
// produced by json::dump() after a text round trip, without narrowing bad bytes.
bool restore_binary(json& value) {
    if (value.is_binary()) {
        return !value.get_binary().has_subtype();
    }
    if (!value.is_object() || value.size() != 2 || !value.contains("bytes") ||
        !value.at("bytes").is_array() || !value.contains("subtype") ||
        !value.at("subtype").is_null()) {
        return false;
    }
    std::vector<std::uint8_t> bytes;
    bytes.reserve(value.at("bytes").size());
    for (const auto& byte : value.at("bytes")) {
        if (!byte.is_number_integer() || byte.get<std::uint64_t>() > 255) {
            return false;
        }
        bytes.push_back(byte.get<std::uint8_t>());
    }
    value = json::binary(std::move(bytes));
    return true;
}

// A file loader can ignore unknown fields or coerce values. A command must not
// silently discard any supplied field. Compare against what the typed value
// would actually save, allowing only the normal rounding to a float.
bool represented(const json& input, const json& saved) {
    if (saved.is_number_float()) {
        if (!input.is_number()) {
            return false;
        }
        const double number = input.get<double>();
        return std::abs(number) <= std::numeric_limits<float>::max() &&
               static_cast<float>(number) == saved.get<float>();
    }
    if (saved.is_number_integer()) {
        return input.is_number_integer() && input == saved;
    }
    if (input.type() != saved.type()) {
        return false;
    }
    if (input.is_object()) {
        for (const auto& [key, value] : input.items()) {
            const auto field = saved.find(key);
            if (field == saved.end() || !represented(value, *field)) {
                return false;
            }
        }
        return true;
    }
    if (input.is_array()) {
        return std::ranges::equal(input, saved, represented);
    }
    return input == saved;
}

// Apply only the validated component. The normal history records also handle
// entity remapping if a later delete is undone.
void commit(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
            ecs::Registry& scratch, ecs::Entity parsed) {
    if (scratch.has<world::Transform>(parsed)) {
        auto& current = registry.get<world::Transform>(entity);
        const auto& next = scratch.get<world::Transform>(parsed);
        history.record_exact_transform(entity, current, next);
        current = next;
    } else if (scratch.has<world::MeshRenderer>(parsed)) {
        auto& current = registry.get<world::MeshRenderer>(entity);
        const auto& next = scratch.get<world::MeshRenderer>(parsed);
        history.record_mesh_renderer(entity, current, next);
        current = next;
    } else if (scratch.has<ecs::Name>(parsed)) {
        const auto& name = scratch.get<ecs::Name>(parsed).value;
        history.record_name(entity, registry.get<ecs::Name>(entity).value, name);
        static_cast<void>(set_entity_name(registry, entity, name));
    } else if (scratch.has<world::Light>(parsed)) {
        auto& current = registry.get<world::Light>(entity);
        const auto& next = scratch.get<world::Light>(parsed);
        history.record_light(entity, current, next);
        current = next;
    } else if (scratch.has<world::MaterialRef>(parsed)) {
        auto& current = registry.get<world::MaterialRef>(entity);
        const auto& next = scratch.get<world::MaterialRef>(parsed);
        history.record_material_assignment(entity, current.material, next.material);
        current = next;
    } else if (scratch.has<world::Terrain>(parsed)) {
        auto& current = registry.get<world::Terrain>(entity);
        auto& next = scratch.get<world::Terrain>(parsed);
        const auto pushes = history.pushes();
        const bool surface = current.spacing != next.spacing ||
                             current.height_scale != next.height_scale ||
                             current.heights != next.heights;
        if (current.heights == next.heights && current.weights == next.weights) {
            history.record_terrain_settings(entity, current, next);
        } else {
            history.record_terrain(entity, current, next);
        }
        current = std::move(next);
        if (surface) {
            resnap_plants(registry, history, pushes);
        }
    } else if (scratch.has<world::Vegetation>(parsed)) {
        auto& current = registry.get<world::Vegetation>(entity);
        auto& next = scratch.get<world::Vegetation>(parsed);
        if (current.instances == next.instances) {
            history.record_vegetation_settings(entity, current, next);
        } else {
            history.record_vegetation(entity, current, next);
        }
        current = std::move(next);
    } else {
        const PhysicsState before = capture_physics(registry, entity);
        const auto replace = [&]<typename T>() {
            if (scratch.has<T>(parsed)) {
                registry.get<T>(entity) = scratch.get<T>(parsed);
            }
        };
        replace.operator()<world::RigidBody>();
        replace.operator()<world::Collider>();
        replace.operator()<world::CharacterController>();
        replace.operator()<world::Camera>();
        replace.operator()<world::Animator>();
        history.record_physics(entity, before, capture_physics(registry, entity));
    }
}

struct EntityEdits {
    std::function<EditHistory&()> history;
    std::function<bool()> playing;
    std::function<void(std::string_view)> resolve_assets;

    CommandResult set(ecs::Registry& registry, const json& arguments) const {
        const auto entity = lookup_command_entity(registry, arguments);
        if (entity == ecs::kNullEntity) {
            return CommandResult::invalid_arguments("Unknown or invalid entity GUID");
        }
        const auto& name = arguments.at("component").get_ref<const std::string&>();
        const auto& types = scene_io::component_registry();
        const auto entry = std::ranges::find(types, name, &scene_io::ComponentTypeEntry::name);
        if (entry == types.end() || !entry->has(registry, entity)) {
            return CommandResult::invalid_arguments("Unknown or absent component: " + name);
        }
        if ((name == "Terrain" || name == "Vegetation") && playing && playing()) {
            return CommandResult::refused("Stop Play before editing " + name);
        }
        const auto& value = arguments.at("value");
        json candidate = entry->save(registry, entity);
        if (value.empty() || value.type() != candidate.type()) {
            return CommandResult::invalid_arguments("Expected a nonempty value for " + name);
        }
        if (value.is_object()) {
            // Switching collider shape also switches its dimension field.
            if (name == "Collider" && value.contains("shape") &&
                value.at("shape") != candidate.at("shape")) {
                candidate.erase("radius");
                candidate.erase("half_extents");
            }
            for (const auto& [key, field] : value.items()) {
                const bool binary = candidate.contains(key) && candidate.at(key).is_binary();
                candidate[key] = field;
                if (binary && !restore_binary(candidate[key])) {
                    return CommandResult::invalid_arguments("Invalid binary data for " + key);
                }
            }
        } else {
            candidate = value;
        }

        // The two original ADL loaders convert arithmetic types directly. Guard
        // narrowing before they see a floating-point index or oversized coordinate.
        if (name == "MeshRenderer") {
            const auto& index = candidate.at("first_index");
            if (!index.is_number_integer() ||
                index.get<std::uint64_t>() > std::numeric_limits<std::uint32_t>::max()) {
                return CommandResult::invalid_arguments("Expected a uint32 first_index");
            }
        }
        if (name == "Transform") {
            for (const char* key : {"position", "rotation", "scale"}) {
                const auto& parts = candidate.at(key);
                // The scene loader indexes each coordinate with at(). Reject
                // malformed lengths before entering its exception path.
                const auto expected = std::string_view(key) == "rotation" ? 4U : 3U;
                if (parts.size() != expected) {
                    return CommandResult::invalid_arguments(
                        std::string("Invalid Transform vector length: ") + key);
                }
                if (!parts.is_array() || !std::ranges::all_of(parts, [](const json& part) {
                        return part.is_number() &&
                               std::abs(part.get<double>()) <= std::numeric_limits<float>::max();
                    })) {
                    return CommandResult::invalid_arguments(
                        "Expected finite Transform coordinates");
                }
            }
        }
        ecs::Registry scratch;
        const auto parsed = scratch.create();
        try {
            entry->load(scratch, parsed, candidate);
        } catch (const std::exception& error) {
            return CommandResult::invalid_arguments(name + ": " + error.what());
        }
        if (!entry->has(scratch, parsed) || !represented(candidate, entry->save(scratch, parsed))) {
            return CommandResult::invalid_arguments("Invalid or unknown field in " + name);
        }
        if (scratch.has<world::Transform>(parsed)) {
            const auto& rotation = scratch.get<world::Transform>(parsed).rotation;
            if (std::abs(glm::dot(rotation, rotation) - 1.0F) > 1.0e-4F) {
                return CommandResult::invalid_arguments(
                    "Transform rotation must be a unit quaternion");
            }
        }
        auto& edits = history();
        edits.finish_interactions(registry);
        const auto pushes = edits.pushes();
        commit(registry, entity, edits, scratch, parsed);
        const bool changed = edits.pushes() != pushes;
        if (changed && resolve_assets) {
            resolve_assets(name);
        }
        return CommandResult::success(name + (changed ? " updated" : " unchanged"),
                                      {{"changed", changed}});
    }
};

} // namespace

void register_entity_commands(CommandRegistry& commands, std::function<scene_io::Scene&()> scene,
                              std::function<EditHistory&()> history, std::function<bool()> playing,
                              std::function<bool()> stroke_active,
                              std::function<void(std::string_view)> resolve_assets) {
    const CommandArgument guid{.name = "guid",
                               .type = ArgumentType::String,
                               .required = true,
                               .description = "Entity GUID as 16 lowercase hexadecimal digits."};
    commands.add(Command{
        .spec = {.name = "entity.get",
                 .label = "Get Entity",
                 .description = "Read all serialized components of a live entity.",
                 .arguments = {guid}},
        .disabled_reason = {},
        .execute = [scene](const json& args) { return get_components(scene().registry(), args); }});
    commands.add(
        Command{.spec = {.name = "entity.set",
                         .label = "Set Component",
                         .description = "Edit one existing component in one undo step.",
                         .arguments = {guid,
                                       {.name = "component",
                                        .type = ArgumentType::String,
                                        .required = true,
                                        .description = "Case-sensitive scene component name."},
                                       {.name = "value",
                                        .type = ArgumentType::ObjectOrString,
                                        .required = true,
                                        .description =
                                            "Top-level fields to replace, or a string for Name."}}},
                // Finishing a stroke can re-snap plants or even stop Play and
                // replace the scene. Never dispatch against a pending stroke.
                .disabled_reason = [stroke_active =
                                        std::move(stroke_active)]() -> std::optional<std::string> {
                    if (stroke_active && stroke_active()) {
                        return "Finish the brush stroke before editing a component";
                    }
                    return std::nullopt;
                },
                .execute = [scene, edits = EntityEdits{std::move(history), std::move(playing),
                                                       std::move(resolve_assets)}](
                               const json& args) { return edits.set(scene().registry(), args); }});
}

} // namespace aurore::editor
