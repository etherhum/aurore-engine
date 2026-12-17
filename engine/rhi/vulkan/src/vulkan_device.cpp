#include "vulkan_device.hpp"

#include <aurore/core/utf8.hpp>

#include <cstring>
#include <limits>
#include <stb_image.h>

#include "vulkan_readback.hpp"

namespace aurore::rhi {

static_assert(VulkanFrameContext::kMaxFramesInFlight <= VulkanBindlessDescriptors::kUploadSlotCount,
              "every frame in flight needs its own light/cascade staging buffer");

std::unique_ptr<Device> Device::create(const DeviceDesc& desc) {
    return std::make_unique<VulkanDevice>(desc);
}

VulkanDevice::VulkanDevice(const DeviceDesc& desc)
    : instance_(desc.enable_validation), current_width_(desc.width), current_height_(desc.height) {
    // 1. If a native window handle is provided, create a temporary surface to check queue
    // presentation support
    VkSurfaceKHR temp_surface = VK_NULL_HANDLE;
    if (desc.native_window_handle != nullptr) {
        VkWin32SurfaceCreateInfoKHR surface_create_info{};
        surface_create_info.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
        surface_create_info.hwnd = static_cast<HWND>(desc.native_window_handle);
        surface_create_info.hinstance = GetModuleHandleW(nullptr);
        VK_CHECK(vkCreateWin32SurfaceKHR(instance_.handle(), &surface_create_info, nullptr,
                                         &temp_surface));
    }

    // 2. Select physical device & create logical device + queue
    device_info_ = VulkanDeviceSelection::create_device(instance_.handle(), temp_surface);

    if (temp_surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_.handle(), temp_surface, nullptr);
    }

    // 3. Create Swapchain
    if (desc.native_window_handle != nullptr) {
        swapchain_ = std::make_unique<VulkanSwapchain>(
            instance_.handle(), device_info_.physical_device, device_info_.device,
            desc.native_window_handle, desc.width, desc.height);
    }

    // 4. Create Frame Context (per-frame synchronization)
    frame_context_ =
        std::make_unique<VulkanFrameContext>(device_info_.device, device_info_.queue_family_index);
    timings_ = std::make_unique<VulkanTimings>(instance_.handle(), device_info_);

    // 5. Create Resource Manager (VMA-backed)
    resources_ = std::make_unique<VulkanResourceManager>(
        instance_.handle(), device_info_.physical_device, device_info_.device,
        device_info_.max_sampler_anisotropy);
    resources_->set_multi_draw_indirect(device_info_.multi_draw_indirect);

    // 6. Create the global bindless descriptor set (T003, R4), extended
    // by spec 0006 T005 with a material parameter storage buffer (needs
    // resources_'s VmaAllocator, hence created after step 5).
    bindless_ =
        std::make_unique<VulkanBindlessDescriptors>(device_info_.device, resources_->allocator());

    // 7. Create the compute-job layout (set 1) and the Pipeline Manager (pipeline layouts include
    // the bindless descriptor set layout, and every compute layout the job set layout, see
    // vulkan_pipeline.cpp).
    compute_jobs_ =
        std::make_unique<VulkanComputeJobs>(device_info_.device, device_info_.queue_family_index);
    // The pass-input set of every graphics layout (0036:T001).
    pass_inputs_ = std::make_unique<VulkanPassInputs>(device_info_.device);
    pipelines_ = std::make_unique<VulkanPipelineManager>(
        device_info_.device, bindless_->layout(), compute_jobs_->layout(), pass_inputs_->layout());

    // 7.5. Create the engine's single shadow map depth image array
    // (spec 0009 T009) and bind it to kShadowMapArrayDescriptorBinding
    // immediately — needs resources_ (step 5) and bindless_ (step 6).
    // Sized via VulkanBindlessDescriptors::kCascadeCount/
    // kShadowMapResolution, the same constants that class used to size
    // the shadow cascade storage buffer above, so the image array and
    // its per-cascade data buffer always agree on capacity.
    {
        ImageDesc shadow_map_desc{};
        shadow_map_desc.width = VulkanBindlessDescriptors::kShadowMapResolution;
        shadow_map_desc.height = VulkanBindlessDescriptors::kShadowMapResolution;
        shadow_map_desc.format = Format::D32_SFLOAT;
        shadow_map_desc.usage = ImageUsage::DepthStencilAttachment | ImageUsage::Sampled;
        shadow_map_desc.memory = MemoryUsage::GpuOnly;
        shadow_map_desc.array_layers = VulkanBindlessDescriptors::kCascadeCount;
        shadow_map_image_ = resources_->create_image(shadow_map_desc);
        bindless_->write_shadow_map_array(resources_->get_image_view(shadow_map_image_));

        AURORE_LOG_INFO("RHI", "Shadow map depth image array created ({} layers, {}x{}) and bound.",
                        VulkanBindlessDescriptors::kCascadeCount,
                        VulkanBindlessDescriptors::kShadowMapResolution,
                        VulkanBindlessDescriptors::kShadowMapResolution);
    }

    // 7.6. The environment placeholders (0024:T001): bindings 7 and 8 are always valid, so a scene
    // without an environment and the samples that never bind one read a defined (black, unused)
    // cube and lookup. Needs resources_ and bindless_.
    create_environment_placeholders();
    // 7.7. The atmosphere placeholders (0035:T001): bindings 10 to 13 are always valid likewise.
    create_atmosphere_placeholders();

