#include "vulkan_command_list.hpp"

#include <array>
#include <stdexcept>
#include <vector>

#include "vulkan_barriers.hpp"
#include "vulkan_bind_groups.hpp"
#include "vulkan_frame_commands.hpp"
#include "vulkan_timings.hpp"
#include "vulkan_vertex_input.hpp"

namespace aurore::rhi {

namespace {

[[nodiscard]] VkAttachmentLoadOp to_vk_load_op(LoadOp load) noexcept {
    switch (load) {
    case LoadOp::Clear:
        return VK_ATTACHMENT_LOAD_OP_CLEAR;
    case LoadOp::Load:
        return VK_ATTACHMENT_LOAD_OP_LOAD;
    case LoadOp::Discard:
        return VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    }
    return VK_ATTACHMENT_LOAD_OP_CLEAR;
}

[[nodiscard]] VkRenderingAttachmentInfo make_attachment(VkImageView view, VkImageLayout layout,
                                                        AttachmentOps ops,
                                                        const VkClearValue& clear) noexcept {
    VkRenderingAttachmentInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    info.imageView = view;
    info.imageLayout = layout;
    info.loadOp = to_vk_load_op(ops.load);
    info.storeOp = ops.store == StoreOp::Store ? VK_ATTACHMENT_STORE_OP_STORE
                                               : VK_ATTACHMENT_STORE_OP_DONT_CARE;
    info.clearValue = clear;
    return info;
}

[[nodiscard]] VkRenderingAttachmentInfo make_depth_attachment(VkImageView view, AttachmentOps ops,
                                                              float clear_depth) noexcept {
    return make_attachment(view, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, ops,
                           {.depthStencil = {clear_depth, 0}});
}

} // namespace

VulkanCommandList::VulkanCommandList(VkCommandBuffer cmd, VkImage swapchain_image,
                                     VkImageView swapchain_image_view, VkExtent2D extent,
                                     VulkanResourceManager& resources,
                                     VulkanPipelineManager& pipelines, const Sets& sets,
                                     VulkanTimings* timings)
    : cmd_(cmd), swapchain_image_(swapchain_image), swapchain_image_view_(swapchain_image_view),
      extent_(extent), resources_(resources), pipelines_(pipelines), sets_(sets),
      timings_(timings) {}

VulkanCommandList::VulkanCommandList(QueueType queue, const Frame& frame,
                                     VulkanResourceManager& resources,
                                     VulkanPipelineManager& pipelines, const Sets& sets)
    : queue_(queue), frame_commands_(&frame.commands), async_(frame.async),
      swapchain_image_(frame.swapchain_image), swapchain_image_view_(frame.swapchain_image_view),
      extent_(frame.extent), resources_(resources), pipelines_(pipelines), sets_(sets),
      timings_(&frame.timings) {}

VkCommandBuffer VulkanCommandList::commands() {
    if (cmd_ == VK_NULL_HANDLE) {
        cmd_ = frame_commands_->commands(queue_);
    }
    recorded_ = true;
    return cmd_;
}

QueuePoint VulkanCommandList::signal() {
    if (frame_commands_ == nullptr) {
        return {};
    }
    const QueuePoint point = frame_commands_->signal(queue_, recorded_);
    if (recorded_) {
        cmd_ = VK_NULL_HANDLE;
        recorded_ = false;
    }
    return point;
}

void VulkanCommandList::wait(QueuePoint point) {
    if (frame_commands_ != nullptr && frame_commands_->wait(queue_, point, recorded_)) {
        cmd_ = VK_NULL_HANDLE;
        recorded_ = false;
    }
}

std::uint32_t VulkanCommandList::frame_slot() const {
    if (frame_commands_ == nullptr || sets_.arena == VulkanBindGroups::kJobArena) {
        throw std::logic_error("a compute job has no frame slot");
    }
    // The frame's bind-group arena is its frame context slot (VulkanDevice::record_frame).
    return static_cast<std::uint32_t>(sets_.arena);
}

bool VulkanCommandList::compute_only() const noexcept {
    return queue_ == QueueType::AsyncCompute || sets_.arena == VulkanBindGroups::kJobArena;
}

void VulkanCommandList::begin_label(std::string_view name) {
    if (timings_) {
        timings_->begin_label(commands(), name);
    }
}

void VulkanCommandList::end_label() noexcept {
    if (timings_) {
        timings_->end_label(commands());
    }
}

void VulkanCommandList::require_graphics(const char* command) const {
    if (compute_only()) {
        throw std::logic_error(std::string("a compute list cannot record ") + command);
    }
}

void VulkanCommandList::transition_swapchain_image(SwapchainImageBarrier barrier) {
    require_graphics("transition_swapchain_image");
    const VkImageMemoryBarrier2 img_barrier =
        make_image_barrier(swapchain_image_, barrier.before, barrier.after);
    // Nothing another queue does waits for it, so a split leaves it where it is.
    const bool recorded = recorded_;
    cmd_pipeline_barrier2(commands(), {&img_barrier, 1});
    recorded_ = recorded;
}

void VulkanCommandList::begin_attachments(std::span<const VkRenderingAttachmentInfo> colors,
                                          const VkRenderingAttachmentInfo* depth,
                                          VkExtent2D extent) {
    const VkRect2D area{.offset = {0, 0}, .extent = extent};
    VkRenderingInfo rendering_info{};
    rendering_info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering_info.renderArea = area;
    rendering_info.layerCount = 1;
    rendering_info.colorAttachmentCount = static_cast<std::uint32_t>(colors.size());
    rendering_info.pColorAttachments = colors.data();
    rendering_info.pDepthAttachment = depth;
    vkCmdBeginRendering(commands(), &rendering_info);

    const VkViewport viewport{.x = 0.0F,
                              .y = 0.0F,
                              .width = static_cast<float>(extent.width),
                              .height = static_cast<float>(extent.height),
                              .minDepth = 0.0F,
                              .maxDepth = 1.0F};
    vkCmdSetViewport(commands(), 0, 1, &viewport);
    vkCmdSetScissor(commands(), 0, 1, &area);
    render_area_ = extent;
}

void VulkanCommandList::begin_rendering(const float clear_color[4], ImageHandle depth_image,
                                        float clear_depth, AttachmentOps color_ops,
                                        AttachmentOps depth_ops) {
    require_graphics("begin_rendering");
    const VkRenderingAttachmentInfo color = make_attachment(
        swapchain_image_view_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, color_ops,
        {.color = {.float32 = {clear_color[0], clear_color[1], clear_color[2], clear_color[3]}}});
    const bool has_depth = depth_image.valid();
    const VkRenderingAttachmentInfo depth =
        has_depth
            ? make_depth_attachment(resources_.get_image_view(depth_image), depth_ops, clear_depth)
            : VkRenderingAttachmentInfo{};
    begin_attachments({&color, 1}, has_depth ? &depth : nullptr, extent_);
}

void VulkanCommandList::end_rendering() {
    require_graphics("end_rendering");
    vkCmdEndRendering(commands());
    render_area_.reset();
}

void VulkanCommandList::set_scissor(const ScissorRect& rect) {
    require_graphics("set_scissor");
    if (!render_area_) {
        throw std::logic_error("set_scissor: no rendering is open");
    }
    const std::optional<ScissorRect> clipped =
        clip_scissor(rect, render_area_->width, render_area_->height);
    if (!clipped) {
        throw std::invalid_argument("set_scissor: the rectangle extends beyond 32 bits");
    }
    // Inside the render area, whose extent fits a signed offset (maxFramebufferWidth).
    const VkRect2D scissor{
        .offset = {static_cast<std::int32_t>(clipped->x), static_cast<std::int32_t>(clipped->y)},
        .extent = {clipped->width, clipped->height}};
    vkCmdSetScissor(commands(), 0, 1, &scissor);
}

void VulkanCommandList::begin_offscreen_rendering(const OffscreenRenderingDesc& desc) {
    require_graphics("begin_offscreen_rendering");
    const bool has_color = desc.color_image.valid();
    const bool has_auxiliary = desc.auxiliary_color_image.valid();
    const bool has_depth = desc.depth_image.valid();
    if (!has_color && !has_depth) {
        throw std::invalid_argument("Offscreen rendering requires a color or a depth attachment");
    }

    std::array<VkRenderingAttachmentInfo, 2> colors{};
    if (has_color) {
        const auto& clear = desc.clear_color;
        colors[0] = make_attachment(
            resources_.get_image_view(desc.color_image), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            desc.color_ops, {.color = {.float32 = {clear[0], clear[1], clear[2], clear[3]}}});
    }
    if (has_auxiliary) {
        // Lookup pointers are scoped to this call and never retained by the command list.
        const auto* primary = resources_.find_image(desc.color_image);
        const auto* auxiliary = resources_.find_image(desc.auxiliary_color_image);
        if (primary == nullptr || auxiliary == nullptr || primary->view == VK_NULL_HANDLE ||
            auxiliary->view == VK_NULL_HANDLE || auxiliary->format != Format::R32G32_UINT ||
            !has_flag(auxiliary->usage, ImageUsage::ColorAttachment) ||
            primary->width != auxiliary->width || primary->height != auxiliary->height ||
            primary->array_layers != 1 || auxiliary->array_layers != 1) {
            throw std::invalid_argument(
                "Auxiliary offscreen attachment requires live matching single-layer R32G32_UINT");
        }
        const auto& clear = desc.auxiliary_clear_color;
        colors[1] = make_attachment(
            auxiliary->view, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, desc.auxiliary_ops,
            {.color = {.uint32 = {clear[0], clear[1], clear[2], clear[3]}}});
    }

    VkRenderingAttachmentInfo depth{};
    if (has_depth) {
        const bool array = resources_.get_image_array_layers(desc.depth_image) > 1;
        depth = make_depth_attachment(
            array ? resources_.get_image_layer_view(desc.depth_image, desc.depth_layer)
                  : resources_.get_image_view(desc.depth_image),
            desc.depth_ops, desc.clear_depth);
    }

    const std::size_t color_count = (has_color ? 1U : 0U) + (has_auxiliary ? 1U : 0U);
    begin_attachments(std::span(colors).first(color_count), has_depth ? &depth : nullptr,
                      resources_.get_image_extent(has_color ? desc.color_image : desc.depth_image));
}

void VulkanCommandList::begin_shadow_rendering(ImageHandle depth_array_image, std::uint32_t layer,
                                               std::uint32_t resolution, float clear_depth) {
    require_graphics("begin_shadow_rendering");
    const VkRenderingAttachmentInfo depth = make_depth_attachment(
        resources_.get_image_layer_view(depth_array_image, layer), {}, clear_depth);
    begin_attachments({}, &depth, {resolution, resolution});
}

void VulkanCommandList::bind_set(const VulkanPipelineRecord& pipeline, std::uint32_t index,
                                 VkDescriptorSet set) {
    vkCmdBindDescriptorSets(commands(),
                            pipeline.is_compute ? VK_PIPELINE_BIND_POINT_COMPUTE
                                                : VK_PIPELINE_BIND_POINT_GRAPHICS,
                            pipeline.layout, index, 1, &set, 0, nullptr);
}

void VulkanCommandList::bind_pipeline(PipelineHandle pipeline) {
    const VulkanPipelineRecord* record = pipelines_.find(pipeline);
    if (compute_only() && (record == nullptr || !record->is_compute)) {
        throw std::logic_error("a compute job can only bind compute pipelines");
    }
    if (record == nullptr) {
        return;
    }
    vkCmdBindPipeline(commands(),
                      record->is_compute ? VK_PIPELINE_BIND_POINT_COMPUTE
                                         : VK_PIPELINE_BIND_POINT_GRAPHICS,
                      record->pipeline);
    if (record->bindings.bindless_set) {
        bind_set(*record, *record->bindings.bindless_set, sets_.bindless);
    }
}

void VulkanCommandList::bind_vertex_buffer(BufferHandle buffer) {
    require_graphics("bind_vertex_buffer");
    VkBuffer vk_buffer = resources_.get_buffer(buffer);
    if (vk_buffer != VK_NULL_HANDLE) {
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(commands(), 0, 1, &vk_buffer, &offset);
    }
}

void VulkanCommandList::bind_vertex_buffers(std::uint32_t first_binding,
                                            std::span<const BufferHandle> buffers,
                                            std::span<const std::uint64_t> offsets) {
    require_graphics("bind_vertex_buffers");
    validate_vertex_buffer_binding(first_binding, buffers.size(), offsets.size());
    std::array<VkBuffer, kMaxVertexBindings> vk_buffers{};
    std::array<VkDeviceSize, kMaxVertexBindings> vk_offsets{};
    for (std::size_t i = 0; i < buffers.size(); ++i) {
        vk_buffers[i] = resources_.get_buffer(buffers[i]);
        if (vk_buffers[i] == VK_NULL_HANDLE) {
            throw std::invalid_argument("bind_vertex_buffers requires live buffer handles");
        }
        vk_offsets[i] = offsets[i];
    }
    vkCmdBindVertexBuffers(commands(), first_binding, static_cast<std::uint32_t>(buffers.size()),
                           vk_buffers.data(), vk_offsets.data());
}

void VulkanCommandList::bind_index_buffer(BufferHandle buffer) {
    require_graphics("bind_index_buffer");
    VkBuffer vk_buffer = resources_.get_buffer(buffer);
    if (vk_buffer != VK_NULL_HANDLE) {
        vkCmdBindIndexBuffer(commands(), vk_buffer, 0, VK_INDEX_TYPE_UINT32);
    }
}

void VulkanCommandList::draw(std::uint32_t vertex_count) {
    require_graphics("draw");
    vkCmdDraw(commands(), vertex_count, 1, 0, 0);
}

void VulkanCommandList::draw_indexed(std::uint32_t index_count, std::uint32_t first_index,
                                     std::uint32_t instance_count, std::uint32_t first_instance) {
    require_graphics("draw_indexed");
    validate_instance_range(instance_count, first_instance);
    vkCmdDrawIndexed(commands(), index_count, instance_count, first_index, 0, first_instance);
}

void VulkanCommandList::draw_indexed_indirect(BufferHandle buffer, std::uint64_t offset,
                                              std::uint32_t draw_count, std::uint32_t stride) {
    require_graphics("draw_indexed_indirect");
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
    VkBuffer vk_buffer = resources_.get_buffer(buffer);
    if (draw_count == 1 || resources_.multi_draw_indirect()) {
        vkCmdDrawIndexedIndirect(commands(), vk_buffer, offset, draw_count,
                                 draw_count == 1 ? kDrawIndexedIndirectCommandSize : stride);
        return;
    }
    for (std::uint32_t draw = 0; draw < draw_count; ++draw) {
        vkCmdDrawIndexedIndirect(commands(), vk_buffer, offset + (std::uint64_t{draw} * stride), 1,
                                 kDrawIndexedIndirectCommandSize);
    }
}

void VulkanCommandList::push_constants(PipelineHandle pipeline, const void* data,
                                       std::uint32_t size) {
    if (const VulkanPipelineRecord* record = pipelines_.find(pipeline)) {
        const VkShaderStageFlags stage_flags =
            record->is_compute ? VK_SHADER_STAGE_COMPUTE_BIT
                               : (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
        vkCmdPushConstants(commands(), record->layout, stage_flags, 0, size, data);
    }
}

namespace {

// The aspect of an image barrier: the depth aspect for a depth image in any state (0036:T002: a
// depth image moved between two read states, such as the shadow map around the fog injection, is
// still a depth image), or for any image moved into or out of the depth-attachment state (the
// original rule, kept for an image whose format is not known); the colour aspect otherwise.
[[nodiscard]] VkImageAspectFlags barrier_aspect(Format format, ResourceState before,
                                                ResourceState after) noexcept {
    const bool depth = format == Format::D32_SFLOAT ||
                       before == ResourceState::DepthAttachmentWrite ||
                       after == ResourceState::DepthAttachmentWrite;
    return depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
}

} // namespace

void VulkanCommandList::record_barriers(std::span<VkImageMemoryBarrier2> images,
                                        std::span<VkBufferMemoryBarrier2> buffers,
                                        std::span<VkMemoryBarrier2> memory) {
    if (queue_ == QueueType::AsyncCompute) {
        const auto restrict = [](auto barriers) {
            for (auto& barrier : barriers) {
                restrict_to_compute_queue(barrier.srcStageMask, barrier.srcAccessMask);
                restrict_to_compute_queue(barrier.dstStageMask, barrier.dstAccessMask);
            }
        };
        restrict(images);
        restrict(buffers);
        restrict(memory);
    }
    cmd_pipeline_barrier2(commands(), images, buffers, memory);
}

void VulkanCommandList::transition_image(ImageHandle image, ResourceState before,
                                         ResourceState after) {
    VkImage vk_image = resources_.get_image(image);
    if (vk_image == VK_NULL_HANDLE) {
        return;
    }
    const VulkanImageRecord* record = resources_.find_image(image);
    const VkImageAspectFlags aspect_mask =
        barrier_aspect(record != nullptr ? record->format : Format::Undefined, before, after);
    // Spec 0009 T006: barrier the whole array at once for image-array
    // resources (array_layers > 1) — this raw primitive transitions the
    // entire image; precise per-layer transitions (e.g. transitioning
    // only the shadow cascade currently being written) are the render
    // graph's job (spec 0009 T008), not this primitive.
    const std::uint32_t array_layers = resources_.get_image_array_layers(image);
    VkImageMemoryBarrier2 barrier = make_image_barrier(vk_image, before, after, aspect_mask);
    barrier.subresourceRange.layerCount = array_layers;
    record_barriers({&barrier, 1}, {}, {});
}

void VulkanCommandList::transition_image(ImageHandle image, const ImageSubresourceRange& range,
                                         ResourceState before, ResourceState after) {
    const VulkanImageRecord* record = resources_.find_image(image);
    if (record == nullptr) {
        throw std::invalid_argument("transition_image: the image is not live");
    }
    if (const char* error =
            image_subresource_range_error(range, record->mip_levels, record->array_layers);
        error != nullptr) {
        throw std::invalid_argument(std::string("transition_image: ") + error);
    }
    // The same aspect rule as the whole-image overload above.
    const VkImageAspectFlags aspect_mask = barrier_aspect(record->format, before, after);
    VkImageMemoryBarrier2 barrier =
        make_image_barrier(record->image, before, after, aspect_mask, range.base_mip,
                           range.mip_count, range.base_layer, range.layer_count);
    record_barriers({&barrier, 1}, {}, {});
}

void VulkanCommandList::barriers(std::span<const ImageBarrier> images,
                                 std::span<const BufferBarrier> buffers,
                                 std::span<const AliasingBarrier> memory) {
    std::vector<VkMemoryBarrier2> memory_barriers;
    memory_barriers.reserve(memory.size());
    for (const AliasingBarrier& barrier : memory) {
        memory_barriers.push_back(make_memory_barrier(barrier.before, barrier.after));
    }
    std::vector<VkImageMemoryBarrier2> image_barriers;
    image_barriers.reserve(images.size());
    for (const ImageBarrier& barrier : images) {
        const VulkanImageRecord* record = resources_.find_image(barrier.image);
        if (record == nullptr) {
            throw std::invalid_argument("barriers: an image is not live");
        }
        const ImageSubresourceRange& range = barrier.range;
        if (const char* error =
                image_subresource_range_error(range, record->mip_levels, record->array_layers);
            error != nullptr) {
            throw std::invalid_argument(std::string("barriers: ") + error);
        }
        image_barriers.push_back(make_image_barrier(
            record->image, barrier.before, barrier.after,
            barrier_aspect(record->format, barrier.before, barrier.after), range.base_mip,
            range.mip_count, range.base_layer, range.layer_count));
        if (barrier.discard) {
            // The layout change writes the memory, so what used it through another image is in its
            // own scope too: a global barrier of the same batch does not order it.
            VkImageMemoryBarrier2& discarding = image_barriers.back();
            discarding.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            for (const VkMemoryBarrier2& other : memory_barriers) {
                discarding.srcStageMask |= other.srcStageMask;
                discarding.srcAccessMask |= other.srcAccessMask;
            }
        }
    }
    std::vector<VkBufferMemoryBarrier2> buffer_barriers;
    buffer_barriers.reserve(buffers.size());
    for (const BufferBarrier& barrier : buffers) {
        VkBuffer buffer = resources_.get_buffer(barrier.buffer);
        if (buffer == VK_NULL_HANDLE) {
            throw std::invalid_argument("barriers: a buffer is not live");
        }
        buffer_barriers.push_back(make_buffer_barrier(buffer, barrier.before, barrier.after));
    }
    if (!image_barriers.empty() || !buffer_barriers.empty() || !memory_barriers.empty()) {
        record_barriers(image_barriers, buffer_barriers, memory_barriers);
    }
}

void VulkanCommandList::fill_buffer(const BufferRange& range, std::uint32_t value) {
    const VulkanBufferRecord* record = resources_.find_buffer(range.buffer);
    if (record == nullptr) {
        throw std::invalid_argument("fill_buffer: the buffer is not live");
    }
    if (range.size == 0 || range.size % 4 != 0 || range.offset % 4 != 0 ||
        range.offset > record->size || range.size > record->size - range.offset) {
        throw std::invalid_argument("fill_buffer: the range does not fit the buffer");
    }
    vkCmdFillBuffer(commands(), record->buffer, range.offset, range.size, value);
}

void VulkanCommandList::dispatch(std::uint32_t group_count_x, std::uint32_t group_count_y,
                                 std::uint32_t group_count_z) {
    vkCmdDispatch(commands(), group_count_x, group_count_y, group_count_z);
}

void VulkanCommandList::bind_group(PipelineHandle pipeline, std::string_view group,
                                   std::span<const BindGroupResource> resources) {
    const VulkanPipelineRecord* record = pipelines_.find(pipeline);
    const BindGroupLayout* layout = record != nullptr ? record->bindings.find(group) : nullptr;
    const std::string error =
        record == nullptr ? "the pipeline is not live"
        : layout == nullptr
            ? "the pipeline declares no parameter block '" + std::string(group) + "'"
            : validate_bind_group(*layout, resources, resources_);
    if (layout == nullptr || !error.empty()) {
        AURORE_LOG_ERROR("RHI", "bind_group: {}; nothing was bound.", error);
        throw std::invalid_argument("bind_group: " + error);
    }
    const auto index = static_cast<std::size_t>(layout - record->bindings.groups.data());
    const VkDescriptorSet set = sets_.groups.write(
        sets_.arena, *layout, record->group_layouts.at(index), resources, resources_);
    bind_set(*record, layout->set, set);
}

void VulkanCommandList::memory_barrier(ResourceState before, ResourceState after) {
    VkMemoryBarrier2 barrier = make_memory_barrier(before, after);
    record_barriers({}, {}, {&barrier, 1});
}

} // namespace aurore::rhi
