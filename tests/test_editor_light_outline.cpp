#include <aurore/world/components.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <cstddef>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <limits>

#include "../editor/light_outline.hpp"

using aurore::core::Mat4;
using aurore::core::Vec3;
using aurore::editor::kSphereCircleSegments;
using aurore::editor::kSpotOutlineSegments;
using aurore::editor::kSpotSideLines;
using aurore::editor::spot_bounds;
using aurore::editor::spot_outline_segments;
using aurore::editor::WorldSegment;
using aurore::world::Light;
using aurore::world::LightType;
using Catch::Approx;

namespace {

Light spot(float inner, float outer, float range) {
    Light light = aurore::world::default_light(LightType::Spot);
    light.inner_angle_degrees = inner;
    light.outer_angle_degrees = outer;
    light.range = range;
    return light;
}

// Turned a quarter turn about +Y (it shines along -X), then scaled.
Mat4 turned(const Vec3& scale = Vec3(1.0F)) {
    return glm::translate(Mat4(1.0F), Vec3(1.0F, 2.0F, 3.0F)) *
           glm::mat4_cast(glm::angleAxis(glm::radians(90.0F), Vec3(0.0F, 1.0F, 0.0F))) *
           glm::scale(Mat4(1.0F), scale);
}

constexpr Vec3 kTip(1.0F, 2.0F, 3.0F);
constexpr Vec3 kForward(-1.0F, 0.0F, 0.0F);

float angle_to_axis(const Vec3& point) {
    return glm::degrees(std::acos(glm::dot(glm::normalize(point - kTip), kForward)));
}

} // namespace

TEST_CASE("the outline of a spot follows its angles and its range", "[editor][light_outline]") {
    // The scale of the entity changes nothing.
    const Vec3 scale = GENERATE(Vec3(1.0F), Vec3(3.0F, 0.5F, 7.0F), Vec3(-2.0F, 1.0F, 1.0F));
    const float outer = GENERATE(5.0F, 45.0F, 150.0F);
    CAPTURE(scale.x, outer);
    const auto segments = spot_outline_segments(spot(4.0F, outer, 10.0F), turned(scale));
    REQUIRE(segments.size() == static_cast<std::size_t>(kSpotOutlineSegments));

    for (std::size_t i = 0; i < segments.size(); ++i) {
        const WorldSegment& segment = segments[i];
        CHECK(glm::distance(segment.b, kTip) == Approx(10.0F));
        if (i < static_cast<std::size_t>(kSpotSideLines)) {
            CHECK(glm::distance(segment.a, kTip) == Approx(0.0F).margin(1.0e-6F));
        } else {
            CHECK(glm::distance(segment.a, kTip) == Approx(10.0F));
        }
        const bool inner = i >= static_cast<std::size_t>(kSpotSideLines + kSphereCircleSegments);
        CHECK(angle_to_axis(segment.b) == Approx(0.5F * (inner ? 4.0F : outer)).epsilon(0.001));
    }
}

TEST_CASE("the bounds of a spot hold its outline and are no larger than they must be",
          "[editor][light_outline]") {
    const float outer = GENERATE(1.0F, 45.0F, 90.0F, 91.0F, 150.0F, 179.0F);
    CAPTURE(outer);
    const Light light = spot(0.0F, outer, 10.0F);
    const auto bounds = spot_bounds(light, turned());
    REQUIRE(bounds.has_value());
    float farthest = glm::distance(bounds->center, kTip);
    for (const WorldSegment& segment : spot_outline_segments(light, turned())) {
        farthest = std::max(farthest, glm::distance(bounds->center, segment.b));
    }
    // The inner angle is 0, so its circle is the farthest point on the axis.
    CHECK(farthest == Approx(bounds->radius).epsilon(0.0001));
}

TEST_CASE("only a spot with usable values has an outline", "[editor][light_outline]") {
    constexpr float kNan = std::numeric_limits<float>::quiet_NaN();
    CHECK(spot_outline_segments(aurore::world::default_light(LightType::Point), turned()).empty());
    CHECK(spot_outline_segments(aurore::world::default_light(LightType::Directional), turned())
              .empty());
    for (const Light& bad :
         {spot(10.0F, 20.0F, 0.0F), spot(10.0F, 20.0F, kNan), spot(30.0F, 20.0F, 5.0F),
          spot(-1.0F, 20.0F, 5.0F), spot(0.0F, 180.0F, 5.0F), spot(0.0F, kNan, 5.0F)}) {
        CHECK(spot_outline_segments(bad, turned()).empty());
        CHECK_FALSE(spot_bounds(bad, turned()).has_value());
    }
    CHECK(spot_outline_segments(spot(10.0F, 20.0F, 5.0F), turned(Vec3(0.0F))).empty());
}
