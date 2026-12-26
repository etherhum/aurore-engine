#include <aurore/core/math.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/fog.hpp>

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <numbers>
#include <utility>

namespace aurore::lighting {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

// `value` clamped into [low, high], or `fallback` when it is not finite.
[[nodiscard]] float sanitize(float value, float low, float high, float fallback) noexcept {
    return core::is_finite(value) ? std::clamp(value, low, high) : fallback;
}

// (1 - exp(-x)) / x for x >= 0, 1 at 0: the mean of exp(-f * h) over a piece of height span h
// with x = f * h, computed without cancellation for a small x.
[[nodiscard]] double one_minus_exp_over_x(double x) noexcept {
    if (x < 1e-8) {
        return 1.0 - (0.5 * x);
    }
    return -std::expm1(-x) / x;
}

// The optical depth over one piece [t_a, t_b] of the ray that stays on one side of the base
// height, in double. `low_height` is the piece's lowest height above the base (>= 0 for the
// exponential side), `rise` the absolute height change across it.
[[nodiscard]] double piece_optical_depth(const FogParams& params, bool above, double length,
                                         double low_height, double rise) noexcept {
    const auto density = static_cast<double>(params.density);
    if (!above) {
        return density * length;
    }
    const auto falloff = static_cast<double>(params.height_falloff);
    return density * std::exp(-falloff * low_height) * length *
           one_minus_exp_over_x(falloff * rise);
}

} // namespace

const char* fog_settings_error(const FogSettings& settings) noexcept {
    if (!core::is_finite(settings.density) || settings.density < 0.0F) {
        return "the fog density is not a finite number >= 0";
    }
    if (!core::is_finite(settings.base_height)) {
        return "the fog base height is not finite";
    }
    if (!core::is_finite(settings.height_falloff) || settings.height_falloff < 0.0F) {
        return "the fog height falloff is not a finite number >= 0";
    }
    if (!core::is_finite(settings.albedo) || settings.albedo.x < 0.0F || settings.albedo.y < 0.0F ||
        settings.albedo.z < 0.0F || settings.albedo.x > 1.0F || settings.albedo.y > 1.0F ||
        settings.albedo.z > 1.0F) {
        return "the fog albedo has a channel outside [0, 1]";
    }
    if (!core::is_finite(settings.anisotropy) ||
        std::abs(settings.anisotropy) > kFogMaxAnisotropy) {
        return "the fog anisotropy is outside [-0.99, 0.99]";
    }
    if (!core::is_finite(settings.noise_strength) || settings.noise_strength < 0.0F ||
        settings.noise_strength > 1.0F) {
        return "the fog noise strength is outside [0, 1]";
    }
    if (!core::is_finite(settings.noise_scale) || settings.noise_scale <= 0.0F) {
        return "the fog noise scale is not a finite number > 0";
    }
    if (!core::is_finite(settings.wind)) {
        return "the fog wind is not finite";
    }
    if (!core::is_finite(settings.volumetric_distance) ||
        settings.volumetric_distance < kFogMinVolumetricDistance ||
        settings.volumetric_distance > kFogMaxVolumetricDistance) {
        return "the fog volumetric distance is outside [1, 1000] m";
    }
    return nullptr;
}

FogParams make_fog_params(const FogSettings& settings) noexcept {
    const FogSettings defaults;
    constexpr float kLargest = 3.0e38F;
    FogParams params;
    params.albedo[0] = sanitize(settings.albedo.x, 0.0F, 1.0F, defaults.albedo.x);
    params.albedo[1] = sanitize(settings.albedo.y, 0.0F, 1.0F, defaults.albedo.y);
    params.albedo[2] = sanitize(settings.albedo.z, 0.0F, 1.0F, defaults.albedo.z);
    params.density = sanitize(settings.density, 0.0F, kLargest, defaults.density);
    params.base_height = sanitize(settings.base_height, -kLargest, kLargest, defaults.base_height);
    params.height_falloff =
        sanitize(settings.height_falloff, 0.0F, kLargest, defaults.height_falloff);
    params.anisotropy =
        sanitize(settings.anisotropy, -kFogMaxAnisotropy, kFogMaxAnisotropy, defaults.anisotropy);
    params.volumetric_distance = sanitize(settings.volumetric_distance, kFogMinVolumetricDistance,
                                          kFogMaxVolumetricDistance, defaults.volumetric_distance);
    params.wind[0] = sanitize(settings.wind.x, -kLargest, kLargest, defaults.wind.x);
    params.wind[1] = sanitize(settings.wind.y, -kLargest, kLargest, defaults.wind.y);
    params.wind[2] = sanitize(settings.wind.z, -kLargest, kLargest, defaults.wind.z);
    params.noise_strength = sanitize(settings.noise_strength, 0.0F, 1.0F, defaults.noise_strength);
    params.noise_scale = core::is_finite(settings.noise_scale) && settings.noise_scale > 0.0F
                             ? std::min(settings.noise_scale, kLargest)
                             : defaults.noise_scale;
    params.near_distance = kFogVolumeNearDistance;
    params.slice_count = kFogVolumeSliceCount;
    params.flags = kFogFlagHasFog;
    return params;
}

