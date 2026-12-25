// 0051:T006: the camera of the 3D view under the pointer and the keys.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include "../editor/automation_commands.hpp"
#include "../editor/frame_selection.hpp"
#include "../editor/view_camera.hpp"

using namespace aurore::editor;
using aurore::core::Vec3;
using Catch::Approx;

namespace {

constexpr float kFrame = 1.0F / 60.0F;

bool near(const Vec3& a, const Vec3& b) {
    return glm::length(a - b) < 1e-4F;
}
Vec3 forward(const OrbitCameraState& orbit) {
    return glm::normalize(orbit.target - orbit.position());
}

} // namespace

TEST_CASE("the right button orbits, the middle one pans and the wheel zooms", "[editor][camera]") {
    const OrbitCameraState start{};
    ViewCamera camera;

    OrbitCameraState orbit = start;
    camera.update(orbit,
                  {.in_view = true, .right_down = true, .mouse_dx = 20.0F, .mouse_dy = 10.0F});
    CHECK_FALSE(camera.flying());
    CHECK(orbit.yaw == Approx(start.yaw + 0.1F));
    CHECK(orbit.pitch == Approx(start.pitch + 0.05F));
    CHECK(orbit.target == start.target);
    CHECK(orbit.distance == start.distance);
    camera.update(orbit, {.in_view = true, .right_down = true, .mouse_dy = 1e6F});
    CHECK(orbit.pitch == kOrbitMaxPitch);

    orbit = start;
    camera.update(orbit, {.in_view = true, .middle_down = true, .mouse_dx = 100.0F});
    CHECK(near(orbit.target, {-100.0F * 0.0015F * start.distance, 0.0F, 0.0F}));
    CHECK(orbit.yaw == start.yaw);

    orbit = start;
    camera.update(orbit, {.in_view = true, .wheel = 1.0F});
    CHECK(orbit.distance == orbit_zoom(start.distance, 1.0F));

    // Outside the view nothing moves, and the keys alone move nothing.
    orbit = start;
    camera.update(orbit, {.right_down = true,
                          .middle_down = true,
                          .mouse_dx = 20.0F,
                          .wheel = 1.0F,
                          .forward = 1.0F,
                          .seconds = kFrame});
    camera.update(orbit, {.in_view = true, .right = 1.0F, .forward = 1.0F, .seconds = kFrame});
    CHECK(orbit.target == start.target);
    CHECK(orbit.yaw == start.yaw);
    CHECK(orbit.distance == start.distance);
}

TEST_CASE("the right button with W, A, S or D flies", "[editor][camera]") {
    const OrbitCameraState start{.target = {1.0F, 2.0F, 3.0F}, .yaw = 0.7F, .distance = 10.0F};
    OrbitCameraState orbit = start;
    ViewCamera camera;
    const Vec3 eye = start.position();
    const auto step = [&](float right, float ahead, float seconds = kFrame) {
        camera.update(orbit, {.in_view = true,
                              .right_down = true,
                              .right = right,
                              .forward = ahead,
                              .seconds = seconds});
    };

    step(0.0F, 1.0F);
    CHECK(camera.flying());
    CHECK(near(orbit.position() - eye, forward(start) * (10.0F * kFrame)));
    CHECK(orbit.distance == start.distance);
    step(0.0F, -1.0F);
    CHECK(near(orbit.position(), eye));
    step(1.0F, 0.0F);
    const Vec3 right = orbit.position() - eye;
    CHECK(right.y == Approx(0.0F).margin(1e-5F));
    CHECK(glm::dot(glm::cross(forward(start), right), Vec3{0.0F, 1.0F, 0.0F}) < 0.0F);
    // Two keys are no faster than one.
    orbit = start;
    step(1.0F, 1.0F);
    CHECK(glm::length(orbit.position() - eye) == Approx(10.0F * kFrame).epsilon(0.001));
    // A stall is not a jump.
    orbit = start;
    step(0.0F, 1.0F, 5.0F);
    CHECK(glm::length(orbit.position() - eye) == Approx(1.0F).epsilon(0.001));
    // Shift is quicker, and near an object flying keeps a useful speed.
    orbit = start;
    orbit.distance = 0.5F;
    const Vec3 close = orbit.position();
    camera.update(
        orbit,
        {.in_view = true, .right_down = true, .forward = 1.0F, .fast = true, .seconds = kFrame});
    CHECK(glm::length(orbit.position() - close) == Approx(8.0F * kFrame).epsilon(0.001));
}

TEST_CASE("a flying camera turns on the spot until the button is up", "[editor][camera]") {
    const OrbitCameraState start{.target = {1.0F, 2.0F, 3.0F}, .distance = 10.0F};
    OrbitCameraState orbit = start;
    ViewCamera camera;
    camera.update(orbit, {.in_view = true, .right_down = true, .forward = 1.0F});
    REQUIRE(camera.flying());
    const Vec3 eye = orbit.position();
    // To the right and down, with no key and the pointer out of the view.
    camera.update(orbit, {.right_down = true, .mouse_dx = 40.0F, .mouse_dy = 20.0F});
    CHECK(camera.flying());
    CHECK(near(orbit.position(), eye));
    CHECK(forward(orbit).x > forward(start).x + 0.1F);
    CHECK(forward(orbit).y < forward(start).y - 0.05F);

    camera.update(orbit, {.in_view = true});
    CHECK_FALSE(camera.flying());
    const Vec3 target = orbit.target;
    camera.update(orbit, {.in_view = true, .right_down = true, .mouse_dx = 40.0F});
    CHECK_FALSE(camera.flying());
    CHECK(orbit.target == target); // orbits again
}
