// 0052:T003 (ADR-0055): the CPU reference of the volumetric clouds. test_gpu_clouds.cpp compares
// the shaders with it.
#include <aurore/lighting/clouds.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

using namespace aurore;
using namespace aurore::lighting;
using Catch::Approx;

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kPlanet = 6360000.0F; // m

// The optical depth straight up through the low layer.
float depth_above(const CloudParams& params, float x, float z) {
    constexpr int kSteps = 12;
    const float thickness = 1.0F / params.inverse_thickness[0];
    float depth = 0.0F;
    for (int i = 0; i < kSteps; ++i) {
        const float altitude =
            params.base_height[0] + (thickness * (static_cast<float>(i) + 0.5F) / kSteps);
        depth += cloud_extinction(params, {x, 0.0F, z}, altitude) * thickness / kSteps;
    }
    return depth;
}

// The part of the sky that the low layer hides, over a grid of the map.
float covered(const CloudSettings& settings) {
    constexpr int kSide = 16;
    const CloudParams params = make_cloud_params(settings, {});
    int hidden = 0;
    for (int row = 0; row < kSide; ++row) {
        for (int column = 0; column < kSide; ++column) {
            const float x = (static_cast<float>(column) * kCloudMapExtent / kSide) + 137.0F;
            const float z = (static_cast<float>(row) * kCloudMapExtent / kSide) + 71.0F;
            hidden += depth_above(params, x, z) > 1.0F ? 1 : 0;
        }
    }
    return static_cast<float>(hidden) / (kSide * kSide);
}

} // namespace

TEST_CASE("cloud settings: the defaults are valid and every bad value is named",
          "[lighting][clouds]") {
    CHECK(cloud_settings_error({}) == nullptr);
    const struct {
        void (*poison)(CloudSettings&);
        const char* word;
    } bad[] = {
        {[](CloudSettings& s) { s.low.coverage = 1.5F; }, "coverage"},
        {[](CloudSettings& s) { s.high.coverage = kNaN; }, "coverage"},
        {[](CloudSettings& s) { s.high.kind = -0.1F; }, "kind"},
        {[](CloudSettings& s) { s.low.base_height = kNaN; }, "base height"},
        {[](CloudSettings& s) { s.high.thickness = 0.0F; }, "thickness"},
        {[](CloudSettings& s) { s.thin_coverage = 1.5F; }, "thin"},
        {[](CloudSettings& s) { s.density = -1.0F; }, "density"},
        {[](CloudSettings& s) { s.wind.y = kNaN; }, "wind"},
    };
    for (const auto& [poison, word] : bad) {
        CAPTURE(word);
        CloudSettings settings;
        poison(settings);
        const char* error = cloud_settings_error(settings);
        REQUIRE(error != nullptr);
        CHECK(std::string_view(error).find(word) != std::string_view::npos);
    }

    CHECK(has_clouds({}));
    CHECK_FALSE(has_clouds({.density = 0.0F}));
    CHECK_FALSE(has_clouds({.low = {.coverage = 0.0F}}));
    CHECK(has_clouds({.low = {.coverage = 0.0F}, .high = {.coverage = 0.1F}}));
    const CloudSettings thin{.low = {.coverage = 0.0F}, .thin_coverage = 0.3F};
    CHECK(has_clouds(thin));
    CHECK_FALSE(has_deep_clouds(thin));
}

