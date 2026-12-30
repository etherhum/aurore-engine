#pragma once

#include <aurore/core/camera.hpp>
#include <aurore/core/math.hpp>
#include <aurore/shadows/cascade_data.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace aurore::shadows {

// One split of the scheme below: the far end of cascade `index` of `count`, for a caller whose
// count is chosen at run time (a quality profile).
[[nodiscard]] inline float cascade_split(float near_plane, float far_plane, float lambda,
                                         std::size_t index, std::size_t count) {
    const float t = static_cast<float>(index + 1) / static_cast<float>(count);
    const float log_split = near_plane * std::pow(far_plane / near_plane, t);
    const float uniform_split = near_plane + (far_plane - near_plane) * t;
    return lambda * log_split + (1.0F - lambda) * uniform_split;
}

// Practical split scheme (Zhang, Sun, Nguyen - GPU Gems 3, Ch. 10;
// research.md Question 1): blends a pure logarithmic split with a pure
// uniform (linear) split via `lambda` (0 = pure uniform, 1 = pure
// logarithmic, 0.5 is the commonly-used default cited across every
// research.md source). Returns the N cascade far-split distances (in
// the same units as `near_plane`/`far_plane`, e.g. view-space depth),
// strictly increasing from `near_plane` (exclusive) to `far_plane`
// (inclusive, as the last entry).
//
// N is a compile-time template parameter (not a runtime `cascade_count`
// parameter as plan.md's prose sketch suggested) since std::array's size
// must be known at compile time; callers pass `kCascadeCount` in
// production code, and unit tests exercise other N values directly to
// verify the blend formula's boundary cases (lambda = 0 / lambda = 1)
// independent of the engine's fixed cascade count.
template <std::size_t N>
std::array<float, N> compute_cascade_splits(float near_plane, float far_plane, float lambda) {
    std::array<float, N> splits{};
    for (std::size_t i = 0; i < N; ++i) {
        splits[i] = cascade_split(near_plane, far_plane, lambda, i, N);
    }
    return splits;
}

// Computes the 8 world-space corners of `camera`'s view frustum sliced
// to `[slice_near, slice_far]` (view-space depth) - i.e. the same fov/
// aspect as `camera`, but a narrower near/far range than the camera's
// own. Order: for x in {-1, 1}, for y in {-1, 1}, for z in {0, 1}
// (Vulkan NDC depth range), each combination unprojected through the
// inverse of the sliced view-projection matrix.
[[nodiscard]] inline std::array<core::Vec3, 8>
compute_frustum_corners(const core::Camera& camera, float slice_near, float slice_far) {
    const core::Mat4 slice_view_projection =
        core::perspective(camera.fov_radians, camera.aspect, slice_near, slice_far) * camera.view();
    const core::Mat4 inverse_view_projection = glm::inverse(slice_view_projection);

    std::array<core::Vec3, 8> corners{};
    std::size_t index = 0;
    for (float x : {-1.0F, 1.0F}) {
        for (float y : {-1.0F, 1.0F}) {
            for (float z : {0.0F, 1.0F}) {
                glm::vec4 world = inverse_view_projection * glm::vec4(x, y, z, 1.0F);
                world /= world.w;
                corners[index++] = core::Vec3(world);
            }
        }
    }
    return corners;
}

// Bounding sphere of a point set, centered at the points' centroid (not
// necessarily the minimal enclosing sphere, but always a valid enclosing
// one - sufficient for cascade framing, and camera-rotation-independent
// in world-space size, which is the stabilization property research.md
// Question 1 calls for, per Microsoft's/GPU Gems 3's cited technique).
struct BoundingSphere {
    core::Vec3 center{0.0F, 0.0F, 0.0F};
    float radius = 0.0F;
};

[[nodiscard]] inline BoundingSphere
compute_bounding_sphere(const std::array<core::Vec3, 8>& points) {
    core::Vec3 center{0.0F, 0.0F, 0.0F};
    for (const core::Vec3& p : points) {
        center += p;
    }
    center /= static_cast<float>(points.size());

    float radius = 0.0F;
    for (const core::Vec3& p : points) {
        radius = std::max(radius, glm::length(p - center));
    }
    return BoundingSphere{center, radius};
}