    // 8. Create the deferred-deletion queue (spec 0004, resolves
    // TD-0002). frames_to_wait = kMaxFramesInFlight: by the time a
    // resource's eligible frame is reached, every frame slot that
    // could still have a command buffer referencing it has already
    // had its in-flight fence waited on (see advance_frame_and_flush()
    // call site in render_frame()).
    deletion_queue_ =
        std::make_unique<DeferredDeletionQueue>(VulkanFrameContext::kMaxFramesInFlight);

    AURORE_LOG_INFO("RHI", "VulkanDevice successfully initialized.");
}

VulkanDevice::~VulkanDevice() {
    wait_idle();
    destroy_readback();

    pipelines_.reset();
    pass_inputs_.reset();
    compute_jobs_.reset();
    bindless_.reset();
    if (resources_) {
        for (const ImageHandle placeholder :
             {environment_placeholder_cube_, environment_placeholder_brdf_}) {
            if (placeholder.valid()) {
                resources_->destroy_image(placeholder);
            }
        }
        environment_placeholder_cube_ = ImageHandle{};
        environment_placeholder_brdf_ = ImageHandle{};
        for (ImageHandle& placeholder : atmosphere_placeholders_) {
            if (placeholder.valid()) {
                resources_->destroy_image(placeholder);
            }
            placeholder = ImageHandle{};
        }
    }
    if (resources_ && shadow_map_image_.valid()) {
        resources_->destroy_image(shadow_map_image_);
        shadow_map_image_ = ImageHandle{};
    }
    resources_.reset();
    timings_.reset();
    frame_context_.reset();
    swapchain_.reset();

    if (device_info_.device != VK_NULL_HANDLE) {
        vkDestroyDevice(device_info_.device, nullptr);
        device_info_.device = VK_NULL_HANDLE;
        AURORE_LOG_INFO("RHI", "Vulkan logical device destroyed.");
    }
}

void VulkanDevice::wait_idle() {
    if (device_info_.device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_info_.device);
        // No GPU work is in flight anymore at this point, so it is
        // safe to run every remaining scheduled destruction
        // unconditionally (spec 0004 R5) instead of waiting for their
        // eligible frame.
        deletion_queue_->flush_all();
    }
}

void VulkanDevice::resize_swapchain(int width, int height) {
    current_width_ = width;
    current_height_ = height;
    if (swapchain_ && width > 0 && height > 0) {
        // A deferred recreation (zero-extent surface) keeps the retry request alive.
        swapchain_needs_recreation_ = !swapchain_->recreate(width, height);
    }
}

BufferHandle VulkanDevice::create_buffer(const BufferDesc& desc) {
    return resources_->create_buffer(desc);
}

void VulkanDevice::destroy_buffer(BufferHandle buffer) {
    // Rerouted through the deferred-deletion queue (spec 0004, resolves
    // TD-0002): the buffer may still be referenced by an in-flight
    // command buffer, so it must not be destroyed immediately. Retiring it first makes every later
    // compute bind refuse the handle (find_buffer skips it, 0035:T001).
    resources_->retire_buffer(buffer);
    // A bound diffuse source unbinds: no later frame copies from it (0035:T002b).
    if (buffer.valid() && buffer == environment_diffuse_buffer_) {
        unbind_environment_diffuse();
    }
    deletion_queue_->schedule(
        [resources = resources_.get(), buffer]() { resources->destroy_buffer(buffer); });
}

ImageHandle VulkanDevice::create_image(const ImageDesc& desc) {
    return resources_->create_image(desc);
}

void VulkanDevice::create_environment_placeholders() {
    // One black texel per face / for the lookup: has_environment = 0 keeps shaders away from them.
    const std::array<std::byte, kSampledImageTexelBytes * kCubeFaceCount> zeros{};
    SampledImageDesc cube_desc{};
    cube_desc.width = 1;
    cube_desc.height = 1;
    cube_desc.array_layers = kCubeFaceCount;
    cube_desc.cube = true;
    SampledImageDesc brdf_desc{};
    brdf_desc.width = 1;
    brdf_desc.height = 1;
    environment_placeholder_cube_ = resources_->create_sampled_image(
        cube_desc, zeros.data(), zeros.size(), device_info_.graphics_queue,
        device_info_.queue_family_index);
    environment_placeholder_brdf_ = resources_->create_sampled_image(
        brdf_desc, zeros.data(), kSampledImageTexelBytes, device_info_.graphics_queue,
        device_info_.queue_family_index);
    if (!environment_placeholder_cube_.valid() || !environment_placeholder_brdf_.valid()) {
        AURORE_LOG_FATAL(
            "RHI", "The device cannot create the R16G16B16A16_SFLOAT environment placeholders.");
        throw std::runtime_error("aurore::rhi: environment placeholders unsupported");
    }
    bindless_->write_environment_images(resources_->get_image_view(environment_placeholder_cube_),
                                        resources_->get_image_view(environment_placeholder_brdf_),
                                        resources_->environment_sampler());
    AURORE_LOG_INFO("RHI", "Environment placeholders created and bound (bindings {}, {}, {}).",
                    kEnvironmentSpecularDescriptorBinding, kEnvironmentBrdfLookupDescriptorBinding,
                    kEnvironmentParamsDescriptorBinding);
}

