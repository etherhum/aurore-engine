#include <aurore/rhi/command_list.hpp>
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

TEST_CASE("only a pipeline with one blendable colour attachment may blend", "[rhi]") {
    const auto desc = [](BlendMode blend) {
        GraphicsPipelineDesc pipeline{};
        pipeline.blend = blend;
        pipeline.color_attachment_format = Format::R8G8B8A8_SRGB;
        return pipeline;
    };
    // Opaque stays the default and is always accepted, as before the blend mode existed.
    CHECK(GraphicsPipelineDesc{}.blend == BlendMode::Opaque);
    GraphicsPipelineDesc opaque = desc(BlendMode::Opaque);
    opaque.auxiliary_color_attachment_format = Format::R32G32_UINT;
    CHECK(blend_mode_error(opaque) == nullptr);
    opaque.depth_only = true;
    CHECK(blend_mode_error(opaque) == nullptr);

    CHECK(blend_mode_error(desc(BlendMode::StraightAlpha)) == nullptr);
    GraphicsPipelineDesc swapchain = desc(BlendMode::StraightAlpha);
    swapchain.color_attachment_format = Format::Undefined; // the swapchain's format
    CHECK(blend_mode_error(swapchain) == nullptr);
    GraphicsPipelineDesc hdr = desc(BlendMode::StraightAlpha);
    hdr.color_attachment_format = Format::R16G16B16A16_SFLOAT;
    CHECK(blend_mode_error(hdr) == nullptr);

    GraphicsPipelineDesc depth_only = desc(BlendMode::StraightAlpha);
    depth_only.depth_only = true;
    CHECK(blend_mode_error(depth_only) != nullptr);
    GraphicsPipelineDesc auxiliary = desc(BlendMode::StraightAlpha);
    auxiliary.auxiliary_color_attachment_format = Format::R32G32_UINT;
    CHECK(blend_mode_error(auxiliary) != nullptr);
    GraphicsPipelineDesc integer = desc(BlendMode::StraightAlpha);
    integer.color_attachment_format = Format::R32G32_UINT;
    CHECK(blend_mode_error(integer) != nullptr);
}

TEST_CASE("a scissor is clipped to the render area and rejected beyond 32 bits", "[rhi]") {
    using Rect = ScissorRect;
    CHECK(clip_scissor({.x = 4, .y = 2, .width = 8, .height = 6}, 16, 16) ==
          Rect{.x = 4, .y = 2, .width = 8, .height = 6});
    CHECK(clip_scissor(kWholeRenderArea, 16, 9) == Rect{.x = 0, .y = 0, .width = 16, .height = 9});
    // Partly outside: the overlap. Edges exactly on the area's border stay whole.
    CHECK(clip_scissor({.x = 12, .y = 0, .width = 100, .height = 4}, 16, 16) ==
          Rect{.x = 12, .y = 0, .width = 4, .height = 4});
    CHECK(clip_scissor({.x = 0, .y = 0, .width = 16, .height = 16}, 16, 16) ==
          Rect{.x = 0, .y = 0, .width = 16, .height = 16});
    // Empty: zero-sized, or wholly outside.
    CHECK(clip_scissor({.x = 3, .y = 3, .width = 0, .height = 5}, 16, 16) ==
          Rect{.x = 3, .y = 3, .width = 0, .height = 5});
    const auto outside = clip_scissor({.x = 20, .y = 1, .width = 5, .height = 5}, 16, 16);
    REQUIRE(outside.has_value());
    CHECK(outside->width == 0);
    CHECK(outside->x == 16);
    const auto below = clip_scissor({.x = 1, .y = 40, .width = 5, .height = 5}, 16, 16);
    REQUIRE(below.has_value());
    CHECK(below->height == 0);
    // An empty render area clips everything.
    CHECK(clip_scissor(kWholeRenderArea, 0, 0) == Rect{});
    // Invalid: the right or bottom edge overflows.
    constexpr std::uint32_t kMax = ~std::uint32_t{0};
    CHECK_FALSE(clip_scissor({.x = kMax, .y = 0, .width = 2, .height = 2}, 16, 16).has_value());
    CHECK_FALSE(clip_scissor({.x = 0, .y = 2, .width = 2, .height = kMax}, 16, 16).has_value());
    CHECK(clip_scissor({.x = kMax, .y = 0, .width = 0, .height = 2}, 16, 16).has_value());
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
    // Not a library: its first bytes are not "MTLB".
    CHECK(refused(shader(ShaderFormat::MetalLibrary, 7), ShaderStage::Vertex,
                  ShaderFormat::MetalLibrary));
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
