#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "../editor/command_registry.hpp"

using aurore::editor::add_list_command;
using aurore::editor::argument_schema;
using aurore::editor::ArgumentType;
using aurore::editor::Command;
using aurore::editor::command_status_name;
using aurore::editor::CommandArgument;
using aurore::editor::CommandRegistry;
using aurore::editor::CommandResult;
using aurore::editor::CommandSpec;
using aurore::editor::CommandStatus;
using aurore::editor::to_json;
using aurore::editor::validate_arguments;
using nlohmann::json;

namespace {

// A command that records each run's arguments and returns `result`.
Command recording_command(std::string name, std::vector<json>& runs,
                          std::vector<CommandArgument> arguments = {},
                          CommandResult result = CommandResult::success("done")) {
    return Command{
        .spec = {.name = std::move(name),
                 .label = "Label",
                 .description = "Does a thing.",
                 .arguments = std::move(arguments)},
        .disabled_reason = {},
        .execute =
            [&runs, result](const json& arguments) {
                runs.push_back(arguments);
                return result;
            },
    };
}

CommandSpec typed_spec() {
    return CommandSpec{
        .name = "test.typed",
        .label = "Typed",
        .description = "Every argument type.",
        .arguments = {
            {.name = "text", .type = ArgumentType::String, .required = true, .description = "t"},
            {.name = "file", .type = ArgumentType::Path, .required = false, .description = "f"},
            {.name = "count", .type = ArgumentType::Integer, .required = false, .description = ""},
            {.name = "scale", .type = ArgumentType::Number, .required = false, .description = ""},
            {.name = "on", .type = ArgumentType::Boolean, .required = false, .description = ""},
        }};
}

} // namespace

TEST_CASE("The registry keeps commands in registration order and finds them by name",
          "[editor][commands]") {
    std::vector<json> runs;
    CommandRegistry registry;
    registry.add(recording_command("edit.undo", runs));
    registry.add(recording_command("create.point_light", runs));

    const auto specs = registry.list();
    REQUIRE(specs.size() == 2);
    CHECK(specs[0]->name == "edit.undo");
    CHECK(specs[1]->name == "create.point_light");
    REQUIRE(registry.find("create.point_light") != nullptr);
    CHECK(registry.find("create.point_light")->label == "Label");
    CHECK(registry.find("edit.redo") == nullptr);
}

TEST_CASE("The registry refuses malformed and duplicate commands", "[editor][commands]") {
    std::vector<json> runs;
    CommandRegistry registry;
    registry.add(recording_command("edit.undo", runs));

    CHECK_THROWS_AS(registry.add(recording_command("edit.undo", runs)), std::invalid_argument);
    for (const char* bad : {"", "Edit.Undo", "edit..undo", ".edit", "edit.", "edit undo", "é"}) {
        CHECK_THROWS_AS(registry.add(recording_command(bad, runs)), std::invalid_argument);
    }
    Command no_execute = recording_command("edit.redo", runs);
    no_execute.execute = {};
    CHECK_THROWS_AS(registry.add(std::move(no_execute)), std::invalid_argument);
    CHECK_THROWS_AS(
        registry.add(recording_command(
            "file.open", runs,
            {{.name = "path", .type = ArgumentType::Path, .required = false, .description = ""},
             {.name = "path",
              .type = ArgumentType::String,
              .required = false,
              .description = ""}})),
        std::invalid_argument);
    CHECK_THROWS_AS(
        registry.add(recording_command(
            "file.open", runs,
            {{.name = "", .type = ArgumentType::String, .required = false, .description = ""}})),
        std::invalid_argument);
    CHECK(registry.list().size() == 1);
}

