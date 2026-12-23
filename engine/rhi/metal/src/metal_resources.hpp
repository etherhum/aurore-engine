#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <vector>

#include "metal_common.hpp"

namespace aurore::rhi {

struct MetalBuffer {
    Ref<MTL::Buffer> buffer;
    BufferDesc desc;
};

struct MetalImage {
    Ref<MTL::Texture> texture;
    ImageDesc desc;
};

// The buffers and images of a device, the residency set that makes them usable, and the uploads
// recorded since the last submission. Placed resources, textures, sampled images and the staging
// ring come with 0048:T006.
class MetalResources {
public:
    explicit MetalResources(MTL::Device& device);

    [[nodiscard]] BufferHandle create_buffer(const BufferDesc& desc);
    [[nodiscard]] ImageHandle create_image(const ImageDesc& desc);

    // Null for a handle that is not live.
    [[nodiscard]] const MetalBuffer* find(BufferHandle handle) const;
    [[nodiscard]] const MetalImage* find(ImageHandle handle) const;

    // The handle is dead at once. The memory is freed when the GPU has passed `value`.
    void destroy(BufferHandle handle, std::uint64_t value);
    void destroy(ImageHandle handle, std::uint64_t value);
    // Frees what waits for `completed` or an earlier value.
    void collect(std::uint64_t completed);

    // Device::upload_buffer_data.
    void upload(BufferHandle buffer, std::size_t offset, const void* data, std::size_t size);
    [[nodiscard]] bool has_uploads() const noexcept {
        return !uploads_.empty();
    }
    // Records every pending copy, in call order, after all earlier work of the queue and before all
    // later work. `value` is the one its submission will signal.
    void record_uploads(MTL4::CommandBuffer& commands, std::uint64_t value);

    // A shared buffer the CPU writes or reads, resident from the next submission on.
    [[nodiscard]] Ref<MTL::Buffer> create_staging(std::size_t size);
    void retire(Ref<MTL::Allocation> allocation, std::uint64_t value);

    // The set to attach to the queue. A submission commits its changes first.
    [[nodiscard]] const MTL::ResidencySet& residency() const {
        return *residency_.get();
    }
    void commit_residency();

private:
    struct Upload {
        Ref<MTL::Buffer> staging;
        Ref<MTL::Buffer> destination;
        std::size_t offset = 0;
    };
    struct Retired {
        Ref<MTL::Allocation> allocation;
        std::uint64_t value = 0;
    };

    void reside(const MTL::Allocation* allocation);

    MTL::Device& device_;
    Ref<MTL::ResidencySet> residency_;
    bool residency_changed_ = false;
    std::unordered_map<std::uint64_t, MetalBuffer> buffers_;
    std::unordered_map<std::uint64_t, MetalImage> images_;
    std::vector<Upload> uploads_;
    std::deque<Retired> retired_; // values never decrease
    std::uint64_t next_id_ = 1;
};

} // namespace aurore::rhi
