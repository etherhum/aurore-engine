#include "command_registry.hpp"

#include <algorithm>
#include <exception>
#include <format>
#include <stdexcept>
#include <utility>

namespace aurore::editor {

namespace {

// Lowercase words and digits joined by '.' or '_': "edit.undo", "create.point_light".
bool valid_command_name(std::string_view name) {
    if (name.empty() || name.front() == '.' || name.back() == '.') {
        return false;
    }
    char previous = '\0';
    for (const char c : name) {
        const bool word = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!word && c != '.') {
            return false;
        }
        if (c == '.' && previous == '.') {
            return false;
        }
        previous = c;
    }
    return true;
}

nlohmann::json schema_type(ArgumentType type) {
    switch (type) {
    case ArgumentType::String:
    case ArgumentType::Path:
        return "string";
    case ArgumentType::Integer:
        return "integer";
    case ArgumentType::Number:
        return "number";
    case ArgumentType::Boolean:
        return "boolean";
    case ArgumentType::Array:
        return "array";
    case ArgumentType::ObjectOrString:
        return nlohmann::json::array({"object", "string"});
    }
    return "string";
}

const char* type_phrase(ArgumentType type) noexcept {
    switch (type) {
    case ArgumentType::String:
        return "a string";
    case ArgumentType::Path:
        return "a path string";
    case ArgumentType::Integer:
        return "an integer";
    case ArgumentType::Number:
        return "a number";
    case ArgumentType::Boolean:
        return "a boolean";
    case ArgumentType::Array:
        return "an array";
    case ArgumentType::ObjectOrString:
        return "an object or a string";
    }
    return "a string";
}

bool matches_type(const nlohmann::json& value, ArgumentType type) {
    switch (type) {
    case ArgumentType::String:
        return value.is_string();
    case ArgumentType::Path:
        // JSON can encode an embedded NUL that would truncate a native path.
        return value.is_string() && !value.get_ref<const std::string&>().contains('\0');
    case ArgumentType::Integer:
        return value.is_number_integer();
    case ArgumentType::Number:
        return value.is_number();
    case ArgumentType::Boolean:
        return value.is_boolean();
    case ArgumentType::Array:
        return value.is_array();
    case ArgumentType::ObjectOrString:
        return value.is_object() || value.is_string();
    }
    return false;
}

} // namespace

const char* command_status_name(CommandStatus status) noexcept {
    switch (status) {
    case CommandStatus::Ok:
        return "ok";
    case CommandStatus::Cancelled:
        return "cancelled";
    case CommandStatus::Refused:
        return "refused";
    case CommandStatus::InvalidArguments:
        return "invalid_arguments";
    case CommandStatus::UnknownCommand:
        return "unknown_command";
    case CommandStatus::Failed:
        return "failed";
    }
    return "failed";
}

CommandResult CommandResult::success(std::string message, nlohmann::json data) {
    return CommandResult{
        .status = CommandStatus::Ok, .message = std::move(message), .data = std::move(data)};
}

CommandResult CommandResult::cancelled(std::string message) {
    return CommandResult{.status = CommandStatus::Cancelled, .message = std::move(message)};
}

CommandResult CommandResult::refused(std::string message) {
    return CommandResult{.status = CommandStatus::Refused, .message = std::move(message)};
}

CommandResult CommandResult::failed(std::string message) {
    return CommandResult{.status = CommandStatus::Failed, .message = std::move(message)};
}

CommandResult CommandResult::invalid_arguments(std::string message) {
    return CommandResult{.status = CommandStatus::InvalidArguments, .message = std::move(message)};
}

nlohmann::json to_json(const CommandResult& result) {
    return nlohmann::json{{"status", command_status_name(result.status)},
                          {"message", result.message},
                          {"data", result.data}};
}

nlohmann::json argument_schema(const CommandSpec& spec) {
    nlohmann::json properties = nlohmann::json::object();
    nlohmann::json required = nlohmann::json::array();
    for (const CommandArgument& argument : spec.arguments) {
        nlohmann::json property{{"type", schema_type(argument.type)}};
        if (argument.type == ArgumentType::Path) {
            property["format"] = "path";
        }
        if (!argument.description.empty()) {
            property["description"] = argument.description;
        }
        properties[argument.name] = std::move(property);
        if (argument.required) {
            required.push_back(argument.name);
        }
    }
    return nlohmann::json{{"$schema", "https://json-schema.org/draft/2020-12/schema"},
                          {"type", "object"},
                          {"properties", std::move(properties)},
                          {"required", std::move(required)},
                          {"additionalProperties", false}};
}

