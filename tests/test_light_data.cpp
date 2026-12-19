#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/light_data.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>

using namespace aurore::lighting;

// spec 0008, T003: confirms LightData/ClusterLightRange's std430-
// friendly layout by construction (offsetof matches plan.md's
// documented field offsets) - mirrors M6/M7's MaterialParams/
// LightParams coverage style.
TEST_CASE("LightData has the documented 48-byte std430-friendly layout", "[lighting]") {
    CHECK(sizeof(LightData) == 48);
    CHECK(offsetof(LightData, position_or_direction) == 0);
    CHECK(offsetof(LightData, range) == 12);
    CHECK(offsetof(LightData, color) == 16);
    CHECK(offsetof(LightData, intensity) == 28);
    CHECK(offsetof(LightData, type) == 32);
    CHECK(offsetof(LightData, _pad0) == 36);
}

TEST_CASE("LightData default-constructs to a sane directional light", "[lighting]") {
    const LightData light{};
    CHECK(light.type == static_cast<std::uint32_t>(LightType::Directional));
    CHECK(light.range == 0.0F);
    CHECK(light.color[0] == 1.0F);
    CHECK(light.intensity == 1.0F);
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