float height_fog_extinction(const FogParams& params, float height) noexcept {
    const float above = height - params.base_height;
    if (above <= 0.0F) {
        return params.density;
    }
    return params.density * std::exp(-params.height_falloff * above);
}

float height_fog_optical_depth(const FogParams& params, const glm::vec3& origin,
                               const glm::vec3& direction, float distance) noexcept {
    if (!(distance > 0.0F)) {
        return 0.0F;
    }
    const double length = distance;
    const double h0 = static_cast<double>(origin.y) - static_cast<double>(params.base_height);
    const auto slope = static_cast<double>(direction.y);
    const double h1 = h0 + (slope * length);

    // The ray crosses the base height at most once; split it there so each piece stays on one side
    // (above: exponential, below: constant).
    if ((h0 >= 0.0) == (h1 >= 0.0)) {
        return static_cast<float>(
            piece_optical_depth(params, h0 >= 0.0, length, std::min(h0, h1), std::abs(h1 - h0)));
    }
    const double t_cross = -h0 / slope; // slope != 0 since h0 and h1 differ in sign
    const double first =
        piece_optical_depth(params, h0 >= 0.0, t_cross, 0.0, std::abs(h0)); // reaches the base
    const double second =
        piece_optical_depth(params, h1 >= 0.0, length - t_cross, 0.0, std::abs(h1));
    return static_cast<float>(first + second);
}

float henyey_greenstein_phase(float g, float cos_theta) noexcept {
    const float gc = std::clamp(g, -kFogMaxAnisotropy, kFogMaxAnisotropy);
    const float c = std::clamp(cos_theta, -1.0F, 1.0F);
    const float g2 = gc * gc;
    const float denominator = std::max(1.0F + g2 - (2.0F * gc * c), 1e-12F);
    return (1.0F - g2) / (4.0F * kPi * denominator * std::sqrt(denominator));
}

float fog_slice_distance(const FogParams& params, float w) noexcept {
    const float near = params.near_distance;
    const float far = params.volumetric_distance;
    if (!(far > near) || !(near > 0.0F)) {
        return near;
    }
    const float wc = core::is_finite(w) ? std::clamp(w, 0.0F, 1.0F) : 0.0F;
    return near * std::pow(far / near, wc);
}

float fog_slice_coordinate(const FogParams& params, float distance) noexcept {
    const float near = params.near_distance;
    const float far = params.volumetric_distance;
    if (!(far > near) || !(near > 0.0F) || !(distance > near)) {
        return 0.0F;
    }
    return std::clamp(std::log(distance / near) / std::log(far / near), 0.0F, 1.0F);
}

float fog_slice_start(const FogParams& params, std::uint32_t z) noexcept {
    if (z == 0 || params.slice_count == 0) {
        return 0.0F;
    }
    return fog_slice_distance(params,
                              static_cast<float>(z) / static_cast<float>(params.slice_count));
}

float fog_slice_end(const FogParams& params, std::uint32_t z) noexcept {
    if (params.slice_count == 0) {
        return 0.0F;
    }
    return fog_slice_distance(params,
                              static_cast<float>(z + 1) / static_cast<float>(params.slice_count));
}

float fog_froxel_distance(const FogParams& params, std::uint32_t z) noexcept {
    return fog_froxel_distance(params, z, 0.5F);
}

float fog_froxel_distance(const FogParams& params, std::uint32_t z, float jitter) noexcept {
    const float count = static_cast<float>(std::max(params.slice_count, 1U));
    const float offset = core::is_finite(jitter) ? std::clamp(jitter, 0.0F, 1.0F) : 0.5F;
    return fog_slice_distance(params, (static_cast<float>(z) + offset) / count);
}

