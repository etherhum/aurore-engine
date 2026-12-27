#include <aurore/scene_renderer/cover_logic.hpp>

#include <algorithm>
#include <cmath>

namespace aurore::scene_renderer {

namespace {

[[nodiscard]] float followed(float last, float camera, float step) noexcept {
    return std::abs(camera - last) <= step ? last : std::round(camera / step) * step;
}

[[nodiscard]] float amount(float value) noexcept {
    return std::isfinite(value) ? std::clamp(value, 0.0F, 1.0F) : 0.0F;
}

} // namespace

core::Vec3 cover_center(const std::optional<core::Vec3>& last, const core::Vec3& camera) noexcept {
    // Without a last one every coordinate is too far away from it.
    const core::Vec3 from = last.value_or(core::Vec3{HUGE_VALF});
    return {followed(from.x, camera.x, kCoverStep), followed(from.y, camera.y, kCoverHeightStep),
            followed(from.z, camera.z, kCoverStep)};
}

core::Mat4 cover_view_projection(const core::Vec3& center) noexcept {
    constexpr float kScale = 2.0F / kCoverExtent;
    core::Mat4 matrix{0.0F}; // by columns
    matrix[0] = {kScale, 0.0F, 0.0F, 0.0F};
    matrix[1] = {0.0F, 0.0F, -1.0F / kCoverDepthRange, 0.0F};
    matrix[2] = {0.0F, kScale, 0.0F, 0.0F};
    matrix[3] = {-center.x * kScale, -center.z * kScale, 0.5F + (center.y / kCoverDepthRange),
                 1.0F};
    return matrix;
}

CoverParams make_cover_params(const core::Vec3& center, std::uint32_t size) noexcept {
    CoverParams params{};
    params.center[0] = center.x;
    params.center[1] = center.z;
    params.inverse_extent = 1.0F / kCoverExtent;
    params.top = center.y + (0.5F * kCoverDepthRange);
    params.depth_range = kCoverDepthRange;
    params.flags = gpu_layouts::kCoverReadable;
    params.size = size;
    return params;
}

std::optional<glm::uvec2> cover_texel(const CoverParams& params, const glm::vec2& place) noexcept {
    const float u = ((place.x - params.center[0]) * params.inverse_extent) + 0.5F;
    const float v = ((place.y - params.center[1]) * params.inverse_extent) + 0.5F;
    if (!(u >= 0.0F && u < 1.0F && v >= 0.0F && v < 1.0F)) {
        return std::nullopt;
    }
    const auto size = static_cast<float>(params.size);
    return glm::uvec2{static_cast<std::uint32_t>(u * size), static_cast<std::uint32_t>(v * size)};
}

float cover_height(const CoverParams& params, float depth) noexcept {
    return params.top - (params.depth_range * depth);
}

float settled_wetness(float rain) noexcept {
    return std::min(amount(rain) / kSoakingRain, 1.0F);
}

float next_wetness(float wetness, float rain, double seconds) noexcept {
    const float settled = settled_wetness(rain);
    const auto passed = static_cast<float>(std::max(seconds, 0.0));
    if (wetness < settled) {
        return std::min(wetness + (passed * amount(rain) / kWettingSeconds), settled);
    }
    return std::max(wetness - (passed / kDryingSeconds), settled);
}

} // namespace aurore::scene_renderer
