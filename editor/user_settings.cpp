#include "user_settings.hpp"

#include <aurore/core/fs.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <cstdlib>
#include <fstream>
#include <nlohmann/json.hpp>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace aurore::editor {

namespace {

// The step under `name`; one outside its limits keeps the default.
void read_step(const nlohmann::json& steps, const char* name, SnapLimits limits, float& step) {
    const float value = steps.value(name, step);
    if (value >= limits.min && value <= limits.max) {
        step = value;
    } else {
        AURORE_LOG_WARN("Editor", "Snap step {} {} ignored: it is not from {} to {}", name, value,
                        limits.min, limits.max);
    }
}

// The folder of the user under which programs keep their data: %LOCALAPPDATA% or ~/Library.
std::optional<std::filesystem::path> user_data_folder() {
#ifdef _WIN32
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (size > 1) {
        std::wstring folder(size, L'\0');
        folder.resize(GetEnvironmentVariableW(L"LOCALAPPDATA", folder.data(), size));
        if (!folder.empty()) {
            return std::filesystem::path(folder);
        }
    }
#elif defined(__APPLE__)
    const char* const home = std::getenv("HOME");
    if (home != nullptr && *home == '/') {
        return std::filesystem::path(home) / "Library";
    }
#endif
    return std::nullopt;
}

} // namespace

std::optional<std::filesystem::path> user_settings_path() {
    return user_data_folder().transform([](const std::filesystem::path& folder) {
#ifdef _WIN32
        return folder / "Aurore" / "editor_settings.json";
#else
        return folder / "Application Support" / "Aurore" / "editor_settings.json";
#endif
    });
}

std::optional<std::filesystem::path> user_cache_path() {
    return user_data_folder().transform([](const std::filesystem::path& folder) {
#ifdef _WIN32
        return folder / "Aurore" / "Cache";
#else
        return folder / "Caches" / "Aurore";
#endif
    });
}

UserSettings load_user_settings(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return {};
    }
    UserSettings settings;
    try {
        std::ifstream file(path, std::ios::binary);
        const auto json = nlohmann::json::parse(file);
        if (const auto quality = json.find("quality"); quality != json.end()) {
            settings.quality =
                scene_renderer::quality_level_named(quality->get_ref<const std::string&>());
            if (!settings.quality.has_value()) {
                AURORE_LOG_WARN("Editor", "{}: unknown quality {}", core::to_utf8(path),
                                quality->dump());
            }
        }
        settings.half_resolution = json.value("half_resolution", false);
        settings.layout_version = json.value("layout_version", 0);
        if (const auto steps = json.find("snap"); steps != json.end()) {
            read_step(*steps, "move", kMoveStepLimits, settings.snap.move);
            read_step(*steps, "angle", kAngleStepLimits, settings.snap.angle);
            read_step(*steps, "scale", kScaleStepLimits, settings.snap.scale);
        }
    } catch (const std::exception& error) {
        AURORE_LOG_WARN("Editor", "User settings ignored: {}: {}", core::to_utf8(path),
                        error.what());
        return {};
    }
    return settings;
}

std::optional<std::string> save_user_settings(const std::filesystem::path& path,
                                              const UserSettings& settings) {
    nlohmann::json json{{"version", 1}};
    if (settings.quality.has_value()) {
        json["quality"] = scene_renderer::quality_level_name(*settings.quality);
    }
    if (settings.half_resolution) {
        json["half_resolution"] = true;
    }
    if (settings.layout_version != 0) {
        json["layout_version"] = settings.layout_version;
    }
    if (settings.snap != SnapSteps{}) {
        json["snap"] = {{"move", settings.snap.move},
                        {"angle", settings.snap.angle},
                        {"scale", settings.snap.scale}};
    }
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
        return ec.message();
    }
    const auto written = core::fs::write_atomic(path, json.dump(2) + "\n");
    return written ? std::nullopt : std::optional(written.error().message);
}

} // namespace aurore::editor