TEST_CASE("Running a command validates its arguments before it runs", "[editor][commands]") {
    std::vector<json> runs;
    CommandRegistry registry;
    Command command = recording_command("test.typed", runs);
    command.spec = typed_spec();
    registry.add(std::move(command));

    SECTION("valid arguments reach execute unchanged") {
        const json arguments = {
            {"text", "a"}, {"file", "C:/x.json"}, {"count", 3}, {"scale", 0.5}, {"on", true}};
        const CommandResult result = registry.run("test.typed", arguments);
        CHECK(result.ok());
        CHECK(result.message == "done");
        REQUIRE(runs.size() == 1);
        CHECK(runs[0] == arguments);
    }
    SECTION("an integer is a valid number") {
        CHECK(registry.run("test.typed", {{"text", "a"}, {"scale", 2}}).ok());
    }
    SECTION("each problem is refused without running") {
        const std::vector<std::pair<json, std::string>> cases = {
            {json::array({1}), "arguments must be a JSON object"},
            {json::object(), "missing required argument 'text'"},
            {json(nullptr), "missing required argument 'text'"},
            {{{"text", "a"}, {"extra", 1}}, "unknown argument 'extra'"},
            {{{"text", 7}}, "argument 'text' must be a string"},
            {{{"text", "a"}, {"file", false}}, "argument 'file' must be a path string"},
            {{{"text", "a"}, {"file", std::string("a\0b", 3)}},
             "argument 'file' must be a path string"},
            {{{"text", "a"}, {"count", 1.5}}, "argument 'count' must be an integer"},
            {{{"text", "a"}, {"scale", "big"}}, "argument 'scale' must be a number"},
            {{{"text", "a"}, {"on", 1}}, "argument 'on' must be a boolean"},
        };
        for (const auto& [arguments, problem] : cases) {
            const CommandResult result = registry.run("test.typed", arguments);
            CHECK(result.status == CommandStatus::InvalidArguments);
            CHECK(result.message == "test.typed: " + problem);
            CHECK(validate_arguments(typed_spec(), arguments) == problem);
        }
        CHECK(runs.empty());
    }
}

TEST_CASE("A command without arguments accepts null or an empty object", "[editor][commands]") {
    std::vector<json> runs;
    CommandRegistry registry;
    registry.add(recording_command("edit.undo", runs));

    CHECK(registry.run("edit.undo").ok());
    CHECK(registry.run("edit.undo", json(nullptr)).ok());
    REQUIRE(runs.size() == 2);
    CHECK(runs[1] == json::object());
    CHECK(registry.run("edit.undo", {{"path", "x"}}).status == CommandStatus::InvalidArguments);
}

TEST_CASE("An unknown command runs nothing and says so", "[editor][commands]") {
    const CommandRegistry registry;
    const CommandResult result = registry.run("edit.nothing");
    CHECK(result.status == CommandStatus::UnknownCommand);
    CHECK(result.message == "Unknown command 'edit.nothing'");
    CHECK(registry.disabled_reason("edit.nothing") == "unknown command 'edit.nothing'");
}

TEST_CASE("A disabled command reports why and runs nothing", "[editor][commands]") {
    std::vector<json> runs;
    std::optional<std::string> reason = "nothing to undo";
    CommandRegistry registry;
    Command command = recording_command("edit.undo", runs);
    command.disabled_reason = [&reason] { return reason; };
    registry.add(std::move(command));

    CHECK(registry.disabled_reason("edit.undo") == "nothing to undo");
    const CommandResult refused = registry.run("edit.undo");
    CHECK(refused.status == CommandStatus::Refused);
    CHECK(refused.message == "nothing to undo");
    CHECK(runs.empty());

    const json described = registry.describe();
    REQUIRE(described.size() == 1);
    CHECK(described[0]["enabled"] == false);
    CHECK(described[0]["disabled_reason"] == "nothing to undo");

    reason.reset();
    CHECK_FALSE(registry.disabled_reason("edit.undo").has_value());
    CHECK(registry.run("edit.undo").ok());
    CHECK(runs.size() == 1);
    CHECK(registry.describe()[0]["enabled"] == true);
    CHECK_FALSE(registry.describe()[0].contains("disabled_reason"));
}

