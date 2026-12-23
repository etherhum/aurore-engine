// The CPU half of the conformance bench: a comparison that cannot fail would pass every GPU case.

#include <aurore/rhi/device.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <random>

#include "gpu_bench.hpp"

using namespace aurore;

TEST_CASE("the GPU bench tells different results apart", "[rhi]") {
    std::array<std::uint32_t, 4> words{0, 1, 2, 3};
    const std::uint32_t before = test::digest(words);
    CHECK(test::digest(words) == before);
    std::swap(words[1], words[2]);
    CHECK(test::digest(words) != before);
    std::swap(words[1], words[2]);
    words[3] ^= 1U;
    CHECK(test::digest(words) != before);

    CHECK(test::half_to_float(0x3C00) == 1.0F);
    CHECK(test::half_to_float(0xC500) == -5.0F);
    CHECK(test::half_to_float(0x0001) == 5.9604644775390625e-8F); // the smallest subnormal
    CHECK(test::half_to_float(0x7BFF) == 65504.0F);

    CHECK(test::srgb({0.0F, 1.0F, 0.5F, 0.5F}) == test::Rgba{0, 255, 188, 128});
    CHECK(test::near({10, 20, 30, 40}, {11, 19, 30, 40}));
    CHECK_FALSE(test::near({10, 20, 30, 40}, {10, 20, 30, 42}));

    std::mt19937 random(1); // NOLINT(bugprone-random-generator-seed): reproducible
    const test::Bytes bytes = test::random_bytes(random, 7);
    CHECK(bytes.size() == 7);
    CHECK(bytes != test::random_bytes(random, 7));
}
