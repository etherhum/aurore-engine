#include "terrain_sculpt.hpp"

#include <aurore/ecs/components.hpp>
#include <aurore/scene/terrain.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/geometric.hpp>
#include <utility>

namespace aurore::editor {

namespace {

constexpr float kMaxSample = 65535.0F;
// The march never takes more steps than this, whatever the terrain's proportions.
constexpr std::size_t kMaxMarchSteps = std::size_t{1} << 20U;
constexpr int kBisections = 24;

[[nodiscard]] bool usable(const ecs::Terrain& terrain) noexcept {
    const std::size_t n = terrain.sample_count;
    return n >= 2 && terrain.heights.size() == n * n && std::isfinite(terrain.spacing) &&
           terrain.spacing > 0.0F && std::isfinite(terrain.height_scale) &&
           terrain.height_scale > 0.0F;
}

[[nodiscard]] float half_extent(const ecs::Terrain& terrain) noexcept {
    return static_cast<float>(terrain.sample_count - 1) * terrain.spacing * 0.5F;
}

[[nodiscard]] float clamp_or(float value, float low, float high, float fallback) noexcept {
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}

// The smallest rectangle holding both (either may be empty).
[[nodiscard]] TerrainSampleRect unite(TerrainSampleRect a, TerrainSampleRect b) noexcept {
    if (a.empty()) {
        return b;
    }
    if (b.empty()) {
        return a;
    }
    const std::uint32_t x0 = std::min(a.x, b.x);
    const std::uint32_t z0 = std::min(a.z, b.z);
    const std::uint32_t x1 = std::max(a.x + a.width, b.x + b.width);
    const std::uint32_t z1 = std::max(a.z + a.depth, b.z + b.depth);
    return {.x = x0, .z = z0, .width = x1 - x0, .depth = z1 - z0};
}

} // namespace

SculptSettings clamp_sculpt_settings(SculptSettings settings) noexcept {
    const SculptSettings defaults{};
    if (static_cast<std::size_t>(settings.brush) >= kSculptBrushNames.size()) {
        settings.brush = defaults.brush;
    }
    settings.radius =
        clamp_or(settings.radius, kMinSculptRadius, kMaxSculptRadius, defaults.radius);
    settings.strength =
        clamp_or(settings.strength, kMinSculptStrength, kMaxSculptStrength, defaults.strength);
    settings.falloff = clamp_or(settings.falloff, 0.0F, 1.0F, defaults.falloff);
    if (settings.layer >= ecs::kTerrainLayerCount) {
        settings.layer = defaults.layer;
    }
    return settings;
}

TerrainLayerShares
terrain_layer_shares(const std::array<std::uint8_t, ecs::kTerrainLayerCount>& bytes) noexcept {
    TerrainLayerShares shares{};
    double total = 0.0;
    for (const std::uint8_t byte : bytes) {
        total += byte;
    }
    if (total <= 0.0) {
        shares[0] = 1.0;
        return shares;
    }
    for (std::size_t i = 0; i < shares.size(); ++i) {
        shares[i] = static_cast<double>(bytes[i]) / total;
    }
    return shares;
}

std::array<std::uint8_t, ecs::kTerrainLayerCount>
quantize_terrain_weights(const TerrainLayerShares& shares) noexcept {
    TerrainLayerShares wanted{};
    double total = 0.0;
    for (std::size_t i = 0; i < shares.size(); ++i) {
        wanted[i] = std::isfinite(shares[i]) ? std::max(shares[i], 0.0) : 0.0;
        total += wanted[i];
    }
    std::array<std::uint8_t, ecs::kTerrainLayerCount> bytes{};
    if (!(total > 0.0) || !std::isfinite(total)) {
        bytes[0] = 255;
        return bytes;
    }
    int sum = 0;
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        wanted[i] = wanted[i] / total * 255.0;
        bytes[i] = static_cast<std::uint8_t>(std::min(std::floor(wanted[i]), 255.0));
        sum += bytes[i];
    }
    // Largest remainder (the first layer wins a tie), so the bytes always sum to 255.
    while (sum < 255) {
        std::size_t best = 0;
        double best_fraction = -1.0;
        for (std::size_t i = 0; i < wanted.size(); ++i) {
            const double fraction = wanted[i] - static_cast<double>(bytes[i]);
            if (fraction > best_fraction) {
                best_fraction = fraction;
                best = i;
            }
        }
        ++bytes[best];
        ++sum;
    }
    return bytes;
}

