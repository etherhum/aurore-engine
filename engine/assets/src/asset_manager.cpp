#include "aurore/assets/asset_manager.hpp"

#include <aurore/core/logging.hpp>

#include <stdexcept>
#include <system_error>
#include <utility>

#include "aurore/assets/asset_metadata.hpp"
#include "aurore/assets/gltf_mesh_importer.hpp"

namespace aurore::assets {

std::string_view to_string(ResolveStatus status) noexcept {
    switch (status) {
    case ResolveStatus::Loaded:
        return "Loaded";
    case ResolveStatus::AlreadyLoaded:
        return "AlreadyLoaded";
    case ResolveStatus::NotInCatalog:
        return "NotInCatalog";
    case ResolveStatus::SourceMissing:
        return "SourceMissing";
    case ResolveStatus::ImportFailed:
        return "ImportFailed";
    }
    return "Unknown";
}

void AssetManager::adopt_import(AssetId id, ImportedModel model) {
    nodes_.emplace(id, std::move(model.nodes));
    cache_.emplace(id, std::move(model.mesh));
}

AssetId AssetManager::load_mesh(const std::filesystem::path& gltf_path) {
    const AssetMetadata metadata = load_or_create_sidecar(gltf_path, "gltf_mesh_importer", 1);

    // Cache hit (R3) - a second load_mesh() call for the same path
    // (same AssetId, since load_or_create_sidecar reads rather than
    // re-mints) skips re-importing/re-uploading entirely.
    if (!cache_.contains(metadata.id)) {
        adopt_import(metadata.id, import_gltf_mesh(gltf_path, device_));
    }

    return metadata.id;
}

AssetId AssetManager::register_procedural_mesh(MeshAsset asset) {
    const AssetId id = AssetId::generate();
    cache_.emplace(id, asset);
    return id;
}

void AssetManager::register_builtin_mesh(AssetId id, MeshAsset asset) {
    if (id.is_null()) {
        throw std::invalid_argument("register_builtin_mesh: the null AssetId is not a valid id");
    }
    if (!cache_.emplace(id, asset).second) {
        throw std::invalid_argument("register_builtin_mesh: id is already registered: " +
                                    id.to_string());
    }
}

void AssetManager::open_project(Project project) {
    AssetCatalog catalog = AssetCatalog::scan(project.assets_dir());
    project_ = std::move(project);
    catalog_ = std::move(catalog);
    AURORE_LOG_INFO("Assets", "Opened project '{}' ({}): {} catalog entries, {} diagnostics",
                    project_->name, project_->root.string(), catalog_.size(),
                    catalog_.diagnostics().size());
}

ResolveResult AssetManager::resolve(AssetId id) {
    if (cache_.contains(id)) {
        return {.status = ResolveStatus::AlreadyLoaded, .detail = {}};
    }
    if (!project_) {
        return {.status = ResolveStatus::NotInCatalog,
                .detail = "no project is open, so " + id.to_string() + " cannot be resolved"};
    }
    const CatalogEntry* entry = catalog_.find(id);
    if (entry == nullptr) {
        return {.status = ResolveStatus::NotInCatalog,
                .detail = id.to_string() + " has no sidecar under " +
                          project_->assets_dir().string() + " (stale id or lost sidecar)"};
    }

    const std::filesystem::path source = project_->assets_dir() / entry->relative_path;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(source, ec)) {
        return {.status = ResolveStatus::SourceMissing,
                .detail = "source file for " + id.to_string() + " is missing: " + source.string()};
    }

    try {
        adopt_import(id, import_gltf_mesh(source, device_));
    } catch (const std::exception& e) {
        return {.status = ResolveStatus::ImportFailed,
                .detail = "importing " + source.string() + " failed: " + e.what()};
    }
    return {.status = ResolveStatus::Loaded, .detail = {}};
}

std::optional<AssetId>
AssetManager::resolve_path(const std::filesystem::path& relative_path) const {
    if (!project_) {
        return std::nullopt;
    }
    const CatalogEntry* entry = catalog_.find_path(relative_path);
    if (entry == nullptr) {
        return std::nullopt;
    }
    return entry->id;
}

namespace {

// Removes a sidecar this import created unless dismissed, so a failed import leaves no file.
class NewSidecarGuard {
public:
    NewSidecarGuard(std::filesystem::path sidecar, bool existed)
        : sidecar_(std::move(sidecar)), armed_(!existed) {}
    ~NewSidecarGuard() {
        if (armed_) {
            std::error_code ec;
            std::filesystem::remove(sidecar_, ec);
        }
    }
    NewSidecarGuard(const NewSidecarGuard&) = delete;
    NewSidecarGuard& operator=(const NewSidecarGuard&) = delete;
    NewSidecarGuard(NewSidecarGuard&&) = delete;
    NewSidecarGuard& operator=(NewSidecarGuard&&) = delete;
    void dismiss() noexcept {
        armed_ = false;
    }

private:
    std::filesystem::path sidecar_;
    bool armed_;
};

} // namespace

ProjectImport AssetManager::import_project_mesh(const std::filesystem::path& source) {
    if (!project_) {
        throw std::runtime_error("import_project_mesh: no project is open");
    }
    // Both sides canonical, so a differently spelled path (case, `..`, a junction) to the same
    // file still counts as inside Assets/ and yields the same catalog key a rescan would.
    std::error_code ec;
    const std::filesystem::path assets_dir =
        std::filesystem::weakly_canonical(project_->assets_dir(), ec);
    const std::filesystem::path canonical_source = std::filesystem::weakly_canonical(source, ec);
    const std::filesystem::path relative = canonical_source.lexically_relative(assets_dir);
    if (relative.empty() || *relative.begin() == "..") {
        throw std::runtime_error("import_project_mesh: " + source.string() +
                                 " is not inside the project's Assets folder " +
                                 assets_dir.string());
    }
    const std::filesystem::path path = assets_dir / relative;
    if (!std::filesystem::is_regular_file(path, ec)) {
        throw std::runtime_error("import_project_mesh: " + path.string() + " is not a file");
    }

    std::filesystem::path sidecar = path;
    sidecar += ".meta.json";
    NewSidecarGuard guard(sidecar, std::filesystem::exists(sidecar, ec));

    const AssetMetadata metadata = load_or_create_sidecar(path, "gltf_mesh_importer", 1);
    const CatalogEntry* existing = catalog_.find(metadata.id);
    if (existing != nullptr && existing->relative_path.lexically_normal() != relative) {
        throw std::runtime_error("import_project_mesh: id " + metadata.id.to_string() + " of " +
                                 path.string() + " is already used by " +
                                 existing->relative_path.generic_string());
    }

    ProjectImport result{.id = metadata.id, .warnings = {}};
    if (!cache_.contains(metadata.id)) {
        ImportedModel model = import_gltf_mesh(path, device_);
        result.warnings = model.warnings;
        adopt_import(metadata.id, std::move(model));
    }
    static_cast<void>(catalog_.add(metadata.id, relative));
    guard.dismiss();
    return result;
}

const MeshAsset* AssetManager::find(AssetId id) const noexcept {
    const auto it = cache_.find(id);
    return it != cache_.end() ? &it->second : nullptr;
}

const std::vector<ModelNode>* AssetManager::find_nodes(AssetId id) const noexcept {
    const auto it = nodes_.find(id);
    return it != nodes_.end() ? &it->second : nullptr;
}

} // namespace aurore::assets
