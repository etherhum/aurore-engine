#include <aurore/world/components.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <numbers>
#include <set>
#include <tuple>

#include "../editor/collider_outline.hpp"

using aurore::core::Mat4;
using aurore::core::Vec3;
using aurore::editor::collider_outline_segments;
using aurore::editor::collider_pose;
using aurore::editor::ColliderPose;
using aurore::editor::kBoxEdgeCount;
using aurore::editor::kOutlineNearDistance;
using aurore::editor::kSphereCircleSegments;
using aurore::editor::OutlineRect;
using aurore::editor::project_outline_segment;
using aurore::editor::WorldSegment;
using aurore::physics::BoxShape;
using aurore::physics::SphereShape;
using aurore::world::Collider;
using Catch::Approx;

namespace {
constexpr float kQuarterTurn = std::numbers::pi_v<float> / 2.0F;
const Mat4 kProjection = aurore::core::perspective(1.0F, 2.0F, 0.1F, 100.0F);
const OutlineRect kRect{.x = 100.0F, .y = 50.0F, .width = 800.0F, .height = 400.0F};

Mat4 camera_at_z5() {
    return aurore::core::look_at({0.0F, 0.0F, 5.0F}, {0.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
}
} // namespace

TEST_CASE("a box outline is its 12 edges at the centre and pose", "[editor][collider_outline]") {
    const Collider collider{.center = {1.0F, 0.0F, 0.0F}, .shape = BoxShape{{0.5F, 1.0F, 2.0F}}};
    const auto segments = collider_outline_segments(collider, ColliderPose{.position = {0, 3, 0}});
    REQUIRE(segments.size() == kBoxEdgeCount);

    std::set<std::tuple<float, float, float>> corners;
    for (const WorldSegment& s : segments) {
        // each edge is axis aligned and has the length of one full extent
        const Vec3 d = glm::abs(s.b - s.a);
        const int axes = (d.x > 1e-5F ? 1 : 0) + (d.y > 1e-5F ? 1 : 0) + (d.z > 1e-5F ? 1 : 0);
        CHECK(axes == 1);
        corners.insert({s.a.x, s.a.y, s.a.z});
        corners.insert({s.b.x, s.b.y, s.b.z});
    }
    CHECK(corners.size() == 8);
    for (const auto& [x, y, z] : corners) {
        CHECK((x == Approx(0.5F) || x == Approx(1.5F)));
        CHECK((y == Approx(2.0F) || y == Approx(4.0F)));
        CHECK((z == Approx(-2.0F) || z == Approx(2.0F)));
    }
}

TEST_CASE("the centre turns with the entity rotation", "[editor][collider_outline]") {
    const Collider collider{.center = {1.0F, 0.0F, 0.0F}, .shape = SphereShape{0.25F}};
    const ColliderPose pose{.position = {0, 0, 0},
                            .rotation = glm::angleAxis(kQuarterTurn, Vec3(0, 0, 1))};
    const auto segments = collider_outline_segments(collider, pose);
    REQUIRE(segments.size() == 3 * kSphereCircleSegments);
    Vec3 sum(0.0F);
    for (const WorldSegment& s : segments) {
        sum += s.a;
        CHECK(glm::length(s.a - Vec3(0.0F, 1.0F, 0.0F)) == Approx(0.25F).margin(1e-4F));
    }
    const Vec3 mean = sum / static_cast<float>(segments.size());
    CHECK(mean.x == Approx(0.0F).margin(1e-4F));
    CHECK(mean.y == Approx(1.0F).margin(1e-4F));
    CHECK(mean.z == Approx(0.0F).margin(1e-4F));
}

TEST_CASE("the pose ignores scale and keeps rotation", "[editor][collider_outline]") {
    const glm::quat q = glm::angleAxis(0.7F, glm::normalize(Vec3(1, 2, 3)));
    Mat4 world = glm::translate(Mat4(1.0F), Vec3(1, 2, 3)) * glm::mat4_cast(q) *
                 glm::scale(Mat4(1.0F), Vec3(2.0F, 0.5F, 3.0F));
    const ColliderPose pose = collider_pose(world);
    CHECK(pose.position == glm::vec3(1, 2, 3));
    CHECK(std::abs(glm::dot(pose.rotation, q)) == Approx(1.0F).margin(1e-5F));

    // the outline of a scaled entity equals the outline of an unscaled one
    const Collider collider{.center = {0.1F, 0.2F, 0.3F}, .shape = BoxShape{{1, 1, 1}}};
    Mat4 unscaled = glm::translate(Mat4(1.0F), Vec3(1, 2, 3)) * glm::mat4_cast(q);
    const auto a = collider_outline_segments(collider, collider_pose(world));
    const auto b = collider_outline_segments(collider, collider_pose(unscaled));
    REQUIRE(a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        CHECK(glm::length(a[i].a - b[i].a) < 1e-4F);
        CHECK(glm::length(a[i].b - b[i].b) < 1e-4F);
    }

    // a mirrored matrix still yields a rotation
    const ColliderPose mirrored = collider_pose(glm::scale(Mat4(1.0F), Vec3(-1, 1, 1)));
    CHECK(glm::length(mirrored.rotation) == Approx(1.0F));
    // a degenerate matrix falls back to the identity rotation at its translation
    const ColliderPose zero = collider_pose(glm::translate(Mat4(0.0F), Vec3(0.0F)));
    CHECK(zero.rotation == glm::quat(1, 0, 0, 0));
}

TEST_CASE("invalid colliders and poses draw nothing", "[editor][collider_outline]") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(collider_outline_segments({.shape = BoxShape{{0.0F, 1, 1}}}, {}).empty());
    CHECK(collider_outline_segments({.shape = BoxShape{{1, -1, 1}}}, {}).empty());
    CHECK(collider_outline_segments({.shape = SphereShape{nan}}, {}).empty());
    CHECK(collider_outline_segments({.shape = SphereShape{0.0F}}, {}).empty());
    CHECK(collider_outline_segments({.center = {nan, 0, 0}, .shape = SphereShape{1}}, {}).empty());
    CHECK(collider_outline_segments({.shape = SphereShape{1}}, {.position = {nan, 0, 0}}).empty());
    CHECK(collider_outline_segments({.shape = SphereShape{1}}, {.rotation = glm::quat(0, 0, 0, 0)})
              .empty());
}

TEST_CASE("projection puts the origin at the rectangle centre", "[editor][collider_outline]") {
    const auto s =
        project_outline_segment({{0, 0, 0}, {0, 0, 0}}, camera_at_z5(), kProjection, kRect);
    REQUIRE(s);
    CHECK(s->ax == Approx(500.0F));
    CHECK(s->ay == Approx(250.0F));
}

TEST_CASE("projection keeps world up above the centre on screen", "[editor][collider_outline]") {
    const auto s =
        project_outline_segment({{0, 0, 0}, {0, 1, 0}}, camera_at_z5(), kProjection, kRect);
    REQUIRE(s);
    CHECK(s->by < s->ay); // screen Y grows downward
    const auto r =
        project_outline_segment({{0, 0, 0}, {1, 0, 0}}, camera_at_z5(), kProjection, kRect);
    REQUIRE(r);
    CHECK(r->bx > r->ax);
}

TEST_CASE("projection clips a segment crossing the near plane", "[editor][collider_outline]") {
    // the camera is at z 5 looking down -Z: world z 4.99 is 0.01 in front, z 6 behind it
    const auto behind =
        project_outline_segment({{0, 0, 6}, {0, 0, 7}}, camera_at_z5(), kProjection, kRect);
    CHECK_FALSE(behind);
    const auto crossing =
        project_outline_segment({{0.5F, 0, 0}, {0.5F, 0, 8}}, camera_at_z5(), kProjection, kRect);
    REQUIRE(crossing);
    CHECK(std::isfinite(crossing->ax + crossing->ay + crossing->bx + crossing->by));
    // the far endpoint was moved to the near distance: it lies at 5 - near on the Z axis
    const auto expected = project_outline_segment(
        {{0.5F, 0, 0}, {0.5F, 0, 5.0F - kOutlineNearDistance}}, camera_at_z5(), kProjection, kRect);
    REQUIRE(expected);
    CHECK(crossing->bx == Approx(expected->bx).margin(0.01F));
    CHECK(crossing->by == Approx(expected->by).margin(0.01F));
}

TEST_CASE("projection refuses an empty rectangle or non-finite input",
          "[editor][collider_outline]") {
    const float inf = std::numeric_limits<float>::infinity();
    CHECK_FALSE(project_outline_segment({{0, 0, 0}, {0, 1, 0}}, camera_at_z5(), kProjection,
                                        OutlineRect{.x = 0, .y = 0, .width = 0, .height = 10}));
    CHECK_FALSE(
        project_outline_segment({{inf, 0, 0}, {0, 1, 0}}, camera_at_z5(), kProjection, kRect));
}
