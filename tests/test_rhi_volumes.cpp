// 0035:T001 (ADR-0033 section 2): 3D sampled images, checked on the pure validation, the barrier
// translation and the stricter fake. Bind groups are in test_bind_group.cpp.
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>
#include <aurore/rhi/types.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include "../engine/rhi/vulkan/src/vulkan_barriers.hpp"
#include "counting_device.hpp"

using namespace aurore::rhi;

namespace {

std::string_view text(const char* error) {
    return error != nullptr ? std::string_view{error} : std::string_view{};
}

constexpr ImageUsage kStorageUsage = ImageUsage::Sampled | ImageUsage::Storage;

SampledImageDesc volume_desc(std::uint32_t edge, std::uint32_t depth) {
    SampledImageDesc desc{};
    desc.width = edge;
    desc.height = edge;
    desc.depth = depth;
    desc.usage = kStorageUsage;
    return desc;
}

std::string_view image_error(const SampledImageDesc& desc, std::size_t data_bytes = 0) {
    return text(sampled_image_desc_error(desc, data_bytes));
}

} // namespace

TEST_CASE("A 3D sampled image is one layer, one level and at most kMaxVolumeExtent per edge",
          "[rhi][volume]") {
    CHECK(image_error(volume_desc(32, 32)).empty());
    CHECK(image_error(volume_desc(kMaxVolumeExtent, kMaxVolumeExtent)).empty());
    // A depth of 1 is the plain 2D image and keeps its own (much larger) extent limit.
    SampledImageDesc flat = volume_desc(1024, 1);
    CHECK(image_error(flat).empty());

    CHECK(image_error(volume_desc(32, 0)) == "depth must not be zero");
    CHECK(image_error(volume_desc(32, kMaxVolumeExtent + 1)) ==
          "a 3D image extent exceeds kMaxVolumeExtent");
    CHECK(image_error(volume_desc(kMaxVolumeExtent + 1, 2)) ==
          "a 3D image extent exceeds kMaxVolumeExtent");
    SampledImageDesc layered = volume_desc(8, 8);
    layered.array_layers = 2;
    CHECK(image_error(layered) == "a 3D image needs exactly 1 array layer");
    SampledImageDesc cube = volume_desc(8, 8);
    cube.array_layers = kCubeFaceCount;
    CHECK(image_error(cube) == "a 3D image needs exactly 1 array layer");
    cube.array_layers = 1;
    cube.cube = true;
    // A cube needs six layers and a 3D image one, so a 3D cube is always refused.
    CHECK(!image_error(cube).empty());
    SampledImageDesc mipped = volume_desc(8, 8);
    mipped.mip_levels = 2;
    CHECK(image_error(mipped) == "a 3D image needs exactly 1 mip level");
}

TEST_CASE("kMaxVolumeExtent admits a view-sized froxel volume of any render target",
          "[rhi][volume]") {
    // 0036:T002c (KI-0021): 8-pixel tiles of the largest 2D target fit, with 128 slices.
    STATIC_REQUIRE(kMaxVolumeExtent == 2048);
    STATIC_REQUIRE(kMaxTextureExtent / 8 <= kMaxVolumeExtent);
    SampledImageDesc uhd = volume_desc(480, 128); // a 3840 x 2160 view
    uhd.height = 270;
    CHECK(image_error(uhd).empty());
    SampledImageDesc wide = volume_desc(321, 128); // a 2568 px view, refused at the old 256
    wide.height = 180;
    CHECK(image_error(wide).empty());
    SampledImageDesc largest = volume_desc(kMaxTextureExtent / 8, 128);
    CHECK(image_error(largest).empty());
}

TEST_CASE("3D image data counts every depth slice", "[rhi][volume]") {
    SampledImageDesc desc = volume_desc(4, 8);
    desc.height = 2;
    CHECK(sampled_image_data_bytes(desc) == std::size_t{4} * 2 * 8 * kSampledImageTexelBytes);
    CHECK(image_error(desc, sampled_image_data_bytes(desc)).empty());
    CHECK(!image_error(desc, std::size_t{4} * 2 * kSampledImageTexelBytes).empty());
    // A 2D image is unchanged by the depth factor.
    SampledImageDesc flat{};
    flat.width = 4;
    flat.height = 2;
    CHECK(sampled_image_data_bytes(flat) == std::size_t{4} * 2 * kSampledImageTexelBytes);
}

