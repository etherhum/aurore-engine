#pragma once

#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <string_view>

namespace aurore::ecs {
class Registry;
struct Entity;
} // namespace aurore::ecs

namespace aurore::scene_io {
class Scene;
}

namespace aurore::editor {

class CommandRegistry;
class EditHistory;

// For registry commands with a required string "guid" argument.
[[nodiscard]] ecs::Entity lookup_command_entity(const ecs::Registry& registry,
                                                const nlohmann::json& arguments);

// Resolve both references at dispatch time: Load, New Scene and Play can replace them.
// The hooks let EditorApp guard brush interactions and resolve assets without UI dependencies here.
void register_entity_commands(CommandRegistry& commands, std::function<scene_io::Scene&()> scene,
                              std::function<EditHistory&()> history,
                              std::function<bool()> playing = {},
                              std::function<bool()> stroke_active = {},
                              std::function<void(std::string_view)> resolve_assets = {});

} // namespace aurore::editor