void paint_layer_shares(TerrainLayerShares& shares, std::uint32_t layer, double amount) noexcept {
    if (layer >= shares.size() || !std::isfinite(amount)) {
        return;
    }
    const double a = std::clamp(amount, 0.0, 1.0);
    for (double& share : shares) {
        share *= 1.0 - a;
    }
    shares[layer] += a;
}

float sculpt_falloff_weight(float distance, float radius, float falloff) noexcept {
    if (!std::isfinite(distance) || !(radius > 0.0F) || distance >= radius) {
        return 0.0F;
    }
    const float inner = radius * (1.0F - std::clamp(falloff, 0.0F, 1.0F));
    if (distance <= inner) {
        return 1.0F;
    }
    const float t = (distance - inner) / (radius - inner);
    return 1.0F - (t * t * (3.0F - (2.0F * t)));
}

std::optional<float> terrain_height_at(const ecs::Terrain& terrain, float local_x,
                                       float local_z) noexcept {
    if (!usable(terrain) || !std::isfinite(local_x) || !std::isfinite(local_z)) {
        return std::nullopt;
    }
    const float half = half_extent(terrain);
    const float last = static_cast<float>(terrain.sample_count - 1);
    const float sx = (local_x + half) / terrain.spacing;
    const float sz = (local_z + half) / terrain.spacing;
    if (sx < 0.0F || sz < 0.0F || sx > last || sz > last) {
        return std::nullopt;
    }
    const std::uint32_t cells = terrain.sample_count - 1;
    const std::uint32_t i = std::min(static_cast<std::uint32_t>(sx), cells - 1);
    const std::uint32_t j = std::min(static_cast<std::uint32_t>(sz), cells - 1);
    const float fx = sx - static_cast<float>(i);
    const float fz = sz - static_cast<float>(j);
    const std::size_t n = terrain.sample_count;
    const auto at = [&](std::uint32_t x, std::uint32_t z) {
        return static_cast<float>(terrain.heights[(std::size_t{z} * n) + x]);
    };
    const float h00 = at(i, j);
    const float h10 = at(i + 1, j);
    const float h01 = at(i, j + 1);
    const float h11 = at(i + 1, j + 1);
    // The (x0, z0)-(x1, z1) diagonal splits the cell.
    const float h = fx >= fz ? h00 + (fx * (h10 - h00)) + (fz * (h11 - h10))
                             : h00 + (fz * (h01 - h00)) + (fx * (h11 - h01));
    return h / kMaxSample * terrain.height_scale;
}