TEST_CASE("CPU uploads check the whole byte range before writing", "[rhi][buffer]") {
    aurore::test::CountingDevice device;
    const auto buffer = device.create_buffer(
        {.size = 4, .usage = BufferUsage::VertexBuffer, .memory = MemoryUsage::CpuToGpu});
    const std::uint8_t byte = 42;
    device.upload_buffer_data(buffer, 3, &byte, 1);
    device.upload_buffer_data(buffer, 4, nullptr, 0);
    CHECK(device.bytes(buffer).at(3) == byte);
    const auto before = device.bytes(buffer);
    CHECK_THROWS_AS(device.upload_buffer_data(buffer, 4, &byte, 1), std::out_of_range);
    CHECK_THROWS_AS(device.upload_buffer_data(buffer, 1, &byte, static_cast<std::size_t>(-1)),
                    std::out_of_range);
    CHECK_THROWS_AS(device.upload_buffer_data(buffer, static_cast<std::size_t>(-1), &byte, 1),
                    std::out_of_range);
    CHECK_THROWS_AS(device.upload_buffer_data(buffer, 0, nullptr, 1), std::invalid_argument);
    CHECK(device.bytes(buffer) == before);
    CHECK(device.uploads() == 1);
    device.destroy_buffer(buffer);
}

TEST_CASE("Compute writes are released to fragment and compute readers", "[rhi][volume]") {
    // A frame's compute pass writes an image and a fragment pass samples it.
    const VkImageMemoryBarrier2 to_fragment = make_image_barrier(
        VK_NULL_HANDLE, ResourceState::ComputeWrite, ResourceState::ShaderReadOnly);
    CHECK(to_fragment.srcStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(to_fragment.srcAccessMask == VK_ACCESS_2_SHADER_WRITE_BIT);
    CHECK(to_fragment.dstStageMask == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    CHECK(to_fragment.dstAccessMask == VK_ACCESS_2_SHADER_READ_BIT);
    CHECK(to_fragment.oldLayout == VK_IMAGE_LAYOUT_GENERAL);
    CHECK(to_fragment.newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    // ... or a later compute dispatch samples it.
    const VkImageMemoryBarrier2 to_compute = make_image_barrier(
        VK_NULL_HANDLE, ResourceState::ComputeWrite, ResourceState::ComputeShaderReadOnly);
    CHECK(to_compute.dstStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(to_compute.dstAccessMask == VK_ACCESS_2_SHADER_READ_BIT);
    CHECK(to_compute.newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    // The next frame rewrites it after the previous frame's fragment reads (write after read).
    const VkImageMemoryBarrier2 rewrite = make_image_barrier(
        VK_NULL_HANDLE, ResourceState::ShaderReadOnly, ResourceState::ComputeWrite);
    CHECK(rewrite.srcStageMask == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    CHECK(rewrite.dstStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(rewrite.dstAccessMask == VK_ACCESS_2_SHADER_WRITE_BIT);
    CHECK(rewrite.newLayout == VK_IMAGE_LAYOUT_GENERAL);
    const VkImageMemoryBarrier2 first =
        make_image_barrier(VK_NULL_HANDLE, ResourceState::Undefined, ResourceState::ComputeWrite);
    CHECK(first.oldLayout == VK_IMAGE_LAYOUT_UNDEFINED);
    CHECK(first.dstStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);

    // A 3D image's whole subresource range is mip 0, layer 0.
    CHECK(text(image_subresource_range_error({0, 1, 0, 1}, 1, 1)).empty());
    CHECK(!text(image_subresource_range_error({0, 1, 0, 2}, 1, 1)).empty());
}

TEST_CASE("A job orders its buffer rewrite after earlier frames' reads", "[rhi][environment]") {
    // The sky's diffuse coefficients (0035:T002b): the fragment shaders and the fog injection of
    // earlier frames finish reading the buffer before the job's compute shader writes it.
    for (const auto& [before, stage] :
         {std::pair{ResourceState::ShaderReadOnly, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT},
          std::pair{ResourceState::ComputeShaderReadOnly,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT}}) {
        const VkMemoryBarrier2 barrier = make_memory_barrier(before, ResourceState::ComputeWrite);
        CHECK(barrier.srcStageMask == stage);
        CHECK(barrier.dstStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        CHECK(barrier.dstAccessMask == VK_ACCESS_2_SHADER_WRITE_BIT);
    }
}
