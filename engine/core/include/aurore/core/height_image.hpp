#pragma once

#include <cstdint>
#include <vector>

namespace aurore::core {

struct HeightImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint16_t> samples; // width * height, row-major from the top row
};

} // namespace aurore::core
