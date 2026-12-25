#pragma once

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/fog_settings.hpp>

#include <optional>

#include "edit_history.hpp"

namespace aurore::editor {

// Authoring of the scene's volumetric height fog (ADR-0034 sections 3 and 7, 0036:T003): ImGui-free
// value logic behind the Inspector's "Volumetric fog" section, so it runs under CPU tests. Like
// sky_authoring, every change is recorded in `history` (one undo step per edit; inside an open
// environment interaction consecutive changes merge into one step), values are brought into the
// range the scene loader accepts first, so what is authored saves and loads unchanged, and a value
// that is not finite changes nothing.

// Writes `after` (nullopt: no fog) as the scene's fog. The density and the height falloff are
// clamped to [0, their authored maximum], each albedo channel and the noise strength to [0, 1],
// the anisotropy to [-world::kFogMaxAnisotropy, world::kFogMaxAnisotropy], the noise scale to
// [world::kMinAuthoredFogNoiseScale, world::kMaxAuthoredFogNoiseScale] and the volumetric distance
// to [world::kFogMinVolumetricDistance, world::kFogMaxVolumetricDistance]; the base height is kept.
// Nothing is recorded when it equals the current value or a value is not finite.
void set_scene_fog(scene_io::Scene& scene, EditHistory& history,
                   const std::optional<world::FogSettings>& after);

// Writes `after` as the scene's wind (ADR-0037 section 5), which the fog's noise drifts with: the
// velocity is kept, the gustiness clamped to [0, 1]. Nothing is recorded when it equals the
// current value or a value is not finite.
void set_scene_wind(scene_io::Scene& scene, EditHistory& history, const world::WindSettings& after);

// Turns the fog on (with the defaults, world::FogSettings{}, when there is none; an existing fog
// is kept) or off.
void enable_scene_fog(scene_io::Scene& scene, EditHistory& history, bool enabled);

} // namespace aurore::editor
