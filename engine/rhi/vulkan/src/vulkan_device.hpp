#pragma once

#include <aurore/rhi/device.hpp>

#include <memory>

#include "vulkan_barriers.hpp"
#include "vulkan_command_list.hpp"
#include "vulkan_common.hpp"
#include "vulkan_compute_job.hpp"
#include "vulkan_deletion_queue.hpp"
#include "vulkan_descriptors.hpp"
#include "vulkan_device_selection.hpp"
#include "vulkan_frame_context.hpp"
#include "vulkan_instance.hpp"
#include "vulkan_pass_inputs.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_resources.hpp"
#include "vulkan_swapchain.hpp"
#include "vulkan_timings.hpp"

namespace aurore::rhi {

class VulkanDevice final : public Device {
public:
    explicit VulkanDevice(const DeviceDesc& desc);
    ~VulkanDevice() override;

    void wait_idle() override;
    [[nodiscard]] std::span<const GpuPassTiming> gpu_timings() override;
    void resize_swapchain(int width, int height) override;

    BufferHandle create_buffer(const BufferDesc& desc) override;
    void destroy_buffer(BufferHandle buffer) override;

    ImageHandle create_image(const ImageDesc& desc) override;
    void destroy_image(ImageHandle image) override;
    [[nodiscard]] std::optional<std::array<std::uint32_t, 2>>
    read_image_pixel_uint2_sync(ImageHandle image, std::uint32_t x, std::uint32_t y) override;
    [[nodiscard]] std::optional<std::vector<std::uint8_t>>
    read_image_rgba8_sync(ImageHandle image, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                          std::uint32_t height) override;

    PipelineHandle create_graphics_pipeline(const GraphicsPipelineDesc& desc) override;
    PipelineHandle create_compute_pipeline(const ComputePipelineDesc& desc) override;
    void destroy_pipeline(PipelineHandle pipeline) override;

    void upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                            std::size_t size) override;

    Texture create_texture_from_file(const std::filesystem::path& path) override;
    Texture create_texture(const TextureDesc& desc, std::span<const std::byte> pixels) override;
    void destroy_texture(Texture texture) override;

    std::uint32_t create_material(const void* data, std::size_t size) override;
    void update_material(std::uint32_t material_index, const void* data, std::size_t size) override;
    void destroy_material(std::uint32_t material_index) override;
    [[nodiscard]] std::uint32_t free_texture_slots() const noexcept override;
    [[nodiscard]] std::uint32_t free_material_slots() const noexcept override;

    void update_lights(const void* data, std::uint32_t light_count) override;

    void bind_shadow_map_array(ImageHandle image) override;

    [[nodiscard]] ImageHandle shadow_map_image() const override {
        return shadow_map_image_;
    }

    void update_shadow_cascades(const void* data, std::uint32_t cascade_count) override;

    [[nodiscard]] ImageHandle create_sampled_image(const SampledImageDesc& desc,
                                                   std::span<const std::byte> data) override;
    void bind_environment(ImageHandle cube, ImageHandle brdf_lookup) override;
    void update_environment(const void* data, std::size_t size) override;
    void bind_environment_diffuse(BufferHandle buffer, std::size_t offset) override;
    void bind_atmosphere(const AtmosphereImages& images) override;
    void update_atmosphere(const void* data, std::size_t size) override;
    void bind_fog(ImageHandle volume) override;
    void update_fog(const void* data, std::size_t size) override;
    void update_terrain(const void* data, std::size_t size) override;
    void update_vegetation(const void* data, std::size_t size) override;
    bool run_compute_job(const ComputeJobDesc& desc,
                         const std::function<void(CommandList&)>& record) override;

    bool render_frame(const std::function<void(CommandList&)>& record_commands) override;

    [[nodiscard]] const VulkanDeviceInfo& info() const noexcept {
        return device_info_;
    }

    // Narrow accessors backing aurore::rhi::vulkan::native_handles()
    // (spec 0012-editor-shell) - not part of the abstract Device
    // interface, only meaningful to callers that already know they are
    // talking to the Vulkan backend specifically.
    [[nodiscard]] VkInstance instance_handle() const noexcept {
        return instance_.handle();
    }
    [[nodiscard]] VkFormat swapchain_color_format() const noexcept {
        return swapchain_->format();
    }
    [[nodiscard]] std::uint32_t swapchain_image_count() const noexcept {
        return swapchain_->image_count();
    }
    [[nodiscard]] VkImageView image_view_handle(ImageHandle image) const {
        return resources_->get_image_view(image);
    }

private:
    // Shared texture path of create_texture and create_texture_from_file: allocates the bindless
    // slot first (so exhaustion creates no image), uploads, and writes the descriptor. Returns an
    // invalid Texture, with the error logged, on slot exhaustion or an image the backend refuses.
    Texture make_texture(const TextureDesc& desc, const void* pixels, std::size_t size);

