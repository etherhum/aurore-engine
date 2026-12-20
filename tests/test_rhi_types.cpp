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
#include <vector>

#include "../engine/rhi/vulkan/src/vulkan_barriers.hpp"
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

TEST_CASE("a pipeline's push-constant size is a multiple of 4 within the device limit", "[rhi]") {
    CHECK(push_constant_size_error(0, 128) == nullptr);
    CHECK(push_constant_size_error(72, 128) == nullptr);
    CHECK(push_constant_size_error(128, 128) == nullptr);
    CHECK(push_constant_size_error(132, 256) == nullptr);
    CHECK(push_constant_size_error(132, 128) != nullptr);
    CHECK(push_constant_size_error(70, 128) != nullptr);
}

TEST_CASE("a pipeline refuses shader code of another format or stage", "[rhi]") {
    const std::vector<std::uint8_t> bytes(8);
    const auto shader = [&](ShaderFormat format, std::size_t size) {
        return ShaderModuleDesc{
            .stage = ShaderStage::Vertex,
            .code = {.format = format, .bytes = std::span(bytes).first(size), .entry = "main"}};
    };
    const auto refused = [](const ShaderModuleDesc& desc, ShaderStage stage, ShaderFormat format) {
        return shader_module_error(desc, stage, format) != nullptr;
    };
    const ShaderModuleDesc spirv = shader(ShaderFormat::Spirv, 8);
    CHECK_FALSE(refused(spirv, ShaderStage::Vertex, ShaderFormat::Spirv));
    CHECK(refused(spirv, ShaderStage::Fragment, ShaderFormat::Spirv));
    CHECK(refused(spirv, ShaderStage::Vertex, ShaderFormat::MetalSource));
    CHECK(refused(shader(ShaderFormat::Spirv, 7), ShaderStage::Vertex, ShaderFormat::Spirv));
    CHECK(refused(shader(ShaderFormat::Spirv, 0), ShaderStage::Vertex, ShaderFormat::Spirv));
    CHECK_FALSE(refused(shader(ShaderFormat::MetalSource, 7), ShaderStage::Vertex,
                        ShaderFormat::MetalSource));
}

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
