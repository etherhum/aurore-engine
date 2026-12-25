#pragma once

#include <aurore/scene_io/scene.hpp>

#include "edit_history.hpp"

namespace aurore::editor {

// The "Sky and exposure" section of the docked Scene window (ADR-0033 section 6, 0035:T003): the
// scene's EV100, the computed-sky switch, its aerosol density and ground albedo. The sun is the
// first directional light (rotate it to move the sun). Every edit goes through sky_authoring (one
// undo step each; a drag or a typed value is one step). Call once per frame after
// draw_environment_section, between kit::begin_frame() and kit::end_frame(); it appends to the same
// window.
void draw_sky_section(scene_io::Scene& scene, EditHistory& history);

// The "Volumetric fog" section of the same window (ADR-0034 sections 3 and 7, 0036:T003): the fog
// switch, its density, base height, height falloff, albedo, anisotropy, noise (strength, scale,
// wind) and volumetric distance, every edit through fog_authoring (one undo step each). Call once
// per frame after draw_sky_section.
void draw_fog_section(scene_io::Scene& scene, EditHistory& history);

} // namespace aurore::editor