void VulkanDevice::apply_environment_binding() {
    // A requested image that is no longer live (find_image skips retired ones) falls back to its
    // placeholder, exactly as if it had been destroyed before this frame.
    const auto view_or_placeholder = [this](ImageHandle requested, ImageHandle placeholder) {
        const VulkanImageRecord* record =
            requested.valid() ? resources_->find_image(requested) : nullptr;
        return resources_->get_image_view(record != nullptr ? requested : placeholder);
    };
    bindless_->write_environment_images(
        view_or_placeholder(environment_binding_.cube(), environment_placeholder_cube_),
        view_or_placeholder(environment_binding_.brdf_lookup(), environment_placeholder_brdf_),
        resources_->environment_sampler());
    environment_binding_.mark_applied();
}

void VulkanDevice::create_atmosphere_placeholders() {
    // One black texel each: a scene without a sky never reads them meaningfully (0035:T001a adds
    // the record that tells shaders whether an atmosphere exists).
    const std::array<std::byte, kSampledImageTexelBytes> zeros{};
    SampledImageDesc flat_desc{};
    flat_desc.width = 1;
    flat_desc.height = 1;
    SampledImageDesc volume_desc = flat_desc;
    // The smallest 3D image (depth > 1 selects one): 1 x 1 x 2.
    volume_desc.depth = 2;
    const std::array<std::byte, kSampledImageTexelBytes * 2> volume_zeros{};
    for (std::size_t i = 0; i + 1 < atmosphere_placeholders_.size(); ++i) {
        atmosphere_placeholders_[i] = resources_->create_sampled_image(
            flat_desc, zeros.data(), zeros.size(), device_info_.graphics_queue,
            device_info_.queue_family_index);
    }
    atmosphere_placeholders_.back() = resources_->create_sampled_image(
        volume_desc, volume_zeros.data(), volume_zeros.size(), device_info_.graphics_queue,
        device_info_.queue_family_index);
    for (const ImageHandle placeholder : atmosphere_placeholders_) {
        if (!placeholder.valid()) {
            AURORE_LOG_FATAL(
                "RHI", "The device cannot create the R16G16B16A16_SFLOAT atmosphere placeholders.");
            throw std::runtime_error("aurore::rhi: atmosphere placeholders unsupported");
        }
    }
    std::array<VkImageView, AtmosphereBindingState::kCount> views{};
    for (std::size_t i = 0; i < views.size(); ++i) {
        views[i] = resources_->get_image_view(atmosphere_placeholders_[i]);
    }
    bindless_->write_atmosphere_images(views, resources_->environment_sampler());
    // The fog volume's placeholder (0036:T002) is the same black 3D image.
    bindless_->write_fog_volume(views.back(), resources_->environment_sampler());
    AURORE_LOG_INFO("RHI",
                    "Atmosphere placeholders created and bound (bindings {} to {}, and {} for the "
                    "fog volume).",
                    kAtmosphereTransmittanceDescriptorBinding,
                    kAtmosphereAerialPerspectiveDescriptorBinding, kFogVolumeDescriptorBinding);
}

void VulkanDevice::apply_fog_binding() {
    const ImageHandle requested = fog_binding_.volume();
    const VulkanImageRecord* record =
        requested.valid() ? resources_->find_image(requested) : nullptr;
    bindless_->write_fog_volume(
        resources_->get_image_view(record != nullptr ? requested : atmosphere_placeholders_.back()),
        resources_->environment_sampler());
    fog_binding_.mark_applied();
}

void VulkanDevice::bind_fog(ImageHandle volume) {
    if (volume.valid()) {
        const VulkanImageRecord* record = resources_->find_image(volume);
        if (record == nullptr || record->mip_views.empty() ||
            record->format != Format::R16G16B16A16_SFLOAT ||
            !has_flag(record->usage, ImageUsage::Sampled) || record->cube ||
            record->array_layers != 1 || record->depth <= 1) {
            AURORE_LOG_ERROR("RHI", "bind_fog: the fog volume must be a live sampled 3D image; "
                                    "nothing was bound.");
            return;
        }
    }
    fog_binding_.request(volume);
}

void VulkanDevice::apply_atmosphere_binding() {
    std::array<VkImageView, AtmosphereBindingState::kCount> views{};
    for (std::size_t i = 0; i < views.size(); ++i) {
        const ImageHandle requested = atmosphere_binding_.images()[i];
        const VulkanImageRecord* record =
            requested.valid() ? resources_->find_image(requested) : nullptr;
        views[i] =
            resources_->get_image_view(record != nullptr ? requested : atmosphere_placeholders_[i]);
    }
    bindless_->write_atmosphere_images(views, resources_->environment_sampler());
    atmosphere_binding_.mark_applied();
}

void VulkanDevice::bind_atmosphere(const AtmosphereImages& images) {
    // A non-null handle must be a live sampled RGBA16F image of the right shape; the whole call is
    // a no-op otherwise, so a partly valid set never binds.
    const auto usable = [this](ImageHandle handle, bool want_volume) {
        if (!handle.valid()) {
            return true;
        }
        const VulkanImageRecord* record = resources_->find_image(handle);
        return record != nullptr && !record->mip_views.empty() &&
               record->format == Format::R16G16B16A16_SFLOAT &&
               has_flag(record->usage, ImageUsage::Sampled) && !record->cube &&
               record->array_layers == 1 && (record->depth > 1) == want_volume;
    };
    if (!usable(images.transmittance, false) || !usable(images.multi_scattering, false) ||
        !usable(images.sky_view, false) || !usable(images.aerial_perspective, true)) {
        AURORE_LOG_ERROR("RHI",
                         "bind_atmosphere: the transmittance, multiple-scattering and sky-view "
                         "lookups must be live single-layer sampled 2D images and the aerial "
                         "perspective a live sampled 3D image; nothing was bound.");
        return;
    }
    atmosphere_binding_.request(images);
}

