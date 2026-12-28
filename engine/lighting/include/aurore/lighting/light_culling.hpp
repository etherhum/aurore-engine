#pragma once

// The C++ twin of shaders/light_culling.comp.slang: which clusters a point light or a spot reaches
// (ADR-0058 Decision 4). It may keep a cluster too many, never one too few.

#include <aurore/lighting/light_data.hpp>

#include <cstdint>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <span>

namespace aurore::lighting {

// The camera that the clusters follow (CullingPushConstants).
struct ClusterView {
    glm::mat4 view{1.0F};
    float near_plane = 0.1F;
    float far_plane = 100.0F; // the far end of the clusters
    float tan_half_fov_y = 1.0F;
    float aspect = 1.0F;
};

// The box around one cluster, in view space (which looks down -Z).
struct ClusterBounds {
    glm::vec3 low{0.0F};
    glm::vec3 high{0.0F};
};
[[nodiscard]] ClusterBounds cluster_bounds(const ClusterView& view, std::uint32_t tile_x,
                                           std::uint32_t tile_y, std::uint32_t slice) noexcept;

// Whether a spot's cone reaches a sphere. `axis` is a unit vector.
[[nodiscard]] bool cone_reaches_sphere(const glm::vec3& apex, const glm::vec3& axis,
                                       float cone_scale, float cone_offset, const glm::vec3& centre,
                                       float radius) noexcept;

// Whether the culling pass lists `light` in a cluster with these bounds; never for the sun.
[[nodiscard]] bool light_reaches_cluster(const LightData& light, const glm::mat4& view,
                                         const ClusterBounds& bounds) noexcept;

// Whether some cluster is reached by more lights than it can list (kMaxLightsPerCluster), so that
// the pass leaves some out there. Costs nothing below that many lights.
[[nodiscard]] bool clusters_overflow(std::span<const LightData> lights, const ClusterView& view);

} // namespace aurore::lighting