std::optional<TerrainHit> raycast_terrain(const ecs::Terrain& terrain, core::Vec3 translation,
                                          core::Vec3 origin, core::Vec3 direction,
                                          float max_distance) noexcept {
    if (!usable(terrain) || !std::isfinite(max_distance) || max_distance <= 0.0F) {
        return std::nullopt;
    }
    const core::Vec3 o = origin - translation;
    for (int a = 0; a < 3; ++a) {
        if (!std::isfinite(o[a]) || !std::isfinite(direction[a])) {
            return std::nullopt;
        }
    }
    const float length = std::sqrt(glm::dot(direction, direction));
    if (!(length > 0.0F) || !std::isfinite(length)) {
        return std::nullopt;
    }
    const core::Vec3 d = direction / length;

    // Clip the ray to the terrain's bounds.
    const float half = half_extent(terrain);
    const core::Vec3 low{-half, 0.0F, -half};
    const core::Vec3 high{half, terrain.height_scale, half};
    float t_min = 0.0F;
    float t_max = max_distance;
    for (int a = 0; a < 3; ++a) {
        if (std::abs(d[a]) < 1e-12F) {
            if (o[a] < low[a] || o[a] > high[a]) {
                return std::nullopt;
            }
            continue;
        }
        float t0 = (low[a] - o[a]) / d[a];
        float t1 = (high[a] - o[a]) / d[a];
        if (t0 > t1) {
            std::swap(t0, t1);
        }
        t_min = std::max(t_min, t0);
        t_max = std::min(t_max, t1);
        if (t_min > t_max) {
            return std::nullopt;
        }
    }

    // Above the surface is positive. Points are clamped into the terrain so rounding at the bounds
    // never loses a sample.
    const float limit = half;
    const auto above = [&](float t) {
        const core::Vec3 p = o + (d * t);
        const float h = terrain_height_at(terrain, std::clamp(p.x, -limit, limit),
                                          std::clamp(p.z, -limit, limit))
                            .value_or(0.0F);
        return p.y - h;
    };
    const float step = terrain.spacing * 0.5F;
    const std::size_t steps = std::min(
        kMaxMarchSteps,
        static_cast<std::size_t>(std::ceil(static_cast<double>(t_max - t_min) / step)) + 1);
    float previous_t = t_min;
    float previous = above(t_min);
    for (std::size_t s = 1; s <= steps; ++s) {
        const float t = std::min(t_min + (static_cast<float>(s) * step), t_max);
        const float current = above(t);
        if (previous >= 0.0F && current < 0.0F) {
            float a = previous_t;
            float b = t;
            for (int k = 0; k < kBisections; ++k) {
                const float mid = (a + b) * 0.5F;
                if (above(mid) >= 0.0F) {
                    a = mid;
                } else {
                    b = mid;
                }
            }
            const float hit_t = (a + b) * 0.5F;
            const core::Vec3 local = o + (d * hit_t);
            const float x = std::clamp(local.x, -limit, limit);
            const float z = std::clamp(local.z, -limit, limit);
            const float y = terrain_height_at(terrain, x, z).value_or(local.y);
            return TerrainHit{.world = translation + core::Vec3{x, y, z},
                              .local = {.x = x, .z = z},
                              .distance = hit_t};
        }
        if (t >= t_max) {
            break;
        }
        previous_t = t;
        previous = current;
    }
    return std::nullopt;
}

TerrainSculptStroke::TerrainSculptStroke(ecs::Entity entity, const ecs::Terrain& terrain,
                                         SculptSettings settings, TerrainPoint start)
    : entity_(entity), sample_count_(terrain.sample_count), spacing_(terrain.spacing),
      height_scale_(terrain.height_scale), settings_(clamp_sculpt_settings(settings)) {
    if (painting()) {
        original_weights_ = terrain.weights;
        shares_.resize(terrain.weights.size());
        for (std::size_t i = 0; i + ecs::kTerrainLayerCount <= terrain.weights.size();
             i += ecs::kTerrainLayerCount) {
            const TerrainLayerShares shares =
                terrain_layer_shares({terrain.weights[i], terrain.weights[i + 1],
                                      terrain.weights[i + 2], terrain.weights[i + 3]});
            for (std::size_t l = 0; l < ecs::kTerrainLayerCount; ++l) {
                shares_[i + l] = static_cast<float>(shares[l]);
            }
        }
        return;
    }
    field_.assign(terrain.heights.begin(), terrain.heights.end());
    original_ = terrain.heights;
    flatten_target_ =
        static_cast<double>(terrain_height_at(terrain, start.x, start.z).value_or(0.0F)) /
        static_cast<double>(terrain.height_scale) * kMaxSample;
}