TEST_CASE("the clouds drift by the wind of each moment, and never jump", "[lighting][clouds]") {
    const glm::dvec3 start{100.0, 0.0, 31999.0};
    const glm::dvec3 moved = cloud_drift_after(start, {10.0F, 0.0F, 4.0F}, 0.5);
    CHECK(moved.x == Approx(105.0));
    CHECK(moved.y == 0.0);
    CHECK(moved.z == Approx(1.0)); // wrapped

    // Another wind goes on from there.
    const glm::dvec3 turned = cloud_drift_after(moved, {-10.0F, 2.0F, 0.0F}, 0.5);
    CHECK(turned.x == Approx(100.0));
    CHECK(turned.y == Approx(1.0));
    CHECK(turned.z == Approx(1.0));

    // A clock that was set back, or that is no number, moves nothing.
    for (const double seconds : {0.0, -5.0, std::numeric_limits<double>::infinity(),
                                 std::numeric_limits<double>::quiet_NaN()}) {
        CHECK(cloud_drift_after(start, {10.0F, 0.0F, 0.0F}, seconds) == start);
    }

    // Moved clouds are the same clouds elsewhere.
    const CloudSettings settings{.low = {.coverage = 0.7F}};
    const CloudParams still = make_cloud_params(settings, {});
    const CloudParams drifted = make_cloud_params(settings, {640.0, 0.0, 320.0});
    int clouds = 0;
    for (int i = 0; i < 40; ++i) {
        const glm::vec3 p{static_cast<float>(i) * 311.0F, 0.0F, 95.0F};
        const float before = cloud_extinction(still, p, 1600.0F);
        clouds += before > 0.0F ? 1 : 0;
        CHECK(cloud_extinction(drifted, p + glm::vec3(640.0F, 0.0F, 320.0F), 1600.0F) ==
              Approx(before).margin(1e-4));
    }
    CHECK(clouds > 5);
}

TEST_CASE("the coverage is about the part of the sky that is hidden", "[lighting][clouds]") {
    CHECK(covered({.low = {.coverage = 0.0F}}) == 0.0F);
    CHECK(covered({.low = {.coverage = 1.0F}}) == 1.0F);
    float last = 0.0F;
    for (const float coverage : {0.1F, 0.25F, 0.5F, 0.75F}) {
        CAPTURE(coverage);
        const float hidden = covered({.low = {.coverage = coverage}});
        CHECK(hidden == Approx(coverage).margin(0.12));
        CHECK(hidden > last);
        last = hidden;
    }
}

TEST_CASE("the thin clouds cover their part of the sky, in streaks", "[lighting][clouds]") {
    constexpr int kSide = 48;
    float last = 0.0F;
    for (const float coverage : {0.0F, 0.25F, 0.5F, 0.75F, 1.0F}) {
        CAPTURE(coverage);
        int hidden = 0;
        float least = 1.0F;
        float most = 0.0F;
        for (int i = 0; i < kSide * kSide; ++i) {
            const glm::vec2 texel = cloud_thin_texel((glm::vec2(i % kSide, i / kSide) + 0.5F) /
                                                     static_cast<float>(kSide));
            const float depth = cloud_thin_depth(texel, coverage);
            hidden += depth > 0.05F ? 1 : 0;
            least = std::min(least, texel.y);
            most = std::max(most, texel.y);
            CHECK(depth <= 0.4F); // the sun shows through the thickest
        }
        const float part = static_cast<float>(hidden) / (kSide * kSide);
        CHECK(part >= last);
        CHECK(part == Approx(coverage).margin(0.2));
        CHECK(least < 0.25F);
        CHECK(most > 0.75F);
        last = part;
    }
    // The pattern repeats without a seam.
    CHECK(glm::distance(cloud_thin_texel({0.0F, 0.3F}), cloud_thin_texel({1.0F, 0.3F})) < 1e-3F);
    CHECK(glm::distance(cloud_thin_texel({0.7F, 0.0F}), cloud_thin_texel({0.7F, 1.0F})) < 1e-3F);
}

TEST_CASE("the kind sets how high the clouds reach in their layer", "[lighting][clouds]") {
    CHECK(cloud_top(0.0F) == Approx(0.25F));
    CHECK(cloud_top(1.0F) == Approx(1.0F));
    float last = 0.0F;
    for (int i = 0; i <= 20; ++i) {
        const float kind = static_cast<float>(i) / 20.0F;
        const float top = cloud_top(kind);
        CHECK(top > last);
        last = top;
        CHECK(cloud_profile(kind, 0.0F) == 0.0F);
        CHECK(cloud_profile(kind, top) == Approx(0.0F).margin(1e-5));
        CHECK(cloud_profile(kind, top * 1.01F) == 0.0F);
        CHECK(cloud_profile(kind, top * 0.3F) > 0.8F);
    }

    const CloudParams params = make_cloud_params({.low = {.coverage = 1.0F}}, {});
    for (const float altitude : {1199.0F, 3001.0F}) { // outside the layer
        CHECK(cloud_extinction(params, {}, altitude) == 0.0F);
    }
    for (int i = 0; i < 30; ++i) {
        const float extinction =
            cloud_extinction(params, {static_cast<float>(i) * 977.0F, 0.0F, 40.0F}, 1500.0F);
        CHECK(extinction >= 0.0F);
        CHECK(extinction <= 0.05F);
    }
}

