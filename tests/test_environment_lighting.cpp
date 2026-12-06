#include <aurore/lighting/environment.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <limits>
#include <vector>

#include "counting_device.hpp"

using namespace aurore;
using namespace aurore::lighting;
using Catch::Approx;

namespace {

// A float RGB equirect filled by `radiance(direction)` at every texel centre.
std::vector<float> make_image(std::uint32_t width, std::uint32_t height,
                              const std::function<glm::vec3(const glm::vec3&)>& radiance) {
    std::vector<float> rgb(static_cast<std::size_t>(width) * height * 3);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const glm::vec3 d =
                equirect_direction((static_cast<float>(x) + 0.5F) / static_cast<float>(width),
                                   (static_cast<float>(y) + 0.5F) / static_cast<float>(height));
            const glm::vec3 value = radiance(d);
            const std::size_t i = (static_cast<std::size_t>(y) * width + x) * 3;
            rgb[i] = value.x;
            rgb[i + 1] = value.y;
            rgb[i + 2] = value.z;
        }
    }
    return rgb;
}

glm::vec3 unit(float x, float y, float z) {
    return glm::normalize(glm::vec3(x, y, z));
}

const std::vector<glm::vec3>& probe_directions() {
    static const std::vector<glm::vec3> directions = {
        {0, 1, 0},     {0, -1, 0},         {1, 0, 0},
        {-1, 0, 0},    {0, 0, 1},          {0, 0, -1},
        unit(1, 1, 0), unit(-1, 2, 1),     unit(0.3F, -1, 0.5F),
        unit(1, 1, 1), unit(-2, -1, 0.1F), unit(0.2F, 0.1F, -1)};
    return directions;
}

} // namespace

TEST_CASE("float to half conversion rounds to nearest even and is exact for every half",
          "[lighting][environment]") {
    CHECK(float_to_half_bits(0.0F) == 0x0000);
    CHECK(float_to_half_bits(1.0F) == 0x3C00);
    CHECK(float_to_half_bits(2.0F) == 0x4000);
    CHECK(float_to_half_bits(0.1F) == 0x2E66);
    CHECK(float_to_half_bits(1.0F / 3.0F) == 0x3555);
    CHECK(float_to_half_bits(std::ldexp(1.0F, -14)) == 0x0400); // the smallest normal
    CHECK(float_to_half_bits(std::ldexp(1.0F, -24)) == 0x0001); // the smallest denormal
    CHECK(float_to_half_bits(std::ldexp(1.0F, -25)) == 0x0000); // a tie rounds to even (0)
    CHECK(float_to_half_bits(std::ldexp(1.5F, -24)) == 0x0002); // a tie rounds to even (2)
    CHECK(float_to_half_bits(std::ldexp(1.0F, -26)) == 0x0000);
    CHECK(float_to_half_bits(1.0F + std::ldexp(1.0F, -11)) == 0x3C00);        // tie to even
    CHECK(float_to_half_bits(1.0F + 3.0F * std::ldexp(1.0F, -11)) == 0x3C02); // tie to even
    CHECK(float_to_half_bits(1.0F + 1.5F * std::ldexp(1.0F, -11)) == 0x3C01); // above the tie
    CHECK(float_to_half_bits(2047.5F) == 0x6800); // a carry into the exponent

    // Radiance above 1.0 survives: no reduction to 8 bits.
    CHECK(half_bits_to_float(float_to_half_bits(510.0F)) == 510.0F);
    CHECK(half_bits_to_float(float_to_half_bits(1000.25F)) == Approx(1000.0F));

    // Every finite non-negative half converts to float and back to the same bits.
    for (std::uint32_t bits = 0; bits <= 0x7BFF; ++bits) {
        const float value = half_bits_to_float(static_cast<std::uint16_t>(bits));
        REQUIRE(float_to_half_bits(value) == bits);
    }
}

