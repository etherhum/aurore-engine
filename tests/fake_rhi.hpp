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
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace aurore::test {

// Every Device call is a harmless no-op returning a default value: invalid handles, no pixels,
// unlimited bindless slots, and no frame or compute job (render_frame and run_compute_job return
// false without calling the callback).
class FakeDeviceBase : public rhi::Device {
public:
    rhi::DeviceCapabilities limits{.backend = "fake",
                                   .shader_format = rhi::ShaderFormat::Spirv,
                                   .max_push_constant_size = 128,
                                   .storage_buffer_offset_alignment = 256};
    std::uint32_t frame_count = 2;
    rhi::MemoryBudget budget{};
    [[nodiscard]] const rhi::DeviceCapabilities& capabilities() const noexcept override {
        return limits;
    }
    [[nodiscard]] std::uint32_t frames_in_flight() const noexcept override {
        return frame_count;
    }
    [[nodiscard]] rhi::MemoryBudget memory_budget() const override {
        return budget;
    }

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
    [[nodiscard]] rhi::MemoryRequirements
    memory_requirements(const rhi::ImageDesc&) const override {
        return {};
    }
    [[nodiscard]] rhi::MemoryRequirements
    memory_requirements(const rhi::BufferDesc&) const override {
        return {};
    }
    rhi::MemoryHandle create_memory(const rhi::MemoryRequirements&) override {
        return {};
    }
    void destroy_memory(rhi::MemoryHandle) override {}
    rhi::ImageHandle create_placed_image(const rhi::ImageDesc&, rhi::MemoryHandle,
                                         std::uint64_t) override {
        return {};
    }
    rhi::BufferHandle create_placed_buffer(const rhi::BufferDesc&, rhi::MemoryHandle,
                                           std::uint64_t) override {
        return {};
    }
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
    [[nodiscard]] rhi::Texture begin_texture(const rhi::TextureDesc&) override {
        return {};
    }
    void upload_texture_rows(rhi::Texture, std::uint32_t, std::span<const std::byte>) override {}
    void destroy_texture(rhi::Texture) override {}

    [[nodiscard]] std::uint32_t free_texture_slots() const noexcept override {
        return 1024; // never exhausted
    }

    [[nodiscard]] rhi::ImageHandle create_sampled_image(const rhi::SampledImageDesc&,
                                                        std::span<const std::byte>) override {
        return {};
    }

    bool run_compute_job(const std::function<void(rhi::CommandList&)>&) override {
        return false;
    }
    bool render_frame(const std::function<void(rhi::CommandList&)>&) override {
        return false;
    }
};

// For tests that only need buffer creation and upload to succeed and observe nothing.
class NullDevice final : public FakeDeviceBase {};

// One CommandList::bind_group call. The accessors return an invalid handle for a field the group
// does not have, or has as another kind of resource.
struct GroupBind {
    rhi::PipelineHandle pipeline;
    std::string group;
    std::vector<std::pair<std::string, decltype(rhi::BindGroupResource::value)>> resources;

    GroupBind(rhi::PipelineHandle bound, std::string_view name,
              std::span<const rhi::BindGroupResource> values)
        : pipeline(bound), group(name) {
        for (const rhi::BindGroupResource& value : values) {
            resources.emplace_back(value.name, value.value);
        }
    }

    template <typename T> [[nodiscard]] T value(std::string_view field) const {
        for (const auto& [name, resource] : resources) {
            if (name == field && std::holds_alternative<T>(resource)) {
                return std::get<T>(resource);
            }
        }
        return T{};
    }
    [[nodiscard]] rhi::ImageHandle sampled(std::string_view field) const {
        return value<rhi::SampledTextureView>(field).image;
    }
    [[nodiscard]] rhi::ImageHandle storage(std::string_view field) const {
        return value<rhi::StorageTextureView>(field).image;
    }
    [[nodiscard]] rhi::BufferRange range(std::string_view field) const {
        return value<rhi::BufferRange>(field);
    }
    [[nodiscard]] rhi::BufferHandle buffer(std::string_view field) const {
        return range(field).buffer;
    }
};

// Every CommandList call is a no-op (labels keep the interface's own no-op defaults).
class FakeCommandListBase : public rhi::CommandList {
public:
    // Every frame of a fake takes slot 0 unless the list says otherwise.
    [[nodiscard]] std::uint32_t frame_slot() const override {
        return 0;
    }
    void set_scissor(const rhi::ScissorRect&) override {}
    void transition_swapchain_image(rhi::SwapchainImageBarrier) override {}
    void begin_rendering(const float*, rhi::ImageHandle, float, rhi::AttachmentOps,
                         rhi::AttachmentOps) override {}
    void end_rendering() override {}
    void begin_shadow_rendering(rhi::ImageHandle, std::uint32_t, std::uint32_t, float) override {}
    void begin_offscreen_rendering(const rhi::OffscreenRenderingDesc&) override {}

    void bind_pipeline(rhi::PipelineHandle) override {}
    void bind_vertex_buffer(rhi::BufferHandle) override {}
    void bind_vertex_buffers(std::uint32_t, std::span<const rhi::BufferHandle>,
                             std::span<const std::uint64_t>) override {}
    void bind_index_buffer(rhi::BufferHandle) override {}
    void push_constants(rhi::PipelineHandle, const void*, std::uint32_t) override {}
    using rhi::CommandList::bind_group;
    void bind_group(rhi::PipelineHandle, std::string_view,
                    std::span<const rhi::BindGroupResource>) override {}

    void draw(std::uint32_t) override {}
    void draw_indexed(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override {}
    void draw_indexed_indirect(rhi::BufferHandle, std::uint64_t, std::uint32_t,
                               std::uint32_t) override {}
    void dispatch(std::uint32_t, std::uint32_t, std::uint32_t) override {}

    void transition_image(rhi::ImageHandle, rhi::ResourceState, rhi::ResourceState) override {}
    void transition_image(rhi::ImageHandle, const rhi::ImageSubresourceRange&, rhi::ResourceState,
                          rhi::ResourceState) override {}
    void barriers(std::span<const rhi::ImageBarrier>, std::span<const rhi::BufferBarrier>,
                  std::span<const rhi::AliasingBarrier>) override {}
    void fill_buffer(const rhi::BufferRange&, std::uint32_t) override {}
    void memory_barrier(rhi::ResourceState, rhi::ResourceState) override {}
};

} // namespace aurore::test
