#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/pipeline.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "vulkan_common.hpp"

namespace aurore::rhi {

struct VulkanPipelineRecord {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    bool is_compute = false;
    // What the shaders declare, and the set layout of each block in the same order.
    ShaderBindings bindings;
    std::vector<VkDescriptorSetLayout> group_layouts;
};

class VulkanPipelineManager {
public:
    // `bindless_layout` is the set layout of the device's bindless table, used at the set where a
    // shader declares the table.
    VulkanPipelineManager(VkDevice device, VkDescriptorSetLayout bindless_layout);
    ~VulkanPipelineManager();

    VulkanPipelineManager(const VulkanPipelineManager&) = delete;
    VulkanPipelineManager& operator=(const VulkanPipelineManager&) = delete;
    VulkanPipelineManager(VulkanPipelineManager&&) = delete;
    VulkanPipelineManager& operator=(VulkanPipelineManager&&) = delete;

    // Both throw std::invalid_argument for a shader of another stage or format, or bindings the
    // stages cannot share (add_stage_bindings).
    [[nodiscard]] PipelineHandle create_graphics_pipeline(const GraphicsPipelineDesc& desc);
    [[nodiscard]] PipelineHandle create_compute_pipeline(const ComputePipelineDesc& desc);
    void destroy_pipeline(PipelineHandle handle);

    // nullptr for a pipeline that is not live.
    [[nodiscard]] const VulkanPipelineRecord* find(PipelineHandle handle) const;

private:
    [[nodiscard]] VkShaderModule create_shader_module(const ShaderBlob& code);

    // Creates `record`'s group layouts and pipeline layout from its bindings.
    void create_layout(VulkanPipelineRecord& record, std::uint32_t push_constant_size) const;
    void destroy(const VulkanPipelineRecord& record) const noexcept;

    VkDevice device_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout bindless_layout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout empty_set_layout_ = VK_NULL_HANDLE; // the sets a pipeline leaves unused
    std::uint64_t next_pipeline_id_ = 1;
    std::unordered_map<std::uint64_t, VulkanPipelineRecord> pipelines_;
};

} // namespace aurore::rhi
