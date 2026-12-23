#include "metal_bindless_table.hpp"

#include <cstddef>
#include <cstring>

namespace aurore::rhi {

namespace {

// Every member of an argument buffer is one handle.
constexpr std::size_t kHandleBytes = sizeof(MTL::ResourceID);
static_assert(kHandleBytes == 8);
constexpr NS::UInteger kMaxAnisotropy = 16;

// Trilinear, repeat, anisotropic.
Ref<MTL::SamplerState> repeat_sampler(MTL::Device& device) {
    const auto desc = make_descriptor<MTL::SamplerDescriptor>();
    desc->setMinFilter(MTL::SamplerMinMagFilterLinear);
    desc->setMagFilter(MTL::SamplerMinMagFilterLinear);
    desc->setMipFilter(MTL::SamplerMipFilterLinear);
    desc->setSAddressMode(MTL::SamplerAddressModeRepeat);
    desc->setTAddressMode(MTL::SamplerAddressModeRepeat);
    desc->setRAddressMode(MTL::SamplerAddressModeRepeat);
    desc->setMaxAnisotropy(kMaxAnisotropy);
    desc->setSupportArgumentBuffers(true);
    return own(device.newSamplerState(desc.get()), "sampler");
}

} // namespace

MetalBindlessTable::MetalBindlessTable(MTL::Device& device, MetalResidency& residency)
    : sampler_(repeat_sampler(device)) {
    // Metal fills a new buffer with zeros.
    constexpr std::size_t kBytes =
        (kBindlessTextureBinding + std::size_t{kMetalBindlessTextures}) * kHandleBytes;
    buffer_ = own(device.newBuffer(kBytes, MTL::ResourceStorageModeShared |
                                               MTL::ResourceHazardTrackingModeUntracked),
                  "bindless table");
    residency.add(buffer_.get());
    const MTL::ResourceID sampler = sampler_->gpuResourceID();
    std::memcpy(static_cast<std::byte*>(buffer_->contents()) +
                    (kBindlessSamplerBinding * kHandleBytes),
                &sampler, kHandleBytes);
}

MTL::ResourceID* MetalBindlessTable::textures() const {
    return static_cast<MTL::ResourceID*>(buffer_->contents()) + kBindlessTextureBinding;
}

MTL::ResourceID MetalBindlessTable::texture(std::uint32_t slot) const {
    return slot < members_.capacity() ? textures()[slot] : MTL::ResourceID{};
}

std::uint32_t MetalBindlessTable::add(ImageHandle image, const MTL::Texture& texture) {
    const std::uint32_t slot = members_.add(image);
    if (slot != kInvalidBindlessIndex) {
        textures()[slot] = texture.gpuResourceID();
    }
    return slot;
}

void MetalBindlessTable::remove(std::uint32_t slot) {
    if (members_.remove(slot)) {
        textures()[slot] = {};
    }
}

} // namespace aurore::rhi
