#include "vulkan_bind_groups.hpp"

#include <optional>
#include <stdexcept>
#include <variant>

#include "vulkan_format.hpp"

namespace aurore::rhi {

namespace {

constexpr std::uint32_t kSetsPerPool = 64;
// Descriptors of each kind in one pool. A pool that runs out of one kind is simply followed by
// another, so these are sizes, not limits; one set must fit in an empty pool.
constexpr std::array<VkDescriptorPoolSize, 4> kPoolSizes{
    VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, .descriptorCount = 128},
    VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, .descriptorCount = 64},
    VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_SAMPLER, .descriptorCount = 64},
    VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 128}};

VkDescriptorType descriptor_type(BindingKind kind) {
    switch (kind) {
    case BindingKind::SampledTexture:
        return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    case BindingKind::StorageTexture:
        return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    case BindingKind::Sampler:
        return VK_DESCRIPTOR_TYPE_SAMPLER;
    case BindingKind::ReadOnlyBuffer:
    case BindingKind::StorageBuffer:
        return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    throw std::invalid_argument("aurore::rhi: unknown binding kind");
}

VkImageViewType view_type(TextureShape shape) {
    switch (shape) {
    case TextureShape::Texture2D:
        return VK_IMAGE_VIEW_TYPE_2D;
    case TextureShape::Texture2DArray:
        return VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    case TextureShape::TextureCube:
        return VK_IMAGE_VIEW_TYPE_CUBE;
    case TextureShape::Texture3D:
        return VK_IMAGE_VIEW_TYPE_3D;
    }
    throw std::invalid_argument("aurore::rhi: unknown texture shape");
}

// The type of a sampled image's own whole-image view (VulkanImageRecord::view).
VkImageViewType whole_view_type(const VulkanImageRecord& record) noexcept {
    if (record.depth > 1) {
        return VK_IMAGE_VIEW_TYPE_3D;
    }
    if (record.cube) {
        return VK_IMAGE_VIEW_TYPE_CUBE;
    }
    return record.array_layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
}

const VulkanImageRecord& find_live_image(const VulkanResourceManager& manager, ImageHandle image) {
    const VulkanImageRecord* record = manager.find_image(image);
    if (record == nullptr) {
        throw std::invalid_argument("aurore::rhi: a bind group names an image that is not live "
                                    "(the caller validates a group before writing it)");
    }
    return *record;
}

} // namespace

VkDescriptorSetLayout create_bind_group_layout(VkDevice device, const BindGroupLayout& layout,
                                               VkShaderStageFlags stages) {
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    bindings.reserve(layout.entries.size());
    for (const BindGroupLayoutEntry& entry : layout.entries) {
        bindings.push_back({.binding = entry.binding,
                            .descriptorType = descriptor_type(entry.kind),
                            .descriptorCount = 1,
                            .stageFlags = stages,
                            .pImmutableSamplers = nullptr});
    }
    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = static_cast<std::uint32_t>(bindings.size());
    info.pBindings = bindings.data();
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VK_CHECK(vkCreateDescriptorSetLayout(device, &info, nullptr, &set_layout));
    return set_layout;
}

std::string validate_bind_group(const BindGroupLayout& layout,
                                std::span<const BindGroupResource> resources,
                                const VulkanResourceManager& manager) {
    const auto image_info_of = [&manager](ImageHandle handle) -> std::optional<BoundImageInfo> {
        const VulkanImageRecord* image = manager.find_image(handle);
        if (image == nullptr) {
            return std::nullopt;
        }
        return BoundImageInfo{.cube = image->cube,
                              .usage = image->usage,
                              .mip_levels = image->mip_levels,
                              .array_layers = image->array_layers,
                              .depth = image->depth};
    };
    const auto buffer_info_of = [&manager](BufferHandle handle) -> std::optional<BoundBufferInfo> {
        const VulkanBufferRecord* buffer = manager.find_buffer(handle);
        if (buffer == nullptr) {
            return std::nullopt;
        }
        return BoundBufferInfo{.size = buffer->size, .usage = buffer->usage};
    };
    return bind_group_error(layout, resources, image_info_of, buffer_info_of,
                            manager.storage_buffer_offset_alignment());
}

VulkanBindGroups::~VulkanBindGroups() {
    for (Arena& arena : arenas_) {
        for (const VkImageView view : arena.views) {
            vkDestroyImageView(device_, view, nullptr);
        }
        for (const VkDescriptorPool pool : arena.pools) {
            vkDestroyDescriptorPool(device_, pool, nullptr);
        }
    }
}

void VulkanBindGroups::recycle(std::size_t arena_index) {
    Arena& arena = arenas_.at(arena_index);
    for (const VkImageView view : arena.views) {
        vkDestroyImageView(device_, view, nullptr);
    }
    arena.views.clear();
    // Pools past `current` were not used since the last recycle.
    for (std::size_t i = 0; i < arena.pools.size() && i <= arena.current; ++i) {
        VK_CHECK(vkResetDescriptorPool(device_, arena.pools[i], 0));
    }
    arena.current = 0;
}

