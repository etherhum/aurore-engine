#pragma once

#include "vulkan_barriers.hpp"
#include "vulkan_command_list.hpp"
#include "vulkan_common.hpp"
#include "vulkan_descriptors.hpp"
#include "vulkan_device_selection.hpp"
#include "vulkan_frame_context.hpp"
#include "vulkan_instance.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_resources.hpp"
#include "vulkan_swapchain.hpp"

#include <aurore/rhi/device.hpp>

#include <memory>

namespace aurore::rhi {

class VulkanDevice final : public Device {
public:
    explicit VulkanDevice(const DeviceDesc& desc);
    ~VulkanDevice() override;

    void wait_idle() override;
    void resize_swapchain(int width, int height) override;

    BufferHandle create_buffer(const BufferDesc& desc) override;
    void destroy_buffer(BufferHandle buffer) override;

    ImageHandle create_image(const ImageDesc& desc) override;
    void destroy_image(ImageHandle image) override;

    PipelineHandle create_graphics_pipeline(const GraphicsPipelineDesc& desc) override;
    void destroy_pipeline(PipelineHandle pipeline) override;

    void upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                            std::size_t size) override;

    Texture create_texture_from_file(const std::filesystem::path& path) override;
    void destroy_texture(Texture texture) override;

    bool render_frame(const std::function<void(CommandList&)>& record_commands) override;

    [[nodiscard]] const VulkanDeviceInfo& info() const noexcept { return device_info_; }

private:
    VulkanInstance instance_;
    VulkanDeviceInfo device_info_{};
    std::unique_ptr<VulkanSwapchain> swapchain_;
    std::unique_ptr<VulkanFrameContext> frame_context_;
    std::unique_ptr<VulkanResourceManager> resources_;
    std::unique_ptr<VulkanBindlessDescriptors> bindless_;
    std::unique_ptr<VulkanPipelineManager> pipelines_;
    bool swapchain_needs_recreation_ = false;
    int current_width_ = 0;
    int current_height_ = 0;
};

} // namespace aurore::rhi