bool TerrainSculptStroke::matches(const ecs::Terrain& terrain) const noexcept {
    const std::size_t samples = std::size_t{sample_count_} * sample_count_;
    const bool data = painting() ? terrain.weights.size() == original_weights_.size() &&
                                       original_weights_.size() == samples * ecs::kTerrainLayerCount
                                 : terrain.heights.size() == original_.size();
    return !finished_ && terrain.sample_count == sample_count_ && data &&
           terrain.spacing == spacing_ && terrain.height_scale == height_scale_;
}

TerrainSampleRect TerrainSculptStroke::paint_dab(ecs::Terrain& terrain, float cx, float cz,
                                                 std::uint32_t x0, std::uint32_t z0,
                                                 std::uint32_t x1, std::uint32_t z1,
                                                 float seconds) {
    const std::size_t n = sample_count_;
    const double blend =
        1.0 - std::exp(-static_cast<double>(kSculptBlendRate) * settings_.strength * seconds);
    std::uint32_t changed_x0 = sample_count_;
    std::uint32_t changed_z0 = sample_count_;
    std::uint32_t changed_x1 = 0;
    std::uint32_t changed_z1 = 0;
    for (std::uint32_t z = z0; z <= z1; ++z) {
        for (std::uint32_t x = x0; x <= x1; ++x) {
            const float dx = static_cast<float>(x) - cx;
            const float dz = static_cast<float>(z) - cz;
            const float weight = sculpt_falloff_weight(std::sqrt((dx * dx) + (dz * dz)) * spacing_,
                                                       settings_.radius, settings_.falloff);
            if (weight <= 0.0F) {
                continue;
            }
            const std::size_t base = ((std::size_t{z} * n) + x) * ecs::kTerrainLayerCount;
            TerrainLayerShares shares{};
            for (std::size_t l = 0; l < ecs::kTerrainLayerCount; ++l) {
                shares[l] = shares_[base + l];
            }
            paint_layer_shares(shares, settings_.layer, blend * weight);
            const std::array<std::uint8_t, ecs::kTerrainLayerCount> bytes =
                quantize_terrain_weights(shares);
            bool differs = false;
            for (std::size_t l = 0; l < ecs::kTerrainLayerCount; ++l) {
                shares_[base + l] = static_cast<float>(shares[l]);
                differs |= terrain.weights[base + l] != bytes[l];
                terrain.weights[base + l] = bytes[l];
            }
            if (differs) {
                changed_x0 = std::min(changed_x0, x);
                changed_z0 = std::min(changed_z0, z);
                changed_x1 = std::max(changed_x1, x);
                changed_z1 = std::max(changed_z1, z);
            }
        }
    }
    if (changed_x0 > changed_x1) {
        return {};
    }
    return {.x = changed_x0,
            .z = changed_z0,
            .width = changed_x1 - changed_x0 + 1,
            .depth = changed_z1 - changed_z0 + 1};
}

