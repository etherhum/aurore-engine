#include <aurore/core/math.hpp>
#include <aurore/lighting/clouds.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <optional>

namespace aurore::lighting {

namespace {

// The constants of shaders/cloud_common.slang.
constexpr float kShapeCarve = 0.7F;
constexpr float kDetailCarve = 0.7F;
constexpr float kFineScale = 4.0F;
constexpr float kFineWeight = 0.3F;
constexpr glm::vec2 kShapeRange{0.7F, 0.95F};
constexpr glm::vec2 kDetailRange{0.25F, 0.7F};
constexpr float kEdgeSharpness = 2.5F;
constexpr float kMapBorder = 0.35F;
constexpr float kMapSpread = 5.5F;
constexpr float kThinDepth = 0.4F;
constexpr float kThinTurn = 0.9F;
constexpr float kThinStreak = 0.12F;
constexpr float kThinContrast = 1.3F;
constexpr int kThinSamples = 24;
constexpr float kThinBorder = 0.7F;
constexpr float kThinFray = 0.5F;
constexpr float kShadowFade = 0.1F; // cloud_shadow.slang's

[[nodiscard]] glm::vec3 vec3(const float (&values)[3]) noexcept {
    return {values[0], values[1], values[2]};
}

[[nodiscard]] float saturate(float value) noexcept {
    return std::clamp(value, 0.0F, 1.0F);
}

[[nodiscard]] float remap(float value, float low, float high) noexcept {
    return saturate((value - low) / std::max(high - low, 1e-4F));
}

[[nodiscard]] std::uint32_t wrap(int cell, std::uint32_t period) noexcept {
    const int p = static_cast<int>(period);
    return static_cast<std::uint32_t>(((cell % p) + p) % p);
}

[[nodiscard]] std::uint32_t hash(const glm::ivec3& cell, std::uint32_t period,
                                 std::uint32_t seed) noexcept {
    std::uint32_t h = (wrap(cell.x, period) * 0x8da6b343U) + (wrap(cell.y, period) * 0xd8163841U) +
                      (wrap(cell.z, period) * 0xcb1ab31fU) + (seed * 0x9e3779b9U);
    h ^= h >> 16U;
    h *= 0x7feb352dU;
    h ^= h >> 15U;
    h *= 0x846ca68bU;
    h ^= h >> 16U;
    return h;
}

// The dot product of `offset` with one of the twelve edge directions of a cube.
[[nodiscard]] float gradient(std::uint32_t hashed, const glm::vec3& offset) noexcept {
    const std::uint32_t h = hashed & 15U;
    const float u = h < 8U ? offset.x : offset.y;
    float v = offset.z;
    if (h < 4U) {
        v = offset.y;
    } else if (h == 12U || h == 14U) {
        v = offset.x;
    }
    return ((h & 1U) != 0U ? -u : u) + ((h & 2U) != 0U ? -v : v);
}

[[nodiscard]] float perlin(const glm::vec3& p, std::uint32_t period, std::uint32_t seed) noexcept {
    const glm::vec3 base = glm::floor(p);
    const glm::vec3 f = p - base;
    const glm::ivec3 cell(base);
    const glm::vec3 t = f * f * f * (f * (f * 6.0F - 15.0F) + 10.0F);
    std::array<float, 8> corners{};
    for (int i = 0; i < 8; ++i) {
        const glm::ivec3 corner(i % 2, (i / 2) % 2, i / 4);
        corners[static_cast<std::size_t>(i)] =
            gradient(hash(cell + corner, period, seed), f - glm::vec3(corner));
    }
    const float near_z =
        glm::mix(glm::mix(corners[0], corners[1], t.x), glm::mix(corners[2], corners[3], t.x), t.y);
    const float far_z =
        glm::mix(glm::mix(corners[4], corners[5], t.x), glm::mix(corners[6], corners[7], t.x), t.y);
    return glm::mix(near_z, far_z, t.z);
}

[[nodiscard]] float worley(const glm::vec3& p, std::uint32_t period, std::uint32_t seed) noexcept {
    const glm::vec3 base = glm::floor(p);
    const glm::vec3 f = p - base;
    const glm::ivec3 cell(base);
    float nearest = 1.0F; // squared
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                const glm::ivec3 step(x, y, z);
                const std::uint32_t h = hash(cell + step, period, seed);
                const glm::vec3 point =
                    glm::vec3(h & 1023U, (h >> 10U) & 1023U, (h >> 20U) & 1023U) / 1023.0F;
                const glm::vec3 offset = glm::vec3(step) + point - f;
                nearest = std::min(nearest, glm::dot(offset, offset));
            }
        }
    }
    return 1.0F - std::sqrt(nearest);
}

