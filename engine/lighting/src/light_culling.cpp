#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/light_culling.hpp>

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vec4.hpp>
#include <iterator>
#include <vector>

namespace aurore::lighting {

namespace {

constexpr float kConeCullingSlack = 1e-4F; // light_culling.comp.slang's

struct ViewLight {
    glm::vec3 position;
    glm::vec3 direction;
    const LightData* light;
};

[[nodiscard]] ViewLight to_view(const LightData& light, const glm::mat4& view) noexcept {
    const glm::vec4 position{light.position_or_direction[0], light.position_or_direction[1],
                             light.position_or_direction[2], 1.0F};
    const glm::vec4 direction{light.direction[0], light.direction[1], light.direction[2], 0.0F};
    return {.position = glm::vec3(view * position),
            .direction = glm::vec3(view * direction),
            .light = &light};
}

[[nodiscard]] bool reaches(const ViewLight& entry, const ClusterBounds& bounds) noexcept {
    const LightData& light = *entry.light;
    const glm::vec3 d = entry.position - glm::clamp(entry.position, bounds.low, bounds.high);
    if (glm::dot(d, d) > light.range * light.range) {
        return false;
    }
    return light.type != static_cast<std::uint32_t>(LightType::Spot) ||
           cone_reaches_sphere(entry.position, entry.direction, light.cone_scale, light.cone_offset,
                               (bounds.low + bounds.high) * 0.5F,
                               glm::length(bounds.high - bounds.low) * 0.5F);
}

} // namespace

ClusterBounds cluster_bounds(const ClusterView& view, std::uint32_t tile_x, std::uint32_t tile_y,
                             std::uint32_t slice) noexcept {
    const auto depth = [&view](std::uint32_t index) {
        return view.near_plane *
               std::pow(view.far_plane / view.near_plane,
                        static_cast<float>(index) / static_cast<float>(kClusterGridZ));
    };
    const auto side = [](std::uint32_t tile, std::uint32_t count) {
        return (static_cast<float>(tile) / static_cast<float>(count) * 2.0F) - 1.0F;
    };
    const float tan_x = view.tan_half_fov_y * view.aspect;
    const float left = side(tile_x, kClusterGridX) * tan_x;
    const float right = side(tile_x + 1, kClusterGridX) * tan_x;
    // The first row of tiles is the top of the screen, and view space has +Y up.
    const float top = -side(tile_y, kClusterGridY) * view.tan_half_fov_y;
    const float bottom = -side(tile_y + 1, kClusterGridY) * view.tan_half_fov_y;
    const float z_near = depth(slice);
    const float z_far = depth(slice + 1);
    return {.low = {std::min(left * z_near, left * z_far),
                    std::min(bottom * z_near, bottom * z_far), -z_far},
            .high = {std::max(right * z_near, right * z_far), std::max(top * z_near, top * z_far),
                     -z_near}};
}

bool cone_reaches_sphere(const glm::vec3& apex, const glm::vec3& axis, float cone_scale,
                         float cone_offset, const glm::vec3& centre, float radius) noexcept {
    const float cos_outer = std::clamp(-cone_offset / cone_scale, 0.0F, 1.0F);
    const float sin_outer = std::sqrt(1.0F - (cos_outer * cos_outer));
    const glm::vec3 offset = centre - apex;
    const float along = glm::dot(offset, axis);
    const float across = glm::length(offset - (axis * along));
    const float reach = radius + (glm::length(offset) * kConeCullingSlack);
    return (cos_outer * across) - (sin_outer * along) <= reach && along >= -reach;
}

bool light_reaches_cluster(const LightData& light, const glm::mat4& view,
                           const ClusterBounds& bounds) noexcept {
    return is_punctual(light) && reaches(to_view(light, view), bounds);
}

bool clusters_overflow(std::span<const LightData> lights, const ClusterView& view) {
    if (static_cast<std::size_t>(std::ranges::count_if(lights, is_punctual)) <=
        kMaxLightsPerCluster) {
        return false;
    }
    std::vector<ViewLight> entries;
    entries.reserve(lights.size());
    for (const LightData& light : lights) {
        if (is_punctual(light)) {
            entries.push_back(to_view(light, view.view));
        }
    }
    // From a whole slice to a row of it to a cluster: most lights and places fall out early.
    std::vector<ViewLight> in_slice;
    std::vector<ViewLight> in_row;
    const auto keep = [](const std::vector<ViewLight>& from, std::vector<ViewLight>& to,
                         const ClusterBounds& bounds) {
        to.clear();
        std::ranges::copy_if(from, std::back_inserter(to),
                             [&bounds](const ViewLight& entry) { return reaches(entry, bounds); });
        return to.size() > kMaxLightsPerCluster;
    };
    const auto around = [](const ClusterBounds& a, const ClusterBounds& b) {
        return ClusterBounds{.low = glm::min(a.low, b.low), .high = glm::max(a.high, b.high)};
    };
    for (std::uint32_t slice = 0; slice < kClusterGridZ; ++slice) {
        const auto cluster = [&view, slice](std::uint32_t x, std::uint32_t y) {
            return cluster_bounds(view, x, y, slice);
        };
        if (!keep(entries, in_slice,
                  around(cluster(0, 0), cluster(kClusterGridX - 1, kClusterGridY - 1)))) {
            continue;
        }
        for (std::uint32_t y = 0; y < kClusterGridY; ++y) {
            if (!keep(in_slice, in_row, around(cluster(0, y), cluster(kClusterGridX - 1, y)))) {
                continue;
            }
            for (std::uint32_t x = 0; x < kClusterGridX; ++x) {
                const ClusterBounds bounds = cluster(x, y);
                const auto count = std::ranges::count_if(
                    in_row, [&bounds](const ViewLight& entry) { return reaches(entry, bounds); });
                if (static_cast<std::size_t>(count) > kMaxLightsPerCluster) {
                    return true;
                }
            }
        }
    }
    return false;
}

} // namespace aurore::lighting
