#include <aurore/core/math.hpp>
#include <aurore/scene_renderer/grass_logic.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

namespace aurore::scene_renderer {

namespace {

constexpr float kMaxSample = 65535.0F;
// The largest density a grass input may ask for (world::kMaxGrassDensity, blades per m²).
constexpr float kMaxDensity = 400.0F;
// Terrains larger than this many samples per side are refused (the buffer's 32-bit offsets).
constexpr std::uint32_t kMaxSampleCount = 8193;
constexpr std::uint32_t kAlignment = 256;
// World cell indices stay within +-2^30 (the shader's int range with room to add counts).
constexpr float kCellLimit = 1073741824.0F;

bool positive(float value) noexcept {
    return std::isfinite(value) && value > 0.0F;
}

std::uint32_t align_up(std::uint64_t value, std::uint32_t alignment) noexcept {
    return static_cast<std::uint32_t>((value + alignment - 1) / alignment * alignment);
}

float saturate(float value) noexcept {
    return std::clamp(value, 0.0F, 1.0F);
}

// One round of the PCG hash (Jarzynski and Olano 2020), as wind.slang's.
std::uint32_t pcg_hash(std::uint32_t value) noexcept {
    const std::uint32_t state = (value * 747796405U) + 2891336453U;
    const std::uint32_t word = ((state >> ((state >> 28U) + 4U)) ^ state) * 277803737U;
    return (word >> 22U) ^ word;
}

float unit(std::uint32_t hash) noexcept {
    return static_cast<float>(hash >> 8U) * (1.0F / 16777216.0F);
}

std::uint32_t unorm8(float value) noexcept {
    return static_cast<std::uint32_t>(std::lround(saturate(value) * 255.0F));
}

std::uint32_t snorm16(float value) noexcept {
    const auto scaled =
        static_cast<std::int32_t>(std::lround(std::clamp(value, -1.0F, 1.0F) * 32767.0F));
    return static_cast<std::uint32_t>(scaled) & 0xFFFFU;
}

float from_snorm16(std::uint32_t bits) noexcept {
    const auto signed_bits = static_cast<std::int16_t>(static_cast<std::uint16_t>(bits & 0xFFFFU));
    return std::max(static_cast<float>(signed_bits) / 32767.0F, -1.0F);
}

std::int32_t cell_index(float coordinate, float cell_size) noexcept {
    return static_cast<std::int32_t>(
        std::clamp(std::floor(coordinate / cell_size), -kCellLimit, kCellLimit));
}

float lerp(float a, float b, float t) noexcept {
    return a + ((b - a) * t);
}

core::Mat4 column_major(const gpu_layouts::VegetationView& view) noexcept {
    core::Mat4 matrix{};
    static_assert(sizeof(matrix) == sizeof(view.columns));
    std::memcpy(&matrix, view.columns, sizeof(view.columns));
    return matrix;
}

} // namespace

std::string grass_input_error(const GrassInput& input) {
    const std::uint32_t n = input.sample_count;
    if (n < 2 || n > kMaxSampleCount) {
        return "the terrain has " + std::to_string(n) + " samples per side (2 to " +
               std::to_string(kMaxSampleCount) + ")";
    }
    const std::size_t samples = std::size_t{n} * n;
    if (input.heights.size() != samples) {
        return "the terrain's heights do not match its sample count";
    }
    if (!input.weights.empty() && input.weights.size() != samples * 4) {
        return "the terrain's weights do not match its sample count";
    }
    if (!positive(input.spacing) || !positive(input.height_scale) ||
        !core::is_finite(input.translation)) {
        return "the terrain's spacing, height scale or position is not usable";
    }
    float largest = 0.0F;
    for (const float density : input.layer_density) {
        if (!std::isfinite(density) || density < 0.0F || density > kMaxDensity) {
            return "a grass density is outside [0, 400] blades per m²";
        }
        largest = std::max(largest, density);
    }
    if (!(largest > 0.0F)) {
        return "every grass density is 0";
    }
    if (!positive(input.height_min) || !std::isfinite(input.height_max) ||
        input.height_max < input.height_min || !positive(input.width_min) ||
        !std::isfinite(input.width_max) || input.width_max < input.width_min) {
        return "the grass blade ranges are not 0 < min <= max";
    }
    if (!std::isfinite(input.color_variation) || !positive(input.draw_distance)) {
        return "the grass colour variation or draw distance is not usable";
    }
    if (input.bindless_texture_index == kNoTexture) {
        return "the grass has no texture to sample (the white texture of its material)";
    }
    if (input.pushers.size() > kMaxGrassPushers) {
        return "more than " + std::to_string(kMaxGrassPushers) + " grass pushers";
    }
    return {};
}

float grass_cell_size(const GrassInput& input) noexcept {
    const float largest = *std::ranges::max_element(input.layer_density);
    const float density_cell = 1.0F / std::sqrt(largest);
    const float grid_cell = 2.0F * input.draw_distance / static_cast<float>(kMaxGrassGridSide);
    return std::max(density_cell, grid_cell);
}

GrassGrid grass_grid(const GrassInput& input, float cell_size,
                     core::Vec3 camera_position) noexcept {
    GrassGrid grid{};
    if (!positive(cell_size) || !core::is_finite(camera_position)) {
        return grid;
    }
    const float half = static_cast<float>(input.sample_count - 1) * input.spacing * 0.5F;
    const float low_x =
        std::max(camera_position.x - input.draw_distance, input.translation.x - half);
    const float high_x =
        std::min(camera_position.x + input.draw_distance, input.translation.x + half);
    const float low_z =
        std::max(camera_position.z - input.draw_distance, input.translation.z - half);
    const float high_z =
        std::min(camera_position.z + input.draw_distance, input.translation.z + half);
    if (!(low_x <= high_x) || !(low_z <= high_z)) {
        return grid;
    }
    grid.origin_x = cell_index(low_x, cell_size);
    grid.origin_z = cell_index(low_z, cell_size);
    const std::int32_t end_x = cell_index(high_x, cell_size);
    const std::int32_t end_z = cell_index(high_z, cell_size);
    constexpr std::int64_t kLargest = std::int64_t{kMaxGrassGridSide} + 1;
    grid.count_x = static_cast<std::uint32_t>(
        std::min<std::int64_t>(std::int64_t{end_x} - grid.origin_x + 1, kLargest));
    grid.count_z = static_cast<std::uint32_t>(
        std::min<std::int64_t>(std::int64_t{end_z} - grid.origin_z + 1, kLargest));
    return grid;
}

GrassBufferLayout build_grass_buffer(const GrassInput& input) {
    GrassBufferLayout layout{};
    const std::size_t samples = std::size_t{input.sample_count} * input.sample_count;
    layout.args_offset = 0;
    layout.heights_offset = kAlignment;
    const std::uint64_t height_words = (samples + 1) / 2;
    layout.weights_offset = align_up(layout.heights_offset + (height_words * 4), 16);
    layout.output_offset =
        align_up(layout.weights_offset + (std::uint64_t{samples} * 4), kAlignment);
    layout.total_size =
        layout.output_offset + (std::uint64_t{kMaxGrassBlades} * sizeof(GrassBlade));
    layout.initial_bytes.assign(layout.output_offset, std::byte{0});
    std::byte* bytes = layout.initial_bytes.data();
    for (std::size_t i = 0; i < samples; ++i) {
        // Two uint16 per little-endian word, the even sample in the low half.
        std::memcpy(bytes + layout.heights_offset + (i * 2), &input.heights[i], 2);
    }
    for (std::size_t i = 0; i < samples; ++i) {
        // Without weights the terrain shades with its first layer alone, and so grows its grass.
        std::uint8_t rgba[4] = {255, 0, 0, 0};
        if (!input.weights.empty()) {
            std::memcpy(rgba, &input.weights[i * 4], 4);
        }
        std::memcpy(bytes + layout.weights_offset + (i * 4), rgba, 4);
    }
    return layout;
}

void fill_grass_params(VegetationParams& params, const GrassInput& input,
                       const GrassBufferLayout& layout, core::Vec3 camera_position,
                       float shadow_margin) noexcept {
    const float cell = grass_cell_size(input);
    const GrassGrid grid = grass_grid(input, cell, camera_position);
    for (std::size_t layer = 0; layer < 4; ++layer) {
        params.grass_density[layer] = input.layer_density[layer];
    }
    params.grass_blade[0] = input.height_min;
    params.grass_blade[1] = input.height_max;
    params.grass_blade[2] = input.width_min;
    params.grass_blade[3] = input.width_max;
    params.grass_terrain[0] = input.translation.x;
    params.grass_terrain[1] = input.translation.y;
    params.grass_terrain[2] = input.translation.z;
    params.grass_terrain[3] = input.spacing;
    params.grass_view[0] = input.draw_distance;
    params.grass_view[1] = cell;
    params.grass_view[2] = saturate(input.color_variation);
    params.grass_view[3] = input.height_scale;
    params.grass_grid[0] = grid.origin_x;
    params.grass_grid[1] = grid.origin_z;
    params.grass_grid[2] = static_cast<std::int32_t>(grid.count_x);
    params.grass_grid[3] = static_cast<std::int32_t>(grid.count_z);
    params.grass_sample_count = input.sample_count;
    params.grass_heights_offset = layout.heights_offset;
    params.grass_weights_offset = layout.weights_offset;
    params.grass_output_offset = layout.output_offset;
    params.grass_args_offset = layout.args_offset;
    params.grass_capacity = kMaxGrassBlades;
    params.grass_max_density = *std::ranges::max_element(input.layer_density);
    const auto count =
        static_cast<std::uint32_t>(std::min<std::size_t>(input.pushers.size(), kMaxGrassPushers));
    params.grass_pusher_count = count;
    for (std::uint32_t i = 0; i < kMaxGrassPushers; ++i) {
        const GrassPusher pusher = i < count ? input.pushers[i] : GrassPusher{};
        params.grass_pushers[i][0] = pusher.x;
        params.grass_pushers[i][1] = pusher.z;
        params.grass_pushers[i][2] = pusher.radius;
        params.grass_pushers[i][3] = saturate(pusher.strength);
    }
    params.grass_shadow_margin =
        std::isfinite(shadow_margin) ? std::max(shadow_margin, 0.0F) : 0.0F;
    params.flags |= kVegetationFlagGrass;
}

float grass_shadow_margin(float height_max, core::Vec3 sun_direction) noexcept {
    const float length = glm::length(sun_direction);
    if (!std::isfinite(height_max) || !std::isfinite(length) || !(height_max > 0.0F) ||
        !(length > 0.0F)) {
        return 0.0F;
    }
    // The sine of the sun's elevation: the light travels down toward the ground.
    const float elevation_sine = -sun_direction.y / length;
    if (!(elevation_sine > 0.0F)) {
        return 0.0F;
    }
    const float cosine = std::sqrt(std::max(1.0F - (elevation_sine * elevation_sine), 0.0F));
    return std::min(height_max * cosine / elevation_sine, kGrassMaxShadowMargin);
}

float grass_thinning(float distance, float draw_distance) noexcept {
    if (!positive(draw_distance) || std::isnan(distance)) {
        return 0.0F;
    }
    const float start = draw_distance * kGrassThinStart;
    if (distance <= start) {
        return 1.0F;
    }
    if (distance >= draw_distance) {
        return 0.0F;
    }
    return (draw_distance - distance) / (draw_distance - start);
}

std::optional<GrassGround> grass_ground(const VegetationParams& params,
                                        std::span<const std::uint16_t> heights,
                                        std::span<const std::uint8_t> weights, float x,
                                        float z) noexcept {
    const std::uint32_t n = params.grass_sample_count;
    const float spacing = params.grass_terrain[3];
    if (n < 2 || heights.size() != std::size_t{n} * n || !positive(spacing) || !std::isfinite(x) ||
        !std::isfinite(z)) {
        return std::nullopt;
    }
    const float half = static_cast<float>(n - 1) * spacing * 0.5F;
    const float last = static_cast<float>(n - 1);
    const float sx = (x - params.grass_terrain[0] + half) / spacing;
    const float sz = (z - params.grass_terrain[2] + half) / spacing;
    if (sx < 0.0F || sz < 0.0F || sx > last || sz > last) {
        return std::nullopt;
    }
    const std::uint32_t i = std::min(static_cast<std::uint32_t>(sx), n - 2);
    const std::uint32_t j = std::min(static_cast<std::uint32_t>(sz), n - 2);
    const float fx = sx - static_cast<float>(i);
    const float fz = sz - static_cast<float>(j);
    const auto at = [&](std::uint32_t sample_x, std::uint32_t sample_z) {
        return static_cast<float>(heights[(std::size_t{sample_z} * n) + sample_x]);
    };
    const float h00 = at(i, j);
    const float h10 = at(i + 1, j);
    const float h01 = at(i, j + 1);
    const float h11 = at(i + 1, j + 1);
    const bool lower = fx >= fz;
    const float h = lower ? h00 + (fx * (h10 - h00)) + (fz * (h11 - h10))
                          : h00 + (fz * (h01 - h00)) + (fx * (h11 - h01));
    const float to_meters = params.grass_view[3] / kMaxSample;
    const float dx = (lower ? h10 - h00 : h11 - h01) * to_meters / spacing;
    const float dz = (lower ? h11 - h10 : h01 - h00) * to_meters / spacing;
    GrassGround ground;
    ground.height = params.grass_terrain[1] + (h * to_meters);
    ground.normal = glm::normalize(core::Vec3(-dx, 1.0F, -dz));
    if (weights.size() != std::size_t{n} * n * 4) {
        ground.weights = {1.0F, 0.0F, 0.0F, 0.0F};
        return ground;
    }
    const auto weight = [&](std::uint32_t sample_x, std::uint32_t sample_z, std::uint32_t layer) {
        return static_cast<float>(weights[(((std::size_t{sample_z} * n) + sample_x) * 4) + layer]);
    };
    for (std::uint32_t layer = 0; layer < 4; ++layer) {
        const float bottom = lerp(weight(i, j, layer), weight(i + 1, j, layer), fx);
        const float top = lerp(weight(i, j + 1, layer), weight(i + 1, j + 1, layer), fx);
        ground.weights.at(layer) = lerp(bottom, top, fz) / 255.0F;
    }
    return ground;
}

std::optional<GrassBlade> grass_blade(const VegetationParams& params,
                                      std::span<const std::uint16_t> heights,
                                      std::span<const std::uint8_t> weights, std::int32_t cell_x,
                                      std::int32_t cell_z, bool cull) noexcept {
    const float cell = params.grass_view[1];
    if (!positive(cell) || !positive(params.grass_max_density)) {
        return std::nullopt;
    }
    // The cell's hash chain: jitter x, jitter z, keep, thin, height, width, yaw, lean, colour.
    std::uint32_t hash = pcg_hash((static_cast<std::uint32_t>(cell_x) * 0x8DA6B343U) ^
                                  (static_cast<std::uint32_t>(cell_z) * 0xD8163841U) ^ 0x2545F491U);
    std::array<float, 9> random{};
    for (float& value : random) {
        value = unit(hash);
        hash = pcg_hash(hash);
    }
    const float x = (static_cast<float>(cell_x) + random[0]) * cell;
    const float z = (static_cast<float>(cell_z) + random[1]) * cell;
    const std::optional<GrassGround> ground = grass_ground(params, heights, weights, x, z);
    if (!ground.has_value()) {
        return std::nullopt;
    }
    float density = 0.0F;
    for (std::size_t layer = 0; layer < 4; ++layer) {
        density += ground->weights.at(layer) * params.grass_density[layer];
    }
    if (!(random[2] < density / params.grass_max_density)) {
        return std::nullopt;
    }
    const float distance = std::hypot(x - params.camera_position[0], z - params.camera_position[2]);
    const float thinning = grass_thinning(distance, params.grass_view[0]);
    if (!(random[3] < thinning)) {
        return std::nullopt;
    }
    const float shrink = saturate((thinning - random[3]) / std::max(1.0F - random[3], 1.0e-4F) *
                                  kGrassShrinkSharpness);
    GrassBlade blade{};
    blade.position[0] = x;
    blade.position[1] = ground->height;
    blade.position[2] = z;
    blade.height = lerp(params.grass_blade[0], params.grass_blade[1], random[4]) * shrink;
    blade.width = lerp(params.grass_blade[2], params.grass_blade[3], random[5]);
    blade.yaw = random[6] * 2.0F * std::numbers::pi_v<float>;
    blade.normal = pack_grass_normal(ground->normal);
    blade.variation = unorm8(random[7]) | (unorm8(random[8]) << 8U);
    if (cull) {
        const core::Vec3 center{x, ground->height + (blade.height * 0.5F), z};
        const float radius = blade.height + blade.width + params.grass_shadow_margin;
        if (sphere_outside_view(column_major(params.view_projection[0]), center, radius, true)) {
            return std::nullopt;
        }
    }
    return blade;
}

core::Vec3 grass_blade_vertex(const GrassBlade& blade, float t, float side) noexcept {
    const core::Vec3 forward{std::cos(blade.yaw), 0.0F, std::sin(blade.yaw)};
    const core::Vec3 across{-std::sin(blade.yaw), 0.0F, std::cos(blade.yaw)};
    const float lean = (static_cast<float>(blade.variation & 0xFFU) / 255.0F) * kGrassMaxLean;
    const core::Vec3 base{blade.position[0], blade.position[1], blade.position[2]};
    return base + (core::Vec3(0.0F, blade.height * t, 0.0F)) +
           (forward * (lean * blade.height * t * t)) +
           (across * (side * 0.5F * blade.width * (1.0F - t)));
}

core::Vec3 grass_push(core::Vec3 position, core::Vec3 base,
                      std::span<const GrassPusher> pushers) noexcept {
    const core::Vec3 relative = position - base;
    const float height = std::max(relative.y, 0.0F);
    if (pushers.empty() || !(height > 0.0F)) {
        return position;
    }
    float push_x = 0.0F;
    float push_z = 0.0F;
    for (const GrassPusher& pusher : pushers) {
        const float strength = saturate(pusher.strength);
        const float dx = base.x - pusher.x;
        const float dz = base.z - pusher.z;
        const float distance = std::sqrt((dx * dx) + (dz * dz));
        const float radius = std::max(pusher.radius, 0.0F);
        if (!(strength > 0.0F) || !(distance < radius + kGrassPushFalloff)) {
            continue;
        }
        const float weight =
            distance <= radius ? 1.0F : 1.0F - ((distance - radius) / kGrassPushFalloff);
        const bool apart = distance > 1.0e-4F;
        push_x += (apart ? dx / distance : 1.0F) * weight * strength;
        push_z += (apart ? dz / distance : 0.0F) * weight * strength;
    }
    const float length = std::sqrt((push_x * push_x) + (push_z * push_z));
    if (!(length > 0.0F)) {
        return position;
    }
    if (length > 1.0F) {
        push_x /= length;
        push_z /= length;
    }
    const float amount = kGrassPushAmount * height;
    const core::Vec3 moved = relative + core::Vec3(push_x * amount, 0.0F, push_z * amount);
    return base + (glm::normalize(moved) * glm::length(relative));
}

std::uint32_t pack_grass_normal(core::Vec3 normal) noexcept {
    return snorm16(normal.x) | (snorm16(normal.z) << 16U);
}

core::Vec3 unpack_grass_normal(std::uint32_t word) noexcept {
    const float x = from_snorm16(word);
    const float z = from_snorm16(word >> 16U);
    return {x, std::sqrt(std::max(1.0F - (x * x) - (z * z), 0.0F)), z};
}

std::array<float, kGrassBladeVertexCount * 2> grass_blade_vertices() noexcept {
    constexpr float kThird = 1.0F / 3.0F;
    return {0.0F, -1.0F,         0.0F,  1.0F,          kThird, -1.0F, kThird,
            1.0F, 2.0F * kThird, -1.0F, 2.0F * kThird, 1.0F,   1.0F,  0.0F};
}

std::array<std::uint32_t, kGrassBladeIndexCount> grass_blade_indices() noexcept {
    return {0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4, 4, 5, 6};
}

void GrassTrail::record(float x, float z, float radius, double time_seconds) {
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(time_seconds)) {
        return;
    }
    if (has_current_ && time_seconds < current_.time) {
        reset();
    }
    current_ = Sample{.x = x, .z = z, .radius = std::max(radius, 0.0F), .time = time_seconds};
    has_current_ = true;
    if (samples_.empty() || time_seconds - samples_.back().time >= kGrassTrailInterval) {
        samples_.push_back(current_);
        if (samples_.size() > kMaxGrassPushers - 1) {
            samples_.erase(samples_.begin());
        }
    }
}

std::vector<GrassPusher> GrassTrail::pushers(double time_seconds) const {
    std::vector<GrassPusher> out;
    if (!has_current_) {
        return out;
    }
    out.push_back({.x = current_.x, .z = current_.z, .radius = current_.radius, .strength = 1.0F});
    for (auto sample = samples_.rbegin(); sample != samples_.rend(); ++sample) {
        const double age = std::max(time_seconds - sample->time, 0.0);
        const auto strength = static_cast<float>(1.0 - (age / kGrassRecoverySeconds));
        if (strength > 0.0F && out.size() < kMaxGrassPushers) {
            out.push_back(
                {.x = sample->x, .z = sample->z, .radius = sample->radius, .strength = strength});
        }
    }
    return out;
}

void GrassTrail::reset() noexcept {
    samples_.clear();
    has_current_ = false;
    current_ = {};
}

} // namespace aurore::scene_renderer
