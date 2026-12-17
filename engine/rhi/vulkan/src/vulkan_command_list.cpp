#include "vulkan_command_list.hpp"

#include <array>
#include <stdexcept>

#include "vulkan_barriers.hpp"
#include "vulkan_compute_job.hpp"
#include "vulkan_pass_inputs.hpp"
#include "vulkan_timings.hpp"
#include "vulkan_vertex_input.hpp"

namespace aurore::rhi {

VulkanCommandList::VulkanCommandList(VkCommandBuffer cmd, VkImage swapchain_image,
                                     VkImageView swapchain_image_view, VkExtent2D extent,
                                     VulkanResourceManager& resources,
                                     VulkanPipelineManager& pipelines, VkDescriptorSet bindless_set,
                                     VkDescriptorSet compute_job_set,
                                     VulkanComputeJobs* frame_compute, std::uint32_t frame_slot,
                                     VulkanPassInputs* frame_pass_inputs, VulkanTimings* timings)
    : cmd_(cmd), swapchain_image_(swapchain_image), swapchain_image_view_(swapchain_image_view),
      extent_(extent), resources_(resources), pipelines_(pipelines), bindless_set_(bindless_set),
      compute_job_set_(compute_job_set), frame_compute_(frame_compute), frame_slot_(frame_slot),
      frame_pass_inputs_(frame_pass_inputs), timings_(timings) {}

void VulkanCommandList::begin_label(std::string_view name) {
    if (timings_) {
        timings_->begin_label(cmd_, name);
    }
}

void VulkanCommandList::end_label() noexcept {
    if (timings_) {
        timings_->end_label(cmd_);
    }
}

void VulkanCommandList::reject_in_compute_job(const char* command) const {
    if (compute_job_set_ != VK_NULL_HANDLE) {
        throw std::logic_error(std::string("a compute job cannot record ") + command);
    }
}

void VulkanCommandList::transition_swapchain_image(SwapchainImageBarrier barrier) {
    reject_in_compute_job("transition_swapchain_image");
    const VkImageMemoryBarrier2 img_barrier =
        make_image_barrier(swapchain_image_, barrier.before, barrier.after);
    cmd_pipeline_barrier2(cmd_, {&img_barrier, 1});
}

void VulkanCommandList::begin_rendering(const float clear_color[4], ImageHandle depth_image,
                                        float clear_depth) {
    reject_in_compute_job("begin_rendering");
    VkClearValue clear_value{};
    clear_value.color = {{clear_color[0], clear_color[1], clear_color[2], clear_color[3]}};

    VkRenderingAttachmentInfo color_attachment{};
    color_attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color_attachment.imageView = swapchain_image_view_;
    color_attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color_attachment.clearValue = clear_value;

    VkRenderingAttachmentInfo depth_attachment{};
    const bool has_depth = depth_image.valid();
    if (has_depth) {
        depth_attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depth_attachment.imageView = resources_.get_image_view(depth_image);
        depth_attachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth_attachment.clearValue.depthStencil = {clear_depth, 0};
    }

    VkRenderingInfo rendering_info{};
    rendering_info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering_info.renderArea.offset = {0, 0};
    rendering_info.renderArea.extent = extent_;
    rendering_info.layerCount = 1;
    rendering_info.colorAttachmentCount = 1;
    rendering_info.pColorAttachments = &color_attachment;
    rendering_info.pDepthAttachment = has_depth ? &depth_attachment : nullptr;

    vkCmdBeginRendering(cmd_, &rendering_info);

    // Set dynamic viewport and scissor to cover the entire render area
    VkViewport viewport{};
    viewport.x = 0.0F;
    viewport.y = 0.0F;
    viewport.width = static_cast<float>(extent_.width);
    viewport.height = static_cast<float>(extent_.height);
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;
    vkCmdSetViewport(cmd_, 0, 1, &viewport);

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = extent_;
    vkCmdSetScissor(cmd_, 0, 1, &scissor);
}

void VulkanCommandList::end_rendering() {
    reject_in_compute_job("end_rendering");
    vkCmdEndRendering(cmd_);
}

void VulkanCommandList::begin_offscreen_rendering(const OffscreenRenderingDesc& desc) {
    reject_in_compute_job("begin_offscreen_rendering");
    const bool has_auxiliary = desc.auxiliary_color_image.valid();
    VkImageView auxiliary_view = VK_NULL_HANDLE;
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
        auxiliary_view = auxiliary->view;
    }