std::optional<std::string> validate_arguments(const CommandSpec& spec,
                                              const nlohmann::json& arguments) {
    if (arguments.is_null()) {
        for (const CommandArgument& argument : spec.arguments) {
            if (argument.required) {
                return "missing required argument '" + argument.name + "'";
            }
        }
        return std::nullopt;
    }
    if (!arguments.is_object()) {
        return std::string("arguments must be a JSON object");
    }
    for (const auto& [key, value] : arguments.items()) {
        const auto declared =
            std::ranges::find(spec.arguments, key, [](const CommandArgument& argument) {
                return std::string_view(argument.name);
            });
        if (declared == spec.arguments.end()) {
            return "unknown argument '" + key + "'";
        }
        if (!matches_type(value, declared->type)) {
            return "argument '" + key + "' must be " + type_phrase(declared->type);
        }
    }
    for (const CommandArgument& argument : spec.arguments) {
        if (argument.required && !arguments.contains(argument.name)) {
            return "missing required argument '" + argument.name + "'";
        }
    }
    return std::nullopt;
}

void CommandRegistry::add(Command command) {
    const std::string& name = command.spec.name;
    if (!valid_command_name(name)) {
        throw std::invalid_argument("invalid command name '" + name + "'");
    }
    if (find_command(name) != nullptr) {
        throw std::invalid_argument("duplicate command '" + name + "'");
    }
    if (!command.execute) {
        throw std::invalid_argument("command '" + name + "' has no execute");
    }
    for (std::size_t i = 0; i < command.spec.arguments.size(); ++i) {
        const std::string& argument = command.spec.arguments[i].name;
        if (argument.empty()) {
            throw std::invalid_argument("command '" + name + "' has an unnamed argument");
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (command.spec.arguments[j].name == argument) {
                throw std::invalid_argument(
                    std::format("command '{}' declares argument '{}' twice", name, argument));
            }
        }
    }
    commands_.push_back(std::move(command));
}

const Command* CommandRegistry::find_command(std::string_view name) const {
    const auto found = std::ranges::find(commands_, name, [](const Command& command) {
        return std::string_view(command.spec.name);
    });
    return found == commands_.end() ? nullptr : &*found;
}

const CommandSpec* CommandRegistry::find(std::string_view name) const {
    const Command* command = find_command(name);
    return command == nullptr ? nullptr : &command->spec;
}

std::vector<const CommandSpec*> CommandRegistry::list() const {
    std::vector<const CommandSpec*> specs;
    specs.reserve(commands_.size());
    for (const Command& command : commands_) {
        specs.push_back(&command.spec);
    }
    return specs;
}

std::optional<std::string> CommandRegistry::disabled_reason(std::string_view name) const {
    const Command* command = find_command(name);
    if (command == nullptr) {
        return "unknown command '" + std::string(name) + "'";
    }
    if (!command->disabled_reason) {
        return std::nullopt;
    }
    return command->disabled_reason();
}

CommandResult CommandRegistry::run(std::string_view name, const nlohmann::json& arguments) const {
    const Command* command = find_command(name);
    if (command == nullptr) {
        return CommandResult{.status = CommandStatus::UnknownCommand,
                             .message = "Unknown command '" + std::string(name) + "'"};
    }
    if (const std::optional<std::string> problem = validate_arguments(command->spec, arguments)) {
        return CommandResult::invalid_arguments(command->spec.name + ": " + *problem);
    }
    if (command->disabled_reason) {
        if (std::optional<std::string> reason = command->disabled_reason()) {
            return CommandResult::refused(std::move(*reason));
        }
    }
    const nlohmann::json& object = arguments.is_null() ? nlohmann::json::object() : arguments;
    try {
        return command->execute(object);
    } catch (const std::exception& ex) {
        return CommandResult::failed(command->spec.name + " failed: " + ex.what());
    }
}

nlohmann::json CommandRegistry::describe() const {
    nlohmann::json commands = nlohmann::json::array();
    for (const Command& command : commands_) {
        nlohmann::json entry{{"name", command.spec.name},
                             {"label", command.spec.label},
                             {"description", command.spec.description}};
        const std::optional<std::string> reason =
            command.disabled_reason ? command.disabled_reason() : std::nullopt;
        entry["enabled"] = !reason.has_value();
        if (reason.has_value()) {
            entry["disabled_reason"] = *reason;
        }
        entry["arguments"] = argument_schema(command.spec);
        commands.push_back(std::move(entry));
    }
    return commands;
}

void add_list_command(CommandRegistry& registry) {
    registry.add(Command{
        .spec = {.name = "commands.list",
                 .label = "List Commands",
                 .description = "Lists every command with its argument schema and whether it "
                                "can run now.",
                 .arguments = {}},
        .disabled_reason = {},
        .execute =
            [&registry](const nlohmann::json&) {
                nlohmann::json commands = registry.describe();
                const std::size_t count = commands.size();
                return CommandResult::success(std::to_string(count) + " commands",
                                              nlohmann::json{{"commands", std::move(commands)}});
            },
    });
}

} // namespace aurore::editor
