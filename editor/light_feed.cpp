#include "light_feed.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "entity_name.hpp"

namespace aurore::editor {

namespace {

[[nodiscard]] bool finite_non_negative(float value) noexcept {
    return std::isfinite(value) && value >= 0.0F;
}

[[nodiscard]] std::uint64_t light_key(ecs::Entity entity) noexcept {
    return (std::uint64_t{entity.generation} << 32U) | entity.index;
}

struct Source {
    ecs::Entity entity;
    world::Light light;
    core::Mat4 world{1.0F};
};

// The entry the shader reads, or false for a light whose values or world transform give no
// finite direction/position (a corrupt scene value, a zero scale).
[[nodiscard]] bool make_light_data(const Source& source, lighting::LightData& out) noexcept {
    const world::Light& light = source.light;
    if (!finite_non_negative(light.color[0]) || !finite_non_negative(light.color[1]) ||
        !finite_non_negative(light.color[2]) || !finite_non_negative(light.intensity) ||
        !std::isfinite(light.range) || !finite_non_negative(light.fog_strength) ||
        !std::isfinite(light.inner_angle_degrees) || !std::isfinite(light.outer_angle_degrees)) {
        return false;
    }

    const std::optional<core::Vec3> direction = light_direction(source.world);
    const core::Vec3 position{source.world[3]};
    const bool directional = light.type == world::LightType::Directional;
    if ((light.type != world::LightType::Point && !direction) ||
        (!directional && !core::is_finite(position))) {
        return false;
    }
    const core::Vec3 vector = directional ? *direction : position;

    out = lighting::LightData{};
    out.position_or_direction[0] = vector.x;
    out.position_or_direction[1] = vector.y;
    out.position_or_direction[2] = vector.z;
    out.range = directional ? 0.0F : light.range;
    out.color[0] = light.color[0];
    out.color[1] = light.color[1];
    out.color[2] = light.color[2];
    out.intensity = light.intensity;
    out.fog_strength = light.fog_strength;
    switch (light.type) {
    case world::LightType::Directional:
        out.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
        break;
    case world::LightType::Point:
        out.type = static_cast<std::uint32_t>(lighting::LightType::Point);
        break;
    case world::LightType::Spot: {
        out.type = static_cast<std::uint32_t>(lighting::LightType::Spot);
        out.direction[0] = direction->x;
        out.direction[1] = direction->y;
        out.direction[2] = direction->z;
        const lighting::SpotCone cone =
            lighting::spot_cone(light.inner_angle_degrees, light.outer_angle_degrees);
        out.cone_scale = cone.scale;
        out.cone_offset = cone.offset;
        break;
    }
    }
    return true;
}

} // namespace

std::optional<core::Vec3> light_direction(const core::Mat4& world) noexcept {
    const core::Vec3 axis{world[2]};
    const float length = glm::length(axis);
    if (!std::isfinite(length) || length < 1.0e-12F) {
        return std::nullopt;
    }
    return -axis / length;
}

void collect_light_feed(ecs::Registry& registry, LightFeed& out,
                        const std::optional<glm::quat>& sun_rotation) {
    out = LightFeed{};

    std::vector<Source> sources;
    for (auto [entity, transform, light] : ecs::View<world::Transform, world::Light>(registry)) {
        static_cast<void>(transform);
        // A light created this frame has no world transform until the next propagation.
        if (!registry.has<world::WorldTransform>(entity)) {
            continue;
        }
        sources.push_back(Source{.entity = entity,
                                 .light = light,
                                 .world = registry.get<world::WorldTransform>(entity).matrix});
    }
    // The View's order is storage order, not creation order: the sun must not change when
    // unrelated components are added or removed.
    std::ranges::sort(sources, {}, [](const Source& source) { return source.entity.index; });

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
                if (sun_rotation.has_value()) {
                    out.turned_sun = {.entity = source.entity, .rotation = *sun_rotation};
                    const core::Vec3 direction = *sun_rotation * core::Vec3{0.0F, 0.0F, -1.0F};
                    data.position_or_direction[0] = direction.x;
                    data.position_or_direction[1] = direction.y;
                    data.position_or_direction[2] = direction.z;
                }
            }
            ++out.directional;
        } else if (source.light.type == world::LightType::Spot) {
            ++out.spot;
            if (source.light.cast_shadows) {
                out.spot_shadows.push_back({.light = static_cast<std::uint32_t>(out.lights.size()),
                                            .key = light_key(source.entity)});
            }
        } else {
            ++out.point;
        }
        out.lights.push_back(data);
    }
}

std::vector<std::string> light_labels(const ecs::Registry& registry,
                                      std::span<const std::uint64_t> keys) {
    std::vector<std::string> labels;
    for (const std::uint64_t key : keys) {
        const ecs::Entity entity{.index = static_cast<std::uint32_t>(key),
                                 .generation = static_cast<std::uint32_t>(key >> 32U)};
        if (registry.valid(entity)) {
            labels.push_back(entity_label(registry, entity));
        }
    }
    return labels;
}

std::string light_count_text(const LightSummary& summary) {
    if (summary.directional == 0 && summary.point == 0 && summary.spot == 0) {
        return "No lights in the scene";
    }
    return "Lights: " + std::to_string(summary.directional) + " directional, " +
           std::to_string(summary.point) + " point, " + std::to_string(summary.spot) + " spot";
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
    if (summary.ignored_punctual != 0) {
        add(std::to_string(summary.ignored_punctual) + " point or spot light(s) ignored (at most " +
            std::to_string(lighting::kMaxLights - 1U) + " next to the sun)");
    }
    if (summary.clusters_overflow) {
        add("more than " + std::to_string(lighting::kMaxLightsPerCluster) +
            " lights overlap in part of the view, some are missing there");
    }
    if (!summary.without_shadow.empty()) {
        std::string names;
        for (const std::string& name : summary.without_shadow) {
            names += (names.empty() ? "" : ", ") + name;
        }
        add("no shadow from " + names + " (at most " +
            std::to_string(scene_renderer::kSpotShadowCount) + " spots in view cast one)");
    }
    if (summary.unusable != 0) {
        add(std::to_string(summary.unusable) + " light(s) skipped (invalid value or transform)");
    }
    return text;
}

} // namespace aurore::editor
