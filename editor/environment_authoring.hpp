#pragma once

#include <aurore/assets/asset_catalog.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/environment_settings.hpp>

#include <optional>
#include <string>
#include <vector>

#include "edit_history.hpp"
#include "material_authoring.hpp"

namespace aurore::editor {

// Authoring of the scene-level environment (ADR-0023 sections 6 and 7, 0024:T004): ImGui-free value
// logic that the Scene panel and the viewport drop share, so it runs under CPU tests. Every
// function changes the scene's environment and records the change in `history` (one undo step per
// edit; inside an open environment interaction consecutive changes merge into one step).

// Writes `after` (nullopt: no environment) as the scene's environment and records the change.
// Nothing is recorded when it equals the current value.
void set_scene_environment(scene_io::Scene& scene, EditHistory& history,
                           const std::optional<world::EnvironmentSettings>& after);

// Makes `asset` the scene's environment, keeping the intensity, yaw and visibility of the
// current one (defaults when there is none). The asset's existence and kind are not checked
// here (an unresolved asset is kept as data); see drop_environment for the checked path.
void assign_scene_environment(scene_io::Scene& scene, EditHistory& history,
                              const core::AssetId& asset);

// Removes the scene's environment (the constant ambient term returns).
void clear_scene_environment(scene_io::Scene& scene, EditHistory& history);

// The drop of a browser environment on a view image: refused (nothing changes, nothing is
// recorded) unless `asset` is an environment of the open project's catalog; otherwise it is
// assigned as one undo step. The message is the one line the editor shows and logs.
[[nodiscard]] AuthoringResult drop_environment(const assets::AssetCatalog& catalog,
                                               scene_io::Scene& scene, EditHistory& history,
                                               const core::AssetId& asset);

// One selectable environment of the project (the Scene panel's combo), by relative path.
struct EnvironmentChoice {
    core::AssetId id;
    std::string name;
};
[[nodiscard]] std::vector<EnvironmentChoice>
environment_choices(const assets::AssetCatalog& catalog);

// How the panel names the current environment asset: its display name, or the id when the
// catalog does not know it (the asset is kept as data, ADR-0023 section 6).
[[nodiscard]] std::string environment_asset_label(const assets::AssetCatalog& catalog,
                                                  const core::AssetId& asset);

} // namespace aurore::editor
