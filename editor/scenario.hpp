#pragma once

#include <aurore/input/actions.hpp>

#include <filesystem>
#include <nlohmann/json.hpp>
#include <vector>

namespace aurore::editor {
struct ScenarioCommand {
    std::string name;
    nlohmann::json args;
};

struct ScenarioFrame {
    std::vector<ScenarioCommand> commands;
    input::ActionState actions;
    bool capture = false;
    bool capture_window = false;
    bool heatmap = false;
    bool cover = false; // the map from above in place of the scene
};

struct Scenario {
    std::filesystem::path out;
    std::vector<ScenarioFrame> frames;
};

[[nodiscard]] Scenario load_scenario(const std::filesystem::path& file,
                                     const std::filesystem::path& out);
} // namespace aurore::editor
