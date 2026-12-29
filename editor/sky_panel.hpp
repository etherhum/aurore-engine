#pragma once

#include <aurore/scene_io/scene.hpp>

#include <optional>

#include "edit_history.hpp"

namespace aurore::editor {

// Sections of the scene's settings in the Inspector (0051:T004). Each draws into the current
// window; a drag or a typed value is one undo step.

// "Sky and exposure" (ADR-0033 section 6): the scene's EV100, the computed-sky switch, its aerosol
// density and ground albedo. The sun is the first directional light (rotate it to move the sun,
// unless the time of day does).
void draw_sky_section(scene_io::Scene& scene, EditHistory& history);

// What the scene's time of day does in this frame.
struct ClockStatus {
    std::optional<double> play_hour; // the hour in Play
    bool has_sun = false;            // a directional light follows it
};

// "Time of day" (ADR-0059): the switch, the hour, how it passes in Play, the path of the sun and
// the phase of the moon.
void draw_time_section(scene_io::Scene& scene, EditHistory& history, const ClockStatus& status);

// "Volumetric fog" (ADR-0034 sections 3 and 7): the fog switch, its density, base height, height
// falloff, albedo, anisotropy, noise and volumetric distance.
void draw_fog_section(scene_io::Scene& scene, EditHistory& history);

// "Clouds" (ADR-0055): the switch, the two layers and their density. They need the computed sky.
void draw_clouds_section(scene_io::Scene& scene, EditHistory& history);

// "Particles" (ADR-0056): the amounts of dust, pollen, leaves, rain and snow, and the leaves'
// colours.
void draw_particles_section(scene_io::Scene& scene, EditHistory& history);

// "Weather" (ADR-0055 Decision 7): the switch, the states with their clouds, fog, wind and
// particles, the current one, and the sequence that Play follows. The sections of the scene's own,
// which it replaces, then have no fields.
void draw_weather_section(scene_io::Scene& scene, EditHistory& history);

// "Wind" (ADR-0037 section 5): the plants, the grass, the fog and the clouds share it.
void draw_wind_section(scene_io::Scene& scene, EditHistory& history);

} // namespace aurore::editor
