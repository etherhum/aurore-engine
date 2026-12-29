#pragma once

// The scene-level exposure and sky (ADR-0033 sections 5 and 6, 0035:T001b): plain data saved as the
// optional root entries `exposure` and `sky` of scene format version 2. The renderer turns them
// into its own records.

#include <aurore/core/light_units.hpp>

#include <array>

namespace aurore::world {

// The exposure of the scene's lit view.
struct ExposureSettings {
    // The exposure value at ISO 100; the radiance multiplier is core::exposure_from_ev100(ev100).
    // In [core::kMinEv100, core::kMaxEv100].
    float ev100 = core::kDefaultEv100;

    // The exposure that adapts to the image (ADR-0059 Decision 5). Saved since scene version 11 and
    // without effect before 0055:T004.
    bool adaptive = false;       // false: `ev100` always
    float min_ev100 = -4.0F;     // the limits, in [core::kMinEv100, core::kMaxEv100]; min <= max
    float max_ev100 = 16.0F;     //
    float compensation = 0.0F;   // EV; above 0 brightens; in [-10, 10]
    float brighten_speed = 2.0F; // EV per second towards a darker place, in [0.05, 100]
    float darken_speed = 4.0F;   // the same towards a brighter one

    [[nodiscard]] friend bool operator==(const ExposureSettings&,
                                         const ExposureSettings&) = default;
};

// The computed sky's settings; their presence turns the sky on (the Earth defaults otherwise).
struct SkySettings {
    // Multiplies the aerosol (Mie) scattering and extinction; 1 = the Earth default. Finite, >= 0.
    float aerosol_density = 1.0F;
    // Lambertian ground reflectance per linear RGB channel, each in [0, 1].
    std::array<float, 3> ground_albedo{0.0F, 0.0F, 0.0F};

    [[nodiscard]] friend bool operator==(const SkySettings&, const SkySettings&) = default;
};

} // namespace aurore::world