float fog_halton(std::uint32_t index, std::uint32_t base) noexcept {
    if (base < 2) {
        return 0.0F;
    }
    double fraction = 1.0;
    double result = 0.0;
    while (index > 0) {
        fraction /= static_cast<double>(base);
        result += fraction * static_cast<double>(index % base);
        index /= base;
    }
    return static_cast<float>(result);
}

float fog_frame_jitter(std::uint64_t frame) noexcept {
    return fog_halton(static_cast<std::uint32_t>(frame % kFogJitterSequenceLength) + 1U, 2U);
}

FogViewRays fog_view_rays(core::Camera camera) noexcept {
    const glm::vec3 position = std::exchange(camera.position, glm::vec3(0.0F));
    camera.target -= position;
    FogViewRays rays = fog_view_rays(glm::inverse(camera.view_projection()), camera.position);
    rays.position = position;
    return rays;
}

FogViewRays fog_view_rays(const glm::mat4& inverse_view_projection,
                          const glm::vec3& position) noexcept {
    const auto unproject = [&](float x, float y) {
        const glm::vec4 point = inverse_view_projection * glm::vec4(x, y, 0.5F, 1.0F);
        return glm::vec3(point) / point.w;
    };
    const glm::vec3 origin = unproject(0.0F, 0.0F);
    return {.position = position,
            .centre = origin - position,
            .right = unproject(1.0F, 0.0F) - origin,
            .up = unproject(0.0F, 1.0F) - origin};
}

glm::vec3 fog_column_direction(const FogViewRays& rays, const glm::vec2& uv) noexcept {
    const glm::vec2 ndc = (uv * 2.0F) - 1.0F;
    return glm::normalize(rays.centre + (ndc.x * rays.right) + (ndc.y * rays.up));
}

glm::mat3 fog_reprojection_matrix(const FogViewRays& rays) noexcept {
    const glm::mat3 basis(rays.right, rays.up, rays.centre);
    const float determinant = glm::determinant(basis);
    if (!core::is_finite(determinant) || std::abs(determinant) < 1e-20F) {
        return glm::mat3(1.0F);
    }
    return glm::inverse(basis);
}

std::optional<glm::vec3> fog_reproject(const FogParams& params, const glm::mat3& to_previous,
                                       const glm::vec3& previous_position,
                                       const glm::vec3& point) noexcept {
    const glm::vec3 offset = point - previous_position;
    const glm::vec3 projected = to_previous * offset;
    if (!(projected.z > 0.0F)) {
        return std::nullopt; // behind the previous camera
    }
    const glm::vec2 uv = ((glm::vec2(projected) / projected.z) * 0.5F) + 0.5F;
    const float distance = glm::length(offset);
    if (!(uv.x >= 0.0F && uv.x <= 1.0F && uv.y >= 0.0F && uv.y <= 1.0F) ||
        !(distance <= params.volumetric_distance)) {
        return std::nullopt;
    }
    return glm::vec3(uv, fog_slice_coordinate(params, distance));
}

glm::vec4 fog_temporal_blend(const glm::vec4& history, const glm::vec4& current,
                             float weight) noexcept {
    const float w = core::is_finite(weight) ? std::clamp(weight, 0.0F, 1.0F) : 1.0F;
    return glm::mix(history, current, w);
}

bool fog_history_usable(const std::optional<FogHistoryKey>& previous, const FogHistoryKey& current,
                        bool reset_requested) noexcept {
    if (reset_requested || !previous.has_value()) {
        return false;
    }
    if (!(previous->settings == current.settings) || previous->ev100 != current.ev100 ||
        previous->width != current.width || previous->height != current.height ||
        previous->clouds != current.clouds) {
        return false;
    }
    const float moved = glm::length(current.camera_position - previous->camera_position);
    const float turned = glm::dot(current.camera_forward, previous->camera_forward);
    return moved <= kFogHistoryCutDistance && turned >= kFogHistoryCutCosine;
}

