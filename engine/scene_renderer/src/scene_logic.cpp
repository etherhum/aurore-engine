#include <aurore/lighting/cluster_config.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/shadows/cascade_math.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iterator>
#include <numbers>
#include <utility>

namespace aurore::scene_renderer {

bool mirrors_winding(const core::Mat4& model) noexcept {
    return glm::determinant(glm::mat3(model)) < 0.0F;
}

WindingVariant winding_variant(const core::Mat4& model) noexcept {
    return mirrors_winding(model) ? WindingVariant::Clockwise : WindingVariant::CounterClockwise;
}

InstanceData make_instance(const Draw& draw) noexcept {
    InstanceData instance{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            instance.model[column * 4 + row] = draw.model[column][row];
        }
    }
    for (std::size_t i = 0; i < draw.color.size(); ++i) {
        instance.color[i] = draw.color[i];
    }
    instance.entity_index = draw.entity_index;
    instance.entity_generation = draw.entity_generation;
    instance.flags = draw.flags;
    instance.reserved = 0;
    return instance;
}

DrawOrder group_draws_by_winding(std::span<const Draw> draws) {
    DrawOrder result;
    result.order.reserve(draws.size());
    for (std::uint32_t i = 0; i < draws.size(); ++i) {
        if (winding_variant(draws[i].model) == WindingVariant::CounterClockwise) {
            result.order.push_back(i);
        }
    }
    result.clockwise_begin = result.order.size();
    for (std::uint32_t i = 0; i < draws.size(); ++i) {
        if (winding_variant(draws[i].model) == WindingVariant::Clockwise) {
            result.order.push_back(i);
        }
    }
    return result;
}

bool is_drawable(const Draw& draw) noexcept {
    return draw.position_buffer.valid() && draw.attribute_buffer.valid() &&
           draw.index_buffer.valid() && draw.index_count > 0;
}

std::size_t lit_variant(const Draw& draw) noexcept {
    const std::size_t winding = winding_variant(draw.model) == WindingVariant::Clockwise ? 4U : 0U;
    return winding + (draw.double_sided ? 2U : 0U) + (draw.alpha_masked ? 1U : 0U);
}

DrawPlan plan_draws(std::span<const Draw> input) {
    DrawPlan plan;
    plan.draws.reserve(input.size());
    plan.instances.reserve(input.size());
    // A stable counting pass per variant: each group keeps the input order.
    std::vector<std::size_t> variants(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        variants[i] = lit_variant(input[i]);
    }
    for (std::size_t variant = 0; variant < kLitVariantCount; ++variant) {
        plan.variant_begin[variant] = plan.draws.size();
        for (std::size_t i = 0; i < input.size(); ++i) {
            if (variants[i] != variant) {
                continue;
            }
            const Draw& draw = input[i];
            if (!is_drawable(draw)) {
                ++plan.skipped;
                continue;
            }
            plan.draws.push_back(draw);
            plan.instances.push_back(make_instance(draw));
        }
    }
    plan.variant_begin[kLitVariantCount] = plan.draws.size();
    plan.clockwise_begin = plan.variant_begin[4];
    return plan;
}

LightSet prepare_lights(std::span<const lighting::LightData> input) {
    constexpr auto kDirectional = static_cast<std::uint32_t>(lighting::LightType::Directional);

    LightSet result;
    result.lights.reserve(1 + input.size());

    // Slot 0: the first directional light, or a zero-intensity placeholder.
    result.lights.emplace_back();
    result.sources.push_back(LightSet::kNoSource);
    for (std::uint32_t i = 0; i < input.size(); ++i) {
        const lighting::LightData& light = input[i];
        if (light.type == kDirectional) {
            if (!result.has_sun) {
                result.lights[0] = light;
                result.sources[0] = i;
                result.has_sun = true;
            } else {
                ++result.ignored_directional;
            }
        }
    }
    if (!result.has_sun) {
        result.lights[0] = lighting::LightData{};
        result.lights[0].type = kDirectional;
        result.lights[0].intensity = 0.0F;
    }

    for (std::uint32_t i = 0; i < input.size(); ++i) {
        const lighting::LightData& light = input[i];
        if (!lighting::is_punctual(light)) {
            continue;
        }
        if (result.lights.size() < lighting::kMaxLights) {
            result.lights.push_back(light);
            result.sources.push_back(i);
        } else {
            ++result.ignored_punctual;
        }
    }
    return result;
}