TerrainSampleRect TerrainSculptStroke::dab(ecs::Terrain& terrain, TerrainPoint local,
                                           float seconds) {
    const float half = static_cast<float>(sample_count_ - 1) * spacing_ * 0.5F;
    const float last = static_cast<float>(sample_count_ - 1);
    const float cx = (local.x + half) / spacing_;
    const float cz = (local.z + half) / spacing_;
    const float r = settings_.radius / spacing_;
    if (!std::isfinite(cx) || !std::isfinite(cz) || cx + r < 0.0F || cz + r < 0.0F ||
        cx - r > last || cz - r > last) {
        return {};
    }
    const auto x0 = static_cast<std::uint32_t>(std::max(0.0F, std::ceil(cx - r)));
    const auto z0 = static_cast<std::uint32_t>(std::max(0.0F, std::ceil(cz - r)));
    const auto x1 = static_cast<std::uint32_t>(std::min(last, std::floor(cx + r)));
    const auto z1 = static_cast<std::uint32_t>(std::min(last, std::floor(cz + r)));
    if (x0 > x1 || z0 > z1) {
        return {};
    }
    if (painting()) {
        return paint_dab(terrain, cx, cz, x0, z0, x1, z1, seconds);
    }
    const std::size_t n = sample_count_;

    // Smoothing averages the field as it was before this dab, so the order of samples does not
    // matter.
    if (settings_.brush == SculptBrush::Smooth) {
        scratch_.resize(field_.size());
        const std::uint32_t sx0 = x0 > 0 ? x0 - 1 : x0;
        const std::uint32_t sx1 = std::min<std::uint32_t>(x1 + 1, sample_count_ - 1);
        const std::uint32_t sz0 = z0 > 0 ? z0 - 1 : z0;
        const std::uint32_t sz1 = std::min<std::uint32_t>(z1 + 1, sample_count_ - 1);
        for (std::uint32_t z = sz0; z <= sz1; ++z) {
            const std::size_t row = std::size_t{z} * n;
            std::copy(field_.begin() + static_cast<std::ptrdiff_t>(row + sx0),
                      field_.begin() + static_cast<std::ptrdiff_t>(row + sx1 + 1),
                      scratch_.begin() + static_cast<std::ptrdiff_t>(row + sx0));
        }
    }

    const double raise = static_cast<double>(settings_.strength) * settings_.radius * seconds /
                         height_scale_ * kMaxSample;
    const double blend =
        1.0 - std::exp(-static_cast<double>(kSculptBlendRate) * settings_.strength * seconds);
    std::uint32_t changed_x0 = sample_count_;
    std::uint32_t changed_z0 = sample_count_;
    std::uint32_t changed_x1 = 0;
    std::uint32_t changed_z1 = 0;
    for (std::uint32_t z = z0; z <= z1; ++z) {
        for (std::uint32_t x = x0; x <= x1; ++x) {
            const float dx = static_cast<float>(x) - cx;
            const float dz = static_cast<float>(z) - cz;
            const float weight = sculpt_falloff_weight(std::sqrt((dx * dx) + (dz * dz)) * spacing_,
                                                       settings_.radius, settings_.falloff);
            if (weight <= 0.0F) {
                continue;
            }
            const std::size_t index = (std::size_t{z} * n) + x;
            const double w = weight;
            double value = field_[index];
            switch (settings_.brush) {
            case SculptBrush::Raise:
                value += raise * w;
                break;
            case SculptBrush::Lower:
                value -= raise * w;
                break;
            case SculptBrush::Smooth: {
                double sum = 0.0;
                double count = 0.0;
                for (std::uint32_t nz = z > 0 ? z - 1 : z; nz <= std::min(z + 1, sample_count_ - 1);
                     ++nz) {
                    for (std::uint32_t nx = x > 0 ? x - 1 : x;
                         nx <= std::min(x + 1, sample_count_ - 1); ++nx) {
                        sum += scratch_[(std::size_t{nz} * n) + nx];
                        count += 1.0;
                    }
                }
                value += ((sum / count) - value) * blend * w;
                break;
            }
            case SculptBrush::Flatten:
                value += (flatten_target_ - value) * blend * w;
                break;
            case SculptBrush::Paint: // painted by paint_dab, never here
                break;
            }
            value = std::clamp(value, 0.0, double{kMaxSample});
            field_[index] = value;
            const auto sample = static_cast<std::uint16_t>(std::lround(value));
            if (sample != terrain.heights[index]) {
                terrain.heights[index] = sample;
                changed_x0 = std::min(changed_x0, x);
                changed_z0 = std::min(changed_z0, z);
                changed_x1 = std::max(changed_x1, x);
                changed_z1 = std::max(changed_z1, z);
            }
        }
    }
    if (changed_x0 > changed_x1) {
        return {};
    }
    return {.x = changed_x0,
            .z = changed_z0,
            .width = changed_x1 - changed_x0 + 1,
            .depth = changed_z1 - changed_z0 + 1};
}

