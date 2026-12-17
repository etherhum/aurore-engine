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
} // namespace aurore::cli