    // Creates the always-valid 1 x 1 environment placeholders and writes them to bindings 7 and 8
    // (device init: no frame is in flight yet).
    void create_environment_placeholders();
    // Rewrites bindings 7 and 8 from the requested images, falling back to the placeholders. Only
    // called with every frame in flight finished (render_frame).
    void apply_environment_binding();
    // The atmosphere twins (0035:T001): three 1 x 1 2D placeholders and one 1 x 1 x 2 3D
    // placeholder written to bindings 10 to 13 at init, and the frame-start rewrite.
    void create_atmosphere_placeholders();
    void apply_atmosphere_binding();
    // The fog volume's frame-start rewrite (0036:T002); its placeholder is the atmosphere's 3D one.
    void apply_fog_binding();

    void ensure_readback(std::size_t bytes);
    void destroy_readback() noexcept;
    void readback_sync(VkImage image, ResourceState resting, std::uint32_t x, std::uint32_t y,
                       std::uint32_t width, std::uint32_t height, std::span<std::byte> destination);

    VulkanInstance instance_;
    VulkanDeviceInfo device_info_{};
    std::unique_ptr<VulkanSwapchain> swapchain_;
    std::unique_ptr<VulkanFrameContext> frame_context_;
    std::unique_ptr<VulkanTimings> timings_;
    std::unique_ptr<VulkanResourceManager> resources_;
    std::unique_ptr<VulkanBindlessDescriptors> bindless_;
    // The compute-job set layout and private submission objects (0024:T001a). Declared before
    // pipelines_ (whose compute layouts carry the set layout) and destroyed after it.
    std::unique_ptr<VulkanComputeJobs> compute_jobs_;
    std::unique_ptr<VulkanPassInputs> pass_inputs_; // 0036:T001
    std::unique_ptr<VulkanPipelineManager> pipelines_;
    // The engine's single, permanently-allocated shadow map depth image
    // array (spec 0009 T009) - created at device-init time, destroyed
    // in ~VulkanDevice() before resources_.reset().
    ImageHandle shadow_map_image_{};
    // The 1 x 1 images bindings 7 and 8 hold until an environment is bound (ADR-0023 section 4),
    // and the request/dirty state of the environment bindings. Destroyed in ~VulkanDevice().
    ImageHandle environment_placeholder_cube_{};
    ImageHandle environment_placeholder_brdf_{};
    EnvironmentBindingState environment_binding_{};
    // The buffer bind_environment_diffuse() made the source of the record's diffuse coefficients
    // (0035:T002b; null = the CPU's), resolved to a VkBuffer at each frame start.
    // Clears the diffuse source; when one was bound, the whole CPU record is copied again.
    void unbind_environment_diffuse() noexcept;
    BufferHandle environment_diffuse_buffer_{};
    std::size_t environment_diffuse_offset_ = 0;
    // The placeholders of bindings 10 to 13 in AtmosphereBindingState order, and the request.
    std::array<ImageHandle, AtmosphereBindingState::kCount> atmosphere_placeholders_{};
    AtmosphereBindingState atmosphere_binding_{};
    FogBindingState fog_binding_{};
    VkBuffer readback_buffer_ = VK_NULL_HANDLE;
    VkDeviceSize readback_capacity_ = 0;
    VmaAllocation readback_allocation_ = VK_NULL_HANDLE;
    VmaAllocationInfo readback_allocation_info_{};
    VkCommandPool readback_command_pool_ = VK_NULL_HANDLE;
    VkCommandBuffer readback_command_buffer_ = VK_NULL_HANDLE;
    VkFence readback_fence_ = VK_NULL_HANDLE;
    bool recording_frame_ = false;
    // True while run_compute_job's callback records: a job is not re-entrant and no frame may
    // start inside it.
    bool in_compute_job_ = false;
    // Declared last (after resources_/bindless_/pipelines_) so it is
    // destroyed FIRST during ~VulkanDevice() (reverse declaration
    // order). By the time member destruction runs, wait_idle() has
    // already been called (it flushes deletion_queue_ unconditionally,
    // see wait_idle()), so deletion_queue_ is empty here regardless —
    // this ordering is just defense-in-depth against use-after-free if
    // that invariant is ever broken.
    std::unique_ptr<DeferredDeletionQueue> deletion_queue_;
    bool swapchain_needs_recreation_ = false;
    int current_width_ = 0;
    int current_height_ = 0;
};

} // namespace aurore::rhi
