#include <aurore/core/light_units.hpp>
#include <aurore/scene_renderer/exposure_logic.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace aurore::scene_renderer {

namespace {

// shaders/exposure.slang explains these.
constexpr float kLowPart = 0.1F;
constexpr float kHighPart = 0.9F;
constexpr float kEase = 0.5F;
constexpr float kMeter = 8.0F * 1.2F;
// How far beyond the limits the histogram tells brightness apart (EV).
constexpr float kMargin = 8.0F;

[[nodiscard]] float finite_or(float value, float otherwise) noexcept {
    return std::isfinite(value) ? value : otherwise;
}

} // namespace

float ev100_offset(float ev100) noexcept {
    return std::isfinite(ev100)
               ? std::clamp(ev100, core::kMinEv100, core::kMaxEv100) - core::kDefaultEv100
               : 0.0F;
}

float opening_ev100(const AdaptiveExposure& settings, float illuminance) noexcept {
    // A ground that reflects a fifth of the light, seen by a meter of 12.5 for ISO 100.
    constexpr float kGround = 0.2F * std::numbers::inv_pi_v<float> * 8.0F;
    const ExposureParams limits = make_exposure_params(settings, 0.0, true);
    const float suits = std::log2(std::max(finite_or(illuminance, 0.0F), 1e-6F) * kGround);
    return std::clamp(suits - core::kDefaultEv100, limits.lowest, limits.highest) +
           core::kDefaultEv100;
}

ExposureParams make_exposure_params(const AdaptiveExposure& settings, double seconds,
                                    bool at_once) noexcept {
    constexpr AdaptiveExposure kDefault{};
    const auto step = static_cast<float>(
        std::isfinite(seconds) ? std::clamp(seconds, 0.0, kMaxExposureStep) : 0.0);
    ExposureParams params{};
    params.lowest = ev100_offset(finite_or(settings.min_ev100, kDefault.min_ev100));
    params.highest =
        std::max(params.lowest, ev100_offset(finite_or(settings.max_ev100, kDefault.max_ev100)));
    params.compensation = finite_or(settings.compensation, 0.0F);
    params.brighten =
        std::max(finite_or(settings.brighten_speed, kDefault.brighten_speed), 0.0F) * step;
    params.darken = std::max(finite_or(settings.darken_speed, kDefault.darken_speed), 0.0F) * step;
    params.first_bin = params.lowest + params.compensation - kMargin;
    params.bins_per_ev = static_cast<float>(gpu_layouts::kExposureBins - 1) /
                         (params.highest - params.lowest + (2.0F * kMargin));
    params.at_once = at_once ? 1U : 0U;
    return params;
}

float exposure_bin(const ExposureParams& params, float offset, float luminance) noexcept {
    const float suits = std::log2(std::clamp(luminance, 1e-10F, 65504.0F) * kMeter) + offset;
    return std::clamp((suits - params.first_bin) * params.bins_per_ev, 0.0F,
                      static_cast<float>(gpu_layouts::kExposureBins - 1));
}

float exposure_mean_bin(std::span<const std::uint32_t> histogram) noexcept {
    float total = 0.0F;
    for (const std::uint32_t count : histogram) {
        total += static_cast<float>(count);
    }
    const float low = total * kLowPart;
    const float high = total * kHighPart;
    float passed = 0.0F;
    float counted = 0.0F;
    float sum = 0.0F;
    for (std::size_t bin = 0; bin < histogram.size(); ++bin) {
        const auto count = static_cast<float>(histogram[bin]);
        const float part = std::max(std::min(passed + count, high) - std::max(passed, low), 0.0F);
        sum += part * static_cast<float>(bin);
        counted += part;
        passed += count;
    }
    return counted > 0.0F ? sum / counted : -1.0F;
}

float exposure_after(const ExposureParams& params, float offset, float bin) noexcept {
    if (bin < 0.0F) {
        return offset;
    }
    const float suits = params.first_bin + (bin / params.bins_per_ev) - params.compensation;
    const float wanted = std::clamp(suits, params.lowest, params.highest);
    if (params.at_once != 0) {
        return wanted;
    }
    const float away = wanted - offset;
    const float most = away > 0.0F ? params.darken : params.brighten;
    const float moved = std::min(most, std::abs(away) * (1.0F - std::exp(-most / kEase)));
    return offset + (away > 0.0F ? moved : -moved);
}

} // namespace aurore::scene_renderer
