#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/pipeline.hpp>
#include <aurore/rhi/sync.hpp>
#include <aurore/rhi/types.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "../engine/rhi/vulkan/src/vulkan_barriers.hpp"
#include "../engine/rhi/vulkan/src/vulkan_vertex_input.hpp"

using namespace aurore::rhi;

TEST_CASE("a lost device is a typed error, any other Vulkan failure a runtime error", "[rhi]") {
    const auto check = [](VkResult result) { VK_CHECK(result); };
    CHECK_NOTHROW(check(VK_SUCCESS));
    CHECK_THROWS_AS(check(VK_ERROR_DEVICE_LOST), DeviceLostError);
    try {
        check(VK_ERROR_OUT_OF_HOST_MEMORY);
        FAIL("no exception");
    } catch (const DeviceLostError&) {
        FAIL("out of memory is not a lost device");
    } catch (const std::runtime_error& error) {
        CHECK(std::string(error.what()).starts_with("Vulkan call failed"));
    }
}

TEST_CASE("RHI ResourceState barrier translation", "[rhi]") {
    SECTION("Undefined state") {
        const auto t = translate_state(ResourceState::Undefined);
        CHECK(t.stage == VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT);
        CHECK(t.access == 0);
        CHECK(t.layout == VK_IMAGE_LAYOUT_UNDEFINED);
    }

    SECTION("TransferDst state") {
        const auto t = translate_state(ResourceState::TransferDst);
        CHECK(t.stage == VK_PIPELINE_STAGE_2_TRANSFER_BIT);
        CHECK(t.access == VK_ACCESS_2_TRANSFER_WRITE_BIT);
        CHECK(t.layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    }

    SECTION("ColorAttachmentWrite state") {
        const auto t = translate_state(ResourceState::ColorAttachmentWrite);
        CHECK(t.stage == VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
        CHECK(t.access ==
              (VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT));
        CHECK(t.layout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    }

    SECTION("PresentSrc state") {
        const auto t = translate_state(ResourceState::PresentSrc);
        CHECK(t.stage == VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT);
        CHECK(t.access == 0);
        CHECK(t.layout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    }

    SECTION("VertexBufferRead state") {
        const auto t = translate_state(ResourceState::VertexBufferRead);
        CHECK(t.stage == VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT);
        CHECK(t.access == VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT);
    }

    SECTION("ShaderReadOnly state") {
        const auto t = translate_state(ResourceState::ShaderReadOnly);
        CHECK(t.stage == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
        CHECK(t.access == VK_ACCESS_2_SHADER_READ_BIT);
        CHECK(t.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    SECTION("ComputeWrite state") {
        const auto t = translate_state(ResourceState::ComputeWrite);
        CHECK(t.stage == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        CHECK(t.access == VK_ACCESS_2_SHADER_WRITE_BIT);
    }

    SECTION("ComputeReadWrite state") {
        const auto t = translate_state(ResourceState::ComputeReadWrite);
        CHECK(t.stage == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        CHECK(t.access == (VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT));
        CHECK(t.layout == VK_IMAGE_LAYOUT_GENERAL);
    }

    SECTION("IndexBufferRead state") {
        const auto t = translate_state(ResourceState::IndexBufferRead);
        CHECK(t.stage == VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT);
        CHECK(t.access == VK_ACCESS_2_INDEX_READ_BIT);
    }
}

TEST_CASE("RHI Barrier helper creation", "[rhi]") {
    VkImage dummy_image = reinterpret_cast<VkImage>(0x1234);
    const auto img_barrier = make_image_barrier(dummy_image, ResourceState::Undefined,
                                                ResourceState::ColorAttachmentWrite);

    CHECK(img_barrier.sType == VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2);
    CHECK(img_barrier.image == dummy_image);
    CHECK(img_barrier.oldLayout == VK_IMAGE_LAYOUT_UNDEFINED);
    CHECK(img_barrier.newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    CHECK(img_barrier.srcStageMask == VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    CHECK(img_barrier.dstStageMask == VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    CHECK(img_barrier.dstAccessMask ==
          (VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT));

    VkBuffer dummy_buffer = reinterpret_cast<VkBuffer>(0x5678);
    const auto buf_barrier = make_buffer_barrier(dummy_buffer, ResourceState::TransferDst,
                                                 ResourceState::VertexBufferRead, 0, 1024);

    CHECK(buf_barrier.sType == VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2);
    CHECK(buf_barrier.buffer == dummy_buffer);
    CHECK(buf_barrier.offset == 0);
    CHECK(buf_barrier.size == 1024);
    CHECK(buf_barrier.srcStageMask == VK_PIPELINE_STAGE_2_TRANSFER_BIT);
    CHECK(buf_barrier.dstStageMask == VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT);

    const auto mem_barrier =
        make_memory_barrier(ResourceState::ComputeWrite, ResourceState::ShaderReadOnly);
    CHECK(mem_barrier.sType == VK_STRUCTURE_TYPE_MEMORY_BARRIER_2);
    CHECK(mem_barrier.srcStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(mem_barrier.srcAccessMask == VK_ACCESS_2_SHADER_WRITE_BIT);
    CHECK(mem_barrier.dstStageMask == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    CHECK(mem_barrier.dstAccessMask == VK_ACCESS_2_SHADER_READ_BIT);
}

TEST_CASE("RHI vertex input rate translation", "[rhi][instancing]") {
    CHECK(translate_input_rate(VertexInputRate::Vertex) == VK_VERTEX_INPUT_RATE_VERTEX);
    CHECK(translate_input_rate(VertexInputRate::Instance) == VK_VERTEX_INPUT_RATE_INSTANCE);

    // Existing bindings (no input_rate written) must keep per-vertex stepping.
    const VertexInputBinding legacy{.binding = 0, .stride = 12};
    CHECK(translate_input_rate(legacy.input_rate) == VK_VERTEX_INPUT_RATE_VERTEX);

    CHECK_THROWS_AS(translate_input_rate(static_cast<VertexInputRate>(2)), std::invalid_argument);
}

TEST_CASE("RHI bind_vertex_buffers argument validation", "[rhi][instancing]") {
    SECTION("accepts one buffer at binding 0 and the 3-stream editor layout") {
        CHECK_NOTHROW(validate_vertex_buffer_binding(0, 1, 1));
        CHECK_NOTHROW(validate_vertex_buffer_binding(0, 3, 3));
        CHECK_NOTHROW(validate_vertex_buffer_binding(2, 1, 1));
    }

    SECTION("accepts a range that ends exactly at the limit") {
        CHECK_NOTHROW(validate_vertex_buffer_binding(kMaxVertexBindings - 3, 3, 3));
        CHECK_NOTHROW(validate_vertex_buffer_binding(0, kMaxVertexBindings, kMaxVertexBindings));
    }

    SECTION("rejects an empty buffer list") {
        CHECK_THROWS_AS(validate_vertex_buffer_binding(0, 0, 0), std::invalid_argument);
    }

    SECTION("rejects an offsets list of a different size") {
        CHECK_THROWS_AS(validate_vertex_buffer_binding(0, 2, 1), std::invalid_argument);
        CHECK_THROWS_AS(validate_vertex_buffer_binding(0, 1, 2), std::invalid_argument);
        CHECK_THROWS_AS(validate_vertex_buffer_binding(0, 1, 0), std::invalid_argument);
    }

    SECTION("rejects a binding range past the limit without wrapping") {
        CHECK_THROWS_AS(validate_vertex_buffer_binding(kMaxVertexBindings - 2, 3, 3),
                        std::invalid_argument);
        CHECK_THROWS_AS(validate_vertex_buffer_binding(kMaxVertexBindings, 1, 1),
                        std::invalid_argument);
        CHECK_THROWS_AS(validate_vertex_buffer_binding(0xFFFFFFFFU, 1, 1), std::invalid_argument);
        CHECK_THROWS_AS(
            validate_vertex_buffer_binding(0, kMaxVertexBindings + 1, kMaxVertexBindings + 1),
            std::invalid_argument);
    }
}

TEST_CASE("RHI draw_indexed instance range validation", "[rhi][instancing]") {
    constexpr std::uint32_t kMax = 0xFFFFFFFFU;

    SECTION("accepts the legacy single instance and typical per-draw instances") {
        CHECK_NOTHROW(validate_instance_range(1, 0));
        CHECK_NOTHROW(validate_instance_range(1, 41));
        CHECK_NOTHROW(validate_instance_range(64, 1000));
    }

    SECTION("accepts a range ending exactly at the 32-bit boundary and a zero count") {
        CHECK_NOTHROW(validate_instance_range(1, kMax - 1));
        CHECK_NOTHROW(validate_instance_range(kMax, 0));
        CHECK_NOTHROW(validate_instance_range(0, kMax));
    }

    SECTION("rejects a range that overflows 32 bits") {
        CHECK_THROWS_AS(validate_instance_range(1, kMax), std::invalid_argument);
        CHECK_THROWS_AS(validate_instance_range(2, kMax - 1), std::invalid_argument);
        CHECK_THROWS_AS(validate_instance_range(kMax, 1), std::invalid_argument);
    }
}

TEST_CASE("RHI image barrier addresses the requested mip range", "[rhi][textures]") {
    const auto whole =
        make_image_barrier(VkImage{}, ResourceState::Undefined, ResourceState::TransferDst);
    CHECK(whole.subresourceRange.baseMipLevel == 0);
    CHECK(whole.subresourceRange.levelCount == 1);

    const auto chain =
        make_image_barrier(VkImage{}, ResourceState::Undefined, ResourceState::TransferDst,
                           VK_IMAGE_ASPECT_COLOR_BIT, 0, 11);
    CHECK(chain.subresourceRange.levelCount == 11);

    const auto level =
        make_image_barrier(VkImage{}, ResourceState::TransferDst, ResourceState::TransferSrc,
                           VK_IMAGE_ASPECT_COLOR_BIT, 4, 1);
    CHECK(level.subresourceRange.baseMipLevel == 4);
    CHECK(level.subresourceRange.levelCount == 1);
    CHECK(level.oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    CHECK(level.newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
}

TEST_CASE("The compute sampled state differs from the fragment one only by its stage",
          "[rhi][compute_job]") {
    const StateTranslation fragment = translate_state(ResourceState::ShaderReadOnly);
    const StateTranslation compute = translate_state(ResourceState::ComputeShaderReadOnly);
    CHECK(compute.layout == fragment.layout);
    CHECK(compute.access == fragment.access);
    CHECK(compute.stage == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(fragment.stage == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
}

TEST_CASE("A range barrier names exactly the requested subresources", "[rhi][compute_job]") {
    // Level 2 just written by a dispatch becomes the next dispatch's sampled input.
    const VkImageMemoryBarrier2 barrier = make_image_barrier(
        VK_NULL_HANDLE, ResourceState::ComputeWrite, ResourceState::ComputeShaderReadOnly,
        VK_IMAGE_ASPECT_COLOR_BIT, 2, 1, 1, 4);
    CHECK(barrier.subresourceRange.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT);
    CHECK(barrier.subresourceRange.baseMipLevel == 2);
    CHECK(barrier.subresourceRange.levelCount == 1);
    CHECK(barrier.subresourceRange.baseArrayLayer == 1);
    CHECK(barrier.subresourceRange.layerCount == 4);
    CHECK(barrier.oldLayout == VK_IMAGE_LAYOUT_GENERAL);
    CHECK(barrier.newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    // The write must be visible to the next dispatch's read.
    CHECK(barrier.srcStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(barrier.srcAccessMask == VK_ACCESS_2_SHADER_WRITE_BIT);
    CHECK(barrier.dstStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(barrier.dstAccessMask == VK_ACCESS_2_SHADER_READ_BIT);

    // A fresh level written for the first time starts from an undefined layout.
    const VkImageMemoryBarrier2 first_write =
        make_image_barrier(VK_NULL_HANDLE, ResourceState::Undefined, ResourceState::ComputeWrite,
                           VK_IMAGE_ASPECT_COLOR_BIT, 0, 6, 0, 6);
    CHECK(first_write.oldLayout == VK_IMAGE_LAYOUT_UNDEFINED);
    CHECK(first_write.newLayout == VK_IMAGE_LAYOUT_GENERAL);
    CHECK(first_write.subresourceRange.levelCount == 6);
    CHECK(first_write.subresourceRange.layerCount == 6);

    // Handing the finished image to the fragment shader (the resting state of a built image).
    const VkImageMemoryBarrier2 release =
        make_image_barrier(VK_NULL_HANDLE, ResourceState::ComputeWrite,
                           ResourceState::ShaderReadOnly, VK_IMAGE_ASPECT_COLOR_BIT, 0, 6, 0, 6);
    CHECK(release.dstStageMask == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    CHECK(release.newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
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
