#include <aurore/lighting/environment.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <glm/geometric.hpp>
#include <limits>
#include <numbers>
#include <utility>

namespace aurore::lighting {

namespace {

constexpr double kPi = std::numbers::pi;

} // namespace

float sanitize_radiance(float value) noexcept {
    if (!(value > 0.0F)) { // negative, zero and NaN
        return 0.0F;
    }
    return std::min(value, kEnvironmentHalfFloatMax);
}

std::uint16_t float_to_half_bits(float value) noexcept {
    const std::uint32_t bits = std::bit_cast<std::uint32_t>(sanitize_radiance(value));
    const std::uint32_t exponent = (bits >> 23) & 0xFFU;
    const std::uint32_t mantissa = bits & 0x7FFFFFU;
    if (exponent == 0) {
        return 0; // zero and float denormals are far below the smallest half denormal
    }
    const int unbiased = static_cast<int>(exponent) - 127; // at most 15 after the cap
    if (unbiased >= -14) {
        std::uint32_t half_mantissa = mantissa >> 13;
        const std::uint32_t rest = mantissa & 0x1FFFU;
        if (rest > 0x1000U || (rest == 0x1000U && (half_mantissa & 1U) != 0)) {
            ++half_mantissa; // a carry out of the mantissa increments the exponent, as intended
        }
        return static_cast<std::uint16_t>(((static_cast<std::uint32_t>(unbiased + 15)) << 10) +
                                          half_mantissa);
    }
    if (unbiased >= -25) { // a half denormal: a multiple of 2^-24
        const std::uint32_t shift = static_cast<std::uint32_t>(13 + (-14 - unbiased));
        const std::uint32_t full = mantissa | 0x800000U;
        std::uint32_t half_mantissa = full >> shift;
        const std::uint32_t rest = full & ((1U << shift) - 1U);
        const std::uint32_t halfway = 1U << (shift - 1U);
        if (rest > halfway || (rest == halfway && (half_mantissa & 1U) != 0)) {
            ++half_mantissa;
        }
        return static_cast<std::uint16_t>(half_mantissa);
    }
    return 0;
}

float half_bits_to_float(std::uint16_t bits) noexcept {
    const std::uint32_t exponent = (bits >> 10) & 0x1FU;
    const std::uint32_t mantissa = bits & 0x3FFU;
    const float sign = (bits & 0x8000U) != 0 ? -1.0F : 1.0F;
    if (exponent == 0) {
        return sign * std::ldexp(static_cast<float>(mantissa), -24);
    }
    if (exponent == 31) {
        return mantissa == 0 ? sign * std::numeric_limits<float>::infinity()
                             : std::numeric_limits<float>::quiet_NaN();
    }
    return sign *
           std::ldexp(static_cast<float>(mantissa | 0x400U), static_cast<int>(exponent) - 25);
}

std::vector<std::byte> pack_equirect_rgba16f(std::span<const float> rgb, std::uint32_t width,
                                             std::uint32_t height) {
    const std::size_t texels = static_cast<std::size_t>(width) * height;
    if (texels == 0 || rgb.size() != texels * 3) {
        return {};
    }
    std::vector<std::byte> bytes(texels * 8);
    const std::uint16_t one = float_to_half_bits(1.0F);
    for (std::size_t i = 0; i < texels; ++i) {
        const std::uint16_t texel[4] = {float_to_half_bits(rgb[i * 3 + 0]),
                                        float_to_half_bits(rgb[i * 3 + 1]),
                                        float_to_half_bits(rgb[i * 3 + 2]), one};
        for (std::size_t c = 0; c < 4; ++c) {
            bytes[i * 8 + c * 2 + 0] = static_cast<std::byte>(texel[c] & 0xFFU);
            bytes[i * 8 + c * 2 + 1] = static_cast<std::byte>(texel[c] >> 8);
        }
    }
    return bytes;
}

glm::vec3 equirect_direction(float u, float v) noexcept {
    const double phi = (static_cast<double>(u) - 0.5) * 2.0 * kPi;
    const double lat = (0.5 - static_cast<double>(v)) * kPi;
    const double cos_lat = std::cos(lat);
    return {static_cast<float>(cos_lat * std::sin(phi)), static_cast<float>(std::sin(lat)),
            static_cast<float>(-cos_lat * std::cos(phi))};
}

glm::vec2 equirect_uv(const glm::vec3& direction) noexcept {
    const double u =
        0.5 + std::atan2(static_cast<double>(direction.x), -static_cast<double>(direction.z)) /
                  (2.0 * kPi);
    const double v = 0.5 - std::asin(std::clamp(static_cast<double>(direction.y), -1.0, 1.0)) / kPi;
    return {static_cast<float>(u), static_cast<float>(v)};
}

namespace {

// Real SH basis constants Y_lm (without the polynomial) and the cosine-lobe weights A_l / pi.
constexpr double kShConstant[9] = {0.282094791773878, 0.488602511902920, 0.488602511902920,
                                   0.488602511902920, 1.092548430592079, 1.092548430592079,
                                   0.315391565252520, 1.092548430592079, 0.546274215296040};
constexpr double kLobeWeight[9] = {1.0,  2.0 / 3.0, 2.0 / 3.0, 2.0 / 3.0, 0.25,
                                   0.25, 0.25,      0.25,      0.25};

void sh_basis(double x, double y, double z, double (&basis)[9]) noexcept {
    basis[0] = 1.0;
    basis[1] = y;
    basis[2] = z;
    basis[3] = x;
    basis[4] = x * y;
    basis[5] = y * z;
    basis[6] = 3.0 * z * z - 1.0;
    basis[7] = x * z;
    basis[8] = x * x - y * y;
}

} // namespace

DiffuseSh project_diffuse_sh(std::span<const float> rgb, std::uint32_t width,
                             std::uint32_t height) {
    DiffuseSh result{};
    const std::size_t texels = static_cast<std::size_t>(width) * height;
    if (texels == 0 || rgb.size() != texels * 3) {
        return result;
    }
    double accumulated[9][3] = {};
    const double texel_area = (2.0 * kPi / width) * (kPi / height);
    for (std::uint32_t y = 0; y < height; ++y) {
        const float v = (static_cast<float>(y) + 0.5F) / static_cast<float>(height);
        const double cos_lat = std::cos((0.5 - static_cast<double>(v)) * kPi);
        const double solid_angle = texel_area * cos_lat;
        for (std::uint32_t x = 0; x < width; ++x) {
            const float u = (static_cast<float>(x) + 0.5F) / static_cast<float>(width);
            const glm::vec3 d = equirect_direction(u, v);
            double basis[9];
            sh_basis(d.x, d.y, d.z, basis);
            const std::size_t index = (static_cast<std::size_t>(y) * width + x) * 3;
            for (int channel = 0; channel < 3; ++channel) {
                const double radiance =
                    static_cast<double>(sanitize_radiance(rgb[index + channel])) * solid_angle;
                for (int i = 0; i < 9; ++i) {
                    accumulated[i][channel] += radiance * basis[i];
                }
            }
        }
    }
    // The projection integrates radiance * Y_lm = radiance * K * polynomial; the coefficient the
    // shader needs is weight * K * (that integral) multiplied by K once more because the
    // evaluation is the bare polynomial: c = weight * K^2 * integral(radiance * polynomial).
    for (int i = 0; i < 9; ++i) {
        for (int channel = 0; channel < 3; ++channel) {
            result.coefficients[static_cast<std::size_t>(i)][static_cast<std::size_t>(channel)] =
                static_cast<float>(kLobeWeight[i] * kShConstant[i] * kShConstant[i] *
                                   accumulated[i][channel]);
        }
    }
    return result;
}

glm::vec3 cube_face_direction(std::uint32_t face, float s, float t) noexcept {
    const float sc = 2.0F * s - 1.0F;
    const float tc = 2.0F * t - 1.0F;
    glm::vec3 d;
    switch (face) {
    case 0:
        d = {1.0F, -tc, -sc};
        break;
    case 1:
        d = {-1.0F, -tc, sc};
        break;
    case 2:
        d = {sc, 1.0F, tc};
        break;
    case 3:
        d = {sc, -1.0F, -tc};
        break;
    case 4:
        d = {sc, -tc, 1.0F};
        break;
    default:
        d = {-sc, -tc, -1.0F};
        break;
    }
    return glm::normalize(d);
}

double cube_texel_solid_angle(std::uint32_t x, std::uint32_t y, std::uint32_t face_size) noexcept {
    if (face_size == 0) {
        return 0.0;
    }
    const auto area = [](double u, double v) {
        return std::atan2(u * v, std::sqrt(u * u + v * v + 1.0));
    };
    const double size = static_cast<double>(face_size);
    const double half_texel = 1.0 / size;
    const double sc = 2.0 * (static_cast<double>(x) + 0.5) / size - 1.0;
    const double tc = 2.0 * (static_cast<double>(y) + 0.5) / size - 1.0;
    return area(sc - half_texel, tc - half_texel) - area(sc - half_texel, tc + half_texel) -
           area(sc + half_texel, tc - half_texel) + area(sc + half_texel, tc + half_texel);
}

DiffuseSh project_cube_diffuse_sh(std::span<const float> rgb, std::uint32_t face_size) {
    DiffuseSh result{};
    const std::size_t face_texels = static_cast<std::size_t>(face_size) * face_size;
    if (face_texels == 0 || rgb.size() != rhi::kCubeFaceCount * face_texels * 3) {
        return result;
    }
    double accumulated[9][3] = {};
    for (std::uint32_t face = 0; face < rhi::kCubeFaceCount; ++face) {
        for (std::uint32_t y = 0; y < face_size; ++y) {
            for (std::uint32_t x = 0; x < face_size; ++x) {
                const float size = static_cast<float>(face_size);
                const glm::vec3 d = cube_face_direction(face, (static_cast<float>(x) + 0.5F) / size,
                                                        (static_cast<float>(y) + 0.5F) / size);
                const double solid_angle = cube_texel_solid_angle(x, y, face_size);
                double basis[9];
                sh_basis(d.x, d.y, d.z, basis);
                const std::size_t index =
                    ((static_cast<std::size_t>(face) * face_size + y) * face_size + x) * 3;
                for (int channel = 0; channel < 3; ++channel) {
                    const double radiance =
                        static_cast<double>(sanitize_radiance(rgb[index + channel])) * solid_angle;
                    for (int i = 0; i < 9; ++i) {
                        accumulated[i][channel] += radiance * basis[i];
                    }
                }
            }
        }
    }
    for (int i = 0; i < 9; ++i) {
        for (int channel = 0; channel < 3; ++channel) {
            result.coefficients[static_cast<std::size_t>(i)][static_cast<std::size_t>(channel)] =
                static_cast<float>(kLobeWeight[i] * kShConstant[i] * kShConstant[i] *
                                   accumulated[i][channel]);
        }
    }
    return result;
}

glm::vec3 evaluate_diffuse_sh(const DiffuseSh& sh, const glm::vec3& direction) noexcept {
    double basis[9];
    sh_basis(direction.x, direction.y, direction.z, basis);
    double sum[3] = {};
    for (std::size_t i = 0; i < 9; ++i) {
        for (std::size_t channel = 0; channel < 3; ++channel) {
            sum[channel] += static_cast<double>(sh.coefficients[i][channel]) * basis[i];
        }
    }
    return {static_cast<float>(sum[0]), static_cast<float>(sum[1]), static_cast<float>(sum[2])};
}

EnvironmentParams make_environment_params(const DiffuseSh& sh, std::uint32_t mip_count) noexcept {
    EnvironmentParams params{};
    for (std::size_t i = 0; i < 9; ++i) {
        for (std::size_t channel = 0; channel < 3; ++channel) {
            params.diffuse_sh[i][channel] = sh.coefficients[i][channel];
        }
        params.diffuse_sh[i][3] = 0.0F;
    }
    params.mip_count = static_cast<float>(mip_count);
    params.flags = kEnvironmentFlagHasEnvironment;
    return params;
}

EnvironmentMap::EnvironmentMap(rhi::Device& device, rhi::ImageHandle specular_cube,
                               const EnvironmentParams& params) noexcept
    : device_(&device), cube_(specular_cube), params_(params) {}

EnvironmentMap::~EnvironmentMap() {
    reset();
}

EnvironmentMap::EnvironmentMap(EnvironmentMap&& other) noexcept
    : device_(std::exchange(other.device_, nullptr)), cube_(std::exchange(other.cube_, {})),
      params_(other.params_) {}

EnvironmentMap& EnvironmentMap::operator=(EnvironmentMap&& other) noexcept {
    if (this != &other) {
        reset();
        device_ = std::exchange(other.device_, nullptr);
        cube_ = std::exchange(other.cube_, {});
        params_ = other.params_;
    }
    return *this;
}

void EnvironmentMap::reset() noexcept {
    if (device_ != nullptr && cube_.valid()) {
        device_->destroy_image(cube_);
    }
    device_ = nullptr;
    cube_ = {};
}

} // namespace aurore::lighting
