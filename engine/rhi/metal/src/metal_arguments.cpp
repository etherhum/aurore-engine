#include "metal_arguments.hpp"

#include <aurore/rhi/bind_group.hpp>

#include <cstring>

namespace aurore::rhi {

namespace {

// The largest alignment of a shader type.
constexpr std::size_t kAlignment = 16;

Ref<MTL4::ArgumentTable> make_table(MTL::Device& device) {
    const auto desc = make_descriptor<MTL4::ArgumentTableDescriptor>();
    desc->setMaxBufferBindCount(kMetalBufferSlots);
    NS::Error* error = nullptr;
    MTL4::ArgumentTable* const table = device.newArgumentTable(desc.get(), &error);
    return own(table, "argument table", error);
}

} // namespace

MetalArguments::MetalArguments(MTL::Device& device, MetalResidency& residency)
    : device_(device), residency_(residency), vertex_(make_table(device)),
      fragment_(make_table(device)), compute_(make_table(device)), fill_(make_table(device)) {}

void MetalArguments::begin() {
    block_ = 0;
    used_ = 0;
    // The addresses of the last recording may be those of buffers that are gone.
    for (MTL4::ArgumentTable* const table : {vertex_.get(), fragment_.get(), compute_.get()}) {
        for (std::uint32_t slot = 0; slot < kMetalBufferSlots; ++slot) {
            table->setAddress(0, slot);
        }
    }
}

MTL::GPUAddress MetalArguments::write(const void* data, std::size_t size) {
    if (block_ < blocks_.size() && used_ + size > kBlockBytes) {
        ++block_;
        used_ = 0;
    }
    if (block_ == blocks_.size()) {
        blocks_.push_back(
            own(device_.newBuffer(kBlockBytes, MTL::ResourceStorageModeShared |
                                                   MTL::ResourceCPUCacheModeWriteCombined |
                                                   MTL::ResourceHazardTrackingModeUntracked),
                "argument memory"));
        residency_.add(blocks_.back().get());
    }
    MTL::Buffer& block = *blocks_[block_].get();
    const std::size_t offset = used_;
    std::memcpy(static_cast<std::byte*>(block.contents()) + offset, data, size);
    used_ = (offset + size + kAlignment - 1) / kAlignment * kAlignment;
    return block.gpuAddress() + offset;
}

} // namespace aurore::rhi
