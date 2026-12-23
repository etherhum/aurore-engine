// Parameter blocks written by hand for libraries the engine builds (0048:T004): each member of a
// block is 8 bytes in the order of its declaration, a GPU address for a buffer and a gpuResourceID
// for a texture or a sampler. The block, the push constants and the vertex buffers share the buffer
// slots of an argument table.

#include <algorithm>
#include <array>
#include <utility>

#include "metal_probe.hpp"

namespace probe {
namespace {

using Matrix = std::array<float, 16>;
constexpr Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

Ref<MTL::SamplerState> sampler(Gpu& gpu) {
    const auto desc = make<MTL::SamplerDescriptor>();
    desc->setMinFilter(MTL::SamplerMinMagFilterLinear);
    desc->setMagFilter(MTL::SamplerMinMagFilterLinear);
    desc->setSupportArgumentBuffers(true);
    return own(gpu.device().newSamplerState(desc.get()), "sampler");
}

// light_culling.comp: three buffers, and push constants in the slot before the block.
void buffer_block(Gpu& gpu) {
    constexpr std::uint32_t kClusters = 16 * 9 * 24;
    constexpr std::uint32_t kPerCluster = 32;
    struct Light {
        std::array<float, 3> position{0.0F, 0.0F, -1.0F};
        float range = 1.0e6F;
        std::array<float, 3> color{};
        float intensity = 1.0F;
        std::uint32_t type = 1; // point
        std::array<float, 3> pad{};
    };
    struct Constants {
        Matrix view = kIdentity;
        float near_plane = 0.1F;
        float far_plane = 100.0F;
        float tan_half_fov_y = 0.5F;
        float aspect = 1.0F;
        std::uint32_t light_count = 3;
        std::array<std::uint32_t, 3> pad{};
    };
    static_assert(sizeof(Light) == 48 && sizeof(Constants) == 96);

    // The directional light in the middle is in no cluster, the two others are in all.
    std::array<Light, 3> lights{};
    lights[1].type = 0;
    const Constants constants;
    const auto light_buffer = gpu.buffer(std::span<const Light>(lights));
    const auto ranges = gpu.buffer(kClusters * 2 * sizeof(std::uint32_t));
    const auto indices = gpu.buffer(kClusters * kPerCluster * sizeof(std::uint32_t));
    const auto pushed = gpu.buffer(std::span<const Constants>(&constants, 1));
    const std::array<std::uint64_t, 3> block{light_buffer->gpuAddress(), ranges->gpuAddress(),
                                             indices->gpuAddress()};
    const auto block_buffer = gpu.buffer(std::span<const std::uint64_t>(block));

    const auto library = gpu.built_library("light_culling.comp");
    const auto pipeline = gpu.compute(library.get(), "main_0");
    const auto table = gpu.argument_table();
    table->setAddress(pushed->gpuAddress(), 0);
    table->setAddress(block_buffer->gpuAddress(), 1);
    gpu.run([&](MTL4::CommandBuffer& commands) {
        MTL4::ComputeCommandEncoder& encoder = *commands.computeCommandEncoder();
        encoder.setComputePipelineState(pipeline.get());
        encoder.setArgumentTable(table.get());
        encoder.dispatchThreadgroups(MTL::Size(16, 9, 24), MTL::Size(1, 1, 1));
        encoder.endEncoding();
    });

    const auto range = contents<std::array<std::uint32_t, 2>>(ranges);
    const auto index = contents<std::uint32_t>(indices);
    for (std::uint32_t cluster = 0; cluster < kClusters; ++cluster) {
        const std::uint32_t offset = cluster * kPerCluster;
        require(range[cluster] == std::array{offset, 2U} && index[offset] == 0 &&
                    index[offset + 1] == 2,
                std::format("cluster {} is wrong", cluster));
    }
    measured("light_culling.comp: a block of three GPU addresses, {} clusters exact", kClusters);
}

// environment_cube_downsample.comp: a sampled texture, a storage texture and a sampler in one
// block, and a thread-group size that the library does not carry.
void texture_block(Gpu& gpu) {
    using Texel = std::array<_Float16, 4>;
    constexpr std::uint32_t kSource = 4;
    constexpr std::uint32_t kDestination = kSource / 2;
    constexpr std::uint32_t kLayers = 6;
    std::vector<Texel> texels;
    for (std::uint32_t i = 0; i < kSource * kSource * kLayers; ++i) {
        const auto value = static_cast<_Float16>(i);
        texels.push_back({value, static_cast<_Float16>(-value), 1.0F, 0.0F});
    }
    const auto upload = gpu.buffer(std::span<const Texel>(texels));
    const auto readback = gpu.buffer(kDestination * kDestination * kLayers * sizeof(Texel));
    const auto layers = [&](std::uint32_t size, MTL::TextureUsage usage) {
        const auto desc = texture_2d(MTL::PixelFormatRGBA16Float, size, usage);
        desc->setTextureType(MTL::TextureType2DArray);
        desc->setArrayLength(kLayers);
        return gpu.texture(desc.get());
    };
    const auto source = layers(kSource, MTL::TextureUsageShaderRead);
    const auto destination =
        layers(kDestination, MTL::TextureUsageShaderRead | MTL::TextureUsageShaderWrite);
    const auto clamp = sampler(gpu);
    const std::array<std::uint64_t, 3> block{source->gpuResourceID()._impl,
                                             destination->gpuResourceID()._impl,
                                             clamp->gpuResourceID()._impl};
    const auto block_buffer = gpu.buffer(std::span<const std::uint64_t>(block));
    const std::array<std::uint32_t, 4> constants{kDestination, 0, 0, 0};
    const auto pushed = gpu.buffer(std::span<const std::uint32_t>(constants));

    const MTL::Size group(8, 8, 1);
    const auto library = gpu.built_library("environment_cube_downsample.comp");
    const auto pipeline = gpu.compute(library.get(), "main_0", group);
    const auto table = gpu.argument_table();
    table->setAddress(block_buffer->gpuAddress(), 0);
    table->setAddress(pushed->gpuAddress(), 1);
    gpu.run([&](MTL4::CommandBuffer& commands) {
        MTL4::ComputeCommandEncoder& encoder = *commands.computeCommandEncoder();
        for (std::uint32_t layer = 0; layer < kLayers; ++layer) {
            const std::size_t row = kSource * sizeof(Texel);
            encoder.copyFromBuffer(upload.get(), layer * row * kSource, row, row * kSource,
                                   MTL::Size(kSource, kSource, 1), source.get(), layer, 0,
                                   MTL::Origin(0, 0, 0));
        }
        encoder.barrierAfterEncoderStages(MTL::StageBlit, MTL::StageDispatch,
                                          MTL4::VisibilityOptionDevice);
        encoder.setComputePipelineState(pipeline.get());
        encoder.setArgumentTable(table.get());
        encoder.dispatchThreadgroups(MTL::Size(1, 1, kLayers), group);
        encoder.endEncoding();
        for (std::uint32_t layer = 0; layer < kLayers; ++layer) {
            copy_to_buffer(commands, destination.get(), readback.get(), sizeof(Texel), layer);
        }
    });

    const auto result = contents<Texel>(readback);
    for (std::uint32_t i = 0; i < result.size(); ++i) {
        const std::uint32_t x = i % kDestination;
        const std::uint32_t y = i / kDestination % kDestination;
        const std::uint32_t layer = i / (kDestination * kDestination);
        // The mean of texels at (2x, 2y) and its three neighbours.
        const auto mean = static_cast<_Float16>(
            static_cast<float>(layer * kSource * kSource + 2 * y * kSource + 2 * x) + 2.5F);
        require(result[i] == Texel{mean, static_cast<_Float16>(-mean), 1.0F, 1.0F},
                std::format("texel {} is {} and not {}", i, static_cast<float>(result[i][0]),
                            static_cast<float>(mean)));
    }
    measured("environment_cube_downsample.comp: two textures and a sampler as resource IDs, {} "
             "texels exact, the thread-group size given at creation and dispatch",
             result.size());
}

// shadow_alpha.vert and .frag: three vertex buffers at the top of the 31 slots beside the push
// constants, a block with unused null members, and the bindless table at its first, a middle and
// its last slot.
void bindless_draws(Gpu& gpu) {
    constexpr std::uint32_t kSize = 16;
    constexpr std::uint32_t kSlots = 16384; // rhi::kMetalBindlessTextures
    constexpr std::uint32_t kInvalid = ~0U; // kInvalidBindlessIndex
    constexpr std::uint32_t kPositionSlot = 30;
    constexpr std::uint32_t kUvSlot = 29;
    constexpr std::uint32_t kInstanceSlot = 28;
    struct Material {
        std::array<float, 4> albedo{1.0F, 1.0F, 1.0F, 1.0F};
        std::array<float, 4> factors{};
        std::uint32_t base_color = kInvalid;
        std::array<std::uint32_t, 4> other_textures{};
        std::uint32_t flags = 1; // alpha tested
        float alpha_cutoff = 0.5F;
        float translucency = 0.0F;
    };
    struct Constants {
        Matrix view_projection = kIdentity;
        std::uint32_t material = 0;
        std::uint32_t texture = 0;
        std::array<std::uint32_t, 2> pad{};
    };
    static_assert(sizeof(Material) == 64);

    // An opaque texel in slots 0 and 16383, a clear one in slot 7.
    const auto desc = texture_2d(MTL::PixelFormatRGBA8Unorm, 1, MTL::TextureUsageShaderRead);
    const auto opaque = gpu.texture(desc.get());
    const auto clear = gpu.texture(desc.get());
    const auto texels =
        gpu.buffer(std::span<const std::uint32_t>(std::array{0xFFFFFFFFU, 0x00FFFFFFU}));
    const auto repeat = sampler(gpu);
    std::vector<std::uint64_t> slots(1 + kSlots, 0);
    slots[0] = repeat->gpuResourceID()._impl;
    slots[1 + 0] = opaque->gpuResourceID()._impl;
    slots[1 + 7] = clear->gpuResourceID()._impl;
    slots[1 + kSlots - 1] = opaque->gpuResourceID()._impl;
    const auto bindless = gpu.buffer(std::span<const std::uint64_t>(slots));

    // Four columns, one draw each. The last material names no texture: the push constants do.
    std::array<Material, 4> materials{};
    materials[0].base_color = 0;
    materials[1].base_color = 7;
    materials[2].base_color = kSlots - 1;
    const auto material_buffer = gpu.buffer(std::span<const Material>(materials));
    const std::array<std::uint64_t, 3> scene{material_buffer->gpuAddress(), 0, 0};
    const auto scene_buffer = gpu.buffer(std::span<const std::uint64_t>(scene));
    std::array<Constants, 4> constants{};
    for (std::uint32_t draw = 0; draw < constants.size(); ++draw) {
        constants[draw].material = draw;
    }
    const auto pushed = gpu.buffer(std::span<const Constants>(constants));

    // A strip over the rows 0 to 3 of the left quarter with +y down; instances move it.
    const std::array<std::array<float, 3>, 4> positions{
        {{-1.0F, -1.0F, 0.5F}, {-0.5F, -1.0F, 0.5F}, {-1.0F, -0.5F, 0.5F}, {-0.5F, -0.5F, 0.5F}}};
    const std::array<std::array<float, 2>, 4> uvs{};
    std::array<Matrix, 4> instances{};
    for (std::uint32_t i = 0; i < instances.size(); ++i) {
        instances[i] = kIdentity;
        instances[i][12] = 0.5F * static_cast<float>(i);
    }
    const auto position_buffer = gpu.buffer(std::span<const std::array<float, 3>>(positions));
    const auto uv_buffer = gpu.buffer(std::span<const std::array<float, 2>>(uvs));
    const auto instance_buffer = gpu.buffer(std::span<const Matrix>(instances));

    const auto vertices = make<MTL::VertexDescriptor>();
    const auto attribute = [&](std::uint32_t location, MTL::VertexFormat format,
                               std::uint32_t offset, std::uint32_t slot) {
        auto* const target = vertices->attributes()->object(location);
        target->setFormat(format);
        target->setOffset(offset);
        target->setBufferIndex(slot);
    };
    attribute(0, MTL::VertexFormatFloat3, 0, kPositionSlot);
    attribute(1, MTL::VertexFormatFloat2, 0, kUvSlot);
    for (std::uint32_t column = 0; column < 4; ++column) {
        attribute(3 + column, MTL::VertexFormatFloat4, 16 * column, kInstanceSlot);
    }
    vertices->layouts()->object(kPositionSlot)->setStride(sizeof(positions[0]));
    vertices->layouts()->object(kUvSlot)->setStride(sizeof(uvs[0]));
    vertices->layouts()->object(kInstanceSlot)->setStride(sizeof(Matrix));
    vertices->layouts()->object(kInstanceSlot)->setStepFunction(MTL::VertexStepFunctionPerInstance);

    const auto vertex_library = gpu.built_library("shadow_alpha.vert");
    const auto fragment_library = gpu.built_library("shadow_alpha.frag");
    const auto vertex = Gpu::function(vertex_library.get(), "main_0");
    const auto fragment = Gpu::function(fragment_library.get(), "main_0");
    const auto pipeline_desc = make<MTL4::RenderPipelineDescriptor>();
    pipeline_desc->setVertexFunctionDescriptor(vertex.get());
    pipeline_desc->setFragmentFunctionDescriptor(fragment.get());
    pipeline_desc->setVertexDescriptor(vertices.get());
    const auto pipeline = gpu.render(pipeline_desc.get());
    const auto depth_desc = make<MTL::DepthStencilDescriptor>();
    depth_desc->setDepthCompareFunction(MTL::CompareFunctionLess);
    depth_desc->setDepthWriteEnabled(true);
    const auto depth_state =
        own(gpu.device().newDepthStencilState(depth_desc.get()), "depth state");
    const auto depth_format =
        texture_2d(MTL::PixelFormatDepth32Float, kSize, MTL::TextureUsageRenderTarget);
    const auto depth = gpu.texture(depth_format.get());
    const auto readback = gpu.buffer(kSize * kSize * sizeof(float));

    const auto vertex_table = gpu.argument_table();
    vertex_table->setAddress(position_buffer->gpuAddress(), kPositionSlot);
    vertex_table->setAddress(uv_buffer->gpuAddress(), kUvSlot);
    vertex_table->setAddress(instance_buffer->gpuAddress(), kInstanceSlot);
    const auto fragment_table = gpu.argument_table();
    fragment_table->setAddress(scene_buffer->gpuAddress(), 1);
    fragment_table->setAddress(bindless->gpuAddress(), 2);
    gpu.run([&](MTL4::CommandBuffer& commands) {
        MTL4::ComputeCommandEncoder& upload = *commands.computeCommandEncoder();
        for (const auto& [texture, offset] : {std::pair{opaque.get(), 0U}, {clear.get(), 4U}}) {
            upload.copyFromBuffer(texels.get(), offset, 4, 4, MTL::Size(1, 1, 1), texture, 0, 0,
                                  MTL::Origin(0, 0, 0));
        }
        upload.endEncoding();

        const auto pass = make<MTL4::RenderPassDescriptor>();
        pass->depthAttachment()->setTexture(depth.get());
        pass->depthAttachment()->setLoadAction(MTL::LoadActionClear);
        pass->depthAttachment()->setStoreAction(MTL::StoreActionStore);
        pass->depthAttachment()->setClearDepth(1.0);
        MTL4::RenderCommandEncoder& encoder = *commands.renderCommandEncoder(pass.get());
        wait_for_queue(encoder);
        encoder.setRenderPipelineState(pipeline.get());
        encoder.setDepthStencilState(depth_state.get());
        encoder.setViewport({0.0, kSize, kSize, -static_cast<double>(kSize), 0.0, 1.0});
        encoder.setArgumentTable(vertex_table.get(), MTL::RenderStageVertex);
        encoder.setArgumentTable(fragment_table.get(), MTL::RenderStageFragment);
        for (std::uint32_t draw = 0; draw < constants.size(); ++draw) {
            // The tables are already set: does each draw keep the address of its moment?
            const std::uint64_t address = pushed->gpuAddress() + draw * sizeof(Constants);
            vertex_table->setAddress(address, 0);
            fragment_table->setAddress(address, 0);
            encoder.drawPrimitives(MTL::PrimitiveTypeTriangleStrip, NS::UInteger(0),
                                   NS::UInteger(4), NS::UInteger(1), NS::UInteger(draw));
        }
        encoder.endEncoding();
        copy_to_buffer(commands, depth.get(), readback.get(), sizeof(float));
    });

    const auto result = contents<float>(readback);
    for (std::uint32_t i = 0; i < result.size(); ++i) {
        const std::uint32_t column = i % kSize / 4;
        const bool kept = i / kSize < 4 && column != 1;
        require(result[i] == (kept ? 0.5F : 1.0F), std::format("depth {} is {}", i, result[i]));
    }
    measured("shadow_alpha: vertex buffers in slots 28 to 30 beside the push constants in 0, null "
             "for unused members, bindless slots 0, 7 and {}",
             kSlots - 1);
    measured("an argument table changed between two draws gives each draw its own values");
}

} // namespace

void bindings(Gpu& gpu) {
    buffer_block(gpu);
    texture_block(gpu);
    bindless_draws(gpu);
}

} // namespace probe
