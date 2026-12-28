#include <aurore/animation/bounds.hpp>
#include <aurore/animation/sampling.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <vector>

using namespace aurore;
using namespace aurore::animation;
using Catch::Approx;

namespace {

// A root and, one metre above it, a tip.
Skeleton two_joints() {
    Skeleton skeleton;
    skeleton.joints.resize(2);
    skeleton.joints[0].name = "Root";
    skeleton.joints[1].name = "Tip";
    skeleton.joints[1].parent = 0;
    skeleton.joints[1].rest.translation = {0.0F, 1.0F, 0.0F};
    skeleton.joints[1].inverse_bind =
        glm::translate(core::Mat4{1.0F}, core::Vec3{0.0F, -1.0F, 0.0F});
    return skeleton;
}

glm::quat about_z(float degrees) {
    return glm::angleAxis(glm::radians(degrees), core::Vec3{0.0F, 0.0F, 1.0F});
}

float degrees_apart(const glm::quat& a, const glm::quat& b) {
    return glm::degrees(glm::angle(glm::normalize(glm::conjugate(a) * b)));
}

} // namespace

TEST_CASE("a step track holds each key and a linear one goes straight between them",
          "[animation]") {
    const Skeleton skeleton = two_joints();
    Clip clip;
    clip.duration = 3.0F;
    Track<core::Vec3> track{.joint = 1,
                            .interpolation = Interpolation::Step,
                            .times = {1.0F, 3.0F},
                            .values = {{0.0F, 1.0F, 0.0F}, {4.0F, 1.0F, 0.0F}}};
    clip.translations = {track};
    CHECK(sample(skeleton, clip, 2.9F)[1].translation.x == 0.0F);
    CHECK(sample(skeleton, clip, 3.0F)[1].translation.x == 4.0F);

    clip.translations[0].interpolation = Interpolation::Linear;
    CHECK(sample(skeleton, clip, 1.5F)[1].translation.x == Approx(1.0F));
    // Held outside its keys.
    CHECK(sample(skeleton, clip, 0.0F)[1].translation.x == 0.0F);
    CHECK(sample(skeleton, clip, 9.0F)[1].translation.x == 4.0F);
    // What has no track rests.
    CHECK(sample(skeleton, clip, 1.5F)[0].translation == core::Vec3{0.0F});
    CHECK(sample(skeleton, clip, 1.5F)[1].scale == core::Vec3{1.0F});
}

TEST_CASE("a rotation takes the short way and stays a unit quaternion", "[animation]") {
    const Skeleton skeleton = two_joints();
    Clip clip;
    clip.duration = 1.0F;
    // The second key is the same rotation as 90 degrees, with the opposite sign.
    clip.rotations = {
        {.joint = 0, .times = {0.0F, 1.0F}, .values = {about_z(0.0F), -about_z(90.0F)}}};
    const glm::quat half = sample(skeleton, clip, 0.5F)[0].rotation;
    CHECK(glm::length(half) == Approx(1.0F));
    CHECK(degrees_apart(half, about_z(45.0F)) == Approx(0.0F).margin(0.05));

    // A spline with flat tangents passes through the keys and the middle.
    const glm::quat none{0.0F, 0.0F, 0.0F, 0.0F};
    clip.rotations[0].interpolation = Interpolation::CubicSpline;
    clip.rotations[0].values = {none, about_z(0.0F), none, none, about_z(90.0F), none};
    CHECK(degrees_apart(sample(skeleton, clip, 1.0F)[0].rotation, about_z(90.0F)) ==
          Approx(0.0F).margin(0.05));
    const glm::quat middle = sample(skeleton, clip, 0.5F)[0].rotation;
    CHECK(glm::length(middle) == Approx(1.0F));
    CHECK(degrees_apart(middle, about_z(45.0F)) == Approx(0.0F).margin(0.05));
}