ImageHandle VulkanDevice::create_sampled_image(const SampledImageDesc& desc,
                                               std::span<const std::byte> data) {
    if (const char* error = sampled_image_desc_error(desc, data.size()); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "create_sampled_image: {}.", error);
        return ImageHandle{};
    }
    const ImageHandle image = resources_->create_sampled_image(desc, data.data(), data.size(),
                                                               device_info_.graphics_queue,
                                                               device_info_.queue_family_index);
    if (image.valid()) {
        AURORE_LOG_INFO("RHI",
                        "Created sampled image ({}x{}x{}, {} layer(s){}, {} mip level(s), {} B "
                        "of initial data).",
                        desc.width, desc.height, desc.depth, desc.array_layers,
                        desc.cube ? ", cube" : "", desc.mip_levels, data.size());
    }
    return image;
}

void VulkanDevice::bind_environment(ImageHandle cube, ImageHandle brdf_lookup) {
    // A non-null handle must be a live sampled RGBA16F image of the right shape; the whole call is
    // a no-op otherwise, so a half-valid pair never binds.
    const auto usable = [this](ImageHandle handle, bool want_cube) {
        const VulkanImageRecord* record = resources_->find_image(handle);
        return record != nullptr && record->format == Format::R16G16B16A16_SFLOAT &&
               has_flag(record->usage, ImageUsage::Sampled) && record->cube == want_cube &&
               (want_cube || record->array_layers == 1) && record->depth == 1;
    };
    if ((cube.valid() && !usable(cube, true)) ||
        (brdf_lookup.valid() && !usable(brdf_lookup, false))) {
        AURORE_LOG_ERROR(
            "RHI", "bind_environment: the cube must be a live sampled cube image and the BRDF "
                   "lookup a live single-layer sampled 2D image; nothing was bound.");
        return;
    }
    environment_binding_.request(cube, brdf_lookup);
}

void VulkanDevice::update_environment(const void* data, std::size_t size) {
    bindless_->write_environment_params(data, size);
}

void VulkanDevice::unbind_environment_diffuse() noexcept {
    if (environment_diffuse_buffer_.valid()) {
        // The CPU coefficients apply again: the next frame copies the whole record.
        bindless_->mark_environment_dirty();
    }
    environment_diffuse_buffer_ = BufferHandle{};
    environment_diffuse_offset_ = 0;
}

void VulkanDevice::bind_environment_diffuse(BufferHandle buffer, std::size_t offset) {
    if (!buffer.valid()) {
        unbind_environment_diffuse();
        return;
    }
    // find_buffer refuses a retired (destroyed) handle.
    const VulkanBufferRecord* record = resources_->find_buffer(buffer);
    if (record == nullptr || !has_flag(record->usage, BufferUsage::StorageBuffer) ||
        offset > record->size || record->size - offset < kEnvironmentDiffuseShSize) {
        AURORE_LOG_ERROR("RHI",
                         "bind_environment_diffuse: the buffer must be a live storage buffer "
                         "holding {} bytes at offset {}; nothing was bound.",
                         kEnvironmentDiffuseShSize, offset);
        return;
    }
    environment_diffuse_buffer_ = buffer;
    environment_diffuse_offset_ = offset;
}

void VulkanDevice::update_atmosphere(const void* data, std::size_t size) {
    bindless_->write_atmosphere_params(data, size);
}

void VulkanDevice::update_fog(const void* data, std::size_t size) {
    bindless_->write_fog_params(data, size);
}

void VulkanDevice::update_terrain(const void* data, std::size_t size) {
    bindless_->write_terrain_params(data, size);
}

void VulkanDevice::update_vegetation(const void* data, std::size_t size) {
    bindless_->write_vegetation_params(data, size);
}

bool VulkanDevice::run_compute_job(const ComputeJobDesc& desc,
                                   const std::function<void(CommandList&)>& record) {
    if (recording_frame_ || in_compute_job_) {
        AURORE_LOG_ERROR("RHI",
                         "run_compute_job: not allowed while a frame or another job is recording.");
        return false;
    }
    if (!record) {
        AURORE_LOG_ERROR("RHI", "run_compute_job: the record callback is empty.");
        return false;
    }
    // Only an image made by create_sampled_image (it alone has the per-mip views) is describable.
    if (const char* error = validate_compute_resources(desc, *resources_); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "run_compute_job: {}.", error);
        return false;
    }
    struct JobScope {
        bool& flag;
        explicit JobScope(bool& value) : flag(value) {
            flag = true;
        }
        JobScope(const JobScope&) = delete;
        JobScope& operator=(const JobScope&) = delete;
        ~JobScope() {
            flag = false;
        }
    } job_scope(in_compute_job_);
    compute_jobs_->run(desc, *resources_, *pipelines_, device_info_.graphics_queue, record);
    return true;
}

