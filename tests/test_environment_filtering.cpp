#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <utility>
#include <vector>

#include "environment_reference.hpp"

// The CPU reference of the GPU environment build against analytic cases (ADR-0023 section 9,
// 0024:T003). These pin the formulas the compute shaders implement; the shaders themselves run only
// on real hardware and are compared with this reference live (the T003 acceptance, KI-0001).

using namespace aurore;
using namespace aurore::test::envref;
using Catch::Approx;

namespace {

constexpr std::uint32_t kSamples = 64;
constexpr std::uint32_t kSourceFace = 16;
constexpr std::uint32_t kLevelFace = 8;

Equirect constant_sky(const glm::vec3& radiance, std::uint32_t width = 32,
                      std::uint32_t height = 16) {
    Equirect image{.width = width, .height = height, .texels = {}};
    image.texels.assign(static_cast<std::size_t>(width) * height, radiance);
    return image;
}

// A smooth sky: the direction itself, remapped to positive radiance.
Equirect gradient_sky(std::uint32_t width = 64, std::uint32_t height = 32) {
    Equirect image{.width = width, .height = height, .texels = {}};
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const glm::vec3 d = aurore::lighting::equirect_direction(
                (static_cast<float>(x) + 0.5F) / static_cast<float>(width),
                (static_cast<float>(y) + 0.5F) / static_cast<float>(height));
            image.texels.push_back(1.5F + d);
        }
    }
    return image;
}

// Dark everywhere except a bright disc around the +x direction.
Equirect spot_sky(float peak) {
    Equirect image = constant_sky(glm::vec3(0.01F), 128, 64);
    const glm::vec3 spot(1.0F, 0.0F, 0.0F);
    for (std::uint32_t y = 0; y < image.height; ++y) {
        for (std::uint32_t x = 0; x < image.width; ++x) {
            const glm::vec3 d = aurore::lighting::equirect_direction(
                (static_cast<float>(x) + 0.5F) / static_cast<float>(image.width),
                (static_cast<float>(y) + 0.5F) / static_cast<float>(image.height));
            if (glm::dot(d, spot) > 0.995F) {
                image.texels[static_cast<std::size_t>(y) * image.width + x] = glm::vec3(peak);
            }
        }
    }
    return image;
}

} // namespace

TEST_CASE("the cube face table agrees with the direction lookup", "[environment][reference]") {
    for (std::uint32_t face = 0; face < 6; ++face) {
        for (std::uint32_t y = 0; y < 8; ++y) {
            for (std::uint32_t x = 0; x < 8; ++x) {
                const glm::vec2 st{(static_cast<float>(x) + 0.5F) / 8.0F,
                                   (static_cast<float>(y) + 0.5F) / 8.0F};
                const FaceSt back = direction_to_face_st(cube_face_direction(face, st));
                REQUIRE(back.face == face);
                REQUIRE(back.st.x == Approx(st.x).margin(1e-5));
                REQUIRE(back.st.y == Approx(st.y).margin(1e-5));
            }
        }
    }
    // The six axes land on the faces of the Vulkan order +X, -X, +Y, -Y, +Z, -Z.
    CHECK(direction_to_face_st({1, 0, 0}).face == 0);
    CHECK(direction_to_face_st({-1, 0, 0}).face == 1);
    CHECK(direction_to_face_st({0, 1, 0}).face == 2);
    CHECK(direction_to_face_st({0, -1, 0}).face == 3);
    CHECK(direction_to_face_st({0, 0, 1}).face == 4);
    CHECK(direction_to_face_st({0, 0, -1}).face == 5);
}

