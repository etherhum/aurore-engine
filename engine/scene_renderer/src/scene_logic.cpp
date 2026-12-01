#include <aurore/lighting/cluster_config.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/shadows/cascade_math.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/glm.hpp>
#include <numbers>

namespace aurore::scene_renderer {

bool mirrors_winding(const core::Mat4& model) noexcept {
    return glm::determinant(glm::mat3(model)) < 0.0F;
}

WindingVariant winding_variant(const core::Mat4& model) noexcept {
    return mirrors_winding(model) ? WindingVariant::Clockwise : WindingVariant::CounterClockwise;
}

InstanceData make_instance(const Draw& draw) noexcept {
    InstanceData instance{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            instance.model[column * 4 + row] = draw.model[column][row];
        }
    }
    for (std::size_t i = 0; i < draw.color.size(); ++i) {
        instance.color[i] = draw.color[i];
    }
    instance.entity_index = draw.entity_index;
    instance.entity_generation = draw.entity_generation;
    instance.flags = draw.flags;
    instance.reserved = 0;
    return instance;
}

DrawOrder group_draws_by_winding(std::span<const Draw> draws) {
    DrawOrder result;
    result.order.reserve(draws.size());
    for (std::uint32_t i = 0; i < draws.size(); ++i) {
        if (winding_variant(draws[i].model) == WindingVariant::CounterClockwise) {
            result.order.push_back(i);
        }
    }
    result.clockwise_begin = result.order.size();
    for (std::uint32_t i = 0; i < draws.size(); ++i) {
        if (winding_variant(draws[i].model) == WindingVariant::Clockwise) {
            result.order.push_back(i);
        }
    }
    return result;
}

bool is_drawable(const Draw& draw) noexcept {
    return draw.position_buffer.valid() && draw.attribute_buffer.valid() &&
           draw.index_buffer.valid() && draw.index_count > 0;
}

DrawPlan plan_draws(std::span<const Draw> input) {
    const DrawOrder grouped = group_draws_by_winding(input);
    DrawPlan plan;
    plan.draws.reserve(grouped.order.size());
    plan.instances.reserve(grouped.order.size());
    for (std::size_t position = 0; position < grouped.order.size(); ++position) {
        if (position == grouped.clockwise_begin) {
            plan.clockwise_begin = plan.draws.size();
        }
        const Draw& draw = input[grouped.order[position]];
        if (!is_drawable(draw)) {
            ++plan.skipped;
            continue;
        }
        plan.draws.push_back(draw);
        plan.instances.push_back(make_instance(draw));
    }
    if (grouped.clockwise_begin >= grouped.order.size()) {
        plan.clockwise_begin = plan.draws.size(); // no clockwise draws
    }
    return plan;
}

LightSet prepare_lights(std::span<const lighting::LightData> input) {
    constexpr auto kDirectional = static_cast<std::uint32_t>(lighting::LightType::Directional);
    constexpr auto kPoint = static_cast<std::uint32_t>(lighting::LightType::Point);

    LightSet result;
    result.lights.reserve(1 + input.size());

    // Slot 0: the first directional light, or a zero-intensity placeholder.
    result.lights.emplace_back();
    for (const lighting::LightData& light : input) {
        if (light.type == kDirectional) {
            if (!result.has_sun) {
                result.lights[0] = light;
                result.has_sun = true;
            } else {
                ++result.ignored_directional;
            }
        }
    }
    if (!result.has_sun) {
        result.lights[0] = lighting::LightData{};
        result.lights[0].type = kDirectional;
        result.lights[0].intensity = 0.0F;
    }

    for (const lighting::LightData& light : input) {
        if (light.type != kPoint) {
            continue;
        }
        if (result.lights.size() < lighting::kMaxLights) {
            result.lights.push_back(light);
        } else {
            ++result.ignored_point;
        }
    }
    return result;
}

std::array<shadows::ShadowCascadeData, shadows::kCascadeCount>
fit_shadow_cascades(const core::Camera& camera, const core::Vec3& sun_direction) {
    const auto splits = shadows::compute_cascade_splits<shadows::kCascadeCount>(
        camera.near_plane, camera.far_plane, kCascadeSplitLambda);
    std::array<shadows::ShadowCascadeData, shadows::kCascadeCount> cascades{};
    for (std::uint32_t i = 0; i < shadows::kCascadeCount; ++i) {
        const float cascade_near = (i == 0) ? camera.near_plane : splits[i - 1];
        cascades[i] = shadows::compute_cascade_view_projection(
            camera, cascade_near, splits[i], sun_direction, shadows::kShadowMapResolution);
    }
    return cascades;
}

EnvironmentRecord prepare_environment(const EnvironmentFrame& frame) noexcept {
    EnvironmentRecord record;
    if (frame.map == nullptr || !frame.map->valid() || !frame.brdf_lookup.valid()) {
        return record;
    }
    record.active = true;
    record.cube = frame.map->specular_cube();
    record.brdf_lookup = frame.brdf_lookup;
    record.params = frame.map->params();
    record.params.intensity =
        std::isfinite(frame.intensity) ? std::max(frame.intensity, 0.0F) : 0.0F;
    const double yaw = std::isfinite(frame.yaw_degrees)
                           ? static_cast<double>(frame.yaw_degrees) * std::numbers::pi / 180.0
                           : 0.0;
    record.params.yaw_cos = static_cast<float>(std::cos(yaw));
    record.params.yaw_sin = static_cast<float>(std::sin(yaw));
    record.background = frame.background;
    return record;
}

BackgroundBasis background_basis(const core::Camera& camera) noexcept {
    const core::Vec3 forward = glm::normalize(camera.target - camera.position);
    const core::Vec3 right = glm::normalize(glm::cross(forward, camera.up));
    const core::Vec3 up = glm::cross(right, forward);
    const float tan_half = std::tan(camera.fov_radians * 0.5F);
    return {.forward = forward,
            .right_scaled = right * (tan_half * camera.aspect),
            .up_scaled = up * tan_half};
}

} // namespace aurore::scene_renderer
