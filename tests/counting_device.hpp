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
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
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
    // Destroys of a buffer, texture, material slot or sampled image that is not live (never created
    // or already destroyed): a leak-free, double-free-free owner keeps this at 0.
    [[nodiscard]] std::size_t invalid_destroys() const {
        return invalid_destroys_;
    }

    // The next creation/upload with this 1-based ordinal (counted over the device's lifetime)
    // throws std::runtime_error. 0 disables.
    void fail_creation_at(std::size_t ordinal) {
        fail_creation_at_ = ordinal;
    }
    // While set, every create_texture call with a valid description throws std::runtime_error.
    void throw_texture_creation(bool enabled) {
        throw_texture_creation_ = enabled;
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
        if (bound_environment_diffuse_ == buffer) {
            bound_environment_diffuse_ = {};
            bound_environment_diffuse_offset_ = 0;
        }
    }

    // Every image made by create_image gets a distinct valid handle and is tracked with its desc
    // (0036:T001: the scene renderer's HDR and depth targets), like the sampled images below.
    rhi::ImageHandle create_image(const rhi::ImageDesc& desc) override {
        ++images_created_;
        const rhi::ImageHandle handle{.id = next_id_++};
        images_[handle.id] = desc;
        return handle;
    }
    [[nodiscard]] std::size_t images_created() const {
        return images_created_;
    }
    [[nodiscard]] std::size_t live_images() const {
        return images_.size();
    }
    // The desc a live create_image image was made with (nullptr for an unknown/destroyed one).
    [[nodiscard]] const rhi::ImageDesc* image_desc(rhi::ImageHandle image) const {
        const auto it = images_.find(image.id);
        return it != images_.end() ? &it->second : nullptr;
    }
    void destroy_image(rhi::ImageHandle image) override {
        if (!image.valid()) {
            return;
        }
        if (images_.erase(image.id) != 0) {
            return;
        }
        if (sampled_images_.erase(image.id) == 0) {
            ++invalid_destroys_;
            return;
        }
        ++sampled_images_destroyed_;
        if (bound_environment_cube_ == image) {
            bound_environment_cube_ = {};
        }
        if (bound_environment_brdf_ == image) {
            bound_environment_brdf_ = {};
        }
        for (rhi::ImageHandle* bound :
             {&bound_atmosphere_.transmittance, &bound_atmosphere_.multi_scattering,
              &bound_atmosphere_.sky_view, &bound_atmosphere_.aerial_perspective}) {
            if (*bound == image) {
                *bound = {};
            }
        }
        if (bound_fog_ == image) {
            bound_fog_ = {};
        }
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

    rhi::PipelineHandle create_graphics_pipeline(const rhi::GraphicsPipelineDesc& desc) override {
        ++graphics_pipelines_created_;
        const rhi::PipelineHandle handle{.id = next_id_++};
        graphics_pipeline_depths_.push_back({.pipeline = handle,
                                             .depth_test = desc.depth_test_enable,
                                             .depth_write = desc.depth_write_enable,
                                             .depth_compare = desc.depth_compare,
                                             .depth_only = desc.depth_only});
        vertex_shader_hashes_[handle.id] = std::hash<std::string_view>{}(
            std::string_view(reinterpret_cast<const char*>(desc.vertex_shader.spirv.data()),
                             desc.vertex_shader.spirv.size()));
        return handle;
    }
    rhi::PipelineHandle create_compute_pipeline(const rhi::ComputePipelineDesc&) override {
        ++compute_pipelines_created_;
        const rhi::PipelineHandle handle{.id = next_id_++};
        compute_pipeline_ids_.insert(handle.id);
        return handle;
    }
    void destroy_pipeline(rhi::PipelineHandle) override {}

    // The depth state of every graphics pipeline created, in creation order (0037:T003d).
    struct GraphicsPipelineDepth {
        rhi::PipelineHandle pipeline{};
        bool depth_test = false;
        bool depth_write = false;
        rhi::CompareOp depth_compare = rhi::CompareOp::Less;
        bool depth_only = false;
    };
    [[nodiscard]] const std::vector<GraphicsPipelineDepth>& graphics_pipeline_depths() const {
        return graphics_pipeline_depths_;
    }

    // A hash of the vertex stage's SPIR-V a graphics pipeline was created with (0038:T003a), or 0.
    [[nodiscard]] std::size_t vertex_shader_hash(rhi::PipelineHandle pipeline) const {
        const auto found = vertex_shader_hashes_.find(pipeline.id);
        return found != vertex_shader_hashes_.end() ? found->second : 0;
    }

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
        if (throw_texture_creation_) {
            throw std::runtime_error("CountingDevice: injected create_texture failure");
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

    // Mirrors the real backend's contract (ADR-0023 section 4): an invalid desc or data span
    // returns an invalid handle; every created image gets a distinct valid handle; destroy_image
    // of a sampled image that is not live counts as an invalid destroy (a leak-free, double-free-
    // free owner keeps invalid_destroys() at 0). Destroying a bound image restores its placeholder
    // (a null request), like the backend.
    [[nodiscard]] rhi::ImageHandle create_sampled_image(const rhi::SampledImageDesc& desc,
                                                        std::span<const std::byte> data) override {
        ++sampled_image_attempts_;
        if (sampled_image_attempts_ == fail_sampled_image_at_) {
            return {};
        }
        if (rhi::sampled_image_desc_error(desc, data.size()) != nullptr) {
            return {};
        }
        ++sampled_images_created_;
        const rhi::ImageHandle handle{.id = next_id_++};
        sampled_images_[handle.id] = desc;
        return handle;
    }
    // Fault injection for the environment build (0024:T003): the n-th (1-based, counted from now
    // on) create_sampled_image call returns an invalid handle, and the n-th valid
    // run_compute_job call returns false (fail) or throws std::runtime_error (throw).
    void fail_sampled_image_at(std::size_t n) {
        fail_sampled_image_at_ = sampled_image_attempts_ + n;
    }
    void fail_compute_job_at(std::size_t n) {
        fail_compute_job_at_ = compute_job_attempts_ + n;
    }
    void throw_in_compute_job_at(std::size_t n) {
        throw_compute_job_at_ = compute_job_attempts_ + n;
    }
    void bind_environment(rhi::ImageHandle cube, rhi::ImageHandle brdf_lookup) override {
        const auto usable = [this](rhi::ImageHandle handle, bool want_cube) {
            const auto it = sampled_images_.find(handle.id);
            return it != sampled_images_.end() && it->second.cube == want_cube &&
                   (want_cube || it->second.array_layers == 1);
        };
        if ((cube.valid() && !usable(cube, true)) ||
            (brdf_lookup.valid() && !usable(brdf_lookup, false))) {
            ++rejected_environment_binds_;
            return;
        }
        ++environment_binds_;
        bound_environment_cube_ = cube;
        bound_environment_brdf_ = brdf_lookup;
    }
    void update_environment(const void* data, std::size_t size) override {
        if (size != rhi::kEnvironmentParamsSize) {
            throw std::runtime_error("CountingDevice: update_environment size mismatch");
        }
        ++environment_uploads_;
        environment_bytes_.resize(size);
        std::memcpy(environment_bytes_.data(), data, size);
    }

    [[nodiscard]] std::size_t sampled_images_created() const {
        return sampled_images_created_;
    }
    // Every create_sampled_image call, refused or not (0036:T002c: a refused fog size is not
    // retried every frame).
    [[nodiscard]] std::size_t sampled_image_attempts() const {
        return sampled_image_attempts_;
    }
    [[nodiscard]] std::size_t sampled_images_destroyed() const {
        return sampled_images_destroyed_;
    }
    [[nodiscard]] std::size_t live_sampled_images() const {
        return sampled_images_.size();
    }
    // The desc a live sampled image was created with (nullptr for an unknown/destroyed one).
    [[nodiscard]] const rhi::SampledImageDesc* sampled_image_desc(rhi::ImageHandle image) const {
        const auto it = sampled_images_.find(image.id);
        return it != sampled_images_.end() ? &it->second : nullptr;
    }
    // Calls of bind_environment that bound (and the ones refused for an unusable handle) and of
    // update_environment: the device-global environment state a preview renderer must never write.
    [[nodiscard]] std::size_t environment_binds() const {
        return environment_binds_;
    }
    [[nodiscard]] std::size_t rejected_environment_binds() const {
        return rejected_environment_binds_;
    }
    [[nodiscard]] std::size_t environment_uploads() const {
        return environment_uploads_;
    }
    [[nodiscard]] rhi::ImageHandle bound_environment_cube() const {
        return bound_environment_cube_;
    }
    [[nodiscard]] rhi::ImageHandle bound_environment_brdf_lookup() const {
        return bound_environment_brdf_;
    }
    [[nodiscard]] const std::vector<std::uint8_t>& environment_bytes() const {
        return environment_bytes_;
    }

    // Mirrors Device::bind_environment_diffuse (ADR-0033 section 2 amendment, 0035:T002b): a null
    // handle unbinds; a non-null one must be a live buffer with StorageBuffer usage holding
    // kEnvironmentDiffuseShSize bytes at `offset`, otherwise the call is refused and changes
    // nothing. Applied at once (this fake has no frames); destroy_buffer of the bound buffer
    // unbinds it.
    void bind_environment_diffuse(rhi::BufferHandle buffer, std::size_t offset) override {
        if (buffer.valid()) {
            const auto it = buffers_.find(buffer.id);
            if (it == buffers_.end() ||
                !rhi::has_flag(it->second.usage, rhi::BufferUsage::StorageBuffer) ||
                offset > it->second.bytes.size() ||
                it->second.bytes.size() - offset < rhi::kEnvironmentDiffuseShSize) {
                ++rejected_environment_diffuse_binds_;
                return;
            }
        }
        ++environment_diffuse_binds_;
        bound_environment_diffuse_ = buffer;
        bound_environment_diffuse_offset_ = buffer.valid() ? offset : 0;
    }
    // Calls of bind_environment_diffuse that bound or unbound (and the ones refused).
    [[nodiscard]] std::size_t environment_diffuse_binds() const {
        return environment_diffuse_binds_;
    }
    [[nodiscard]] std::size_t rejected_environment_diffuse_binds() const {
        return rejected_environment_diffuse_binds_;
    }
    // The bound diffuse source (null = the CPU coefficients) and its offset (0 when unbound).
    [[nodiscard]] rhi::BufferHandle bound_environment_diffuse() const {
        return bound_environment_diffuse_;
    }
    [[nodiscard]] std::size_t bound_environment_diffuse_offset() const {
        return bound_environment_diffuse_offset_;
    }

    // Mirrors Device::bind_atmosphere (ADR-0033 section 2, 0035:T001): a non-null handle must be a
    // live sampled image of the right shape (the first three single-layer non-cube 2D images, the
    // aerial perspective a 3D image), otherwise the whole call is refused and changes nothing; a
    // null handle restores the placeholder (a null bound handle here). Applied at once (this fake
    // has no frames in flight); destroy_image of a bound image restores its placeholder.
    void bind_atmosphere(const rhi::AtmosphereImages& images) override {
        const auto usable = [this](rhi::ImageHandle handle, bool want_volume) {
            if (!handle.valid()) {
                return true;
            }
            const auto it = sampled_images_.find(handle.id);
            return it != sampled_images_.end() && !it->second.cube &&
                   it->second.array_layers == 1 && (it->second.depth > 1) == want_volume;
        };
        if (!usable(images.transmittance, false) || !usable(images.multi_scattering, false) ||
            !usable(images.sky_view, false) || !usable(images.aerial_perspective, true)) {
            ++rejected_atmosphere_binds_;
            return;
        }
        ++atmosphere_binds_;
        bound_atmosphere_ = images;
    }
    [[nodiscard]] std::size_t atmosphere_binds() const {
        return atmosphere_binds_;
    }
    [[nodiscard]] std::size_t rejected_atmosphere_binds() const {
        return rejected_atmosphere_binds_;
    }
    // The bound atmosphere images (a null handle = that binding's placeholder).
    [[nodiscard]] const rhi::AtmosphereImages& bound_atmosphere() const {
        return bound_atmosphere_;
    }
    // Mirrors Device::update_atmosphere (0035:T001a) like update_environment: a size other than
    // kAtmosphereParamsSize throws; otherwise counts the call and keeps the last record's bytes.
    void update_atmosphere(const void* data, std::size_t size) override {
        if (size != rhi::kAtmosphereParamsSize) {
            throw std::runtime_error("CountingDevice: update_atmosphere size mismatch");
        }
        ++atmosphere_uploads_;
        atmosphere_bytes_.resize(size);
        std::memcpy(atmosphere_bytes_.data(), data, size);
    }
    [[nodiscard]] std::size_t atmosphere_uploads() const {
        return atmosphere_uploads_;
    }
    [[nodiscard]] const std::vector<std::uint8_t>& atmosphere_bytes() const {
        return atmosphere_bytes_;
    }

    // The description a live sampled image was created with (empty once destroyed, 0036:T002).
    [[nodiscard]] std::optional<rhi::SampledImageDesc>
    sampled_image_info(rhi::ImageHandle image) const {
        const auto it = sampled_images_.find(image.id);
        if (it == sampled_images_.end()) {
            return std::nullopt;
        }
        return it->second;
    }

    // Mirrors Device::bind_fog (ADR-0034 section 6, 0036:T002) like bind_atmosphere: a non-null
    // handle must be a live sampled 3D image, otherwise the call is refused and changes nothing.
    void bind_fog(rhi::ImageHandle volume) override {
        if (volume.valid()) {
            const auto it = sampled_images_.find(volume.id);
            if (it == sampled_images_.end() || it->second.cube || it->second.array_layers != 1 ||
                it->second.depth <= 1) {
                ++rejected_fog_binds_;
                return;
            }
        }
        ++fog_binds_;
        bound_fog_ = volume;
    }
    [[nodiscard]] std::size_t fog_binds() const {
        return fog_binds_;
    }
    [[nodiscard]] std::size_t rejected_fog_binds() const {
        return rejected_fog_binds_;
    }
    // The bound fog volume (a null handle = the placeholder).
    [[nodiscard]] rhi::ImageHandle bound_fog() const {
        return bound_fog_;
    }
    // Mirrors Device::update_fog (0036:T002) like update_atmosphere.
    void update_fog(const void* data, std::size_t size) override {
        if (size != rhi::kFogParamsSize) {
            throw std::runtime_error("CountingDevice: update_fog size mismatch");
        }
        ++fog_uploads_;
        fog_bytes_.resize(size);
        std::memcpy(fog_bytes_.data(), data, size);
    }
    [[nodiscard]] std::size_t fog_uploads() const {
        return fog_uploads_;
    }
    [[nodiscard]] const std::vector<std::uint8_t>& fog_bytes() const {
        return fog_bytes_;
    }
    // Mirrors Device::update_terrain (0037:T002a) like update_fog.
    void update_terrain(const void* data, std::size_t size) override {
        if (size != rhi::kTerrainParamsSize) {
            throw std::runtime_error("CountingDevice: update_terrain size mismatch");
        }
        ++terrain_uploads_;
        terrain_bytes_.resize(size);
        std::memcpy(terrain_bytes_.data(), data, size);
    }
    // Mirrors Device::update_vegetation (0038:T003) like update_terrain.
    void update_vegetation(const void* data, std::size_t size) override {
        if (size != rhi::kVegetationParamsSize) {
            throw std::runtime_error("CountingDevice: update_vegetation size mismatch");
        }
        ++vegetation_uploads_;
        vegetation_bytes_.resize(size);
        std::memcpy(vegetation_bytes_.data(), data, size);
    }
    [[nodiscard]] std::size_t vegetation_uploads() const {
        return vegetation_uploads_;
    }
    [[nodiscard]] const std::vector<std::uint8_t>& vegetation_bytes() const {
        return vegetation_bytes_;
    }
    [[nodiscard]] std::size_t terrain_uploads() const {
        return terrain_uploads_;
    }
    [[nodiscard]] const std::vector<std::uint8_t>& terrain_bytes() const {
        return terrain_bytes_;
    }

    // compute_job_desc_error against this fake's live sampled images and buffers, as the backend.
    [[nodiscard]] const char* compute_resources_error(const rhi::ComputeJobDesc& desc) const {
        const auto image_info_of =
            [this](rhi::ImageHandle handle) -> std::optional<rhi::ComputeJobImageInfo> {
            const auto it = sampled_images_.find(handle.id);
            if (it == sampled_images_.end()) {
                return std::nullopt;
            }
            return rhi::ComputeJobImageInfo{.cube = it->second.cube,
                                            .usage = it->second.usage,
                                            .mip_levels = it->second.mip_levels,
                                            .array_layers = it->second.array_layers,
                                            .depth = it->second.depth};
        };
        const auto buffer_info_of =
            [this](rhi::BufferHandle handle) -> std::optional<rhi::ComputeJobBufferInfo> {
            const auto it = buffers_.find(handle.id);
            if (it == buffers_.end()) {
                return std::nullopt;
            }
            return rhi::ComputeJobBufferInfo{.size = it->second.bytes.size(),
                                             .usage = it->second.usage};
        };
        return rhi::compute_job_desc_error(desc, image_info_of, buffer_info_of);
    }

    // Mirrors Device::run_compute_job (ADR-0023 section 4, 0024:T001a): an invalid job (the same
    // compute_job_desc_error as the backend) or an empty callback is refused and never calls
    // `record`; a valid one calls it once with a command list that records transitions and
    // dispatches and, like the backend, throws std::invalid_argument for a range outside the
    // image or an image that is not live.
    bool run_compute_job(const rhi::ComputeJobDesc& desc,
                         const std::function<void(rhi::CommandList&)>& record) override {
        const char* error = compute_resources_error(desc);
        if (error == nullptr && !record) {
            error = "the record callback is empty";
        }
        if (error != nullptr) {
            ++rejected_compute_jobs_;
            last_compute_job_error_ = error;
            return false;
        }
        ++compute_job_attempts_;
        if (compute_job_attempts_ == throw_compute_job_at_) {
            throw std::runtime_error("CountingDevice: injected compute job exception");
        }
        if (compute_job_attempts_ == fail_compute_job_at_) {
            ++rejected_compute_jobs_;
            last_compute_job_error_ = "injected failure";
            return false;
        }
        if (in_compute_job_) {
            ++rejected_compute_jobs_;
            last_compute_job_error_ = "a job is already recording";
            return false;
        }
        job_commands_.reset();
        // A scope guard, not a catch-and-rethrow: TD-0005 (Windows clang-cl ASan) crashes on
        // rethrowing from a handler.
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
        } scope(in_compute_job_);
        record(job_commands_);
        job_log_.push_back(
            {.transitions = job_commands_.transitions, .dispatches = job_commands_.dispatches});
        ++compute_jobs_run_;
        return true;
    }

    // One transition recorded by a compute job's command list (the subresource-range overload).
    struct RecordedTransition {
        rhi::ImageHandle image;
        rhi::ImageSubresourceRange range;
        rhi::ResourceState before = rhi::ResourceState::Undefined;
        rhi::ResourceState after = rhi::ResourceState::Undefined;
    };
    [[nodiscard]] std::size_t compute_jobs_run() const {
        return compute_jobs_run_;
    }
    [[nodiscard]] std::size_t rejected_compute_jobs() const {
        return rejected_compute_jobs_;
    }
    // The cause of the last refused job ("" before any).
    [[nodiscard]] const std::string& last_compute_job_error() const {
        return last_compute_job_error_;
    }
    // What the last job that ran recorded.
    [[nodiscard]] const std::vector<RecordedTransition>& last_job_transitions() const {
        return job_commands_.transitions;
    }
    [[nodiscard]] std::uint32_t last_job_dispatches() const {
        return job_commands_.dispatches;
    }
    // Every job that ran, in order: its transitions and its dispatch count.
    struct JobRecord {
        std::vector<RecordedTransition> transitions;
        std::uint32_t dispatches = 0;
    };
    [[nodiscard]] const std::vector<JobRecord>& job_log() const {
        return job_log_;
    }

    // render_frame returns false and records nothing unless frames are enabled (the default keeps
    // every renderer test on its no-frame path); with frames enabled it calls the callback once
    // with a FrameCommandList and returns true.
    void enable_frames(bool enabled) {
        frames_enabled_ = enabled;
    }
    bool render_frame(const std::function<void(rhi::CommandList&)>& record) override {
        if (!frames_enabled_ || in_compute_job_) {
            return false;
        }
        frame_commands_.reset();
        if (record) {
            record(frame_commands_);
        }
        ++frames_rendered_;
        return true;
    }
    [[nodiscard]] std::size_t frames_rendered() const {
        return frames_rendered_;
    }
    [[nodiscard]] std::span<const rhi::GpuPassTiming> gpu_timings() override {
        return frame_commands_.timings;
    }

    // One accepted CommandList::bind_compute_resources call of a frame.
    struct ComputeBind {
        rhi::PipelineHandle pipeline;
        rhi::ComputeJobDesc resources;
    };

    // The command list a compute job records into. Every graphics command is a no-op: only
    // transitions and dispatches are observable.
    class JobCommandList final : public rhi::CommandList {
    public:
        JobCommandList(const std::unordered_map<std::uint64_t, rhi::SampledImageDesc>& images,
                       const std::unordered_set<std::uint64_t>& compute_pipelines)
            : images_(images), compute_pipelines_(compute_pipelines) {}

        std::vector<RecordedTransition> transitions;
        std::uint32_t dispatches = 0;

        void reset() {
            transitions.clear();
            dispatches = 0;
        }

        // Frame and graphics commands throw like the backend's job command list.
        void transition_swapchain_image(rhi::SwapchainImageBarrier) override {
            reject("transition_swapchain_image");
        }
        void begin_rendering(const float*, rhi::ImageHandle, float) override {
            reject("begin_rendering");
        }
        void end_rendering() override {
            reject("end_rendering");
        }
        void begin_shadow_rendering(rhi::ImageHandle, std::uint32_t, std::uint32_t,
                                    float) override {
            reject("begin_shadow_rendering");
        }
        void begin_offscreen_rendering(const rhi::OffscreenRenderingDesc&) override {
            reject("begin_offscreen_rendering");
        }
        void bind_pipeline(rhi::PipelineHandle pipeline) override {
            if (!compute_pipelines_.contains(pipeline.id)) {
                throw std::logic_error("a compute job can only bind compute pipelines");
            }
        }
        void bind_vertex_buffer(rhi::BufferHandle) override {
            reject("bind_vertex_buffer");
        }
        void bind_vertex_buffers(std::uint32_t, std::span<const rhi::BufferHandle>,
                                 std::span<const std::uint64_t>) override {
            reject("bind_vertex_buffers");
        }
        void bind_index_buffer(rhi::BufferHandle) override {
            reject("bind_index_buffer");
        }
        void draw(std::uint32_t) override {
            reject("draw");
        }
        void draw_indexed(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override {
            reject("draw_indexed");
        }
        void draw_indexed_indirect(rhi::BufferHandle, std::uint64_t, std::uint32_t,
                                   std::uint32_t) override {
            reject("draw_indexed_indirect");
        }
        void push_constants(rhi::PipelineHandle, const void*, std::uint32_t) override {}
        void transition_image(rhi::ImageHandle, rhi::ResourceState, rhi::ResourceState) override {}
        void transition_image(rhi::ImageHandle image, const rhi::ImageSubresourceRange& range,
                              rhi::ResourceState before, rhi::ResourceState after) override {
            const auto it = images_.find(image.id);
            if (it == images_.end()) {
                throw std::invalid_argument(
                    "CountingDevice: transition_image: the image is not live");
            }
            if (const char* error = rhi::image_subresource_range_error(range, it->second.mip_levels,
                                                                       it->second.array_layers);
                error != nullptr) {
                throw std::invalid_argument(std::string("CountingDevice: transition_image: ") +
                                            error);
            }
            transitions.push_back(
                {.image = image, .range = range, .before = before, .after = after});
        }
        void dispatch(std::uint32_t, std::uint32_t, std::uint32_t) override {
            ++dispatches;
        }
        // A job's set is fixed by its ComputeJobDesc, like the backend.
        void bind_compute_resources(rhi::PipelineHandle, const rhi::ComputeJobDesc&) override {
            throw std::logic_error("bind_compute_resources is only available inside render_frame");
        }
        void bind_pass_inputs(rhi::PipelineHandle, const rhi::PassInputs&) override {
            reject("bind_pass_inputs");
        }
        void memory_barrier(rhi::ResourceState, rhi::ResourceState) override {}

    private:
        static void reject(const char* command) {
            throw std::logic_error(std::string("a compute job cannot record ") + command);
        }

        const std::unordered_map<std::uint64_t, rhi::SampledImageDesc>& images_;
        const std::unordered_set<std::uint64_t>& compute_pipelines_;
    };

    // pass_inputs_error against this fake's live create_image images, as the backend.
    [[nodiscard]] const char* pass_inputs_error(const rhi::PassInputs& inputs) const {
        const auto info_of =
            [this](rhi::ImageHandle handle) -> std::optional<rhi::PassInputImageInfo> {
            const auto it = images_.find(handle.id);
            if (it == images_.end()) {
                return std::nullopt;
            }
            return rhi::PassInputImageInfo{.format = it->second.format,
                                           .usage = it->second.usage,
                                           .width = it->second.width,
                                           .height = it->second.height,
                                           .array_layers = it->second.array_layers};
        };
        return rhi::pass_inputs_error(inputs, info_of);
    }

    // One accepted CommandList::bind_pass_inputs call of a frame.
    struct PassInputBind {
        rhi::PipelineHandle pipeline;
        rhi::PassInputs inputs;
    };
    // One whole-image transition of a frame (the overload without a subresource range).
    struct ImageTransition {
        rhi::ImageHandle image;
        rhi::ResourceState before = rhi::ResourceState::Undefined;
        rhi::ResourceState after = rhi::ResourceState::Undefined;
    };
    // The frame's commands in order, for wiring tests: what was begun, bound and drawn.
    enum class FrameEvent {
        BeginOffscreen,
        EndRendering,
        BindPipeline,
        BindPassInputs,
        Draw,
        DrawIndexed,
        DrawIndexedIndirect,
        Transition,
        Dispatch,
    };

    // The command list of an enabled frame: bind_compute_resources is validated like the backend
    // (std::invalid_argument for an invalid desc or a pipeline that is not compute,
    // std::runtime_error past kMaxComputeBindsPerFrame binds in one frame) and recorded; the
    // subresource transitions and dispatches are recorded; every graphics command is a no-op.
    class FrameCommandList final : public rhi::CommandList {
    public:
        explicit FrameCommandList(const CountingDevice& device) : device_(device) {}

        // Record pass names without inventing GPU durations on the CPU.
        std::vector<rhi::GpuPassTiming> timings;
        std::size_t labels_ended = 0;
        void begin_label(std::string_view name) override {
            timings.push_back({std::string(name), std::nullopt});
        }
        void end_label() noexcept override {
            ++labels_ended;
        }

        std::vector<ComputeBind> compute_binds;
        std::vector<RecordedTransition> transitions;
        // The draw_indexed_indirect calls, in order (0038:T003).
        struct IndirectDraw {
            rhi::BufferHandle buffer;
            std::uint64_t offset = 0;
            std::uint32_t draw_count = 0;
            std::uint32_t stride = 0;
        };
        std::vector<IndirectDraw> indirect_draws;
        std::uint32_t dispatches = 0;
        std::vector<PassInputBind> pass_input_binds;
        std::vector<ImageTransition> image_transitions;
        std::vector<rhi::OffscreenRenderingDesc> offscreen_renderings;
        std::vector<rhi::PipelineHandle> bound_pipelines;
        std::vector<FrameEvent> events;
        std::uint32_t draws = 0;
        // Every push_constants call's pipeline and bytes, in order (0036:T002).
        std::vector<std::pair<rhi::PipelineHandle, std::vector<std::uint8_t>>> push_constant_log;
        // Every memory_barrier call, with the number of dispatches recorded before it (0036:T002b).
        struct MemoryBarrier {
            rhi::ResourceState before;
            rhi::ResourceState after;
            std::uint32_t dispatches_before;
        };
        std::vector<MemoryBarrier> memory_barriers;

        void reset() {
            timings.clear();
            labels_ended = 0;
            compute_binds.clear();
            transitions.clear();
            dispatches = 0;
            pass_input_binds.clear();
            image_transitions.clear();
            offscreen_renderings.clear();
            bound_pipelines.clear();
            events.clear();
            draws = 0;
            push_constant_log.clear();
            memory_barriers.clear();
        }

        void transition_swapchain_image(rhi::SwapchainImageBarrier) override {}
        void begin_rendering(const float*, rhi::ImageHandle, float) override {}
        void end_rendering() override {
            events.push_back(FrameEvent::EndRendering);
        }
        void begin_shadow_rendering(rhi::ImageHandle, std::uint32_t, std::uint32_t,
                                    float) override {}
        void begin_offscreen_rendering(const rhi::OffscreenRenderingDesc& desc) override {
            offscreen_renderings.push_back(desc);
            events.push_back(FrameEvent::BeginOffscreen);
        }
        void bind_pipeline(rhi::PipelineHandle pipeline) override {
            bound_pipelines.push_back(pipeline);
            events.push_back(FrameEvent::BindPipeline);
        }
        void bind_vertex_buffer(rhi::BufferHandle) override {}
        void bind_vertex_buffers(std::uint32_t, std::span<const rhi::BufferHandle>,
                                 std::span<const std::uint64_t>) override {}
        void bind_index_buffer(rhi::BufferHandle) override {}
        void draw(std::uint32_t) override {
            ++draws;
            events.push_back(FrameEvent::Draw);
        }
        void draw_indexed(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override {
            events.push_back(FrameEvent::DrawIndexed);
        }
        void draw_indexed_indirect(rhi::BufferHandle buffer, std::uint64_t offset,
                                   std::uint32_t draw_count, std::uint32_t stride) override {
            indirect_draws.push_back({buffer, offset, draw_count, stride});
            events.push_back(FrameEvent::DrawIndexedIndirect);
        }
        void push_constants(rhi::PipelineHandle pipeline, const void* data,
                            std::uint32_t size) override {
            const auto* bytes = static_cast<const std::uint8_t*>(data);
            push_constant_log.emplace_back(pipeline,
                                           std::vector<std::uint8_t>(bytes, bytes + size));
        }
        void transition_image(rhi::ImageHandle image, rhi::ResourceState before,
                              rhi::ResourceState after) override {
            image_transitions.push_back({.image = image, .before = before, .after = after});
            events.push_back(FrameEvent::Transition);
        }
        void transition_image(rhi::ImageHandle image, const rhi::ImageSubresourceRange& range,
                              rhi::ResourceState before, rhi::ResourceState after) override {
            const auto it = device_.sampled_images_.find(image.id);
            if (it == device_.sampled_images_.end()) {
                throw std::invalid_argument(
                    "CountingDevice: transition_image: the image is not live");
            }
            if (const char* error = rhi::image_subresource_range_error(range, it->second.mip_levels,
                                                                       it->second.array_layers);
                error != nullptr) {
                throw std::invalid_argument(std::string("CountingDevice: transition_image: ") +
                                            error);
            }
            transitions.push_back(
                {.image = image, .range = range, .before = before, .after = after});
        }
        void dispatch(std::uint32_t, std::uint32_t, std::uint32_t) override {
            ++dispatches;
            events.push_back(FrameEvent::Dispatch);
        }
        void bind_pass_inputs(rhi::PipelineHandle pipeline,
                              const rhi::PassInputs& inputs) override {
            if (device_.compute_pipeline_ids_.contains(pipeline.id) || !pipeline.valid()) {
                throw std::invalid_argument("bind_pass_inputs: not a live graphics pipeline");
            }
            if (const char* error = device_.pass_inputs_error(inputs); error != nullptr) {
                throw std::invalid_argument(std::string("bind_pass_inputs: ") + error);
            }
            if (pass_input_binds.size() >= rhi::kMaxPassInputBindsPerFrame) {
                throw std::runtime_error(
                    "bind_pass_inputs: kMaxPassInputBindsPerFrame binds already recorded");
            }
            pass_input_binds.push_back({.pipeline = pipeline, .inputs = inputs});
            events.push_back(FrameEvent::BindPassInputs);
        }
        void bind_compute_resources(rhi::PipelineHandle pipeline,
                                    const rhi::ComputeJobDesc& resources) override {
            if (!device_.compute_pipeline_ids_.contains(pipeline.id)) {
                throw std::invalid_argument("bind_compute_resources: not a live compute pipeline");
            }
            if (const char* error = device_.compute_resources_error(resources); error != nullptr) {
                throw std::invalid_argument(std::string("bind_compute_resources: ") + error);
            }
            if (compute_binds.size() >= rhi::kMaxComputeBindsPerFrame) {
                throw std::runtime_error(
                    "bind_compute_resources: kMaxComputeBindsPerFrame binds already recorded");
            }
            compute_binds.push_back({.pipeline = pipeline, .resources = resources});
        }
        void memory_barrier(rhi::ResourceState before, rhi::ResourceState after) override {
            memory_barriers.push_back(
                {.before = before, .after = after, .dispatches_before = dispatches});
        }

    private:
        const CountingDevice& device_;
    };
    // What the last enabled frame recorded.
    [[nodiscard]] const FrameCommandList& last_frame() const {
        return frame_commands_;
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
    bool throw_texture_creation_ = false;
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
    std::unordered_map<std::uint64_t, std::size_t> vertex_shader_hashes_;
    std::vector<GraphicsPipelineDepth> graphics_pipeline_depths_;
    std::size_t compute_pipelines_created_ = 0;
    std::size_t light_uploads_ = 0;
    std::size_t cascade_uploads_ = 0;
    std::size_t material_updates_ = 0;
    std::unordered_map<std::uint64_t, rhi::SampledImageDesc> sampled_images_;
    std::unordered_map<std::uint64_t, rhi::ImageDesc> images_;
    std::size_t images_created_ = 0;
    std::size_t sampled_images_created_ = 0;
    std::size_t sampled_images_destroyed_ = 0;
    std::size_t environment_binds_ = 0;
    std::size_t rejected_environment_binds_ = 0;
    std::size_t environment_uploads_ = 0;
    rhi::ImageHandle bound_environment_cube_{};
    rhi::ImageHandle bound_environment_brdf_{};
    std::vector<std::uint8_t> environment_bytes_;
    std::size_t environment_diffuse_binds_ = 0;
    std::size_t rejected_environment_diffuse_binds_ = 0;
    rhi::BufferHandle bound_environment_diffuse_{};
    std::size_t bound_environment_diffuse_offset_ = 0;
    bool in_compute_job_ = false;
    std::size_t compute_jobs_run_ = 0;
    std::size_t rejected_compute_jobs_ = 0;
    std::string last_compute_job_error_;
    std::vector<JobRecord> job_log_;
    std::size_t sampled_image_attempts_ = 0;
    std::size_t fail_sampled_image_at_ = 0;
    std::size_t compute_job_attempts_ = 0;
    std::size_t fail_compute_job_at_ = 0;
    std::size_t throw_compute_job_at_ = 0;
    std::unordered_set<std::uint64_t> compute_pipeline_ids_;
    JobCommandList job_commands_{sampled_images_, compute_pipeline_ids_};
    std::size_t atmosphere_binds_ = 0;
    std::size_t rejected_atmosphere_binds_ = 0;
    rhi::AtmosphereImages bound_atmosphere_{};
    std::size_t atmosphere_uploads_ = 0;
    std::vector<std::uint8_t> atmosphere_bytes_;
    std::size_t fog_binds_ = 0;
    std::size_t rejected_fog_binds_ = 0;
    rhi::ImageHandle bound_fog_{};
    std::size_t fog_uploads_ = 0;
    std::vector<std::uint8_t> fog_bytes_;
    std::size_t terrain_uploads_ = 0;
    std::vector<std::uint8_t> terrain_bytes_;
    std::size_t vegetation_uploads_ = 0;
    std::vector<std::uint8_t> vegetation_bytes_;
    bool frames_enabled_ = false;
    std::size_t frames_rendered_ = 0;
    FrameCommandList frame_commands_{*this};
};

} // namespace aurore::test
