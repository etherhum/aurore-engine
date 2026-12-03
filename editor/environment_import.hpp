#pragma once

#include <aurore/assets/asset_id.hpp>

#include <filesystem>
#include <string>

namespace aurore::assets {
class AssetManager;
}

namespace aurore::editor {

// The editor side of File > Import Environment... (0028:T000, KI-0020; ADR-0023 sections 1 and 2;
// the sibling of import_model for Import Mesh, ADR-0019 section 5). ImGui-free so the whole
// import runs under CPU tests with a fake Device.
//
// The outcome of one import: `message` is a single line for the Scene panel (and was logged).
struct EnvironmentImportResult {
    bool ok = false;
    std::string message;
    assets::AssetId id = assets::AssetId::null();
};

// Registers the Radiance `.hdr` file `source` as an environment asset of the manager's open
// project (AssetManager::import_project_environment):
//  1. a file already under the project's Assets/ is registered in place; any other file is first
//     copied to Assets/Environments/<file name>, and an existing destination is refused, never
//     overwritten (so importing the same outside file twice is refused the second time, while an
//     in-project file imported again keeps its id);
//  2. the file is decoded (every refusal of decode_hdr_image), the sidecar written (or reused) and
//     the catalog entry added.
// Any failure removes the file and the folder this call created, writes no sidecar of its own (a
// sidecar that already existed is reused and kept) and leaves the catalog as it was. The scene, the
// selection, the undo history and the resident environment are never touched: assigning the
// environment is the Scene window's combo or a drop. Never throws.
EnvironmentImportResult import_environment(assets::AssetManager& manager,
                                           const std::filesystem::path& source);

} // namespace aurore::editor
