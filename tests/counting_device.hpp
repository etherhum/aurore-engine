#pragma once

#include <aurore/rhi/device.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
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
    // Destroys of a buffer, texture or material slot that is not live (never created or already
    // destroyed): a leak-free, double-free-free owner keeps this at 0.
    [[nodiscard]] std::size_t invalid_destroys() const {
        return invalid_destroys_;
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
        if (buffers_.erase(buffer.id) == 0) {
            ++invalid_destroys_;
            return;
        }
        ++buffers_destroyed_;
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
        ++graphics_pipelines_created_;
        return rhi::PipelineHandle{.id = next_id_++};
    }
    rhi::PipelineHandle create_compute_pipeline(const rhi::ComputePipelineDesc&) override {
        ++compute_pipelines_created_;
        return rhi::PipelineHandle{.id = next_id_++};
    }
    void destroy_pipeline(rhi::PipelineHandle) override {}

    [[nodiscard]] std::size_t graphics_pipelines_created() const {
        return graphics_pipelines_created_;
    }
    [[nodiscard]] std::size_t compute_pipelines_created() const {
        return compute_pipelines_created_;
    }
    // Calls of update_lights / update_shadow_cascades: the device-global scene lighting state a
    // preview renderer must never write.
    [[nodiscard]] std::size_t light_uploads() const {
        return light_uploads_;
    }
    [[nodiscard]] std::size_t cascade_uploads() const {
        return cascade_uploads_;
    }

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
    // Mirrors the real backend's contract (ADR-0021 section 3): an invalid desc/span or an
    // exhausted capacity returns an invalid Texture; every created texture gets a distinct valid
    // image handle and a bindless slot below the capacity; destroy_texture releases the slot.
    [[nodiscard]] rhi::Texture create_texture(const rhi::TextureDesc& desc,
                                              std::span<const std::byte> pixels) override {
        if (rhi::texture_desc_error(desc, pixels.size()) != nullptr) {
            return {};
        }
        std::uint32_t slot = rhi::kInvalidBindlessIndex;
        if (!free_texture_slots_.empty()) {
            slot = free_texture_slots_.back();
            free_texture_slots_.pop_back();
        } else if (next_texture_slot_ < texture_capacity_) {
            slot = next_texture_slot_++;
        } else {
            return {};
        }
        ++textures_created_;
        const rhi::Texture texture{.image = rhi::ImageHandle{.id = next_id_++},
                                   .bindless_index = slot};
        textures_[texture.image.id] = desc;
        return texture;
    }
    void destroy_texture(rhi::Texture texture) override {
        if (textures_.erase(texture.image.id) == 0) {
            ++invalid_destroys_;
            return;
        }
        ++textures_destroyed_;
        free_texture_slots_.push_back(texture.bindless_index);
    }

    [[nodiscard]] std::size_t textures_created() const {
        return textures_created_;
    }
    [[nodiscard]] std::size_t textures_destroyed() const {
        return textures_destroyed_;
    }
    [[nodiscard]] std::size_t live_textures() const {
        return textures_.size();
    }
    // The desc a live texture was created with (nullptr for an unknown/destroyed texture).
    [[nodiscard]] const rhi::TextureDesc* texture_desc(rhi::Texture texture) const {
        const auto it = textures_.find(texture.image.id);
        return it != textures_.end() ? &it->second : nullptr;
    }
    void set_texture_capacity(std::uint32_t capacity) {
        texture_capacity_ = capacity;
    }

    // Mirrors the real backend's contract: a distinct slot below the capacity per live material
    // (a freed slot is reused) and a std::runtime_error when the capacity is exhausted.
    std::uint32_t create_material(const void* data, std::size_t size) override {
        std::uint32_t slot = 0;
        if (!free_material_slots_.empty()) {
            slot = free_material_slots_.back();
            free_material_slots_.pop_back();
        } else if (next_material_slot_ < material_capacity_) {
            slot = next_material_slot_++;
        } else {
            throw std::runtime_error("CountingDevice: material capacity exhausted");
        }
        ++materials_created_;
        store_material(slot, data, size);
        return slot;
    }
    void update_material(std::uint32_t slot, const void* data, std::size_t size) override {
        ++material_updates_;
        store_material(slot, data, size);
    }
    void destroy_material(std::uint32_t slot) override {
        if (materials_.erase(slot) == 0) {
            ++invalid_destroys_;
            return;
        }
        ++materials_destroyed_;
        free_material_slots_.push_back(slot);
    }
    // The slots still free: the capacity minus the slots in use (this fake frees at once).
    [[nodiscard]] std::uint32_t free_texture_slots() const noexcept override {
        return texture_capacity_ -
               (next_texture_slot_ - static_cast<std::uint32_t>(free_texture_slots_.size()));
    }
    [[nodiscard]] std::uint32_t free_material_slots() const noexcept override {
        return material_capacity_ -
               (next_material_slot_ - static_cast<std::uint32_t>(free_material_slots_.size()));
    }

    [[nodiscard]] std::size_t materials_created() const {
        return materials_created_;
    }
    [[nodiscard]] std::size_t materials_destroyed() const {
        return materials_destroyed_;
    }
    [[nodiscard]] std::size_t live_materials() const {
        return materials_.size();
    }
    [[nodiscard]] std::size_t material_updates() const {
        return material_updates_;
    }
    // The bytes last written to a live material slot (empty for a free slot).
    [[nodiscard]] const std::vector<std::uint8_t>& material_bytes(std::uint32_t slot) const {
        static const std::vector<std::uint8_t> kNone;
        const auto it = materials_.find(slot);
        return it != materials_.end() ? it->second : kNone;
    }
    void set_material_capacity(std::uint32_t capacity) {
        material_capacity_ = capacity;
    }

    void update_lights(const void*, std::uint32_t) override {
        ++light_uploads_;
    }

    void bind_shadow_map_array(rhi::ImageHandle) override {}

    [[nodiscard]] rhi::ImageHandle shadow_map_image() const override {
        return {};
    }

    void update_shadow_cascades(const void*, std::uint32_t) override {
        ++cascade_uploads_;
    }

    bool render_frame(const std::function<void(rhi::CommandList&)>&) override {
        return false;
    }

