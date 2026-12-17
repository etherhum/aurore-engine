#include "light_feed.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/glm.hpp>

namespace aurore::editor {

namespace {

[[nodiscard]] bool finite_non_negative(float value) noexcept {
    return std::isfinite(value) && value >= 0.0F;
}

[[nodiscard]] float to_non_negative(float value) noexcept {
    return std::isfinite(value) && value > 0.0F ? value : 0.0F;
}

struct Source {
    std::uint32_t index = 0;
    world::Light light;
    core::Mat4 world{1.0F};
};

// The entry the shader reads, or false for a light whose values or world transform give no
// finite direction/position (a corrupt scene value, a zero scale).
[[nodiscard]] bool make_light_data(const Source& source, lighting::LightData& out) noexcept {
    const world::Light& light = source.light;
    if (!finite_non_negative(light.color[0]) || !finite_non_negative(light.color[1]) ||
        !finite_non_negative(light.color[2]) || !finite_non_negative(light.intensity) ||
        !std::isfinite(light.range)) {
        return false;
    }

    core::Vec3 vector{};
    if (light.type == world::LightType::Directional) {
        // -Z of the world matrix, scale ignored (ADR-0020 section 5).
        const core::Vec3 axis{source.world[2]};
        const float length = glm::length(axis);
        if (!std::isfinite(length) || length < 1.0e-12F) {
            return false;
        }
        vector = -axis / length;
    } else {
        vector = core::Vec3{source.world[3]};
    }
    if (!std::isfinite(vector.x) || !std::isfinite(vector.y) || !std::isfinite(vector.z)) {
        return false;
    }

    out = lighting::LightData{};
    out.position_or_direction[0] = vector.x;
    out.position_or_direction[1] = vector.y;
    out.position_or_direction[2] = vector.z;
    out.range = light.type == world::LightType::Point ? light.range : 0.0F;
    out.color[0] = light.color[0];
    out.color[1] = light.color[1];
    out.color[2] = light.color[2];
    out.intensity = light.intensity;
    out.type = static_cast<std::uint32_t>(light.type == world::LightType::Point
                                              ? lighting::LightType::Point
                                              : lighting::LightType::Directional);
    return true;
}

} // namespace

void collect_light_feed(ecs::Registry& registry, LightFeed& out) {
    out = LightFeed{};

    std::vector<Source> sources;
    for (auto [entity, transform, light] : ecs::View<world::Transform, world::Light>(registry)) {
        static_cast<void>(transform);
        // A light created this frame has no world transform until the next propagation.
        if (!registry.has<world::WorldTransform>(entity)) {
            continue;
        }
        sources.push_back(Source{.index = entity.index,
                                 .light = light,
                                 .world = registry.get<world::WorldTransform>(entity).matrix});
    }
    // The View's order is storage order, not creation order: the sun must not change when
    // unrelated components are added or removed.
    std::ranges::sort(sources, {}, &Source::index);

    out.lights.reserve(sources.size());
    for (const Source& source : sources) {
        lighting::LightData data;
        if (!make_light_data(source, data)) {
            ++out.unusable;
            continue;
        }
        if (source.light.type == world::LightType::Directional) {
            if (out.directional == 0) {
                out.sun_casts_shadows = source.light.cast_shadows;
            }
            ++out.directional;
        } else {
            ++out.point;
        }
        out.lights.push_back(data);
    }
}

void clamp_light_values(world::Light& light) noexcept {
    for (float& channel : light.color) {
        channel = to_non_negative(channel);
    }
    light.intensity = to_non_negative(light.intensity);
    const float minimum = light.type == world::LightType::Point ? kMinPointLightRange : 0.0F;
    light.range = std::isfinite(light.range) ? std::max(light.range, minimum) : minimum;
}

std::string light_count_text(const LightSummary& summary) {
    if (summary.directional == 0 && summary.point == 0) {
        return "No lights in the scene";
    }
    return "Lights: " + std::to_string(summary.directional) + " directional, " +
           std::to_string(summary.point) + " point";
}

std::string light_warning_text(const LightSummary& summary) {
    std::string text;
    const auto add = [&text](const std::string& line) {
        if (!text.empty()) {
            text += "; ";
        }
        text += line;
    };
    if (summary.ignored_directional != 0) {
        add(std::to_string(summary.ignored_directional) +
            " directional light(s) ignored (only the first is the sun)");
    }
    if (summary.ignored_point != 0) {
        add(std::to_string(summary.ignored_point) + " point light(s) ignored (at most " +
            std::to_string(lighting::kMaxLights - 1U) + " next to the sun)");
    }
    if (summary.unusable != 0) {
        add(std::to_string(summary.unusable) + " light(s) skipped (invalid value or transform)");
    }
    return text;
}

} // namespace aurore::editor
