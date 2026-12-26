#pragma once

// The volumetric clouds' settings, record and maths (ADR-0055, 0052:T003). A map seen from above
// says where two layers of clouds are, a profile over the height gives their kind, and two tiling
// 3D noises carve them. The GPU computes the images from integer hashes; the functions here are the
// CPU reference that its tests compare with (shaders/cloud_common.slang keeps their names).
//
// Units: metres, extinction in 1/m, +y up.

#include <aurore/gpu_layouts/clouds.hpp>

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <optional>

namespace aurore::lighting {

using gpu_layouts::kCloudDetailSize;
using gpu_layouts::kCloudFlagHasClouds;
using gpu_layouts::kCloudMapSize;
using gpu_layouts::kCloudShapeSize;
using gpu_layouts::kCloudThinMapSize;

// The map repeats after this many metres; the noises repeat a whole number of times in it.
inline constexpr float kCloudMapExtent = 32000.0F;
inline constexpr float kCloudShapeExtent = 4000.0F;
inline constexpr float kCloudDetailExtent = 500.0F;
// The thin clouds are one flat layer at this height (m).
inline constexpr float kCloudThinHeight = 8000.0F;

struct CloudLayerSettings {
    float coverage = 0.0F;       // the part of the sky it covers, in [0, 1]
    float kind = 0.5F;           // in [0, 1]: 0 flat, 0.5 heaped, 1 towering
    float base_height = 1200.0F; // above zero, finite
    float thickness = 1800.0F;   // finite, > 0

    friend bool operator==(const CloudLayerSettings&, const CloudLayerSettings&) = default;
};

struct CloudSettings {
    CloudLayerSettings low{.coverage = 0.4F};
    CloudLayerSettings high{.kind = 0.0F, .base_height = 4500.0F, .thickness = 800.0F};
    float thin_coverage = 0.0F;       // the part that the thin clouds at kCloudThinHeight cover
    float density = 0.05F;            // extinction in the heart of a cloud of a layer; finite, >= 0
    glm::vec3 wind{1.0F, 0.0F, 0.0F}; // moves the clouds (m/s), finite per axis