TEST_CASE("the noises repeat without a seam", "[lighting][clouds]") {
    constexpr float kStep = 1e-4F;
    for (int i = 0; i < 12; ++i) {
        const float a = (static_cast<float>(i) + 0.37F) / 12.0F;
        const float b = std::fmod((a * 7.0F) + 0.11F, 1.0F);
        for (const auto& [first, second] :
             {std::pair{glm::vec3(kStep, a, b), glm::vec3(1.0F - kStep, a, b)},
              std::pair{glm::vec3(a, kStep, b), glm::vec3(a, 1.0F - kStep, b)},
              std::pair{glm::vec3(a, b, kStep), glm::vec3(a, b, 1.0F - kStep)}}) {
            CHECK(glm::distance(cloud_shape_texel(first), cloud_shape_texel(second)) < 0.05F);
            CHECK(glm::distance(cloud_detail_texel(first), cloud_detail_texel(second)) < 0.05F);
        }
        const glm::vec2 coverage(0.5F);
        CHECK(glm::distance(cloud_map_texel({kStep, a}, coverage),
                            cloud_map_texel({1.0F - kStep, a}, coverage)) < 0.05F);
        CHECK(glm::distance(cloud_map_texel({a, kStep}, coverage),
                            cloud_map_texel({a, 1.0F - kStep}, coverage)) < 0.05F);
    }
}

TEST_CASE("a height above the round planet keeps its metres", "[lighting][clouds]") {
    const auto exact = [](const glm::dvec3& offset, double height) {
        return glm::length(glm::dvec3(offset.x, kPlanet + height + offset.y, offset.z)) - kPlanet;
    };
    for (const glm::vec3& offset :
         {glm::vec3(0.0F), glm::vec3(0.0F, 2500.0F, 0.0F), glm::vec3(30000.0F, 900.0F, -20000.0F),
          glm::vec3(-80000.0F, 0.0F, 0.0F), glm::vec3(5000.0F, -4000.0F, 100.0F)}) {
        CHECK(cloud_altitude(offset, 5000.0F, kPlanet) ==
              Approx(exact(offset, 5000.0)).margin(0.1));
    }
}

TEST_CASE("a ray crosses a layer from every side", "[lighting][clouds]") {
    constexpr float kLow = 1200.0F;
    constexpr float kHigh = 3000.0F;
    const auto span = [](float height, float rise) {
        return cloud_layer_span(height, rise, kLow, kHigh, kPlanet);
    };
    const auto altitude_at = [](float height, float rise, float t) {
        const float flat = std::sqrt(1.0F - (rise * rise));
        return cloud_altitude({flat * t, rise * t, 0.0F}, height, kPlanet);
    };

    SECTION("from below") {
        CHECK(span(0.0F, 1.0F).x == Approx(1200.0F).margin(1.0));
        CHECK(span(0.0F, 1.0F).y == Approx(3000.0F).margin(1.0));
        for (const float rise : {0.5F, 0.05F, 0.0F}) { // down to the horizon
            const glm::vec2 found = span(2.0F, rise);
            CHECK(altitude_at(2.0F, rise, found.x) == Approx(kLow).margin(2.0));
            CHECK(altitude_at(2.0F, rise, found.y) == Approx(kHigh).margin(2.0));
        }
    }
    SECTION("from above") {
        const glm::vec2 down = span(5000.0F, -0.5F);
        CHECK(altitude_at(5000.0F, -0.5F, down.x) == Approx(kHigh).margin(2.0));
        CHECK(altitude_at(5000.0F, -0.5F, down.y) == Approx(kLow).margin(2.0));
        const glm::vec2 up = span(5000.0F, 0.5F);
        CHECK_FALSE(up.y > up.x);
        // Past its horizon the ray does not meet the layer.
        const glm::vec2 over = span(5000.0F, -0.02F);
        CHECK_FALSE(over.y > over.x);
        // A little lower it goes through the top of the layer and out again.
        const glm::vec2 grazing = span(5000.0F, -0.03F);
        CHECK(grazing.y > grazing.x);
        CHECK(altitude_at(5000.0F, -0.03F, grazing.y) == Approx(kHigh).margin(20.0));
    }
    SECTION("from inside") {
        CHECK(span(2000.0F, 1.0F).x == 0.0F);
        CHECK(span(2000.0F, 1.0F).y == Approx(1000.0F).margin(1.0));
        CHECK(span(2000.0F, -1.0F).x == 0.0F);
        CHECK(span(2000.0F, -1.0F).y == Approx(800.0F).margin(1.0));
    }
}