TerrainSampleRect TerrainSculptStroke::stroke_to(ecs::Terrain& terrain, TerrainPoint local,
                                                 float seconds) {
    if (!matches(terrain) || !std::isfinite(local.x) || !std::isfinite(local.z)) {
        return {};
    }
    const float time =
        std::isfinite(seconds) ? std::clamp(seconds, 0.0F, kMaxSculptDabSeconds) : 0.0F;
    TerrainSampleRect changed{};
    if (!last_.has_value()) {
        changed = dab(terrain, local, time);
    } else {
        const float dx = local.x - last_->x;
        const float dz = local.z - last_->z;
        const float distance = std::sqrt((dx * dx) + (dz * dz));
        const float spacing = std::max(settings_.radius * kSculptDabSpacing, 1e-3F);
        const auto dabs =
            static_cast<std::uint32_t>(std::clamp(std::ceil(distance / spacing), 1.0F, 4096.0F));
        for (std::uint32_t k = 1; k <= dabs; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(dabs);
            changed =
                unite(changed, dab(terrain, {.x = last_->x + (dx * t), .z = last_->z + (dz * t)},
                                   time / static_cast<float>(dabs)));
        }
    }
    last_ = local;
    dirty_ = unite(dirty_, changed);
    return changed;
}

bool TerrainSculptStroke::finish(const ecs::Terrain& terrain, EditHistory& history) {
    const bool usable_stroke = matches(terrain) && !dirty_.empty();
    finished_ = true;
    if (!usable_stroke) {
        return false;
    }
    const std::size_t n = sample_count_;
    if (painting()) {
        constexpr std::size_t kLayers = ecs::kTerrainLayerCount;
        std::vector<std::uint8_t> before;
        std::vector<std::uint8_t> after;
        before.reserve(dirty_.samples() * kLayers);
        after.reserve(dirty_.samples() * kLayers);
        for (std::uint32_t z = dirty_.z; z < dirty_.z + dirty_.depth; ++z) {
            const std::size_t row = ((std::size_t{z} * n) + dirty_.x) * kLayers;
            const std::size_t bytes = std::size_t{dirty_.width} * kLayers;
            before.insert(before.end(),
                          original_weights_.begin() + static_cast<std::ptrdiff_t>(row),
                          original_weights_.begin() + static_cast<std::ptrdiff_t>(row + bytes));
            after.insert(after.end(), terrain.weights.begin() + static_cast<std::ptrdiff_t>(row),
                         terrain.weights.begin() + static_cast<std::ptrdiff_t>(row + bytes));
        }
        if (before == after) {
            return false;
        }
        history.record_terrain_weights(entity_, sample_count_, dirty_, std::move(before),
                                       std::move(after));
        return true;
    }
    std::vector<std::uint16_t> before;
    std::vector<std::uint16_t> after;
    before.reserve(dirty_.samples());
    after.reserve(dirty_.samples());
    for (std::uint32_t z = dirty_.z; z < dirty_.z + dirty_.depth; ++z) {
        const std::size_t row = (std::size_t{z} * n) + dirty_.x;
        for (std::uint32_t x = 0; x < dirty_.width; ++x) {
            before.push_back(original_[row + x]);
            after.push_back(terrain.heights[row + x]);
        }
    }
    if (before == after) {
        return false;
    }
    history.record_terrain_heights(entity_, sample_count_, dirty_, std::move(before),
                                   std::move(after));
    return true;
}

