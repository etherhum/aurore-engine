#pragma once

#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "fake_rhi.hpp"

namespace aurore::test {

// Identifies the code of a shader stage, to check which shader a pipeline was created from.
[[nodiscard]] inline std::size_t shader_code_hash(const rhi::ShaderModuleDesc& shader) {
    return std::hash<std::string_view>{}(std::string_view(
        reinterpret_cast<const char*>(shader.code.bytes.data()), shader.code.bytes.size()));
}

// GPU-independent Device that RECORDS buffer traffic (NullDevice records nothing and returns the
// same invalid handle for every buffer, so it cannot show that a second resolve does not upload
// again). Every created buffer gets a distinct valid handle; tests read the counters and the bytes
// uploaded to each live buffer (a destroyed buffer's data is dropped). Failure injection makes the
// Nth buffer creation or upload throw, to prove an importer cleans up. Everything else is a
// harmless no-op inherited from FakeDeviceBase.
class CountingDevice final : public FakeDeviceBase {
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
    // Destroys of a buffer, texture or sampled image that is not live (never created or already
    // destroyed): a leak-free, double-free-free owner keeps this at 0.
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
    // The first record of a bound range (GroupBind::range) as `T`.
    template <typename T> [[nodiscard]] T read_record(const rhi::BufferRange& range) const {
        const std::vector<std::uint8_t>& raw = bytes(range.buffer);
        if (range.offset > raw.size() || raw.size() - range.offset < sizeof(T)) {
            throw std::out_of_range("CountingDevice: the range holds no such record");
        }
        T value;
        std::memcpy(&value, raw.data() + range.offset, sizeof(T));
        return value;
    }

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
        buffer_places_.erase(buffer.id);
    }

    // Every image made by create_image gets a distinct valid handle and is tracked with its desc
    // (0036:T001: the scene renderer's HDR and depth targets), like the sampled images below.
    rhi::ImageHandle create_image(const rhi::ImageDesc& desc) override {
        if (++image_attempts_ == fail_image_at_) {
            return {};
        }
        ++images_created_;
        const rhi::ImageHandle handle{.id = next_id_++};
        images_[handle.id] = desc;
        return handle;
    }
    [[nodiscard]] std::size_t images_created() const {
        return images_created_;
    }