TEST_CASE("a cubic spline follows its tangents, which are per second", "[animation]") {
    const Skeleton skeleton = two_joints();
    Clip clip;
    clip.duration = 2.0F;
    // x = t^2 over two seconds: the slope is 0 at the start and 4 at the end.
    const core::Vec3 zero{0.0F};
    clip.translations = {
        {.joint = 0,
         .interpolation = Interpolation::CubicSpline,
         .times = {0.0F, 2.0F},
         .values = {zero, zero, zero, {4.0F, 0.0F, 0.0F}, {4.0F, 0.0F, 0.0F}, zero}}};
    for (const float t : {0.0F, 0.5F, 1.0F, 1.7F, 2.0F}) {
        CAPTURE(t);
        CHECK(sample(skeleton, clip, t)[0].translation.x == Approx(t * t).margin(1e-5));
    }
}

TEST_CASE("a repeating time stays inside its clip", "[animation]") {
    CHECK(loop_time(0.0, 2.0F) == 0.0F);
    CHECK(loop_time(2.0, 2.0F) == 0.0F);
    CHECK(loop_time(5.5, 2.0F) == Approx(1.5F));
    CHECK(loop_time(-0.5, 2.0F) == Approx(1.5F));
    CHECK(loop_time(-1e-12, 2.0F) == 0.0F); // rounds to the end, which is the start
    CHECK(loop_time(3.0, 0.0F) == 0.0F);
    CHECK(loop_time(std::numeric_limits<double>::quiet_NaN(), 2.0F) == 0.0F);
    CHECK(loop_time(std::numeric_limits<double>::infinity(), 2.0F) == 0.0F);
}

TEST_CASE("the skin matrices leave the stored pose alone and carry a child with its parent",
          "[animation]") {
    const Skeleton skeleton = two_joints();
    std::vector<JointTransform> pose{skeleton.joints[0].rest, skeleton.joints[1].rest};
    for (const core::Mat4& matrix : skin_matrices(skeleton, pose)) {
        CHECK(matrix == core::Mat4{1.0F});
    }
    pose[0].rotation = about_z(90.0F);
    // A vertex at the tip, stored one metre up, goes round to the left.
    const glm::vec4 moved = skin_matrices(skeleton, pose)[1] * glm::vec4(0.0F, 1.0F, 0.0F, 1.0F);
    CHECK(moved.x == Approx(-1.0F));
    CHECK(moved.y == Approx(0.0F).margin(1e-6));
}

TEST_CASE("the bounds of a pose hold what each joint moves", "[animation]") {
    Skeleton skeleton = two_joints();
    CHECK(moved_bounds(skeleton, skin_matrices(skeleton, sample(skeleton, Clip{}, 0.0F))).empty());

    // A limb of one metre above the tip.
    skeleton.joints[1].vertices.add({-0.1F, 1.0F, -0.2F});
    skeleton.joints[1].vertices.add({0.1F, 2.0F, 0.2F});
    std::vector<JointTransform> pose = sample(skeleton, Clip{}, 0.0F);
    const Box rest = moved_bounds(skeleton, skin_matrices(skeleton, pose));
    CHECK(glm::length(rest.min - core::Vec3{-0.1F, 1.0F, -0.2F}) < 1e-5F);
    CHECK(glm::length(rest.max - core::Vec3{0.1F, 2.0F, 0.2F}) < 1e-5F);

    pose[1].rotation = about_z(90.0F); // it falls to the side of -x
    const Box turned = moved_bounds(skeleton, skin_matrices(skeleton, pose));
    CHECK(glm::length(turned.min - core::Vec3{-1.0F, 0.9F, -0.2F}) < 1e-5F);
    CHECK(glm::length(turned.max - core::Vec3{0.0F, 1.1F, 0.2F}) < 1e-5F);

    pose[1].translation.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(moved_bounds(skeleton, skin_matrices(skeleton, pose)).empty());
}
