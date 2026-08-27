#include <aurore/materials/light_params.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>

using namespace aurore::materials;

// spec 0007, T004: confirms LightParams' std140-friendly layout by
// construction (offsetof matches plan.md's documented field offsets,
// each vec3 padded to a 16-byte boundary) - mirrors
// test_material_params.cpp's coverage style for MaterialParams.
TEST_CASE("LightParams has the documented 48-byte std140-friendly layout", "[materials]") {
    CHECK(sizeof(LightParams) == 48);
    CHECK(offsetof(LightParams, direction) == 0);
    CHECK(offsetof(LightParams, _pad0) == 12);
    CHECK(offsetof(LightParams, color) == 16);
    CHECK(offsetof(LightParams, intensity) == 28);
    CHECK(offsetof(LightParams, ambient_color) == 32);
    CHECK(offsetof(LightParams, _pad1) == 44);
}

TEST_CASE("LightParams default-constructs to sane values", "[materials]") {
    const LightParams light{};
    CHECK(light.direction[0] == 0.0F);
    CHECK(light.direction[1] == -1.0F);
    CHECK(light.direction[2] == 0.0F);
    CHECK(light.color[0] == 1.0F);
    CHECK(light.color[1] == 1.0F);
    CHECK(light.color[2] == 1.0F);
    CHECK(light.intensity == 1.0F);
    CHECK(light.ambient_color[0] == 0.03F);
    CHECK(light.ambient_color[1] == 0.03F);
    CHECK(light.ambient_color[2] == 0.03F);
}
