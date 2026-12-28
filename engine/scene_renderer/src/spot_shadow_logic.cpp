#include <aurore/scene_renderer/spot_shadow_logic.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <numbers>

namespace aurore::scene_renderer {

namespace {

// What is nearer to the light than this share of its range casts no shadow: the depth of a map
// grows coarse with the square of the distance over this.
constexpr float kNearShare = 0.002F;
constexpr float kLeastNear = 0.05F; // m
// Texels that the map is wider than the cone, on each side.
constexpr float kMarginTexels = 2.0F;

[[nodiscard]] core::Vec3 vector_of(const float (&values)[3]) noexcept {
    return {values[0], values[1], values[2]};
}

// The cosine of half the outer angle (lighting::spot_cone).
[[nodiscard]] float outer_cosine(const lighting::LightData& light) noexcept {
    return std::clamp(-light.cone_offset / light.cone_scale, 0.0F, 1.0F);
}

} // namespace

SpotShadowChoice choose_spot_shadows(std::span<const SpotShadowCandidate> candidates,
                                     const SpotShadowSlots& held) {
    const auto slot_of = [](const SpotShadowSlots& slots, std::uint64_t key) {
        return std::ranges::find(slots, std::optional(key));
    };
    std::vector<SpotShadowCandidate> order(candidates.begin(), candidates.end());
    for (SpotShadowCandidate& candidate : order) {
        if (slot_of(held, candidate.key) != held.end()) {
            candidate.distance *= kSpotShadowKeepShare;
        }
    }
    std::ranges::sort(order, [](const SpotShadowCandidate& a, const SpotShadowCandidate& b) {
        return a.distance != b.distance ? a.distance < b.distance : a.key < b.key;
    });
    const std::size_t count = std::min(order.size(), held.size());
    const std::span<const SpotShadowCandidate> chosen = std::span(order).first(count);

    SpotShadowChoice choice{.slots = held, .without = {}};
    for (std::optional<std::uint64_t>& slot : choice.slots) {
        if (slot.has_value() &&
            std::ranges::find(chosen, *slot, &SpotShadowCandidate::key) == chosen.end()) {
            slot.reset();
        }
    }
    for (const SpotShadowCandidate& candidate : chosen) {
        if (slot_of(choice.slots, candidate.key) == choice.slots.end()) {
            *std::ranges::find_if(
                choice.slots, [](const auto& slot) { return !slot.has_value(); }) = candidate.key;
        }
    }
    for (const SpotShadowCandidate& candidate : std::span(order).subspan(count)) {
        choice.without.push_back(candidate.key);
    }
    return choice;
}

bool casts_spot_shadow(const lighting::LightData& light) noexcept {
    const core::Vec3 color = vector_of(light.color);
    return light.type == static_cast<std::uint32_t>(lighting::LightType::Spot) &&
           light.intensity > 0.0F && std::max({color.x, color.y, color.z}) > 0.0F &&
           std::isfinite(light.range) && light.range > kLeastNear && light.cone_scale > 0.0F &&
           outer_cosine(light) > 0.0F && core::is_finite(vector_of(light.position_or_direction)) &&
           core::is_finite(vector_of(light.direction));
}

bool spot_in_view(const lighting::LightData& light, const core::Mat4& view_projection) noexcept {
    const core::Vec3 apex = vector_of(light.position_or_direction);
    const core::Vec3 axis = vector_of(light.direction);
    const float half_angle = std::acos(outer_cosine(light));
    core::Vec3 low{0.0F};
    core::Vec3 high{0.0F};
    for (int i = 0; i < 3; ++i) {
        // The furthest that a direction inside the cone goes along the world axis, either way.
        const float angle = std::acos(std::clamp(axis[i], -1.0F, 1.0F));
        const float opposite = std::numbers::pi_v<float> - angle;
        high[i] = std::max(0.0F, std::cos(std::max(angle - half_angle, 0.0F)));
        low[i] = -std::max(0.0F, std::cos(std::max(opposite - half_angle, 0.0F)));
    }
    return !box_outside_view(view_projection, apex + (low * light.range),
                             apex + (high * light.range), true);
}

SpotShadowData make_spot_shadow(const lighting::LightData& light, std::uint32_t map_size) noexcept {
    const core::Vec3 apex = vector_of(light.position_or_direction);
    const core::Vec3 axis = vector_of(light.direction);
    const float cosine = outer_cosine(light);
    const float cone_side = std::sqrt(1.0F - (cosine * cosine)) / cosine; // the tangent
    const auto size = static_cast<float>(map_size);
    const float side = cone_side * size / (size - (2.0F * kMarginTexels));
    const float near_plane = std::max(kLeastNear, light.range * kNearShare);
    const core::Vec3 up =
        std::abs(axis.y) < 0.99F ? core::Vec3{0.0F, 1.0F, 0.0F} : core::Vec3{0.0F, 0.0F, 1.0F};
    const core::Mat4 view_projection =
        core::perspective(2.0F * std::atan(side), 1.0F, near_plane, light.range * 1.001F) *
        glm::lookAt(apex, apex + axis, up);

    SpotShadowData shadow{};
    std::memcpy(shadow.view_projection, glm::value_ptr(view_projection),
                sizeof(shadow.view_projection));
    shadow.texel_size = 2.0F * side / size;
    shadow.texel_uv_size = 1.0F / size;
    return shadow;
}

float spot_shadow_offset(const SpotShadowData& shadow, float depth, float cosine) noexcept {
    const float sine = std::sqrt(std::clamp(1.0F - (cosine * cosine), 0.0F, 1.0F));
    return depth * ((shadow.texel_size * ((3.0F * sine) + 0.5F)) + 1.0e-4F);
}

} // namespace aurore::scene_renderer
