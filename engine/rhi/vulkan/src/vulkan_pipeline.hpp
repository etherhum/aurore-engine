#pragma once

#include "vulkan_common.hpp"

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/pipeline.hpp>

#include <cstdint>
#include <unordered_map>

namespace aurore::rhi {

struct VulkanPipelineRecord {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
};

class VulkanPipelineManager {
public:
    explicit VulkanPipelineManager(VkDevice device);
    ~VulkanPipelineManager();

    VulkanPipelineManager(const VulkanPipelineManager&) = delete;
    VulkanPipelineManager& operator=(const VulkanPipelineManager&) = delete;
    VulkanPipelineManager(VulkanPipelineManager&& other) noexcept;
    VulkanPipelineManager& operator=(VulkanPipelineManager&& other) noexcept;

    [[nodiscard]] PipelineHandle create_graphics_pipeline(const GraphicsPipelineDesc& desc);
    void destroy_pipeline(PipelineHandle handle);

    [[nodiscard]] VkPipeline get_pipeline(PipelineHandle handle) const;
    [[nodiscard]] VkPipelineLayout get_pipeline_layout(PipelineHandle handle) const;

private:
    [[nodiscard]] VkShaderModule create_shader_module(std::span<const std::uint8_t> spirv);

    VkDevice device_ = VK_NULL_HANDLE;
    std::uint64_t next_pipeline_id_ = 1;
    std::unordered_map<std::uint64_t, VulkanPipelineRecord> pipelines_;
};

} // namespace aurore::rhi