namespace {

// The lattice hash of fog_noise (fog_common.slang's fog_hash, bit for bit): the corner wrapped to
// the period, a linear mix then a 32-bit avalanche; 24 bits as a float in [0, 1).
[[nodiscard]] float lattice_value(std::int32_t x, std::int32_t y, std::int32_t z) noexcept {
    constexpr auto kPeriod = static_cast<std::int32_t>(kFogNoisePeriod);
    const auto wrap = [](std::int32_t value) {
        return static_cast<std::uint32_t>(((value % kPeriod) + kPeriod) % kPeriod);
    };
    std::uint32_t h = (wrap(x) * 0x8da6b343U) + (wrap(y) * 0xd8163841U) + (wrap(z) * 0xcb1ab31fU);
    h ^= h >> 16U;
    h *= 0x7feb352dU;
    h ^= h >> 15U;
    h *= 0x846ca68bU;
    h ^= h >> 16U;
    return static_cast<float>(h >> 8U) * (1.0F / 16777216.0F);
}

[[nodiscard]] float quintic_fade(float t) noexcept {
    return t * t * t * ((t * ((t * 6.0F) - 15.0F)) + 10.0F);
}

} // namespace

float fog_noise(const glm::vec3& p) noexcept {
    if (!core::is_finite(p)) {
        return 0.5F;
    }
    const glm::vec3 cell = glm::floor(p);
    const glm::vec3 f = p - cell;
    // Corners from the floor modulo the period so a large coordinate keeps its lattice index exact.
    const auto period = static_cast<float>(kFogNoisePeriod);
    const glm::vec3 wrapped = cell - (period * glm::floor(cell / period));
    const auto x = static_cast<std::int32_t>(wrapped.x);
    const auto y = static_cast<std::int32_t>(wrapped.y);
    const auto z = static_cast<std::int32_t>(wrapped.z);
    const glm::vec3 t{quintic_fade(f.x), quintic_fade(f.y), quintic_fade(f.z)};
    const auto along_x = [&](std::int32_t yy, std::int32_t zz) {
        return glm::mix(lattice_value(x, yy, zz), lattice_value(x + 1, yy, zz), t.x);
    };
    const float near_z = glm::mix(along_x(y, z), along_x(y + 1, z), t.y);
    const float far_z = glm::mix(along_x(y, z + 1), along_x(y + 1, z + 1), t.y);
    return glm::mix(near_z, far_z, t.z);
}

glm::vec3 fog_noise_offset(const FogParams& params, double time_seconds) noexcept {
    if (!(params.noise_scale > 0.0F) || !std::isfinite(time_seconds)) {
        return glm::vec3(0.0F);
    }
    const double period = static_cast<double>(kFogNoisePeriod);
    glm::vec3 offset{0.0F};
    for (int axis = 0; axis < 3; ++axis) {
        const double lattice = static_cast<double>(params.wind[axis]) * time_seconds /
                               static_cast<double>(params.noise_scale);
        const double wrapped = lattice - (period * std::floor(lattice / period));
        offset[axis] = std::isfinite(wrapped) ? static_cast<float>(wrapped) : 0.0F;
    }
    return offset;
}

float fog_density_modulation(const FogParams& params, const glm::vec3& position,
                             const glm::vec3& noise_offset) noexcept {
    if (!(params.noise_strength > 0.0F) || !(params.noise_scale > 0.0F)) {
        return 1.0F;
    }
    const float n = fog_noise((position / params.noise_scale) - noise_offset);
    return std::max(0.0F, 1.0F + (params.noise_strength * ((2.0F * n) - 1.0F)));
}

FogSliceMedium fog_point_medium(const FogParams& params, const glm::vec3& position,
                                const glm::vec3& view_direction, const glm::vec3& sun_travel,
                                const glm::vec3& sun_illuminance, float sun_visibility,
                                const glm::vec3& ambient_radiance, float density_modulation,
                                const glm::vec3& point_light_radiance) noexcept {
    const float extinction =
        height_fog_extinction(params, position.y) * std::max(density_modulation, 0.0F);
    const float phase =
        henyey_greenstein_phase(params.anisotropy, glm::dot(view_direction, -sun_travel));
    const glm::vec3 albedo{params.albedo[0], params.albedo[1], params.albedo[2]};
    const glm::vec3 incident =
        (sun_illuminance * (std::clamp(sun_visibility, 0.0F, 1.0F) * phase)) + ambient_radiance +
        point_light_radiance;
    return {.scattered_radiance = albedo * extinction * incident, .extinction = extinction};
}

