#pragma once

// What the user chose for the editor on this machine (ADR-0044 Decision 4), outside every project
// and scene: one machine's GPU says nothing about another's.

#include <aurore/scene_renderer/quality.hpp>

#include <filesystem>
#include <optional>
#include <string>

namespace aurore::editor {

struct UserSettings {
    // Not set until the user picks one: the device's default applies.
    std::optional<scene_renderer::QualityLevel> quality;
    // View > Half Resolution (0049 D4).
    bool half_resolution = false;
    // The kDockLayoutVersion of the last arrangement applied on this machine; 0 before the first.
    int layout_version = 0;
};

// %LOCALAPPDATA%\Aurore\editor_settings.json on Windows and ~/Library/Application
// Support/Aurore/editor_settings.json on a Mac; nullopt where there is no such folder, and the
// settings are then neither read nor kept.
[[nodiscard]] std::optional<std::filesystem::path> user_settings_path();

// The settings in `path`. A missing file gives the defaults; so does one that cannot be read or
// understood, with a warning, since the editor must still start.
[[nodiscard]] UserSettings load_user_settings(const std::filesystem::path& path);

// Replaces `path`, creating its folder; returns why it could not, nullopt on success.
[[nodiscard]] std::optional<std::string> save_user_settings(const std::filesystem::path& path,
                                                            const UserSettings& settings);

} // namespace aurore::editor
