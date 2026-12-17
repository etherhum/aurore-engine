#pragma once

// Shared GPU-independent RHI fakes (KI-0001: no Vulkan device in CI; 0043:T007). A test fake
// derives from FakeDeviceBase or FakeCommandListBase and overrides only the calls it observes, so
// a new Device or CommandList call needs one change here, not one per fake.

#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/device.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace aurore::test {

// Every Device call is a harmless no-op returning a default value: invalid handles, no pixels,
// unlimited bindless slots, and no frame or compute job (render_frame and run_compute_job return
// false without calling the callback).
class FakeDeviceBase : public rhi::Device {
public:
    void wait_idle() override {}
    void resize_swapchain(int, int) override {}

    rhi::BufferHandle create_buffer(const rhi::BufferDesc&) override {
        return {};
    }
    void destroy_buffer(rhi::BufferHandle) override {}
    void upload_buffer_data(rhi::BufferHandle, std::size_t, const void*, std::size_t) override {}

    rhi::ImageHandle create_image(const rhi::ImageDesc&) override {
        return {};
    }
    void destroy_image(rhi::ImageHandle) override {}
    std::optional<std::array<std::uint32_t, 2>>
    read_image_pixel_uint2_sync(rhi::ImageHandle, std::uint32_t, std::uint32_t) override {
        return std::nullopt;
    }
    std::optional<std::vector<std::uint8_t>> read_image_rgba8_sync(rhi::ImageHandle, std::uint32_t,
                                                                   std::uint32_t, std::uint32_t,
                                                                   std::uint32_t) override {
        return std::nullopt;
    }

    rhi::PipelineHandle create_graphics_pipeline(const rhi::GraphicsPipelineDesc&) override {
        return {};
    }
    rhi::PipelineHandle create_compute_pipeline(const rhi::ComputePipelineDesc&) override {
        return {};
    }
    void destroy_pipeline(rhi::PipelineHandle) override {}

    rhi::Texture create_texture_from_file(const std::filesystem::path&) override {
        return {};
    }
    [[nodiscard]] rhi::Texture create_texture(const rhi::TextureDesc&,
                                              std::span<const std::byte>) override {
        return {};
    }
    void destroy_texture(rhi::Texture) override {}

    std::uint32_t create_material(const void*, std::size_t) override {
        return 0;
    }
    void update_material(std::uint32_t, const void*, std::size_t) override {}
    void destroy_material(std::uint32_t) override {}
    [[nodiscard]] std::uint32_t free_texture_slots() const noexcept override {
        return 1024; // never exhausted
    }
    [[nodiscard]] std::uint32_t free_material_slots() const noexcept override {
        return 256;
    }

    void update_lights(const void*, std::uint32_t) override {}
    void bind_shadow_map_array(rhi::ImageHandle) override {}
    [[nodiscard]] rhi::ImageHandle shadow_map_image() const override {
        return {};
    }
    void update_shadow_cascades(const void*, std::uint32_t) override {}

    [[nodiscard]] rhi::ImageHandle create_sampled_image(const rhi::SampledImageDesc&,
                                                        std::span<const std::byte>) override {
        return {};
    }
    void bind_environment(rhi::ImageHandle, rhi::ImageHandle) override {}
    void update_environment(const void*, std::size_t) override {}
    void bind_environment_diffuse(rhi::BufferHandle, std::size_t) override {}
    void bind_atmosphere(const rhi::AtmosphereImages&) override {}
    void update_atmosphere(const void*, std::size_t) override {}
    void bind_fog(rhi::ImageHandle) override {}
    void update_fog(const void*, std::size_t) override {}
    void update_terrain(const void*, std::size_t) override {}
    void update_vegetation(const void*, std::size_t) override {}

    bool run_compute_job(const rhi::ComputeJobDesc&,
                         const std::function<void(rhi::CommandList&)>&) override {
        return false;
    }
    bool render_frame(const std::function<void(rhi::CommandList&)>&) override {
        return false;
    }
};

// For tests that only need buffer creation and upload to succeed and observe nothing.
class NullDevice final : public FakeDeviceBase {};

// Every CommandList call is a no-op (labels keep the interface's own no-op defaults).
class FakeCommandListBase : public rhi::CommandList {
public:
    void transition_swapchain_image(rhi::SwapchainImageBarrier) override {}
    void begin_rendering(const float*, rhi::ImageHandle, float) override {}
    void end_rendering() override {}
    void begin_shadow_rendering(rhi::ImageHandle, std::uint32_t, std::uint32_t, float) override {}
    void begin_offscreen_rendering(const rhi::OffscreenRenderingDesc&) override {}

    void bind_pipeline(rhi::PipelineHandle) override {}
    void bind_vertex_buffer(rhi::BufferHandle) override {}
    void bind_vertex_buffers(std::uint32_t, std::span<const rhi::BufferHandle>,
                             std::span<const std::uint64_t>) override {}
    void bind_index_buffer(rhi::BufferHandle) override {}
    void push_constants(rhi::PipelineHandle, const void*, std::uint32_t) override {}
    void bind_compute_resources(rhi::PipelineHandle, const rhi::ComputeJobDesc&) override {}
    void bind_pass_inputs(rhi::PipelineHandle, const rhi::PassInputs&) override {}

    void draw(std::uint32_t) override {}
    void draw_indexed(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override {}
    void draw_indexed_indirect(rhi::BufferHandle, std::uint64_t, std::uint32_t,
                               std::uint32_t) override {}
    void dispatch(std::uint32_t, std::uint32_t, std::uint32_t) override {}

    void transition_image(rhi::ImageHandle, rhi::ResourceState, rhi::ResourceState) override {}
    void transition_image(rhi::ImageHandle, const rhi::ImageSubresourceRange&, rhi::ResourceState,
                          rhi::ResourceState) override {}
    void memory_barrier(rhi::ResourceState, rhi::ResourceState) override {}
};

} // namespace aurore::test
