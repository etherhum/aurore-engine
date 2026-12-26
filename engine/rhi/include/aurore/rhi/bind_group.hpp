#pragma once

// The binding model of ADR-0043 Decision 2. A shader declares what it reads and writes as typed
// `ParameterBlock`s and, for textures addressed by index, the device's bindless table
// (shaders/bindless.slang). The set and binding numbers are the shader compiler's: they reach the
// pipeline through reflection (ShaderModuleDesc::bindings), and callers name blocks and fields.

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace aurore::rhi {

// Parameter blocks one pipeline may declare (frame or view, pass, material or draw), and the sets
// it may use with the bindless table: the minimum every Vulkan 1.3 and WebGPU device offers.
inline constexpr std::size_t kMaxBindGroups = 3;
inline constexpr std::uint32_t kMaxBoundSets = 4;

// Bindings of the bindless table inside its own set, fixed by shaders/bindless.slang: the shared
// sampler, then the unbounded array of 2D textures (the last binding: its count is variable).
inline constexpr std::uint32_t kBindlessSamplerBinding = 0;
inline constexpr std::uint32_t kBindlessTextureBinding = 1;
// The size of the table in Metal shaders, which cannot declare it unbounded (0047:T007).
inline constexpr std::uint32_t kMetalBindlessTextures = 16384;
// The buffer slots of one Metal stage. Its blocks, the bindless table, the push constants and the
// vertex streams share them.
inline constexpr std::uint32_t kMetalBufferSlots = 31;

enum class BindingKind {
    SampledTexture,
    StorageTexture,
    Sampler,
    ReadOnlyBuffer, // StructuredBuffer, ByteAddressBuffer
    StorageBuffer,  // RWStructuredBuffer, RWByteAddressBuffer
};

// The shape a shader declares a texture with.
enum class TextureShape {
    Texture2D,
    Texture2DArray,
    TextureCube,
    Texture3D,
};

// One field of a parameter block. `shape` is meaningful for the two texture kinds only.
struct BindGroupLayoutEntry {
    std::string name;
    std::uint32_t binding = 0;
    BindingKind kind = BindingKind::SampledTexture;
    TextureShape shape = TextureShape::Texture2D;

    friend bool operator==(const BindGroupLayoutEntry&, const BindGroupLayoutEntry&) = default;
};

// One parameter block: the name of the shader's variable, its set and its fields. In a Metal shader
// `set` is the buffer slot of the block's argument buffer, which each stage numbers on its own.
struct BindGroupLayout {
    std::string name;
    std::uint32_t set = 0;
    std::vector<BindGroupLayoutEntry> entries;

    friend bool operator==(const BindGroupLayout&, const BindGroupLayout&) = default;
};

// What one shader declares, from its reflection (shader_system). `bindless_set` is the set of the
// bindless table, for a shader that reads it (its buffer slot in Metal).
struct ShaderBindings {
    std::vector<BindGroupLayout> groups;
    std::optional<std::uint32_t> bindless_set;
    // The buffer slot of the push constants in a Metal shader that has some. SPIR-V has none.
    std::optional<std::uint32_t> push_constant_slot{};
    // The threads of one group, x, y and z, for a compute shader. Zero for the other stages.
    std::array<std::uint32_t, 3> thread_group_size{};

    [[nodiscard]] const BindGroupLayout* find(std::string_view name) const noexcept {
        for (const BindGroupLayout& group : groups) {
            if (group.name == name) {
                return &group;
            }
        }
        return nullptr;
    }

    // Whether a block or the bindless table occupies `set`.
    [[nodiscard]] bool uses_set(std::uint32_t set) const noexcept {
        for (const BindGroupLayout& group : groups) {
            if (group.set == set) {
                return true;
            }
        }
        return bindless_set == set;
    }
};

// Adds the bindings of another stage of the same pipeline to `pipeline`, for a device whose stages
// share their sets (Vulkan; stage_slots_error is Metal's rule). A block both stages
// declare is shared and must be identical. Returns an empty string, or why the stages cannot form
// one pipeline (`pipeline` is then unspecified): a set used for two things, a set beyond
// kMaxBoundSets or more than kMaxBindGroups blocks.
[[nodiscard]] inline std::string add_stage_bindings(ShaderBindings& pipeline,
                                                    const ShaderBindings& stage) {
    for (const BindGroupLayout& group : stage.groups) {
        if (const BindGroupLayout* shared = pipeline.find(group.name)) {
            if (*shared != group) {
                return "the stages declare the parameter block '" + group.name + "' differently";
            }
            continue;
        }
        if (group.set >= kMaxBoundSets) {
            return "the parameter block '" + group.name + "' is beyond the last set";
        }
        if (pipeline.uses_set(group.set)) {
            return "the parameter block '" + group.name + "' shares its set";
        }
        pipeline.groups.push_back(group);
    }
    if (stage.bindless_set && stage.bindless_set != pipeline.bindless_set) {
        if (pipeline.bindless_set) {
            return "the stages declare the bindless table at different sets";
        }
        if (*stage.bindless_set >= kMaxBoundSets || pipeline.uses_set(*stage.bindless_set)) {
            return "the bindless table's set is not free";
        }
        pipeline.bindless_set = stage.bindless_set;
    }
    if (pipeline.groups.size() > kMaxBindGroups) {
        return "a pipeline has at most 3 parameter blocks";
    }
    return {};
}

// Returns an empty string when the stages can form one pipeline on a device where each stage has
// its own buffer slots (Metal), otherwise why not. `second` stays empty for a compute pipeline. A
// block both stages declare may sit at another slot in each, but its fields must be the same: one
// group fills both. The backend keeps the bindings of each stage and binds a block at the slot of
// each.
[[nodiscard]] inline std::string stage_slots_error(const ShaderBindings& first,
                                                   const ShaderBindings& second = {}) {
    for (const ShaderBindings* stage : {&first, &second}) {
        std::array<bool, kMetalBufferSlots> used{};
        const auto take = [&used](std::uint32_t slot) {
            return slot < used.size() && !std::exchange(used.at(slot), true);
        };
        for (const BindGroupLayout& group : stage->groups) {
            if (!take(group.set)) {
                return "the slot of the parameter block '" + group.name + "' is not free";
            }
        }
        if (stage->bindless_set && !take(*stage->bindless_set)) {
            return "the bindless table's slot is not free";
        }
        if (stage->push_constant_slot && !take(*stage->push_constant_slot)) {
            return "the push constants' slot is not free";
        }
    }
    std::size_t blocks = first.groups.size();
    for (const BindGroupLayout& group : second.groups) {
        const BindGroupLayout* shared = first.find(group.name);
        if (shared == nullptr) {
            ++blocks;
        } else if (shared->entries != group.entries) {
            return "the stages declare the parameter block '" + group.name + "' differently";
        }
    }
    if (blocks > kMaxBindGroups) {
        return "a pipeline has at most 3 parameter blocks";
    }
    return {};
}

// Samplers the device owns.
enum class StaticSampler {
    LinearClamp,  // trilinear, clamp to edge, no anisotropy
    LinearRepeat, // the same, but repeats: a lookup across the border filters with the other side
    // A SamplerComparisonState for a shadow map: passes where the reference is less than the
    // filtered depth, and everywhere outside the image (a border at the greatest depth).
    ShadowCompare,
};

// `mip_count` mip levels from `base_mip`, every array layer, of an image made by
// Device::create_sampled_image, create_image with Sampled usage or create_texture (its
// Texture::image), read by the shader through the shape the field declares. A D32_SFLOAT image is
// read by its depth.
struct SampledTextureView {
    ImageHandle image{};
    std::uint32_t base_mip = 0;
    std::uint32_t mip_count = 1;
};

// One mip level, every array layer, of such an image created with Storage usage.
struct StorageTextureView {
    ImageHandle image{};
    std::uint32_t mip = 0;
};

// A range of a buffer created with BufferUsage::StorageBuffer. `offset` is a multiple of
// DeviceCapabilities::storage_buffer_offset_alignment; `size` 0 is the rest of the buffer.
struct BufferRange {
    BufferHandle buffer{};
    std::size_t offset = 0;
    std::size_t size = 0;
};

// The value of one field of a parameter block.
struct BindGroupResource {
    std::string_view name;
    std::variant<SampledTextureView, StorageTextureView, BufferRange, StaticSampler> value;
};

// What a device knows about an image or a buffer a group names, for bind_group_error. An image made
// by create_sampled_image or create_image is describable. `depth` > 1 is a 3D image.
struct BoundImageInfo {
    bool cube = false;
    ImageUsage usage = ImageUsage::None;
    std::uint32_t mip_levels = 1;
    std::uint32_t array_layers = 1;
    std::uint32_t depth = 1;
};

struct BoundBufferInfo {
    std::size_t size = 0;
    BufferUsage usage = BufferUsage::None;
};

namespace detail {

[[nodiscard]] inline const char* texture_shape_error(const BoundImageInfo& info,
                                                     TextureShape shape) noexcept {
    const bool volume = info.depth > 1;
    switch (shape) {
    case TextureShape::Texture2D:
        return volume || info.array_layers != 1 ? "is not a single-layer 2D image" : nullptr;
    case TextureShape::Texture2DArray:
        return volume ? "must not be a 3D image" : nullptr;
    case TextureShape::TextureCube:
        return info.cube ? nullptr : "is not a cube image";
    case TextureShape::Texture3D:
        return volume ? nullptr : "is not a 3D image";
    }
    return "has an unknown shape";
}

[[nodiscard]] inline const char* sampled_view_error(const SampledTextureView& view,
                                                    const std::optional<BoundImageInfo>& info,
                                                    TextureShape shape) noexcept {
    if (!info) {
        return "is not a live image";
    }
    if (const char* error = texture_shape_error(*info, shape)) {
        return error;
    }
    if (!has_flag(info->usage, ImageUsage::Sampled)) {
        return "was not created with Sampled usage";
    }
    if (view.mip_count == 0 || view.base_mip >= info->mip_levels ||
        view.mip_count > info->mip_levels - view.base_mip) {
        return "names mip levels outside the image";
    }
    return nullptr;
}

[[nodiscard]] inline const char* storage_view_error(const StorageTextureView& view,
                                                    const std::optional<BoundImageInfo>& info,
                                                    TextureShape shape) noexcept {
    if (!info) {
        return "is not a live image";
    }
    if (const char* error = texture_shape_error(*info, shape)) {
        return error;
    }
    if (!has_flag(info->usage, ImageUsage::Storage)) {
        return "was not created with Storage usage";
    }
    return view.mip >= info->mip_levels ? "names a mip level outside the image" : nullptr;
}

[[nodiscard]] inline const char* buffer_range_error(const BufferRange& range,
                                                    const std::optional<BoundBufferInfo>& info,
                                                    std::size_t alignment) noexcept {
    if (!info) {
        return "is not a live buffer";
    }
    if (!has_flag(info->usage, BufferUsage::StorageBuffer)) {
        return "was not created with StorageBuffer usage";
    }
    if (alignment == 0 || range.offset % alignment != 0) {
        return "has an offset that violates the device alignment";
    }
    // Written as a difference so a huge size cannot overflow the sum.
    if (range.offset >= info->size || range.size > info->size - range.offset) {
        return "names a range outside the buffer";
    }
    return nullptr;
}

} // namespace detail

// Returns an empty string when `resources` fill the block `layout`, otherwise the first problem.
// Every field needs exactly one value of its kind (nothing is left unbound). `image_info_of` and
// `buffer_info_of` return an empty optional for a handle that is not live or not describable. A
// mip level of one image cannot be both sampled and written: it cannot be in two layouts.
template <typename ImageInfoOf, typename BufferInfoOf>
[[nodiscard]] std::string
bind_group_error(const BindGroupLayout& layout, std::span<const BindGroupResource> resources,
                 ImageInfoOf&& image_info_of, BufferInfoOf&& buffer_info_of,
                 std::size_t storage_alignment) {
    const auto problem = [&layout](std::string_view field, const char* what) {
        return "'" + layout.name + "." + std::string(field) + "' " + what;
    };
    for (const BindGroupLayoutEntry& entry : layout.entries) {
        const BindGroupResource* resource = nullptr;
        for (const BindGroupResource& candidate : resources) {
            if (candidate.name != entry.name) {
                continue;
            }
            if (resource != nullptr) {
                return problem(entry.name, "is given twice");
            }
            resource = &candidate;
        }
        if (resource == nullptr) {
            return problem(entry.name, "is not given");
        }
        const char* error = nullptr;
        const char* const other_kind = "is given a resource of another kind";
        switch (entry.kind) {
        case BindingKind::SampledTexture:
            if (const auto* view = std::get_if<SampledTextureView>(&resource->value)) {
                error = detail::sampled_view_error(*view, image_info_of(view->image), entry.shape);
            } else {
                error = other_kind;
            }
            break;
        case BindingKind::StorageTexture:
            if (const auto* view = std::get_if<StorageTextureView>(&resource->value)) {
                error = detail::storage_view_error(*view, image_info_of(view->image), entry.shape);
            } else {
                error = other_kind;
            }
            break;
        case BindingKind::Sampler:
            error = std::holds_alternative<StaticSampler>(resource->value) ? nullptr : other_kind;
            break;
        case BindingKind::ReadOnlyBuffer:
        case BindingKind::StorageBuffer:
            if (const auto* range = std::get_if<BufferRange>(&resource->value)) {
                error = detail::buffer_range_error(*range, buffer_info_of(range->buffer),
                                                   storage_alignment);
            } else {
                error = other_kind;
            }
            break;
        }
        if (error != nullptr) {
            return problem(entry.name, error);
        }
    }
    // Every field has its value, so a surplus one names no field.
    for (const BindGroupResource& resource : resources) {
        bool known = false;
        for (const BindGroupLayoutEntry& entry : layout.entries) {
            known = known || entry.name == resource.name;
        }
        if (!known) {
            return problem(resource.name, "is not a field of the block");
        }
    }
    for (const BindGroupResource& read : resources) {
        const auto* sampled = std::get_if<SampledTextureView>(&read.value);
        if (sampled == nullptr) {
            continue;
        }
        for (const BindGroupResource& write : resources) {
            const auto* storage = std::get_if<StorageTextureView>(&write.value);
            if (storage != nullptr && storage->image == sampled->image &&
                storage->mip >= sampled->base_mip &&
                storage->mip - sampled->base_mip < sampled->mip_count) {
                return problem(read.name, "samples a mip level the block also writes");
            }
        }
    }
    return {};
}

} // namespace aurore::rhi
