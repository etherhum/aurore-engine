// The upload service (0044:T005): the staging-ring bookkeeping on the CPU, and the whole service on
// a real GPU. The GPU cases are hidden: they need a Vulkan device and the validation layers, which
// CI does not have (KI-0001). Run them with `aurore_tests "[gpu]"`.

#include <aurore/platform/window.hpp>
#include <aurore/rhi/device.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <vector>

#include "../engine/rhi/vulkan/src/vulkan_device_selection.hpp"
#include "../engine/rhi/vulkan/src/vulkan_staging_ring.hpp"
#include "gpu_bench.hpp"
#include "log_capture.hpp"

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
    const test::LogCapture validation("VulkanValidation");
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
    const test::LogCapture validation("VulkanValidation");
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

TEST_CASE("uploaded textures and sampled images hold their pixels", "[.][gpu][rhi]") {
    const test::LogCapture validation("VulkanValidation");
    const test::LogCapture rhi_log("RHI");
    {
        UploadBench bench;
        std::mt19937 random(7); // NOLINT(bugprone-random-generator-seed): reproducible
        // 40000 bytes fit the ring, 240000 do not; several are pending at once.
        std::vector<rhi::ImageHandle> textures;
        std::vector<Bytes> pixels;
        for (const std::uint32_t width : {100U, 600U, 100U, 100U, 601U}) {
            const rhi::TextureDesc desc{.width = width,
                                        .height = 100,
                                        .format = rhi::Format::R8G8B8A8_UNORM,
                                        .generate_mips = true};
            pixels.push_back(random_bytes(random, std::size_t{width} * 100 * 4));
            textures.push_back(bench.resources().create_texture_image(
                desc, pixels.back().data(), pixels.back().size(), bench.uploads()));
            REQUIRE(textures.back().valid());
        }
        for (std::size_t i = 0; i < textures.size(); ++i) {
            Bytes levels = bench.read_image(textures[i], 4);
            CHECK(levels.size() > pixels[i].size());
            levels.resize(pixels[i].size());
            CHECK(levels == pixels[i]);
        }

        const rhi::SampledImageDesc cube{.width = 16,
                                         .height = 16,
                                         .mip_levels = 3,
                                         .array_layers = rhi::kCubeFaceCount,
                                         .cube = true,
                                         .usage = rhi::ImageUsage::Sampled |
                                                  rhi::ImageUsage::TransferSrc};
        // Finite half floats only: a copy may not preserve a NaN's payload.
        Bytes texels = random_bytes(random, rhi::sampled_image_data_bytes(cube));
        for (std::size_t i = 1; i < texels.size(); i += 2) {
            texels[i] &= std::byte{0x3F};
        }
        const rhi::ImageHandle image = bench.resources().create_sampled_image(
            cube, texels.data(), texels.size(), bench.uploads());
        REQUIRE(image.valid());
        CHECK(bench.read_image(image, rhi::kSampledImageTexelBytes) == texels);
    }
    check_clean(validation, rhi_log);
}

TEST_CASE("a texture uploaded in parts equals one uploaded at once", "[.][gpu][rhi]") {
    const test::LogCapture validation("VulkanValidation");
    const test::LogCapture rhi_log("RHI");
    {
        UploadBench bench;
        std::mt19937 random(9); // NOLINT(bugprone-random-generator-seed): reproducible
        const rhi::TextureDesc desc{.width = 100,
                                    .height = 90,
                                    .format = rhi::Format::R8G8B8A8_UNORM,
                                    .generate_mips = true};
        const std::size_t row = std::size_t{desc.width} * 4;
        const Bytes pixels = random_bytes(random, row * desc.height);
        const rhi::ImageHandle whole = bench.resources().create_texture_image(
            desc, pixels.data(), pixels.size(), bench.uploads());
        const rhi::ImageHandle parts = bench.resources().begin_texture_image(desc);
        const rhi::ImageHandle unfinished = bench.resources().begin_texture_image(desc);
        REQUIRE(parts.valid());
        const auto upload = [&](rhi::ImageHandle image, std::uint32_t first, std::size_t rows) {
            bench.resources().upload_texture_rows(image, first, pixels.data() + first * row,
                                                  rows * row, bench.uploads());
        };
        upload(parts, 0, 1);
        upload(unfinished, 0, 10);
        bench.uploads().submit_and_wait([](VkCommandBuffer) {}); // a frame between two parts
        upload(parts, 1, 60);
        CHECK_THROWS_AS(upload(parts, 60, 1), std::invalid_argument); // out of order
        CHECK_THROWS_AS(bench.resources().upload_texture_rows(parts, 61, pixels.data(), row + 1,
                                                              bench.uploads()),
                        std::invalid_argument);
        bench.uploads().submit_and_wait([](VkCommandBuffer) {});
        upload(parts, 61, 29);
        CHECK_THROWS_AS(upload(parts, 0, 1), std::invalid_argument); // complete
        CHECK(bench.read_image(parts, 4) == bench.read_image(whole, 4));
        // Destroyed halfway, as an asset nobody waits for any more.
        bench.resources().destroy_image(unfinished);
    }
    check_clean(validation, rhi_log);
}

