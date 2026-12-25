#pragma once

// What the user chose for the editor on this machine (ADR-0044 Decision 4), outside every project
// and scene: one machine's GPU says nothing about another's.

#include <aurore/scene_renderer/quality.hpp>

#include <filesystem>
#include <optional>
#include <string>

namespace aurore::editor {

// How far one step of a snapped drag goes.
struct SnapSteps {
    float move = 0.5F;   // metres
    float angle = 15.0F; // degrees
    float scale = 0.1F;  // of the size when the drag began

    friend bool operator==(const SnapSteps&, const SnapSteps&) = default;
};
struct SnapLimits {
    float min;
    float max;
};
inline constexpr SnapLimits kMoveStepLimits{.min = 0.001F, .max = 1000.0F};
inline constexpr SnapLimits kAngleStepLimits{.min = 0.1F, .max = 180.0F};
inline constexpr SnapLimits kScaleStepLimits{.min = 0.001F, .max = 10.0F};

struct UserSettings {
    // Not set until the user picks one: the device's default applies.
    std::optional<scene_renderer::QualityLevel> quality;
    // View > Half Resolution (0049 D4).
    bool half_resolution = false;
    // The kDockLayoutVersion of the last arrangement applied on this machine; 0 before the first.
    int layout_version = 0;
    SnapSteps snap{};
};

// %LOCALAPPDATA%\Aurore\editor_settings.json on Windows and ~/Library/Application
// Support/Aurore/editor_settings.json on a Mac; nullopt where there is no such folder, and the
// settings are then neither read nor kept.
[[nodiscard]] std::optional<std::filesystem::path> user_settings_path();

// Where the editor keeps what it can make again: %LOCALAPPDATA%\Aurore\Cache on Windows and
// ~/Library/Caches/Aurore on a Mac; nullopt where there is no such folder.
[[nodiscard]] std::optional<std::filesystem::path> user_cache_path();

// The settings in `path`. A missing file gives the defaults; so does one that cannot be read or
// understood, with a warning, since the editor must still start.
[[nodiscard]] UserSettings load_user_settings(const std::filesystem::path& path);

// Replaces `path`, creating its folder; returns why it could not, nullopt on success.
[[nodiscard]] std::optional<std::string> save_user_settings(const std::filesystem::path& path,
                                                            const UserSettings& settings);

} // namespace aurore::editor