[[nodiscard]] float octave(float (*noise)(const glm::vec3&, std::uint32_t, std::uint32_t) noexcept,
                           const glm::vec3& p, std::uint32_t period, std::uint32_t seed) noexcept {
    return noise(p * static_cast<float>(period), period, seed);
}

// The weighted sum of a cellular noise and its two finer octaves.
[[nodiscard]] float cells_of(const glm::vec3& octaves) noexcept {
    return glm::dot(octaves, glm::vec3(0.625F, 0.25F, 0.125F));
}

[[nodiscard]] float worley_octaves(const glm::vec3& p, std::uint32_t period,
                                   std::uint32_t seed) noexcept {
    return cells_of({octave(worley, p, period, seed), octave(worley, p, period * 2, seed + 1),
                     octave(worley, p, period * 4, seed + 2)});
}

[[nodiscard]] float perlin_octaves(const glm::vec3& p, std::uint32_t period,
                                   std::uint32_t seed) noexcept {
    const float sum = octave(perlin, p, period, seed) +
                      (octave(perlin, p, period * 2, seed + 1) * 0.5F) +
                      (octave(perlin, p, period * 4, seed + 2) * 0.25F);
    return saturate(0.5F + (0.5F * sum));
}

// The noise of a map texel, spread so that a part `u` of the map lies below about u.
[[nodiscard]] float map_noise(const glm::vec2& p, std::uint32_t period,
                              std::uint32_t seed) noexcept {
    const glm::vec3 point(p, 0.0F);
    const float sum = octave(perlin, point, period, seed) +
                      (octave(perlin, point, period * 2, seed + 1) * 0.5F) +
                      (octave(perlin, point, period * 4, seed + 2) * 0.25F) +
                      (octave(perlin, point, period * 8, seed + 3) * 0.125F);
    return 1.0F / (1.0F + std::exp(-kMapSpread * sum));
}

[[nodiscard]] float map_density(float noise, float coverage) noexcept {
    const float border = std::max(std::min(kMapBorder, coverage), 1e-4F);
    return saturate((noise - 1.0F + (coverage * (1.0F + border))) / border);
}

[[nodiscard]] float carve_shape(float amount, const glm::vec4& shape) noexcept {
    const float cells = cells_of({shape.y, shape.z, shape.w});
    const float noise = remap(remap(shape.x, cells - 1.0F, 1.0F), kShapeRange.x, kShapeRange.y);
    return remap(amount, (1.0F - noise) * kShapeCarve, 1.0F);
}

[[nodiscard]] float carve_detail(float amount, const glm::vec4& detail, float h) noexcept {
    const float cells = remap(cells_of(glm::vec3(detail)), kDetailRange.x, kDetailRange.y);
    const float carve = glm::mix(cells, 1.0F - cells, saturate(h * 8.0F)) * kDetailCarve;
    return remap(amount, carve * (1.0F - amount), 1.0F);
}