TEST_CASE("the half conversion never produces infinity, NaN or a negative value",
          "[lighting][environment]") {
    constexpr std::uint16_t kMaxHalf = 0x7BFF;
    CHECK(float_to_half_bits(kEnvironmentHalfFloatMax) == kMaxHalf);
    CHECK(float_to_half_bits(65519.0F) == kMaxHalf);
    CHECK(float_to_half_bits(70000.0F) == kMaxHalf);
    CHECK(float_to_half_bits(1.0e30F) == kMaxHalf);
    CHECK(float_to_half_bits(std::numeric_limits<float>::infinity()) == kMaxHalf);
    CHECK(float_to_half_bits(-std::numeric_limits<float>::infinity()) == 0);
    CHECK(float_to_half_bits(std::numeric_limits<float>::quiet_NaN()) == 0);
    CHECK(float_to_half_bits(-3.0F) == 0);
    CHECK(float_to_half_bits(std::numeric_limits<float>::denorm_min()) == 0);
    CHECK(sanitize_radiance(-0.0F) == 0.0F);
    CHECK(sanitize_radiance(1.0e9F) == kEnvironmentHalfFloatMax);
}

TEST_CASE("pack_equirect_rgba16f writes half RGBA little-endian with alpha one",
          "[lighting][environment]") {
    const std::vector<float> rgb = {1.0F, 2.0F, 0.5F, 100000.0F, -1.0F, 0.0F};
    const std::vector<std::byte> bytes = pack_equirect_rgba16f(rgb, 2, 1);
    REQUIRE(bytes.size() == 16);
    const auto half_at = [&](std::size_t index) {
        return static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[index * 2]) |
                                          (static_cast<std::uint16_t>(bytes[index * 2 + 1]) << 8));
    };
    CHECK(half_at(0) == 0x3C00);
    CHECK(half_at(1) == 0x4000);
    CHECK(half_at(2) == 0x3800);
    CHECK(half_at(3) == 0x3C00); // alpha
    CHECK(half_at(4) == 0x7BFF); // the clamp
    CHECK(half_at(5) == 0x0000);
    CHECK(half_at(6) == 0x0000);
    CHECK(half_at(7) == 0x3C00);

    CHECK(pack_equirect_rgba16f(rgb, 3, 1).empty());
    CHECK(pack_equirect_rgba16f(rgb, 0, 1).empty());
}

TEST_CASE("the equirect mapping puts -z at the centre, +x to its right and +y at the top",
          "[lighting][environment]") {
    const auto close = [](const glm::vec3& a, const glm::vec3& b) {
        return glm::length(a - b) < 1e-5F;
    };
    CHECK(close(equirect_direction(0.5F, 0.5F), {0, 0, -1}));
    CHECK(close(equirect_direction(0.75F, 0.5F), {1, 0, 0}));
    CHECK(close(equirect_direction(0.25F, 0.5F), {-1, 0, 0}));
    CHECK(close(equirect_direction(0.0F, 0.5F), {0, 0, 1}));
    CHECK(close(equirect_direction(0.3F, 0.0F), {0, 1, 0}));
    CHECK(close(equirect_direction(0.3F, 1.0F), {0, -1, 0}));
    for (const glm::vec3& d : probe_directions()) {
        const glm::vec2 uv = equirect_uv(d);
        CHECK(uv.x >= 0.0F);
        CHECK(uv.x <= 1.0F);
        if (std::abs(d.y) < 0.999F) { // the poles have no unique u
            CHECK(close(equirect_direction(uv.x, uv.y), glm::normalize(d)));
        }
    }
}

TEST_CASE("the diffuse SH of a constant environment is that constant in every direction",
          "[lighting][environment]") {
    const glm::vec3 radiance(0.5F, 2.0F, 7.0F);
    const auto rgb = make_image(64, 32, [&](const glm::vec3&) { return radiance; });
    const DiffuseSh sh = project_diffuse_sh(rgb, 64, 32);
    for (const glm::vec3& d : probe_directions()) {
        const glm::vec3 e = evaluate_diffuse_sh(sh, d);
        CHECK(e.x == Approx(radiance.x).epsilon(2e-3));
        CHECK(e.y == Approx(radiance.y).epsilon(2e-3));
        CHECK(e.z == Approx(radiance.z).epsilon(2e-3));
    }
}