void VulkanDevice::destroy_image(ImageHandle image) {
    // Rerouted through the deferred-deletion queue for the same reason
    // as destroy_buffer(). Not explicitly named in spec 0004's R1
    // (which calls out Texture/BufferHandle/PipelineHandle), but the
    // same in-flight-usage hazard applies identically to a plain
    // ImageHandle (e.g. a sample's depth buffer,
    // recreated via destroy_image()+create_image() on window resize
    // while frames may still be in flight) — see report for rationale.
    resources_->retire_image(image);
    // A bound environment image falls back to its placeholder at the next frame start, before the
    // deferred destruction below can run.
    environment_binding_.on_destroy(image);
    atmosphere_binding_.on_destroy(image);
    fog_binding_.on_destroy(image);
    deletion_queue_->schedule(
        [resources = resources_.get(), image]() { resources->destroy_image(image); });
}

void VulkanDevice::ensure_readback(std::size_t bytes) {
    if (readback_capacity_ >= bytes) {
        return;
    }

    // Both readbacks block on the private fence. No earlier copy can still
    // be using the staging allocation when a larger request arrives.
    destroy_readback();
    try {
        VkBufferCreateInfo buffer_info{};
        buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        buffer_info.size = bytes;
        buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo allocation_info{};
        allocation_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        allocation_info.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        allocation_info.flags =
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VK_CHECK(vmaCreateBuffer(resources_->allocator(), &buffer_info, &allocation_info,
                                 &readback_buffer_, &readback_allocation_,
                                 &readback_allocation_info_));

        VkCommandPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pool_info.queueFamilyIndex = device_info_.queue_family_index;
        VK_CHECK(
            vkCreateCommandPool(device_info_.device, &pool_info, nullptr, &readback_command_pool_));

        VkCommandBufferAllocateInfo command_info{};
        command_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        command_info.commandPool = readback_command_pool_;
        command_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        command_info.commandBufferCount = 1;
        VK_CHECK(vkAllocateCommandBuffers(device_info_.device, &command_info,
                                          &readback_command_buffer_));

        VkFenceCreateInfo fence_info{};
        fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VK_CHECK(vkCreateFence(device_info_.device, &fence_info, nullptr, &readback_fence_));
        readback_capacity_ = bytes;

        VkMemoryPropertyFlags memory_properties = 0;
        vmaGetAllocationMemoryProperties(resources_->allocator(), readback_allocation_,
                                         &memory_properties);
        AURORE_LOG_INFO("RHI",
                        "Pixel readback staging: payload_bytes={}, allocation_bytes={}, "
                        "memory_type={}, memory_flags={}, host_coherent={}.",
                        buffer_info.size, readback_allocation_info_.size,
                        readback_allocation_info_.memoryType, memory_properties,
                        (memory_properties & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0);
    } catch (...) {
        destroy_readback();
        throw;
    }
}

void VulkanDevice::destroy_readback() noexcept {
    readback_capacity_ = 0;
    if (readback_fence_ != VK_NULL_HANDLE) {
        vkDestroyFence(device_info_.device, readback_fence_, nullptr);
        readback_fence_ = VK_NULL_HANDLE;
    }
    if (readback_command_pool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_info_.device, readback_command_pool_, nullptr);
        readback_command_pool_ = VK_NULL_HANDLE;
        readback_command_buffer_ = VK_NULL_HANDLE;
    }
    if (readback_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(resources_->allocator(), readback_buffer_, readback_allocation_);
        readback_buffer_ = VK_NULL_HANDLE;
        readback_allocation_ = VK_NULL_HANDLE;
        readback_allocation_info_ = {};
    }
}

std::optional<std::array<std::uint32_t, 2>>
VulkanDevice::read_image_pixel_uint2_sync(ImageHandle image, std::uint32_t x, std::uint32_t y) {
    if (recording_frame_) {
        return std::nullopt;
    }
    const VulkanImageRecord* record = resources_->find_image(image);
    if (record == nullptr || record->format != Format::R32G32_UINT || record->array_layers != 1 ||
        !has_flag(record->usage, ImageUsage::ColorAttachment) ||
        !has_flag(record->usage, ImageUsage::TransferSrc) || x >= record->width ||
        y >= record->height) {
        return std::nullopt;
    }

    std::array<std::uint32_t, 2> words{};
    readback_sync(record->image, ResourceState::ColorAttachmentWrite, x, y, 1, 1,
                  std::as_writable_bytes(std::span{words}));
    return words;
}

std::optional<std::vector<std::uint8_t>>
VulkanDevice::read_image_rgba8_sync(ImageHandle image, std::uint32_t x, std::uint32_t y,
                                    std::uint32_t width, std::uint32_t height) {
    if (recording_frame_ || in_compute_job_) {
        return std::nullopt;
    }
    const VulkanImageRecord* record = resources_->find_image(image);
    if (record == nullptr || record->mip_levels != 1 || record->depth != 1) {
        return std::nullopt;
    }
    const ImageDesc desc{.width = record->width,
                         .height = record->height,
                         .format = record->format,
                         .usage = record->usage,
                         .array_layers = record->array_layers};
    const auto bytes = rgba8_readback_bytes(desc, x, y, width, height);
    if (bytes == 0) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> pixels(bytes);
    readback_sync(record->image, ResourceState::ShaderReadOnly, x, y, width, height,
                  std::as_writable_bytes(std::span{pixels}));
    return pixels;
}