// A linear lookup at `uvw` of a repeating image of `size` texels per side, whose texel at a point
// is `texel` in 8 bits per channel. One slice deep when `flat`.
template <typename Texel>
[[nodiscard]] glm::vec4 sample_repeating(const glm::vec3& uvw, std::uint32_t size, bool flat,
                                         const Texel& texel) {
    const auto extent = static_cast<float>(size);
    const glm::vec3 at = (glm::fract(uvw) * extent) - 0.5F;
    const glm::vec3 base = glm::floor(at);
    const glm::vec3 f = at - base;
    glm::vec4 sum(0.0F);
    for (int i = 0; i < (flat ? 4 : 8); ++i) {
        const glm::ivec3 corner(i % 2, (i / 2) % 2, i / 4);
        const glm::ivec3 cell = glm::ivec3(base) + corner;
        const glm::vec3 centre =
            (glm::vec3(wrap(cell.x, size), wrap(cell.y, size), wrap(cell.z, size)) + 0.5F) / extent;
        const glm::vec3 weight = glm::mix(1.0F - f, f, glm::vec3(corner));
        sum += glm::round(glm::clamp(texel(centre), 0.0F, 1.0F) * 255.0F) / 255.0F *
               (weight.x * weight.y * (flat ? 1.0F : weight.z));
    }
    return sum;
}

// The two distances at which a ray meets the sphere `height` above the planet.
[[nodiscard]] std::optional<glm::vec2> shell_hits(float camera_height, float rise, float height,
                                                  float radius) noexcept {
    const float b = (radius + camera_height) * rise;
    const float c = (camera_height - height) * ((2.0F * radius) + camera_height + height);
    const float discriminant = (b * b) - c;
    if (discriminant < 0.0F) {
        return std::nullopt;
    }
    const float q = -(b + std::copysign(std::sqrt(discriminant), b));
    if (q == 0.0F) {
        return glm::vec2(0.0F);
    }
    return glm::vec2(std::min(q, c / q), std::max(q, c / q));
}

[[nodiscard]] const char* layer_error(const CloudLayerSettings& layer) noexcept {
    const auto part = [](float value) { return value >= 0.0F && value <= 1.0F; };
    if (!part(layer.coverage)) {
        return "a cloud coverage is outside [0, 1]";
    }
    if (!part(layer.kind)) {
        return "a cloud kind is outside [0, 1]";
    }
    if (!core::is_finite(layer.base_height)) {
        return "a cloud base height is not finite";
    }
    if (!core::is_finite(layer.thickness) || layer.thickness <= 0.0F) {
        return "a cloud thickness is not a finite number > 0";
    }
    return nullptr;
}

} // namespace

const char* cloud_settings_error(const CloudSettings& settings) noexcept {
    for (const CloudLayerSettings& layer : {settings.low, settings.high}) {
        if (const char* error = layer_error(layer); error != nullptr) {
            return error;
        }
    }
    if (!(settings.thin_coverage >= 0.0F && settings.thin_coverage <= 1.0F)) {
        return "the thin clouds' coverage is outside [0, 1]";
    }
    if (!core::is_finite(settings.density) || settings.density < 0.0F) {
        return "the cloud density is not a finite number >= 0";
    }
    if (!core::is_finite(settings.wind)) {
        return "the wind of the clouds is not finite";
    }
    return nullptr;
}

bool has_deep_clouds(const CloudSettings& settings) noexcept {
    return settings.density > 0.0F &&
           (settings.low.coverage > 0.0F || settings.high.coverage > 0.0F);
}

bool has_clouds(const CloudSettings& settings) noexcept {
    return has_deep_clouds(settings) || settings.thin_coverage > 0.0F;
}

bool clouds_within(const CloudSettings& settings, float height, float distance) noexcept {
    const auto near = [&](const CloudLayerSettings& layer) {
        return layer.coverage > 0.0F && height + distance > layer.base_height &&
               height - distance < layer.base_height + (layer.thickness * cloud_top(layer.kind));
    };
    return settings.density > 0.0F && (near(settings.low) || near(settings.high));
}

