#pragma once

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/fog_settings.hpp>

#include <optional>

#include "edit_history.hpp"

namespace aurore::editor {

// Authoring of the scene's volumetric height fog (ADR-0034 sections 3 and 7, 0036:T003): ImGui-free
// value logic behind the Scene panel's "Volumetric fog" section, so it runs under CPU tests. Like
// sky_authoring, every change is recorded in `history` (one undo step per edit; inside an open
// environment interaction consecutive changes merge into one step), values are brought into the
// range the scene loader accepts first, so what is authored saves and loads unchanged, and a value
// that is not finite changes nothing.

// The largest density (1/m) and height falloff (1/m) the panel offers (the loader has no upper
// bound): 1/m already hides geometry a few metres away.
inline constexpr float kMaxAuthoredFogDensity = 1.0F;
inline constexpr float kMaxAuthoredFogHeightFalloff = 10.0F;
// The noise feature size (m) range the panel offers; the loader needs it > 0.
inline constexpr float kMinAuthoredFogNoiseScale = 0.1F;
inline constexpr float kMaxAuthoredFogNoiseScale = 1000.0F;

// Writes `after` (nullopt: no fog) as the scene's fog. The density and the height falloff are
// clamped to [0, their authored maximum], each albedo channel and the noise strength to [0, 1],
// the anisotropy to [-world::kFogMaxAnisotropy, world::kFogMaxAnisotropy], the noise scale to
// [kMinAuthoredFogNoiseScale, kMaxAuthoredFogNoiseScale] and the volumetric distance to
// [world::kFogMinVolumetricDistance, world::kFogMaxVolumetricDistance]; the base height is kept.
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
