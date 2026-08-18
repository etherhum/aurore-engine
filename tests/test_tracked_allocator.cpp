#include <aurore/core/allocators/tracked_allocator.hpp>

#include <catch2/catch_test_macros.hpp>

using aurore::core::TrackedAllocator;

TEST_CASE("TrackedAllocator tracks a live allocation", "[allocators]") {
    TrackedAllocator::reset_for_tests();

    void* ptr = AURORE_TRACKED_ALLOC(128);
    REQUIRE(ptr != nullptr);

#if defined(AURORE_TRACKED_ALLOCATOR_ENABLED)
    REQUIRE(TrackedAllocator::live_allocation_count() == 1);
    REQUIRE(TrackedAllocator::live_byte_count() == 128);
#endif

    AURORE_TRACKED_FREE(ptr);

#if defined(AURORE_TRACKED_ALLOCATOR_ENABLED)
    REQUIRE(TrackedAllocator::live_allocation_count() == 0);
    REQUIRE(TrackedAllocator::live_byte_count() == 0);
#endif
}

TEST_CASE("TrackedAllocator reports an intentional leak", "[allocators]") {
    TrackedAllocator::reset_for_tests();

    void* leaked = AURORE_TRACKED_ALLOC(64);
    REQUIRE(leaked != nullptr);

#if defined(AURORE_TRACKED_ALLOCATOR_ENABLED)
    REQUIRE(TrackedAllocator::live_allocation_count() == 1);
#endif

    // Intentionally not freed: this test asserts the tracker *would*
    // detect it, then cleans up manually so the test process itself
    // doesn't leak.
    AURORE_TRACKED_FREE(leaked);
    TrackedAllocator::reset_for_tests();
}
