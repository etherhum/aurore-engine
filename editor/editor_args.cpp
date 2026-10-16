#include "editor_args.hpp"

#include <stdexcept>
#include <string_view>
#include <system_error>

#include "menu_bar.hpp"

namespace aurore::editor {

namespace {

constexpr std::string_view kProjectFlag = "--project";

} // namespace

const char* editor_usage() noexcept {
    return "usage: aurore_editor [--project <project folder>]";
}

EditorArgs parse_editor_args(std::span<const std::string> args) {
    EditorArgs parsed;
    const auto set_project = [&](std::string_view value) {
        if (parsed.project_dir.has_value()) {
            throw std::invalid_argument("--project was given more than once");
        }
        if (value.empty()) {
            throw std::invalid_argument("--project needs a project folder");
        }
        parsed.project_dir = scene_path_from_text(value);
    };

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        if (arg == kProjectFlag) {
            if (i + 1 >= args.size()) {
                throw std::invalid_argument("--project needs a project folder");
            }
            set_project(args[++i]);
        } else if (arg.starts_with(kProjectFlag) &&
                   arg.substr(kProjectFlag.size()).starts_with('=')) {
            set_project(arg.substr(kProjectFlag.size() + 1));
        } else {
            throw std::invalid_argument("unknown argument '" + std::string(arg) + "'");
        }
    }
    return parsed;
}

std::filesystem::path default_scene_folder(const assets::Project& project) {
    return project.assets_dir() / "Scenes";
}

std::filesystem::path default_scene_path(const assets::Project& project) {
    return default_scene_folder(project) / "editor_scene.json";
}

void ensure_default_scene_folder(const assets::Project& project,
                                 const std::filesystem::path& scene_path) {
    const std::filesystem::path folder = default_scene_folder(project).lexically_normal();
    std::filesystem::path parent = scene_path.parent_path().lexically_normal();
    // A trailing separator makes lexically_normal keep an empty last element; compare without.
    if (parent.filename().empty()) {
        parent = parent.parent_path();
    }
    if (parent != folder) {
        return;
    }
    std::error_code ec;
    if (std::filesystem::is_directory(folder, ec)) {
        return;
    }
    std::filesystem::create_directories(folder);
}

} // namespace aurore::editor
