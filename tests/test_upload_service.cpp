// The Vulkan upload service (0044:T005): the staging-ring bookkeeping on the CPU, and on a real GPU
// what only its private classes show. Those cases are hidden: they need a Vulkan device and the
// validation layers, which CI does not have (KI-0001). Run them with `aurore_tests "[gpu]"`. What
// every backend must do is in test_gpu_uploads.cpp.

#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

#include "../engine/rhi/vulkan/src/vulkan_device_selection.hpp"
#include "../engine/rhi/vulkan/src/vulkan_staging_ring.hpp"
#include "log_capture.hpp"
#include "vulkan_upload_bench.hpp"

using namespace aurore;
using rhi::StagingRing;

TEST_CASE("StagingRing hands out aligned space and frees it by timeline value", "[rhi]") {
    StagingRing ring(100);
    CHECK_FALSE(ring.allocate(0, 1).has_value());
    CHECK_FALSE(ring.allocate(101, 1).has_value());
    CHECK_FALSE(ring.has_pending());
    CHECK_FALSE(ring.oldest_value().has_value());

    CHECK(ring.allocate(10, 16) == 0U);
    CHECK(ring.allocate(10, 16) == 16U);
    CHECK(ring.has_pending());
    ring.submitted(1);
    CHECK_FALSE(ring.has_pending());
    CHECK(ring.allocate(60, 16) == 32U); // up to 92
    ring.submitted(2);

    // 8 bytes are left at the end and nothing at the start.
    CHECK_FALSE(ring.allocate(20, 16).has_value());
    CHECK(ring.oldest_value() == 1U);
    ring.release(0);
    CHECK_FALSE(ring.allocate(20, 16).has_value());
    ring.release(1); // 0 to 26 is free: the end of the ring is skipped
    CHECK_FALSE(ring.allocate(27, 16).has_value());
    CHECK(ring.allocate(20, 16) == 0U);
    CHECK(ring.oldest_value() == 2U);
    ring.submitted(3);
    ring.submitted(4); // without new space: no region
    ring.release(2);
    CHECK(ring.oldest_value() == 3U);
    ring.release(3);
    CHECK_FALSE(ring.oldest_value().has_value());
    // An empty ring fits its whole capacity, wherever the last allocation ended.
    CHECK(ring.allocate(100, 16) == 0U);
}

TEST_CASE("StagingRing never hands out bytes that are still in use", "[rhi]") {
    constexpr std::uint64_t kCapacity = 1024;
    struct Range {
        std::uint64_t begin;
        std::uint64_t end;
        std::uint64_t value;
    };
    StagingRing ring(kCapacity);
    std::mt19937 random(44); // NOLINT(bugprone-random-generator-seed): reproducible
    std::vector<Range> live;
    std::uint64_t value = 1;
    std::uint64_t completed = 0;
    int allocated = 0;
    for (int step = 0; step < 20000; ++step) {
        const std::uint64_t size = 1 + random() % 400;
        const std::uint64_t alignment = std::uint64_t{1} << (random() % 6);
        if (const auto offset = ring.allocate(size, alignment)) {
            ++allocated;
            REQUIRE(*offset % alignment == 0);
            REQUIRE(*offset + size <= kCapacity);
            for (const Range& range : live) {
                REQUIRE((*offset + size <= range.begin || range.end <= *offset));
            }
            live.push_back({*offset, *offset + size, value});
        } else {
            // Full: submit, then let one more submission finish.
            ring.submitted(value++);
            REQUIRE(ring.oldest_value().has_value());
            completed = *ring.oldest_value();
            ring.release(completed);
            std::erase_if(live, [&](const Range& range) { return range.value <= completed; });
        }
        if (random() % 3 == 0) {
            ring.submitted(value++);
        }
    }
    CHECK(allocated > 5000);
}

