#pragma once

#include <aurore/assets/asset_catalog.hpp>
#include <aurore/scene_io/scene.hpp>

#include "edit_history.hpp"
#include "environment_state.hpp"

namespace aurore::editor {

// The "Environment" section of the docked Scene window (ADR-0023 section 6, 0024:T004): an asset
// combo over the project's environments plus None, the intensity, the yaw in degrees about +Y and
// the show-as-background flag, and a status line. Every edit goes through environment_authoring
// (one undo step each; a drag or a typed value is one step). Call once per frame after
// draw_scene_io_panel, between kit::begin_frame() and kit::end_frame(); it appends to the same
// window.
void draw_environment_section(scene_io::Scene& scene, EditHistory& history,
                              const assets::AssetCatalog& catalog, const EnvironmentStatus& status);

} // namespace aurore::editor