std::uint32_t fog_cluster_index(const glm::vec2& uv, float view_z, float near_plane,
                                float far_plane) noexcept {
    // The fragment shader's float-to-uint conversions: negative values (uv just outside the
    // screen) become tile 0, as min(uint(...)) of a clamped value would.
    const auto tile = [](float coordinate, std::uint32_t count) {
        const float scaled = std::max(coordinate, 0.0F) * static_cast<float>(count);
        return std::min(static_cast<std::uint32_t>(scaled), count - 1);
    };
    const std::uint32_t tile_x = tile(uv.x, kClusterGridX);
    const std::uint32_t tile_y = tile(uv.y, kClusterGridY);
    std::uint32_t slice = 0;
    if (near_plane > 0.0F && far_plane > near_plane) {
        const float depth = std::max(view_z, near_plane);
        const float log_ratio = std::log(depth / near_plane) / std::log(far_plane / near_plane);
        slice = tile(log_ratio, kClusterGridZ);
    }
    return tile_x + (tile_y * kClusterGridX) + (slice * kClusterGridX * kClusterGridY);
}

float point_light_attenuation(float distance, float range) noexcept {
    const float d = std::max(distance, 0.0F);
    const float dist_over_range = std::clamp(d / std::max(range, 1e-4F), 0.0F, 1.0F);
    const float window = dist_over_range * dist_over_range;
    const float fade = std::clamp(1.0F - (window * window), 0.0F, 1.0F);
    return fade * fade / ((d * d) + 1.0F);
}

glm::vec3 fog_point_light_radiance(const FogParams& params, const LightData& light,
                                   const glm::vec3& position,
                                   const glm::vec3& view_direction) noexcept {
    if (light.type != static_cast<std::uint32_t>(LightType::Point)) {
        return glm::vec3(0.0F);
    }
    const glm::vec3 light_position{light.position_or_direction[0], light.position_or_direction[1],
                                   light.position_or_direction[2]};
    const glm::vec3 to_light = light_position - position;
    const float distance = glm::length(to_light);
    const glm::vec3 toward_light = to_light / std::max(distance, 1e-4F);
    const glm::vec3 color{light.color[0], light.color[1], light.color[2]};
    return color *
           (light.intensity * point_light_attenuation(distance, light.range) *
            henyey_greenstein_phase(params.anisotropy, glm::dot(view_direction, toward_light)));
}

FogIntegration integrate_fog_segment(const FogIntegration& state, const FogSliceMedium& medium,
                                     float length) noexcept {
    const float segment = std::max(length, 0.0F);
    const float extinction = std::max(medium.extinction, 0.0F);
    const float optical_depth = extinction * segment;
    const float transmittance = std::exp(-optical_depth);
    // (S - S * T) / extinction = S * length * (1 - T) / optical_depth, without the cancellation of
    // 1 - T for an optically thin segment (and S * length for a zero extinction).
    const auto mean = static_cast<float>(one_minus_exp_over_x(static_cast<double>(optical_depth)));
    const glm::vec3 scattered = medium.scattered_radiance * (segment * mean);
    return {.inscattering = state.inscattering + (state.transmittance * scattered),
            .transmittance = state.transmittance * transmittance};
}

std::vector<glm::vec4> integrate_fog_column(const FogParams& params,
                                            std::span<const FogSliceMedium> slices) {
    const std::size_t count = std::min<std::size_t>(slices.size(), params.slice_count);
    std::vector<glm::vec4> column;
    column.reserve(count);
    FogIntegration state;
    for (std::size_t z = 0; z < count; ++z) {
        const auto slice = static_cast<std::uint32_t>(z);
        state = integrate_fog_segment(
            state, slices[z], fog_slice_end(params, slice) - fog_slice_start(params, slice));
        column.emplace_back(state.inscattering, state.transmittance);
    }
    return column;
}

glm::vec4 analytic_height_fog(const FogParams& params, const glm::vec3& origin,
                              const glm::vec3& direction, float start, float end,
                              const glm::vec3& incident_radiance) noexcept {
    const float begin = std::max(start, 0.0F);
    const float depth =
        height_fog_optical_depth(params, origin + (direction * begin), direction, end - begin);
    const float transmittance = std::exp(-depth);
    // 1 - T without cancellation for a thin interval.
    const auto scattered_fraction = static_cast<float>(-std::expm1(-static_cast<double>(depth)));
    const glm::vec3 albedo{params.albedo[0], params.albedo[1], params.albedo[2]};
    return {albedo * incident_radiance * scattered_fraction, transmittance};
}

} // namespace aurore::lighting
