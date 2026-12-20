#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/device.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>

#include "frame_view.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// What the GPU writes for the plants and the grass: one buffer with the indirect arguments of
// their draws, the data the compute passes read and the instances they append.

// `initial_bytes` fill its start. Throws what the device throws.
[[nodiscard]] inline OwnedBuffer
create_generated_instances(rhi::Device& device, std::uint64_t size,
                           std::span<const std::byte> initial_bytes) {
    OwnedBuffer buffer(
        device, device.create_buffer(
                    {.size = static_cast<std::size_t>(size),
                     .usage = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::StorageBuffer |
                              rhi::BufferUsage::IndirectBuffer | rhi::BufferUsage::TransferDst,
                     .memory = rhi::MemoryUsage::GpuOnly}));
    device.upload_buffer_data(buffer.get(), 0, initial_bytes.data(), initial_bytes.size());
    return buffer;
}

// Every graph leaves it where its draws read the instances, so the next frame's first write waits
// for this frame's draws.
[[nodiscard]] inline render_graph::GraphBufferHandle
import_generated_instances(render_graph::RenderGraph& graph, std::string name,
                           rhi::BufferHandle buffer) {
    return graph.import_buffer(std::move(name),
                               {.buffer = buffer,
                                .initial_state = rhi::ResourceState::VertexBufferRead,
                                .final_state = rhi::ResourceState::VertexBufferRead});
}

// Declares that `pass` draws this frame's plants and grass.
inline void read_generated_instances(render_graph::PassDesc& pass, const FrameTextures& textures) {
    for (const render_graph::GraphBufferHandle buffer : {textures.plants, textures.grass}) {
        if (buffer.valid()) {
            pass.buffers.push_back(
                {.buffer = buffer, .usage = render_graph::Usage::IndirectArgument});
            pass.buffers.push_back({.buffer = buffer, .usage = render_graph::Usage::VertexBuffer});
        }
    }
}

} // namespace aurore::scene_renderer