TEST_CASE("a constant environment stays constant at every roughness level",
          "[environment][reference]") {
    const glm::vec3 radiance(0.5F, 2.0F, 8.0F);
    const CubeChain source = build_source_cube(constant_sky(radiance), kSourceFace);
    REQUIRE(source.levels.size() == 5); // 16, 8, 4, 2, 1
    for (const CubeLevel& level : source.levels) {
        for (const glm::vec3& texel : level.texels) {
            REQUIRE(glm::length(texel - radiance) < 1e-4F);
        }
    }
    for (std::uint32_t level = 0; level < 6; ++level) {
        const float roughness = static_cast<float>(level) / 5.0F;
        const CubeLevel filtered = prefilter_level(source, kLevelFace, roughness, kSamples);
        for (const glm::vec3& texel : filtered.texels) {
            REQUIRE(glm::length(texel - radiance) < 1e-3F * glm::length(radiance));
        }
    }
}

TEST_CASE("level zero reproduces the source", "[environment][reference]") {
    const CubeChain source = build_source_cube(gradient_sky(), kSourceFace);
    const CubeLevel mirror = prefilter_level(source, kSourceFace, 0.0F, kSamples);
    REQUIRE(mirror.size == kSourceFace);
    for (std::size_t i = 0; i < mirror.texels.size(); ++i) {
        REQUIRE(glm::length(mirror.texels[i] - source.levels.front().texels[i]) < 1e-5F);
    }
    // At half the resolution it is the box-filtered mip, still the source and not a blur.
    const CubeLevel half = prefilter_level(source, kSourceFace / 2, 0.0F, kSamples);
    for (std::size_t i = 0; i < half.texels.size(); ++i) {
        REQUIRE(glm::length(half.texels[i] - source.levels[1].texels[i]) < 1e-4F);
    }
}

TEST_CASE("the source chain preserves the mean radiance of each face", "[environment][reference]") {
    const CubeChain source = build_source_cube(gradient_sky(), kSourceFace);
    for (std::uint32_t face = 0; face < 6; ++face) {
        glm::vec3 sum0(0.0F);
        for (std::uint32_t y = 0; y < kSourceFace; ++y) {
            for (std::uint32_t x = 0; x < kSourceFace; ++x) {
                sum0 += source.levels[0].at(face, x, y);
            }
        }
        const glm::vec3 mean0 = sum0 / static_cast<float>(kSourceFace * kSourceFace);
        CHECK(glm::length(mean0 - source.levels.back().at(face, 0, 0)) < 1e-4F);
    }
}

TEST_CASE("a bright spot spreads and its peak falls as roughness rises",
          "[environment][reference]") {
    const CubeChain source = build_source_cube(spot_sky(200.0F), kSourceFace * 2);
    float previous_peak = 1.0e9F;
    float previous_far = 0.0F;
    // A probe far from the spot (the opposite side) gathers more of it as the lobe widens.
    const glm::vec3 far_direction(-1.0F, 0.0F, 0.0F);
    const FaceSt far_face = direction_to_face_st(far_direction);
    for (std::uint32_t level = 1; level < 6; ++level) {
        const float roughness = static_cast<float>(level) / 5.0F;
        const CubeLevel filtered = prefilter_level(source, kLevelFace, roughness, 128);
        float peak = 0.0F;
        for (const glm::vec3& texel : filtered.texels) {
            peak = std::max(peak, texel.x);
        }
        CHECK(peak < previous_peak);
        previous_peak = peak;
        const glm::vec3 far_value =
            filtered.at(far_face.face, static_cast<std::uint32_t>(far_face.st.x * kLevelFace),
                        static_cast<std::uint32_t>(far_face.st.y * kLevelFace));
        CHECK(far_value.x >= previous_far - 1e-4F);
        previous_far = far_value.x;
    }
    // The mirror level keeps the spot's full height; roughness 0.2 already lowers it.
    const CubeLevel mirror = prefilter_level(source, kSourceFace * 2, 0.0F, kSamples);
    float mirror_peak = 0.0F;
    for (const glm::vec3& texel : mirror.texels) {
        mirror_peak = std::max(mirror_peak, texel.x);
    }
    CHECK(mirror_peak > 150.0F);
    CHECK(previous_peak < mirror_peak);
}

