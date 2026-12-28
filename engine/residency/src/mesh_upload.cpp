#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "aurore/residency/mesh_asset.hpp"

namespace aurore::assets {

std::uint64_t mesh_bytes(const MeshData& mesh) noexcept {
    return std::span(mesh.positions).size_bytes() + std::span(mesh.indices).size_bytes() +
           std::span(mesh.attributes).size_bytes() + std::span(mesh.skin).size_bytes();
}

MeshAsset create_mesh_buffers(rhi::Device& device, const MeshData& mesh) {
    MeshAsset asset;
    const auto create = [&device](std::size_t size, rhi::BufferUsage usage) {
        return device.create_buffer({.size = size,
                                     .usage = usage | rhi::BufferUsage::TransferDst,
                                     .memory = rhi::MemoryUsage::GpuOnly});
    };
    MeshBufferGuard guard(device, asset);
    // The compute pass that moves a skinned mesh reads its streams.
    const rhi::BufferUsage vertices =
        mesh.skin.empty() ? rhi::BufferUsage::VertexBuffer
                          : rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::StorageBuffer;
    asset.vertex_buffer = create(std::span(mesh.positions).size_bytes(), vertices);
    asset.index_buffer =
        create(std::span(mesh.indices).size_bytes(), rhi::BufferUsage::IndexBuffer);
    asset.attribute_buffer = create(std::span(mesh.attributes).size_bytes(), vertices);
    if (!mesh.skin.empty()) {
        asset.skin_buffer =
            create(std::span(mesh.skin).size_bytes(), rhi::BufferUsage::StorageBuffer);
        asset.vertex_count = static_cast<std::uint32_t>(mesh.skin.size());
    }
    asset.sub_meshes = mesh.sub_meshes;
    asset.versions = mesh.versions;
    asset.index_count = mesh.versions.empty() ? static_cast<std::uint32_t>(mesh.indices.size())
                                              : mesh.versions.front().first_index;
    asset.bounds = mesh.bounds;
    guard.release();
    return asset;
}

std::uint64_t upload_mesh_bytes(rhi::Device& device, const MeshAsset& asset, const MeshData& mesh,
                                std::uint64_t offset, std::uint64_t limit) {
    struct Stream {
        rhi::BufferHandle buffer;
        std::span<const std::byte> bytes;
    };
    const std::array streams{
        Stream{asset.vertex_buffer, std::as_bytes(std::span(mesh.positions))},
        Stream{asset.index_buffer, std::as_bytes(std::span(mesh.indices))},
        Stream{asset.attribute_buffer, std::as_bytes(std::span(mesh.attributes))},
        Stream{asset.skin_buffer, std::as_bytes(std::span(mesh.skin))}};
    std::uint64_t copied = 0;
    for (const Stream& stream : streams) {
        if (offset >= stream.bytes.size()) {
            offset -= stream.bytes.size();
            continue;
        }
        const std::uint64_t size =
            std::min<std::uint64_t>(stream.bytes.size() - offset, limit - copied);
        if (size == 0) {
            break;
        }
        device.upload_buffer_data(stream.buffer, static_cast<std::size_t>(offset),
                                  stream.bytes.data() + offset, static_cast<std::size_t>(size));
        copied += size;
        offset = 0;
    }
    return copied;
}

void destroy_mesh_buffers(rhi::Device& device, const MeshAsset& asset) noexcept {
    for (const rhi::BufferHandle buffer :
         {asset.vertex_buffer, asset.index_buffer, asset.attribute_buffer, asset.skin_buffer}) {
        if (buffer.valid()) {
            device.destroy_buffer(buffer);
        }
    }
}

} // namespace aurore::assets
