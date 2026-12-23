#include "metal_command_list.hpp"

#include <algorithm>
#include <cstring>
#include <limits>

namespace aurore::rhi {

namespace {

MTL::LoadAction load_action(LoadOp op) {
    switch (op) {
    case LoadOp::Clear:
        return MTL::LoadActionClear;
    case LoadOp::Load:
        return MTL::LoadActionLoad;
    case LoadOp::Discard:
        return MTL::LoadActionDontCare;
    }
    return MTL::LoadActionDontCare;
}

MTL::StoreAction store_action(StoreOp op) {
    return op == StoreOp::Store ? MTL::StoreActionStore : MTL::StoreActionDontCare;
}

void set_attachment(MTL::RenderPassAttachmentDescriptor& target, const MTL::Texture* texture,
                    AttachmentOps ops) {
    target.setTexture(texture);
    target.setLoadAction(load_action(ops.load));
    target.setStoreAction(store_action(ops.store));
}

void set_depth(MTL4::RenderPassDescriptor& pass, const MetalImage& image, std::uint32_t layer,
               AttachmentOps ops, float clear) {
    // `layer` only counts for an image array.
    const std::uint32_t slice = image.desc.array_layers > 1 ? layer : 0;
    if (slice >= image.desc.array_layers) {
        throw std::invalid_argument("The depth image has no such layer");
    }
    MTL::RenderPassDepthAttachmentDescriptor& depth = *pass.depthAttachment();
    set_attachment(depth, image.texture.get(), ops);
    depth.setSlice(slice);
    depth.setClearDepth(clear);
}

} // namespace

MetalCommandList::~MetalCommandList() {
    if (rendering_ != nullptr) {
        rendering_->endEncoding();
    }
}

void MetalCommandList::transition_swapchain_image(SwapchainImageBarrier /*barrier*/) {}

void MetalCommandList::require_no_rendering() const {
    if (rendering_ != nullptr) {
        throw std::logic_error("A rendering is already open");
    }
}

MTL4::RenderCommandEncoder& MetalCommandList::rendering(const char* command) const {
    if (rendering_ == nullptr) {
        throw std::logic_error(std::string(command) + ": no rendering is open");
    }
    return *rendering_;
}

MTL4::RenderCommandEncoder& MetalCommandList::drawing(const char* command) {
    MTL4::RenderCommandEncoder& encoder = rendering(command);
    if (!primitive_) {
        // Bound before this rendering. Not applied when it began: the attachments may be others.
        if (const MetalPipeline* const pipeline = pipelines_.find(pipeline_)) {
            apply(*pipeline);
        }
    }
    if (!primitive_) {
        throw std::logic_error(std::string(command) + ": no graphics pipeline is bound");
    }
    return encoder;
}

const MetalImage& MetalCommandList::depth_image(ImageHandle handle) const {
    const MetalImage* const image = resources_.find(handle);
    if (image == nullptr || !has_flag(image->desc.usage, ImageUsage::DepthStencilAttachment)) {
        throw std::invalid_argument("The depth image is not a live depth attachment");
    }
    return *image;
}

void MetalCommandList::begin(MTL4::RenderPassDescriptor& pass, Extent area) {
    pass.setRenderTargetWidth(area.width);
    pass.setRenderTargetHeight(area.height);
    rendering_ = commands_.renderCommandEncoder(&pass);
    if (rendering_ == nullptr) {
        throw std::runtime_error("Metal: no render command encoder");
    }
    area_ = area;
    primitive_.reset();
    rendering_->barrierAfterQueueStages(MTL::StageAll, MTL::StageAll, MTL4::VisibilityOptionDevice);
    const double height = area.height;
    rendering_->setViewport({0.0, height, static_cast<double>(area.width), -height, 0.0, 1.0});
    rendering_->setArgumentTable(&arguments_.vertex(), MTL::RenderStageVertex);
    rendering_->setArgumentTable(&arguments_.fragment(), MTL::RenderStageFragment);
}

void MetalCommandList::begin_rendering(const float clear_color[4], ImageHandle depth,
                                       float clear_depth, AttachmentOps color_ops,
                                       AttachmentOps depth_ops) {
    require_no_rendering();
    const auto pass = make_descriptor<MTL4::RenderPassDescriptor>();
    MTL::RenderPassColorAttachmentDescriptor& color = *pass->colorAttachments()->object(0);
    set_attachment(color, &target_, color_ops);
    color.setClearColor(
        MTL::ClearColor(clear_color[0], clear_color[1], clear_color[2], clear_color[3]));
    if (depth.valid()) {
        set_depth(*pass.get(), depth_image(depth), 0, depth_ops, clear_depth);
    }
    begin(*pass.get(), {.width = static_cast<std::uint32_t>(target_.width()),
                        .height = static_cast<std::uint32_t>(target_.height())});
}

void MetalCommandList::begin_offscreen_rendering(const OffscreenRenderingDesc& desc) {
    require_no_rendering();
    const bool has_color = desc.color_image.valid();
    if (!has_color && !desc.depth_image.valid()) {
        throw std::invalid_argument("Offscreen rendering requires a color or a depth attachment");
    }
    const auto pass = make_descriptor<MTL4::RenderPassDescriptor>();
    const MetalImage* primary = nullptr;
    if (has_color) {
        primary = resources_.find(desc.color_image);
        if (primary == nullptr || !has_flag(primary->desc.usage, ImageUsage::ColorAttachment)) {
            throw std::invalid_argument(
                "begin_offscreen_rendering: the colour image is not a live colour attachment");
        }
        const std::array<float, 4>& clear = desc.clear_color;
        MTL::RenderPassColorAttachmentDescriptor& color = *pass->colorAttachments()->object(0);
        set_attachment(color, primary->texture.get(), desc.color_ops);
        color.setClearColor(MTL::ClearColor(clear[0], clear[1], clear[2], clear[3]));
    }
    if (desc.auxiliary_color_image.valid()) {
        const MetalImage* const auxiliary = resources_.find(desc.auxiliary_color_image);
        if (primary == nullptr || auxiliary == nullptr ||
            auxiliary->desc.format != Format::R32G32_UINT ||
            !has_flag(auxiliary->desc.usage, ImageUsage::ColorAttachment) ||
            primary->desc.width != auxiliary->desc.width ||
            primary->desc.height != auxiliary->desc.height || primary->desc.array_layers != 1 ||
            auxiliary->desc.array_layers != 1) {
            throw std::invalid_argument(
                "Auxiliary offscreen attachment requires live matching single-layer R32G32_UINT");
        }
        // A double holds every 32-bit word.
        const auto& clear = desc.auxiliary_clear_color;
        MTL::RenderPassColorAttachmentDescriptor& words = *pass->colorAttachments()->object(1);
        set_attachment(words, auxiliary->texture.get(), desc.auxiliary_ops);
        words.setClearColor(MTL::ClearColor(clear[0], clear[1], clear[2], clear[3]));
    }
    if (desc.depth_image.valid()) {
        const MetalImage& depth = depth_image(desc.depth_image);
        set_depth(*pass.get(), depth, desc.depth_layer, desc.depth_ops, desc.clear_depth);
        primary = has_color ? primary : &depth;
    }
    begin(*pass.get(), {.width = primary->desc.width, .height = primary->desc.height});
}

void MetalCommandList::begin_shadow_rendering(ImageHandle depth_array_image, std::uint32_t layer,
                                              std::uint32_t resolution, float clear_depth) {
    require_no_rendering();
    const auto pass = make_descriptor<MTL4::RenderPassDescriptor>();
    set_depth(*pass.get(), depth_image(depth_array_image), layer, {}, clear_depth);
    begin(*pass.get(), {.width = resolution, .height = resolution});
}

void MetalCommandList::end_rendering() {
    rendering("end_rendering").endEncoding();
    rendering_ = nullptr;
}

void MetalCommandList::transition_image(ImageHandle image, ResourceState /*before*/,
                                        ResourceState /*after*/) {
    if (resources_.find(image) == nullptr) {
        throw std::invalid_argument("transition_image: the image is not live");
    }
}

void MetalCommandList::set_scissor(const ScissorRect& rect) {
    MTL4::RenderCommandEncoder& encoder = rendering("set_scissor");
    const std::optional<ScissorRect> clipped = clip_scissor(rect, area_.width, area_.height);
    if (!clipped) {
        throw std::invalid_argument("set_scissor: the rectangle extends beyond 32 bits");
    }
    encoder.setScissorRect({clipped->x, clipped->y, clipped->width, clipped->height});
}

void MetalCommandList::apply(const MetalPipeline& pipeline) {
    rendering_->setRenderPipelineState(pipeline.state.get());
    rendering_->setDepthStencilState(pipeline.depth);
    rendering_->setTriangleFillMode(pipeline.fill);
    rendering_->setCullMode(pipeline.cull);
    rendering_->setFrontFacingWinding(pipeline.front);
    primitive_ = pipeline.primitive;
}

void MetalCommandList::bind_pipeline(PipelineHandle pipeline) {
    const MetalPipeline* const record = pipelines_.find(pipeline);
    if (record == nullptr) {
        return;
    }
    pipeline_ = pipeline;
    if (rendering_ != nullptr) {
        apply(*record);
    }
}

void MetalCommandList::bind_vertex_buffer(BufferHandle buffer) {
    if (const MetalBuffer* const record = resources_.find(buffer)) {
        arguments_.vertex().setAddress(record->buffer->gpuAddress(), vertex_buffer_slot(0));
    }
}

void MetalCommandList::bind_vertex_buffers(std::uint32_t first_binding,
                                           std::span<const BufferHandle> buffers,
                                           std::span<const std::uint64_t> offsets) {
    if (buffers.empty()) {
        throw std::invalid_argument("bind_vertex_buffers requires at least one buffer");
    }
    if (offsets.size() != buffers.size()) {
        throw std::invalid_argument("bind_vertex_buffers requires one offset per buffer");
    }
    if (first_binding >= kMaxVertexBindings ||
        buffers.size() > std::size_t{kMaxVertexBindings - first_binding}) {
        throw std::invalid_argument("bind_vertex_buffers binding range exceeds the RHI limit");
    }
    // All of them are checked before one is bound.
    std::array<MTL::GPUAddress, kMaxVertexBindings> addresses{};
    for (std::size_t i = 0; i < buffers.size(); ++i) {
        const MetalBuffer* const record = resources_.find(buffers[i]);
        if (record == nullptr) {
            throw std::invalid_argument("bind_vertex_buffers requires live buffer handles");
        }
        addresses.at(i) = record->buffer->gpuAddress() + offsets[i];
    }
    for (std::uint32_t i = 0; i < buffers.size(); ++i) {
        arguments_.vertex().setAddress(addresses.at(i), vertex_buffer_slot(first_binding + i));
    }
}

void MetalCommandList::bind_index_buffer(BufferHandle buffer) {
    if (const MetalBuffer* const record = resources_.find(buffer)) {
        indices_ = {.address = record->buffer->gpuAddress(), .bytes = record->desc.size};
    }
}

MetalCommandList::Indices MetalCommandList::indices(const char* command,
                                                    std::uint32_t first_index) const {
    if (indices_.address == 0) {
        throw std::logic_error(std::string(command) + ": no index buffer is bound");
    }
    const std::uint64_t offset =
        std::min(std::uint64_t{first_index} * sizeof(std::uint32_t), indices_.bytes);
    return {.address = indices_.address + offset, .bytes = indices_.bytes - offset};
}

void MetalCommandList::draw(std::uint32_t vertex_count) {
    MTL4::RenderCommandEncoder& encoder = drawing("draw");
    if (vertex_count != 0) {
        encoder.drawPrimitives(*primitive_, NS::UInteger{0}, NS::UInteger{vertex_count});
    }
}

void MetalCommandList::draw_indexed(std::uint32_t index_count, std::uint32_t first_index,
                                    std::uint32_t instance_count, std::uint32_t first_instance) {
    if (first_instance > std::numeric_limits<std::uint32_t>::max() - instance_count) {
        throw std::invalid_argument("draw_indexed first_instance + instance_count overflows");
    }
    MTL4::RenderCommandEncoder& encoder = drawing("draw_indexed");
    const Indices from = indices("draw_indexed", first_index);
    if (index_count != 0 && instance_count != 0) {
        encoder.drawIndexedPrimitives(*primitive_, index_count, MTL::IndexTypeUInt32, from.address,
                                      from.bytes, instance_count, 0, first_instance);
    }
}

void MetalCommandList::draw_indexed_indirect(BufferHandle buffer, std::uint64_t offset,
                                             std::uint32_t draw_count, std::uint32_t stride) {
    if (offset % 4 != 0) {
        throw std::invalid_argument("draw_indexed_indirect: the offset must be a multiple of 4");
    }
    if (draw_count > 1 && (stride % 4 != 0 || stride < kDrawIndexedIndirectCommandSize)) {
        throw std::invalid_argument(
            "draw_indexed_indirect: the stride must be a multiple of 4 and hold one record");
    }
    if (draw_count == 0) {
        return;
    }
    const MetalBuffer* const arguments = resources_.find(buffer);
    if (arguments == nullptr) {
        throw std::invalid_argument("draw_indexed_indirect: the buffer is not live");
    }
    MTL4::RenderCommandEncoder& encoder = drawing("draw_indexed_indirect");
    const Indices from = indices("draw_indexed_indirect", 0);
    // Metal reads the same five words as Vulkan, one record per call.
    static_assert(sizeof(MTL::DrawIndexedPrimitivesIndirectArguments) ==
                  kDrawIndexedIndirectCommandSize);
    for (std::uint32_t draw = 0; draw < draw_count; ++draw) {
        encoder.drawIndexedPrimitives(*primitive_, MTL::IndexTypeUInt32, from.address, from.bytes,
                                      arguments->buffer->gpuAddress() + offset +
                                          (std::uint64_t{draw} * stride));
    }
}

void MetalCommandList::push_constants(PipelineHandle pipeline, const void* data,
                                      std::uint32_t size) {
    const MetalPipeline* const record = pipelines_.find(pipeline);
    if (record == nullptr || size == 0) {
        return;
    }
    if (size > record->push_constant_size) {
        throw std::invalid_argument("push_constants: the data does not fit the pipeline's range");
    }
    // A shorter push keeps the bytes behind it.
    std::memcpy(constants_.data(), data, size);
    const MTL::GPUAddress address = arguments_.write(constants_.data(), record->push_constant_size);
    if (record->vertex_constants) {
        arguments_.vertex().setAddress(address, *record->vertex_constants);
    }
    if (record->fragment_constants) {
        arguments_.fragment().setAddress(address, *record->fragment_constants);
    }
}

void MetalCommandList::dispatch(std::uint32_t /*group_count_x*/, std::uint32_t /*group_count_y*/,
                                std::uint32_t /*group_count_z*/) {
    not_implemented("dispatch", "T008");
}

void MetalCommandList::bind_group(PipelineHandle /*pipeline*/, std::string_view /*group*/,
                                  std::span<const BindGroupResource> /*resources*/) {
    not_implemented("bind_group", "T008");
}

void MetalCommandList::transition_image(ImageHandle /*image*/,
                                        const ImageSubresourceRange& /*range*/,
                                        ResourceState /*before*/, ResourceState /*after*/) {
    not_implemented("transition_image of a subresource range", "T009");
}

void MetalCommandList::barriers(std::span<const ImageBarrier> /*images*/,
                                std::span<const BufferBarrier> /*buffers*/,
                                std::span<const AliasingBarrier> /*memory*/) {
    not_implemented("barriers", "T009");
}

void MetalCommandList::memory_barrier(ResourceState /*before*/, ResourceState /*after*/) {
    not_implemented("memory_barrier", "T009");
}

void MetalCommandList::fill_buffer(const BufferRange& /*range*/, std::uint32_t /*value*/) {
    not_implemented("fill_buffer", "T009");
}

} // namespace aurore::rhi