bool same_sky_lighting(const lighting::AtmosphereParams& built,
                       const lighting::AtmosphereParams& wanted) noexcept {
    constexpr std::uint32_t kLights =
        lighting::kAtmosphereFlagNight | lighting::kAtmosphereFlagMoonIsKey;
    const auto same = [](const float (&a)[3], const float (&b)[3]) {
        return std::ranges::equal(a, b);
    };
    return lighting::same_atmosphere_medium(built, wanted) &&
           (built.flags & kLights) == (wanted.flags & kLights) &&
           same(built.sun_direction, wanted.sun_direction) &&
           same(built.sun_illuminance, wanted.sun_illuminance) &&
           same(built.other_direction, wanted.other_direction) &&
           same(built.other_illuminance, wanted.other_illuminance);
}

namespace {

// The direction and the illuminance of the sun in a record with a night, whichever row it has.
struct SunOfRecord {
    core::Vec3 direction;
    core::Vec3 illuminance;
};

[[nodiscard]] SunOfRecord sun_of(const lighting::AtmosphereParams& sky) noexcept {
    const auto read = [](const float (&v)[3]) { return core::Vec3{v[0], v[1], v[2]}; };
    return (sky.flags & lighting::kAtmosphereFlagMoonIsKey) != 0
               ? SunOfRecord{read(sky.other_direction), read(sky.other_illuminance)}
               : SunOfRecord{read(sky.sun_direction), read(sky.sun_illuminance)};
}

[[nodiscard]] core::Vec3 moon_of(const lighting::AtmosphereParams& sky) noexcept {
    const float (&moon)[3] = (sky.flags & lighting::kAtmosphereFlagMoonIsKey) != 0
                                 ? sky.sun_direction
                                 : sky.other_direction;
    return {moon[0], moon[1], moon[2]};
}

// By the chord, which stays exact for small angles.
[[nodiscard]] bool within_degrees(const core::Vec3& a, const core::Vec3& b,
                                  float degrees) noexcept {
    return glm::length(a - b) <= 2.0F * std::sin(glm::radians(degrees) * 0.5F);
}

[[nodiscard]] bool has_clock(const lighting::AtmosphereParams& sky) noexcept {
    return (sky.flags & lighting::kAtmosphereFlagNight) != 0;
}

} // namespace

bool similar_sky_lighting(const lighting::AtmosphereParams& built,
                          const lighting::AtmosphereParams& wanted) noexcept {
    if (!has_clock(built) || !has_clock(wanted)) {
        return same_sky_lighting(built, wanted);
    }
    const SunOfRecord before = sun_of(built);
    const SunOfRecord now = sun_of(wanted);
    return lighting::same_atmosphere_medium(built, wanted) &&
           before.illuminance == now.illuminance &&
           within_degrees(before.direction, now.direction, kSkyLightTurn) &&
           within_degrees(moon_of(built), moon_of(wanted), kSkyLightTurn);
}

bool sun_jumped(const lighting::AtmosphereParams& before,
                const lighting::AtmosphereParams& now) noexcept {
    return has_clock(before) && has_clock(now) &&
           !within_degrees(sun_of(before).direction, sun_of(now).direction, kSunJump);
}

