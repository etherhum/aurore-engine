#include "metal_bind_groups.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace aurore::rhi {

namespace {

// Trilinear. `outside` is the address mode of every axis.
Ref<MTL::SamplerDescriptor> linear(MTL::SamplerAddressMode outside) {
    auto desc = make_descriptor<MTL::SamplerDescriptor>();
    desc->setMinFilter(MTL::SamplerMinMagFilterLinear);
    desc->setMagFilter(MTL::SamplerMinMagFilterLinear);
    desc->setMipFilter(MTL::SamplerMipFilterLinear);
    for (const auto set :
         {&MTL::SamplerDescriptor::setSAddressMode, &MTL::SamplerDescriptor::setTAddressMode,
          &MTL::SamplerDescriptor::setRAddressMode}) {
        (desc.get()->*set)(outside);
    }
    desc->setSupportArgumentBuffers(true);
    return desc;
}

// Compares with the first level. Outside the image it reads the greatest depth.
Ref<MTL::SamplerDescriptor> shadow_compare() {
    auto desc = linear(MTL::SamplerAddressModeClampToBorderColor);
    desc->setMipFilter(MTL::SamplerMipFilterNotMipmapped);
    desc->setBorderColor(MTL::SamplerBorderColorOpaqueWhite);
    desc->setCompareFunction(MTL::CompareFunctionLess);
    return desc;
}

} // namespace

MetalBindGroups::MetalBindGroups(MTL::Device& device)
    : linear_clamp_(
          own(device.newSamplerState(linear(MTL::SamplerAddressModeClampToEdge).get()), "sampler")),
      linear_repeat_(
          own(device.newSamplerState(linear(MTL::SamplerAddressModeRepeat).get()), "sampler")),
      shadow_compare_(own(device.newSamplerState(shadow_compare().get()), "sampler")) {}

const MTL::SamplerState& MetalBindGroups::sampler(StaticSampler name) const {
    switch (name) {
    case StaticSampler::LinearRepeat:
        return *linear_repeat_.get();
    case StaticSampler::ShadowCompare:
        return *shadow_compare_.get();
    case StaticSampler::LinearClamp:
        break;
    }
    return *linear_clamp_.get();
}

std::string MetalBindGroups::error(const BindGroupLayout& layout,
                                   std::span<const BindGroupResource> resources,
                                   const MetalResources& known) {
    const auto image_info = [&known](ImageHandle handle) -> std::optional<BoundImageInfo> {
        const MetalImage* const image = known.find(handle);
        if (image == nullptr) {
            return std::nullopt;
        }
        return BoundImageInfo{.cube = image->cube,
                              .usage = image->desc.usage,
                              .mip_levels = image->mip_levels,
                              .array_layers = image->desc.array_layers,
                              .depth = image->depth};
    };
    const auto buffer_info = [&known](BufferHandle handle) -> std::optional<BoundBufferInfo> {
        const MetalBuffer* const buffer = known.find(handle);
        if (buffer == nullptr) {
            return std::nullopt;
        }
        return BoundBufferInfo{.size = buffer->desc.size, .usage = buffer->desc.usage};
    };
    return bind_group_error(layout, resources, image_info, buffer_info, kBufferOffsetAlignment);
}

MTL::GPUAddress MetalBindGroups::write(const BindGroupLayout& layout,
                                       std::span<const BindGroupResource> resources,
                                       MetalResources& known, MetalArguments& arguments) const {
    static_assert(sizeof(MTL::ResourceID) == sizeof(std::uint64_t));
    std::uint32_t members = 0;
    for (const BindGroupLayoutEntry& entry : layout.entries) {
        members = std::max(members, entry.binding + 1);
    }
    std::vector<std::uint64_t> block(members);
    for (const BindGroupLayoutEntry& entry : layout.entries) {
        const auto resource = std::ranges::find(resources, entry.name, &BindGroupResource::name);
        std::uint64_t& member = block.at(entry.binding);
        if (const auto* sampled = std::get_if<SampledTextureView>(&resource->value)) {
            member = known.view(sampled->image, entry.shape, sampled->base_mip, sampled->mip_count)
                         .gpuResourceID()
                         ._impl;
        } else if (const auto* storage = std::get_if<StorageTextureView>(&resource->value)) {
            member = known.view(storage->image, entry.shape, storage->mip, 1).gpuResourceID()._impl;
        } else if (const auto* range = std::get_if<BufferRange>(&resource->value)) {
            member = known.find(range->buffer)->buffer->gpuAddress() + range->offset;
        } else {
            member = sampler(std::get<StaticSampler>(resource->value)).gpuResourceID()._impl;
        }
    }
    return arguments.write(block.data(), block.size() * sizeof(std::uint64_t));
}

} // namespace aurore::rhi