VkDescriptorSet VulkanBindGroups::allocate(Arena& arena, VkDescriptorSetLayout set_layout) {
    for (;;) {
        const bool fresh = arena.current == arena.pools.size();
        if (fresh) {
            arena.pools.reserve(arena.pools.size() + 1);
            VkDescriptorPoolCreateInfo pool_info{};
            pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
            pool_info.maxSets = kSetsPerPool;
            pool_info.poolSizeCount = static_cast<std::uint32_t>(kPoolSizes.size());
            pool_info.pPoolSizes = kPoolSizes.data();
            VkDescriptorPool pool = VK_NULL_HANDLE;
            VK_CHECK(vkCreateDescriptorPool(device_, &pool_info, nullptr, &pool));
            arena.pools.push_back(pool);
        }
        VkDescriptorSetAllocateInfo set_info{};
        set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        set_info.descriptorPool = arena.pools[arena.current];
        set_info.descriptorSetCount = 1;
        set_info.pSetLayouts = &set_layout;
        VkDescriptorSet set = VK_NULL_HANDLE;
        const VkResult result = vkAllocateDescriptorSets(device_, &set_info, &set);
        const bool full =
            result == VK_ERROR_OUT_OF_POOL_MEMORY || result == VK_ERROR_FRAGMENTED_POOL;
        if (full && !fresh) {
            ++arena.current;
            continue;
        }
        VK_CHECK(result);
        return set;
    }
}

VkImageView VulkanBindGroups::create_view(Arena& arena, const VulkanImageRecord& record,
                                          VkImageViewType type, std::uint32_t base_mip,
                                          std::uint32_t mip_count) {
    // Reserved first: recording a created view cannot then throw and leak it.
    arena.views.reserve(arena.views.size() + 1);
    VkImageViewCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    info.image = record.image;
    info.viewType = type;
    info.format = to_vk_format(record.format);
    const VkImageAspectFlags aspect =
        record.format == Format::D32_SFLOAT ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    info.subresourceRange = {.aspectMask = aspect,
                             .baseMipLevel = base_mip,
                             .levelCount = mip_count,
                             .baseArrayLayer = 0,
                             .layerCount = record.array_layers};
    VkImageView view = VK_NULL_HANDLE;
    VK_CHECK(vkCreateImageView(device_, &info, nullptr, &view));
    arena.views.push_back(view);
    return view;
}

VkImageView VulkanBindGroups::sampled_view(Arena& arena, const SampledTextureView& view,
                                           TextureShape shape,
                                           const VulkanResourceManager& manager) {
    const VulkanImageRecord& record = find_live_image(manager, view.image);
    const VkImageViewType type = view_type(shape);
    const bool whole = view.base_mip == 0 && view.mip_count == record.mip_levels;
    return whole && type == whole_view_type(record)
               ? record.view
               : create_view(arena, record, type, view.base_mip, view.mip_count);
}

VkImageView VulkanBindGroups::storage_view(Arena& arena, const StorageTextureView& view,
                                           TextureShape shape,
                                           const VulkanResourceManager& manager) {
    const VulkanImageRecord& record = find_live_image(manager, view.image);
    // An image of create_sampled_image has per-mip views: 2D arrays, or the one view of a 3D image.
    return shape == TextureShape::Texture2D || record.mip_views.empty()
               ? create_view(arena, record, view_type(shape), view.mip, 1)
               : record.mip_views.at(view.mip);
}

VkDescriptorSet VulkanBindGroups::write(std::size_t arena_index, const BindGroupLayout& layout,
                                        VkDescriptorSetLayout set_layout,
                                        std::span<const BindGroupResource> resources,
                                        const VulkanResourceManager& manager) {
    Arena& arena = arenas_.at(arena_index);
    // Sized up front: a write points into the two info vectors.
    std::vector<VkDescriptorImageInfo> image_infos;
    std::vector<VkDescriptorBufferInfo> buffer_infos;
    std::vector<VkWriteDescriptorSet> writes;
    image_infos.reserve(layout.entries.size());
    buffer_infos.reserve(layout.entries.size());
    writes.reserve(layout.entries.size());
    for (const BindGroupLayoutEntry& entry : layout.entries) {
        for (const BindGroupResource& resource : resources) {
            if (resource.name != entry.name) {
                continue;
            }
            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstBinding = entry.binding;
            write.descriptorCount = 1;
            write.descriptorType = descriptor_type(entry.kind);
            if (const auto* sampled = std::get_if<SampledTextureView>(&resource.value)) {
                image_infos.push_back(
                    {.sampler = VK_NULL_HANDLE,
                     .imageView = sampled_view(arena, *sampled, entry.shape, manager),
                     .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
                write.pImageInfo = &image_infos.back();
            } else if (const auto* storage = std::get_if<StorageTextureView>(&resource.value)) {
                image_infos.push_back(
                    {.sampler = VK_NULL_HANDLE,
                     .imageView = storage_view(arena, *storage, entry.shape, manager),
                     .imageLayout = VK_IMAGE_LAYOUT_GENERAL});
                write.pImageInfo = &image_infos.back();
            } else if (const auto* range = std::get_if<BufferRange>(&resource.value)) {
                const VulkanBufferRecord* buffer = manager.find_buffer(range->buffer);
                if (buffer == nullptr) {
                    throw std::invalid_argument("aurore::rhi: a bind group names a buffer that is "
                                                "not live");
                }
                buffer_infos.push_back({.buffer = buffer->buffer,
                                        .offset = range->offset,
                                        .range = range->size == 0 ? VK_WHOLE_SIZE : range->size});
                write.pBufferInfo = &buffer_infos.back();
            } else {
                image_infos.push_back(
                    {.sampler = manager.static_sampler(std::get<StaticSampler>(resource.value)),
                     .imageView = VK_NULL_HANDLE,
                     .imageLayout = VK_IMAGE_LAYOUT_UNDEFINED});
                write.pImageInfo = &image_infos.back();
            }
            writes.push_back(write);
        }
    }
    const VkDescriptorSet set = allocate(arena, set_layout);
    for (VkWriteDescriptorSet& write : writes) {
        write.dstSet = set;
    }
    vkUpdateDescriptorSets(device_, static_cast<std::uint32_t>(writes.size()), writes.data(), 0,
                           nullptr);
    return set;
}

} // namespace aurore::rhi
