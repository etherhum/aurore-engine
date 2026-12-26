#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace aurore::rhi {

// Bindless slot index meaning "no texture": CPU-side only, shaders never see it.
inline constexpr std::uint32_t kInvalidBindlessIndex = 0xFFFFFFFFu;

// A 2D texture registered in the bindless table. `bindless_index` is its slot; shaders receive it
// through a push constant or a material record and read it with the functions of
// shaders/bindless.slang.
struct Texture {
    ImageHandle image;
    std::uint32_t bindless_index = kInvalidBindlessIndex;

    [[nodiscard]] constexpr bool valid() const noexcept {
        return image.valid() && bindless_index != kInvalidBindlessIndex;
    }
};

// Largest texture side accepted by Device::create_texture (ADR-0021 section 1/3).
inline constexpr std::uint32_t kMaxTextureExtent = 8192;

// Describes a 2D RGBA8 texture created from caller-supplied pixels
// (Device::create_texture, ADR-0021 section 3). `format` is the colour-space
// role: R8G8B8A8_SRGB for colour data, R8G8B8A8_UNORM for linear data. With
// `generate_mips` the full chain is built by the backend.
struct TextureDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Format format = Format::R8G8B8A8_SRGB;
    bool generate_mips = false;
};

// Mip levels of a texture: floor(log2(max(w, h))) + 1 with a full chain, else 1.
[[nodiscard]] constexpr std::uint32_t texture_mip_levels(const TextureDesc& desc) noexcept {
    if (!desc.generate_mips) {
        return 1;
    }
    const std::uint32_t largest = std::max(desc.width, desc.height);
    return largest == 0 ? 1U : static_cast<std::uint32_t>(std::bit_width(largest));
}

// Returns nullptr when `desc` and a pixel span of `pixel_bytes` are acceptable to
// Device::create_texture, otherwise a static description of the first problem.
[[nodiscard]] constexpr const char* texture_desc_error(const TextureDesc& desc,
                                                       std::size_t pixel_bytes) noexcept {
    if (desc.format != Format::R8G8B8A8_SRGB && desc.format != Format::R8G8B8A8_UNORM) {
        return "format must be R8G8B8A8_SRGB or R8G8B8A8_UNORM";
    }
    if (desc.width == 0 || desc.height == 0) {
        return "extent must not be zero";
    }
    if (desc.width > kMaxTextureExtent || desc.height > kMaxTextureExtent) {
        return "extent exceeds kMaxTextureExtent";
    }
    if (pixel_bytes != static_cast<std::size_t>(desc.width) * desc.height * 4) {
        return "pixel span size must equal width * height * 4";
    }
    return nullptr;
}

// Largest array-layer count of a sampled image (Device::create_sampled_image).
inline constexpr std::uint32_t kMaxSampledImageLayers = 64;

// Faces of a cube image (SampledImageDesc::cube needs exactly this many array layers).
inline constexpr std::uint32_t kCubeFaceCount = 6;

// Bytes per texel of a sampled-image format, 0 for a format create_sampled_image refuses.
[[nodiscard]] constexpr std::size_t sampled_image_texel_bytes(Format format) noexcept {
    switch (format) {
    case Format::R16G16B16A16_SFLOAT:
        return 8;
    case Format::R8G8B8A8_UNORM:
        return 4;
    default:
        return 0;
    }
}

// Largest width, height and depth of a 3D sampled image (SampledImageDesc::depth > 1, ADR-0033
// section 2 amendment): a view-sized froxel volume of 8-pixel tiles covers any render target
// (kMaxTextureExtent / 8 = 1024). The Vulkan specification only guarantees 256 for
// maxImageDimension3D; desktop drivers report 2048 or more, and the backend refuses an extent above
// the device's own limit.
inline constexpr std::uint32_t kMaxVolumeExtent = 2048;

// Describes a GPU image created from caller-supplied or later-written data for sampling (and, with
// Storage usage, for writing by a compute pass, CommandList::bind_group), outside the bindless
// texture table (ADR-0023 section 4): an environment cube, its BRDF lookup, or any HDR
// 2D image. It takes no bindless slot and is released with Device::destroy_image.
//  - `format` is R16G16B16A16_SFLOAT, or R8G8B8A8_UNORM for values in [0, 1] such as noise.
//  - `mip_levels` counts the levels the image holds (a chain is never generated: the caller
//    supplies every level in `data`, or writes them later).
//  - `array_layers` is 1 for a 2D image, 6 for a cube; `cube` selects a cube view (exactly 6
//    layers, a square extent). A non-cube image with more than one layer is a 2D array.
//  - `usage` must contain Sampled and may add Storage, TransferSrc and TransferDst; attachment
//    usage is not supported. The backend adds TransferDst itself when `data` is supplied.
//  - `depth` > 1 makes a 3D image (ADR-0033 section 2): one layer, one mip level, not
//    a cube, every edge at most kMaxVolumeExtent and the device's maxImageDimension3D (checked
//    by the backend). It is sampled with trilinear filtering through
//    a 3D view (`Sampler3D` / `Texture3D`) and, with Storage usage, written as a 3D storage image
//    (`RWTexture3D<float4>`). Its subresource range is always {mip 0, layer 0}. Depth 1 (the
//    default) is every 2D image above.
struct SampledImageDesc {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Format format = Format::R16G16B16A16_SFLOAT;
    std::uint32_t mip_levels = 1;
    std::uint32_t array_layers = 1;
    bool cube = false;
    ImageUsage usage = ImageUsage::Sampled;
    std::uint32_t depth = 1;
};