CloudParams make_cloud_params(const CloudSettings& settings, const glm::dvec3& drift) noexcept {
    CloudParams params{};
    int i = 0;
    for (const CloudLayerSettings& layer : {settings.low, settings.high}) {
        params.base_height[i] = layer.base_height;
        params.inverse_thickness[i] = 1.0F / layer.thickness;
        params.kind[i] = layer.kind;
        params.coverage[i] = layer.coverage;
        ++i;
    }
    for (int axis = 0; axis < 3; ++axis) {
        params.drift[axis] = static_cast<float>(drift[axis]);
    }
    params.density = settings.density;
    params.thin_coverage = settings.thin_coverage;
    params.flags = kCloudFlagHasClouds;
    return params;
}

glm::dvec3 cloud_drift_after(const glm::dvec3& drift, const glm::vec3& wind,
                             double seconds) noexcept {
    if (!core::is_finite(seconds) || seconds <= 0.0) {
        return drift;
    }
    constexpr double kExtent = kCloudMapExtent;
    const glm::dvec3 moved = drift + (glm::dvec3(wind) * seconds);
    return moved - (kExtent * glm::floor(moved / kExtent));
}

namespace {

// The part of the light along `toward_sun` that a layer lets through, on average.
[[nodiscard]] float layer_transmittance(const CloudLayerSettings& layer, float density,
                                        float rise) noexcept {
    // Its clouds are this dense on average, as a part of their heart.
    constexpr float kMeanDensity = 0.35F;
    const float depth =
        density * kMeanDensity * layer.thickness * cloud_top(layer.kind) / std::max(rise, 0.05F);
    return 1.0F - (layer.coverage * (1.0F - std::exp(-depth)));
}

} // namespace

CloudShadowParams make_cloud_shadow_params(const CloudSettings& settings,
                                           const glm::vec3& camera_position,
                                           const glm::vec3& toward_sun,
                                           std::uint32_t size) noexcept {
    CloudShadowParams params{};
    params.open = layer_transmittance(settings.low, settings.density, toward_sun.y) *
                  layer_transmittance(settings.high, settings.density, toward_sun.y);
    params.cover = glm::smoothstep(
        0.4F, 0.9F, 1.0F - ((1.0F - settings.low.coverage) * (1.0F - settings.high.coverage)));
    params.ceiling =
        settings.low.coverage > 0.0F ? settings.low.base_height : settings.high.base_height;
    if (!(toward_sun.y > 0.0F) || size == 0) {
        return params;
    }
    // Any axis across the light will do, as long as it stays while the sun does.
    const glm::vec3 aside =
        std::abs(toward_sun.x) < 0.9F ? glm::vec3(1.0F, 0.0F, 0.0F) : glm::vec3(0.0F, 0.0F, 1.0F);
    const glm::vec3 right = glm::normalize(glm::cross(aside, toward_sun));
    const glm::vec3 up = glm::cross(toward_sun, right);
    const double texel = double{kCloudShadowExtent} / size;
    const auto from_texel = [&](const glm::vec3& axis) {
        const double along = glm::dot(glm::dvec3(camera_position), glm::dvec3(axis));
        return static_cast<float>((along - (std::round(along / texel) * texel)) /
                                  double{kCloudShadowExtent});
    };
    for (int axis = 0; axis < 3; ++axis) {
        params.origin[axis] = camera_position[axis];
        params.right[axis] = right[axis];
        params.up[axis] = up[axis];
        params.toward_sun[axis] = toward_sun[axis];
    }
    params.inverse_extent = 1.0F / kCloudShadowExtent;
    params.centre_offset[0] = from_texel(right);
    params.centre_offset[1] = from_texel(up);
    return params;
}

glm::vec2 cloud_shadow_uv(const CloudShadowParams& params, const glm::vec3& position) noexcept {
    const glm::vec3 offset = position - vec3(params.origin);
    return (glm::vec2(glm::dot(offset, vec3(params.right)), glm::dot(offset, vec3(params.up))) *
            params.inverse_extent) +
           glm::vec2(params.centre_offset[0], params.centre_offset[1]) + 0.5F;
}

