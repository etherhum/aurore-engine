#pragma once

#include <aurore/rhi/bind_group.hpp>

#include <span>
#include <string>

#include "metal_arguments.hpp"
#include "metal_common.hpp"
#include "metal_resources.hpp"

namespace aurore::rhi {

// Writes parameter blocks. In a Metal shader a block is an argument buffer of 8-byte members: the
// address of a buffer, or the handle of a texture or a sampler, at the place reflection gives
// (BindGroupLayoutEntry::binding).
class MetalBindGroups {
public:
    explicit MetalBindGroups(MTL::Device& device);

    // Why `resources` do not fill `layout`, or an empty string.
    [[nodiscard]] static std::string error(const BindGroupLayout& layout,
                                           std::span<const BindGroupResource> resources,
                                           const MetalResources& known);
    // The address of the block, which lives as long as the recording of `arguments`. `resources`
    // fill `layout`.
    [[nodiscard]] MTL::GPUAddress write(const BindGroupLayout& layout,
                                        std::span<const BindGroupResource> resources,
                                        MetalResources& known, MetalArguments& arguments) const;

private:
    [[nodiscard]] const MTL::SamplerState& sampler(StaticSampler name) const;

    Ref<MTL::SamplerState> linear_clamp_;
    Ref<MTL::SamplerState> linear_repeat_;
    Ref<MTL::SamplerState> shadow_compare_;
};

} // namespace aurore::rhi
