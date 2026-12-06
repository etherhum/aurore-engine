#pragma once

#include <aurore/scene/scene.hpp>

#include "edit_history.hpp"

namespace aurore::editor {

// The "Sky and exposure" section of the docked Scene window (ADR-0033 section 6, 0035:T003): the
// scene's EV100, the computed-sky switch, its aerosol density and ground albedo. The sun is the
// first directional light (rotate it to move the sun). Every edit goes through sky_authoring (one
// undo step each; a drag or a typed value is one step). Call once per frame after
// draw_environment_section, between ImGui::NewFrame() and ImGui::Render(); it appends to the same
// window.
void draw_sky_section(scene::Scene& scene, EditHistory& history);

} // namespace aurore::editor