TEST_CASE("the diffuse SH of a hemisphere is the cosine-lobe irradiance (1 + cos) / 2",
          "[lighting][environment]") {
    // Radiance 1 above the horizon, 0 below: the exact irradiance / pi at angle alpha from up is
    // (1 + cos alpha) / 2, and the L2 projection reproduces it (bands above 1 vanish for this
    // lobe).
    const auto rgb = make_image(
        128, 64, [](const glm::vec3& d) { return d.y > 0.0F ? glm::vec3(1.0F) : glm::vec3(0.0F); });
    const DiffuseSh sh = project_diffuse_sh(rgb, 128, 64);
    for (const glm::vec3& direction : probe_directions()) {
        const glm::vec3 n = glm::normalize(direction);
        const float expected = 0.5F + 0.5F * n.y;
        const glm::vec3 e = evaluate_diffuse_sh(sh, n);
        CHECK(e.x == Approx(expected).margin(0.01));
        CHECK(e.y == Approx(expected).margin(0.01));
        CHECK(e.z == Approx(expected).margin(0.01));
    }
}

TEST_CASE("the diffuse SH of a directional sun is the band-limited cosine lobe around it",
          "[lighting][environment]") {
    // One bright texel: a delta of power P. The L2 irradiance / pi of a delta at angle theta is
    // P / pi * (1/4 + cos / 2 + 5/16 * (3 cos^2 - 1) / 2), the Legendre sum of the lobe weights.
    constexpr std::uint32_t kWidth = 128;
    constexpr std::uint32_t kHeight = 64;
    constexpr std::uint32_t kSunX = 90;
    constexpr std::uint32_t kSunY = 20;
    constexpr float kRadiance = 5000.0F;
    std::vector<float> rgb(static_cast<std::size_t>(kWidth) * kHeight * 3, 0.0F);
    const std::size_t sun = (static_cast<std::size_t>(kSunY) * kWidth + kSunX) * 3;
    rgb[sun] = kRadiance;
    rgb[sun + 1] = kRadiance * 0.5F;
    rgb[sun + 2] = kRadiance * 0.25F;
    const float v = (static_cast<float>(kSunY) + 0.5F) / kHeight;
    const glm::vec3 s = equirect_direction((static_cast<float>(kSunX) + 0.5F) / kWidth, v);
    const double texel_solid_angle = (2.0 * 3.14159265358979 / kWidth) *
                                     (3.14159265358979 / kHeight) *
                                     std::cos((0.5 - static_cast<double>(v)) * 3.14159265358979);
    const double power = kRadiance * texel_solid_angle;

    const DiffuseSh sh = project_diffuse_sh(rgb, kWidth, kHeight);
    for (const glm::vec3& direction : probe_directions()) {
        const glm::vec3 n = glm::normalize(direction);
        const double c = glm::dot(n, s);
        const double lobe = 0.25 + 0.5 * c + (5.0 / 16.0) * (3.0 * c * c - 1.0) / 2.0;
        const double expected = power / 3.14159265358979 * lobe;
        const glm::vec3 e = evaluate_diffuse_sh(sh, n);
        CHECK(e.x == Approx(expected).margin(1e-3 * power));
        CHECK(e.y == Approx(expected * 0.5).margin(1e-3 * power));
        CHECK(e.z == Approx(expected * 0.25).margin(1e-3 * power));
    }
}

TEST_CASE("the diffuse projection clamps its input and refuses a mismatched span",
          "[lighting][environment]") {
    // Values above the half range count as the half maximum; NaN and negative as zero.
    const std::vector<float> huge(64 * 32 * 3, 1.0e12F);
    const DiffuseSh capped = project_diffuse_sh(huge, 64, 32);
    CHECK(evaluate_diffuse_sh(capped, {0, 1, 0}).x ==
          Approx(kEnvironmentHalfFloatMax).epsilon(2e-3));
    const std::vector<float> bad(8 * 4 * 3, std::numeric_limits<float>::quiet_NaN());
    const DiffuseSh zero = project_diffuse_sh(bad, 8, 4);
    CHECK(evaluate_diffuse_sh(zero, {0, 1, 0}) == glm::vec3(0.0F));

    const std::vector<float> short_span(5, 1.0F);
    const DiffuseSh refused = project_diffuse_sh(short_span, 8, 4);
    for (const auto& coefficient : refused.coefficients) {
        CHECK(coefficient == std::array<float, 3>{0.0F, 0.0F, 0.0F});
    }
    CHECK(project_diffuse_sh({}, 0, 0).coefficients[0][0] == 0.0F);
}

