#pragma once

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/sky_settings.hpp>

#include <optional>

#include "edit_history.hpp"

namespace aurore::editor {

// Authoring of the scene's exposure and computed sky (ADR-0033 section 6, 0035:T003): ImGui-free
// value logic behind the Scene panel's "Sky and exposure" section, so it runs under CPU tests.
// Every function changes the scene and records the change in `history` (one undo step per edit;
// inside an open environment interaction consecutive changes merge into one step). Values are
// brought into the range the scene loader accepts first, so what is authored saves and loads
// unchanged; a value that cannot be (not a number) changes nothing.

// The largest aerosol density the panel offers (the loader has no upper bound): thousands of
// times the Earth's is enough to haze a courtyard (0035:T002a evidence).
inline constexpr float kMaxAuthoredAerosolDensity = 10000.0F;

// Writes `after` as the scene's exposure, its EV100 clamped to [core::kMinEv100,
// core::kMaxEv100]. Nothing is recorded when it equals the current value or is not finite.
void set_scene_exposure(scene_io::Scene& scene, EditHistory& history,
                        const world::ExposureSettings& after);

// Writes `after` (nullopt: no computed sky) as the scene's sky, the aerosol density clamped to
// [0, kMaxAuthoredAerosolDensity] and each ground albedo channel to [0, 1]. Nothing is recorded
// when it equals the current value or a value is not finite.
void set_scene_sky(scene_io::Scene& scene, EditHistory& history,
                   const std::optional<world::SkySettings>& after);

// Turns the computed sky on (with the Earth defaults, world::SkySettings{}, when there is none;
// an existing sky is kept) or off.
void enable_scene_sky(scene_io::Scene& scene, EditHistory& history, bool enabled);

} // namespace aurore::editor
