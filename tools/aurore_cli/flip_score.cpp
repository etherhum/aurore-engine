// NVIDIA's FLIP (ADR-0052 Decision 3). Its header defines macros and prints to stdout on an error
// of the HDR path, which is not used, so it stays in this file.

#include <algorithm>
#include <nvidia-flip/FLIP.h>
#include <stdexcept>

#include "golden_diff.hpp"

namespace aurore::cli {
namespace {

void load(FLIP::image<FLIP::color3>& image, std::span<const std::uint8_t> rgb) {
    constexpr float kLevels = 255.0F;
    const int width = image.getWidth();
    std::size_t i = 0;
    for (int y = 0; y < image.getHeight(); ++y) {
        for (int x = 0; x < width; ++x, i += 3) {
            const FLIP::color3 srgb(static_cast<float>(rgb[i]) / kLevels,
                                    static_cast<float>(rgb[i + 1]) / kLevels,
                                    static_cast<float>(rgb[i + 2]) / kLevels);
            image.set(x, y, FLIP::color3::sRGBToLinearRGB(srgb));
        }
    }
}

// The mean over [left, right) x [top, bottom).
double mean_of(const FLIP::image<float>& map, int left, int right, int top, int bottom) {
    double total = 0;
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            total += static_cast<double>(map.get(x, y));
        }
    }
    return total / (static_cast<double>(right - left) * (bottom - top));
}

} // namespace

FlipScore flip_rgb(std::span<const std::uint8_t> reference, std::span<const std::uint8_t> actual,
                   int width, int height) {
    if (width <= 0 || height <= 0 || reference.size() != actual.size() ||
        reference.size() !=
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3) {
        throw std::invalid_argument("expected matching RGB images");
    }
    if (std::ranges::equal(reference, actual)) {
        return {};
    }
    FLIP::image<FLIP::color3> expected(width, height);
    FLIP::image<FLIP::color3> rendered(width, height);
    load(expected, reference);
    load(rendered, actual);
    FLIP::image<float> map(width, height, 0.0F);
    // The defaults: a 4K display 0.7 m wide, seen from 0.7 m.
    FLIP::Parameters parameters;
    FLIP::evaluate(expected, rendered, false, parameters, map);

    FlipScore score{.mean = mean_of(map, 0, width, 0, height)};
    for (int top = 0; top < height; top += kFlipTile) {
        for (int left = 0; left < width; left += kFlipTile) {
            const double tile = mean_of(map, left, std::min(left + kFlipTile, width), top,
                                        std::min(top + kFlipTile, height));
            if (tile > score.worst_tile) {
                score.worst_tile = tile;
                score.tile_x = left;
                score.tile_y = top;
            }
        }
    }
    return score;
}

} // namespace aurore::cli