    friend bool operator==(const CloudSettings&, const CloudSettings&) = default;
};

// nullptr when `settings` is usable, otherwise a static description of the first problem.
[[nodiscard]] const char* cloud_settings_error(const CloudSettings& settings) noexcept;

// Whether a layer has clouds: they have depth and cast shadows, unlike the thin ones.
[[nodiscard]] bool has_deep_clouds(const CloudSettings& settings) noexcept;
// Whether `settings` puts any cloud in the sky.
[[nodiscard]] bool has_clouds(const CloudSettings& settings) noexcept;

// Whether a layer with clouds comes within `distance` of a camera at `height`.
[[nodiscard]] bool clouds_within(const CloudSettings& settings, float height,
                                 float distance) noexcept;

// Defined in shaders/layouts/clouds.slang.
using gpu_layouts::CloudParams;

// `settings`, which must be valid, as the record of clouds that have drifted by `drift`.
[[nodiscard]] CloudParams make_cloud_params(const CloudSettings& settings,
                                            const glm::dvec3& drift) noexcept;

// `drift` after `seconds` more of `wind`, wrapped into [0, kCloudMapExtent) per axis. Adding it up
// frame by frame keeps the clouds in place when the wind changes. Seconds that are not finite or
// not positive (a clock that was set back) add nothing.
[[nodiscard]] glm::dvec3 cloud_drift_after(const glm::dvec3& drift, const glm::vec3& wind,
                                           double seconds) noexcept;

// --- The shadows ---------------------------------------------------------------------------------

using gpu_layouts::kCloudShadowReadable;
// The width of the shadow map around the camera (m).
inline constexpr float kCloudShadowExtent = 12000.0F;

// Defined in shaders/layouts/clouds.slang.
using gpu_layouts::CloudShadowParams;

// The shadow map, of `size` texels a side, of a camera for the unit direction `toward_sun`. Its
// texels keep their places in the world while the camera moves, so that shadows do not swim. A
// record of zeros when the sun is not above the horizon. Without kCloudShadowReadable, which the
// caller sets.
[[nodiscard]] CloudShadowParams make_cloud_shadow_params(const CloudSettings& settings,
                                                         const glm::vec3& camera_position,
                                                         const glm::vec3& toward_sun,
                                                         std::uint32_t size) noexcept;
// Where in the map, in [0, 1] inside it, the shadow of `position` lies.
[[nodiscard]] glm::vec2 cloud_shadow_uv(const CloudShadowParams& params,
                                        const glm::vec3& position) noexcept;
// The part of the sun that reaches `position` where the map holds `texel`.
[[nodiscard]] float cloud_shadow_visibility(const CloudShadowParams& params, const glm::vec3& texel,
                                            const glm::vec3& position) noexcept;

// --- The image over several frames ---------------------------------------------------------------

// The start of the rays in frame `frame`, in [0, 1): frames in a row fill a step evenly.
[[nodiscard]] float cloud_ray_jitter(std::uint64_t frame) noexcept;

// A camera cut between two frames: a longer move, or a turn past the angle of this cosine (30
// degrees). Clouds are far, so a fast flight is none.
inline constexpr float kCloudHistoryCutDistance = 200.0F; // m
inline constexpr float kCloudHistoryCutCosine = 0.8660254F;

// What the last frame's clouds depend on, besides the clouds.
struct CloudHistoryKey {
    float ev100 = 0.0F;      // the image is pre-exposed
    std::uint32_t width = 0; // of the scene
    std::uint32_t height = 0;
    glm::vec3 camera_position{0.0F};
    glm::vec3 camera_forward{0.0F, 0.0F, -1.0F}; // unit
};
// Whether the last frame's clouds may complete this one's: not after a requested reset, without a
// last frame, after a change of exposure or size, or a camera cut. The settings of the clouds do
// not count: a weather that changes them each frame must keep its history. Who edits them asks for
// the reset.
[[nodiscard]] bool cloud_history_usable(const std::optional<CloudHistoryKey>& previous,
                                        const CloudHistoryKey& current,
                                        bool reset_requested) noexcept;

// --- The images: the value a shader computes for a texel at `p` in [0, 1) of the tile -----------

[[nodiscard]] glm::vec4 cloud_shape_texel(const glm::vec3& p) noexcept;
[[nodiscard]] glm::vec4 cloud_detail_texel(const glm::vec3& p) noexcept;
// x the low layer, y the high one: 0 without cloud, 1 in the heart of one.
[[nodiscard]] glm::vec2 cloud_map_texel(const glm::vec2& p, const glm::vec2& coverage) noexcept;
// The thin clouds' pattern: x where they lie, y their streaks.
[[nodiscard]] glm::vec2 cloud_thin_texel(const glm::vec2& p) noexcept;
// The optical depth, straight through, of the thin clouds where their pattern is `texel`.
[[nodiscard]] float cloud_thin_depth(const glm::vec2& texel, float coverage) noexcept;

// --- The shape ----------------------------------------------------------------------------------

// How high a kind of cloud reaches in its layer, in (0, 1].
[[nodiscard]] float cloud_top(float kind) noexcept;
// How much of a layer's kind of cloud there is at height h, 0 at its base and 1 at its top.
[[nodiscard]] float cloud_profile(float kind, float h) noexcept;

// The extinction (1/m) at `position`, at `altitude` above the planet, as the shaders read it: from
// 8-bit images with linear filtering.
[[nodiscard]] float cloud_extinction(const CloudParams& params, const glm::vec3& position,
                                     float altitude) noexcept;

// --- The layers around the planet ---------------------------------------------------------------

// The height of a point `offset` from a camera at `camera_height` over a planet of `radius`.
[[nodiscard]] float cloud_altitude(const glm::vec3& offset, float camera_height,
                                   float radius) noexcept;
// The first stretch, start and end in metres, of a ray between the heights `low` and `high`. `rise`
// is the vertical part of its unit direction. The end is not after the start when it meets none.
[[nodiscard]] glm::vec2 cloud_layer_span(float camera_height, float rise, float low, float high,
                                         float radius) noexcept;

// The stretch over which a line through a point at `height` rises from the height `low` to `high`.
// It may lie behind the point. Of a line that never sinks to `low`, from its lowest point.
[[nodiscard]] glm::vec2 cloud_rising_span(float height, float rise, float low, float high,
                                          float radius) noexcept;

} // namespace aurore::lighting