void VulkanDevice::readback_sync(VkImage image, ResourceState resting, std::uint32_t x,
                                 std::uint32_t y, std::uint32_t width, std::uint32_t height,
                                 std::span<std::byte> destination) {
    ensure_readback(destination.size());
    // Every previous read waited to completion before returning. Reset only
    // this transaction's private resources, never a frame's reused fence/pool.
    VK_CHECK(vkResetCommandPool(device_info_.device, readback_command_pool_, 0));
    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(readback_command_buffer_, &begin_info));

    // Each readback contract specifies its resting state. Restore it after the copy.
    const VkImageMemoryBarrier2 to_transfer =
        make_image_barrier(image, resting, ResourceState::TransferSrc);
    cmd_pipeline_barrier2(readback_command_buffer_, {&to_transfer, 1});

    VkBufferImageCopy copy{};
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.mipLevel = 0;
    copy.imageSubresource.baseArrayLayer = 0;
    copy.imageSubresource.layerCount = 1;
    copy.imageOffset = {static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), 0};
    copy.imageExtent = {width, height, 1};
    vkCmdCopyImageToBuffer(readback_command_buffer_, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           readback_buffer_, 1, &copy);

    const VkImageMemoryBarrier2 restore =
        make_image_barrier(image, ResourceState::TransferSrc, resting);
    VkBufferMemoryBarrier2 to_host{};
    to_host.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    to_host.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    to_host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    to_host.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_host.buffer = readback_buffer_;
    to_host.size = destination.size();
    cmd_pipeline_barrier2(readback_command_buffer_, {&restore, 1}, {&to_host, 1});
    VK_CHECK(vkEndCommandBuffer(readback_command_buffer_));

    VkSubmitInfo submit_info{};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &readback_command_buffer_;
    VK_CHECK(vkResetFences(device_info_.device, 1, &readback_fence_));
    VK_CHECK(vkQueueSubmit(device_info_.graphics_queue, 1, &submit_info, readback_fence_));
    VK_CHECK(vkWaitForFences(device_info_.device, 1, &readback_fence_, VK_TRUE,
                             std::numeric_limits<std::uint64_t>::max()));

    // VMA aligns this allocation-relative range to nonCoherentAtomSize and
    // skips invalidation on coherent memory. Fence completion alone is not enough.
    VK_CHECK(vmaInvalidateAllocation(resources_->allocator(), readback_allocation_, 0,
                                     destination.size()));
    std::memcpy(destination.data(), readback_allocation_info_.pMappedData, destination.size());
}

PipelineHandle VulkanDevice::create_graphics_pipeline(const GraphicsPipelineDesc& desc) {
    if (desc.auxiliary_color_attachment_format != Format::Undefined) {
        if (device_info_.properties.limits.maxColorAttachments < 2) {
            AURORE_LOG_ERROR("RHI",
                             "Auxiliary color output requires maxColorAttachments >= 2; "
                             "device reports {}.",
                             device_info_.properties.limits.maxColorAttachments);
            throw std::runtime_error("Device does not support two color outputs");
        }
        resources_->require_uint2_attachment_support();
    }
    GraphicsPipelineDesc final_desc = desc;
    if (!final_desc.depth_only && final_desc.color_attachment_format == Format::Undefined &&
        swapchain_) {
        // Default to swapchain format
        if (swapchain_->format() == VK_FORMAT_B8G8R8A8_SRGB) {
            final_desc.color_attachment_format = Format::B8G8R8A8_SRGB;
        } else if (swapchain_->format() == VK_FORMAT_R8G8B8A8_SRGB) {
            final_desc.color_attachment_format = Format::R8G8B8A8_SRGB;
        } else {
            final_desc.color_attachment_format = Format::B8G8R8A8_UNORM;
        }
    }
    return pipelines_->create_graphics_pipeline(final_desc);
}

PipelineHandle VulkanDevice::create_compute_pipeline(const ComputePipelineDesc& desc) {
    return pipelines_->create_compute_pipeline(desc);
}

void VulkanDevice::destroy_pipeline(PipelineHandle pipeline) {
    // Rerouted through the deferred-deletion queue for the same reason
    // as destroy_buffer().
    deletion_queue_->schedule(
        [pipelines = pipelines_.get(), pipeline]() { pipelines->destroy_pipeline(pipeline); });
}

void VulkanDevice::upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                                      std::size_t size) {
    resources_->upload_buffer_data(buffer, offset, data, size, device_info_.graphics_queue,
                                   device_info_.queue_family_index);
}

Texture VulkanDevice::make_texture(const TextureDesc& desc, const void* pixels, std::size_t size) {
    const std::uint32_t slot = bindless_->allocate_slot();
    if (slot == kInvalidBindlessIndex) {
        AURORE_LOG_ERROR("RHI", "create_texture: all {} bindless texture slots are in use.",
                         VulkanBindlessDescriptors::kMaxTextures);
        return Texture{};
    }

    ImageHandle image{};
    try {
        image = resources_->create_texture_image(desc, pixels, size, device_info_.graphics_queue,
                                                 device_info_.queue_family_index);
        if (!image.valid()) {
            bindless_->free_slot(slot);
            return Texture{};
        }
        bindless_->write_texture(slot, resources_->get_image_view(image), resources_->sampler());
    } catch (...) {
        // The slot was never visible to a shader: freeing it immediately is safe.
        bindless_->free_slot(slot);
        if (image.valid()) {
            resources_->destroy_image(image);
        }
        throw;
    }

    return Texture{.image = image, .bindless_index = slot};
}