core::Vec3 couple_sun_to_atmosphere(LightSet& lights, lighting::AtmosphereParams& params,
                                    const core::Vec3& camera_position,
                                    const lighting::NightSky* night) noexcept {
    const auto store = [](float (&out)[3], const core::Vec3& value) {
        out[0] = value.x;
        out[1] = value.y;
        out[2] = value.z;
    };
    const core::Vec3 camera = lighting::atmosphere_camera_position(params, camera_position);
    store(params.camera_position, camera);

    core::Vec3 to_key{0.0F, 1.0F, 0.0F};
    core::Vec3 illuminance{0.0F};
    core::Vec3 transmittance{0.0F};
    core::Vec3 haze{0.0F};
    lighting::LightData* sun =
        lights.has_sun && !lights.lights.empty() ? &lights.lights[0] : nullptr;
    if (sun != nullptr) {
        const core::Vec3 direction{sun->position_or_direction[0], sun->position_or_direction[1],
                                   sun->position_or_direction[2]};
        const float length = glm::length(direction);
        if (std::isfinite(length) && length > 0.0F) {
            to_key = -direction / length;
            illuminance = core::Vec3{sun->color[0], sun->color[1], sun->color[2]} * sun->intensity;
            haze = illuminance;
            if (night != nullptr) {
                const core::Vec3 to_sun = to_key;
                const auto elevation = [](const core::Vec3& toward) {
                    return glm::degrees(std::asin(std::clamp(toward.y, -1.0F, 1.0F)));
                };
                const float moon = lighting::moon_illuminance(to_sun, night->to_moon);
                const bool moon_is_key = elevation(to_sun) < lighting::kMoonKeyElevation;
                core::Vec3 to_other = night->to_moon;
                core::Vec3 other = illuminance * moon;
                params.flags |= lighting::kAtmosphereFlagNight;
                if (moon_is_key) {
                    std::swap(to_key, to_other);
                    std::swap(illuminance, other);
                    params.flags |= lighting::kAtmosphereFlagMoonIsKey;
                    params.key_strength = lighting::moon_strength(elevation(to_sun));
                    store(sun->position_or_direction, -to_key);
                    sun->intensity *= moon;
                }
                params.sun_lookup_scale = lighting::sky_lookup_scale(elevation(to_key));
                params.other_lookup_scale = lighting::sky_lookup_scale(elevation(to_other));
                const core::Vec3 share = glm::max(illuminance / params.sun_lookup_scale,
                                                  other / params.other_lookup_scale);
                haze = core::Vec3{std::max({share.x, share.y, share.z})};
                store(params.other_direction, to_other);
                store(params.other_illuminance, other);
                const glm::quat& stars = night->stars;
                params.stars[0] = stars.x;
                params.stars[1] = stars.y;
                params.stars[2] = stars.z;
                params.stars[3] = stars.w;
            }
            transmittance =
                lighting::sun_transmittance_at(params, camera, to_key) * params.key_strength;
            for (int c = 0; c < 3; ++c) {
                sun->color[c] *= transmittance[c];
            }
        }
    }
    store(params.sun_direction, to_key);
    store(params.sun_illuminance, illuminance);
    store(params.haze_illuminance, haze);
    return transmittance;
}

float shadow_range_end(const core::Camera& camera, float shadow_distance) noexcept {
    const float distance = std::isfinite(shadow_distance) && shadow_distance > 0.0F
                               ? shadow_distance
                               : kDefaultShadowDistance;
    const float end = std::min(camera.far_plane, distance);
    // Keep a non-empty range: the split math needs end > near.
    return std::max(end, camera.near_plane * 2.0F);
}