TEST_CASE("The command's own result is returned, and an exception becomes Failed",
          "[editor][commands]") {
    std::vector<json> runs;
    CommandRegistry registry;
    registry.add(
        recording_command("file.import_mesh", runs, {}, CommandResult::failed("not a glTF file")));
    registry.add(Command{
        .spec = {.name = "file.broken", .label = "", .description = "", .arguments = {}},
        .disabled_reason = {},
        .execute = [](const json&) -> CommandResult { throw std::runtime_error("disk full"); }});

    const CommandResult failed = registry.run("file.import_mesh");
    CHECK(failed.status == CommandStatus::Failed);
    CHECK(failed.message == "not a glTF file");

    const CommandResult thrown = registry.run("file.broken");
    CHECK(thrown.status == CommandStatus::Failed);
    CHECK(thrown.message == "file.broken failed: disk full");
}

TEST_CASE("The argument schema is a closed JSON Schema object", "[editor][commands]") {
    const json schema = argument_schema(typed_spec());
    CHECK(schema["$schema"] == "https://json-schema.org/draft/2020-12/schema");
    CHECK(schema["type"] == "object");
    CHECK(schema["additionalProperties"] == false);
    CHECK(schema["required"] == json::array({"text"}));
    CHECK(schema["properties"]["text"] == json{{"type", "string"}, {"description", "t"}});
    CHECK(schema["properties"]["file"] ==
          json{{"type", "string"}, {"format", "path"}, {"description", "f"}});
    CHECK(schema["properties"]["count"] == json{{"type", "integer"}});
    CHECK(schema["properties"]["scale"] == json{{"type", "number"}});
    CHECK(schema["properties"]["on"] == json{{"type", "boolean"}});

    const json empty = argument_schema(
        CommandSpec{.name = "edit.undo", .label = "Undo", .description = "", .arguments = {}});
    CHECK(empty["properties"] == json::object());
    CHECK(empty["required"] == json::array());
}

TEST_CASE("A result serializes with its status name, message and data", "[editor][commands]") {
    CHECK(std::string(command_status_name(CommandStatus::Ok)) == "ok");
    CHECK(std::string(command_status_name(CommandStatus::Cancelled)) == "cancelled");
    CHECK(std::string(command_status_name(CommandStatus::Refused)) == "refused");
    CHECK(std::string(command_status_name(CommandStatus::InvalidArguments)) == "invalid_arguments");
    CHECK(std::string(command_status_name(CommandStatus::UnknownCommand)) == "unknown_command");
    CHECK(std::string(command_status_name(CommandStatus::Failed)) == "failed");

    const CommandResult result =
        CommandResult::success("Created entity 3:0", json{{"entity", {{"index", 3}}}});
    CHECK(to_json(result) == json{{"status", "ok"},
                                  {"message", "Created entity 3:0"},
                                  {"data", {{"entity", {{"index", 3}}}}}});
    CHECK(to_json(CommandResult::cancelled())["data"] == json::object());
}

TEST_CASE("commands.list lists every command with its schema", "[editor][commands]") {
    std::vector<json> runs;
    CommandRegistry registry;
    registry.add(recording_command("edit.undo", runs));
    Command typed = recording_command("test.typed", runs);
    typed.spec = typed_spec();
    registry.add(std::move(typed));
    add_list_command(registry);

    const CommandResult listed = registry.run("commands.list");
    REQUIRE(listed.ok());
    CHECK(listed.message == "3 commands");
    const json& commands = listed.data["commands"];
    REQUIRE(commands.size() == 3);
    CHECK(commands[0]["name"] == "edit.undo");
    CHECK(commands[0]["label"] == "Label");
    CHECK(commands[0]["description"] == "Does a thing.");
    CHECK(commands[0]["enabled"] == true);
    CHECK(commands[1]["arguments"] == argument_schema(typed_spec()));
    CHECK(commands[2]["name"] == "commands.list");
    CHECK(runs.empty());
}
