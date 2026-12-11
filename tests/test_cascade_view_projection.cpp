#include <aurore/core/camera.hpp>
#include <aurore/shadows/cascade_math.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <glm/gtc/type_ptr.hpp>

using namespace aurore::shadows;
using Catch::Matchers::WithinAbs;

// spec 0009, T005: verifies compute_cascade_view_projection()'s two
// documented correctness properties (plan.md's testing strategy) - the
// frustum-corner bounding-sphere framing (camera frustum corners land
// within light-space NDC [-1, 1]) and texel-snapping (the resulting
// light-space frame is snapped to an exact multiple of the world-space
// texel size).

namespace {

aurore::core::Camera make_test_camera() {
    aurore::core::Camera camera{};
    camera.position = {0.0F, 0.0F, 5.0F};
    camera.target = {0.0F, 0.0F, 0.0F};
    camera.up = {0.0F, 1.0F, 0.0F};
    camera.fov_radians = 60.0F * 3.14159265358979323846F / 180.0F;
    camera.aspect = 16.0F / 9.0F;
    return camera;
}

} // namespace

TEST_CASE("compute_frustum_corners produces 8 corners transforming into [-1, 1] NDC via the "
          "camera's own sliced view-projection",
          "[shadows]") {
    const auto camera = make_test_camera();
    constexpr float slice_near = 1.0F;
    constexpr float slice_far = 20.0F;
    const auto corners = compute_frustum_corners(camera, slice_near, slice_far);

    const aurore::core::Mat4 slice_view_projection =
        aurore::core::perspective(camera.fov_radians, camera.aspect, slice_near, slice_far) *
        camera.view();

    for (const auto& corner : corners) {
        glm::vec4 clip = slice_view_projection * glm::vec4(corner, 1.0F);
        clip /= clip.w;
        CHECK(clip.x >= -1.001F);
        CHECK(clip.x <= 1.001F);
        CHECK(clip.y >= -1.001F);
        CHECK(clip.y <= 1.001F);
        CHECK(clip.z >= -0.001F);
        CHECK(clip.z <= 1.001F);
    }
}

TEST_CASE("compute_cascade_view_projection frames the camera frustum slice within light-space "
          "NDC [-1, 1]",
          "[shadows]") {
    const auto camera = make_test_camera();
    constexpr float cascade_near = 1.0F;
    constexpr float cascade_far = 20.0F;
    const aurore::core::Vec3 light_direction{0.3F, -1.0F, 0.2F};

    const ShadowCascadeData cascade =
        compute_cascade_view_projection(camera, cascade_near, cascade_far, light_direction, 2048);

    const aurore::core::Mat4 view_projection = glm::make_mat4(cascade.view_projection);

    const auto corners = compute_frustum_corners(camera, cascade_near, cascade_far);
    for (const auto& corner : corners) {
        glm::vec4 clip = view_projection * glm::vec4(corner, 1.0F);
        clip /= clip.w;
        CHECK(clip.x >= -1.001F);
        CHECK(clip.x <= 1.001F);
        CHECK(clip.y >= -1.001F);
        CHECK(clip.y <= 1.001F);
        CHECK(clip.z >= -0.001F);
        CHECK(clip.z <= 1.001F);
    }

    CHECK(cascade.far_split_depth == cascade_far);
    // 0038:T005b: the texel's world size is the framing sphere's diameter over the resolution,
    // which the orthographic projection maps to [-1, 1] (view_projection[0][0] = 1 / radius).
    const float radius = compute_bounding_sphere(corners).radius;
    CHECK_THAT(cascade.texel_world_size, WithinAbs(2.0F * radius / 2048.0F, 1.0e-6F));
    // The light-space x row has length 1 / radius: 2048 texels span NDC [-1, 1].
    const float x_row_length = std::sqrt((view_projection[0][0] * view_projection[0][0]) +
                                         (view_projection[1][0] * view_projection[1][0]) +
                                         (view_projection[2][0] * view_projection[2][0]));
    CHECK_THAT(cascade.texel_world_size * 2048.0F * x_row_length, WithinAbs(2.0F, 0.001F));
    // A larger slice has coarser texels.
    const ShadowCascadeData far_cascade =
        compute_cascade_view_projection(camera, 20.0F, 80.0F, light_direction, 2048);
    CHECK(far_cascade.texel_world_size > cascade.texel_world_size);
}

TEST_CASE("snap_to_texel_grid snaps a point's right/up projection to an exact texel multiple",
          "[shadows]") {
    const aurore::core::Vec3 right{1.0F, 0.0F, 0.0F};
    const aurore::core::Vec3 up{0.0F, 1.0F, 0.0F};
    constexpr float texel_size = 0.25F;

    const aurore::core::Vec3 point{1.37F, -0.61F, 42.0F};
    const aurore::core::Vec3 snapped = snap_to_texel_grid(point, right, up, texel_size);

    const float snapped_right = aurore::core::dot(snapped, right);
    const float snapped_up = aurore::core::dot(snapped, up);

    // Exact multiple of texel_size (within float epsilon).
    CHECK_THAT(std::fmod(snapped_right, texel_size), WithinAbs(0.0F, 0.0001F));
    CHECK_THAT(std::fmod(snapped_up, texel_size), WithinAbs(0.0F, 0.0001F));
    // The depth (z) component is untouched.
    CHECK(snapped.z == point.z);
}

TEST_CASE("compute_cascade_view_projection's framing is stable (camera-rotation-independent "
          "bounding sphere radius)",
          "[shadows]") {
    auto camera = make_test_camera();
    const aurore::core::Vec3 light_direction{0.0F, -1.0F, 0.0F};

    const ShadowCascadeData cascade_a =
        compute_cascade_view_projection(camera, 1.0F, 20.0F, light_direction, 2048);

    // Rotate the camera around its target - the bounding sphere (and
    // therefore the ortho projection scale, view_projection[0][0]) must
    // not change, since it's derived from frustum geometry alone, not
    // camera orientation (research.md's stabilization requirement).
    camera.position = {5.0F, 0.0F, 0.0F};
    const ShadowCascadeData cascade_b =
        compute_cascade_view_projection(camera, 1.0F, 20.0F, light_direction, 2048);

    CHECK_THAT(cascade_a.view_projection[0], WithinAbs(cascade_b.view_projection[0], 0.001F));
}
