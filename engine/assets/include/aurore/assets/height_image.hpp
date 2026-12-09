#pragma once

// Terrain height images (ADR-0035 section 4, 0037:T001): a greyscale PNG (16-bit, or 8-bit widened
// to 16 bits by stb) or a raw `.r16` file (little-endian uint16, a square of samples). Decoding
// only: whether the size suits a terrain is the scene's rule (scene::make_imported_terrain).

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace aurore::assets {

// Largest accepted side of a height image, in samples (a 2049 x 2049 terrain plus margin).
inline constexpr std::uint32_t kMaxHeightImageSide = 4097;

struct HeightImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint16_t> samples; // width * height, row-major from the top row
};

// Decodes a PNG through stb_image's 16-bit loader, keeping the first channel of a multi-channel
// image. Refuses an empty or undecodable file and a side of 0 or above kMaxHeightImageSide.
[[nodiscard]] std::expected<HeightImage, std::string>
decode_png_height_image(std::span<const std::byte> encoded);

// Interprets raw little-endian uint16 samples as a square image; refuses a byte count that is odd,
// zero or not the square of a side in [1, kMaxHeightImageSide].
[[nodiscard]] std::expected<HeightImage, std::string>
decode_r16_height_image(std::span<const std::byte> raw);

// Reads `path` and decodes it by extension (case-insensitive `.png` or `.r16`); any other
// extension or an unreadable file is refused with its cause.
[[nodiscard]] std::expected<HeightImage, std::string>
load_height_image(const std::filesystem::path& path);

} // namespace aurore::assets