// Edge of mip level `level` of an image whose base edge is `base`: max(1, base >> level).
[[nodiscard]] constexpr std::uint32_t sampled_image_mip_extent(std::uint32_t base,
                                                               std::uint32_t level) noexcept {
    const std::uint32_t shifted = level >= 32 ? 0U : base >> level;
    return shifted == 0 ? 1U : shifted;
}

// Levels of a full mip chain for a `width` x `height` base: floor(log2(max(w, h))) + 1 (1 for a
// zero extent, which sampled_image_desc_error rejects anyway).
[[nodiscard]] constexpr std::uint32_t sampled_image_full_chain(std::uint32_t width,
                                                               std::uint32_t height) noexcept {
    const std::uint32_t largest = std::max(width, height);
    return largest == 0 ? 1U : static_cast<std::uint32_t>(std::bit_width(largest));
}

// Bytes of the initial data of a sampled image: every mip level, mip-major, then every layer of a
// level in layer order, each layer tightly packed rows top-down (a 3D image: every depth slice in
// order, each slice rows top-down).
[[nodiscard]] constexpr std::size_t
sampled_image_data_bytes(const SampledImageDesc& desc) noexcept {
    std::size_t total = 0;
    for (std::uint32_t level = 0; level < desc.mip_levels; ++level) {
        total += static_cast<std::size_t>(sampled_image_mip_extent(desc.width, level)) *
                 sampled_image_mip_extent(desc.height, level) *
                 sampled_image_mip_extent(desc.depth, level) * desc.array_layers *
                 sampled_image_texel_bytes(desc.format);
    }
    return total;
}

// Returns nullptr when `desc` and an initial-data span of `data_bytes` (0 for none) are
// acceptable to Device::create_sampled_image, otherwise a static description of the first problem.
[[nodiscard]] constexpr const char* sampled_image_desc_error(const SampledImageDesc& desc,
                                                             std::size_t data_bytes) noexcept {
    if (sampled_image_texel_bytes(desc.format) == 0) {
        return "format must be R16G16B16A16_SFLOAT or R8G8B8A8_UNORM";
    }
    if (desc.width == 0 || desc.height == 0) {
        return "extent must not be zero";
    }
    if (desc.width > kMaxTextureExtent || desc.height > kMaxTextureExtent) {
        return "extent exceeds kMaxTextureExtent";
    }
    if (desc.array_layers == 0 || desc.array_layers > kMaxSampledImageLayers) {
        return "array_layers must be in [1, kMaxSampledImageLayers]";
    }
    if (desc.cube && desc.array_layers != kCubeFaceCount) {
        return "a cube image needs exactly 6 array layers";
    }
    if (desc.cube && desc.width != desc.height) {
        return "a cube image must be square";
    }
    if (desc.depth == 0) {
        return "depth must not be zero";
    }
    if (desc.depth > 1) {
        if (desc.width > kMaxVolumeExtent || desc.height > kMaxVolumeExtent ||
            desc.depth > kMaxVolumeExtent) {
            return "a 3D image extent exceeds kMaxVolumeExtent";
        }
        // A cube needs six layers, so this also refuses a 3D cube.
        if (desc.array_layers != 1) {
            return "a 3D image needs exactly 1 array layer";
        }
        if (desc.mip_levels != 1) {
            return "a 3D image needs exactly 1 mip level";
        }
    }
    if (desc.mip_levels == 0 ||
        desc.mip_levels > sampled_image_full_chain(desc.width, desc.height)) {
        return "mip_levels must be in [1, the full chain of the extent]";
    }
    constexpr ImageUsage kAllowed = ImageUsage::Sampled | ImageUsage::Storage |
                                    ImageUsage::TransferSrc | ImageUsage::TransferDst;
    if (!has_flag(desc.usage, ImageUsage::Sampled)) {
        return "usage must contain Sampled";
    }
    if ((static_cast<std::uint32_t>(desc.usage) & ~static_cast<std::uint32_t>(kAllowed)) != 0) {
        return "usage may only add Storage, TransferSrc and TransferDst to Sampled";
    }
    if (data_bytes != 0 && data_bytes != sampled_image_data_bytes(desc)) {
        return "data size must be 0 or the mip-major, layer-major byte count of every level";
    }
    return nullptr;
}

} // namespace aurore::rhi