float cloud_shadow_visibility(const CloudShadowParams& params, const glm::vec3& texel,
                              const glm::vec3& position) noexcept {
    if ((params.flags & kCloudShadowReadable) == 0U) {
        return 1.0F;
    }
    const glm::vec2 from_centre = glm::abs(cloud_shadow_uv(params, position) - 0.5F);
    const float border = std::max(from_centre.x, from_centre.y) * 2.0F;
    const float inside = saturate((1.0F - border) / kShadowFade);
    float visibility = 1.0F;
    if (const float hidden = texel.x; hidden > 0.0F) {
        const float depth =
            -glm::dot(position - vec3(params.origin), vec3(params.toward_sun)) * 0.001F;
        const float half_length = std::max(texel.z / hidden, 0.001F);
        visibility -=
            hidden * saturate(0.5F + ((depth - (texel.y / hidden)) / (2.0F * half_length)));
    }
    return glm::mix(params.open, visibility, inside);
}

float cloud_ray_jitter(std::uint64_t frame) noexcept {
    constexpr double kGoldenRatio = 0.6180339887498949;
    const double turns = static_cast<double>(frame) * kGoldenRatio;
    return static_cast<float>(turns - std::floor(turns));
}

bool cloud_history_usable(const std::optional<CloudHistoryKey>& previous,
                          const CloudHistoryKey& current, bool reset_requested) noexcept {
    return !reset_requested && previous.has_value() && previous->ev100 == current.ev100 &&
           previous->width == current.width && previous->height == current.height &&
           glm::distance(current.camera_position, previous->camera_position) <=
               kCloudHistoryCutDistance &&
           glm::dot(current.camera_forward, previous->camera_forward) >= kCloudHistoryCutCosine;
}

glm::vec4 cloud_shape_texel(const glm::vec3& p) noexcept {
    const float cells = worley_octaves(p, 4, 11);
    const float smooth = perlin_octaves(p, 4, 17);
    return {cells + (smooth * (1.0F - cells)), cells, worley_octaves(p, 8, 23),
            octave(worley, p, 32, 29)};
}

glm::vec4 cloud_detail_texel(const glm::vec3& p) noexcept {
    return {octave(worley, p, 2, 31), octave(worley, p, 4, 37), octave(worley, p, 8, 41), 1.0F};
}

glm::vec2 cloud_map_texel(const glm::vec2& p, const glm::vec2& coverage) noexcept {
    return {map_density(map_noise(p, 9, 43), coverage.x),
            map_density(map_noise(p, 16, 53), coverage.y)};
}

glm::vec2 cloud_thin_texel(const glm::vec2& p) noexcept {
    const float turn = octave(perlin, {p, 0.0F}, 2, 61) * kThinTurn;
    const glm::vec2 along(std::cos(turn), std::sin(turn));
    float sum = 0.0F;
    for (int i = 0; i < kThinSamples; ++i) {
        const float part = ((static_cast<float>(i) + 0.5F) / kThinSamples) - 0.5F;
        const glm::vec3 there(p + (along * (part * kThinStreak)), 0.0F);
        sum += octave(perlin, there, 14, 67) + (octave(perlin, there, 36, 71) * 0.8F) +
               (octave(perlin, there, 88, 73) * 0.6F);
    }
    return {map_noise(p, 5, 59), saturate(0.5F + (sum * (kThinContrast / kThinSamples)))};
}

float cloud_thin_depth(const glm::vec2& texel, float coverage) noexcept {
    const float noise = saturate(texel.x + ((texel.y - 0.5F) * kThinFray));
    const float amount = saturate((noise - 1.0F + (coverage * (1.0F + kThinBorder))) / kThinBorder);
    return kThinDepth * amount * amount * glm::mix(0.3F, 1.0F, texel.y);
}

