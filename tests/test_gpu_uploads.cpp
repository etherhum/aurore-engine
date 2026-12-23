// Buffer contents on a real GPU: uploads, fills and resources destroyed early. Hidden
// (gpu_bench.hpp); run it with `aurore_gpu_tests "[gpu]"`.

#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <stdexcept>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using rhi::ResourceState;
using test::Bytes;

TEST_CASE("buffer uploads of every size arrive in call order", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        std::mt19937 random(5); // NOLINT(bugprone-random-generator-seed): reproducible
        // More than a backend stages at once (32 MiB with Vulkan).
        constexpr std::size_t kSize = std::size_t{40} * 1024 * 1024;
        const Bytes source = test::random_bytes(random, kSize);
        Bytes expected = test::random_bytes(random, kSize);
        const rhi::BufferHandle buffer = bench.buffer(expected);
        CHECK(bench.difference(buffer, expected) == "none");

        // Overlapping ranges: a later upload wins, whatever path each of them takes.
        const auto upload = [&](std::size_t size) {
            const std::size_t offset = random() % (kSize - size);
            const std::span<const std::byte> data =
                std::span(source).subspan(random() % (kSize - size), size);
            device.upload_buffer_data(buffer, offset, data.data(), size);
            std::ranges::copy(data, expected.begin() + static_cast<std::ptrdiff_t>(offset));
        };
        for (int round = 0; round < 3; ++round) {
            for (int i = 0; i < 12; ++i) {
                upload(1 + random() % (std::size_t{6} * 1024 * 1024));
                for (int small = 0; small < 20; ++small) {
                    upload(1 + random() % 20000);
                }
            }
            REQUIRE(bench.difference(buffer, expected) == "none");
        }
        // Two uploads of the whole buffer in a row.
        device.upload_buffer_data(buffer, 0, expected.data(), kSize);
        device.upload_buffer_data(buffer, 0, source.data(), kSize);
        CHECK(bench.difference(buffer, source) == "none");
        // The comparison itself can fail, here at the first word and at the last alone.
        CHECK(bench.difference(buffer, expected).contains(" words differ, the first at 0:"));
        expected = source;
        expected.back() ^= std::byte{1};
        CHECK(bench.difference(buffer, expected).starts_with("1 of 10485760 words differ"));
        device.destroy_buffer(buffer);
    }
    log.check_clean();
}

TEST_CASE("a job whose recording throws loses no upload", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        std::mt19937 random(8); // NOLINT(bugprone-random-generator-seed): reproducible
        const rhi::BufferHandle buffer = bench.buffer(std::size_t{1024});
        REQUIRE(device.run_compute_job([](rhi::CommandList&) {}));
        const Bytes expected = test::random_bytes(random, 1024);
        device.upload_buffer_data(buffer, 0, expected.data(), 512);
        for (int i = 0; i < 3; ++i) {
            CHECK_THROWS_MATCHES(device.run_compute_job([&](rhi::CommandList&) {
                // Uploading while a job records is allowed.
                device.upload_buffer_data(buffer, 512, expected.data() + 512, 512);
                throw std::runtime_error("injected");
            }),
                                 std::runtime_error, Catch::Matchers::Message("injected"));
        }
        CHECK(bench.difference(buffer, expected) == "none");
        device.destroy_buffer(buffer);
    }
    log.check_clean();
}

TEST_CASE("a fill writes its range and nothing else", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        std::mt19937 random(10); // NOLINT(bugprone-random-generator-seed): reproducible
        std::vector<std::uint32_t> expected(16384);
        std::ranges::generate(expected, [&] { return static_cast<std::uint32_t>(random()); });
        const std::size_t size = expected.size() * sizeof(std::uint32_t);
        const rhi::BufferHandle buffer = bench.buffer(std::as_bytes(std::span(expected)));

        struct Fill {
            std::size_t first;
            std::size_t count;
            std::uint32_t value;
        };
        // One word, a range at no larger alignment than 4 and the end of the buffer. The bytes of
        // each value differ.
        constexpr std::array<Fill, 3> kFills{
            {{3, 1, 0x01020304}, {1001, 9001, 0xDEADBEEF}, {16000, 384, 0x7FC00001}}};
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            for (const Fill& fill : kFills) {
                cmd.fill_buffer(
                    {.buffer = buffer, .offset = fill.first * 4, .size = fill.count * 4},
                    fill.value);
                std::fill_n(expected.begin() + static_cast<std::ptrdiff_t>(fill.first), fill.count,
                            fill.value);
            }
            for (const rhi::BufferRange& range :
                 {rhi::BufferRange{.buffer = buffer}, rhi::BufferRange{.buffer = buffer, .size = 6},
                  rhi::BufferRange{.buffer = buffer, .offset = 2, .size = 4},
                  rhi::BufferRange{.buffer = buffer, .offset = size, .size = 4},
                  rhi::BufferRange{.size = 4}}) {
                CHECK_THROWS_AS(cmd.fill_buffer(range, 0), std::invalid_argument);
            }
            cmd.memory_barrier(ResourceState::TransferDst, ResourceState::ComputeShaderReadOnly);
        }));
        CHECK(bench.difference(buffer, expected) == "none");
        device.destroy_buffer(buffer);
    }
    log.check_clean();
}

// Uploads between and inside frames, and resources destroyed while their upload is pending or
// executing.
TEST_CASE("resources destroyed with a pending upload outlive it", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        const test::GpuBench bench;
        rhi::Device& device = bench.device();
        // 4 MiB each: a round of ten is more than a backend stages at once.
        const rhi::TextureDesc desc{.width = 1024, .height = 1024, .generate_mips = true};
        const Bytes pixels(std::size_t{1024} * 1024 * 4, std::byte{0x40});
        const Bytes data(65536, std::byte{1});
        const std::uint32_t free_slots = device.free_texture_slots();
        const auto churn = [&](int count) {
            for (int i = 0; i < count; ++i) {
                const rhi::Texture texture = device.create_texture(desc, pixels);
                REQUIRE(texture.valid());
                const rhi::BufferHandle buffer = device.create_buffer(
                    {.size = data.size(),
                     .usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::TransferDst});
                device.upload_buffer_data(buffer, 0, data.data(), data.size());
                device.upload_buffer_data(buffer, 0, data.data(), data.size());
                device.destroy_buffer(buffer);
                device.destroy_texture(texture);
            }
        };
        churn(10);
        for (int frame = 0; frame < 8; ++frame) {
            REQUIRE(device.render_frame([&](rhi::CommandList&) { churn(frame % 3); }));
            churn(frame % 2);
        }
        churn(1);
        device.wait_idle(); // runs the pending uploads before the destructions
        CHECK(device.free_texture_slots() == free_slots);
        // The frames end with nothing pending: every slot is freed without an idle wait.
        churn(2);
        for (int frame = 0; frame < 6; ++frame) {
            REQUIRE(device.render_frame([](rhi::CommandList&) {}));
        }
        CHECK(device.free_texture_slots() == free_slots);
        churn(1); // the destructor runs these
    }
    log.check_clean();
}
