#pragma once

#include <aurore/assets/project.hpp>
#include <aurore/core/logging.hpp>

#include <filesystem>
#include <optional>
#include <span>
#include <string>

#include "frame_options.hpp"

namespace aurore::editor {

// The editor's command line (ADR-0019 section 1, 0041:T004, 0042:T003 and T005a).
// Flags with a value take it as the next argument or after '='.
//   --project <dir>    opens that project; without it the committed default project is used;
//   --scene <file>     opens that scene file at start instead of the demo scene;
//   --log-file <file>  also writes every log line to that file (replaced at start).
//   --log-level <level> skips lines below trace, debug, info (and so on, see parse_log_level).
//   --automation or --no-automation enables (default) or disables the local endpoint.
//   --fixed-step <seconds> replaces wall time with a frame delta (zero freezes time).
//   --render-size <width>x<height> fixes the viewport render target in pixels.
//   --transient-memory <mode> debugs the frame graph's memory: aliased (default), pooled or
//   clobbered (render_graph::TransientMode).
//   --async-compute on|off lets passes run on the GPU's second queue (default), or keeps them all
//   on the graphics queue.
struct EditorArgs {
    std::optional<std::filesystem::path> project_dir;
    std::optional<std::filesystem::path> scene;
    std::optional<std::filesystem::path> log_file;
    std::optional<core::LogLevel> log_level;
    std::optional<std::filesystem::path> scenario;
    std::optional<std::filesystem::path> out;
    bool automation = true;
    FrameOptions frames;
};

// Parses `args` (UTF-8, without the program name). Throws std::invalid_argument with a message
// meant for the user for an unknown argument, a repeated or empty flag, or a missing value.
[[nodiscard]] EditorArgs parse_editor_args(std::span<const std::string> args);

// One line describing the accepted arguments, for the error path.
[[nodiscard]] const char* editor_usage() noexcept;

// Where a project's scenes live by default (ADR-0019 section 1): `<root>/Assets/Scenes`, and the
// file the Scene path field starts with.
[[nodiscard]] std::filesystem::path default_scene_folder(const assets::Project& project);
[[nodiscard]] std::filesystem::path default_scene_path(const assets::Project& project);

// Creates the default scene folder when `scene_path` is directly inside it and it does not exist
// yet (a project fresh from `aurore.project.json` + `Assets/` has no Scenes folder, and
// Scene::save does not create directories). Any other location is left alone: a mistyped path must
// fail to save, not silently create folders. Throws std::filesystem::filesystem_error when the
// folder cannot be created.
void ensure_default_scene_folder(const assets::Project& project,
                                 const std::filesystem::path& scene_path);

} // namespace aurore::editor
