#include <aurore/core/allocators/tracked_allocator.hpp>
#include <aurore/core/logging.hpp>

#include <mutex>
#include <unordered_map>

namespace aurore::core {

namespace {

#if defined(AURORE_TRACKED_ALLOCATOR_ENABLED)
struct AllocationRecord {
    std::size_t size;
    const char* file;
    int line;
};

struct TrackerState {
    std::mutex mutex;
    std::unordered_map<void*, AllocationRecord> records;
    std::size_t live_bytes = 0;
};

TrackerState& state() {
    static TrackerState instance;
    return instance;
}
#endif

} // namespace

void* TrackedAllocator::allocate(std::size_t size, const char* file, int line) {
    void* ptr = std::malloc(size);
    if (ptr == nullptr) {
        return nullptr;
    }

#if defined(AURORE_TRACKED_ALLOCATOR_ENABLED)
    auto& s = state();
    std::lock_guard lock(s.mutex);
    s.records.emplace(ptr, AllocationRecord{size, file, line});
    s.live_bytes += size;
#else
    (void)file;
    (void)line;
#endif

    return ptr;
}

void TrackedAllocator::deallocate(void* ptr) noexcept {
    if (ptr == nullptr) {
        return;
    }

#if defined(AURORE_TRACKED_ALLOCATOR_ENABLED)
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (auto it = s.records.find(ptr); it != s.records.end()) {
        s.live_bytes -= it->second.size;
        s.records.erase(it);
    }
#endif

    std::free(ptr);
}

std::size_t TrackedAllocator::live_allocation_count() noexcept {
#if defined(AURORE_TRACKED_ALLOCATOR_ENABLED)
    auto& s = state();
    std::lock_guard lock(s.mutex);
    return s.records.size();
#else
    return 0;
#endif
}

std::size_t TrackedAllocator::live_byte_count() noexcept {
#if defined(AURORE_TRACKED_ALLOCATOR_ENABLED)
    auto& s = state();
    std::lock_guard lock(s.mutex);
    return s.live_bytes;
#else
    return 0;
#endif
}

void TrackedAllocator::report_leaks() {
#if defined(AURORE_TRACKED_ALLOCATOR_ENABLED)
    auto& s = state();
    std::lock_guard lock(s.mutex);
    if (s.records.empty()) {
        AURORE_LOG_INFO("Memory", "No leaks detected.");
        return;
    }

    AURORE_LOG_ERROR("Memory", "{} leaked allocation(s), {} byte(s) total:", s.records.size(),
                     s.live_bytes);
    for (const auto& [ptr, record] : s.records) {
        AURORE_LOG_ERROR("Memory", "  {} byte(s) at {}:{}", record.size, record.file, record.line);
    }
#else
    AURORE_LOG_INFO("Memory",
                    "Tracked allocator diagnostics disabled in this build configuration.");
#endif
}

void TrackedAllocator::reset_for_tests() {
#if defined(AURORE_TRACKED_ALLOCATOR_ENABLED)
    auto& s = state();
    std::lock_guard lock(s.mutex);
    s.records.clear();
    s.live_bytes = 0;
#endif
}

} // namespace aurore::core
