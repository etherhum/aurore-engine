#include "aurore/assets/asset_manager.hpp"

#include "aurore/assets/asset_metadata.hpp"
#include "aurore/assets/gltf_mesh_importer.hpp"

namespace aurore::assets {

AssetId AssetManager::load_mesh(const std::filesystem::path& gltf_path) {
    const AssetMetadata metadata = load_or_create_sidecar(gltf_path, "gltf_mesh_importer", 1);

    // Cache hit (R3) - a second load_mesh() call for the same path
    // (same AssetId, since load_or_create_sidecar reads rather than
    // re-mints) skips re-importing/re-uploading entirely.
    if (cache_.find(metadata.id) == cache_.end()) {
        cache_.emplace(metadata.id, import_gltf_mesh(gltf_path, device_));
    }

    return metadata.id;
}

AssetId AssetManager::register_procedural_mesh(MeshAsset asset) {
    const AssetId id = AssetId::generate();
    cache_.emplace(id, asset);
    return id;
}

const MeshAsset* AssetManager::find(AssetId id) const noexcept {
    const auto it = cache_.find(id);
    return it != cache_.end() ? &it->second : nullptr;
}

} // namespace aurore::assets
