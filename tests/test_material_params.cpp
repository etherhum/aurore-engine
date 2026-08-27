#include <aurore/materials/material_params.hpp>
#include <aurore/materials/material_slot_allocator.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>

using namespace aurore::materials;

// spec 0006, T002: confirms MaterialParams' std430-friendly layout by
// construction (offsetof matches plan.md's documented field offsets) -
// mirrors the compile-time static_asserts in material_params.hpp with a
// runtime-visible test case, and exercises default-initialization.
TEST_CASE("MaterialParams has the documented 32-byte std430-friendly layout", "[materials]") {
    CHECK(sizeof(MaterialParams) == 32);
    CHECK(offsetof(MaterialParams, albedo) == 0);
    CHECK(offsetof(MaterialParams, roughness) == 16);
    CHECK(offsetof(MaterialParams, metallic) == 20);
    CHECK(offsetof(MaterialParams, albedo_texture_index) == 24);
    CHECK(offsetof(MaterialParams, _padding) == 28);
}

TEST_CASE("MaterialParams default-constructs to sane values", "[materials]") {
    const MaterialParams params{};
    CHECK(params.albedo[0] == 1.0F);
    CHECK(params.albedo[1] == 1.0F);
    CHECK(params.albedo[2] == 1.0F);
    CHECK(params.albedo[3] == 1.0F);
    CHECK(params.roughness == 0.5F);
    CHECK(params.metallic == 0.0F);
    CHECK(params.albedo_texture_index == aurore::rhi::kInvalidBindlessIndex);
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