    std::array<VkRenderingAttachmentInfo, 2> color_attachments{};
    auto& color_attachment = color_attachments[0];
    color_attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color_attachment.imageView = resources_.get_image_view(desc.color_image);
    color_attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    for (std::size_t i = 0; i < desc.clear_color.size(); ++i) {
        color_attachment.clearValue.color.float32[i] = desc.clear_color[i];
    }

    if (has_auxiliary) {
        auto& auxiliary_attachment = color_attachments[1];
        auxiliary_attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        auxiliary_attachment.imageView = auxiliary_view;
        auxiliary_attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        auxiliary_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        auxiliary_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        for (std::size_t i = 0; i < desc.auxiliary_clear_color.size(); ++i) {
            auxiliary_attachment.clearValue.color.uint32[i] = desc.auxiliary_clear_color[i];
        }
    }

    VkRenderingAttachmentInfo depth_attachment{};
    const bool has_depth = desc.depth_image.valid();
    if (has_depth) {
        depth_attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depth_attachment.imageView = resources_.get_image_view(desc.depth_image);
        depth_attachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth_attachment.clearValue.depthStencil = {desc.clear_depth, 0};
    }

    const VkExtent2D extent = resources_.get_image_extent(desc.color_image);

    VkRenderingInfo rendering_info{};
    rendering_info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering_info.renderArea.offset = {0, 0};
    rendering_info.renderArea.extent = extent;
    rendering_info.layerCount = 1;
    rendering_info.colorAttachmentCount = has_auxiliary ? 2U : 1U;
    rendering_info.pColorAttachments = color_attachments.data();
    rendering_info.pDepthAttachment = has_depth ? &depth_attachment : nullptr;

    vkCmdBeginRendering(cmd_, &rendering_info);

    VkViewport viewport{};
    viewport.x = 0.0F;
    viewport.y = 0.0F;
    viewport.width = static_cast<float>(extent.width);
    viewport.height = static_cast<float>(extent.height);
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;
    vkCmdSetViewport(cmd_, 0, 1, &viewport);

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = extent;
    vkCmdSetScissor(cmd_, 0, 1, &scissor);
}

void VulkanCommandList::begin_shadow_rendering(ImageHandle depth_array_image, std::uint32_t layer,
                                               std::uint32_t resolution, float clear_depth) {
    reject_in_compute_job("begin_shadow_rendering");
    VkImageView layer_view = resources_.get_image_layer_view(depth_array_image, layer);

    VkRenderingAttachmentInfo depth_attachment{};
    depth_attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth_attachment.imageView = layer_view;
    depth_attachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth_attachment.clearValue.depthStencil = {clear_depth, 0};

    VkRenderingInfo rendering_info{};
    rendering_info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering_info.renderArea.offset = {0, 0};
    rendering_info.renderArea.extent = {resolution, resolution};
    rendering_info.layerCount = 1;
    rendering_info.colorAttachmentCount = 0;
    rendering_info.pColorAttachments = nullptr;
    rendering_info.pDepthAttachment = &depth_attachment;

    vkCmdBeginRendering(cmd_, &rendering_info);

    VkViewport viewport{};
    viewport.x = 0.0F;
    viewport.y = 0.0F;
    viewport.width = static_cast<float>(resolution);
    viewport.height = static_cast<float>(resolution);
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;
    vkCmdSetViewport(cmd_, 0, 1, &viewport);

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = {resolution, resolution};
    vkCmdSetScissor(cmd_, 0, 1, &scissor);
}

