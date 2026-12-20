#include <aurore/shadows/cascade_data.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>

using namespace aurore::shadows;

// spec 0009, T003: confirms ShadowCascadeData's std430-friendly layout by
// construction (offsetof matches plan.md's documented field offsets) -
// mirrors M8's LightData/ClusterLightRange coverage style.
TEST_CASE("ShadowCascadeData has the documented 80-byte std430-friendly layout", "[shadows]") {
    CHECK(sizeof(ShadowCascadeData) == 80);
    CHECK(offsetof(ShadowCascadeData, view_projection) == 0);
    CHECK(offsetof(ShadowCascadeData, far_split_depth) == 64);
    CHECK(offsetof(ShadowCascadeData, texel_world_size) == 68);
    CHECK(offsetof(ShadowCascadeData, texel_uv_size) == 72);
    CHECK(offsetof(ShadowCascadeData, _pad0) == 76);
}

TEST_CASE("ShadowCascadeData default-constructs to an identity view-projection", "[shadows]") {
    const ShadowCascadeData cascade{};
    CHECK(cascade.view_projection[0] == 1.0F);
    CHECK(cascade.view_projection[5] == 1.0F);
    CHECK(cascade.view_projection[10] == 1.0F);
    CHECK(cascade.view_projection[15] == 1.0F);
    CHECK(cascade.view_projection[1] == 0.0F);
    CHECK(cascade.far_split_depth == 0.0F);
    CHECK(cascade.texel_world_size == 0.0F);
}

TEST_CASE("Cascade constants are internally consistent", "[shadows]") {
    CHECK(kCascadeCount > 0);
    CHECK(kShadowMapResolution > 0);
}
