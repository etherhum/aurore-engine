#pragma once

#include <expected>
#include <filesystem>
#include <string>

namespace aurore::editor {

// A genuinely fresh editor settings state is an ImGui ini that is missing or
// holds only whitespace. Anything else - even a floating-only layout from an
// older editor build or a file this process cannot read - is an existing user
// layout and keeps its arrangement. Pure file inspection.
[[nodiscard]] bool dock_settings_are_fresh(const std::filesystem::path& ini_path);

// Grows when the windows change so much that a saved arrangement no longer fits them. The settings
// of the machine record the last one applied.
inline constexpr int kDockLayoutVersion = 1;

// Moves the saved layout beside itself, as "imgui.ini.bak" or, never replacing one,
// "imgui.ini.bak2" and so on. Returns where it went, an empty path when there was none, or why it
// could not move.
[[nodiscard]] std::expected<std::filesystem::path, std::string>
retire_dock_settings(const std::filesystem::path& ini_path);

} // namespace aurore::editor
