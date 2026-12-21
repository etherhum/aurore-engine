// Hidden Vulkan descriptor coverage. Run aurore_tests "[gpu]" on real hardware.
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/bindless_members.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "../engine/rhi/vulkan/src/vulkan_bind_groups.hpp"
#include "../engine/rhi/vulkan/src/vulkan_command_list.hpp"
#include "../engine/rhi/vulkan/src/vulkan_pipeline.hpp"
#include "gpu_bench.hpp"
#include "log_capture.hpp"
#include "test_scratch.hpp"

using namespace aurore::rhi;

namespace {

using aurore::test::Bytes;

constexpr ImageUsage kStorageUsage = ImageUsage::Sampled | ImageUsage::Storage;

std::filesystem::path scratch(const char* name) {
    const std::filesystem::path dir = aurore::test::process_scratch_root() / "bind_group" / name;
    std::filesystem::create_directories(dir);
    return dir;
}

aurore::shader_system::CompiledShader compile(const std::filesystem::path& source,
                                              const char* name) {
    aurore::shader_system::CompileRequest request;
    request.format = ShaderFormat::Spirv;
    request.source_path = source;
    request.stage = ShaderStage::Compute;
    request.intermediate_dir = scratch(name);
    return aurore::shader_system::compile(request);
}

} // namespace

