#include <aurore/materials/material_params.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/pipeline.hpp>
#include <aurore/rhi/sync.hpp>
#include <aurore/rhi/types.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "../engine/rhi/vulkan/src/vulkan_barriers.hpp"
#include "../engine/rhi/vulkan/src/vulkan_descriptors.hpp"
#include "../engine/rhi/vulkan/src/vulkan_vertex_input.hpp"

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

    const auto mem_barrier =
        make_memory_barrier(ResourceState::ComputeWrite, ResourceState::ShaderReadOnly);
    CHECK(mem_barrier.sType == VK_STRUCTURE_TYPE_MEMORY_BARRIER_2);
    CHECK(mem_barrier.srcStageMask == VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    CHECK(mem_barrier.srcAccessMask == VK_ACCESS_2_SHADER_WRITE_BIT);
    CHECK(mem_barrier.dstStageMask == VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    CHECK(mem_barrier.dstAccessMask == VK_ACCESS_2_SHADER_READ_BIT);
}

TEST_CASE("RHI Texture (bindless handle) semantics", "[rhi]") {
    Texture invalid{};
    CHECK_FALSE(invalid.valid());
    CHECK(invalid.bindless_index == kInvalidBindlessIndex);

    Texture valid{.image = ImageHandle{.id = 7}, .bindless_index = 0};
    CHECK(valid.valid());

    Texture no_index{.image = ImageHandle{.id = 7}};
    CHECK_FALSE(no_index.valid());

    Texture no_image{.image = ImageHandle{}, .bindless_index = 3};
    CHECK_FALSE(no_image.valid());
}

TEST_CASE("RHI BindlessSlotAllocator allocation/free logic", "[rhi]") {
    BindlessSlotAllocator allocator;

    SECTION("Sequential allocation increments") {
        CHECK(allocator.allocate() == 0);
        CHECK(allocator.allocate() == 1);
        CHECK(allocator.allocate() == 2);
        CHECK(allocator.allocated_count() == 3);
    }

    SECTION("Freed slots are reused (LIFO) before growing the counter") {
        const std::uint32_t a = allocator.allocate();
        const std::uint32_t b = allocator.allocate();
        allocator.free(a);
        const std::uint32_t c = allocator.allocate();
        CHECK(c == a);
        CHECK(allocator.allocate() != b);
        CHECK(allocator.allocated_count() == 3);
    }

    SECTION("Freeing all allocated slots returns count to zero") {
        const std::uint32_t a = allocator.allocate();
        const std::uint32_t b = allocator.allocate();
        allocator.free(a);
        allocator.free(b);
        CHECK(allocator.allocated_count() == 0);
    }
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

TEST_CASE("RHI BindlessSlotAllocator is bounded by its capacity", "[rhi][textures]") {
    BindlessSlotAllocator allocator{3};

    SECTION("hands out exactly `capacity` slots, then reports exhaustion") {
        CHECK(allocator.allocate() == 0);
        CHECK(allocator.allocate() == 1);
        CHECK(allocator.allocate() == 2);
        CHECK(allocator.allocate() == kInvalidBindlessIndex);
        CHECK(allocator.allocate() == kInvalidBindlessIndex);
        CHECK(allocator.allocated_count() == 3);
    }

    SECTION("a freed slot is reused while the cap still holds") {
        (void)allocator.allocate();
        const std::uint32_t b = allocator.allocate();
        (void)allocator.allocate();
        CHECK(allocator.allocate() == kInvalidBindlessIndex);
        allocator.free(b);
        CHECK(allocator.allocate() == b);
        CHECK(allocator.allocate() == kInvalidBindlessIndex);
        CHECK(allocator.allocated_count() == 3);
    }

    SECTION("the free count is the capacity minus the slots in use") {
        CHECK(allocator.free_count() == 3);
        const std::uint32_t a = allocator.allocate();
        (void)allocator.allocate();
        CHECK(allocator.free_count() == 1);
        allocator.free(a);
        CHECK(allocator.free_count() == 2);
        (void)allocator.allocate();
        (void)allocator.allocate();
        CHECK(allocator.free_count() == 0);
        CHECK(allocator.allocate() == kInvalidBindlessIndex);
        CHECK(allocator.free_count() == 0);
    }

    SECTION("the device caps are the documented ones") {
        BindlessSlotAllocator textures{VulkanBindlessDescriptors::kMaxTextures};
        for (std::uint32_t i = 0; i < VulkanBindlessDescriptors::kMaxTextures; ++i) {
            REQUIRE(textures.allocate() == i);
        }
        CHECK(textures.allocate() == kInvalidBindlessIndex);
    }
}

TEST_CASE("RHI texture mip level count", "[rhi][textures]") {
    using D = TextureDesc;
    CHECK(texture_mip_levels(D{.width = 1, .height = 1, .generate_mips = true}) == 1);
    CHECK(texture_mip_levels(D{.width = 2, .height = 1, .generate_mips = true}) == 2);
    CHECK(texture_mip_levels(D{.width = 256, .height = 256, .generate_mips = true}) == 9);
    CHECK(texture_mip_levels(D{.width = 1024, .height = 1024, .generate_mips = true}) == 11);
    // floor(log2(max(w, h))) + 1: the larger side decides, and non powers of two round down.
    CHECK(texture_mip_levels(D{.width = 300, .height = 17, .generate_mips = true}) == 9);
    CHECK(texture_mip_levels(D{.width = 5, .height = 700, .generate_mips = true}) == 10);
    CHECK(texture_mip_levels(D{.width = 8192, .height = 8192, .generate_mips = true}) == 14);
    // Without generate_mips there is exactly one level whatever the extent.
    CHECK(texture_mip_levels(D{.width = 1024, .height = 1024, .generate_mips = false}) == 1);
}

TEST_CASE("RHI texture descriptor validation", "[rhi][textures]") {
    const TextureDesc ok{.width = 4, .height = 2, .format = Format::R8G8B8A8_UNORM};
    CHECK(texture_desc_error(ok, 4 * 2 * 4) == nullptr);
    CHECK(texture_desc_error(TextureDesc{.width = 4, .height = 2, .format = Format::R8G8B8A8_SRGB},
                             32) == nullptr);

    SECTION("only the two RGBA8 colour-space roles are accepted") {
        for (const Format format :
             {Format::Undefined, Format::B8G8R8A8_SRGB, Format::B8G8R8A8_UNORM,
              Format::R32G32B32A32_SFLOAT, Format::D32_SFLOAT}) {
            CHECK(texture_desc_error(TextureDesc{.width = 4, .height = 2, .format = format}, 32) !=
                  nullptr);
        }
    }
    SECTION("a zero extent is rejected") {
        CHECK(texture_desc_error(TextureDesc{.width = 0, .height = 2}, 0) != nullptr);
        CHECK(texture_desc_error(TextureDesc{.width = 2, .height = 0}, 0) != nullptr);
    }
    SECTION("the extent cap is inclusive") {
        const std::size_t row = static_cast<std::size_t>(kMaxTextureExtent) * 4;
        CHECK(texture_desc_error(TextureDesc{.width = kMaxTextureExtent, .height = 1}, row) ==
              nullptr);
        CHECK(texture_desc_error(TextureDesc{.width = kMaxTextureExtent + 1, .height = 1},
                                 row + 4) != nullptr);
        CHECK(texture_desc_error(TextureDesc{.width = 1, .height = kMaxTextureExtent + 1},
                                 row + 4) != nullptr);
    }
    SECTION("the pixel span must be exactly width * height * 4 bytes") {
        CHECK(texture_desc_error(ok, 31) != nullptr);
        CHECK(texture_desc_error(ok, 33) != nullptr);
        CHECK(texture_desc_error(ok, 0) != nullptr);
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

namespace {

// A 4-byte "record" filled with one value, so a torn or misplaced copy is visible.
std::array<std::byte, 4> record_of(unsigned value) {
    return {static_cast<std::byte>(value), static_cast<std::byte>(value),
            static_cast<std::byte>(value), static_cast<std::byte>(value)};
}

} // namespace

TEST_CASE("RHI material stride is the MaterialParams size", "[rhi][materials]") {
    CHECK(VulkanBindlessDescriptors::kMaterialParamsStride ==
          sizeof(aurore::materials::MaterialParams));
    // 256 records of 64 B: the 16 KiB buffer of ADR-0021 section 4.
    CHECK(VulkanBindlessDescriptors::kMaxMaterials *
              VulkanBindlessDescriptors::kMaterialParamsStride ==
          16U * 1024U);
}

TEST_CASE("PendingMaterialUpdates applies the latest record of a slot at the next drain",
          "[rhi][materials]") {
    PendingMaterialUpdates queue(8, 4);
    CHECK(queue.empty());

    auto record = record_of(1);
    queue.queue(3, record.data());
    record = record_of(2); // the caller reuses its memory: the queue kept its own copy
    queue.queue(5, record.data());
    const auto newer = record_of(9);
    queue.queue(3, newer.data()); // the latest write to a slot wins
    CHECK_FALSE(queue.empty());

    std::array<std::byte, 8 * 4> block{};
    block.fill(std::byte{0x77});
    std::vector<PendingMaterialUpdates::Range> ranges;
    queue.drain_into(block.data(), ranges);

    CHECK(queue.empty());
    for (std::size_t slot = 0; slot < 8; ++slot) {
        const std::byte expected = slot == 3   ? std::byte{9}
                                   : slot == 5 ? std::byte{2}
                                               : std::byte{0x77}; // an unqueued slot is untouched
        for (std::size_t i = 0; i < 4; ++i) {
            CHECK(block[slot * 4 + i] == expected);
        }
    }
    REQUIRE(ranges.size() == 2);
    CHECK(ranges[0].first_slot == 3);
    CHECK(ranges[0].slot_count == 1);
    CHECK(ranges[1].first_slot == 5);
    CHECK(ranges[1].slot_count == 1);

    // A second drain has nothing to copy: a record is applied once.
    queue.drain_into(block.data(), ranges);
    CHECK(ranges.empty());
}

TEST_CASE("PendingMaterialUpdates merges consecutive slots into one range", "[rhi][materials]") {
    PendingMaterialUpdates queue(8, 4);
    const auto record = record_of(1);
    for (const std::uint32_t slot : {6U, 2U, 4U, 3U, 7U}) { // queued out of order
        queue.queue(slot, record.data());
    }
    std::array<std::byte, 8 * 4> block{};
    std::vector<PendingMaterialUpdates::Range> ranges;
    queue.drain_into(block.data(), ranges);

    REQUIRE(ranges.size() == 2);
    CHECK(ranges[0].first_slot == 2);
    CHECK(ranges[0].slot_count == 3); // 2, 3, 4
    CHECK(ranges[1].first_slot == 6);
    CHECK(ranges[1].slot_count == 2); // 6, 7
}

TEST_CASE("PendingMaterialUpdates drops the record of a destroyed material", "[rhi][materials]") {
    // destroy_material discards the queued record: a copy recorded after the destroy call would
    // land on the slot's next owner once the deferred deletion frees the slot.
    PendingMaterialUpdates queue(4, 4);
    const auto stale = record_of(5);
    queue.queue(1, stale.data());
    queue.discard(1);
    CHECK(queue.empty());
    queue.discard(1); // discarding an unqueued slot is a no-op

    std::array<std::byte, 4 * 4> block{};
    std::vector<PendingMaterialUpdates::Range> ranges;
    queue.drain_into(block.data(), ranges);
    CHECK(ranges.empty());

    // The slot can be queued again afterwards.
    const auto fresh = record_of(6);
    queue.queue(1, fresh.data());
    queue.drain_into(block.data(), ranges);
    CHECK(block[4] == std::byte{6});
    CHECK(ranges.size() == 1);
}
