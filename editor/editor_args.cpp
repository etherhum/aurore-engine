#include "editor_args.hpp"

#include <aurore/core/utf8.hpp>

#include <charconv>
#include <cmath>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "menu_bar.hpp"

namespace aurore::editor {

namespace {

bool is_flag(std::string_view text) {
    const auto name = text.substr(0, text.find('='));
    return name == "--project" || name == "--scene" || name == "--log-file" ||
           name == "--log-level" || name == "--automation" || name == "--no-automation" ||
           name == "--fixed-step" || name == "--render-size" || name == "--scenario" ||
           name == "--out" || name == "--transient-memory" || name == "--async-compute";
}

double fixed_step(std::string_view text) {
    double seconds = 0.0;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, seconds);
    if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(seconds) || seconds < 0.0 ||
        seconds > kMaxFixedStep) {
        throw std::invalid_argument(
            std::format("--fixed-step needs seconds in [0, {}]", kMaxFixedStep));
    }
    return seconds;
}

core::LogLevel log_level(std::string_view text) {
    const std::optional<core::LogLevel> level = core::parse_log_level(text);
    if (!level) {
        throw std::invalid_argument(
            "--log-level needs trace, debug, info, warning, error, critical or off");
    }
    return *level;
}

render_graph::TransientMode transient_memory(std::string_view text) {
    const auto mode = render_graph::parse_transient_mode(text);
    if (!mode) {
        throw std::invalid_argument("--transient-memory needs aliased, pooled or clobbered");
    }
    return *mode;
}

bool on_or_off(std::string_view text) {
    if (text != "on" && text != "off") {
        throw std::invalid_argument("--async-compute needs on or off");
    }
    return text == "on";
}

RenderSize render_size(std::string_view text) {
    const auto dimension = [](std::string_view part) {
        int pixels = 0;
        const auto end = part.data() + part.size();
        const auto parsed = std::from_chars(part.data(), end, pixels);
        if (parsed.ec != std::errc{} || parsed.ptr != end || pixels < 1 ||
            pixels > kMaxRenderDimension) {
            throw std::invalid_argument(
                std::format("--render-size needs dimensions in [1, {}]", kMaxRenderDimension));
        }
        return pixels;
    };
    const auto split = text.find('x');
    if (split == std::string_view::npos) {
        throw std::invalid_argument("--render-size needs WIDTHxHEIGHT");
    }
    return {.width = dimension(text.substr(0, split)), .height = dimension(text.substr(split + 1))};
}

} // namespace

const char* editor_usage() noexcept {
    return "usage: aurore_editor [--project <project folder>] [--scene <scene file>] "
           "[--log-file <log file>] [--log-level <level>] [--automation | --no-automation] "
           "[--fixed-step <seconds>] [--render-size WIDTHxHEIGHT] "
           "[--transient-memory <mode>] [--async-compute on|off] "
           "[--scenario <file> --out <dir>]";
}

EditorArgs parse_editor_args(std::span<const std::string> args) {
    EditorArgs parsed;
    bool automation_seen = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        if (arg == "--automation" || arg == "--no-automation") {
            if (automation_seen) {
                throw std::invalid_argument("specify --automation or --no-automation only once");
            }
            automation_seen = true;
            parsed.automation = arg == "--automation";
            continue;
        }
        const auto equals = arg.find('=');
        const auto name = arg.substr(0, equals);
        const auto read = [&](const auto& target, std::string_view hint) -> std::string_view {
            if (target.has_value()) {
                throw std::invalid_argument(std::format("{} was given more than once", name));
            }
            std::string_view value;
            if (equals != std::string_view::npos) {
                value = arg.substr(equals + 1);
            } else if (i + 1 < args.size() && !is_flag(args[i + 1])) {
                value = args[++i];
            }
            if (value.empty()) {
                throw std::invalid_argument(std::format("{} needs {}", name, hint));
            }
            return value;
        };
        if (name == "--scenario") {
            parsed.scenario = core::path_from_utf8(read(parsed.scenario, "a scenario file"));
        } else if (name == "--out") {
            parsed.out = core::path_from_utf8(read(parsed.out, "an output directory"));
        } else if (name == "--project") {
            parsed.project_dir = core::path_from_utf8(read(parsed.project_dir, "a project folder"));
        } else if (name == "--scene") {
            parsed.scene = core::path_from_utf8(read(parsed.scene, "a scene file"));
        } else if (name == "--log-file") {
            parsed.log_file = core::path_from_utf8(read(parsed.log_file, "a log file"));
        } else if (name == "--log-level") {
            parsed.log_level = log_level(read(parsed.log_level, "a level"));
        } else if (name == "--fixed-step") {
            parsed.frames.fixed_step = fixed_step(read(parsed.frames.fixed_step, "seconds"));
        } else if (name == "--render-size") {
            parsed.frames.render_size =
                render_size(read(parsed.frames.render_size, "WIDTHxHEIGHT"));
        } else if (name == "--transient-memory") {
            parsed.frames.transient_memory =
                transient_memory(read(parsed.frames.transient_memory, "a mode"));
        } else if (name == "--async-compute") {
            parsed.frames.async_compute = on_or_off(read(parsed.frames.async_compute, "on or off"));
        } else {
            throw std::invalid_argument("unknown argument '" + std::string(arg) + "'");
        }
    }
    if (parsed.scenario.has_value() != parsed.out.has_value()) {
        throw std::invalid_argument("specify --scenario and --out together");
    }
    if (parsed.scenario) {
        if (parsed.log_file || (automation_seen && parsed.automation)) {
            throw std::invalid_argument("--scenario owns the log and disables automation");
        }
        parsed.automation = false;
        parsed.log_file = *parsed.out / "editor.log";
        if (!parsed.frames.fixed_step) {
            parsed.frames.fixed_step = 1.0 / 60.0;
        }
        if (!parsed.frames.render_size) {
            parsed.frames.render_size = RenderSize{1920, 1080};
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
