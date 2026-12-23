#pragma once

#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/bindless_members.hpp>

#include <cstdint>

#include "metal_common.hpp"
#include "metal_residency.hpp"

namespace aurore::rhi {

// The bindless table (ADR-0043 Decision 2) as shaders/bindless.slang declares it: an argument
// buffer with the handle of the shared sampler, then those of kMetalBindlessTextures textures. An
// empty slot holds 0. The CPU writes a slot only while no submission reads it.
class MetalBindlessTable {
public:
    MetalBindlessTable(MTL::Device& device, MetalResidency& residency);

    // The slot `texture` now occupies, or kInvalidBindlessIndex for a full table.
    [[nodiscard]] std::uint32_t add(ImageHandle image, const MTL::Texture& texture);
    // Empties `slot`, whose texture the GPU has finished with. Nothing for a slot without one.
    void remove(std::uint32_t slot);

    [[nodiscard]] const BindlessMembers& members() const noexcept {
        return members_;
    }
    [[nodiscard]] MTL::GPUAddress address() const {
        return buffer_->gpuAddress();
    }
    // What the shaders read in `slot`.
    [[nodiscard]] MTL::ResourceID texture(std::uint32_t slot) const;

private:
    [[nodiscard]] MTL::ResourceID* textures() const;

    BindlessMembers members_{kMetalBindlessTextures};
    Ref<MTL::SamplerState> sampler_;
    Ref<MTL::Buffer> buffer_;
};

} // namespace aurore::rhi
