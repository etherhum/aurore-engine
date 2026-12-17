#pragma once

// The editor's command registry (0041:T003, ADR-0040 Decision 6, spec 0041 R3). Every menu item,
// shortcut and panel button that acts on the editor runs a named command through one registry:
// a name, a JSON argument schema, an `enabled` check that says why a command cannot run, and an
// `execute` that returns one CommandResult. The automation endpoint (M41) dispatches through the
// same registry. ImGui-free and CPU-tested.

#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::editor {

enum class CommandStatus : std::uint8_t {
    // The command ran; `message` and `data` describe what it did.
    Ok,
    // The user closed a dialog the command opened; nothing changed.
    Cancelled,
    // The editor state does not allow the command now (disabled, or refused in Play); nothing
    // changed and `message` says why.
    Refused,
    // The arguments do not match the command's schema; nothing ran.
    InvalidArguments,
    // No command has this name; nothing ran.
    UnknownCommand,
    // The command ran and failed; `message` says why.
    Failed,
};

// "ok", "cancelled", "refused", "invalid_arguments", "unknown_command", "failed".
[[nodiscard]] const char* command_status_name(CommandStatus status) noexcept;

// The one result every command returns. `data` is a JSON object (empty when the command has
// nothing to add); its members are documented per command.
struct CommandResult {
    CommandStatus status = CommandStatus::Ok;
    std::string message;
    nlohmann::json data = nlohmann::json::object();

    [[nodiscard]] bool ok() const noexcept {
        return status == CommandStatus::Ok;
    }

    [[nodiscard]] static CommandResult success(std::string message = {},
                                               nlohmann::json data = nlohmann::json::object());
    [[nodiscard]] static CommandResult cancelled(std::string message = {});
    [[nodiscard]] static CommandResult refused(std::string message);
    [[nodiscard]] static CommandResult failed(std::string message);
    [[nodiscard]] static CommandResult invalid_arguments(std::string message);
};

// {"status": "<name>", "message": "...", "data": {...}}.
[[nodiscard]] nlohmann::json to_json(const CommandResult& result);

// A command argument's JSON type. Path is a UTF-8 string naming a file.
enum class ArgumentType : std::uint8_t {
    String,
    Path,
    Integer,
    Number,
    Boolean,
    ObjectOrString,
    Array
};

struct CommandArgument {
    std::string name;
    ArgumentType type = ArgumentType::String;
    bool required = false;
    std::string description;
};

// What a command is, independent of the editor state: its stable name (lowercase words and
// digits separated by '.' or '_', such as "edit.undo"), the label a menu shows, a one-line
// description and its arguments.
struct CommandSpec {
    std::string name;
    std::string label;
    std::string description;
    std::vector<CommandArgument> arguments;
};

struct Command {
    CommandSpec spec;
    // Why the command cannot run now; nullopt when it can. An empty function means always
    // enabled.
    std::function<std::optional<std::string>()> disabled_reason;
    // Runs the command with arguments already validated against `spec` (a JSON object).
    std::function<CommandResult(const nlohmann::json& arguments)> execute;
};

// The JSON Schema (draft 2020-12) of a command's arguments: an object whose properties are the
// arguments, `required` listing the required ones, and no other property. A Path argument is a
// string with "format": "path".
[[nodiscard]] nlohmann::json argument_schema(const CommandSpec& spec);

// Checks `arguments` against `spec`: a JSON object (null counts as an empty object) with every
// required argument, only known arguments and each of the declared type. Returns the first
// problem, or nullopt when the arguments are valid.
[[nodiscard]] std::optional<std::string> validate_arguments(const CommandSpec& spec,
                                                            const nlohmann::json& arguments);

class CommandRegistry {
public:
    CommandRegistry() = default;
    // Commands may capture the registry (commands.list does): it never moves.
    CommandRegistry(const CommandRegistry&) = delete;
    CommandRegistry& operator=(const CommandRegistry&) = delete;
    CommandRegistry(CommandRegistry&&) = delete;
    CommandRegistry& operator=(CommandRegistry&&) = delete;
    ~CommandRegistry() = default;

    // Adds a command. Throws std::invalid_argument for a malformed or duplicate name, a missing
    // `execute`, or an empty or duplicate argument name.
    void add(Command command);

    [[nodiscard]] const CommandSpec* find(std::string_view name) const;
    // Every command's spec, in registration order.
    [[nodiscard]] std::vector<const CommandSpec*> list() const;
    // Why `name` cannot run now; nullopt when it can. An unknown name has a reason too.
    [[nodiscard]] std::optional<std::string> disabled_reason(std::string_view name) const;

    // Validates the arguments, checks `enabled`, then executes. An exception from `execute`
    // becomes a Failed result. Unknown names, invalid arguments and disabled commands return
    // UnknownCommand, InvalidArguments and Refused without running anything.
    [[nodiscard]] CommandResult
    run(std::string_view name, const nlohmann::json& arguments = nlohmann::json::object()) const;

    // [{"name", "label", "description", "enabled", "disabled_reason" (when disabled),
    //   "arguments": <argument_schema>}], in registration order.
    [[nodiscard]] nlohmann::json describe() const;

private:
    [[nodiscard]] const Command* find_command(std::string_view name) const;

    std::vector<Command> commands_;
};

// Adds "commands.list": no arguments; its data is {"commands": registry.describe()}.
void add_list_command(CommandRegistry& registry);

} // namespace aurore::editor