Texture VulkanDevice::create_texture(const TextureDesc& desc, std::span<const std::byte> pixels) {
    if (const char* error = texture_desc_error(desc, pixels.size()); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "create_texture: {}.", error);
        return Texture{};
    }
    const Texture texture = make_texture(desc, pixels.data(), pixels.size());
    if (texture.valid()) {
        AURORE_LOG_INFO("RHI", "Created texture ({}x{}, {} mip level(s), {}) in bindless slot {}.",
                        desc.width, desc.height, texture_mip_levels(desc),
                        desc.format == Format::R8G8B8A8_SRGB ? "sRGB" : "UNORM",
                        texture.bindless_index);
    }
    return texture;
}

Texture VulkanDevice::create_texture_from_file(const std::filesystem::path& path) {
    int width = 0;
    int height = 0;
    int source_channels = 0;
    stbi_uc* pixels =
        stbi_load(core::to_utf8(path).c_str(), &width, &height, &source_channels, STBI_rgb_alpha);
    if (pixels == nullptr) {
        AURORE_LOG_FATAL("RHI", "Failed to load texture '{}': {}", core::to_utf8(path),
                         stbi_failure_reason());
        return Texture{};
    }

    // The historical file path: sRGB colour, one mip level, no extent cap beyond the device's.
    const TextureDesc desc{.width = static_cast<std::uint32_t>(width),
                           .height = static_cast<std::uint32_t>(height),
                           .format = Format::R8G8B8A8_SRGB,
                           .generate_mips = false};
    const std::size_t size = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    Texture texture{};
    try {
        texture = make_texture(desc, pixels, size);
    } catch (...) {
        stbi_image_free(pixels);
        throw;
    }
    stbi_image_free(pixels);

    if (texture.valid()) {
        AURORE_LOG_INFO("RHI", "Loaded texture '{}' ({}x{}) into bindless slot {}.",
                        core::to_utf8(path), width, height, texture.bindless_index);
    }
    return texture;
}

void VulkanDevice::destroy_texture(Texture texture) {
    // Rerouted through the deferred-deletion queue (spec 0004 R1/R3):
    // both the bindless slot free and the image destruction must
    // happen together, in the SAME deferred callback, so that the
    // slot cannot be reallocated to a new texture while the GPU might
    // still be reading the old image through that slot index.
    resources_->retire_image(texture.image);
    deletion_queue_->schedule(
        [bindless = bindless_.get(), resources = resources_.get(), texture]() {
            if (texture.bindless_index != kInvalidBindlessIndex) {
                bindless->free_slot(texture.bindless_index);
            }
            resources->destroy_image(texture.image);
        });
}

std::uint32_t VulkanDevice::create_material(const void* data, std::size_t size) {
    const std::uint32_t slot = bindless_->allocate_material_slot();
    if (slot == kInvalidBindlessIndex) {
        AURORE_LOG_FATAL("RHI", "create_material: all {} material slots are in use.",
                         VulkanBindlessDescriptors::kMaxMaterials);
        throw std::runtime_error("aurore::rhi: material slots exhausted");
    }
    try {
        bindless_->write_material(slot, data, size);
    } catch (...) {
        // The slot was never handed out: freeing it immediately is safe.
        bindless_->free_material_slot(slot);
        throw;
    }
    return slot;
}

void VulkanDevice::update_material(std::uint32_t material_index, const void* data,
                                   std::size_t size) {
    // Queued and copied by the GPU at the next frame start (0022:T003a, ADR-0021 section 4): a
    // frame still executing may be reading this record, so it is never written in place.
    bindless_->queue_material_update(material_index, data, size);
}

void VulkanDevice::destroy_material(std::uint32_t material_index) {
    // A record queued by update_material but not yet recorded into a frame is dropped now: the
    // deferred wait below only covers commands recorded before this call, and a copy recorded
    // later would land on the slot's next owner.
    bindless_->discard_material_update(material_index);
    // Deferred for the same reason as destroy_texture (spec 0006 R4):
    // the slot must not be reallocated to a new material while an
    // in-flight command buffer may still read the old data through
    // that material_index.
    deletion_queue_->schedule([bindless = bindless_.get(), material_index]() {
        bindless->free_material_slot(material_index);
    });
}

// A destroyed slot is only freed by the deferred queue above (or destroy_texture's), so it counts
// as in use here, exactly as allocation sees it.
std::uint32_t VulkanDevice::free_texture_slots() const noexcept {
    return bindless_->free_slot_count();
}

std::uint32_t VulkanDevice::free_material_slots() const noexcept {
    return bindless_->free_material_slot_count();
}

void VulkanDevice::update_lights(const void* data, std::uint32_t light_count) {
    bindless_->write_lights(data, light_count);
}

void VulkanDevice::bind_shadow_map_array(ImageHandle image) {
    bindless_->write_shadow_map_array(resources_->get_image_view(image));
}

void VulkanDevice::update_shadow_cascades(const void* data, std::uint32_t cascade_count) {
    bindless_->write_shadow_cascades(data, cascade_count);
}

std::span<const GpuPassTiming> VulkanDevice::gpu_timings() {
    return timings_->poll();
}

