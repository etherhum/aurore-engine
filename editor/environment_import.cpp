#include "environment_import.hpp"

#include <aurore/assets/asset_database.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <exception>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "project_files.hpp"

namespace aurore::editor {

EnvironmentImportResult import_environment(assets::AssetDatabase& manager,
                                           const std::filesystem::path& source) {
    EnvironmentImportResult result;
    CopyLedger ledger;
    const std::string file_text = core::to_utf8(source.filename());
    try {
        const std::optional<assets::Project>& project = manager.project();
        if (!project.has_value()) {
            throw std::runtime_error("no project is open");
        }
        std::error_code ec;
        if (!std::filesystem::is_regular_file(source, ec)) {
            throw std::runtime_error(core::to_utf8(source) + " is not a file");
        }

        // In place, or copied into the project. The destination is checked before anything is
        // written.
        std::filesystem::path environment_file = source;
        if (!is_inside(project->assets_dir(), source)) {
            const std::filesystem::path destination =
                project->assets_dir() / "Environments" / source.filename();
            if (std::filesystem::exists(destination, ec)) {
                throw std::runtime_error(core::to_utf8(destination) +
                                         " already exists; nothing was overwritten or imported");
            }
            ledger.make_directories(destination.parent_path());
            ledger.copy_file(source, destination);
            environment_file = destination;
        }

        // Decode (every refusal), sidecar and catalog entry; a refused file gets no sidecar.
        const core::AssetId id = manager.import_project_environment(environment_file);
        ledger.release();
        result.ok = true;
        result.id = id;
        result.message = "Imported environment " + file_text + " (" + id.to_string() + ")";
    } catch (const std::exception& ex) {
        ledger.rollback();
        result.ok = false;
        result.id = core::AssetId::null();
        result.message = "Environment import failed: " + std::string(ex.what());
    }

    if (result.ok) {
        AURORE_LOG_INFO("Editor", "{}", result.message);
    } else {
        AURORE_LOG_ERROR("Editor", "{}", result.message);
    }
    return result;
}

} // namespace aurore::editor
