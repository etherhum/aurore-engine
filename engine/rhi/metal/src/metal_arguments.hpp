#pragma once

#include <cstddef>
#include <vector>

#include "metal_common.hpp"
#include "metal_residency.hpp"

namespace aurore::rhi {

// What the draws and dispatches of one recording read through addresses: a table of buffer slots
// per stage, and the memory of the data that lives as long as the recording (push constants and
// parameter blocks). A draw or a dispatch keeps the table as it was when it was recorded.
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
    [[nodiscard]] MTL4::ArgumentTable& compute() const {
        return *compute_.get();
    }
    // Of the backend's own kernel (MetalPipelines::fill), so it leaves the caller's bindings alone.
    [[nodiscard]] MTL4::ArgumentTable& fill() const {
        return *fill_.get();
    }

private:
    MTL::Device& device_;
    MetalResidency& residency_;
    Ref<MTL4::ArgumentTable> vertex_;
    Ref<MTL4::ArgumentTable> fragment_;
    Ref<MTL4::ArgumentTable> compute_;
    Ref<MTL4::ArgumentTable> fill_;
    std::vector<Ref<MTL::Buffer>> blocks_;
    std::size_t block_ = 0; // the one being filled
    std::size_t used_ = 0;  // of that block
};

} // namespace aurore::rhi
