#pragma once

// Image-based environment lighting data (ADR-0023 sections 3, 4 and 8, 0024:T003): the CPU side of
// the environment build and the RAII owner of the built specular cube. Plain spans and values only
// (this module does not depend on assets): the caller hands over the decoded float RGB image.
//
// World frame of an environment (shared with environment_common.slang): y up, the centre of the
// equirect image looks down -z, +x is to the right of that centre, the first scanline is up.

#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/device.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <span>
#include <vector>

namespace aurore::lighting {

// The largest finite half float. Radiance is capped to [0, this] before it reaches the GPU or the
// diffuse projection, so no value becomes infinity (the same cap as
// assets::clamp_radiance_to_half_range, which this module cannot call).
inline constexpr float kEnvironmentHalfFloatMax = 65504.0F;

// The processed environment's fixed sizes (ADR-0023 section 3): level i of the specular cube holds
// the GGX-prefiltered radiance for perceptual roughness i / (kEnvironmentSpecularMipCount - 1).
inline constexpr std::uint32_t kEnvironmentSpecularFaceSize = 256;
inline constexpr std::uint32_t kEnvironmentSpecularMipCount = 6;
inline constexpr std::uint32_t kEnvironmentBrdfLookupSize = 128;

inline constexpr std::uint32_t kEnvironmentFlagHasEnvironment = 1;

// NaN and negative values become 0, values above kEnvironmentHalfFloatMax are capped to it.
[[nodiscard]] float sanitize_radiance(float value) noexcept;

// IEEE half-float bits of sanitize_radiance(value), rounded to nearest even (denormal halves
// included); never NaN or infinity.
[[nodiscard]] std::uint16_t float_to_half_bits(float value) noexcept;
[[nodiscard]] float half_bits_to_float(std::uint16_t bits) noexcept;

// float RGB (width * height * 3 values, row-major, first scanline first) to R16G16B16A16_SFLOAT
// bytes (alpha 1), the layout rhi::create_sampled_image takes for a single-level 2D image. An
// `rgb` span of another length returns an empty vector.
[[nodiscard]] std::vector<std::byte>
pack_equirect_rgba16f(std::span<const float> rgb, std::uint32_t width, std::uint32_t height);

// u, v in [0,1] (v downwards) to the unit direction of the equirect texel point, and back.
[[nodiscard]] glm::vec3 equirect_direction(float u, float v) noexcept;
[[nodiscard]] glm::vec2 equirect_uv(const glm::vec3& direction) noexcept;

// Nine RGB coefficients of the cosine-convolved L2 spherical harmonics with the basis constants
// and the lobe weights folded in: irradiance(n) / pi is the polynomial
//   c0 + c1 y + c2 z + c3 x + c4 xy + c5 yz + c6 (3z^2 - 1) + c7 xz + c8 (x^2 - y^2)
// (what evaluate_environment_diffuse_sh of environment_params.slang computes), so a constant
// environment of radiance L evaluates to L everywhere and a Lambert surface of albedo A reflects
// A * evaluate_diffuse_sh.
struct DiffuseSh {
    std::array<std::array<float, 3>, 9> coefficients{};
};

// Projects a float RGB equirect image (sanitized per value, weighted by texel solid angle) on the
// nine coefficients. An `rgb` span that is not width * height * 3 values, or a zero size, returns
// all zeros.
[[nodiscard]] DiffuseSh project_diffuse_sh(std::span<const float> rgb, std::uint32_t width,
                                           std::uint32_t height);
[[nodiscard]] glm::vec3 evaluate_diffuse_sh(const DiffuseSh& sh,
                                            const glm::vec3& direction) noexcept;

// The unit direction of the point (s, t) in [0,1]^2 (t downwards) of cube face `face`, in the
// Vulkan face order +X, -X, +Y, -Y, +Z, -Z and its sc/tc table (cube_face_direction of
// environment_common.slang). A face above 5 is -Z.
[[nodiscard]] glm::vec3 cube_face_direction(std::uint32_t face, float s, float t) noexcept;

// The exact solid angle of texel (x, y) of a cube face of `face_size` texels (the same on every
// face); the six faces' texels sum to 4 pi. Zero for a zero face size.
[[nodiscard]] double cube_texel_solid_angle(std::uint32_t x, std::uint32_t y,
                                            std::uint32_t face_size) noexcept;

// Projects the six faces of one cube level (`rgb`: 6 * face_size^2 * 3 floats, face-major in the
// order above, then row-major from the top row) on the nine coefficients of DiffuseSh, each texel
// read at its centre, sanitized and weighted by its exact solid angle: the CPU oracle of the GPU
// projection (environment_diffuse_projection.comp.slang, 0035:T002b). An `rgb` span of another
// length, or a zero face size, returns all zeros.
[[nodiscard]] DiffuseSh project_cube_diffuse_sh(std::span<const float> rgb,
                                                std::uint32_t face_size);

// The environment parameter record (set 0, binding 9, rhi::kEnvironmentParamsSize bytes). Must
// match EnvironmentParams of shaders/environment_params.slang (tests/test_shader_ports.cpp).
struct EnvironmentParams {
    float diffuse_sh[9][4] = {};
    float intensity = 1.0F;
    float yaw_cos = 1.0F;
    float yaw_sin = 0.0F;
    float mip_count = 0.0F;
    std::uint32_t flags = 0;
    // The scene's exposure relative to the default (ADR-0033 section 5, 0035:T001b): EV100 minus
    // core::kDefaultEv100. The lit and background shaders multiply radiance by
    // core::exposure_from_ev100(core::kDefaultEv100 + ev100_offset) before the tone map, so a
    // zeroed record (a renderer that never uploads one) is the default exposure. Written by the
    // scene renderer whether or not the frame has an environment.
    float ev100_offset = 0.0F;
    std::uint32_t _pad[2] = {0, 0};
};

static_assert(sizeof(EnvironmentParams) == rhi::kEnvironmentParamsSize);
static_assert(offsetof(EnvironmentParams, diffuse_sh) == 0);
static_assert(offsetof(EnvironmentParams, intensity) == 144);
static_assert(offsetof(EnvironmentParams, yaw_cos) == 148);
static_assert(offsetof(EnvironmentParams, yaw_sin) == 152);
static_assert(offsetof(EnvironmentParams, mip_count) == 156);
static_assert(offsetof(EnvironmentParams, flags) == 160);
static_assert(offsetof(EnvironmentParams, ev100_offset) == 164);
static_assert(offsetof(EnvironmentParams, _pad) == 168);

// has_environment set, the SH copied in (alpha 0), intensity 1, yaw 0, `mip_count` levels.
[[nodiscard]] EnvironmentParams make_environment_params(const DiffuseSh& sh,
                                                        std::uint32_t mip_count) noexcept;

// Owns the prefiltered specular cube image of one built environment (RAII): the cube is destroyed
// through Device::destroy_image (deferred while frames are in flight, and a bound cube returns its
// placeholder) when the map is reset, replaced or destroyed. Move-only; the device must outlive it.
class EnvironmentMap {
public:
    EnvironmentMap() = default;
    // Takes ownership of `specular_cube`, a cube image created by Device::create_sampled_image.
    EnvironmentMap(rhi::Device& device, rhi::ImageHandle specular_cube,
                   const EnvironmentParams& params) noexcept;
    ~EnvironmentMap();

    EnvironmentMap(const EnvironmentMap&) = delete;
    EnvironmentMap& operator=(const EnvironmentMap&) = delete;
    EnvironmentMap(EnvironmentMap&& other) noexcept;
    EnvironmentMap& operator=(EnvironmentMap&& other) noexcept;

    [[nodiscard]] bool valid() const noexcept {
        return cube_.valid();
    }
    [[nodiscard]] rhi::ImageHandle specular_cube() const noexcept {
        return cube_;
    }
    // The parameters bound with this map; intensity and yaw are the caller's to set.
    [[nodiscard]] const EnvironmentParams& params() const noexcept {
        return params_;
    }
    [[nodiscard]] EnvironmentParams& params() noexcept {
        return params_;
    }

    // Destroys the cube now (deferred by the device); the map becomes empty.
    void reset() noexcept;

private:
    rhi::Device* device_ = nullptr;
    rhi::ImageHandle cube_{};
    EnvironmentParams params_{};
};

} // namespace aurore::lighting
