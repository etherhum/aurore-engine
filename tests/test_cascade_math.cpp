#include <aurore/shadows/cascade_math.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>

using namespace aurore::shadows;
using Catch::Matchers::WithinAbs;

// spec 0009, T004: verifies compute_cascade_splits()'s practical split
// scheme (blend of pure logarithmic and pure uniform splits) against
// hand-computed expected values and the formula's documented boundary
// properties (lambda = 0 / lambda = 1).

TEST_CASE("compute_cascade_splits produces strictly increasing splits", "[shadows]") {
    const auto splits = compute_cascade_splits<4>(0.1F, 100.0F, 0.5F);
    for (std::size_t i = 1; i < splits.size(); ++i) {
        CHECK(splits[i] > splits[i - 1]);
    }
    CHECK(splits.back() == splits[splits.size() - 1]);
    CHECK_THAT(splits.back(), WithinAbs(100.0F, 0.001F));
}

TEST_CASE("compute_cascade_splits with lambda = 0 reduces to pure uniform splits", "[shadows]") {
    constexpr float near = 1.0F;
    constexpr float far = 100.0F;
    const auto splits = compute_cascade_splits<4>(near, far, 0.0F);
    for (std::size_t i = 1; i <= splits.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(splits.size());
        const float expected_uniform = near + (far - near) * t;
        CHECK_THAT(splits[i - 1], WithinAbs(expected_uniform, 0.001F));
    }
}

TEST_CASE("compute_cascade_splits with lambda = 1 reduces to pure logarithmic splits",
          "[shadows]") {
    constexpr float near = 1.0F;
    constexpr float far = 100.0F;
    const auto splits = compute_cascade_splits<4>(near, far, 1.0F);
    for (std::size_t i = 1; i <= splits.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(splits.size());
        const float expected_log = near * std::pow(far / near, t);
        CHECK_THAT(splits[i - 1], WithinAbs(expected_log, 0.001F));
    }
}

TEST_CASE("compute_cascade_splits with lambda = 0.5 blends uniform and logarithmic splits",
          "[shadows]") {
    constexpr float near = 1.0F;
    constexpr float far = 100.0F;
    const auto splits = compute_cascade_splits<4>(near, far, 0.5F);
    for (std::size_t i = 1; i <= splits.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(splits.size());
        const float expected_log = near * std::pow(far / near, t);
        const float expected_uniform = near + (far - near) * t;
        const float expected = 0.5F * expected_log + 0.5F * expected_uniform;
        CHECK_THAT(splits[i - 1], WithinAbs(expected, 0.001F));
    }
}