TEST_CASE("the starts of the clouds' rays fill a step evenly", "[lighting][clouds]") {
    constexpr std::size_t kFrames = 32; // what a still image averages
    std::vector<float> starts;
    for (std::size_t i = 0; i < kFrames; ++i) {
        starts.push_back(cloud_ray_jitter(1000000 + i));
        CHECK(starts.back() >= 0.0F);
        CHECK(starts.back() < 1.0F);
    }
    std::ranges::sort(starts);
    float widest = starts.front() + 1.0F - starts.back();
    for (std::size_t i = 1; i < kFrames; ++i) {
        widest = std::max(widest, starts[i] - starts[i - 1]);
    }
    CHECK(widest < 3.0F / static_cast<float>(kFrames));
}

TEST_CASE("clouds are within reach between the base and the top of a layer that has some",
          "[lighting][clouds]") {
    CloudSettings settings; // 1200 m to 1200 + 0.65 * 1800 m; the high layer has no coverage
    CHECK_FALSE(clouds_within(settings, 1000.0F, 128.0F));
    CHECK(clouds_within(settings, 1100.0F, 128.0F));
    CHECK(clouds_within(settings, 1500.0F, 1.0F));
    CHECK(clouds_within(settings, 2450.0F, 128.0F));
    CHECK_FALSE(clouds_within(settings, 2600.0F, 128.0F));
    CHECK_FALSE(clouds_within(settings, 4600.0F, 128.0F));
    settings.high.coverage = 0.2F;
    CHECK(clouds_within(settings, 4600.0F, 128.0F));
    settings.density = 0.0F;
    CHECK_FALSE(clouds_within(settings, 1500.0F, 128.0F));
}

TEST_CASE("the shadow map of the clouds stays in place in the world", "[lighting][clouds]") {
    const CloudSettings settings;
    constexpr std::uint32_t kSize = 512;
    const glm::vec3 point(700.0F, 30.0F, -400.0F);
    for (const glm::vec3& light : {glm::vec3(0.4F, 0.8F, -0.3F), glm::vec3(1.0F, 0.02F, 0.0F),
                                   glm::vec3(0.0F, 1.0F, 0.0F)}) {
        const glm::vec3 toward_sun = glm::normalize(light);
        glm::vec2 first(0.0F);
        for (int step = 0; step < 20; ++step) {
            const glm::vec3 camera = glm::vec3(3.7F, 1.3F, -5.1F) * static_cast<float>(step);
            const CloudShadowParams params =
                make_cloud_shadow_params(settings, camera, toward_sun, kSize);
            const glm::vec2 texel = cloud_shadow_uv(params, point) * static_cast<float>(kSize);
            CHECK(texel.x > 0.0F);
            CHECK(texel.y < static_cast<float>(kSize));
            // The same part of a texel, whichever texel it is.
            const glm::vec2 part = texel - glm::floor(texel);
            if (step == 0) {
                first = part;
            }
            const glm::vec2 moved = glm::abs(part - first);
            CHECK(glm::min(moved.x, 1.0F - moved.x) < 0.01F);
            CHECK(glm::min(moved.y, 1.0F - moved.y) < 0.01F);
            // All points on the way to the sun share it.
            CHECK(glm::distance(cloud_shadow_uv(params, point + (toward_sun * 3000.0F)),
                                cloud_shadow_uv(params, point)) < 1e-4F);
        }
    }
    CHECK(make_cloud_shadow_params(settings, point, {1.0F, 0.0F, 0.0F}, kSize).inverse_extent ==
          0.0F);
}