std::array<shadows::ShadowCascadeData, shadows::kCascadeCount>
fit_shadow_cascades(const core::Camera& camera, const core::Vec3& sun_direction,
                    float shadow_distance, const ShadowQuality& quality,
                    std::span<shadows::CascadeHold> holds) {
    const float range_end = shadow_range_end(camera, shadow_distance * quality.distance_scale);
    const std::uint32_t count = std::clamp(quality.cascades, 1U, shadows::kCascadeCount);
    std::array<shadows::ShadowCascadeData, shadows::kCascadeCount> cascades{};
    const core::Vec3 light_dir = core::normalize(sun_direction);
    const auto sphere_of = [&camera](float near_depth, float far_depth) {
        return shadows::compute_bounding_sphere(
            shadows::compute_frustum_corners(camera, near_depth, far_depth));
    };
    const auto default_splits = shadows::compute_cascade_splits<shadows::kCascadeCount>(
        camera.near_plane, shadow_range_end(camera, shadow_distance), kCascadeSplitLambda);
    // How far toward the sun the default cascades over some of these depths hold casters.
    const auto caster_reach = [&](float near_depth, float far_depth) {
        const core::Vec3 center = sphere_of(near_depth, far_depth).center;
        float reach = 0.0F;
        float default_near = camera.near_plane;
        for (const float default_far : default_splits) {
            if (default_far > near_depth && default_near < far_depth) {
                const shadows::BoundingSphere sphere = sphere_of(default_near, default_far);
                reach =
                    std::max(reach, core::dot(center - sphere.center, light_dir) + sphere.radius);
            }
            default_near = default_far;
        }
        return reach;
    };
    float cascade_near = camera.near_plane;
    for (std::uint32_t i = 0; i < count; ++i) {
        const float cascade_far =
            shadows::cascade_split(camera.near_plane, range_end, kCascadeSplitLambda, i, count);
        cascades[i] = shadows::compute_cascade_view_projection(
            camera, cascade_near, cascade_far, sun_direction, quality.map_size,
            caster_reach(cascade_near, cascade_far), i < holds.size() ? &holds[i] : nullptr);
        cascade_near = cascade_far;
    }
    std::fill(cascades.begin() + count, cascades.end(), cascades[count - 1]);
    return cascades;
}

core::Mat4 reverse_z_view_projection(const core::Camera& camera) noexcept {
    return core::perspective_reverse_z(camera.fov_radians, camera.aspect, camera.near_plane,
                                       camera.far_plane) *
           camera.view();
}

glm::vec2 reverse_z_depth_terms(const core::Camera& camera) noexcept {
    const float range = camera.far_plane - camera.near_plane;
    return {camera.far_plane * camera.near_plane / range, camera.near_plane / range};
}

float cluster_range(const core::Camera& camera,
                    std::span<const lighting::LightData> lights) noexcept {
    float reach = kMinClusterRange;
    for (const lighting::LightData& light : lights) {
        if (!lighting::is_punctual(light)) {
            continue;
        }
        const core::Vec3 position{light.position_or_direction[0], light.position_or_direction[1],
                                  light.position_or_direction[2]};
        const float light_reach = glm::length(position - camera.position) + light.range;
        if (std::isfinite(light_reach)) {
            reach = std::max(reach, light_reach);
        }
    }
    return std::min(reach, camera.far_plane);
}

float background_fog_distance(const core::Camera& camera, float requested) noexcept {
    return std::isfinite(requested) && requested > 0.0F ? requested : camera.far_plane;
}

EnvironmentRecord prepare_environment(const EnvironmentFrame& frame) noexcept {
    EnvironmentRecord record;
    if (frame.map == nullptr || !frame.map->valid() || !frame.brdf_lookup.valid()) {
        return record;
    }
    record.active = true;
    record.cube = frame.map->specular_cube();
    record.brdf_lookup = frame.brdf_lookup;
    record.params = frame.map->params();
    record.mip_count = std::max(static_cast<std::uint32_t>(record.params.mip_count), 1U);
    record.params.intensity =
        std::isfinite(frame.intensity) ? std::max(frame.intensity, 0.0F) : 0.0F;
    const double yaw = std::isfinite(frame.yaw_degrees)
                           ? static_cast<double>(frame.yaw_degrees) * std::numbers::pi / 180.0
                           : 0.0;
    record.params.yaw_cos = static_cast<float>(std::cos(yaw));
    record.params.yaw_sin = static_cast<float>(std::sin(yaw));
    record.background = frame.background;
    return record;
}

