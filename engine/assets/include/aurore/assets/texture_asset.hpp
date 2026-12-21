#pragma once

// engine/assets - texture assets (spec 0022-textured-pbr-material-assets, T002; ADR-0021
// sections 1-2, human-approved 2026-11-03).
//
// A texture asset is a PNG or JPEG file with a sidecar of kind "texture". It carries no
// per-texture settings: the colour-space role belongs to the material slot that references the
// image (ADR-0021 section 2), so the same image can be a colour map and a data map.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <vector>

namespace aurore::assets {

// How a texture's texels are interpreted by the shader: Color is sRGB-encoded and decoded to
// linear on sampling, Data is linear (normal, roughness, metallic and occlusion maps).
enum class TextureRole : std::uint8_t {
    Color,
    Data,
};

// The largest side an image may have. The residency module checks that it fits a GPU texture.
inline constexpr std::uint32_t kMaxImageExtent = 8192;

// 8-bit RGBA pixels, tightly packed, top row first.
struct DecodedImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::byte> rgba8;
};

// Thrown for an image that cannot be used: not a PNG/JPEG, undecodable or truncated, or with a
// side outside 1..kMaxImageExtent. The message names the cause.
class ImageDecodeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Decodes a PNG or JPEG (recognised by its signature, whatever the file name says) to 8-bit RGBA
// through stb_image; a 16-bit PNG is reduced to 8 bits (documented limit of ADR-0021). The
// dimensions are checked before the pixels are decoded, so an oversized image is refused without
// allocating its pixel buffer. Throws ImageDecodeError.
[[nodiscard]] DecodedImage decode_image(std::span<const std::byte> encoded);

// Reads `path` and decodes it; a file that cannot be read is an ImageDecodeError too.
[[nodiscard]] DecodedImage decode_image_file(const std::filesystem::path& path);

} // namespace aurore::assets
