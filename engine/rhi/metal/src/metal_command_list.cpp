#include "metal_command_list.hpp"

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

} // namespace

MetalCommandList::~MetalCommandList() {
    if (rendering_ != nullptr) {
        rendering_->endEncoding();
    }
}

void MetalCommandList::transition_swapchain_image(SwapchainImageBarrier /*barrier*/) {}

void MetalCommandList::begin_color(const MTL::Texture& texture, const std::array<float, 4>& clear,
                                   AttachmentOps ops) {
    if (rendering_ != nullptr) {
        throw std::logic_error("A rendering is already open");
    }
    const auto pass = make_descriptor<MTL4::RenderPassDescriptor>();
    MTL::RenderPassColorAttachmentDescriptor& color = *pass->colorAttachments()->object(0);
    color.setTexture(&texture);
    color.setLoadAction(load_action(ops.load));
    color.setStoreAction(store_action(ops.store));
    color.setClearColor(MTL::ClearColor(clear[0], clear[1], clear[2], clear[3]));
    rendering_ = commands_.renderCommandEncoder(pass.get());
    if (rendering_ == nullptr) {
        throw std::runtime_error("Metal: no render command encoder");
    }
    rendering_->barrierAfterQueueStages(MTL::StageAll, MTL::StageAll, MTL4::VisibilityOptionDevice);
}

void MetalCommandList::begin_rendering(const float clear_color[4], ImageHandle depth_image,
                                       float /*clear_depth*/, AttachmentOps color_ops,
                                       AttachmentOps /*depth_ops*/) {
    if (depth_image.valid()) {
        not_implemented("begin_rendering with a depth image", "T007");
    }
    begin_color(target_, {clear_color[0], clear_color[1], clear_color[2], clear_color[3]},
                color_ops);
}

void MetalCommandList::begin_offscreen_rendering(const OffscreenRenderingDesc& desc) {
    if (desc.depth_image.valid() || desc.auxiliary_color_image.valid()) {
        not_implemented("begin_offscreen_rendering with a depth or auxiliary image", "T007");
    }
    const MetalImage* const color = resources_.find(desc.color_image);
    if (color == nullptr || !has_flag(color->desc.usage, ImageUsage::ColorAttachment)) {
        throw std::invalid_argument(
            "begin_offscreen_rendering: the colour image is not a live colour attachment");
    }
    begin_color(*color->texture.get(), desc.clear_color, desc.color_ops);
}

void MetalCommandList::end_rendering() {
    if (rendering_ == nullptr) {
        throw std::logic_error("end_rendering: no rendering is open");
    }
    rendering_->endEncoding();
    rendering_ = nullptr;
}

void MetalCommandList::transition_image(ImageHandle image, ResourceState /*before*/,
                                        ResourceState /*after*/) {
    if (resources_.find(image) == nullptr) {
        throw std::invalid_argument("transition_image: the image is not live");
    }
}

void MetalCommandList::begin_shadow_rendering(ImageHandle /*depth_array_image*/,
                                              std::uint32_t /*layer*/, std::uint32_t /*resolution*/,
                                              float /*clear_depth*/) {
    not_implemented("begin_shadow_rendering", "T007");
}

void MetalCommandList::set_scissor(const ScissorRect& /*rect*/) {
    not_implemented("set_scissor", "T007");
}

void MetalCommandList::bind_pipeline(PipelineHandle /*pipeline*/) {
    not_implemented("bind_pipeline", "T007");
}

void MetalCommandList::bind_vertex_buffer(BufferHandle /*buffer*/) {
    not_implemented("bind_vertex_buffer", "T007");
}

void MetalCommandList::bind_vertex_buffers(std::uint32_t /*first_binding*/,
                                           std::span<const BufferHandle> /*buffers*/,
                                           std::span<const std::uint64_t> /*offsets*/) {
    not_implemented("bind_vertex_buffers", "T007");
}

void MetalCommandList::bind_index_buffer(BufferHandle /*buffer*/) {
    not_implemented("bind_index_buffer", "T007");
}

void MetalCommandList::draw(std::uint32_t /*vertex_count*/) {
    not_implemented("draw", "T007");
}

void MetalCommandList::draw_indexed(std::uint32_t /*index_count*/, std::uint32_t /*first_index*/,
                                    std::uint32_t /*instance_count*/,
                                    std::uint32_t /*first_instance*/) {
    not_implemented("draw_indexed", "T007");
}

void MetalCommandList::draw_indexed_indirect(BufferHandle /*buffer*/, std::uint64_t /*offset*/,
                                             std::uint32_t /*draw_count*/,
                                             std::uint32_t /*stride*/) {
    not_implemented("draw_indexed_indirect", "T007");
}

void MetalCommandList::push_constants(PipelineHandle /*pipeline*/, const void* /*data*/,
                                      std::uint32_t /*size*/) {
    not_implemented("push_constants", "T007");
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
