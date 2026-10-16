#pragma once

#include <aurore/rhi/device.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace aurore::test {

// GPU-independent Device that RECORDS buffer traffic (NullDevice records nothing and returns the
// same invalid handle for every buffer, so it cannot show that a second resolve does not upload
// again). Every created buffer gets a distinct valid handle; tests read the counters and the bytes
// uploaded to each live buffer (a destroyed buffer's data is dropped). Failure injection makes the
// Nth buffer creation or upload throw, to prove an importer cleans up. Everything else is a
// harmless no-op like NullDevice.
class CountingDevice final : public rhi::Device {
public:
    [[nodiscard]] std::size_t buffers_created() const {
        return buffers_created_;
    }
    [[nodiscard]] std::size_t buffers_destroyed() const {
        return buffers_destroyed_;
    }
    [[nodiscard]] std::size_t uploads() const {
        return uploads_;
    }
    [[nodiscard]] std::size_t live_buffers() const {
        return buffers_created_ - buffers_destroyed_;
    }

    // The next creation/upload with this 1-based ordinal (counted over the device's lifetime)
    // throws std::runtime_error. 0 disables.
    void fail_creation_at(std::size_t ordinal) {
        fail_creation_at_ = ordinal;
    }
    void fail_upload_at(std::size_t ordinal) {
        fail_upload_at_ = ordinal;
    }

    // The bytes uploaded to a live buffer (empty for an unknown/destroyed handle) and its usage.
    [[nodiscard]] const std::vector<std::uint8_t>& bytes(rhi::BufferHandle buffer) const {
        static const std::vector<std::uint8_t> kNone;
        const auto it = buffers_.find(buffer.id);
        return it != buffers_.end() ? it->second.bytes : kNone;
    }
    [[nodiscard]] rhi::BufferUsage usage(rhi::BufferHandle buffer) const {
        const auto it = buffers_.find(buffer.id);
        return it != buffers_.end() ? it->second.usage : rhi::BufferUsage::None;
    }
    // The uploaded bytes reinterpreted as `T` elements (the test owns the element type).
    template <typename T> [[nodiscard]] std::vector<T> read_as(rhi::BufferHandle buffer) const {
        const std::vector<std::uint8_t>& raw = bytes(buffer);
        std::vector<T> values(raw.size() / sizeof(T));
        std::memcpy(values.data(), raw.data(), values.size() * sizeof(T));
        return values;
    }

    void wait_idle() override {}
    void resize_swapchain(int, int) override {}

    rhi::BufferHandle create_buffer(const rhi::BufferDesc& desc) override {
        if (++creation_attempts_ == fail_creation_at_) {
            throw std::runtime_error("CountingDevice: injected create_buffer failure");
        }
        ++buffers_created_;
        const rhi::BufferHandle handle{.id = next_id_++};
        buffers_[handle.id] = {.usage = desc.usage, .bytes = std::vector<std::uint8_t>(desc.size)};
        return handle;
    }
    void destroy_buffer(rhi::BufferHandle buffer) override {
        ++buffers_destroyed_;
        buffers_.erase(buffer.id);
    }

    rhi::ImageHandle create_image(const rhi::ImageDesc&) override {
        return {};
    }
    void destroy_image(rhi::ImageHandle) override {}

    std::optional<std::array<std::uint32_t, 2>>
    read_image_pixel_uint2_sync(rhi::ImageHandle, std::uint32_t, std::uint32_t) override {
        return std::nullopt;
    }

    rhi::PipelineHandle create_graphics_pipeline(const rhi::GraphicsPipelineDesc&) override {
        return {};
    }
    rhi::PipelineHandle create_compute_pipeline(const rhi::ComputePipelineDesc&) override {
        return {};
    }
    void destroy_pipeline(rhi::PipelineHandle) override {}

    void upload_buffer_data(rhi::BufferHandle buffer, std::size_t offset, const void* data,
                            std::size_t size) override {
        if (++upload_attempts_ == fail_upload_at_) {
            throw std::runtime_error("CountingDevice: injected upload_buffer_data failure");
        }
        ++uploads_;
        const auto it = buffers_.find(buffer.id);
        if (it != buffers_.end() && offset + size <= it->second.bytes.size()) {
            std::memcpy(it->second.bytes.data() + offset, data, size);
        }
    }

    rhi::Texture create_texture_from_file(const std::filesystem::path&) override {
        return {};
    }
    void destroy_texture(rhi::Texture) override {}

    std::uint32_t create_material(const void*, std::size_t) override {
        return 0;
    }
    void update_material(std::uint32_t, const void*, std::size_t) override {}
    void destroy_material(std::uint32_t) override {}

    void update_lights(const void*, std::uint32_t) override {}

    void bind_shadow_map_array(rhi::ImageHandle) override {}

    [[nodiscard]] rhi::ImageHandle shadow_map_image() const override {
        return {};
    }

    void update_shadow_cascades(const void*, std::uint32_t) override {}

    bool render_frame(const std::function<void(rhi::CommandList&)>&) override {
        return false;
    }

private:
    struct Buffer {
        rhi::BufferUsage usage = rhi::BufferUsage::None;
        std::vector<std::uint8_t> bytes;
    };

    std::unordered_map<std::uint64_t, Buffer> buffers_;
    std::size_t creation_attempts_ = 0;
    std::size_t upload_attempts_ = 0;
    std::size_t fail_creation_at_ = 0;
    std::size_t fail_upload_at_ = 0;
    std::size_t buffers_created_ = 0;
    std::size_t buffers_destroyed_ = 0;
    std::size_t uploads_ = 0;
    std::uint64_t next_id_ = 1;
};

} // namespace aurore::test
