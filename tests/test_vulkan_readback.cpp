#include <aurore/rhi/types.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <limits>

#include "../engine/rhi/vulkan/src/vulkan_readback.hpp"

namespace {
using namespace aurore::rhi;

constexpr ImageDesc target{.width = 8192,
                           .height = 8192,
                           .format = Format::R8G8B8A8_SRGB,
                           .usage = ImageUsage::ColorAttachment | ImageUsage::Sampled |
                                    ImageUsage::TransferSrc};

TEST_CASE("RGBA8 readback bounds the copied region independently of target size",
          "[rhi][readback]") {
    CHECK(rgba8_readback_bytes(target, 8191, 8191, 1, 1) == 4);
    CHECK(rgba8_readback_bytes(target, 24, 31, 1920, 1080) == 1920 * 1080 * 4);
    CHECK(rgba8_readback_bytes(target, 4096, 4096, 4096, 4096) == 64 * 1024 * 1024);
    CHECK(rgba8_readback_bytes(target, 0, 0, 4097, 4096) == 0);
    CHECK(rgba8_readback_bytes(target, 0, 0, 0, 1) == 0);
    CHECK(rgba8_readback_bytes(target, 0, 0, 1, 0) == 0);
    CHECK(rgba8_readback_bytes(target, 8191, 0, 2, 1) == 0);
    CHECK(rgba8_readback_bytes(target, 0, 8191, 1, 2) == 0);

    constexpr auto max = std::numeric_limits<std::uint32_t>::max();
    auto large = target;
    large.width = max;
    large.height = max;
    CHECK(rgba8_readback_bytes(large, 2, 2, max, 1) == 0);
    CHECK(rgba8_readback_bytes(large, 2, 2, 1, max) == 0);
    CHECK(rgba8_readback_bytes(large, max - 1, max - 1, 1, 1) == 0);
    CHECK(rgba8_readback_bytes(large, 0, 0, 65536, 65536) == 0);
}

TEST_CASE("RGBA8 readback rejects incompatible viewport targets", "[rhi][readback]") {
    auto image = target;
    image.format = Format::R32G32_UINT;
    CHECK(rgba8_readback_bytes(image, 0, 0, 1, 1) == 0);
    image = target;
    image.array_layers = 2;
    CHECK(rgba8_readback_bytes(image, 0, 0, 1, 1) == 0);
    image = target;
    image.usage = ImageUsage::ColorAttachment | ImageUsage::Sampled;
    CHECK(rgba8_readback_bytes(image, 0, 0, 1, 1) == 0);
    image.usage = ImageUsage::ColorAttachment | ImageUsage::TransferSrc;
    CHECK(rgba8_readback_bytes(image, 0, 0, 1, 1) == 0);
    image.usage = ImageUsage::Sampled | ImageUsage::TransferSrc;
    CHECK(rgba8_readback_bytes(image, 0, 0, 1, 1) == 0);
}

} // namespace
