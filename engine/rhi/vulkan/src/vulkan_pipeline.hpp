#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/pipeline.hpp>

#include <cstdint>
#include <unordered_map>

#include "vulkan_common.hpp"

namespace aurore::rhi {

struct VulkanPipelineRecord {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    // spec 0008 T005: distinguishes graphics vs compute pipelines so
    // VulkanCommandList::bind_pipeline() can pick the correct
    // VkPipelineBindPoint - a PipelineHandle is opaque to RHI
    // consumers, but the Vulkan backend still needs this internally.
    bool is_compute = false;
};

class VulkanPipelineManager {
public:
    // `bindless_set_layout` (may be VK_NULL_HANDLE) is wired into every
    // pipeline's layout at set 0, alongside a push constant range for a
    // view-projection matrix + bindless texture index (see .cpp for the
    // exact byte layout). One shared layout is sufficient: M3 has a single
    // global bindless descriptor set (T003). `compute_job_set_layout` (may be
    // VK_NULL_HANDLE; 0024:T001a) is added at set kComputeJobDescriptorSet to
    // every COMPUTE pipeline's layout, behind a non-null set-0 layout, and
    // `pass_input_set_layout` (may be VK_NULL_HANDLE; 0036:T001) at set
    // kPassInputDescriptorSet to every GRAPHICS pipeline's layout the same way.
    explicit VulkanPipelineManager(VkDevice device,
                                   VkDescriptorSetLayout bindless_set_layout = VK_NULL_HANDLE,
                                   VkDescriptorSetLayout compute_job_set_layout = VK_NULL_HANDLE,
                                   VkDescriptorSetLayout pass_input_set_layout = VK_NULL_HANDLE);
    ~VulkanPipelineManager();

    VulkanPipelineManager(const VulkanPipelineManager&) = delete;
    VulkanPipelineManager& operator=(const VulkanPipelineManager&) = delete;
    VulkanPipelineManager(VulkanPipelineManager&& other) noexcept;
    VulkanPipelineManager& operator=(VulkanPipelineManager&& other) noexcept;

    [[nodiscard]] PipelineHandle create_graphics_pipeline(const GraphicsPipelineDesc& desc);
    [[nodiscard]] PipelineHandle create_compute_pipeline(const ComputePipelineDesc& desc);
    void destroy_pipeline(PipelineHandle handle);

    [[nodiscard]] VkPipeline get_pipeline(PipelineHandle handle) const;
    [[nodiscard]] VkPipelineLayout get_pipeline_layout(PipelineHandle handle) const;
    [[nodiscard]] bool is_compute_pipeline(PipelineHandle handle) const;

private:
    [[nodiscard]] VkShaderModule create_shader_module(std::span<const std::uint8_t> spirv);

    VkDevice device_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout bindless_set_layout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout compute_job_set_layout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout pass_input_set_layout_ = VK_NULL_HANDLE;
    std::uint64_t next_pipeline_id_ = 1;
    std::unordered_map<std::uint64_t, VulkanPipelineRecord> pipelines_;
};

} // namespace aurore::rhi
