// The editor's entry point: the arguments and the project, then the editor application
// (editor_app.hpp, 0041:T002), which owns the window, the device, the scene and the frame loop.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// After windows.h, which it needs.
#include <shellapi.h>
#endif

#include <aurore/assets/project.hpp>
#include <aurore/core/jobs/job_system.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <exception>
#include <expected>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "editor_app.hpp"
#include "editor_args.hpp"
#include "menu_bar.hpp"

namespace assets = aurore::assets;
namespace editor = aurore::editor;

namespace {

// The process arguments after the program name, as UTF-8. On Windows the wide command line is the
// lossless source, since argv is ANSI there.
std::vector<std::string> command_line_arguments([[maybe_unused]] int argc,
                                                [[maybe_unused]] char** argv) {
    std::vector<std::string> args;
#ifdef _WIN32
    int count = 0;
    wchar_t** wide = CommandLineToArgvW(GetCommandLineW(), &count);
    if (wide == nullptr) {
        // Silently ignoring the arguments would open the default project instead of the one asked
        // for; report through the caller's project error path.
        throw std::runtime_error("the command line could not be read");
    }
    for (int i = 1; i < count; ++i) {
        args.push_back(aurore::core::to_utf8(std::filesystem::path(wide[i])));
    }
    LocalFree(wide);
#else
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
#endif
    return args;
}

} // namespace

int main(int argc, char** argv) {
    aurore::core::Log::init();
    // The arguments first (0041:T004): `--log-file` must be in place before the first line.
    editor::EditorArgs parsed;
    try {
        parsed = editor::parse_editor_args(command_line_arguments(argc, argv));
    } catch (const std::invalid_argument& ex) {
        AURORE_LOG_ERROR("Editor", "{}; {}", ex.what(), editor::editor_usage());
        return 2;
    } catch (const std::exception& ex) {
        AURORE_LOG_ERROR("Editor", "Cannot open the project: {}", ex.what());
        return 1;
    }
    if (parsed.log_level.has_value()) {
        aurore::core::Log::set_level(*parsed.log_level);
    }
    if (parsed.log_file.has_value()) {
        try {
            if (parsed.out) {
                std::filesystem::create_directories(*parsed.out);
            }
            aurore::core::Log::add_file_sink(*parsed.log_file);
        } catch (const std::exception& ex) {
            AURORE_LOG_ERROR("Editor", "Cannot open the log file: {}", ex.what());
            return 1;
        }
    }
    AURORE_LOG_INFO("Editor", "Starting Aurore editor (Milestone M12, Phase 11a).");

    // The project (ADR-0019 section 1): `--project <dir>` or the committed default. A bad
    // argument or project is a clear error before any window or GPU work exists.
    std::expected<assets::Project, aurore::core::Error> opened = assets::load_project(
        parsed.project_dir.value_or(aurore::core::path_from_utf8(AURORE_DEFAULT_PROJECT_DIR)));
    if (!opened) {
        AURORE_LOG_ERROR("Editor", "Cannot open the project: {}", opened.error().message);
        return 1;
    }
    assets::Project project = std::move(*opened);
    AURORE_LOG_INFO("Editor", "Project '{}' at {}", project.name,
                    aurore::core::to_utf8(project.root));

    // A relative --scene is relative to the working directory, as a shell user expects.
    editor::EditorOptions options;
    options.automation = parsed.automation;
    options.frames = parsed.frames;
    if (parsed.scene.has_value()) {
        std::error_code ec;
        const std::filesystem::path absolute = std::filesystem::absolute(*parsed.scene, ec);
        options.scene = ec ? *parsed.scene : absolute;
    }

    try {
        if (parsed.scenario) {
            options.scenario = editor::load_scenario(*parsed.scenario, *parsed.out);
        }
        auto& jobs = aurore::core::jobs::engine_pool();
        AURORE_LOG_INFO("Editor", "Engine job pool started with {} workers", jobs.worker_count());
        editor::EditorApp app(std::move(project), std::move(options));
        return app.run();
    } catch (const editor::EditorStartupError&) {
        // Already logged where it failed.
        return 1;
    } catch (const std::exception& ex) {
        AURORE_LOG_ERROR("Editor", "Editor run failed: {}", ex.what());
        return 1;
    }
}