    // Shared memory. An image takes 8 bytes a texel and layer, in whole kAlignment pages like a
    // buffer. Placed resources are ordinary images and buffers with a place; what breaks the
    // contract throws: a resource outside its block, or memory destroyed before what lies in it.
    static constexpr std::uint64_t kAlignment = 256;
    struct Place {
        rhi::MemoryHandle memory{};
        std::uint64_t offset = 0;
        std::uint64_t size = 0;
    };
    // The memory types of depth images, to test a device that keeps them apart.
    std::uint32_t depth_memory_types = 1;
    [[nodiscard]] rhi::MemoryRequirements
    memory_requirements(const rhi::ImageDesc& desc) const override {
        const bool depth = desc.format == rhi::Format::D32_SFLOAT;
        return requirements(std::uint64_t{desc.width} * desc.height * desc.array_layers * 8,
                            depth ? depth_memory_types : 1);
    }
    [[nodiscard]] rhi::MemoryRequirements
    memory_requirements(const rhi::BufferDesc& desc) const override {
        return requirements(desc.size, 1 | depth_memory_types);
    }
    rhi::MemoryHandle create_memory(const rhi::MemoryRequirements& needs) override {
        const rhi::MemoryHandle handle{.id = next_id_++};
        memories_[handle.id] = needs;
        return handle;
    }
    void destroy_memory(rhi::MemoryHandle memory) override {
        const auto inside = [&](const auto& place) { return place.second.memory == memory; };
        if (memories_.erase(memory.id) == 0 || std::ranges::any_of(image_places_, inside) ||
            std::ranges::any_of(buffer_places_, inside)) {
            ++invalid_destroys_;
        }
    }
    rhi::ImageHandle create_placed_image(const rhi::ImageDesc& desc, rhi::MemoryHandle memory,
                                         std::uint64_t offset) override {
        const Place place = checked_place(memory_requirements(desc), memory, offset);
        const rhi::ImageHandle handle = create_image(desc);
        image_places_[handle.id] = place;
        return handle;
    }
    rhi::BufferHandle create_placed_buffer(const rhi::BufferDesc& desc, rhi::MemoryHandle memory,
                                           std::uint64_t offset) override {
        const Place place = checked_place(memory_requirements(desc), memory, offset);
        const rhi::BufferHandle handle = create_buffer(desc);
        buffer_places_[handle.id] = place;
        return handle;
    }
    [[nodiscard]] const Place& place(rhi::ImageHandle image) const {
        return image_places_.at(image.id);
    }
    [[nodiscard]] const Place& place(rhi::BufferHandle buffer) const {
        return buffer_places_.at(buffer.id);
    }
    // The size of every live block.
    [[nodiscard]] std::vector<std::uint64_t> memory_sizes() const {
        std::vector<std::uint64_t> sizes;
        sizes.reserve(memories_.size());
        for (const auto& [id, needs] : memories_) {
            sizes.push_back(needs.size);
        }
        return sizes;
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
            image_places_.erase(image.id);
            return;
        }
        if (sampled_images_.erase(image.id) == 0) {
            ++invalid_destroys_;
            return;
        }
        ++sampled_images_destroyed_;
    }

    rhi::PipelineHandle create_graphics_pipeline(const rhi::GraphicsPipelineDesc& desc) override {
        ++graphics_pipelines_created_;
        const rhi::PipelineHandle handle{.id = next_id_++};
        if (const char* error = rhi::blend_mode_error(desc); error != nullptr) {
            throw std::invalid_argument(std::string("CountingDevice: ") + error);
        }
        declare_push_constants(handle, desc.push_constant_size);
        graphics_pipeline_depths_.push_back({.pipeline = handle,
                                             .depth_test = desc.depth_test_enable,
                                             .depth_write = desc.depth_write_enable,
                                             .depth_compare = desc.depth_compare,
                                             .depth_only = desc.depth_only});
        require_shader(desc.vertex_shader, rhi::ShaderStage::Vertex);
        require_shader(desc.fragment_shader, rhi::ShaderStage::Fragment);
        declare_bindings(handle, {&desc.vertex_shader, &desc.fragment_shader});
        vertex_shader_hashes_[handle.id] = shader_code_hash(desc.vertex_shader);
        return handle;
    }
    rhi::PipelineHandle create_compute_pipeline(const rhi::ComputePipelineDesc& desc) override {
        ++compute_pipelines_created_;
        const rhi::PipelineHandle handle{.id = next_id_++};
        declare_push_constants(handle, desc.push_constant_size);
        require_shader(desc.compute_shader, rhi::ShaderStage::Compute);
        declare_bindings(handle, {&desc.compute_shader});
        compute_pipeline_ids_.insert(handle.id);
        return handle;
    }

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

    // shader_code_hash of the vertex stage a graphics pipeline was created with (0038:T003a), or 0.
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
    void upload_buffer_data(rhi::BufferHandle buffer, std::size_t offset, const void* data,
                            std::size_t size) override {
        if (++upload_attempts_ == fail_upload_at_) {
            throw std::runtime_error("CountingDevice: injected upload_buffer_data failure");
        }
        const auto it = buffers_.find(buffer.id);
        if (it == buffers_.end()) {
            throw std::invalid_argument("CountingDevice: unknown buffer");
        }
        rhi::validate_buffer_upload(it->second.bytes.size(), offset, data, size);
        if (size != 0) {
            ++uploads_;
            uploaded_bytes_ += size;
            std::memcpy(it->second.bytes.data() + offset, data, size);
        }
    }

    // Mirrors the real backend's contract (ADR-0021 section 3): an invalid desc/span or an
    // exhausted capacity returns an invalid Texture; every created texture gets a distinct valid
    // image handle and a bindless slot below the capacity; destroy_texture releases the slot.
    [[nodiscard]] rhi::Texture create_texture(const rhi::TextureDesc& desc,
                                              std::span<const std::byte> pixels) override {
        if (rhi::texture_desc_error(desc, pixels.size()) != nullptr) {
            return {};
        }
        const rhi::Texture texture = begin_texture(desc);
        if (texture.valid()) {
            upload_texture_rows(texture, 0, pixels);
        }
        return texture;
    }
    [[nodiscard]] rhi::Texture begin_texture(const rhi::TextureDesc& desc) override {
        if (rhi::texture_desc_error(desc, std::size_t{desc.width} * desc.height * 4) != nullptr) {
            return {};
        }
        if (throw_texture_creation_) {
            throw std::runtime_error("CountingDevice: injected create_texture failure");
        }
        const std::optional<std::uint32_t> slot = texture_slots_.acquire();
        if (!slot) {
            return {};
        }
        ++textures_created_;
        const rhi::Texture texture{.image = rhi::ImageHandle{.id = next_id_++},
                                   .bindless_index = *slot};
        textures_[texture.image.id] = desc;
        return texture;
    }
    // Enforces the real backend's contract: whole rows, in order, inside the texture.
    void upload_texture_rows(rhi::Texture texture, std::uint32_t first_row,
                             std::span<const std::byte> pixels) override {
        const auto it = textures_.find(texture.image.id);
        if (it == textures_.end()) {
            throw std::invalid_argument("CountingDevice: rows for an unknown texture");
        }
        std::vector<std::byte>& held = texture_pixels_[texture.image.id];
        const std::size_t row = std::size_t{it->second.width} * 4;
        if (pixels.empty() || pixels.size() % row != 0 || held.size() != first_row * row ||
            held.size() + pixels.size() > row * it->second.height) {
            throw std::invalid_argument("CountingDevice: rows out of order or incomplete");
        }
        held.insert(held.end(), pixels.begin(), pixels.end());
        uploaded_bytes_ += pixels.size();
    }
    // Every byte given to buffers and textures since the last call.
    [[nodiscard]] std::size_t take_uploaded_bytes() {
        return std::exchange(uploaded_bytes_, 0);
    }
    // Level 0 of a live texture as far as it was uploaded.
    [[nodiscard]] const std::vector<std::byte>& texture_pixels(rhi::Texture texture) const {
        return texture_pixels_.at(texture.image.id);
    }
    void destroy_texture(rhi::Texture texture) override {
        texture_pixels_.erase(texture.image.id);
        if (textures_.erase(texture.image.id) == 0) {
            ++invalid_destroys_;
            return;
        }
        ++textures_destroyed_;
        texture_slots_.release(texture.bindless_index);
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
        texture_slots_.capacity = capacity;
    }

    // The slots still free: the capacity minus the slots in use (this fake frees at once).
    [[nodiscard]] std::uint32_t free_texture_slots() const noexcept override {
        return texture_slots_.free_count();
    }

    // Mirrors the real backend's contract (ADR-0023 section 4): an invalid desc or data span
    // returns an invalid handle; every created image gets a distinct valid handle; destroy_image
    // of a sampled image that is not live counts as an invalid destroy (a leak-free, double-free-
    // free owner keeps invalid_destroys() at 0).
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
    // The n-th create_image call from now on returns an invalid handle.
    void fail_image_at(std::size_t n) {
        fail_image_at_ = image_attempts_ + n;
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

    // Mirrors CommandList::bind_group: the group is checked against the bindings the pipeline's
    // shaders declared and this fake's live images and buffers (bind_group_error), as the
    // backend, and refused with std::invalid_argument.
    [[nodiscard]] GroupBind checked_group(rhi::PipelineHandle pipeline, std::string_view group,
                                          std::span<const rhi::BindGroupResource> resources) const {
        ++group_bind_attempts_;
        if (group_bind_attempts_ == fail_group_bind_at_) {
            throw std::invalid_argument("bind_group: injected failure");
        }
        const auto bindings = pipeline_bindings_.find(pipeline.id);
        if (bindings == pipeline_bindings_.end()) {
            throw std::invalid_argument("bind_group: the pipeline is not live");
        }
        const rhi::BindGroupLayout* layout = bindings->second.find(group);
        if (layout == nullptr) {
            throw std::invalid_argument("bind_group: the pipeline declares no such block");
        }
        const auto image_info_of =
            [this](rhi::ImageHandle handle) -> std::optional<rhi::BoundImageInfo> {
            if (const rhi::ImageDesc* image = image_desc(handle)) {
                return rhi::BoundImageInfo{.usage = image->usage,
                                           .array_layers = std::max(image->array_layers, 1U)};
            }
            // A texture's image, as the backend records it: sampled, every level of its chain.
            if (const auto texture = textures_.find(handle.id); texture != textures_.end()) {
                return rhi::BoundImageInfo{.usage = rhi::ImageUsage::Sampled |
                                                    rhi::ImageUsage::TransferDst,
                                           .mip_levels = rhi::texture_mip_levels(texture->second)};
            }
            const auto it = sampled_images_.find(handle.id);
            if (it == sampled_images_.end()) {
                return std::nullopt;
            }
            return rhi::BoundImageInfo{.cube = it->second.cube,
                                       .usage = it->second.usage,
                                       .mip_levels = it->second.mip_levels,
                                       .array_layers = it->second.array_layers,
                                       .depth = it->second.depth};
        };
        const auto buffer_info_of =
            [this](rhi::BufferHandle handle) -> std::optional<rhi::BoundBufferInfo> {
            const auto it = buffers_.find(handle.id);
            if (it == buffers_.end()) {
                return std::nullopt;
            }
            return rhi::BoundBufferInfo{.size = it->second.bytes.size(), .usage = it->second.usage};
        };
        if (const std::string error =
                rhi::bind_group_error(*layout, resources, image_info_of, buffer_info_of,
                                      capabilities().storage_buffer_offset_alignment);
            !error.empty()) {
            throw std::invalid_argument("bind_group: " + error);
        }
        return {pipeline, group, resources};
    }
    // The n-th (1-based, counted from now on) bind_group call throws std::invalid_argument.
    void fail_group_bind_at(std::size_t n) {
        fail_group_bind_at_ = group_bind_attempts_ + n;
    }

    // Mirrors Device::run_compute_job (ADR-0023 section 4): an empty callback or a job inside a
    // job is refused and never calls `record`; a valid one calls it once with a command list that
    // records transitions, groups and dispatches and, like the backend, throws
    // std::invalid_argument for a range outside the image or an image that is not live.
    bool run_compute_job(const std::function<void(rhi::CommandList&)>& record) override {
        if (!record || in_compute_job_) {
            ++rejected_compute_jobs_;
            return false;
        }
        ++compute_job_attempts_;
        if (compute_job_attempts_ == throw_compute_job_at_) {
            throw std::runtime_error("CountingDevice: injected compute job exception");
        }
        if (compute_job_attempts_ == fail_compute_job_at_) {
            ++rejected_compute_jobs_;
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
        job_log_.push_back({.transitions = job_commands_.transitions,
                            .dispatches = job_commands_.dispatches,
                            .group_binds = job_commands_.group_binds});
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
    [[nodiscard]] const std::vector<RecordedTransition>& last_job_transitions() const {
        return job_commands_.transitions;
    }
    [[nodiscard]] std::uint32_t last_job_dispatches() const {
        return job_commands_.dispatches;
    }
    // Every job that ran, in order: its transitions, its dispatch count and its group binds.
    struct JobRecord {
        std::vector<RecordedTransition> transitions;
        std::uint32_t dispatches = 0;
        std::vector<GroupBind> group_binds;
    };
    [[nodiscard]] const std::vector<JobRecord>& job_log() const {
        return job_log_;
    }

    // A subresource transition validated like the backend: std::invalid_argument for an image
    // that is not a live sampled image or a range outside it.
    static RecordedTransition
    checked_transition(const std::unordered_map<std::uint64_t, rhi::SampledImageDesc>& images,
                       rhi::ImageHandle image, const rhi::ImageSubresourceRange& range,
                       rhi::ResourceState before, rhi::ResourceState after) {
        const auto it = images.find(image.id);
        if (it == images.end()) {
            throw std::invalid_argument("CountingDevice: transition_image: the image is not live");
        }
        if (const char* error = rhi::image_subresource_range_error(range, it->second.mip_levels,
                                                                   it->second.array_layers);
            error != nullptr) {
            throw std::invalid_argument(std::string("CountingDevice: transition_image: ") + error);
        }
        return {.image = image, .range = range, .before = before, .after = after};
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
        async_commands_.reset();
        queue_log_.clear();
        frame_commands_.async = limits.async_compute ? &async_commands_ : nullptr;
        // Like the backend, a frame that calls its callback takes the next slot even if it throws.
        frame_commands_.slot =
            static_cast<std::uint32_t>(frame_slots_taken_++ % frames_in_flight());
        async_commands_.slot = frame_commands_.slot;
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

    // The command list a compute job records into. Every graphics command is a no-op: only
    // transitions and dispatches are observable.
    class JobCommandList final : public FakeCommandListBase {
    public:
        explicit JobCommandList(const CountingDevice& device) : device_(device) {}

        std::vector<RecordedTransition> transitions;
        std::vector<GroupBind> group_binds;
        std::uint32_t dispatches = 0;

        void reset() {
            transitions.clear();
            group_binds.clear();
            dispatches = 0;
        }

        // Frame and graphics commands throw like the backend's job command list.
        [[nodiscard]] std::uint32_t frame_slot() const override {
            reject("frame_slot");
        }
        void set_scissor(const rhi::ScissorRect&) override {
            reject("set_scissor");
        }
        void transition_swapchain_image(rhi::SwapchainImageBarrier) override {
            reject("transition_swapchain_image");
        }
        void begin_rendering(const float*, rhi::ImageHandle, float, rhi::AttachmentOps,
                             rhi::AttachmentOps) override {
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
            if (!device_.compute_pipeline_ids_.contains(pipeline.id)) {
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
        void transition_image(rhi::ImageHandle image, const rhi::ImageSubresourceRange& range,
                              rhi::ResourceState before, rhi::ResourceState after) override {
            transitions.push_back(
                checked_transition(device_.sampled_images_, image, range, before, after));
        }
        void barriers(std::span<const rhi::ImageBarrier> images,
                      std::span<const rhi::BufferBarrier>,
                      std::span<const rhi::AliasingBarrier>) override {
            for (const rhi::ImageBarrier& barrier : images) {
                transition_image(barrier.image, barrier.range, barrier.before, barrier.after);
            }
        }
        void dispatch(std::uint32_t, std::uint32_t, std::uint32_t) override {
            ++dispatches;
        }
        using rhi::CommandList::bind_group;
        void bind_group(rhi::PipelineHandle pipeline, std::string_view group,
                        std::span<const rhi::BindGroupResource> resources) override {
            group_binds.push_back(device_.checked_group(pipeline, group, resources));
        }

    private:
        [[noreturn]] static void reject(const char* command) {
            throw std::logic_error(std::string("a compute job cannot record ") + command);
        }

        const CountingDevice& device_;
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
        Draw,
        DrawIndexed,
        DrawIndexedIndirect,
        Transition,
        Dispatch,
    };

    // The command list of an enabled frame: bind_group is validated like the backend and recorded;
    // the subresource transitions and dispatches are recorded; every graphics command is a no-op.
    class FrameCommandList final : public FakeCommandListBase {
    public:
        FrameCommandList(const CountingDevice& device, rhi::QueueType queue,
                         std::vector<std::string>& queue_log)
            : device_(device), queue_(queue), queue_log_(queue_log) {}

        FrameCommandList* async = nullptr;
        [[nodiscard]] rhi::CommandList* async_compute() override {
            return async;
        }
        // The frame's slot, which render_frame sets, and the set_scissor calls in order.
        std::uint32_t slot = 0;
        [[nodiscard]] std::uint32_t frame_slot() const override {
            return slot;
        }
        std::vector<rhi::ScissorRect> scissors;
        void set_scissor(const rhi::ScissorRect& rect) override {
            scissors.push_back(rect);
        }
        [[nodiscard]] rhi::QueuePoint signal() override {
            if (std::exchange(recorded_, false)) {
                log("signals " + std::to_string(++signalled_));
            }
            return {.queue = queue_, .value = signalled_};
        }
        void wait(rhi::QueuePoint point) override {
            if (point.queue != queue_ && point.value > waited_) {
                waited_ = point.value;
                log("waits for " + std::to_string(waited_));
            }
        }

        // Record pass names without inventing GPU durations on the CPU.
        std::vector<rhi::GpuPassTiming> timings;
        std::size_t labels_ended = 0;
        void begin_label(std::string_view name) override {
            timings.push_back({std::string(name), std::nullopt});
            log("runs " + std::string(name));
            recorded_ = true;
        }
        void end_label() noexcept override {
            ++labels_ended;
        }

        std::vector<GroupBind> group_binds;
        // The binds of the passes' own blocks, without the shared `frame` and `scene` ones.
        [[nodiscard]] std::vector<GroupBind> pass_binds() const {
            std::vector<GroupBind> binds;
            std::ranges::copy_if(group_binds, std::back_inserter(binds),
                                 [](const GroupBind& bind) { return bind.group == "pass"; });
            return binds;
        }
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
        std::vector<ImageTransition> image_transitions;
        std::vector<rhi::OffscreenRenderingDesc> offscreen_renderings;
        std::vector<rhi::PipelineHandle> bound_pipelines;
        std::vector<FrameEvent> events;
        std::uint32_t draws = 0;
        // The draw_indexed calls and the buffers bound for them, in order (0047:T012): the first
        // buffer of each bind_vertex_buffers call and each index buffer.
        struct IndexedDraw {
            std::uint32_t index_count = 0;
            std::uint32_t first_index = 0;
            std::uint32_t instance_count = 0;
            std::uint32_t first_instance = 0;
        };
        std::vector<IndexedDraw> indexed_draws;
        std::vector<rhi::BufferHandle> vertex_buffers;
        std::vector<rhi::BufferHandle> index_buffers;
        // The batches of CommandList::barriers, with the number of dispatches recorded before each,
        // and the passes into the swapchain image (0045:T001).
        struct BarrierBatch {
            std::vector<rhi::ImageBarrier> images;
            std::vector<rhi::BufferBarrier> buffers;
            std::vector<rhi::AliasingBarrier> memory;
            std::uint32_t dispatches_before = 0;
        };
        std::vector<std::pair<rhi::BufferRange, std::uint32_t>> fills;
        std::vector<BarrierBatch> barrier_batches;
        // The states those batches take one image (any of its subresources) or one buffer through.
        using StateChanges = std::vector<std::pair<rhi::ResourceState, rhi::ResourceState>>;
        [[nodiscard]] StateChanges state_changes(rhi::ImageHandle image) const {
            StateChanges changes;
            for (const BarrierBatch& batch : barrier_batches) {
                for (const rhi::ImageBarrier& barrier : batch.images) {
                    if (barrier.image == image) {
                        changes.emplace_back(barrier.before, barrier.after);
                    }
                }
            }
            return changes;
        }
        [[nodiscard]] StateChanges state_changes(rhi::BufferHandle buffer) const {
            StateChanges changes;
            for (const BarrierBatch& batch : barrier_batches) {
                for (const rhi::BufferBarrier& barrier : batch.buffers) {
                    if (barrier.buffer == buffer) {
                        changes.emplace_back(barrier.before, barrier.after);
                    }
                }
            }
            return changes;
        }
        std::vector<rhi::AttachmentOps> swapchain_renderings;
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
            group_binds.clear();
            transitions.clear();
            dispatches = 0;
            image_transitions.clear();
            indirect_draws.clear();
            offscreen_renderings.clear();
            bound_pipelines.clear();
            events.clear();
            draws = 0;
            indexed_draws.clear();
            vertex_buffers.clear();
            index_buffers.clear();
            push_constant_log.clear();
            memory_barriers.clear();
            barrier_batches.clear();
            swapchain_renderings.clear();
            fills.clear();
            scissors.clear();
            recorded_ = false;
            signalled_ = 0;
            waited_ = 0;
        }

        void fill_buffer(const rhi::BufferRange& range, std::uint32_t value) override {
            fills.emplace_back(range, value);
        }
        void barriers(std::span<const rhi::ImageBarrier> images,
                      std::span<const rhi::BufferBarrier> buffers,
                      std::span<const rhi::AliasingBarrier> memory) override {
            barrier_batches.push_back({.images = {images.begin(), images.end()},
                                       .buffers = {buffers.begin(), buffers.end()},
                                       .memory = {memory.begin(), memory.end()},
                                       .dispatches_before = dispatches});
            events.push_back(FrameEvent::Transition);
            recorded_ = true;
        }
        void begin_rendering(const float*, rhi::ImageHandle, float, rhi::AttachmentOps color_ops,
                             rhi::AttachmentOps) override {
            swapchain_renderings.push_back(color_ops);
            events.push_back(FrameEvent::BeginOffscreen);
        }
        void end_rendering() override {
            events.push_back(FrameEvent::EndRendering);
        }
        void begin_offscreen_rendering(const rhi::OffscreenRenderingDesc& desc) override {
            offscreen_renderings.push_back(desc);
            events.push_back(FrameEvent::BeginOffscreen);
        }
        void bind_pipeline(rhi::PipelineHandle pipeline) override {
            bound_pipelines.push_back(pipeline);
            events.push_back(FrameEvent::BindPipeline);
        }
        void draw(std::uint32_t) override {
            ++draws;
            events.push_back(FrameEvent::Draw);
        }
        void draw_indexed(std::uint32_t index_count, std::uint32_t first_index,
                          std::uint32_t instance_count, std::uint32_t first_instance) override {
            indexed_draws.push_back({.index_count = index_count,
                                     .first_index = first_index,
                                     .instance_count = instance_count,
                                     .first_instance = first_instance});
            events.push_back(FrameEvent::DrawIndexed);
        }
        void bind_vertex_buffers(std::uint32_t, std::span<const rhi::BufferHandle> buffers,
                                 std::span<const std::uint64_t>) override {
            vertex_buffers.push_back(buffers.empty() ? rhi::BufferHandle{} : buffers.front());
        }
        void bind_index_buffer(rhi::BufferHandle buffer) override {
            index_buffers.push_back(buffer);
        }
        void draw_indexed_indirect(rhi::BufferHandle buffer, std::uint64_t offset,
                                   std::uint32_t draw_count, std::uint32_t stride) override {
            indirect_draws.push_back({buffer, offset, draw_count, stride});
            events.push_back(FrameEvent::DrawIndexedIndirect);
        }
        void push_constants(rhi::PipelineHandle pipeline, const void* data,
                            std::uint32_t size) override {
            // Valid usage of the real backend: the data fits in the range the pipeline declared.
            const auto declared = device_.push_constant_sizes_.find(pipeline.id);
            if (declared == device_.push_constant_sizes_.end() || size > declared->second) {
                throw std::logic_error("push_constants exceeds the pipeline's push_constant_size");
            }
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
            transitions.push_back(
                checked_transition(device_.sampled_images_, image, range, before, after));
        }
        void dispatch(std::uint32_t, std::uint32_t, std::uint32_t) override {
            ++dispatches;
            events.push_back(FrameEvent::Dispatch);
        }
        using rhi::CommandList::bind_group;
        void bind_group(rhi::PipelineHandle pipeline, std::string_view group,
                        std::span<const rhi::BindGroupResource> resources) override {
            group_binds.push_back(device_.checked_group(pipeline, group, resources));
        }
        void memory_barrier(rhi::ResourceState before, rhi::ResourceState after) override {
            memory_barriers.push_back(
                {.before = before, .after = after, .dispatches_before = dispatches});
        }

    private:
        void log(const std::string& event) {
            queue_log_.push_back((queue_ == rhi::QueueType::Graphics ? "graphics " : "async ") +
                                 event);
        }

        const CountingDevice& device_;
        rhi::QueueType queue_;
        std::vector<std::string>& queue_log_;
        bool recorded_ = false;
        std::uint64_t signalled_ = 0;
        std::uint64_t waited_ = 0;
    };
    // What the last enabled frame recorded, on the graphics queue and, when `limits.async_compute`
    // is set, on the async compute queue.
    [[nodiscard]] const FrameCommandList& last_frame() const {
        return frame_commands_;
    }
    [[nodiscard]] const FrameCommandList& last_async_frame() const {
        return async_commands_;
    }
    // The passes, signals and waits of both queues in recording order.
    [[nodiscard]] const std::vector<std::string>& queue_log() const {
        return queue_log_;
    }

private:
    [[nodiscard]] static rhi::MemoryRequirements requirements(std::uint64_t bytes,
                                                              std::uint32_t types) {
        return {.size = (bytes + kAlignment - 1) / kAlignment * kAlignment,
                .alignment = kAlignment,
                .memory_types = types};
    }
    [[nodiscard]] Place checked_place(const rhi::MemoryRequirements& needs,
                                      rhi::MemoryHandle memory, std::uint64_t offset) const {
        const rhi::MemoryRequirements& block = memories_.at(memory.id);
        if ((block.memory_types & needs.memory_types) == 0 || offset % needs.alignment != 0 ||
            offset + needs.size > block.size) {
            throw std::invalid_argument("CountingDevice: the resource does not fit its memory");
        }
        return {.memory = memory, .offset = offset, .size = needs.size};
    }

    std::map<std::uint64_t, rhi::MemoryRequirements> memories_;
    std::unordered_map<std::uint64_t, Place> image_places_;
    std::unordered_map<std::uint64_t, Place> buffer_places_;
    // Bindless slots below a capacity: a freed slot is reused first.
    struct SlotPool {
        explicit SlotPool(std::uint32_t initial_capacity) : capacity(initial_capacity) {}
        std::uint32_t capacity = 0;
        std::uint32_t next = 0;
        std::vector<std::uint32_t> freed;
        std::optional<std::uint32_t> acquire() {
            if (!freed.empty()) {
                const std::uint32_t slot = freed.back();
                freed.pop_back();
                return slot;
            }
            if (next < capacity) {
                return next++;
            }
            return std::nullopt;
        }
        void release(std::uint32_t slot) {
            freed.push_back(slot);
        }
        [[nodiscard]] std::uint32_t free_count() const noexcept {
            return capacity - (next - static_cast<std::uint32_t>(freed.size()));
        }
    };
    struct Buffer {
        rhi::BufferUsage usage = rhi::BufferUsage::None;
        std::vector<std::uint8_t> bytes;
    };

    std::unordered_map<std::uint64_t, Buffer> buffers_;
    std::unordered_map<std::uint64_t, rhi::TextureDesc> textures_;
    std::unordered_map<std::uint64_t, std::vector<std::byte>> texture_pixels_;
    std::size_t uploaded_bytes_ = 0;
    SlotPool texture_slots_{1024};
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
    std::size_t invalid_destroys_ = 0;
    // Refuses a size like the real backend (push_constant_size_error).
    // Like the Vulkan backend, except that tests may leave a stage without code.
    void require_shader(const rhi::ShaderModuleDesc& shader, rhi::ShaderStage stage) const {
        const char* error = shader.code.bytes.empty()
                                ? nullptr
                                : rhi::shader_module_error(shader, stage, limits.shader_format);
        if (error != nullptr) {
            throw std::invalid_argument(error);
        }
    }

    // Like the backend: stages that cannot share one pipeline are refused.
    void declare_bindings(rhi::PipelineHandle pipeline,
                          std::initializer_list<const rhi::ShaderModuleDesc*> stages) {
        rhi::ShaderBindings bindings;
        for (const rhi::ShaderModuleDesc* stage : stages) {
            if (const std::string error = rhi::add_stage_bindings(bindings, stage->bindings);
                !error.empty()) {
                throw std::invalid_argument(error);
            }
        }
        pipeline_bindings_[pipeline.id] = std::move(bindings);
    }

    void declare_push_constants(rhi::PipelineHandle pipeline, std::uint32_t size) {
        if (const char* error =
                rhi::push_constant_size_error(size, capabilities().max_push_constant_size);
            error != nullptr) {
            throw std::invalid_argument(error);
        }
        push_constant_sizes_[pipeline.id] = size;
    }

    std::unordered_map<std::uint64_t, std::uint32_t> push_constant_sizes_;
    std::size_t graphics_pipelines_created_ = 0;
    std::unordered_map<std::uint64_t, std::size_t> vertex_shader_hashes_;
    std::vector<GraphicsPipelineDepth> graphics_pipeline_depths_;
    std::size_t compute_pipelines_created_ = 0;
    std::unordered_map<std::uint64_t, rhi::SampledImageDesc> sampled_images_;
    std::unordered_map<std::uint64_t, rhi::ImageDesc> images_;
    std::size_t images_created_ = 0;
    std::size_t sampled_images_created_ = 0;
    std::size_t sampled_images_destroyed_ = 0;
    bool in_compute_job_ = false;
    std::size_t compute_jobs_run_ = 0;
    std::size_t rejected_compute_jobs_ = 0;
    std::vector<JobRecord> job_log_;
    std::size_t sampled_image_attempts_ = 0;
    std::size_t fail_sampled_image_at_ = 0;
    std::size_t image_attempts_ = 0;
    std::size_t fail_image_at_ = 0;
    std::size_t compute_job_attempts_ = 0;
    std::size_t fail_compute_job_at_ = 0;
    std::size_t throw_compute_job_at_ = 0;
    std::unordered_set<std::uint64_t> compute_pipeline_ids_;
    std::unordered_map<std::uint64_t, rhi::ShaderBindings> pipeline_bindings_;
    mutable std::size_t group_bind_attempts_ = 0;
    std::size_t fail_group_bind_at_ = 0;
    JobCommandList job_commands_{*this};
    bool frames_enabled_ = false;
    std::size_t frames_rendered_ = 0;
    std::size_t frame_slots_taken_ = 0;
    mutable std::vector<std::string> queue_log_; // some tests declare the device const
    FrameCommandList frame_commands_{*this, rhi::QueueType::Graphics, queue_log_};
    FrameCommandList async_commands_{*this, rhi::QueueType::AsyncCompute, queue_log_};
};

} // namespace aurore::test