void VulkanCommandList::bind_pipeline(PipelineHandle pipeline) {
    if (compute_job_set_ != VK_NULL_HANDLE && !pipelines_.is_compute_pipeline(pipeline)) {
        throw std::logic_error("a compute job can only bind compute pipelines");
    }
    VkPipeline vk_pipeline = pipelines_.get_pipeline(pipeline);
    const VkPipelineBindPoint bind_point = pipelines_.is_compute_pipeline(pipeline)
                                               ? VK_PIPELINE_BIND_POINT_COMPUTE
                                               : VK_PIPELINE_BIND_POINT_GRAPHICS;
    if (vk_pipeline != VK_NULL_HANDLE) {
        vkCmdBindPipeline(cmd_, bind_point, vk_pipeline);
    }

    // Bind the single global bindless descriptor set (T003) at set 0.
    // Every pipeline layout includes this set layout (vulkan_pipeline.cpp),
    // so this is safe even for pipelines whose shaders don't sample it
    // (e.g. the M2 triangle demo). Compute pipelines (spec 0008 T005)
    // reuse this exact same set-0 layout too, per plan.md's
    // "Architecture approval gate".
    if (bindless_set_ != VK_NULL_HANDLE) {
        VkPipelineLayout layout = pipelines_.get_pipeline_layout(pipeline);
        if (layout != VK_NULL_HANDLE) {
            vkCmdBindDescriptorSets(cmd_, bind_point, layout, 0, 1, &bindless_set_, 0, nullptr);
        }
    }

    // The compute-job set (0024:T001a): only a running Device::run_compute_job has one, and only a
    // compute pipeline's layout declares it.
    if (compute_job_set_ != VK_NULL_HANDLE && bind_point == VK_PIPELINE_BIND_POINT_COMPUTE) {
        VkPipelineLayout layout = pipelines_.get_pipeline_layout(pipeline);
        if (layout != VK_NULL_HANDLE) {
            vkCmdBindDescriptorSets(cmd_, bind_point, layout, kComputeJobDescriptorSet, 1,
                                    &compute_job_set_, 0, nullptr);
        }
    }
}

void VulkanCommandList::bind_vertex_buffer(BufferHandle buffer) {
    reject_in_compute_job("bind_vertex_buffer");
    VkBuffer vk_buffer = resources_.get_buffer(buffer);
    if (vk_buffer != VK_NULL_HANDLE) {
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &vk_buffer, &offset);
    }
}

void VulkanCommandList::bind_vertex_buffers(std::uint32_t first_binding,
                                            std::span<const BufferHandle> buffers,
                                            std::span<const std::uint64_t> offsets) {
    reject_in_compute_job("bind_vertex_buffers");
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
    vkCmdBindVertexBuffers(cmd_, first_binding, static_cast<std::uint32_t>(buffers.size()),
                           vk_buffers.data(), vk_offsets.data());
}

void VulkanCommandList::bind_index_buffer(BufferHandle buffer) {
    reject_in_compute_job("bind_index_buffer");
    VkBuffer vk_buffer = resources_.get_buffer(buffer);
    if (vk_buffer != VK_NULL_HANDLE) {
        vkCmdBindIndexBuffer(cmd_, vk_buffer, 0, VK_INDEX_TYPE_UINT32);
    }
}

void VulkanCommandList::draw(std::uint32_t vertex_count) {
    reject_in_compute_job("draw");
    vkCmdDraw(cmd_, vertex_count, 1, 0, 0);
}

void VulkanCommandList::draw_indexed(std::uint32_t index_count, std::uint32_t first_index,
                                     std::uint32_t instance_count, std::uint32_t first_instance) {
    reject_in_compute_job("draw_indexed");
    validate_instance_range(instance_count, first_instance);
    vkCmdDrawIndexed(cmd_, index_count, instance_count, first_index, 0, first_instance);
}

void VulkanCommandList::draw_indexed_indirect(BufferHandle buffer, std::uint64_t offset,
                                              std::uint32_t draw_count, std::uint32_t stride) {
    reject_in_compute_job("draw_indexed_indirect");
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
        vkCmdDrawIndexedIndirect(cmd_, vk_buffer, offset, draw_count,
                                 draw_count == 1 ? kDrawIndexedIndirectCommandSize : stride);
        return;
    }
    for (std::uint32_t draw = 0; draw < draw_count; ++draw) {
        vkCmdDrawIndexedIndirect(cmd_, vk_buffer, offset + (std::uint64_t{draw} * stride), 1,
                                 kDrawIndexedIndirectCommandSize);
    }
}

