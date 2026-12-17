#include "golden_diff.hpp"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace aurore::cli {
PixelDiff compare_rgb(std::span<const std::uint8_t> reference,
                      std::span<const std::uint8_t> actual) {
    if (reference.empty() || reference.size() != actual.size() || reference.size() % 3 != 0) {
        throw std::invalid_argument("expected matching RGB images");
    }
    PixelDiff diff;
    diff.map.resize(reference.size());
    std::uint64_t total = 0;
    for (std::size_t pixel = 0; pixel < reference.size(); pixel += 3) {
        int peak = 0;
        for (std::size_t i = pixel; i < pixel + 3; ++i) {
            const int error = std::abs(reference[i] - actual[i]);
            peak = std::max(peak, error);
            total += static_cast<std::uint64_t>(error);
            diff.map[i] = static_cast<std::uint8_t>(std::min(error * 16, 255));
        }
        diff.peak = std::max(diff.peak, peak);
        if (peak != 0) {
            ++diff.changed;
        }
    }
    diff.mean = static_cast<double>(total) / static_cast<double>(reference.size());
    return diff;
}
} // namespace aurore::cli