bool VulkanDevice::render_frame(const std::function<void(CommandList&)>& record_commands) {
    if (in_compute_job_) {
        AURORE_LOG_ERROR("RHI", "render_frame: not allowed while a compute job is recording.");
        return false;
    }
    if (!swapchain_ || current_width_ <= 0 || current_height_ <= 0) {
        return false;
    }

    if (swapchain_needs_recreation_) {
        resize_swapchain(current_width_, current_height_);
        if (swapchain_needs_recreation_) {
            return false; // surface has no real extent yet (minimized): retry next frame
        }
    }

    frame_context_->wait_for_in_flight_fence();
    // Retire this slot's timestamps before its fence or pool can be reset.
    timings_->retire(frame_context_->current_frame_index());

    // A queued environment binding is applied here, after every frame in flight has finished (a
    // descriptor a pending frame reads must not be rewritten), and before the deferred queue below
    // can destroy an image the old binding referenced. Rare: an assignment, a clear or a destroy.
    if (environment_binding_.dirty()) {
        frame_context_->wait_for_all_in_flight_fences();
        apply_environment_binding();
    }
    // The atmosphere bindings follow the same rule (0035:T001).
    if (atmosphere_binding_.dirty()) {
        frame_context_->wait_for_all_in_flight_fences();
        apply_atmosphere_binding();
    }
    if (fog_binding_.dirty()) { // and the fog volume's (0036:T002)
        frame_context_->wait_for_all_in_flight_fences();
        apply_fog_binding();
    }
    // This slot's previous in-frame compute sets and transient views are no longer in use.
    compute_jobs_->begin_frame(frame_context_->current_frame_index());
    pass_inputs_->begin_frame(frame_context_->current_frame_index());

    // Safe point: this frame slot's in-flight fence has just been
    // waited on, so any resource scheduled for deletion far enough in
    // the past is now guaranteed to no longer be referenced by any
    // in-flight command buffer.
    deletion_queue_->advance_frame_and_flush();

    auto& frame = frame_context_->current_frame();

    uint32_t image_index = 0;
    VkResult result = swapchain_->acquire_next_image(frame.image_available_semaphore,
                                                     VK_NULL_HANDLE, image_index);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        resize_swapchain(current_width_, current_height_);
        return false;
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        VK_CHECK(result);
    }

    // Only now is this frame certain to be submitted, so the slot's fence may be reset.
    frame_context_->reset_in_flight_fence();

    VK_CHECK(vkResetCommandBuffer(frame.command_buffer, 0));

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VK_CHECK(vkBeginCommandBuffer(frame.command_buffer, &begin_info));
    timings_->begin_frame(frame.command_buffer, frame_context_->current_frame_index());

    // Light/cascade data queued by update_lights()/update_shadow_cascades() reaches the GPU
    // here, ordered after every earlier frame's reads (0021:T001a frame-in-flight fix).
    // A bound diffuse source (0035:T002b) is resolved here: destroy_buffer unbinds it, so a live
    // record is expected; a missing one unbinds as if it had been destroyed.
    VkBuffer diffuse_source = VK_NULL_HANDLE;
    if (environment_diffuse_buffer_.valid()) {
        const VulkanBufferRecord* record = resources_->find_buffer(environment_diffuse_buffer_);
        if (record != nullptr) {
            diffuse_source = record->buffer;
        } else {
            unbind_environment_diffuse();
        }
    }
    bindless_->record_pending_uploads(frame.command_buffer, frame_context_->current_frame_index(),
                                      diffuse_source, environment_diffuse_offset_);

    VulkanCommandList cmd_list(frame.command_buffer, swapchain_->image(image_index),
                               swapchain_->image_view(image_index), swapchain_->extent(),
                               *resources_, *pipelines_, bindless_->set(), VK_NULL_HANDLE,
                               compute_jobs_.get(), frame_context_->current_frame_index(),
                               pass_inputs_.get(), timings_.get());

    // Transition swapchain image: Undefined -> ColorAttachmentWrite
    cmd_list.transition_swapchain_image({
        .before = ResourceState::Undefined,
        .after = ResourceState::ColorAttachmentWrite,
    });

    if (record_commands) {
        struct RecordingScope {
            bool& recording;
            explicit RecordingScope(bool& flag) : recording(flag) {
                recording = true;
            }
            ~RecordingScope() {
                recording = false;
            }
        } recording_scope(recording_frame_);
        record_commands(cmd_list);
    }

    // Transition swapchain image: ColorAttachmentWrite -> PresentSrc
    cmd_list.transition_swapchain_image({
        .before = ResourceState::ColorAttachmentWrite,
        .after = ResourceState::PresentSrc,
    });

    VK_CHECK(vkEndCommandBuffer(frame.command_buffer));

    VkPipelineStageFlags wait_stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    const VkSemaphore render_finished_sem = swapchain_->render_finished_semaphore(image_index);

    VkSubmitInfo submit_info{};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.waitSemaphoreCount = 1;
    submit_info.pWaitSemaphores = &frame.image_available_semaphore;
    submit_info.pWaitDstStageMask = &wait_stages;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &frame.command_buffer;
    submit_info.signalSemaphoreCount = 1;
    submit_info.pSignalSemaphores = &render_finished_sem;

    VK_CHECK(vkQueueSubmit(device_info_.graphics_queue, 1, &submit_info, frame.in_flight_fence));
    timings_->submitted(frame.in_flight_fence);

    result = swapchain_->present(device_info_.graphics_queue, image_index, render_finished_sem);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        swapchain_needs_recreation_ = true;
    } else if (result != VK_SUCCESS) {
        VK_CHECK(result);
    }

    frame_context_->advance_frame();
    return true;
}

} // namespace aurore::rhi
