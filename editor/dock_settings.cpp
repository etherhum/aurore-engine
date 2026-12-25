#include "dock_settings.hpp"

#include <cctype>
#include <fstream>
#include <system_error>

namespace aurore::editor {

bool dock_settings_are_fresh(const std::filesystem::path& ini_path) {
    if (ini_path.empty()) {
        return false; // no settings file is configured: nothing to initialize against
    }
    std::error_code error;
    const std::filesystem::file_status status = std::filesystem::status(ini_path, error);
    if (status.type() == std::filesystem::file_type::not_found) {
        return true;
    }
    if (error || status.type() != std::filesystem::file_type::regular) {
        return false; // unreadable or unexpected: keep whatever the user has
    }

    std::ifstream file(ini_path, std::ios::binary);
    if (!file.is_open()) {
        return false;
    }
    // Stream-level reads (not istreambuf_iterator) so an I/O error or lock sets a stream
    // state; only a clean end of file after nothing but whitespace is fresh.
    char byte = 0;
    while (file.get(byte)) {
        if (std::isspace(static_cast<unsigned char>(byte)) == 0) {
            return false;
        }
    }
    return file.eof() && !file.bad();
}

std::expected<std::filesystem::path, std::string>
retire_dock_settings(const std::filesystem::path& ini_path) {
    std::error_code error;
    if (std::filesystem::status(ini_path, error).type() == std::filesystem::file_type::not_found) {
        return std::filesystem::path{};
    }
    std::filesystem::path backup = ini_path;
    backup += ".bak";
    for (int next = 2; std::filesystem::exists(backup, error); ++next) {
        backup = ini_path;
        backup += ".bak" + std::to_string(next);
    }
    std::filesystem::rename(ini_path, backup, error);
    if (error) {
        return std::unexpected(error.message());
    }
    return backup;
}

} // namespace aurore::editor