TEST_CASE("make_environment_params copies the SH, sets the flag and the level count",
          "[lighting][environment]") {
    DiffuseSh sh;
    for (std::size_t i = 0; i < 9; ++i) {
        sh.coefficients[i] = {static_cast<float>(i), static_cast<float>(i) + 0.25F,
                              static_cast<float>(i) + 0.5F};
    }
    const EnvironmentParams params = make_environment_params(sh, 6);
    for (std::size_t i = 0; i < 9; ++i) {
        CHECK(params.diffuse_sh[i][0] == sh.coefficients[i][0]);
        CHECK(params.diffuse_sh[i][1] == sh.coefficients[i][1]);
        CHECK(params.diffuse_sh[i][2] == sh.coefficients[i][2]);
        CHECK(params.diffuse_sh[i][3] == 0.0F);
    }
    CHECK(params.mip_count == 6.0F);
    CHECK((params.flags & kEnvironmentFlagHasEnvironment) != 0);
    CHECK(params.intensity == 1.0F);
    CHECK(params.yaw_cos == 1.0F);
    CHECK(params.yaw_sin == 0.0F);
    CHECK(sizeof(EnvironmentParams) == rhi::kEnvironmentParamsSize);
}

TEST_CASE("EnvironmentMap destroys its cube once, on reset, replace, move and destruction",
          "[lighting][environment]") {
    test::CountingDevice device;
    const auto make_cube = [&]() {
        return device.create_sampled_image(
            {.width = 8, .height = 8, .array_layers = 6, .cube = true}, {});
    };
    {
        EnvironmentMap empty;
        CHECK_FALSE(empty.valid());
    }
    {
        EnvironmentMap map(device, make_cube(), EnvironmentParams{});
        CHECK(map.valid());
        CHECK(device.live_sampled_images() == 1);
        EnvironmentMap moved(std::move(map));
        CHECK(moved.valid());
        CHECK(device.live_sampled_images() == 1);
        // Move assignment destroys what the target held.
        EnvironmentMap target(device, make_cube(), EnvironmentParams{});
        CHECK(device.live_sampled_images() == 2);
        target = std::move(moved);
        CHECK(device.live_sampled_images() == 1);
        target.reset();
        CHECK(device.live_sampled_images() == 0);
        target.reset(); // a second reset is a no-op
    }
    {
        EnvironmentMap scoped(device, make_cube(), EnvironmentParams{});
        CHECK(device.live_sampled_images() == 1);
    }
    CHECK(device.live_sampled_images() == 0);
    CHECK(device.invalid_destroys() == 0);
    CHECK(device.sampled_images_created() == device.sampled_images_destroyed());
}

TEST_CASE("destroying an EnvironmentMap restores the bound environment's placeholder",
          "[lighting][environment]") {
    test::CountingDevice device;
    const rhi::ImageHandle brdf = device.create_sampled_image({.width = 4, .height = 4}, {});
    {
        EnvironmentMap map(device,
                           device.create_sampled_image(
                               {.width = 8, .height = 8, .array_layers = 6, .cube = true}, {}),
                           EnvironmentParams{});
        device.bind_environment(map.specular_cube(), brdf);
        CHECK(device.bound_environment_cube() == map.specular_cube());
    }
    CHECK_FALSE(device.bound_environment_cube().valid());
    CHECK(device.bound_environment_brdf_lookup() == brdf);
    device.destroy_image(brdf);
    CHECK(device.invalid_destroys() == 0);
}

namespace {

// One cube level of `face_size` filled from `radiance(direction)`, in the layout of
// project_cube_diffuse_sh.
std::vector<float> cube_from(std::uint32_t face_size,
                             const std::function<glm::vec3(const glm::vec3&)>& radiance) {
    std::vector<float> rgb(static_cast<std::size_t>(6) * face_size * face_size * 3);
    std::size_t index = 0;
    for (std::uint32_t face = 0; face < 6; ++face) {
        for (std::uint32_t y = 0; y < face_size; ++y) {
            for (std::uint32_t x = 0; x < face_size; ++x) {
                const float size = static_cast<float>(face_size);
                const glm::vec3 value =
                    radiance(cube_face_direction(face, (static_cast<float>(x) + 0.5F) / size,
                                                 (static_cast<float>(y) + 0.5F) / size));
                rgb[index++] = value.x;
                rgb[index++] = value.y;
                rgb[index++] = value.z;
            }
        }
    }
    return rgb;
}

} // namespace

