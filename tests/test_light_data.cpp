#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/light_data.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <glm/vec3.hpp>
#include <numbers>
#include <utility>

using namespace aurore::lighting;
using Catch::Approx;

// spec 0008, T003: confirms LightData/ClusterLightRange's std430-
// friendly layout by construction (offsetof matches plan.md's
// documented field offsets) - mirrors M6/M7's MaterialParams/
// LightParams coverage style.
TEST_CASE("LightData has the documented 64-byte std430-friendly layout", "[lighting]") {
    CHECK(sizeof(LightData) == 64);
    CHECK(offsetof(LightData, position_or_direction) == 0);
    CHECK(offsetof(LightData, range) == 12);
    CHECK(offsetof(LightData, color) == 16);
    CHECK(offsetof(LightData, intensity) == 28);
    CHECK(offsetof(LightData, direction) == 32);
    CHECK(offsetof(LightData, type) == 44);
    CHECK(offsetof(LightData, cone_scale) == 48);
    CHECK(offsetof(LightData, cone_offset) == 52);
    CHECK(offsetof(LightData, fog_strength) == 56);
    CHECK(offsetof(LightData, shadow_index) == 60);
}

TEST_CASE("LightData default-constructs to a sane directional light", "[lighting]") {
    const LightData light{};
    CHECK(light.type == static_cast<std::uint32_t>(LightType::Directional));
    CHECK(light.range == 0.0F);
    CHECK(light.color[0] == 1.0F);
    CHECK(light.intensity == 1.0F);
    CHECK(light.fog_strength == 1.0F);
    CHECK(light.shadow_index == aurore::gpu_layouts::kNoLightShadow);
}

TEST_CASE("a spot's falloff goes from 1 at the inner angle to 0 at the outer one", "[lighting]") {
    // The falloff at an angle from the axis of a spot that shines down.
    const auto falloff = [](float inner, float outer, float degrees) {
        LightData light;
        light.type = static_cast<std::uint32_t>(LightType::Spot);
        const SpotCone cone = spot_cone(inner, outer);
        light.cone_scale = cone.scale;
        light.cone_offset = cone.offset;
        const float angle = degrees * std::numbers::pi_v<float> / 180.0F;
        return spot_light_falloff(light, {std::sin(angle), std::cos(angle), 0.0F});
    };
    for (const auto& [inner, outer] :
         {std::pair{30.0F, 45.0F}, {1.0F, 170.0F}, {1.0F, 5.0F}, {90.0F, 170.0F}, {1.0F, 2.0F}}) {
        CAPTURE(inner, outer);
        CHECK(falloff(inner, outer, 0.0F) == 1.0F);
        CHECK(falloff(inner, outer, inner * 0.49F) == Approx(1.0F).margin(0.02));
        CHECK(falloff(inner, outer, outer * 0.51F) == Approx(0.0F).margin(1e-4));
        CHECK(falloff(inner, outer, 179.0F) == 0.0F);
        const float cos_inner = std::cos(inner * std::numbers::pi_v<float> / 360.0F);
        const float cos_outer = std::cos(outer * std::numbers::pi_v<float> / 360.0F);
        const float between =
            std::acos((cos_inner + cos_outer) / 2.0F) * 180.0F / std::numbers::pi_v<float>;
        CHECK(falloff(inner, outer, between) == Approx(0.25F).margin(0.02));
    }
    // Equal angles: a sharp edge, and the narrowest cone keeps a middle as bright as the widest.
    for (const float angle : {1.0F, 5.0F, 45.0F, 170.0F}) {
        CAPTURE(angle);
        CHECK(falloff(angle, angle, 0.0F) == 1.0F);
        CHECK(falloff(angle, angle, angle * 0.48F) == 1.0F);
        CHECK(falloff(angle, angle, angle * 0.52F) == 0.0F);
    }
}

TEST_CASE("a spot reaches as far as a point light, inside its cone only", "[lighting]") {
    LightData light;
    light.type = static_cast<std::uint32_t>(LightType::Spot);
    light.range = 10.0F;
    const SpotCone cone = spot_cone(30.0F, 45.0F);
    light.cone_scale = cone.scale;
    light.cone_offset = cone.offset;
    const glm::vec3 up{0.0F, 1.0F, 0.0F}; // the light is above, and shines down
    CHECK(punctual_light_attenuation(light, up, 5.0F) == point_light_attenuation(5.0F, 10.0F));
    CHECK(punctual_light_attenuation(light, up, 10.0F) == 0.0F);
    CHECK(punctual_light_attenuation(light, -up, 5.0F) == 0.0F);
    CHECK(punctual_light_attenuation(light, {1.0F, 0.0F, 0.0F}, 5.0F) == 0.0F);
    light.type = static_cast<std::uint32_t>(LightType::Point); // a point has no cone
    CHECK(punctual_light_attenuation(light, -up, 5.0F) == point_light_attenuation(5.0F, 10.0F));
}

TEST_CASE("ClusterLightRange has the documented 8-byte layout", "[lighting]") {
    CHECK(sizeof(ClusterLightRange) == 8);
    CHECK(offsetof(ClusterLightRange, offset) == 0);
    CHECK(offsetof(ClusterLightRange, count) == 4);

    const ClusterLightRange range{};
    CHECK(range.offset == 0);
    CHECK(range.count == 0);
}

TEST_CASE("Cluster grid / light-index-list capacity constants are internally consistent",
          "[lighting]") {
    CHECK(kClusterCount == kClusterGridX * kClusterGridY * kClusterGridZ);
    CHECK(kLightIndexListCapacity == kClusterCount * kMaxLightsPerCluster);
    CHECK(kMaxLights > 0);
    CHECK(kMaxLightsPerCluster <= kMaxLights);
}
