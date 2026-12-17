#pragma once

#include <aurore/rhi/device.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

namespace aurore::test {

// GPU-independent Device for tests that only need buffer creation/upload to succeed
// (KI-0001: no real Vulkan device in CI). Every operation is a harmless no-op that
// returns a default value; tests that need to observe material slots keep their own fake.
class NullDevice final : public rhi::Device {
public:
    void wait_idle() override {}
    void resize_swapchain(int, int) override {}

    rhi::BufferHandle create_buffer(const rhi::BufferDesc&) override {
        return {};
    }
    void destroy_buffer(rhi::BufferHandle) override {}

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

    void upload_buffer_data(rhi::BufferHandle, std::size_t, const void*, std::size_t) override {}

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

} // namespace aurore::test