TEST_CASE("the BRDF lookup is a valid split sum at its corners", "[environment][reference]") {
    constexpr std::uint32_t kSize = 16;
    const std::vector<glm::vec2> lookup = brdf_lookup(kSize, 512);
    const auto at = [&](std::uint32_t nov_index, std::uint32_t roughness_index) {
        return lookup[static_cast<std::size_t>(roughness_index) * kSize + nov_index];
    };
    for (const glm::vec2& texel : lookup) {
        REQUIRE(texel.x >= 0.0F);
        REQUIRE(texel.y >= 0.0F);
        REQUIRE(texel.x + texel.y <= 1.05F); // a white furnace never gains energy
    }
    // Smooth and head-on: the surface reflects nearly everything with F0 and almost nothing with
    // the grazing term, so scale + bias is close to 1 and the bias is near 0.
    const glm::vec2 smooth_head_on = at(kSize - 1, 0);
    CHECK(smooth_head_on.x + smooth_head_on.y == Approx(1.0F).margin(0.05));
    CHECK(smooth_head_on.y < 0.05F);
    // Smooth and grazing: the Fresnel bias dominates.
    const glm::vec2 smooth_grazing = at(0, 0);
    CHECK(smooth_grazing.y > smooth_head_on.y);
    // Away from the delta-like smooth lobe, the importance-sampled integral equals an independent
    // midpoint integration of the same BRDF over a (theta, phi) grid of the hemisphere.
    const auto integrate = [](float n_dot_v, float roughness) {
        const float a = roughness * roughness;
        const float k = a * 0.5F;
        const glm::vec3 v(std::sqrt(1.0F - n_dot_v * n_dot_v), 0.0F, n_dot_v);
        const auto smith = [k](float n_dot_x) { return n_dot_x / (n_dot_x * (1.0F - k) + k); };
        constexpr int kTheta = 256;
        constexpr int kPhi = 512;
        double scale = 0.0;
        double bias = 0.0;
        for (int i = 0; i < kTheta; ++i) {
            const float theta = (static_cast<float>(i) + 0.5F) / kTheta * (kPi / 2.0F);
            for (int j = 0; j < kPhi; ++j) {
                const float phi = (static_cast<float>(j) + 0.5F) / kPhi * (2.0F * kPi);
                const glm::vec3 l(std::sin(theta) * std::cos(phi), std::sin(theta) * std::sin(phi),
                                  std::cos(theta));
                const glm::vec3 h = glm::normalize(v + l);
                const float n_dot_h = h.z;
                const float v_dot_h = glm::dot(v, h);
                // f * NoL = D G / (4 NoV); d(omega) = sin(theta) dtheta dphi.
                const double weight = distribution_ggx(n_dot_h, a) * smith(n_dot_v) * smith(l.z) /
                                      (4.0F * n_dot_v) * std::sin(theta) * (kPi / 2.0F / kTheta) *
                                      (2.0F * kPi / kPhi);
                const double fc = std::pow(1.0F - v_dot_h, 5.0F);
                scale += (1.0 - fc) * weight;
                bias += fc * weight;
            }
        }
        return glm::vec2(static_cast<float>(scale), static_cast<float>(bias));
    };
    for (const auto& [nov_index, roughness_index] :
         {std::pair<std::uint32_t, std::uint32_t>{12, 5}, {8, 9}, {3, 12}, {14, 15}, {1, 8}}) {
        CAPTURE(nov_index, roughness_index);
        const float n_dot_v = (static_cast<float>(nov_index) + 0.5F) / kSize;
        const float roughness = (static_cast<float>(roughness_index) + 0.5F) / kSize;
        const glm::vec2 expected = integrate(n_dot_v, roughness);
        CHECK(at(nov_index, roughness_index).x == Approx(expected.x).margin(0.03));
        CHECK(at(nov_index, roughness_index).y == Approx(expected.y).margin(0.03));
    }
}
