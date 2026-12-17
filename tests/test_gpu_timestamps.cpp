#include <aurore/rhi/device.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <limits>

#include "../engine/rhi/vulkan/src/vulkan_timestamp_math.hpp"

namespace {
using aurore::rhi::timestamp_milliseconds;

TEST_CASE("GPU pass times convert queue ticks after unsigned subtraction",
          "[rhi][gpu_timestamps]") {
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    CHECK(timestamp_milliseconds(4, 500004, 64, 2.0) == 1.0);
    CHECK(timestamp_milliseconds(max - 1, max, 64, 1.0) == 0.000001);
    CHECK(timestamp_milliseconds(max - 1, 2, 64, 0.5) == 0.000002);
    CHECK(timestamp_milliseconds(0xFAFFFFFFFEULL, 0xBB00000002ULL, 32, 0.5) == 0.000002);
    CHECK(timestamp_milliseconds(44, 44, 36, 1.0) == 0.0);
}

TEST_CASE("GPU pass times distinguish unsupported timestamps from zero", "[rhi][gpu_timestamps]") {
    CHECK_FALSE(timestamp_milliseconds(0, 0, 0, 1.0));
    CHECK_FALSE(timestamp_milliseconds(0, 0, 65, 1.0));
    CHECK_FALSE(timestamp_milliseconds(0, 1, 32, 0.0));
    CHECK_FALSE(timestamp_milliseconds(0, 1, 32, -1.0));
    CHECK_FALSE(timestamp_milliseconds(0, 1, 32, std::numeric_limits<double>::quiet_NaN()));
}
} // namespace