TEST_CASE("cube faces follow the Vulkan order and texel solid angles cover the sphere",
          "[lighting][environment]") {
    // Face centres: +X, -X, +Y, -Y, +Z, -Z.
    const glm::vec3 centres[6] = {{1, 0, 0},  {-1, 0, 0}, {0, 1, 0},
                                  {0, -1, 0}, {0, 0, 1},  {0, 0, -1}};
    for (std::uint32_t face = 0; face < 6; ++face) {
        const glm::vec3 d = cube_face_direction(face, 0.5F, 0.5F);
        CHECK(glm::length(d - centres[face]) < 1e-6F);
    }
    // t grows downwards: the top row of +Z looks up.
    CHECK(cube_face_direction(4, 0.5F, 0.0F).y > 0.0F);
    for (const std::uint32_t size : {1U, 4U, 32U}) {
        double total = 0.0;
        for (std::uint32_t y = 0; y < size; ++y) {
            for (std::uint32_t x = 0; x < size; ++x) {
                total += cube_texel_solid_angle(x, y, size);
            }
        }
        CHECK(6.0 * total == Approx(4.0 * 3.14159265358979323846).epsilon(1e-9));
    }
    // A centre texel subtends more than a corner one.
    CHECK(cube_texel_solid_angle(15, 15, 32) > cube_texel_solid_angle(0, 0, 32));
    CHECK(cube_texel_solid_angle(0, 0, 0) == 0.0);
}

TEST_CASE("the cube projection matches the equirect projection of the same environment",
          "[lighting][environment]") {
    // A constant environment evaluates to its radiance everywhere.
    const DiffuseSh constant = project_cube_diffuse_sh(
        cube_from(16, [](const glm::vec3&) { return glm::vec3(2.0F, 1.0F, 0.5F); }), 16);
    for (const glm::vec3 n : {glm::vec3(0, 1, 0), glm::vec3(1, 0, 0), glm::vec3(0, 0, -1)}) {
        const glm::vec3 e = evaluate_diffuse_sh(constant, n);
        CHECK(e.x == Approx(2.0F).epsilon(1e-4));
        CHECK(e.y == Approx(1.0F).epsilon(1e-4));
        CHECK(e.z == Approx(0.5F).epsilon(1e-4));
    }
    // A sky-like, direction-dependent environment: both projections agree.
    const auto sky = [](const glm::vec3& d) {
        const float up = std::max(d.y, 0.0F);
        return glm::vec3(0.2F + up, 0.4F + 2.0F * up * up, 1.0F + d.x * 0.5F);
    };
    const DiffuseSh from_cube = project_cube_diffuse_sh(cube_from(32, sky), 32);
    constexpr std::uint32_t kWidth = 256;
    constexpr std::uint32_t kHeight = 128;
    std::vector<float> equirect(static_cast<std::size_t>(kWidth) * kHeight * 3);
    for (std::uint32_t y = 0; y < kHeight; ++y) {
        for (std::uint32_t x = 0; x < kWidth; ++x) {
            const glm::vec3 value = sky(equirect_direction(
                (static_cast<float>(x) + 0.5F) / kWidth, (static_cast<float>(y) + 0.5F) / kHeight));
            const std::size_t i = (static_cast<std::size_t>(y) * kWidth + x) * 3;
            equirect[i] = value.x;
            equirect[i + 1] = value.y;
            equirect[i + 2] = value.z;
        }
    }
    const DiffuseSh from_equirect = project_diffuse_sh(equirect, kWidth, kHeight);
    for (std::size_t i = 0; i < 9; ++i) {
        for (std::size_t c = 0; c < 3; ++c) {
            CHECK(from_cube.coefficients[i][c] ==
                  Approx(from_equirect.coefficients[i][c]).margin(5e-3));
        }
    }
    // A wrong-sized span or a zero face projects to zero.
    CHECK(project_cube_diffuse_sh(std::vector<float>(5, 1.0F), 16).coefficients[0][0] == 0.0F);
    CHECK(project_cube_diffuse_sh({}, 0).coefficients[0][0] == 0.0F);
}