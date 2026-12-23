#pragma once

#include <aurore/rhi/types.hpp>

#include "metal_common.hpp"

namespace aurore::rhi {

// What the layer of a window draws in (metal_surface.mm).
inline constexpr Format kDrawableFormat = Format::B8G8R8A8_SRGB;

// Throws std::invalid_argument for a format no texture has.
[[nodiscard]] inline MTL::PixelFormat pixel_format(Format format) {
    switch (format) {
    case Format::R8G8B8A8_UNORM:
        return MTL::PixelFormatRGBA8Unorm;
    case Format::R8G8B8A8_SRGB:
        return MTL::PixelFormatRGBA8Unorm_sRGB;
    case Format::B8G8R8A8_UNORM:
        return MTL::PixelFormatBGRA8Unorm;
    case Format::B8G8R8A8_SRGB:
        return MTL::PixelFormatBGRA8Unorm_sRGB;
    case Format::R32G32_SFLOAT:
        return MTL::PixelFormatRG32Float;
    case Format::R32G32B32A32_SFLOAT:
        return MTL::PixelFormatRGBA32Float;
    case Format::D32_SFLOAT:
        return MTL::PixelFormatDepth32Float;
    case Format::R32G32_UINT:
        return MTL::PixelFormatRG32Uint;
    case Format::R16G16B16A16_SFLOAT:
        return MTL::PixelFormatRGBA16Float;
    case Format::Undefined:
    case Format::R32G32B32_SFLOAT: // vertex data only
        break;
    }
    throw std::invalid_argument("Metal has no texture of this format");
}

// Throws std::invalid_argument for a format no vertex attribute has.
[[nodiscard]] inline MTL::VertexFormat vertex_format(Format format) {
    switch (format) {
    case Format::R8G8B8A8_UNORM:
        return MTL::VertexFormatUChar4Normalized;
    case Format::B8G8R8A8_UNORM:
        return MTL::VertexFormatUChar4Normalized_BGRA;
    case Format::R32G32_SFLOAT:
        return MTL::VertexFormatFloat2;
    case Format::R32G32B32_SFLOAT:
        return MTL::VertexFormatFloat3;
    case Format::R32G32B32A32_SFLOAT:
        return MTL::VertexFormatFloat4;
    case Format::R32G32_UINT:
        return MTL::VertexFormatUInt2;
    case Format::R16G16B16A16_SFLOAT:
        return MTL::VertexFormatHalf4;
    case Format::Undefined:
    case Format::R8G8B8A8_SRGB:
    case Format::B8G8R8A8_SRGB:
    case Format::D32_SFLOAT:
        break;
    }
    throw std::invalid_argument("Metal has no vertex attribute of this format");
}

} // namespace aurore::rhi