// Snaps `point`'s projection onto the `right`/`up` axes to the nearest
// multiple of `texel_size`, leaving its component along the third
// (implicit forward/depth) axis unchanged - the standard cascade
// stabilization technique (texel snapping) cited by every research.md
// source for this feature. `right` and `up` must be orthonormal.
// Exposed as its own pure, directly unit-testable function (plan.md's
// testing strategy) rather than folded invisibly into
// compute_cascade_view_projection().
[[nodiscard]] inline core::Vec3 snap_to_texel_grid(const core::Vec3& point, const core::Vec3& right,
                                                   const core::Vec3& up, float texel_size) {
    const float along_right = core::dot(point, right);
    const float along_up = core::dot(point, up);
    const float snapped_right = std::round(along_right / texel_size) * texel_size;
    const float snapped_up = std::round(along_up / texel_size) * texel_size;
    return point + right * (snapped_right - along_right) + up * (snapped_up - along_up);
}

// How a cascade's map lay in the last frame, for a light that turns (0055:T003). Snapped to a grid
// through the world's origin, a map slips by a whole texel each time the turning grid passes the
// cascade's centre, and every shadow edge moves at once. With this the grid turns about the map's
// own centre, and by the smallest rotation that follows the light.
struct CascadeHold {
    core::Vec3 right{0.0F}; // the map's horizontal axis; zero before the first frame
    core::Vec3 centre{0.0F};
};

// Frustum-corner bounding-sphere framing + texel-snapped light-space
// view-projection matrix construction (spec 0009 R2, research.md
// Question 1). `light_direction` points FROM the light TOWARD the scene
// (matches LightData's directional-light convention, spec 0008). The map holds the casters up to
// `caster_reach` from the cascade's centre toward the light, its radius at least. A `hold` keeps
// the map where the last frame had it as far as the light and the camera allow, and takes this
// frame's.
[[nodiscard]] inline ShadowCascadeData
compute_cascade_view_projection(const core::Camera& camera, float cascade_near, float cascade_far,
                                const core::Vec3& light_direction,
                                std::uint32_t shadow_map_resolution, float caster_reach = 0.0F,
                                CascadeHold* hold = nullptr) {
    const std::array<core::Vec3, 8> corners =
        compute_frustum_corners(camera, cascade_near, cascade_far);
    const BoundingSphere sphere = compute_bounding_sphere(corners);

    const core::Vec3 light_dir = core::normalize(light_direction);
    // Avoid a degenerate basis when the light is nearly vertical.
    core::Vec3 up_reference = std::abs(core::dot(light_dir, core::Vec3(0.0F, 1.0F, 0.0F))) > 0.99F
                                  ? core::Vec3(0.0F, 0.0F, 1.0F)
                                  : core::Vec3(0.0F, 1.0F, 0.0F);
    core::Vec3 light_right = core::normalize(core::cross(up_reference, light_dir));
    const bool held = hold != nullptr && hold->right != core::Vec3(0.0F);
    if (held) {
        light_right = core::normalize(hold->right - light_dir * core::dot(hold->right, light_dir));
        up_reference = core::cross(light_dir, light_right);
    }
    const core::Vec3 light_up = core::cross(light_dir, light_right);

    const float texel_size = (2.0F * sphere.radius) / static_cast<float>(shadow_map_resolution);
    const core::Vec3 grid_origin = held ? hold->centre : core::Vec3(0.0F);
    const core::Vec3 snapped_center =
        grid_origin +
        snap_to_texel_grid(sphere.center - grid_origin, light_right, light_up, texel_size);
    if (hold != nullptr) {
        *hold = {.right = light_right, .centre = snapped_center};
    }

    const float reach = std::max(sphere.radius, caster_reach);
    const core::Vec3 eye = snapped_center - light_dir * reach;
    const core::Mat4 light_view = core::look_at(eye, snapped_center, up_reference);

    core::Mat4 light_projection = glm::ortho(-sphere.radius, sphere.radius, -sphere.radius,
                                             sphere.radius, 0.0F, reach + sphere.radius);
    light_projection[1][1] *= -1.0F; // Vulkan clip-space Y flip (mirrors core::perspective()).

    ShadowCascadeData data{};
    const core::Mat4 view_projection = light_projection * light_view;
    // GLM stores columns; index each column/row rather than walking a
    // pointer originating from one scalar subobject across the matrix.
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            data.view_projection[column * 4 + row] = view_projection[column][row];
        }
    }
    data.far_split_depth = cascade_far;
    data.texel_world_size = texel_size;
    data.texel_uv_size = 1.0F / static_cast<float>(shadow_map_resolution);
    return data;
}

} // namespace aurore::shadows
