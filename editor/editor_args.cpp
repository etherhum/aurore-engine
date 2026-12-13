#include "editor_args.hpp"

#include <array>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "menu_bar.hpp"

namespace aurore::editor {

namespace {

// A flag and what its value names, for the messages.
struct Flag {
    std::string_view name;
    std::string_view value;
    std::optional<std::filesystem::path> EditorArgs::* member;
};

constexpr std::array<Flag, 3> kFlags = {{
    {.name = "--project", .value = "a project folder", .member = &EditorArgs::project_dir},
    {.name = "--scene", .value = "a scene file", .member = &EditorArgs::scene},
    {.name = "--log-file", .value = "a log file", .member = &EditorArgs::log_file},
}};

void set_flag(EditorArgs& parsed, const Flag& flag, std::string_view value) {
    std::optional<std::filesystem::path>& target = parsed.*flag.member;
    if (target.has_value()) {
        throw std::invalid_argument(std::format("{} was given more than once", flag.name));
    }
    if (value.empty()) {
        throw std::invalid_argument(std::format("{} needs {}", flag.name, flag.value));
    }
    target = scene_path_from_text(value);
}

} // namespace

const char* editor_usage() noexcept {
    return "usage: aurore_editor [--project <project folder>] [--scene <scene file>] "
           "[--log-file <log file>]";
}

EditorArgs parse_editor_args(std::span<const std::string> args) {
    EditorArgs parsed;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        const Flag* matched = nullptr;
        for (const Flag& flag : kFlags) {
            if (arg == flag.name) {
                if (i + 1 >= args.size()) {
                    throw std::invalid_argument(std::format("{} needs {}", flag.name, flag.value));
                }
                set_flag(parsed, flag, args[++i]);
                matched = &flag;
                break;
            }
            if (arg.starts_with(flag.name) && arg.substr(flag.name.size()).starts_with('=')) {
                set_flag(parsed, flag, arg.substr(flag.name.size() + 1));
                matched = &flag;
                break;
            }
        }
        if (matched == nullptr) {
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
