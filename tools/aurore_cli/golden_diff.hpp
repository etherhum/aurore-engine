#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace aurore::cli {
struct PixelDiff {
    std::size_t changed = 0;
    int peak = 0;
    double mean = 0;
    std::vector<std::uint8_t> map;
    [[nodiscard]] bool passes(std::size_t max_changed, int max_error) const noexcept {
        return changed <= max_changed && peak <= max_error;
    }
};

// Interleaved sRGB bytes. The map amplifies the absolute difference in each channel.
[[nodiscard]] PixelDiff compare_rgb(std::span<const std::uint8_t> reference,
                                    std::span<const std::uint8_t> actual);

// The perceptual difference (NVIDIA FLIP), from 0 for no visible difference to 1, for two backends
// whose images are never equal byte for byte (ADR-0052 Decision 3). A small fault hardly moves the
// mean of an image, so the worst tile decides.
inline constexpr int kFlipTile = 40;
// Between the worst tile of a healthy Metal image (0.049) and that of the mildest fault tried
// (0.108).
inline constexpr double kMaxFlipTile = 0.075;

struct FlipScore {
    double mean = 0;
    double worst_tile = 0; // the highest mean over a tile of kFlipTile x kFlipTile pixels
    int tile_x = 0;        // its top-left pixel
    int tile_y = 0;
    [[nodiscard]] bool passes(double max_tile) const noexcept {
        return worst_tile <= max_tile;
    }
};

// Interleaved sRGB bytes. Tiles at the right and bottom edges may be smaller.
[[nodiscard]] FlipScore flip_rgb(std::span<const std::uint8_t> reference,
                                 std::span<const std::uint8_t> actual, int width, int height);
} // namespace aurore::cli
