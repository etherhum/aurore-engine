#pragma once

// How the exposure follows the brightness of the image (ADR-0059 Decision 5, 0055:T004): the CPU
// side, and the twins of shaders/exposure.slang and exposure_adapt.comp.slang.

#include <aurore/gpu_layouts/environment.hpp>

#include <cstdint>
#include <span>

namespace aurore::scene_renderer {

using gpu_layouts::ExposureParams;
using gpu_layouts::ExposureState;

// An exposure that adapts. Values that are not finite, and limits outside [core::kMinEv100,
// core::kMaxEv100] or in the wrong order, are brought to the nearest that make sense.
struct AdaptiveExposure {
    float min_ev100 = -4.0F;
    float max_ev100 = 16.0F;
    float compensation = 0.0F;   // EV; above 0 brightens
    float brighten_speed = 2.0F; // EV per second towards a darker place
    float darken_speed = 4.0F;   // the same towards a brighter one
};

// The longest time that one frame adapts for: a hitch does not show as a jump.
inline constexpr double kMaxExposureStep = 0.1; // s

// EV100 minus the default, as the shaders take it: a value that is not finite is the default, and
// others are clamped to the range that a scene may author.
[[nodiscard]] float ev100_offset(float ev100) noexcept;

// About the EV100 that suits a scene lit by a sun or moon of `illuminance` (lux), within the
// limits: what the first frame after a cut is written in before its image is measured. The exposure
// of the frame before could be so far off that the image overflows or goes black.
[[nodiscard]] float opening_ev100(const AdaptiveExposure& settings, float illuminance) noexcept;

// The record of a frame `seconds` after the last one. `at_once` goes to the target in this frame.
[[nodiscard]] ExposureParams make_exposure_params(const AdaptiveExposure& settings, double seconds,
                                                  bool at_once) noexcept;

// The bin of a luminance that was written with the exposure `offset`; whole at its centre.
[[nodiscard]] float exposure_bin(const ExposureParams& params, float offset,
                                 float luminance) noexcept;
// The mean bin of a histogram without its darkest and brightest tenth, or below 0 if it is empty.
[[nodiscard]] float exposure_mean_bin(std::span<const std::uint32_t> histogram) noexcept;
// The exposure after this frame, towards the one that suits the mean bin. It never passes it.
[[nodiscard]] float exposure_after(const ExposureParams& params, float offset, float bin) noexcept;

} // namespace aurore::scene_renderer