void VulkanCommandList::push_constants(PipelineHandle pipeline, const void* data,
                                       std::uint32_t size) {
    VkPipelineLayout layout = pipelines_.get_pipeline_layout(pipeline);
    if (layout != VK_NULL_HANDLE) {
        const VkShaderStageFlags stage_flags =
            pipelines_.is_compute_pipeline(pipeline)
                ? VK_SHADER_STAGE_COMPUTE_BIT
                : (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
        vkCmdPushConstants(cmd_, layout, stage_flags, 0, size, data);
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
    cmd_pipeline_barrier2(cmd_, {&barrier, 1});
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
    const VkImageMemoryBarrier2 barrier =
        make_image_barrier(record->image, before, after, aspect_mask, range.base_mip,
                           range.mip_count, range.base_layer, range.layer_count);
    cmd_pipeline_barrier2(cmd_, {&barrier, 1});
}

void VulkanCommandList::dispatch(std::uint32_t group_count_x, std::uint32_t group_count_y,
                                 std::uint32_t group_count_z) {
    vkCmdDispatch(cmd_, group_count_x, group_count_y, group_count_z);
}

void VulkanCommandList::bind_compute_resources(PipelineHandle compute_pipeline,
                                               const ComputeJobDesc& resources) {
    if (compute_job_set_ != VK_NULL_HANDLE || frame_compute_ == nullptr) {
        throw std::logic_error("bind_compute_resources is only available inside render_frame (a "
                               "compute job's set is fixed by its ComputeJobDesc)");
    }
    const VkPipelineLayout layout = pipelines_.get_pipeline_layout(compute_pipeline);
    if (!pipelines_.is_compute_pipeline(compute_pipeline) || layout == VK_NULL_HANDLE) {
        AURORE_LOG_ERROR("RHI", "bind_compute_resources: the pipeline is not a live compute "
                                "pipeline; nothing was bound.");
        throw std::invalid_argument("bind_compute_resources: not a live compute pipeline");
    }
    if (const char* error = validate_compute_resources(resources, resources_); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "bind_compute_resources: {}; nothing was bound.", error);
        throw std::invalid_argument(std::string("bind_compute_resources: ") + error);
    }
    frame_compute_->bind_in_frame(cmd_, layout, frame_slot_, resources, resources_);
}

void VulkanCommandList::bind_pass_inputs(PipelineHandle graphics_pipeline,
                                         const PassInputs& inputs) {
    reject_in_compute_job("bind_pass_inputs");
    if (frame_pass_inputs_ == nullptr) {
        throw std::logic_error("bind_pass_inputs is only available inside render_frame");
    }
    const VkPipelineLayout layout = pipelines_.get_pipeline_layout(graphics_pipeline);
    if (pipelines_.is_compute_pipeline(graphics_pipeline) || layout == VK_NULL_HANDLE) {
        AURORE_LOG_ERROR("RHI", "bind_pass_inputs: the pipeline is not a live graphics pipeline; "
                                "nothing was bound.");
        throw std::invalid_argument("bind_pass_inputs: not a live graphics pipeline");
    }
    if (const char* error = validate_pass_inputs(inputs, resources_); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "bind_pass_inputs: {}; nothing was bound.", error);
        throw std::invalid_argument(std::string("bind_pass_inputs: ") + error);
    }
    frame_pass_inputs_->bind_in_frame(cmd_, layout, frame_slot_, inputs, resources_);
}

void VulkanCommandList::memory_barrier(ResourceState before, ResourceState after) {
    const VkMemoryBarrier2 barrier = make_memory_barrier(before, after);
    cmd_pipeline_barrier2(cmd_, {}, {}, {&barrier, 1});
}

} // namespace aurore::rhi
