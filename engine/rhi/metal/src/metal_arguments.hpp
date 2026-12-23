#pragma once

#include <cstddef>
#include <vector>

#include "metal_common.hpp"
#include "metal_residency.hpp"

namespace aurore::rhi {

// What the draws of one recording read through addresses: a table of buffer slots per stage, and
// the memory of the data that lives as long as the recording (push constants). A draw keeps the
// table as it was when it was recorded.
class MetalArguments {
public:
    // Blocks are added when a recording needs more, and kept.
    static constexpr std::size_t kBlockBytes = std::size_t{64} * 1024;

    MetalArguments(MTL::Device& device, MetalResidency& residency);

    // Starts a recording with empty tables. The GPU has finished with the last one.
    void begin();
    // Copies `size` (> 0, at most kBlockBytes) bytes for the GPU to read, at a multiple of 16.
    [[nodiscard]] MTL::GPUAddress write(const void* data, std::size_t size);

    [[nodiscard]] MTL4::ArgumentTable& vertex() const {
        return *vertex_.get();
    }
    [[nodiscard]] MTL4::ArgumentTable& fragment() const {
        return *fragment_.get();
    }

private:
    MTL::Device& device_;
    MetalResidency& residency_;
    Ref<MTL4::ArgumentTable> vertex_;
    Ref<MTL4::ArgumentTable> fragment_;
    std::vector<Ref<MTL::Buffer>> blocks_;
    std::size_t block_ = 0; // the one being filled
    std::size_t used_ = 0;  // of that block
};

} // namespace aurore::rhi
