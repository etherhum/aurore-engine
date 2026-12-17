#include "environment_authoring.hpp"

#include "asset_browser.hpp"

namespace aurore::editor {

void set_scene_environment(scene_io::Scene& scene, EditHistory& history,
                           const std::optional<world::EnvironmentSettings>& after) {
    const std::optional<world::EnvironmentSettings> before = scene.environment();
    if (before == after) {
        return;
    }
    scene.set_environment(after);
    history.record_environment(before, after);
}

void assign_scene_environment(scene_io::Scene& scene, EditHistory& history,
                              const core::AssetId& asset) {
    world::EnvironmentSettings settings =
        scene.environment().value_or(world::EnvironmentSettings{});
    settings.asset = asset;
    set_scene_environment(scene, history, settings);
}

void clear_scene_environment(scene_io::Scene& scene, EditHistory& history) {
    set_scene_environment(scene, history, std::nullopt);
}

AuthoringResult drop_environment(const assets::AssetCatalog& catalog, scene_io::Scene& scene,
                                 EditHistory& history, const core::AssetId& asset) {
    const assets::CatalogEntry* entry = catalog.find(asset);
    if (entry == nullptr) {
        return {.ok = false,
                .message =
                    "Environment not set: the asset is not in the project (nothing changed)"};
    }
    if (entry->kind != assets::AssetKind::Environment) {
        return {.ok = false,
                .message =
                    "Environment not set: the asset is not an environment (nothing changed)"};
    }
    assign_scene_environment(scene, history, asset);
    return {.ok = true,
            .message = "Scene environment set to " +
                       asset_display_name(entry->relative_path, assets::AssetKind::Environment)};
}

std::vector<EnvironmentChoice> environment_choices(const assets::AssetCatalog& catalog) {
    std::vector<EnvironmentChoice> choices;
    for (const assets::CatalogEntry& entry :
         catalog.entries_of_kind(assets::AssetKind::Environment)) {
        choices.push_back(
            {.id = entry.id,
             .name = asset_display_name(entry.relative_path, assets::AssetKind::Environment)});
    }
    return choices;
}

std::string environment_asset_label(const assets::AssetCatalog& catalog,
                                    const core::AssetId& asset) {
    if (const assets::CatalogEntry* entry = catalog.find(asset); entry != nullptr) {
        return asset_display_name(entry->relative_path, entry->kind);
    }
    return asset.to_string() + " (not in the project)";
}

} // namespace aurore::editor
