#pragma once

// The scene-level exposure and sky (ADR-0033 sections 5 and 6, 0035:T001b): plain data saved as the
// optional root entries `exposure` and `sky` of scene format version 2. The renderer turns them
// into its own records; this module only stores, saves and parses them.

#include <aurore/core/light_units.hpp>

#include <array>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace aurore::scene {

// The manual exposure of the scene's lit view (automatic exposure is a non-goal).
struct ExposureSettings {
    // The exposure value at ISO 100; the radiance multiplier is core::exposure_from_ev100(ev100).
    // In [core::kMinEv100, core::kMaxEv100].
    float ev100 = core::kDefaultEv100;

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

// The scene file's `exposure` object: {"ev100"}.
[[nodiscard]] nlohmann::json exposure_settings_to_json(const ExposureSettings& settings);
// The scene file's `sky` object: {"aerosol_density", "ground_albedo"}.
[[nodiscard]] nlohmann::json sky_settings_to_json(const SkySettings& settings);

struct ExposureParse {
    std::optional<ExposureSettings> settings; // empty when the value is malformed
    std::string error;                        // the one cause when it is
};
struct SkyParse {
    std::optional<SkySettings> settings; // empty when the value is malformed
    std::string error;                   // the one cause when it is
};

// Parses an `exposure` value: an object whose optional `ev100` (default 15) is a number in
// [core::kMinEv100, core::kMaxEv100].
// Anything else is malformed. Never throws.
[[nodiscard]] ExposureParse exposure_settings_from_json(const nlohmann::json& value);

// Parses a `sky` value: an object whose optional `aerosol_density` (default 1) is a finite number
// >= 0 and whose optional `ground_albedo` (default black) is three finite numbers in [0, 1].
// Anything else is malformed. Never throws.
[[nodiscard]] SkyParse sky_settings_from_json(const nlohmann::json& value);

} // namespace aurore::scene