private:
    struct Buffer {
        rhi::BufferUsage usage = rhi::BufferUsage::None;
        std::vector<std::uint8_t> bytes;
    };

    void store_material(std::uint32_t slot, const void* data, std::size_t size) {
        std::vector<std::uint8_t>& bytes = materials_[slot];
        bytes.resize(size);
        if (size != 0) {
            std::memcpy(bytes.data(), data, size);
        }
    }

    std::unordered_map<std::uint64_t, Buffer> buffers_;
    std::unordered_map<std::uint64_t, rhi::TextureDesc> textures_;
    std::vector<std::uint32_t> free_texture_slots_;
    std::uint32_t next_texture_slot_ = 0;
    std::uint32_t texture_capacity_ = 1024;
    std::size_t textures_created_ = 0;
    std::size_t textures_destroyed_ = 0;
    std::size_t creation_attempts_ = 0;
    std::size_t upload_attempts_ = 0;
    std::size_t fail_creation_at_ = 0;
    std::size_t fail_upload_at_ = 0;
    std::size_t buffers_created_ = 0;
    std::size_t buffers_destroyed_ = 0;
    std::size_t uploads_ = 0;
    std::uint64_t next_id_ = 1;
    std::unordered_map<std::uint32_t, std::vector<std::uint8_t>> materials_;
    std::vector<std::uint32_t> free_material_slots_;
    std::uint32_t next_material_slot_ = 0;
    std::uint32_t material_capacity_ = 256;
    std::size_t materials_created_ = 0;
    std::size_t materials_destroyed_ = 0;
    std::size_t invalid_destroys_ = 0;
    std::size_t graphics_pipelines_created_ = 0;
    std::size_t compute_pipelines_created_ = 0;
    std::size_t light_uploads_ = 0;
    std::size_t cascade_uploads_ = 0;
    std::size_t material_updates_ = 0;
};

} // namespace aurore::test
