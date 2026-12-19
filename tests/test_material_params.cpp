#include <aurore/materials/material_params.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>

using namespace aurore::materials;

// spec 0006, T002 / 0022:T003a (ADR-0021 section 4): confirms MaterialParams' std430-friendly
// layout by construction (offsetof matches the documented field offsets). The shader side is
// compared in test_shader_ports.cpp through slangc's reflection of the `materials` buffer.
TEST_CASE("MaterialParams has the documented 64-byte std430-friendly layout", "[materials]") {
    CHECK(sizeof(MaterialParams) == 64);
    CHECK(offsetof(MaterialParams, albedo) == 0);
    CHECK(offsetof(MaterialParams, roughness) == 16);
    CHECK(offsetof(MaterialParams, metallic) == 20);
    CHECK(offsetof(MaterialParams, normal_scale) == 24);
    CHECK(offsetof(MaterialParams, occlusion_strength) == 28);
    CHECK(offsetof(MaterialParams, base_color_texture) == 32);
    CHECK(offsetof(MaterialParams, normal_texture) == 36);
    CHECK(offsetof(MaterialParams, roughness_texture) == 40);
    CHECK(offsetof(MaterialParams, metallic_texture) == 44);
    CHECK(offsetof(MaterialParams, occlusion_texture) == 48);
    CHECK(offsetof(MaterialParams, flags) == 52);
    CHECK(offsetof(MaterialParams, alpha_cutoff) == 56);
    CHECK(offsetof(MaterialParams, translucency) == 60);
}

TEST_CASE("MaterialParams default-constructs to the single-texture behaviour of the samples",
          "[materials]") {
    const MaterialParams params{};
    CHECK(params.albedo[0] == 1.0F);
    CHECK(params.albedo[1] == 1.0F);
    CHECK(params.albedo[2] == 1.0F);
    CHECK(params.albedo[3] == 1.0F);
    CHECK(params.roughness == 0.5F);
    CHECK(params.metallic == 0.0F);
    CHECK(params.normal_scale == 1.0F);
    CHECK(params.occlusion_strength == 1.0F);
    // Every map is absent, so the shader falls back to the draw's texture and the neutral values.
    CHECK(params.base_color_texture == aurore::rhi::kInvalidBindlessIndex);
    CHECK(params.normal_texture == aurore::rhi::kInvalidBindlessIndex);
    CHECK(params.roughness_texture == aurore::rhi::kInvalidBindlessIndex);
    CHECK(params.metallic_texture == aurore::rhi::kInvalidBindlessIndex);
    CHECK(params.occlusion_texture == aurore::rhi::kInvalidBindlessIndex);
    CHECK(params.flags == 0);
    // An opaque material (0038:T001): the cutoff only applies under kMaterialFlagAlphaMask.
    CHECK(params.alpha_cutoff == 0.5F);
    CHECK(params.translucency == 0.0F);
}
