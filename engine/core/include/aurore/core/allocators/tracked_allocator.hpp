#pragma once

#include <cstddef>
#include <cstdlib>

namespace aurore::core {

// Debug-only allocation tracker: wraps malloc/free with call-site
// bookkeeping so leaks and outstanding allocations can be reported at
// shutdown. In Release builds (AURORE_TRACKED_ALLOCATOR_ENABLED not
// defined), these calls degrade to plain malloc/free with no bookkeeping
// overhead.
//
// Spec 0001-platform-layer, R5.
class TrackedAllocator {
public:
    // Allocates `size` bytes, recording `file`/`line` as the call site in
    // Debug builds.
    static void* allocate(std::size_t size, const char* file, int line);

    // Frees a pointer previously returned by allocate(). No-op for
    // nullptr.
    static void deallocate(void* ptr) noexcept;

    // Number of allocations made via allocate() not yet freed.
    static std::size_t live_allocation_count() noexcept;

    // Total bytes currently outstanding across all live allocations.
    static std::size_t live_byte_count() noexcept;

    // Logs (category "Memory") every currently-outstanding allocation and
    // its call site. Intended to be called at shutdown to surface leaks.
    static void report_leaks();

    // Resets all tracking state. Intended for test isolation only.
    static void reset_for_tests();
};

} // namespace aurore::core

// Convenience macro capturing the call site automatically.
#define AURORE_TRACKED_ALLOC(size)                                                                 \
    ::aurore::core::TrackedAllocator::allocate((size), __FILE__, __LINE__)
#define AURORE_TRACKED_FREE(ptr) ::aurore::core::TrackedAllocator::deallocate((ptr))
