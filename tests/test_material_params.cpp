#include <aurore/materials/material_params.hpp>
#include <aurore/materials/material_slot_allocator.hpp>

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

// spec 0006, T003: mirrors test_rhi_types.cpp's existing
// BindlessSlotAllocator coverage exactly, applied to
// MaterialSlotAllocator's identical logic.
TEST_CASE("MaterialSlotAllocator allocation/free logic", "[materials]") {
    MaterialSlotAllocator allocator;

    SECTION("Sequential allocation increments") {
        CHECK(allocator.allocate() == 0);
        CHECK(allocator.allocate() == 1);
        CHECK(allocator.allocate() == 2);
        CHECK(allocator.allocated_count() == 3);
    }

    SECTION("Freed slots are reused (LIFO) before growing the counter") {
        const std::uint32_t a = allocator.allocate();
        const std::uint32_t b = allocator.allocate();
        allocator.free(a);
        const std::uint32_t c = allocator.allocate();
        CHECK(c == a);
        CHECK(allocator.allocate() != b);
        CHECK(allocator.allocated_count() == 3);
    }

    SECTION("Freeing all allocated slots returns count to zero") {
        const std::uint32_t a = allocator.allocate();
        const std::uint32_t b = allocator.allocate();
        allocator.free(a);
        allocator.free(b);
        CHECK(allocator.allocated_count() == 0);
    }
}
