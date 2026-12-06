#pragma once

// Physical light units and the manual exposure (ADR-0033 section 5, 0035:T001b). A directional
// light's intensity is illuminance in lux, a point light's is luminous intensity in candela and an
// HDR environment's intensity is a radiance multiplier in cd/m2 per unit of its image. The lit
// view multiplies radiance by exposure_from_ev100(ev100) before the tone map (the saturation-based
// exposure of the Frostbite course, H = 1.2 * 2^EV100).

#include <algorithm>
#include <cmath>

namespace aurore::core {

// The exposure a scene without an `exposure` entry uses (ADR-0033 section 6).
inline constexpr float kDefaultEv100 = 15.0F;
// The EV100 range a scene may author (beyond a starlit night and a snow field in sunlight); the
// scene loader refuses a value outside it and exposure_from_ev100 clamps to it, so the exposure is
// always a finite, non-zero multiplier.
inline constexpr float kMinEv100 = -20.0F;
inline constexpr float kMaxEv100 = 40.0F;

// K = 1.2 * 2^15: the factor between the relative intensities of scene format version 1 and the
// physical units. Version 1 intensities times K, seen at the default EV100 of 15, give exactly
// the old radiance (the version 1 to 2 migration, ADR-0033 section 6).
inline constexpr float kRelativeIntensityScale = 1.2F * 32768.0F;

// The radiance multiplier of an exposure value: 1 / (1.2 * 2^ev100). A non-finite EV100 is the
// default; a finite one is clamped to [kMinEv100, kMaxEv100].
[[nodiscard]] inline float exposure_from_ev100(float ev100) noexcept {
    const float value =
        std::isfinite(ev100) ? std::clamp(ev100, kMinEv100, kMaxEv100) : kDefaultEv100;
    return 1.0F / (1.2F * std::exp2(value));
}

} // namespace aurore::core
