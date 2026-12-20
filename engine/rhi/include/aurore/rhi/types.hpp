#pragma once

#include <cstddef>
#include <cstdint>

namespace aurore::rhi {

enum class Format {
    Undefined = 0,
    R8G8B8A8_UNORM,
    R8G8B8A8_SRGB,
    B8G8R8A8_UNORM,
    B8G8R8A8_SRGB,
    R32G32_SFLOAT,
    R32G32B32_SFLOAT,
    R32G32B32A32_SFLOAT,
    D32_SFLOAT,
    R32G32_UINT,
    // 16-bit float RGBA (8 B per texel): the HDR environment images of ADR-0023. Mandatory in the
    // Vulkan format-support table for sampling, linear filtering, storage and blit; the backend
    // still queries and reports a missing feature (create_sampled_image).
    R16G16B16A16_SFLOAT,
};

enum class BufferUsage : std::uint32_t {
    None = 0,
    VertexBuffer = 1 << 0,
    IndexBuffer = 1 << 1,
    UniformBuffer = 1 << 2,
    StorageBuffer = 1 << 3,
    TransferSrc = 1 << 4,
    TransferDst = 1 << 5,
    // The source of CommandList::draw_indexed_indirect's arguments (ADR-0037 section 3).
    IndirectBuffer = 1 << 6,
};

[[nodiscard]] constexpr BufferUsage operator|(BufferUsage lhs, BufferUsage rhs) noexcept {
    return static_cast<BufferUsage>(static_cast<std::uint32_t>(lhs) |
                                    static_cast<std::uint32_t>(rhs));
}

[[nodiscard]] constexpr BufferUsage operator&(BufferUsage lhs, BufferUsage rhs) noexcept {
    return static_cast<BufferUsage>(static_cast<std::uint32_t>(lhs) &
                                    static_cast<std::uint32_t>(rhs));
}

[[nodiscard]] constexpr bool has_flag(BufferUsage flags, BufferUsage flag) noexcept {
    return (flags & flag) == flag;
}

enum class ImageUsage : std::uint32_t {
    None = 0,
    ColorAttachment = 1 << 0,
    DepthStencilAttachment = 1 << 1,
    Sampled = 1 << 2,
    Storage = 1 << 3,
    TransferSrc = 1 << 4,
    TransferDst = 1 << 5,
};

[[nodiscard]] constexpr ImageUsage operator|(ImageUsage lhs, ImageUsage rhs) noexcept {
    return static_cast<ImageUsage>(static_cast<std::uint32_t>(lhs) |
                                   static_cast<std::uint32_t>(rhs));
}

[[nodiscard]] constexpr ImageUsage operator&(ImageUsage lhs, ImageUsage rhs) noexcept {
    return static_cast<ImageUsage>(static_cast<std::uint32_t>(lhs) &
                                   static_cast<std::uint32_t>(rhs));
}

[[nodiscard]] constexpr bool has_flag(ImageUsage flags, ImageUsage flag) noexcept {
    return (flags & flag) == flag;
}

enum class MemoryUsage {
    GpuOnly,
    CpuToGpu,
    GpuToCpu,
};

struct BufferDesc {
    std::size_t size = 0;
    BufferUsage usage = BufferUsage::None;
    MemoryUsage memory = MemoryUsage::GpuOnly;

    friend constexpr bool operator==(const BufferDesc&, const BufferDesc&) noexcept = default;
};

struct ImageDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Format format = Format::Undefined;
    ImageUsage usage = ImageUsage::None;
    MemoryUsage memory = MemoryUsage::GpuOnly;

    // Number of array layers; 1 is a single-layer 2D image. More than 1 makes a 2D array with
    // a whole-array view for sampling every layer and one view per layer for rendering into it
    // (CommandList::begin_shadow_rendering).
    std::uint32_t array_layers = 1;

    friend constexpr bool operator==(const ImageDesc&, const ImageDesc&) noexcept = default;
};

// What a resource needs from a memory block it is placed in (Device::create_memory). Resources with
// any of these may lie side by side: the size and the alignment already keep them apart.
struct MemoryRequirements {
    std::uint64_t size = 0;
    std::uint64_t alignment = 1;
    // An opaque set: a resource fits a block made for the same set.
    std::uint32_t memory_types = 0;
};

} // namespace aurore::rhi
