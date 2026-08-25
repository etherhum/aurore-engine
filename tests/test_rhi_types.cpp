#include <catch2/catch_test_macros.hpp>

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/pipeline.hpp>
#include <aurore/rhi/sync.hpp>
#include <aurore/rhi/types.hpp>

#include "../engine/rhi/vulkan/src/vulkan_barriers.hpp"

using namespace aurore::rhi;

TEST_CASE("RHI Handles semantics", "[rhi]") {
    BufferHandle default_handle{};
    CHECK_FALSE(default_handle.valid());
    CHECK(default_handle.id == 0);

    BufferHandle valid_handle{.id = 42};
    CHECK(valid_handle.valid());
    CHECK(valid_handle.id == 42);

    BufferHandle same_handle{.id = 42};
    CHECK(valid_handle == same_handle);

    BufferHandle diff_handle{.id = 43};
    CHECK_FALSE(valid_handle == diff_handle);

    ImageHandle img_handle{.id = 10};
    CHECK(img_handle.valid());

    PipelineHandle pipe_handle{.id = 99};
    CHECK(pipe_handle.valid());
}

TEST_CASE("RHI Usage flag bitwise operations", "[rhi]") {
    const BufferUsage usage = BufferUsage::VertexBuffer | BufferUsage::TransferDst;
    CHECK(has_flag(usage, BufferUsage::VertexBuffer));
    CHECK(has_flag(usage, BufferUsage::TransferDst));
    CHECK_FALSE(has_flag(usage, BufferUsage::IndexBuffer));
    CHECK_FALSE(has_flag(usage, BufferUsage::UniformBuffer));

    const ImageUsage img_usage = ImageUsage::ColorAttachment | ImageUsage::TransferDst;
    CHECK(has_flag(img_usage, ImageUsage::ColorAttachment));
    CHECK(has_flag(img_usage, ImageUsage::TransferDst));
    CHECK_FALSE(has_flag(img_usage, ImageUsage::Sampled));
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
        CHECK(t.access == VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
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
    CHECK(img_barrier.dstAccessMask == VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

    VkBuffer dummy_buffer = reinterpret_cast<VkBuffer>(0x5678);
    const auto buf_barrier = make_buffer_barrier(dummy_buffer, ResourceState::TransferDst,
                                                 ResourceState::VertexBufferRead, 0, 1024);

    CHECK(buf_barrier.sType == VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2);
    CHECK(buf_barrier.buffer == dummy_buffer);
    CHECK(buf_barrier.offset == 0);
    CHECK(buf_barrier.size == 1024);
    CHECK(buf_barrier.srcStageMask == VK_PIPELINE_STAGE_2_TRANSFER_BIT);
    CHECK(buf_barrier.dstStageMask == VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT);
}