BackgroundBasis background_basis(const core::Camera& camera) noexcept {
    const core::Vec3 forward = glm::normalize(camera.target - camera.position);
    const core::Vec3 right = glm::normalize(glm::cross(forward, camera.up));
    const core::Vec3 up = glm::cross(right, forward);
    const float tan_half = std::tan(camera.fov_radians * 0.5F);
    return {.forward = forward,
            .right_scaled = right * (tan_half * camera.aspect),
            .up_scaled = up * tan_half};
}

bool is_drawable(const TerrainInput& terrain) noexcept {
    if (terrain.chunks.empty()) {
        return false;
    }
    for (std::uint32_t lod = 0; lod < kTerrainLodLevels; ++lod) {
        if (!terrain.index_buffers[lod].valid() || terrain.index_counts[lod] == 0) {
            return false;
        }
    }
    return std::ranges::all_of(terrain.chunks, [](const TerrainChunk& chunk) {
        return std::ranges::all_of(chunk.lods, [](const TerrainLodMesh& mesh) {
            return mesh.vertex_buffer.valid() && mesh.attribute_buffer.valid();
        });
    });
}

float terrain_lod_base_distance(std::span<const TerrainChunk> chunks) noexcept {
    float diagonal = 0.0F;
    for (const TerrainChunk& chunk : chunks) {
        diagonal = std::max(diagonal, glm::length(chunk.bounds_max - chunk.bounds_min));
    }
    // Level L+1 begins its morph at kTerrainMorphStart * base * 2^(L+1), which must lie beyond
    // the farthest point of a level-L chunk (closer than base * 2^L plus one diagonal):
    // 2 * kTerrainMorphStart * base * 2^L >= base * 2^L + diagonal holds for base >= 2 * diagonal.
    // kTerrainLodBaseFactor keeps a margin over that bound for the half-float morph range and the
    // GPU's distance rounding.
    return std::max(1.0F, kTerrainLodBaseFactor * diagonal);
}

float distance_to_box(const core::Vec3& point, const core::Vec3& bounds_min,
                      const core::Vec3& bounds_max) noexcept {
    const core::Vec3 nearest = glm::clamp(point, bounds_min, bounds_max);
    return glm::length(point - nearest);
}

std::uint32_t select_terrain_lod(float distance, float base_distance) noexcept {
    float range = base_distance;
    for (std::uint32_t lod = 0; lod + 1 < kTerrainLodLevels; ++lod) {
        if (distance < range) {
            return lod;
        }
        range *= 2.0F;
    }
    return kTerrainLodLevels - 1;
}

TerrainMorphRange terrain_morph_range(std::uint32_t lod, float base_distance) noexcept {
    const float range = std::ldexp(base_distance, static_cast<int>(lod));
    return {.start = kTerrainMorphStart * range, .end = kTerrainMorphEnd * range};
}

namespace {
constexpr float kMaxHalf = 65504.0F;
} // namespace

std::uint32_t pack_terrain_morph_range(TerrainMorphRange range) noexcept {
    // Past the largest finite half the range would become infinity; clamped, the coarsest level of
    // a terrain with multi-kilometre chunks simply keeps its own surface.
    return glm::packHalf2x16(glm::min(glm::vec2(range.start, range.end), glm::vec2(kMaxHalf)));
}

bool box_outside_view(const core::Mat4& view_projection, const core::Vec3& bounds_min,
                      const core::Vec3& bounds_max, bool depth_planes) noexcept {
    std::array<glm::vec4, 8> corners{};
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const core::Vec3 corner{(i & 1U) != 0 ? bounds_max.x : bounds_min.x,
                                (i & 2U) != 0 ? bounds_max.y : bounds_min.y,
                                (i & 4U) != 0 ? bounds_max.z : bounds_min.z};
        corners[i] = view_projection * glm::vec4(corner, 1.0F);
    }
    const auto all = [&](auto outside) { return std::ranges::all_of(corners, outside); };
    if (all([](const glm::vec4& c) { return c.x < -c.w; }) ||
        all([](const glm::vec4& c) { return c.x > c.w; }) ||
        all([](const glm::vec4& c) { return c.y < -c.w; }) ||
        all([](const glm::vec4& c) { return c.y > c.w; })) {
        return true;
    }
    return depth_planes && (all([](const glm::vec4& c) { return c.z < 0.0F; }) ||
                            all([](const glm::vec4& c) { return c.z > c.w; }));
}

