#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>
#include <aurore/rhi/types.hpp>

#include <cstddef>
#include <cstdint>

namespace aurore::render_graph {

// Identifies a resource of one RenderGraph instance; 0 is invalid.
struct GraphImageTag {};
struct GraphBufferTag {};
using GraphImageHandle = rhi::Handle<GraphImageTag>;
using GraphBufferHandle = rhi::Handle<GraphBufferTag>;

// How a pass uses a resource. A read of a storage image (a shader load, not a sample) is
// ComputeReadWrite: it needs the storage layout.
enum class Usage : std::uint8_t {
    ColorAttachment,
    DepthAttachment,
    FragmentRead,
    ComputeRead,
    ComputeWrite,
    ComputeReadWrite,
    VertexBuffer,
    IndexBuffer,
    IndirectArgument,
    TransferSrc,
    TransferDst,
};

[[nodiscard]] constexpr rhi::ResourceState usage_to_resource_state(Usage usage) noexcept {
    switch (usage) {
    case Usage::ColorAttachment:
        return rhi::ResourceState::ColorAttachmentWrite;
    case Usage::DepthAttachment:
        return rhi::ResourceState::DepthAttachmentWrite;
    case Usage::FragmentRead:
        return rhi::ResourceState::ShaderReadOnly;
    case Usage::ComputeRead:
        return rhi::ResourceState::ComputeShaderReadOnly;
    case Usage::ComputeWrite:
        return rhi::ResourceState::ComputeWrite;
    case Usage::ComputeReadWrite:
        return rhi::ResourceState::ComputeReadWrite;
    case Usage::VertexBuffer:
        return rhi::ResourceState::VertexBufferRead;
    case Usage::IndexBuffer:
        return rhi::ResourceState::IndexBufferRead;
    case Usage::IndirectArgument:
        return rhi::ResourceState::IndirectArgumentRead;
    case Usage::TransferSrc:
        return rhi::ResourceState::TransferSrc;
    case Usage::TransferDst:
        return rhi::ResourceState::TransferDst;
    }
    return rhi::ResourceState::Undefined;
}

// An image the caller owns. `initial_state` is the state of its last use before this graph, with
// Undefined meaning that it holds nothing; `final_state` is the state the graph leaves it in, so
// the caller tracks no state of its own.
struct ImportedImage {
    rhi::ImageHandle image;
    rhi::ResourceState initial_state = rhi::ResourceState::Undefined;
    rhi::ResourceState final_state = rhi::ResourceState::ShaderReadOnly;
    std::uint32_t mip_levels = 1;
    std::uint32_t array_layers = 1;
    // Created with rhi::ImageUsage::Storage, so the async compute queue may use it too.
    bool storage = false;
};

// The same for a buffer. One that only Device::upload_buffer_data filled is already visible to
// every use: import it in the state of its first use.
struct ImportedBuffer {
    rhi::BufferHandle buffer;
    rhi::ResourceState initial_state = rhi::ResourceState::Undefined;
    rhi::ResourceState final_state = rhi::ResourceState::ShaderReadOnly;
};

// A resource the graph creates, whose contents last for this graph only. The RHI usage flags come
// from the passes that use it.
struct TransientImageDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    rhi::Format format = rhi::Format::Undefined;
    std::uint32_t array_layers = 1;
};
struct TransientBufferDesc {
    std::size_t size = 0;
};

} // namespace aurore::render_graph
