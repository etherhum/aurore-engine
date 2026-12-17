#pragma once

#include <cmath>
#include <cstdint>
#include <optional>

namespace aurore::rhi {

// Subtract before converting to double. Only the low timestampValidBits of the
// universal queue's counter are defined, and it may wrap during a pass.
[[nodiscard]] inline std::optional<double> timestamp_milliseconds(std::uint64_t start,
                                                                  std::uint64_t end,
                                                                  std::uint32_t bits,
                                                                  double period_ns) noexcept {
    if (bits == 0 || bits > 64 || !std::isfinite(period_ns) || period_ns <= 0.0) {
        return std::nullopt;
    }
    const auto mask = ~std::uint64_t{0} >> (64 - bits);
    return static_cast<double>((end - start) & mask) * period_ns / 1'000'000.0;
}

} // namespace aurore::rhi