DrawCulling cull_draws(std::span<const Draw> draws, const core::Camera& camera,
                       std::span<const shadows::ShadowCascadeData> cascades,
                       const SpotViews& spots) {
    DrawCulling culling;
    culling.views.reserve(draws.size());
    // The matrix the meshes are drawn with.
    const core::Mat4 view_projection = reverse_z_view_projection(camera);
    for (const Draw& draw : draws) {
        const auto sees = [&draw](const core::Mat4& matrix, bool depth_planes) {
            return !draw.bounds.valid || !box_outside_view(matrix * draw.model, draw.bounds.min,
                                                           draw.bounds.max, depth_planes);
        };
        std::uint32_t views = 0;
        if (sees(view_projection, true)) {
            views |= kCameraView;
            ++culling.drawn;
        } else {
            ++culling.culled;
        }
        const auto cast = [&](std::uint32_t view, const core::Mat4& matrix, bool depth_planes) {
            if (sees(matrix, depth_planes)) {
                views |= cascade_view(view);
                ++culling.shadow_drawn;
            } else {
                ++culling.shadow_culled;
            }
        };
        for (std::uint32_t cascade = 0; draw.casts_shadow && cascade < cascades.size(); ++cascade) {
            cast(cascade, glm::make_mat4(cascades[cascade].view_projection), false);
        }
        for (std::uint32_t spot = 0; draw.casts_shadow && spot < spots.size(); ++spot) {
            if (spots[spot].has_value()) {
                cast(kFirstSpotView + spot, *spots[spot], true);
            }
        }
        culling.views.push_back(views);
    }
    return culling;
}

float terrain_lod_distance(const TerrainInput& terrain, const TerrainQuality& quality) noexcept {
    return terrain_lod_base_distance(terrain.chunks) * std::max(quality.lod_distance_scale, 1.0F);
}

TerrainChunkLevel terrain_chunk_level(const TerrainChunk& chunk, const core::Vec3& translation,
                                      const core::Vec3& camera, float lod_distance,
                                      const TerrainQuality& quality) noexcept {
    const core::Vec3 world_min = chunk.bounds_min + translation;
    const core::Vec3 world_max = chunk.bounds_max + translation;
    TerrainChunkLevel level;
    level.lod =
        std::max(std::min(quality.finest_lod, kTerrainLodLevels - 1),
                 select_terrain_lod(distance_to_box(camera, world_min, world_max), lod_distance));
    const float farthest =
        glm::length(glm::max(glm::abs(camera - world_min), glm::abs(camera - world_max)));
    // The coarsest level has none to move toward.
    level.morphs = level.lod + 1 < kTerrainLodLevels &&
                   farthest > terrain_morph_range(level.lod, lod_distance).start;
    return level;
}

