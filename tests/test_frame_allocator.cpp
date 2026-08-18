#include <aurore/core/allocators/frame_allocator.hpp>

#include <catch2/catch_test_macros.hpp>

using aurore::core::FrameAllocator;

TEST_CASE("FrameAllocator allocates within capacity", "[allocators]") {
    FrameAllocator allocator(1024);

    void* a = allocator.allocate(64);
    void* b = allocator.allocate(128);

    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    REQUIRE(a != b);
    REQUIRE(allocator.used() >= 192);
}

TEST_CASE("FrameAllocator returns nullptr when exhausted", "[allocators]") {
    FrameAllocator allocator(16);

    void* a = allocator.allocate(16);
    REQUIRE(a != nullptr);

    void* b = allocator.allocate(1);
    REQUIRE(b == nullptr);
}

TEST_CASE("FrameAllocator reset reclaims all capacity", "[allocators]") {
    FrameAllocator allocator(64);

    REQUIRE(allocator.allocate(64) != nullptr);
    REQUIRE(allocator.allocate(1) == nullptr);

    allocator.reset();
    REQUIRE(allocator.used() == 0);
    REQUIRE(allocator.allocate(64) != nullptr);
}

TEST_CASE("FrameAllocator respects alignment", "[allocators]") {
    FrameAllocator allocator(256);

    void* p = allocator.allocate(1, 16);
    REQUIRE(p != nullptr);
    REQUIRE((reinterpret_cast<std::uintptr_t>(p) % 16) == 0);
}
