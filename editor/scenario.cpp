#include "scenario.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string_view>

#include "automation_rpc.hpp"

namespace aurore::editor {
namespace {
using Json = nlohmann::json;

void fields(const Json& object, std::initializer_list<std::string_view> allowed) {
    if (!object.is_object()) {
        throw std::invalid_argument("expected a scenario object");
    }
    for (const auto& item : object.items()) {
        if (std::ranges::find(allowed, item.key()) == allowed.end()) {
            throw std::invalid_argument("unknown scenario field: " + item.key());
        }
    }
}

input::Axis2 axis(const Json& value) {
    if (!value.is_array() || value.size() != 2 || !value[0].is_number() || !value[1].is_number()) {
        throw std::invalid_argument("expected [x,y]");
    }
    input::Axis2 result{value[0].get<float>(), value[1].get<float>()};
    if (!std::isfinite(result.x) || !std::isfinite(result.y)) {
        throw std::invalid_argument("axis out of range");
    }
    return result;
}

ScenarioCommand parse_command(const Json& entry) {
    fields(entry, {"name", "args"});
    ScenarioCommand command{entry.at("name").get<std::string>(),
                            entry.value("args", Json::object())};
    const auto& name = command.name;
    if (!command.args.is_object() || is_capture_command(name) || name == "file.quit") {
        throw std::invalid_argument("invalid scenario command: " + name);
    }
    if ((name == "file.load_scene" || name == "file.save_scene_as" || name == "file.import_mesh" ||
         name == "file.import_environment") &&
        !command.args.contains("path")) {
        throw std::invalid_argument(name + " requires an explicit path");
    }
    return command;
}
} // namespace

Scenario load_scenario(const std::filesystem::path& file, const std::filesystem::path& out) {
    if (std::filesystem::file_size(file) > 1024 * 1024) {
        throw std::invalid_argument("scenario exceeds 1 MiB");
    }
    std::ifstream stream(file, std::ios::binary);
    const auto entries = Json::parse(stream, [](int depth, Json::parse_event_t, Json&) {
        if (depth > 64) {
            throw std::invalid_argument("scenario nesting exceeds 64");
        }
        return true;
    });
    if (!entries.is_array() || entries.empty()) {
        throw std::invalid_argument("expected a nonempty array of scenario frames");
    }
    Scenario scenario{out, {}};
    for (const auto& entry : entries) {
        fields(entry,
               {"frame", "commands", "input", "capture", "capture_window", "heatmap", "cover"});
        const auto& index = entry.at("frame");
        if (!index.is_number_unsigned() || index >= 36000 || index < scenario.frames.size()) {
            throw std::invalid_argument("frame numbers must increase within [0,35999]");
        }
        scenario.frames.resize(index.get<std::size_t>() + 1);
        auto& frame = scenario.frames.back();
        frame.capture = entry.value("capture", false);
        frame.capture_window = entry.value("capture_window", false);
        frame.heatmap = entry.value("heatmap", false);
        frame.cover = entry.value("cover", false);
        if (entry.contains("commands")) {
            const auto& commands = entry.at("commands");
            if (!commands.is_array()) {
                throw std::invalid_argument("commands must be an array");
            }
            for (const auto& command : commands) {
                frame.commands.push_back(parse_command(command));
            }
        }
        const auto actions = entry.value("input", Json::object());
        fields(actions, {"move", "look", "jump", "run"});
        auto& state = frame.actions;
        if (actions.contains("move")) {
            state.move = axis(actions.at("move"));
            if (std::hypot(state.move.x, state.move.y) > 1.0F) {
                throw std::invalid_argument("move length exceeds one");
            }
        }
        if (actions.contains("look")) {
            state.look = axis(actions.at("look"));
        }
        state.jump.held = actions.value("jump", false);
        state.run = actions.value("run", false);
    }
    bool held = false;
    for (auto& frame : scenario.frames) {
        auto& jump = frame.actions.jump;
        jump.pressed = jump.held && !held;
        jump.released = !jump.held && held;
        held = jump.held;
    }
    return scenario;
}
} // namespace aurore::editor