TEST_CASE("bind groups bind what they name on the GPU, however many a job takes",
          "[.][gpu][rhi][bind_group]") {
    const aurore::test::LogCapture validation("VulkanValidation");
    const aurore::test::LogCapture rhi_log("RHI");

    // Field order on purpose the reverse of the bind order.
    const std::filesystem::path source = scratch("add") / "add.comp.slang";
    std::ofstream(source) << R"(
struct PassResources {
    StructuredBuffer<uint> source;
    RWStructuredBuffer<uint> destination;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(1, 1, 1)] void main() {
    pass.destination[0] = pass.source[0] * 3 + 1;
}
)";
    const auto add = compile(source, "add");
    const auto downsample = compile(std::filesystem::path(AURORE_SHADERS_DIR) /
                                        "environment_cube_downsample.comp.slang",
                                    "downsample");
    REQUIRE_FALSE(add.bytes.empty());
    REQUIRE_FALSE(downsample.bytes.empty());
    {
        aurore::test::UploadBench bench;
        VulkanPipelineManager pipelines(bench.device(), {});
        VulkanBindGroups groups(bench.device());
        const auto run_job = [&](const auto& record) {
            bench.uploads().submit_and_wait([&](VkCommandBuffer cmd) {
                VulkanCommandList commands(
                    cmd, VK_NULL_HANDLE, VK_NULL_HANDLE, VkExtent2D{}, bench.resources(), pipelines,
                    {.groups = groups, .arena = VulkanBindGroups::kJobArena});
                record(commands);
                commands.memory_barrier(ResourceState::ComputeWrite, ResourceState::TransferSrc);
            });
            groups.recycle(VulkanBindGroups::kJobArena);
        };

        // One group per dispatch, far more than one descriptor pool holds (64), three times over:
        // the pools are recycled between the jobs.
        constexpr std::size_t kStride = 256;
        constexpr std::size_t kGroups = 500;
        const PipelineHandle add_pipeline =
            pipelines.create_compute_pipeline({.compute_shader = add.module_desc()});
        const auto create = [&] {
            return bench.resources().create_buffer({.size = kGroups * kStride,
                                                    .usage = BufferUsage::StorageBuffer |
                                                             BufferUsage::TransferDst |
                                                             BufferUsage::TransferSrc},
                                                   bench.uploads().submission_count());
        };
        for (const std::uint32_t round : {1U, 2U, 3U}) {
            const BufferHandle input = create();
            const BufferHandle output = create();
            Bytes values(kGroups * kStride);
            for (std::uint32_t i = 0; i < kGroups; ++i) {
                const std::uint32_t value = i * round;
                std::memcpy(values.data() + i * kStride, &value, sizeof(value));
            }
            bench.upload(input, 0, values);
            bench.upload(output, 0, Bytes(kGroups * kStride));
            run_job([&](CommandList& cmd) {
                cmd.bind_pipeline(add_pipeline);
                for (std::size_t i = 0; i < kGroups; ++i) {
                    const std::size_t offset = i * kStride;
                    cmd.bind_group(add_pipeline, "pass",
                                   {{"destination", BufferRange{output, offset, 4}},
                                    {"source", BufferRange{input, offset, 4}}});
                    cmd.dispatch(1, 1, 1);
                }
                CHECK_THROWS_AS(
                    cmd.bind_group(add_pipeline, "pass", {{"source", BufferRange{input, 0, 4}}}),
                    std::invalid_argument);
                CHECK_THROWS_AS(cmd.bind_group(add_pipeline, "view", {}), std::invalid_argument);
            });
            const Bytes result = bench.read_buffer(output, kGroups * kStride);
            std::size_t wrong = 0;
            for (std::uint32_t i = 0; i < kGroups; ++i) {
                std::uint32_t value = 0;
                std::memcpy(&value, result.data() + i * kStride, sizeof(value));
                wrong += value == i * round * 3 + 1 ? 0 : 1;
            }
            CHECK(wrong == 0);
            bench.resources().destroy_buffer(input);
            bench.resources().destroy_buffer(output);
        }

        // Single-mip views of one image, read and written in the same job. In level 0 the middle
        // 2x2 texels of every 4x4 block hold four times the face's value and the others nothing:
        // each box average is then the face's value, but level 2 read straight from level 0 is not.
        const SampledImageDesc cube{.width = 8,
                                    .height = 8,
                                    .mip_levels = 3,
                                    .array_layers = kCubeFaceCount,
                                    .cube = true,
                                    .usage = kStorageUsage | ImageUsage::TransferSrc};
        constexpr std::array<std::uint16_t, 6> kFaces{0x3C00, 0x4000, 0x4200,
                                                      0x4400, 0x4500, 0x4600}; // 1 to 6
        constexpr std::uint16_t kTimesFour = 0x0800;                           // exponent + 2
        std::vector<std::uint16_t> texels(sampled_image_data_bytes(cube) / 2);
        for (std::uint32_t texel = 0; texel < 8 * 8 * 6; ++texel) {
            const auto middle = [](std::uint32_t edge) { return edge % 4 == 1 || edge % 4 == 2; };
            const std::uint16_t value =
                middle(texel % 8) && middle(texel / 8 % 8) ? kFaces.at(texel / 64) + kTimesFour : 0;
            texels[texel * 4] = texels[texel * 4 + 1] = texels[texel * 4 + 2] = value;
            texels[texel * 4 + 3] = 0x3C00;
        }
        const ImageHandle image = bench.resources().create_sampled_image(
            cube, texels.data(), texels.size() * 2, bench.uploads());
        REQUIRE(image.valid());
        const PipelineHandle downsample_pipeline = pipelines.create_compute_pipeline(
            {.compute_shader = downsample.module_desc(), .push_constant_size = 16});
        run_job([&](CommandList& cmd) {
            cmd.bind_pipeline(downsample_pipeline);
            cmd.transition_image(image, {0, 1, 0, 6}, ResourceState::ShaderReadOnly,
                                 ResourceState::ComputeShaderReadOnly);
            for (std::uint32_t mip = 1; mip < 3; ++mip) {
                cmd.transition_image(image, {mip, 1, 0, 6}, ResourceState::ShaderReadOnly,
                                     ResourceState::ComputeWrite);
                cmd.bind_group(downsample_pipeline, "pass",
                               {{"source", SampledTextureView{image, mip - 1, 1}},
                                {"destination", StorageTextureView{image, mip}},
                                {"linear_clamp", StaticSampler::LinearClamp}});
                const std::array<std::uint32_t, 4> constants{8U >> mip, 0, 0, 0};
                cmd.push_constants(downsample_pipeline, constants.data(), sizeof(constants));
                cmd.dispatch(1, 1, 6);
                cmd.transition_image(image, {mip, 1, 0, 6}, ResourceState::ComputeWrite,
                                     ResourceState::ComputeShaderReadOnly);
            }
            cmd.transition_image(image, {0, 3, 0, 6}, ResourceState::ComputeShaderReadOnly,
                                 ResourceState::ShaderReadOnly);
        });
        const Bytes levels = bench.read_image(image, kSampledImageTexelBytes);
        REQUIRE(levels.size() == texels.size() * 2);
        const std::size_t level0_bytes = std::size_t{8} * 8 * 6 * kSampledImageTexelBytes;
        CHECK(std::memcmp(levels.data(), texels.data(), level0_bytes) == 0);
        std::size_t wrong = 0;
        std::size_t at = level0_bytes; // mip-major then face-major
        for (std::uint32_t mip = 1; mip < 3; ++mip) {
            for (const std::uint16_t face : kFaces) {
                const std::array<std::uint16_t, 4> expected{face, face, face, 0x3C00};
                for (std::uint32_t texel = 0; texel < (64U >> (2 * mip)); ++texel) {
                    wrong += std::memcmp(levels.data() + at, expected.data(), 8) == 0 ? 0 : 1;
                    at += kSampledImageTexelBytes;
                }
            }
        }
        CHECK(at == levels.size());
        CHECK(wrong == 0);
        bench.resources().destroy_image(image);
    }
    aurore::test::check_clean(validation, rhi_log);
}
