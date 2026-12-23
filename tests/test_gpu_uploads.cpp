// Buffer contents on a real GPU: uploads and fills. Hidden (gpu_bench.hpp); run it with
// `aurore_gpu_tests "[gpu]"`.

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

TEST_CASE("a compute job has no frame slot and no scissor", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        const test::GpuBench bench;
        CHECK(bench.device().run_compute_job([](rhi::CommandList& cmd) {
            CHECK_THROWS_AS(static_cast<void>(cmd.frame_slot()), std::logic_error);
            CHECK_THROWS_AS(cmd.set_scissor(rhi::kWholeRenderArea), std::logic_error);
        }));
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

TEST_CASE("a fill leaves the bound pipeline and its resources alone", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const rhi::PipelineHandle add = bench.compute_pipeline(R"(
struct PassResources { RWStructuredBuffer<uint> words; };
ParameterBlock<PassResources> pass;
struct Constants { uint value; };
[[vk::push_constant]] Constants pc;
[shader("compute")][numthreads(4, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    pass.words[id.x] += pc.value;
}
)",
                                                               sizeof(std::uint32_t));
        const rhi::BufferHandle words = bench.buffer(Bytes(16));
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            const std::uint32_t value = 5;
            // The block may come before the pipeline.
            cmd.bind_group(add, "pass", {{"words", rhi::BufferRange{words, 0, 16}}});
            cmd.push_constants(add, &value, sizeof(value));
            cmd.bind_pipeline(add);
            cmd.dispatch(1, 1, 1);
            cmd.memory_barrier(ResourceState::ComputeReadWrite, ResourceState::TransferDst);
            cmd.fill_buffer({.buffer = words, .offset = 4, .size = 8}, 0x01020304);
            cmd.memory_barrier(ResourceState::TransferDst, ResourceState::ComputeReadWrite);
            cmd.dispatch(1, 1, 1);
            cmd.memory_barrier(ResourceState::ComputeReadWrite,
                               ResourceState::ComputeShaderReadOnly);
        }));
        CHECK(bench.difference(words, std::vector<std::uint32_t>{10, 0x01020309, 0x01020309, 10}) ==
              "none");
        device.destroy_buffer(words);
        device.destroy_pipeline(add);
    }
    log.check_clean();
}
