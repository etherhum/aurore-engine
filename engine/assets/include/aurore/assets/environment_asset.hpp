#pragma once

// engine/assets - environment assets (spec 0024-hdr-skylight, T002; ADR-0023 sections 1-2,
// human-approved 2026-11-28).
//
// An environment asset is a Radiance `.hdr` file (RGBE, run-length encoded, 2:1 equirectangular)
// with a sidecar of kind "environment". It carries no per-asset settings: intensity and yaw
// belong to the scene (ADR-0023 section 6). Decoding keeps the radiance as 32-bit linear floats:
// nothing is sRGB-decoded and nothing is reduced to 8 bits.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <vector>

namespace aurore::assets {

// The widest environment image accepted (ADR-0023 section 1); the height is half of it.
inline constexpr std::uint32_t kMaxEnvironmentWidth = 4096;

// The largest finite half-float, the cap applied to radiance before the GPU upload and before the
// diffuse projection (ADR-0023 section 1).
inline constexpr float kHalfFloatMax = 65504.0F;

// Linear RGB radiance, three floats per pixel, tightly packed, top row first (the file's `-Y`,
// `+X` orientation).
struct HdrImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<float> rgb;
};

// Thrown for a file that is not a usable environment image. The message names the one cause:
// not a Radiance file, an unsupported FORMAT or orientation, a non-positive size, an aspect ratio
// other than 2:1, a width above kMaxEnvironmentWidth, unsupported or truncated pixel data.
class HdrDecodeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Decodes a Radiance image through stb_image's float loader (`stbi_loadf_from_memory`). The
// header and the pixel-data structure are validated first, from the bytes alone, so every
// refusal has its own cause and an oversized or truncated file never reaches stb (which would
// fill the missing data with zeros without an error). The size limits are checked before any
// pixel buffer is allocated. Throws HdrDecodeError; nothing is returned or kept on a failure.
//
// Pixel data of a width of 8 or more must be new-style run-length encoded (what every current
// Radiance writer produces); a flat or old-style file of that width is refused, because stb
// decodes it incorrectly. Narrower widths (2 to 7) are stored flat.
[[nodiscard]] HdrImage decode_hdr_image(std::span<const std::byte> encoded);

// Reads `path` and decodes it; a file that cannot be read is an HdrDecodeError too.
[[nodiscard]] HdrImage decode_hdr_image_file(const std::filesystem::path& path);

// Caps every value to [0, kHalfFloatMax] in place so the half-float conversion cannot produce an
// infinity; a NaN becomes 0. Returns how many values were changed. Radiance decoded from RGBE is
// never negative or NaN; the contract is stated for any input.
std::size_t clamp_radiance_to_half_range(std::span<float> values) noexcept;

// A square RGBA8 thumbnail of an environment for the Assets window (ADR-0023 section 2): the
// equirect image is box-filtered to fit `edge` pixels wide, kept at its aspect ratio and centred
// vertically on opaque black, each pixel tone mapped with the Narkowicz ACES curve of the lit
// shader and encoded with the sRGB transfer function (so it is shown as an sRGB texture). The
// bytes are `edge * edge * 4`, top row first. Throws std::invalid_argument for edge 0 or an
// image without pixels.
[[nodiscard]] std::vector<std::byte> environment_thumbnail_rgba8(const HdrImage& image,
                                                                 std::uint32_t edge);

} // namespace aurore::assets