std::vector<core::Vec3> terrain_brush_ring(const ecs::Terrain& terrain, core::Vec3 translation,
                                           TerrainPoint center, float radius, int segments) {
    std::vector<core::Vec3> ring;
    if (!usable(terrain) || segments < 3 || !std::isfinite(radius) || !std::isfinite(center.x) ||
        !std::isfinite(center.z)) {
        return ring;
    }
    constexpr float kLift = 0.05F; // above the surface, so the outline is not hidden by it
    constexpr float kTau = 6.28318530718F;
    const float half = half_extent(terrain);
    ring.reserve(static_cast<std::size_t>(segments) + 1);
    for (int i = 0; i <= segments; ++i) {
        const float angle = kTau * static_cast<float>(i % segments) / static_cast<float>(segments);
        const float x = std::clamp(center.x + (radius * std::cos(angle)), -half, half);
        const float z = std::clamp(center.z + (radius * std::sin(angle)), -half, half);
        const float y = terrain_height_at(terrain, x, z).value_or(0.0F) + kLift;
        ring.push_back(translation + core::Vec3{x, y, z});
    }
    return ring;
}

TerrainStrokeEnd finish_terrain_stroke(TerrainToolState& state) {
    TerrainStrokeEnd end{};
    if (!state.stroke.has_value()) {
        return end;
    }
    end.ended = true;
    end.entity = state.stroke->entity();
    end.rect = state.stroke->dirty();
    end.settings = state.stroke->settings();
    if (state.stroke_scene != nullptr && state.stroke_history != nullptr) {
        ecs::Registry& registry = state.stroke_scene->registry();
        if (registry.valid(end.entity) && registry.has<ecs::Terrain>(end.entity)) {
            end.recorded =
                state.stroke->finish(registry.get<ecs::Terrain>(end.entity), *state.stroke_history);
        }
    }
    state.stroke.reset();
    state.stroke_scene = nullptr;
    state.stroke_history = nullptr;
    return end;
}

TerrainToolFrame update_terrain_tool(TerrainToolState& state, scene::Scene& scene,
                                     EditHistory& history, const std::optional<CursorRay>& ray,
                                     bool pressed, bool down, float seconds) {
    TerrainToolFrame frame{};
    ecs::Registry& registry = scene.registry();
    const std::optional<ecs::Entity> terrain_entity = scene::colliding_terrain(registry);
    if (terrain_entity.has_value() && ray.has_value()) {
        frame.hover = raycast_terrain(registry.get<ecs::Terrain>(*terrain_entity),
                                      registry.get<ecs::Transform>(*terrain_entity).position,
                                      ray->origin, ray->direction, kTerrainToolRayRange);
    }

    if (state.stroke.has_value()) {
        // The stroke's scene or history may be gone (Play stopped by a failure): it is dropped
        // without touching them.
        if (state.stroke_scene != &scene || state.stroke_history != &history) {
            frame.end = TerrainStrokeEnd{.ended = true,
                                         .entity = state.stroke->entity(),
                                         .rect = state.stroke->dirty(),
                                         .settings = state.stroke->settings()};
            state.stroke.reset();
            state.stroke_scene = nullptr;
            state.stroke_history = nullptr;
            return frame;
        }
        const bool keep = state.active && down && terrain_entity.has_value() &&
                          *terrain_entity == state.stroke->entity();
        if (!keep) {
            frame.end = finish_terrain_stroke(state);
            return frame;
        }
        if (frame.hover.has_value()) {
            frame.changed = !state.stroke
                                 ->stroke_to(registry.get<ecs::Terrain>(*terrain_entity),
                                             frame.hover->local, seconds)
                                 .empty();
        }
        return frame;
    }

    if (state.active && pressed && down && frame.hover.has_value()) {
        ecs::Terrain& terrain = registry.get<ecs::Terrain>(*terrain_entity);
        state.settings = clamp_sculpt_settings(state.settings);
        state.stroke.emplace(*terrain_entity, terrain, state.settings, frame.hover->local);
        state.stroke_scene = &scene;
        state.stroke_history = &history;
        frame.changed = !state.stroke->stroke_to(terrain, frame.hover->local, seconds).empty();
    }
    return frame;
}

} // namespace aurore::editor