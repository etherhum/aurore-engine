#pragma once

// engine/assets - project folder descriptor (spec 0020-project-assets-static-import, T001;
// ADR-0019 section 1, human-approved 2026-10-15).
//
// A project is a folder that owns its content:
//
//   <root>/aurore.project.json   {"format_version": 1, "name": "..."}  (required)
//   <root>/Assets/               all user content, scanned recursively by AssetCatalog
//
// The descriptor only marks a folder as a project and names it; it never lists assets (the
// catalog is derived from the `.meta.json` sidecars under Assets/).

#include <filesystem>
#include <string>

namespace aurore::assets {

inline constexpr const char* kProjectDescriptorName = "aurore.project.json";
inline constexpr const char* kProjectAssetsDirName = "Assets";
inline constexpr int kProjectFormatVersion = 1;

struct Project {
    // Absolute, lexically normalized project folder.
    std::filesystem::path root;
    std::string name;

    [[nodiscard]] std::filesystem::path assets_dir() const {
        return root / kProjectAssetsDirName;
    }
};

// Opens and validates the project at `root`. Throws std::runtime_error naming the folder and the
// cause when the folder, the descriptor or the Assets/ directory is missing, the descriptor is not
// a JSON object with an integer `format_version` equal to kProjectFormatVersion and a string
// `name`. Nothing is created or modified on disk.
[[nodiscard]] Project load_project(const std::filesystem::path& root);

} // namespace aurore::assets
