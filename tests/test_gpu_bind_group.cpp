// Parameter blocks on a real GPU. Hidden (gpu_bench.hpp); run it with `aurore_gpu_tests "[gpu]"`.

#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/device.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using rhi::BufferRange;
using rhi::ResourceState;

TEST_CASE("bind groups bind what they name on the GPU, however many a job takes",
          "[.][gpu][rhi][bind_group]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();

        // One group per dispatch, far more than a backend allocates at once (64 with Vulkan), three
        // times over: they are recycled between the jobs. The fields are on purpose in the reverse
        // of the bind order.
        const rhi::PipelineHandle add = bench.compute_pipeline(R"(
struct PassResources {
    StructuredBuffer<uint> source;
    RWStructuredBuffer<uint> destination;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(1, 1, 1)] void main() {
    pass.destination[0] = pass.source[0] * 3 + 1;
}
)");
        constexpr std::size_t kStride = 256;
        constexpr std::size_t kStrideWords = kStride / 4;
        constexpr std::size_t kGroups = 500;
        for (const std::uint32_t round : {1U, 2U, 3U}) {
            std::vector<std::uint32_t> values(kGroups * kStrideWords);
            std::vector<std::uint32_t> expected(values.size());
            const rhi::BufferHandle output = bench.buffer(std::as_bytes(std::span(expected)));
            for (std::uint32_t i = 0; i < kGroups; ++i) {
                values[i * kStrideWords] = i * round;
                expected[i * kStrideWords] = i * round * 3 + 1;
            }
            const rhi::BufferHandle input = bench.buffer(std::as_bytes(std::span(values)));
            REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(add);
                for (std::size_t i = 0; i < kGroups; ++i) {
                    const std::size_t offset = i * kStride;
                    cmd.bind_group(add, "pass",
                                   {{"destination", BufferRange{output, offset, 4}},
                                    {"source", BufferRange{input, offset, 4}}});
                    cmd.dispatch(1, 1, 1);
                }
                CHECK_THROWS_AS(cmd.bind_group(add, "pass", {{"source", BufferRange{input, 0, 4}}}),
                                std::invalid_argument);
                CHECK_THROWS_AS(cmd.bind_group(add, "view", {}), std::invalid_argument);
            }));
            CHECK(bench.difference(output, expected) == "none");
            device.destroy_buffer(input);
            device.destroy_buffer(output);
        }

        // Single-mip views of one image, read and written in the same job. In level 0 the middle
        // 2x2 texels of every 4x4 block hold four times the face's value and the others nothing:
        // each box average is then the face's value, but level 2 read straight from level 0 is not.
        const rhi::SampledImageDesc cube{.width = 8,
                                         .height = 8,
                                         .mip_levels = 3,
                                         .array_layers = rhi::kCubeFaceCount,
                                         .cube = true,
                                         .usage =
                                             rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage};
        constexpr std::array<std::uint16_t, 6> kFaces{0x3C00, 0x4000, 0x4200,
                                                      0x4400, 0x4500, 0x4600}; // 1 to 6
        constexpr std::uint16_t kTimesFour = 0x0800;                           // exponent + 2
        constexpr std::uint32_t kLevel0 = 8 * 8 * 6;
        std::vector<std::uint16_t> texels(rhi::sampled_image_data_bytes(cube) / 2);
        for (std::uint32_t texel = 0; texel < kLevel0; ++texel) {
            const auto middle = [](std::uint32_t edge) { return edge % 4 == 1 || edge % 4 == 2; };
            const std::uint16_t value =
                middle(texel % 8) && middle(texel / 8 % 8) ? kFaces.at(texel / 64) + kTimesFour : 0;
            texels[texel * 4] = texels[texel * 4 + 1] = texels[texel * 4 + 2] = value;
            texels[texel * 4 + 3] = 0x3C00;
        }
        const rhi::ImageHandle image =
            device.create_sampled_image(cube, std::as_bytes(std::span(texels)));
        REQUIRE(image.valid());
        const auto shader =
            bench.compile_file(rhi::ShaderStage::Compute, "environment_cube_downsample.comp.slang");
        const rhi::PipelineHandle downsample = device.create_compute_pipeline(
            {.compute_shader = shader.module_desc(), .push_constant_size = 16});
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(downsample);
            cmd.transition_image(image, {0, 1, 0, 6}, ResourceState::ShaderReadOnly,
                                 ResourceState::ComputeShaderReadOnly);
            for (std::uint32_t mip = 1; mip < 3; ++mip) {
                cmd.transition_image(image, {mip, 1, 0, 6}, ResourceState::ShaderReadOnly,
                                     ResourceState::ComputeWrite);
                cmd.bind_group(downsample, "pass",
                               {{"source", rhi::SampledTextureView{image, mip - 1, 1}},
                                {"destination", rhi::StorageTextureView{image, mip}},
                                {"linear_clamp", rhi::StaticSampler::LinearClamp}});
                const std::array<std::uint32_t, 4> constants{8U >> mip, 0, 0, 0};
                cmd.push_constants(downsample, constants.data(), sizeof(constants));
                cmd.dispatch(1, 1, 6);
                cmd.transition_image(image, {mip, 1, 0, 6}, ResourceState::ComputeWrite,
                                     ResourceState::ComputeShaderReadOnly);
            }
            cmd.transition_image(image, {0, 3, 0, 6}, ResourceState::ComputeShaderReadOnly,
                                 ResourceState::ShaderReadOnly);
        }));
        // Level 0 as uploaded, then every texel of a face holds its value: mip-major, face-major.
        std::vector<float> expected;
        expected.reserve(texels.size());
        for (std::size_t i = 0; i < std::size_t{kLevel0} * 4; ++i) {
            expected.push_back(test::half_to_float(texels[i]));
        }
        for (std::uint32_t mip = 1; mip < 3; ++mip) {
            for (const std::uint16_t face : kFaces) {
                const float value = test::half_to_float(face);
                for (std::uint32_t texel = 0; texel < (64U >> (2 * mip)); ++texel) {
                    expected.insert(expected.end(), {value, value, value, 1.0F});
                }
            }
        }
        REQUIRE(expected.size() == texels.size());
        const rhi::BufferHandle levels = bench.texels(image, cube);
        CHECK(bench.difference(levels, expected) == "none");
        device.destroy_buffer(levels);
        device.destroy_image(image);
        device.destroy_pipeline(downsample);
        device.destroy_pipeline(add);
    }
    log.check_clean();
}