TEST_CASE("the clouds shade what lies behind them, and part of what is among them",
          "[lighting][clouds]") {
    CloudSettings settings;
    settings.low.coverage = 0.25F;
    CloudShadowParams params =
        make_cloud_shadow_params(settings, glm::vec3(0.0F), {0.0F, 1.0F, 0.0F}, 512);
    // Clouds from 1.2 to 1.8 km up that hide 80% of the sun.
    const glm::vec3 texel = glm::vec3(1.0F, -1.5F, 0.3F) * 0.8F;
    CHECK(cloud_shadow_visibility(params, texel, glm::vec3(0.0F)) == 1.0F); // not readable yet
    params.flags = kCloudShadowReadable;
    const auto at = [&](float height) {
        return cloud_shadow_visibility(params, texel, {0.0F, height, 0.0F});
    };
    CHECK(at(0.0F) == Approx(0.2F));
    CHECK(at(1100.0F) == Approx(0.2F));
    CHECK(at(1500.0F) == Approx(0.6F));
    CHECK(at(1900.0F) == 1.0F);
    CHECK(cloud_shadow_visibility(params, glm::vec3(0.0F), glm::vec3(0.0F)) == 1.0F);
    // Beyond the map there is only the coverage to go by.
    CHECK(cloud_shadow_visibility(params, texel, {kCloudShadowExtent, 0.0F, 0.0F}) ==
          Approx(0.75F));
}

TEST_CASE("the light crosses a layer once, on its way down", "[lighting][clouds]") {
    const auto span = [](float height, float rise) {
        return cloud_rising_span(height, rise, 1200.0F, 3000.0F, kPlanet);
    };
    CHECK(span(0.0F, 1.0F).x == Approx(1200.0F).margin(1.0));
    CHECK(span(0.0F, 1.0F).y == Approx(3000.0F).margin(1.0));
    // From above, the layer lies behind.
    CHECK(span(5000.0F, 1.0F).x == Approx(-3800.0F).margin(1.0));
    CHECK(span(5000.0F, 1.0F).y == Approx(-2000.0F).margin(1.0));
    // A line that passes over the base, from its lowest point.
    CHECK(span(2000.0F, 0.0F).x == Approx(0.0F).margin(1.0));
    CHECK(span(2000.0F, 0.0F).y > 100000.0F);
    const glm::vec2 over = span(4000.0F, 0.0F);
    CHECK_FALSE(over.y > over.x);
}

TEST_CASE("The shadow record tells how far the clouds close the sky and what they let through",
          "[lighting][clouds]") {
    const glm::vec3 sun(0.0F, 1.0F, 0.0F);
    CloudSettings settings;
    settings.low = {.coverage = 0.0F, .kind = 0.5F, .base_height = 900.0F, .thickness = 900.0F};
    settings.high = {.coverage = 0.0F, .kind = 0.5F, .base_height = 4000.0F, .thickness = 900.0F};
    settings.density = 0.03F;
    const CloudShadowParams none = make_cloud_shadow_params(settings, {}, sun, 512);
    CHECK(none.cover == 0.0F);
    CHECK(none.open == 1.0F);

    settings.high.coverage = 0.3F;
    CHECK(make_cloud_shadow_params(settings, {}, sun, 512).cover == 0.0F);
    CHECK(make_cloud_shadow_params(settings, {}, sun, 512).ceiling == 4000.0F);

    settings.low.coverage = 1.0F;
    const CloudShadowParams closed = make_cloud_shadow_params(settings, {}, sun, 512);
    CHECK(closed.cover == 1.0F);
    CHECK(closed.ceiling == 900.0F);
    CHECK(closed.open > 0.0F);
    CHECK(closed.open < 0.05F);
    // A lower sun has more cloud to cross. Without a sun the sky is as closed.
    const glm::vec3 low = glm::normalize(glm::vec3(1.0F, 0.2F, 0.0F));
    CHECK(make_cloud_shadow_params(settings, {}, low, 512).open < closed.open);
    CHECK(make_cloud_shadow_params(settings, {}, -sun, 512).cover == 1.0F);
}
