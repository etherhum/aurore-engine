#include <aurore/core/math.hpp>
#include <aurore/lighting/atmosphere.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/common.hpp>
#include <glm/exponential.hpp>
#include <glm/geometric.hpp>
#include <numbers>

namespace aurore::lighting {

namespace {

// Earth defaults of ADR-0033 section 1 (Hillaire 2020's reference source), converted to km.
constexpr float kEarthBottomRadius = 6360.0F;
constexpr float kEarthTopRadius = 6460.0F;
constexpr float kRayleighScaleHeight = 8.0F;
constexpr float kMieScaleHeight = 1.2F;
constexpr glm::vec3 kRayleighScattering{5.802e-3F, 13.558e-3F, 33.1e-3F};
constexpr float kMieScattering = 3.996e-3F;
constexpr float kMieExtinction = 4.440e-3F;
constexpr float kMiePhaseG = 0.8F;
constexpr glm::vec3 kOzoneAbsorption{0.650e-3F, 1.881e-3F, 0.085e-3F};
constexpr float kOzoneCenter = 25.0F;
constexpr float kOzoneHalfWidth = 15.0F;
constexpr float kSunAngularRadius = 0.004675F;

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kIsotropicPhase = 1.0F / (4.0F * kPi);
// Below this an extinction channel is treated as zero (the segment integral becomes S * dt).
constexpr float kMinExtinction = 1e-9F;

[[nodiscard]] glm::vec3 load(const float (&v)[3]) noexcept {
    return {v[0], v[1], v[2]};
}

void store(float (&out)[3], const glm::vec3& v) noexcept {
    out[0] = v.x;
    out[1] = v.y;
    out[2] = v.z;
}

// The integral over a segment of length dt of S * exp(-extinction * s) ds, per channel (Hillaire's
// energy-conserving step). The GPU computes S * (1 - T) / extinction; the reference uses expm1 for
// 1 - T, which keeps optically thin segments exact in float.
[[nodiscard]] glm::vec3 segment_integral(const glm::vec3& source, const glm::vec3& extinction,
                                         float dt) noexcept {
    glm::vec3 result{};
    for (int c = 0; c < 3; ++c) {
        result[c] = extinction[c] > kMinExtinction
                        ? source[c] * -std::expm1(-extinction[c] * dt) / extinction[c]
                        : source[c] * dt;
    }
    return result;
}

[[nodiscard]] glm::vec3 exp_neg(const glm::vec3& v) noexcept {
    return {std::exp(-v.x), std::exp(-v.y), std::exp(-v.z)};
}

// The ray's end: the ground when it meets it, else the top of the atmosphere (negative distance
// when the ray misses the atmosphere altogether).
struct RayExtent {
    float distance = -1.0F;
    bool ground = false;
};

[[nodiscard]] RayExtent ray_extent(const AtmosphereParams& params, const glm::vec3& origin,
                                   const glm::vec3& direction) noexcept {
    const float ground = ray_sphere_nearest(origin, direction, params.bottom_radius);
    if (ground >= 0.0F) {
        return {ground, true};
    }
    return {ray_sphere_nearest(origin, direction, params.top_radius), false};
}

// sqrt(1 - (bottom / r)^2): minus the zenith cosine of the geometric horizon seen from radius r.
[[nodiscard]] float planet_horizon_sine(const AtmosphereParams& params, float r) noexcept {
    const float ratio = r > 0.0F ? params.bottom_radius / r : 1.0F;
    return std::sqrt(std::max(0.0F, 1.0F - ratio * ratio));
}

} // namespace

const char* atmosphere_settings_error(const AtmosphereSettings& settings) noexcept {
    if (!core::is_finite(settings.aerosol_density) || settings.aerosol_density < 0.0F) {
        return "the aerosol density must be a finite number not below 0";
    }
    for (int c = 0; c < 3; ++c) {
        const float albedo = settings.ground_albedo[c];
        if (!core::is_finite(albedo) || albedo < 0.0F || albedo > 1.0F) {
            return "every ground albedo channel must be a finite number in [0, 1]";
        }
    }
    return nullptr;
}

AtmosphereParams make_atmosphere_params(const AtmosphereSettings& settings) noexcept {
    const float aerosol =
        core::is_finite(settings.aerosol_density) ? std::max(settings.aerosol_density, 0.0F) : 1.0F;
    glm::vec3 albedo{};
    for (int c = 0; c < 3; ++c) {
        const float value = settings.ground_albedo[c];
        albedo[c] = core::is_finite(value) ? std::clamp(value, 0.0F, 1.0F) : 0.0F;
    }

    AtmosphereParams params{};
    params.bottom_radius = kEarthBottomRadius;
    params.top_radius = kEarthTopRadius;
    params.rayleigh_exp_scale = -1.0F / kRayleighScaleHeight;
    params.mie_exp_scale = -1.0F / kMieScaleHeight;
    store(params.rayleigh_scattering, kRayleighScattering);
    params.mie_phase_g = kMiePhaseG;
    store(params.mie_scattering, glm::vec3(kMieScattering * aerosol));
    params.ozone_center = kOzoneCenter;
    store(params.mie_extinction, glm::vec3(kMieExtinction * aerosol));
    params.ozone_half_width = kOzoneHalfWidth;
    store(params.ozone_absorption, kOzoneAbsorption);
    params.sun_angular_radius = kSunAngularRadius;
    store(params.ground_albedo, albedo);
    params.flags = kAtmosphereFlagHasAtmosphere;
    return params;
}

bool same_atmosphere_medium(const AtmosphereParams& a, const AtmosphereParams& b) noexcept {
    // Everything before `flags` (bitwise, so -0 and 0 differ and a NaN never matches: a rebuild,
    // never a stale lookup) and the medium's flag; the per-frame flags are not the medium.
    constexpr std::size_t kMediumBytes = offsetof(AtmosphereParams, flags);
    return std::memcmp(&a, &b, kMediumBytes) == 0 &&
           (a.flags & kAtmosphereFlagHasAtmosphere) == (b.flags & kAtmosphereFlagHasAtmosphere);
}

AtmosphereMedium sample_atmosphere_medium(const AtmosphereParams& params, float altitude) noexcept {
    const float h = std::max(altitude, 0.0F);
    const float rayleigh_density = std::exp(h * params.rayleigh_exp_scale);
    const float mie_density = std::exp(h * params.mie_exp_scale);
    const float ozone_density =
        params.ozone_half_width > 0.0F
            ? std::max(0.0F, 1.0F - std::abs(h - params.ozone_center) / params.ozone_half_width)
            : 0.0F;

    AtmosphereMedium medium{};
    medium.rayleigh_scattering = load(params.rayleigh_scattering) * rayleigh_density;
    medium.mie_scattering = load(params.mie_scattering) * mie_density;
    medium.scattering = medium.rayleigh_scattering + medium.mie_scattering;
    medium.extinction = medium.rayleigh_scattering + load(params.mie_extinction) * mie_density +
                        load(params.ozone_absorption) * ozone_density;
    return medium;
}

float rayleigh_phase(float cos_theta) noexcept {
    return 3.0F / (16.0F * kPi) * (1.0F + cos_theta * cos_theta);
}

float cornette_shanks_phase(float g, float cos_theta) noexcept {
    const float g2 = g * g;
    const float denominator = (2.0F + g2) * std::pow(1.0F + g2 - 2.0F * g * cos_theta, 1.5F);
    return 3.0F / (8.0F * kPi) * (1.0F - g2) * (1.0F + cos_theta * cos_theta) / denominator;
}

float ray_sphere_nearest(const glm::vec3& origin, const glm::vec3& direction,
                         float radius) noexcept {
    const float b = glm::dot(origin, direction);
    const float c = glm::dot(origin, origin) - radius * radius;
    const float discriminant = b * b - c;
    if (discriminant < 0.0F) {
        return -1.0F;
    }
    const float root = std::sqrt(discriminant);
    const float near_hit = -b - root;
    if (near_hit >= 0.0F) {
        return near_hit;
    }
    const float far_hit = -b + root;
    return far_hit >= 0.0F ? far_hit : -1.0F;
}

float distance_to_top(const AtmosphereParams& params, float r, float mu) noexcept {
    const float discriminant = r * r * (mu * mu - 1.0F) + params.top_radius * params.top_radius;
    return std::max(0.0F, -r * mu + std::sqrt(std::max(discriminant, 0.0F)));
}

float lookup_uv_from_unit(float unit, std::uint32_t size) noexcept {
    const auto n = static_cast<float>(size);
    return 0.5F / n + unit * (1.0F - 1.0F / n);
}

float lookup_unit_from_uv(float uv, std::uint32_t size) noexcept {
    const auto n = static_cast<float>(size);
    return (uv - 0.5F / n) / (1.0F - 1.0F / n);
}

glm::vec2 transmittance_unit_from_r_mu(const AtmosphereParams& params, float r, float mu) noexcept {
    const float bottom2 = params.bottom_radius * params.bottom_radius;
    const float h = std::sqrt(params.top_radius * params.top_radius - bottom2);
    const float rho = std::sqrt(std::max(r * r - bottom2, 0.0F));
    const float d = distance_to_top(params, r, mu);
    const float d_min = params.top_radius - r;
    const float d_max = rho + h;
    const float x_mu = d_max > d_min ? (d - d_min) / (d_max - d_min) : 0.0F;
    return {std::clamp(x_mu, 0.0F, 1.0F), std::clamp(rho / h, 0.0F, 1.0F)};
}

RadiusZenith transmittance_r_mu_from_unit(const AtmosphereParams& params, glm::vec2 unit) noexcept {
    const float bottom2 = params.bottom_radius * params.bottom_radius;
    const float h = std::sqrt(params.top_radius * params.top_radius - bottom2);
    const float rho = h * unit.y;
    const float r = std::sqrt(rho * rho + bottom2);
    const float d_min = params.top_radius - r;
    const float d_max = rho + h;
    const float d = d_min + unit.x * (d_max - d_min);
    const float mu = d == 0.0F ? 1.0F : (h * h - rho * rho - d * d) / (2.0F * r * d);
    return {r, std::clamp(mu, -1.0F, 1.0F)};
}

glm::vec3 reference_transmittance(const AtmosphereParams& params, float r, float mu,
                                  std::uint32_t steps) noexcept {
    if (steps == 0) {
        return glm::vec3(1.0F);
    }
    const double d = distance_to_top(params, r, mu);
    const double dt = d / steps;
    double depth[3] = {0.0, 0.0, 0.0};
    for (std::uint32_t i = 0; i < steps; ++i) {
        const double t = (static_cast<double>(i) + 0.5) * dt;
        const double ri = std::sqrt(static_cast<double>(r) * r + t * t + 2.0 * r * mu * t);
        const AtmosphereMedium medium =
            sample_atmosphere_medium(params, static_cast<float>(ri - params.bottom_radius));
        for (int c = 0; c < 3; ++c) {
            depth[c] += static_cast<double>(medium.extinction[c]) * dt;
        }
    }
    return {static_cast<float>(std::exp(-depth[0])), static_cast<float>(std::exp(-depth[1])),
            static_cast<float>(std::exp(-depth[2]))};
}

glm::vec3 reference_transmittance_texel(const AtmosphereParams& params, std::uint32_t x,
                                        std::uint32_t y, std::uint32_t steps) noexcept {
    const glm::vec2 unit{
        static_cast<float>(x) / static_cast<float>(kAtmosphereTransmittanceWidth - 1),
        static_cast<float>(y) / static_cast<float>(kAtmosphereTransmittanceHeight - 1)};
    const RadiusZenith rmu = transmittance_r_mu_from_unit(params, unit);
    return reference_transmittance(params, rmu.r, rmu.mu, steps);
}

glm::vec3 reference_sun_transmittance(const AtmosphereParams& params, float r, float mu_s,
                                      std::uint32_t steps) noexcept {
    // The planet hides the sun when the ray toward it meets the ground: below the geometric horizon
    // of radius r (a point on the ground sees the sun down to mu_s = 0).
    const float above_horizon = mu_s + planet_horizon_sine(params, r);
    if (above_horizon < 0.0F) {
        return glm::vec3(0.0F);
    }
    const float strength = (params.flags & kAtmosphereFlagNight) != 0
                               ? glm::smoothstep(0.0F, kSettingSine, above_horizon)
                               : 1.0F;
    return reference_transmittance(params, r, mu_s, steps) * strength;
}

glm::vec2 multi_scattering_mu_s_altitude(const AtmosphereParams& params, std::uint32_t x,
                                         std::uint32_t y) noexcept {
    const auto last = static_cast<float>(kAtmosphereMultiScatteringSize - 1);
    const float mu_s = static_cast<float>(x) / last * 2.0F - 1.0F;
    const float altitude =
        static_cast<float>(y) / last * (params.top_radius - params.bottom_radius);
    return {mu_s, altitude};
}

glm::vec3 multi_scattering_direction(std::uint32_t i, std::uint32_t n) noexcept {
    const float golden_angle = kPi * (3.0F - std::sqrt(5.0F));
    const float y = 1.0F - (2.0F * static_cast<float>(i) + 1.0F) / static_cast<float>(n);
    const float radius = std::sqrt(std::max(0.0F, 1.0F - y * y));
    const float phi = golden_angle * static_cast<float>(i);
    return {radius * std::cos(phi), y, radius * std::sin(phi)};
}

glm::vec3 reference_multi_scattering(const AtmosphereParams& frame, float mu_s, float altitude,
                                     std::uint32_t transmittance_steps) noexcept {
    // The lookup belongs to the medium, so a clock does not change it.
    AtmosphereParams params = frame;
    params.flags &= ~kAtmosphereFlagNight;
    // Strictly inside the atmosphere: a ray starting exactly on the top sphere would make its
    // grazing exits a rounding-dependent zero-length hit (the GPU pass clamps the same way).
    const float height = params.top_radius - params.bottom_radius;
    const float clamped =
        std::clamp(altitude, kAtmosphereGroundOffset,
                   std::max(kAtmosphereGroundOffset, height - kAtmosphereGroundOffset));
    const glm::vec3 origin{0.0F, params.bottom_radius + clamped, 0.0F};
    const glm::vec3 sun{std::sqrt(std::max(0.0F, 1.0F - mu_s * mu_s)), mu_s, 0.0F};
    const glm::vec3 albedo = load(params.ground_albedo);

    glm::vec3 second_order{0.0F};
    glm::vec3 transfer{0.0F};
    for (std::uint32_t i = 0; i < kAtmosphereMultiScatteringDirections; ++i) {
        const glm::vec3 direction =
            multi_scattering_direction(i, kAtmosphereMultiScatteringDirections);
        const RayExtent extent = ray_extent(params, origin, direction);
        if (extent.distance <= 0.0F) {
            continue;
        }
        const float dt = extent.distance / static_cast<float>(kAtmosphereMultiScatteringSteps);
        glm::vec3 throughput{1.0F};
        glm::vec3 luminance{0.0F};
        glm::vec3 as_one{0.0F};
        for (std::uint32_t s = 0; s < kAtmosphereMultiScatteringSteps; ++s) {
            const float t = (static_cast<float>(s) + 0.5F) * dt;
            const glm::vec3 p = origin + direction * t;
            const float r = glm::length(p);
            const AtmosphereMedium medium =
                sample_atmosphere_medium(params, r - params.bottom_radius);
            const float mu = glm::dot(p / r, sun);
            const glm::vec3 sun_transmittance =
                reference_sun_transmittance(params, r, mu, transmittance_steps);
            const glm::vec3 segment = exp_neg(medium.extinction * dt);
            luminance += throughput *
                         segment_integral(medium.scattering * kIsotropicPhase * sun_transmittance,
                                          medium.extinction, dt);
            as_one += throughput * segment_integral(medium.scattering, medium.extinction, dt);
            throughput *= segment;
        }
        if (extent.ground) {
            const glm::vec3 p = origin + direction * extent.distance;
            const glm::vec3 up = glm::normalize(p);
            const float mu = glm::dot(up, sun);
            const glm::vec3 sun_transmittance =
                reference_sun_transmittance(params, params.bottom_radius, mu, transmittance_steps);
            luminance += throughput * sun_transmittance * std::max(mu, 0.0F) * albedo / kPi;
        }
        second_order += luminance;
        transfer += as_one;
    }
    const auto n = static_cast<float>(kAtmosphereMultiScatteringDirections);
    second_order /= n;
    transfer /= n;
    glm::vec3 result{};
    for (int c = 0; c < 3; ++c) {
        result[c] = second_order[c] / std::max(1.0F - transfer[c], 1e-6F);
    }
    return result;
}

// mix_multi_scattering of atmosphere_common.slang: between two texels the light of a source below
// the horizon falls by a constant factor for each degree.
[[nodiscard]] static glm::vec3 mix_multi_scattering(const glm::vec3& low, const glm::vec3& high,
                                                    float t, float mu_s) noexcept {
    constexpr float kLeast = 1.0e-8F; // below what a half float holds
    const glm::vec3 falling = glm::exp(glm::mix(glm::log(glm::max(low, glm::vec3(kLeast))),
                                                glm::log(glm::max(high, glm::vec3(kLeast))), t));
    return glm::mix(falling, glm::mix(low, high, t), glm::smoothstep(-0.05F, 0.03F, mu_s));
}

glm::vec3 MultiScatteringTable::sample(const AtmosphereParams& params, float mu_s,
                                       float altitude) const noexcept {
    if (size < 2 || texels.size() != static_cast<std::size_t>(size) * size) {
        return glm::vec3(0.0F);
    }
    const float last = static_cast<float>(size - 1);
    const float x = std::clamp((mu_s + 1.0F) * 0.5F, 0.0F, 1.0F) * last;
    const float y =
        std::clamp(altitude / (params.top_radius - params.bottom_radius), 0.0F, 1.0F) * last;
    const auto x0 = std::min(static_cast<std::uint32_t>(x), size - 2);
    const auto y0 = std::min(static_cast<std::uint32_t>(y), size - 2);
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    const auto at = [&](std::uint32_t tx, std::uint32_t ty) {
        return texels[static_cast<std::size_t>(ty) * size + tx];
    };
    if ((params.flags & kAtmosphereFlagNight) != 0) {
        const auto column = [&](std::uint32_t tx) {
            return at(tx, y0) * (1.0F - fy) + at(tx, y0 + 1) * fy;
        };
        return mix_multi_scattering(column(x0), column(x0 + 1), fx, mu_s);
    }
    const glm::vec3 bottom_row = at(x0, y0) * (1.0F - fx) + at(x0 + 1, y0) * fx;
    const glm::vec3 top_row = at(x0, y0 + 1) * (1.0F - fx) + at(x0 + 1, y0 + 1) * fx;
    return bottom_row * (1.0F - fy) + top_row * fy;
}

MultiScatteringTable build_reference_multi_scattering(const AtmosphereParams& params,
                                                      std::uint32_t transmittance_steps) {
    MultiScatteringTable table;
    table.size = kAtmosphereMultiScatteringSize;
    table.texels.resize(static_cast<std::size_t>(table.size) * table.size);
    for (std::uint32_t y = 0; y < table.size; ++y) {
        for (std::uint32_t x = 0; x < table.size; ++x) {
            const glm::vec2 mu_alt = multi_scattering_mu_s_altitude(params, x, y);
            table.texels[static_cast<std::size_t>(y) * table.size + x] =
                reference_multi_scattering(params, mu_alt.x, mu_alt.y, transmittance_steps);
        }
    }
    return table;
}

ScatteringResult
integrate_reference_scattering(const AtmosphereParams& params, const glm::vec3& origin,
                               const glm::vec3& direction, const glm::vec3& sun_direction,
                               std::uint32_t steps, std::uint32_t transmittance_steps,
                               const MultiScatteringTable* multi_scattering) noexcept {
    ScatteringResult result{};
    const RayExtent extent = ray_extent(params, origin, direction);
    if (extent.distance <= 0.0F || steps == 0) {
        return result;
    }
    const float cos_theta = glm::dot(direction, sun_direction);
    const float phase_rayleigh = rayleigh_phase(cos_theta);
    const float phase_mie = cornette_shanks_phase(params.mie_phase_g, cos_theta);
    const float dt = extent.distance / static_cast<float>(steps);
    for (std::uint32_t s = 0; s < steps; ++s) {
        const float t = (static_cast<float>(s) + 0.5F) * dt;
        const glm::vec3 p = origin + direction * t;
        const float r = glm::length(p);
        const float altitude = r - params.bottom_radius;
        const AtmosphereMedium medium = sample_atmosphere_medium(params, altitude);
        const float mu = glm::dot(p / r, sun_direction);
        const glm::vec3 sun_transmittance =
            reference_sun_transmittance(params, r, mu, transmittance_steps);
        glm::vec3 source =
            (medium.rayleigh_scattering * phase_rayleigh + medium.mie_scattering * phase_mie) *
            sun_transmittance;
        if (multi_scattering != nullptr) {
            source += medium.scattering * multi_scattering->sample(params, mu, altitude);
        }
        const glm::vec3 segment = exp_neg(medium.extinction * dt);
        result.luminance += result.transmittance * segment_integral(source, medium.extinction, dt);
        result.transmittance *= segment;
    }
    if (extent.ground) {
        const glm::vec3 up = glm::normalize(origin + direction * extent.distance);
        const float mu = glm::dot(up, sun_direction);
        const glm::vec3 sun_transmittance =
            reference_sun_transmittance(params, params.bottom_radius, mu, transmittance_steps);
        result.luminance += result.transmittance * sun_transmittance * std::max(mu, 0.0F) *
                            load(params.ground_albedo) / kPi;
    }
    return result;
}

glm::vec3 atmosphere_camera_position(const AtmosphereParams& params,
                                     const glm::vec3& scene_position) noexcept {
    const float height = params.top_radius - params.bottom_radius;
    const float altitude = core::is_finite(scene_position.y)
                               ? scene_position.y * kAtmosphereKilometresPerSceneUnit
                               : 0.0F;
    const float clamped =
        std::clamp(altitude, kAtmosphereGroundOffset,
                   std::max(kAtmosphereGroundOffset, height - kAtmosphereGroundOffset));
    return {0.0F, params.bottom_radius + clamped, 0.0F};
}

glm::vec3 sun_transmittance_at(const AtmosphereParams& params, const glm::vec3& camera_position,
                               const glm::vec3& to_sun) noexcept {
    const float r = glm::length(camera_position);
    if (!(r > 0.0F)) {
        return glm::vec3(0.0F);
    }
    const float mu = std::clamp(glm::dot(camera_position / r, to_sun), -1.0F, 1.0F);
    return reference_sun_transmittance(params, r, mu, kAtmosphereTransmittanceSteps);
}

namespace {

// The zenith angle of the geometric horizon seen from radius r (pi / 2 on the ground, larger above
// it).
[[nodiscard]] float horizon_zenith_angle(const AtmosphereParams& params, float r) noexcept {
    return std::acos(-planet_horizon_sine(params, r));
}

} // namespace

glm::vec2 sky_view_unit_from_view(const AtmosphereParams& params, float r,
                                  SkyViewDirection view) noexcept {
    const float horizon = horizon_zenith_angle(params, r);
    const float theta = std::acos(std::clamp(view.mu, -1.0F, 1.0F));
    float y = 0.0F;
    if (theta <= horizon) {
        y = 0.5F * (1.0F - std::sqrt(std::max(0.0F, 1.0F - theta / horizon)));
    } else {
        y = 0.5F + 0.5F * std::sqrt(std::max(0.0F, (theta - horizon) / (kPi - horizon)));
    }
    const float x = std::sqrt(std::clamp((1.0F - view.cos_azimuth) * 0.5F, 0.0F, 1.0F));
    return {x, std::clamp(y, 0.0F, 1.0F)};
}

SkyViewDirection sky_view_view_from_unit(const AtmosphereParams& params, float r,
                                         glm::vec2 unit) noexcept {
    const float horizon = horizon_zenith_angle(params, r);
    const float y = std::clamp(unit.y, 0.0F, 1.0F);
    float theta = 0.0F;
    if (y < 0.5F) {
        const float s = 1.0F - 2.0F * y;
        theta = horizon * (1.0F - s * s);
    } else {
        const float s = 2.0F * y - 1.0F;
        theta = horizon + s * s * (kPi - horizon);
    }
    const float x = std::clamp(unit.x, 0.0F, 1.0F);
    return {.mu = std::cos(theta), .cos_azimuth = 1.0F - 2.0F * x * x};
}

glm::vec3 reference_sky_view_texel(const AtmosphereParams& params, std::uint32_t x, std::uint32_t y,
                                   std::uint32_t steps, std::uint32_t transmittance_steps,
                                   const MultiScatteringTable* multi_scattering,
                                   std::uint32_t source) noexcept {
    const glm::vec3 camera = load(params.camera_position);
    const float r = glm::length(camera);
    const glm::vec3 up = r > 0.0F ? camera / r : glm::vec3(0.0F, 1.0F, 0.0F);
    const float mu_s =
        std::clamp(glm::dot(up, load(source == 0 ? params.sun_direction : params.other_direction)),
                   -1.0F, 1.0F);

    const glm::vec2 unit{static_cast<float>(x) / static_cast<float>(kAtmosphereSkyViewWidth - 1),
                         static_cast<float>(y) / static_cast<float>(kAtmosphereSkyViewHeight - 1)};
    const SkyViewDirection view = sky_view_view_from_unit(params, r, unit);

    // The local frame of the lookup: up is +y and the sun lies in the xy plane toward +x.
    const glm::vec3 origin{0.0F, r, 0.0F};
    const glm::vec3 sun{std::sqrt(std::max(0.0F, 1.0F - mu_s * mu_s)), mu_s, 0.0F};
    const float sin_theta = std::sqrt(std::max(0.0F, 1.0F - view.mu * view.mu));
    const float sin_azimuth = std::sqrt(std::max(0.0F, 1.0F - view.cos_azimuth * view.cos_azimuth));
    const glm::vec3 direction{sin_theta * view.cos_azimuth, view.mu, sin_theta * sin_azimuth};
    return integrate_reference_scattering(params, origin, direction, sun, steps,
                                          transmittance_steps, multi_scattering)
               .luminance *
           (source == 0 ? params.sun_lookup_scale : params.other_lookup_scale);
}

float aerial_perspective_slice_distance(float w) noexcept {
    return kAtmosphereAerialPerspectiveRange * w * w;
}

float aerial_perspective_slice_coordinate(float distance) noexcept {
    if (!(distance > 0.0F)) {
        return 0.0F;
    }
    return std::sqrt(std::min(distance / kAtmosphereAerialPerspectiveRange, 1.0F));
}

glm::vec3 aerial_perspective_ray(const glm::vec3& forward, const glm::vec3& right_scaled,
                                 const glm::vec3& up_scaled, std::uint32_t x,
                                 std::uint32_t y) noexcept {
    const auto size = static_cast<float>(kAtmosphereAerialPerspectiveSize);
    const float ndc_x = (static_cast<float>(x) + 0.5F) / size * 2.0F - 1.0F;
    const float ndc_y = (static_cast<float>(y) + 0.5F) / size * 2.0F - 1.0F;
    return glm::normalize(forward + ndc_x * right_scaled - ndc_y * up_scaled);
}

std::vector<glm::vec4>
reference_aerial_perspective_column(const AtmosphereParams& params, const glm::vec3& direction,
                                    std::uint32_t transmittance_steps,
                                    const MultiScatteringTable* multi_scattering) {
    std::vector<glm::vec4> column(kAtmosphereAerialPerspectiveSize,
                                  glm::vec4(0.0F, 0.0F, 0.0F, 1.0F));
    const glm::vec3 origin = load(params.camera_position);
    const float top = ray_sphere_nearest(origin, direction, params.top_radius);
    const float limit = std::max(top, 0.0F);
    struct Source {
        glm::vec3 toward{0.0F};
        glm::vec3 weight{1.0F};
        float phase_rayleigh = 0.0F;
        float phase_mie = 0.0F;
    };
    const auto make_source = [&](const float (&toward)[3]) {
        const float cos_theta = glm::dot(direction, load(toward));
        return Source{.toward = load(toward),
                      .phase_rayleigh = rayleigh_phase(cos_theta),
                      .phase_mie = cornette_shanks_phase(params.mie_phase_g, cos_theta)};
    };
    std::vector<Source> sources{make_source(params.sun_direction)};
    if ((params.flags & kAtmosphereFlagNight) != 0) {
        sources.push_back(make_source(params.other_direction));
        const glm::vec3 whole = glm::max(load(params.haze_illuminance), glm::vec3(1e-20F));
        sources[0].weight = load(params.sun_illuminance) / whole;
        sources[1].weight = load(params.other_illuminance) / whole;
    }

    glm::vec3 luminance{0.0F};
    glm::vec3 throughput{1.0F};
    float start = 0.0F;
    for (std::uint32_t z = 0; z < kAtmosphereAerialPerspectiveSize; ++z) {
        const float w =
            (static_cast<float>(z) + 0.5F) / static_cast<float>(kAtmosphereAerialPerspectiveSize);
        const float end = std::min(aerial_perspective_slice_distance(w), limit);
        const float dt = std::max(end - start, 0.0F) /
                         static_cast<float>(kAtmosphereAerialPerspectiveStepsPerSlice);
        for (std::uint32_t s = 0; s < kAtmosphereAerialPerspectiveStepsPerSlice; ++s) {
            const float t = start + (static_cast<float>(s) + 0.5F) * dt;
            const glm::vec3 p = origin + direction * t;
            // Below the ground (the scene's geometry, not the planet's, ends the ray) the medium,
            // the sun's transmittance and the multiple scattering are those at the ground.
            const float r = std::max(glm::length(p), params.bottom_radius);
            const float altitude = r - params.bottom_radius;
            const AtmosphereMedium medium = sample_atmosphere_medium(params, altitude);
            glm::vec3 source{0.0F};
            for (const Source& light : sources) {
                const float mu = glm::dot(glm::normalize(p), light.toward);
                glm::vec3 scattered =
                    (medium.rayleigh_scattering * light.phase_rayleigh +
                     medium.mie_scattering * light.phase_mie) *
                    reference_sun_transmittance(params, r, mu, transmittance_steps);
                if (multi_scattering != nullptr) {
                    scattered += medium.scattering * multi_scattering->sample(params, mu, altitude);
                }
                source += scattered * light.weight;
            }
            luminance += throughput * segment_integral(source, medium.extinction, dt);
            throughput *= exp_neg(medium.extinction * dt);
        }
        start = std::max(start, end);
        column[z] = glm::vec4(luminance, (throughput.x + throughput.y + throughput.z) / 3.0F);
    }
    return column;
}

} // namespace aurore::lighting