float cloud_top(float kind) noexcept {
    return kind < 0.5F ? glm::mix(0.25F, 0.65F, kind * 2.0F)
                       : glm::mix(0.65F, 1.0F, (kind * 2.0F) - 1.0F);
}

float cloud_profile(float kind, float h) noexcept {
    const float r = h / cloud_top(kind);
    if (!(r > 0.0F && r < 1.0F)) {
        return 0.0F;
    }
    return saturate(r * 8.0F) * (1.0F - (r * r));
}

float cloud_extinction(const CloudParams& params, const glm::vec3& position,
                       float altitude) noexcept {
    const glm::vec3 drift(params.drift[0], params.drift[1], params.drift[2]);
    const glm::vec3 p = glm::vec3(position.x, altitude, position.z) - drift;
    const glm::vec2 coverage(params.coverage[0], params.coverage[1]);
    const glm::vec4 map = sample_repeating(
        {glm::vec2(p.x, p.z) / kCloudMapExtent, 0.0F}, kCloudMapSize, true,
        [&](const glm::vec3& centre) {
            return glm::vec4(cloud_map_texel(glm::vec2(centre), coverage), 0.0F, 1.0F);
        });
    glm::vec2 heights(0.0F);
    glm::vec2 amounts(0.0F);
    for (int i = 0; i < 2; ++i) {
        heights[i] = (altitude - params.base_height[i]) * params.inverse_thickness[i];
        amounts[i] = map[i] * cloud_profile(params.kind[i], heights[i]);
    }
    if (std::max(amounts.x, amounts.y) <= 0.0F) {
        return 0.0F;
    }
    const glm::vec4 shape =
        sample_repeating(p / kCloudShapeExtent, kCloudShapeSize, false,
                         [](const glm::vec3& centre) { return cloud_shape_texel(centre); });
    const auto detail_at = [](const glm::vec3& at) {
        return sample_repeating(at, kCloudDetailSize, false,
                                [](const glm::vec3& centre) { return cloud_detail_texel(centre); });
    };
    const glm::vec3 at = p / kCloudDetailExtent;
    const glm::vec4 detail = glm::mix(detail_at(at), detail_at(at * kFineScale), kFineWeight);
    float sum = 0.0F;
    for (int i = 0; i < 2; ++i) {
        if (const float carved = carve_shape(amounts[i], shape); carved > 0.0F) {
            sum += saturate(carve_detail(carved, detail, heights[i]) * kEdgeSharpness);
        }
    }
    return std::min(sum, 1.0F) * params.density;
}

float cloud_altitude(const glm::vec3& offset, float camera_height, float radius) noexcept {
    const float y = camera_height + offset.y;
    const float flat = (offset.x * offset.x) + (offset.z * offset.z);
    return (flat + (y * (y + (2.0F * radius)))) /
           (std::sqrt(flat + ((radius + y) * (radius + y))) + radius);
}

glm::vec2 cloud_layer_span(float camera_height, float rise, float low, float high,
                           float radius) noexcept {
    const std::optional<glm::vec2> outer = shell_hits(camera_height, rise, high, radius);
    if (!outer.has_value() || outer->y <= 0.0F) {
        return glm::vec2(0.0F);
    }
    const std::optional<glm::vec2> inner = shell_hits(camera_height, rise, low, radius);
    if (camera_height < low) {
        return {std::max(inner.has_value() ? inner->y : 0.0F, 0.0F), outer->y};
    }
    return {std::max(outer->x, 0.0F), inner.has_value() && inner->x > 0.0F ? inner->x : outer->y};
}

glm::vec2 cloud_rising_span(float height, float rise, float low, float high,
                            float radius) noexcept {
    const std::optional<glm::vec2> outer = shell_hits(height, rise, high, radius);
    if (!outer.has_value()) {
        return glm::vec2(0.0F);
    }
    const std::optional<glm::vec2> inner = shell_hits(height, rise, low, radius);
    return {inner.has_value() ? inner->y : 0.5F * (outer->x + outer->y), outer->y};
}

} // namespace aurore::lighting