TerrainPlan plan_terrain(const TerrainInput& terrain, const core::Camera& camera,
                         std::span<const shadows::ShadowCascadeData> cascades,
                         std::uint32_t first_instance, const TerrainQuality& quality,
                         const core::Mat4* above, const SpotViews& spots) {
    TerrainPlan plan;
    if (!is_drawable(terrain)) {
        return plan;
    }
    const float base = terrain_lod_distance(terrain, quality);
    const core::Mat4 model = glm::translate(core::Mat4{1.0F}, terrain.translation);
    const core::Mat4 view_projection = camera.view_projection();
    std::vector<core::Mat4> cascade_matrices;
    cascade_matrices.reserve(cascades.size());
    for (const shadows::ShadowCascadeData& cascade : cascades) {
        cascade_matrices.push_back(glm::make_mat4(cascade.view_projection));
    }
    plan.instances.reserve(terrain.chunks.size());
    for (std::uint32_t index = 0; index < terrain.chunks.size(); ++index) {
        const TerrainChunk& chunk = terrain.chunks[index];
        const core::Vec3 world_min = chunk.bounds_min + terrain.translation;
        const core::Vec3 world_max = chunk.bounds_max + terrain.translation;
        const std::uint32_t lod =
            terrain_chunk_level(chunk, terrain.translation, camera.position, base, quality).lod;

        Draw draw{};
        draw.model = model;
        draw.color = terrain.color;
        draw.entity_index = terrain.entity_index;
        draw.entity_generation = terrain.entity_generation;
        draw.flags = terrain.flags;
        InstanceData instance = make_instance(draw);
        instance.reserved = pack_terrain_morph_range(terrain_morph_range(lod, base));
        plan.instances.push_back(instance);

        const TerrainChunkDraw chunk_draw{
            .chunk = index, .lod = lod, .instance = first_instance + index};
        if (box_outside_view(view_projection, world_min, world_max, true)) {
            ++plan.culled;
        } else {
            plan.view.push_back(chunk_draw);
        }
        if (above != nullptr && !box_outside_view(*above, world_min, world_max, false)) {
            plan.above.push_back(chunk_draw);
        }
        if (!terrain.casts_shadow) {
            continue;
        }
        for (std::size_t cascade = 0;
             cascade < cascade_matrices.size() && cascade < plan.cascades.size(); ++cascade) {
            if (!box_outside_view(cascade_matrices[cascade], world_min, world_max, false)) {
                plan.cascades[cascade].push_back(chunk_draw);
            }
        }
        for (std::size_t spot = 0; spot < spots.size(); ++spot) {
            if (spots[spot].has_value() &&
                !box_outside_view(*spots[spot], world_min, world_max, true)) {
                plan.spots[spot].push_back(chunk_draw);
            }
        }
    }
    return plan;
}

TerrainParams make_terrain_params(const TerrainMaterial& material) noexcept {
    constexpr float kDefaultTiling = TerrainLayerInput{}.tiling_meters;
    TerrainParams params{};
    for (std::size_t i = 0; i < kTerrainMaterialLayers; ++i) {
        const TerrainLayerInput& layer = material.layers[i];
        params.base_color_textures[i] = layer.base_color_texture;
        params.normal_textures[i] = layer.normal_texture;
        params.roughness_textures[i] = layer.roughness_texture;
        params.height_textures[i] = layer.height_texture;
        params.tiling[i] = std::isfinite(layer.tiling_meters)
                               ? std::max(layer.tiling_meters, kTerrainMinTiling)
                               : kDefaultTiling;
        params.blend_contrast[i] = std::isfinite(layer.blend_contrast)
                                       ? std::clamp(layer.blend_contrast, 0.0F, 1.0F)
                                       : 0.0F;
        params.triplanar[i] = layer.triplanar ? 1U : 0U;
        std::ranges::copy(kTerrainFallbackColors[i], params.fallback_colors[i]);
    }
    params.weight_texture = material.weight_texture;
    params.sample_count = material.sample_count;
    params.flags = kTerrainFlagHasTerrain;
    params.macro_scale = kTerrainMacroScale;
    params.macro_strength = kTerrainMacroStrength;
    params.far_tiling_scale = kTerrainFarTilingScale;
    params.far_blend_start = kTerrainFarBlendStart;
    params.far_blend_end = kTerrainFarBlendEnd;
    params.triplanar_begin = kTerrainTriplanarBegin;
    params.triplanar_full = kTerrainTriplanarFull;
    params.height_blend_depth = kTerrainHeightBlendDepth;
    return params;
}
} // namespace aurore::scene_renderer
