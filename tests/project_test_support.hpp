#pragma once

#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/project.hpp>

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <system_error>

namespace aurore::test {

// A unique temporary directory removed (recursively, errors ignored) on destruction, so each
// TEST_CASE stays tidy even when an assertion fails.
struct TempDir {
    std::filesystem::path root;

    explicit TempDir(const std::string& prefix)
        : root(std::filesystem::temp_directory_path() /
               (prefix + assets::AssetId::generate().to_string())) {
        std::filesystem::create_directories(root);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&&) = delete;
    TempDir& operator=(TempDir&&) = delete;
};

inline void write_text_file(const std::filesystem::path& path, const std::string& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file << text;
}

// Writes `<root>/aurore.project.json` and an empty `<root>/Assets/`.
inline void write_project(const std::filesystem::path& root, const std::string& name = "Test") {
    std::filesystem::create_directories(root / assets::kProjectAssetsDirName);
    write_text_file(root / assets::kProjectDescriptorName,
                    R"({"format_version": 1, "name": ")" + name + R"("})");
}

// Writes `<source>.meta.json` with the given id in the sidecar format (the source file itself is
// not touched or required).
inline void write_sidecar(const std::filesystem::path& source, assets::AssetId id) {
    std::filesystem::path sidecar = source;
    sidecar += ".meta.json";
    const assets::AssetMetadata metadata{.id = id,
                                         .content_hash = "0000000000000000",
                                         .importer_name = "gltf_mesh_importer",
                                         .importer_version = 1};
    write_text_file(sidecar, nlohmann::json(metadata).dump(2));
}

} // namespace aurore::test