TEST_CASE("a job whose recording throws keeps the pending uploads", "[.][gpu][rhi]") {
    const test::LogCapture validation("VulkanValidation");
    const test::LogCapture rhi_log("RHI");
    {
        UploadBench bench;
        std::mt19937 random(8); // NOLINT(bugprone-random-generator-seed): reproducible
        const rhi::BufferHandle buffer = bench.create_buffer(1024);
        bench.uploads().submit_and_wait([](VkCommandBuffer) {});
        const Bytes expected = random_bytes(random, 1024);
        bench.upload(buffer, 0, std::span(expected).first(512));
        for (int i = 0; i < 3; ++i) {
            CHECK_THROWS_MATCHES(bench.uploads().submit_and_wait([&](VkCommandBuffer) {
                // Uploading while a job records is allowed.
                bench.upload(buffer, 512, std::span(expected).last(512));
                throw std::runtime_error("injected");
            }),
                                 std::runtime_error, Catch::Matchers::Message("injected"));
        }
        CHECK(bench.read_buffer(buffer, 1024) == expected);
    }
    check_clean(validation, rhi_log);
}

// The device's own use of the service: uploads between and inside frames, and resources destroyed
// while their upload is pending or executing.
TEST_CASE("resources destroyed with a pending upload outlive it", "[.][gpu][rhi]") {
    const test::LogCapture validation("VulkanValidation");
    const test::LogCapture rhi_log("RHI");
    platform::InputSystem input;
    const std::unique_ptr<platform::Window> window =
        platform::Window::create({.width = 320, .height = 180, .hidden = true}, input);
    {
        const std::unique_ptr<rhi::Device> device =
            rhi::Device::create({.window = window->native_window(),
                                 .width = window->pixel_size().width,
                                 .height = window->pixel_size().height,
                                 .enable_validation = true});
        // 4 MiB each: a round of ten exceeds the device's ring.
        const rhi::TextureDesc desc{.width = 1024, .height = 1024, .generate_mips = true};
        const Bytes pixels(std::size_t{1024} * 1024 * 4, std::byte{0x40});
        const Bytes data(65536, std::byte{1});
        const std::uint32_t free_slots = device->free_texture_slots();
        const auto churn = [&](int count) {
            for (int i = 0; i < count; ++i) {
                const rhi::Texture texture = device->create_texture(desc, pixels);
                REQUIRE(texture.valid());
                const rhi::BufferHandle buffer = device->create_buffer(
                    {.size = data.size(),
                     .usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst});
                device->upload_buffer_data(buffer, 0, data.data(), data.size());
                device->upload_buffer_data(buffer, 0, data.data(), data.size());
                device->destroy_buffer(buffer);
                device->destroy_texture(texture);
            }
        };
        churn(10);
        for (int frame = 0; frame < 8; ++frame) {
            REQUIRE(device->render_frame([&](rhi::CommandList&) { churn(frame % 3); }));
            churn(frame % 2);
        }
        churn(1);
        device->wait_idle(); // runs the pending uploads before the destructions
        CHECK(device->free_texture_slots() == free_slots);
        // The frames end with nothing pending: every slot is freed without an idle wait.
        churn(2);
        for (int frame = 0; frame < 6; ++frame) {
            REQUIRE(device->render_frame([](rhi::CommandList&) {}));
        }
        CHECK(device->free_texture_slots() == free_slots);
        churn(1); // the destructor runs these
    }
    check_clean(validation, rhi_log);
}
