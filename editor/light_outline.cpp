#include "light_outline.hpp"

#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>

#include "light_feed.hpp"

namespace aurore::editor {

namespace {

struct Cone {
    core::Vec3 tip{};
    core::Vec3 direction{};
    float range = 0.0F;
    float outer = 0.0F; // half angles in radians
    float inner = 0.0F;
};

[[nodiscard]] std::optional<Cone> cone_of(const world::Light& light, const core::Mat4& world) {
    const std::optional<core::Vec3> direction = light_direction(world);
    const core::Vec3 tip(world[3]);
    if (light.type != world::LightType::Spot || !direction || !core::is_finite(tip) ||
        !std::isfinite(light.range) || !(light.range > 0.0F) ||
        !(light.outer_angle_degrees > 0.0F && light.outer_angle_degrees < 180.0F) ||
        !(light.inner_angle_degrees >= 0.0F &&
          light.inner_angle_degrees <= light.outer_angle_degrees)) {
        return std::nullopt;
    }
    return Cone{.tip = tip,
                .direction = *direction,
                .range = light.range,
                .outer = glm::radians(0.5F * light.outer_angle_degrees),
                .inner = glm::radians(0.5F * light.inner_angle_degrees)};
}

} // namespace

std::vector<WorldSegment> spot_outline_segments(const world::Light& light,
                                                const core::Mat4& world) {
    std::vector<WorldSegment> out;
    const std::optional<Cone> cone = cone_of(light, world);
    if (!cone) {
        return out;
    }
    // Two axes across the cone that turn with the entity.
    const core::Vec3& forward = cone->direction;
    core::Vec3 side(world[0]);
    side -= forward * glm::dot(side, forward);
    if (!core::is_finite(side) || !(glm::length(side) > 1.0e-6F)) {
        side = glm::cross(forward, std::abs(forward.y) > 0.9F ? core::Vec3(1.0F, 0.0F, 0.0F)
                                                              : core::Vec3(0.0F, 1.0F, 0.0F));
    }
    side = glm::normalize(side);
    const core::Vec3 up = glm::cross(side, forward);

    out.reserve(kSpotOutlineSegments);
    const core::Vec3 center = cone->tip + forward * (cone->range * std::cos(cone->outer));
    const float radius = cone->range * std::sin(cone->outer);
    for (const core::Vec3& across : std::array{side, up, -side, -up}) {
        out.push_back({cone->tip, center + across * radius});
    }
    append_circle(out, center, side, up, radius);
    append_circle(out, cone->tip + forward * (cone->range * std::cos(cone->inner)), side, up,
                  cone->range * std::sin(cone->inner));
    return out;
}

std::optional<LitSphere> spot_bounds(const world::Light& light, const core::Mat4& world) {
    const std::optional<Cone> cone = cone_of(light, world);
    if (!cone) {
        return std::nullopt;
    }
    // A narrow cone: the sphere through its tip and its circle. A wide one: that around the circle.
    const bool narrow = cone->outer <= glm::quarter_pi<float>();
    const float distance =
        narrow ? 0.5F * cone->range / std::cos(cone->outer) : cone->range * std::cos(cone->outer);
    return LitSphere{.center = cone->tip + cone->direction * distance,
                     .radius = narrow ? distance : cone->range * std::sin(cone->outer)};
}

} // namespace aurore::editor