TEST_CASE("buffers upload in place only when the main device heap is host-visible", "[rhi]") {
    constexpr VkMemoryPropertyFlags kLocal = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    constexpr VkMemoryPropertyFlags kHost = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    VkPhysicalDeviceMemoryProperties memory{};
    memory.memoryHeapCount = 3;
    memory.memoryHeaps[0] = {.size = 24ULL << 30, .flags = VK_MEMORY_HEAP_DEVICE_LOCAL_BIT};
    memory.memoryHeaps[1] = {.size = 64ULL << 30, .flags = 0};
    memory.memoryHeaps[2] = {.size = 256ULL << 20, .flags = VK_MEMORY_HEAP_DEVICE_LOCAL_BIT};
    memory.memoryTypeCount = 3;
    memory.memoryTypes[0] = {.propertyFlags = kLocal, .heapIndex = 0};
    memory.memoryTypes[1] = {.propertyFlags = kHost, .heapIndex = 1};
    memory.memoryTypes[2] = {.propertyFlags = kLocal | kHost, .heapIndex = 2};
    CHECK_FALSE(rhi::supports_in_place_uploads(memory)); // the 256 MiB window
    memory.memoryTypes[2].heapIndex = 0;                 // resizable BAR
    CHECK(rhi::supports_in_place_uploads(memory));
    CHECK_FALSE(rhi::supports_in_place_uploads({}));
}

namespace {

using test::Bytes;
using test::check_clean;
using test::UploadBench;

Bytes random_bytes(std::mt19937& random, std::size_t size) {
    Bytes bytes(size);
    for (std::byte& byte : bytes) {
        byte = static_cast<std::byte>(random());
    }
    return bytes;
}

} // namespace

TEST_CASE("uploads of every size reach the GPU in call order", "[.][gpu][rhi]") {
    const test::LogCapture validation(rhi::kValidationLogCategory);
    const test::LogCapture rhi_log("RHI");
    {
        UploadBench bench;
        std::mt19937 random(5); // NOLINT(bugprone-random-generator-seed): reproducible
        constexpr std::size_t kSize = std::size_t{256} * 1024;
        const rhi::BufferHandle buffer = bench.create_buffer(kSize);
        // After a submission the buffer is no longer written in place.
        Bytes expected = random_bytes(random, kSize); // larger than the ring
        bench.uploads().submit_and_wait([](VkCommandBuffer) {});
        bench.upload(buffer, 0, expected);
        CHECK(bench.read_buffer(buffer, kSize) == expected);
        for (int round = 0; round < 8; ++round) {
            // Overlapping ranges, several rings' worth, with one oversized upload in between.
            for (int i = 0; i < 40; ++i) {
                const std::size_t size = i == 20 ? 100000 : 1 + random() % 20000;
                const std::size_t offset = random() % (kSize - size);
                const Bytes data = random_bytes(random, size);
                bench.upload(buffer, offset, data);
                std::ranges::copy(data, expected.begin() + static_cast<std::ptrdiff_t>(offset));
            }
            REQUIRE(bench.read_buffer(buffer, kSize) == expected);
        }
        // Two oversized uploads in a row wait for each other.
        for (int i = 0; i < 2; ++i) {
            expected = random_bytes(random, kSize);
            bench.upload(buffer, 0, expected);
        }
        CHECK(bench.read_buffer(buffer, kSize) == expected);
        CHECK(bench.uploads().completed_value() == bench.uploads().pending_value());
    }
    check_clean(validation, rhi_log);
}

TEST_CASE("a new buffer is written in place, a submitted one through the ring", "[.][gpu][rhi]") {
    const test::LogCapture validation(rhi::kValidationLogCategory);
    const test::LogCapture rhi_log("RHI");
    {
        UploadBench bench;
        std::mt19937 random(6); // NOLINT(bugprone-random-generator-seed): reproducible
        const bool in_place = rhi_log.count("in-place buffer uploads: true") == 1;
        Bytes expected = random_bytes(random, 4096);
        const rhi::BufferHandle buffer = bench.create_buffer(expected.size());
        const std::uint64_t idle = bench.uploads().pending_value();
        bench.upload(buffer, 0, expected);
        // In place: no batch is pending. Elsewhere the same call is staged.
        CHECK(bench.uploads().pending_value() == (in_place ? idle : idle + 1));
        CHECK(bench.read_buffer(buffer, expected.size()) == expected);

        const Bytes tail = random_bytes(random, 96);
        bench.upload(buffer, 4000, tail);
        std::ranges::copy(tail, expected.begin() + 4000);
        CHECK(bench.uploads().pending_value() == bench.uploads().completed_value() + 1);
        CHECK(bench.read_buffer(buffer, expected.size()) == expected);
    }
    check_clean(validation, rhi_log);
}
