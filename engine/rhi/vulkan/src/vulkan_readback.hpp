#pragma once

#include <aurore/rhi/types.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>

namespace aurore::rhi {

// Zero rejects the request before allocating staging or host memory. Check offsets
// against VkOffset3D and subtract them only after establishing they are in bounds.
[[nodiscard]] constexpr std::size_t rgba8_readback_bytes(const ImageDesc& image, std::uint32_t x,
                                                         std::uint32_t y, std::uint32_t width,
                                                         std::uint32_t height) noexcept {
    constexpr auto required =
        ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferSrc;
    constexpr std::uint32_t max_offset = std::numeric_limits<std::int32_t>::max();
    constexpr std::uint64_t max_pixels = 4096ULL * 4096;
    if (image.format != Format::R8G8B8A8_SRGB || image.array_layers != 1 ||
        !has_flag(image.usage, required) || width == 0 || height == 0 || x > max_offset ||
        y > max_offset || x >= image.width || y >= image.height || width > image.width - x ||
        height > image.height - y || static_cast<std::uint64_t>(width) * height > max_pixels) {
        return 0;
    }
    return static_cast<std::size_t>(width) * height * 4;
}

} // namespace aurore::rhi
