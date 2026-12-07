#pragma once

// The volumetric height fog's medium and maths (ADR-0034 sections 1, 3 and 7, 0036:T001a): the
// authored settings, the FogParams record the fog passes will read (bound by 0036:T002), and the
// CPU reference that is the test oracle of those passes: the exponential height fog's extinction,
// its closed-form optical depth along a ray, the Henyey-Greenstein phase, the froxel volume's
// exponential slice mapping, Frostbite's energy-conserving segment integration (Hillaire 2015) and
// the analytic fog beyond the volumetric distance. No code is copied from any reference.
//
// Units: scene units (metres) for lengths and heights, 1/m for extinction, +y up. The medium has a
// grey extinction and a coloured scattering (albedo times extinction), as Unreal's volumetric fog.

#include <aurore/lighting/light_data.hpp>

#include <cstddef>
#include <cstdint>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <span>
#include <vector>

namespace aurore::lighting {

// The froxel volume (ADR-0034 section 1 working values): 8 x 8 pixel tiles by 128 slices whose
// depths are distributed exponentially from kFogVolumeNearDistance to the volumetric distance.
inline constexpr std::uint32_t kFogVolumeTileSize = 8;
inline constexpr std::uint32_t kFogVolumeSliceCount = 128;
inline constexpr float kFogVolumeNearDistance = 0.5F; // m

// The authorable ranges (the scene loader's are the same numbers, scene/fog_settings.hpp).
inline constexpr float kFogMaxAnisotropy = 0.99F;           // |g| for the Henyey-Greenstein phase
inline constexpr float kFogMinVolumetricDistance = 1.0F;    // m
inline constexpr float kFogMaxVolumetricDistance = 1000.0F; // m

// FogParams::flags: the scene has a fog (a scene without one binds a record with no flag).
inline constexpr std::uint32_t kFogFlagHasFog = 1;

// The authored fog (the version 3 scene's `fog` entry, ADR-0034 section 7). Lengths in metres.
struct FogSettings {
    // Extinction (1/m) at and below the base height; finite, >= 0.
    float density = 0.01F;
    // Height (m) above which the density falls off; finite.
    float base_height = 0.0F;
    // Exponential falloff (1/m) of the density above the base height; finite, >= 0 (0: uniform).
    float height_falloff = 0.1F;
    // Single-scattering albedo per linear RGB channel, each in [0, 1].
    glm::vec3 albedo{1.0F, 1.0F, 1.0F};
    // Henyey-Greenstein asymmetry g in [-kFogMaxAnisotropy, kFogMaxAnisotropy] (> 0: forward).
    float anisotropy = 0.2F;
    // How much the animated 3D noise modulates the density, in [0, 1] (0: none).
    float noise_strength = 0.5F;
    // The noise's feature size (m); finite, > 0.
    float noise_scale = 16.0F;
    // The noise's drift (m/s), finite per axis.
    glm::vec3 wind{1.0F, 0.0F, 0.0F};
    // The far end of the froxel volume (m), in [kFogMinVolumetricDistance,
    // kFogMaxVolumetricDistance]; the analytic fog continues beyond it.
    float volumetric_distance = 128.0F;

    friend bool operator==(const FogSettings&, const FogSettings&) = default;
};

// nullptr when `settings` is usable, otherwise a static description of the first problem.
[[nodiscard]] const char* fog_settings_error(const FogSettings& settings) noexcept;

// The fog parameter record (kFogParamsSize bytes, four 16-byte rows; a vec3 is followed by the
// scalar that shares its row). Must match FogParams of shaders/fog_params.slang
// (tests/test_shader_ports.cpp).
inline constexpr std::size_t kFogParamsSize = 64;
struct FogParams {
    float albedo[3] = {};
    float density = 0.0F; // 1/m at and below base_height
    float base_height = 0.0F;
    float height_falloff = 0.0F; // 1/m
    float anisotropy = 0.0F;
    float volumetric_distance = 0.0F; // m, the far end of the froxel volume
    float wind[3] = {};               // m/s
    float noise_strength = 0.0F;
    float noise_scale = 0.0F;   // m
    float near_distance = 0.0F; // m, the near end of the froxel volume's slice mapping
    std::uint32_t slice_count = 0;
    std::uint32_t flags = 0;
};

static_assert(sizeof(FogParams) == kFogParamsSize);
static_assert(offsetof(FogParams, albedo) == 0);
static_assert(offsetof(FogParams, density) == 12);
static_assert(offsetof(FogParams, base_height) == 16);
static_assert(offsetof(FogParams, volumetric_distance) == 28);
static_assert(offsetof(FogParams, wind) == 32);
static_assert(offsetof(FogParams, noise_strength) == 44);
static_assert(offsetof(FogParams, noise_scale) == 48);
static_assert(offsetof(FogParams, flags) == 60);

// `settings` as the record, with kFogFlagHasFog, kFogVolumeNearDistance and kFogVolumeSliceCount.
// `settings` must be valid (fog_settings_error); invalid values are clamped into range (a
// non-finite value takes its default).
[[nodiscard]] FogParams make_fog_params(const FogSettings& settings) noexcept;

// The fog's extinction (1/m) at a height (m), without the noise: density at and below the base
// height, density * exp(-height_falloff * (height - base_height)) above it.
[[nodiscard]] float height_fog_extinction(const FogParams& params, float height) noexcept;

// The optical depth of the height fog (without the noise) along a ray from `origin` in the unit
// `direction` over [0, distance] (distance >= 0), in closed form: the constant part below the base
// height plus the exponential integral above it. Stable for near-horizontal rays and a zero
// falloff; additive over consecutive intervals.
[[nodiscard]] float height_fog_optical_depth(const FogParams& params, const glm::vec3& origin,
                                             const glm::vec3& direction, float distance) noexcept;

// The Henyey-Greenstein phase function (1/sr) of asymmetry g at the cosine between the view
// direction and the direction toward the light (1: looking at the light, the forward peak for
// g > 0). Normalised over the sphere; its mean cosine is g.
[[nodiscard]] float henyey_greenstein_phase(float g, float cos_theta) noexcept;

// The froxel volume's exponential depth mapping (shared with the fog passes): slice coordinate w in
// [0, 1] lies at near_distance * (volumetric_distance / near_distance)^w from the camera, so every
// slice spans the same depth ratio. The inverse clamps into [0, 1].
[[nodiscard]] float fog_slice_distance(const FogParams& params, float w) noexcept;
[[nodiscard]] float fog_slice_coordinate(const FogParams& params, float distance) noexcept;
// The segment of texel slice z (0 <= z < slice_count): from fog_slice_distance(z / slice_count)
// to fog_slice_distance((z + 1) / slice_count), except slice 0, which starts at the camera (0) so
// the integration covers the whole ray up to the volumetric distance.
[[nodiscard]] float fog_slice_start(const FogParams& params, std::uint32_t z) noexcept;
[[nodiscard]] float fog_slice_end(const FogParams& params, std::uint32_t z) noexcept;

// The medium of one froxel: the radiance it scatters toward the camera per metre (scattering
// coefficient times the phase-weighted incident radiance) and its extinction (1/m).
struct FogSliceMedium {
    glm::vec3 scattered_radiance{0.0F};
    float extinction = 0.0F;
};

// The distance from the camera at which the injection pass samples texel slice z (0 <= z <
// slice_count, 0036:T002): the slice coordinate of the texel centre, (z + 0.5) / slice_count, which
// lies inside [fog_slice_start(z), fog_slice_end(z)]. The second form (0036:T002a) samples at
// (z + jitter) / slice_count, jitter in [0, 1) (clamped), the temporal jitter inside the slice.
[[nodiscard]] float fog_froxel_distance(const FogParams& params, std::uint32_t z) noexcept;
[[nodiscard]] float fog_froxel_distance(const FogParams& params, std::uint32_t z,
                                        float jitter) noexcept;

// --- Temporal reprojection (ADR-0034 section 5, 0036:T002a)
// ---------------------------------------
//
// Each frame jitters the injection's sample along every view column by the same offset (a Halton
// sequence) and blends the new medium with the previous frame's, reprojected through the previous
// camera, with an exponential weight. The history is dropped (reset) when it cannot be trusted.

// The weight of the new frame in the exponential blend (working value).
inline constexpr float kFogHistoryWeight = 0.05F;
// A camera cut (working values): the history resets when the camera moves farther than this between
// two fog frames, or turns by more than the angle whose cosine is kFogHistoryCutCosine (30
// degrees).
inline constexpr float kFogHistoryCutDistance = 4.0F; // m
inline constexpr float kFogHistoryCutCosine = 0.8660254F;
// The jitter repeats every kFogJitterSequenceLength frames.
inline constexpr std::uint32_t kFogJitterSequenceLength = 16;

// The radical inverse of `index` in `base` (>= 2): the Halton sequence's element, in [0, 1).
[[nodiscard]] float fog_halton(std::uint32_t index, std::uint32_t base) noexcept;
// The slice jitter of frame `frame`: fog_halton(frame % kFogJitterSequenceLength + 1, 2).
[[nodiscard]] float fog_frame_jitter(std::uint64_t frame) noexcept;

// A camera's view rays as the fog passes use them (in place of a 4 x 4 matrix, so the injection's
// push constants hold both cameras): the ray through normalised device coordinates (x, y) has the
// direction centre + x * right + y * up (not normalised), from `position`. Built by unprojecting
// NDC (0, 0), (1, 0) and (0, 1) at depth 0.5 through the inverse view-projection; exact for a
// perspective projection, for which the unprojected points at one depth are affine in (x, y).
struct FogViewRays {
    glm::vec3 position{0.0F};
    glm::vec3 centre{0.0F, 0.0F, -1.0F};
    glm::vec3 right{1.0F, 0.0F, 0.0F};
    glm::vec3 up{0.0F, 1.0F, 0.0F};
};
[[nodiscard]] FogViewRays fog_view_rays(const glm::mat4& inverse_view_projection,
                                        const glm::vec3& position) noexcept;
// The unit direction of the ray through volume coordinate `uv` in [0, 1]^2 (NDC = uv * 2 - 1).
[[nodiscard]] glm::vec3 fog_column_direction(const FogViewRays& rays, const glm::vec2& uv) noexcept;
// The matrix taking an offset from the camera to (x * t, y * t, t): the inverse of the matrix whose
// columns are right, up and centre (identity if they are degenerate).
[[nodiscard]] glm::mat3 fog_reprojection_matrix(const FogViewRays& rays) noexcept;
// Where `point` lies in the previous frame's volume: its coordinate (u, v, w) in [0, 1]^3 through
// the previous camera (`to_previous` = fog_reprojection_matrix of its rays, `previous_position`
// its position), w = fog_slice_coordinate of its distance; empty (rejected) when it is behind that
// camera, outside its view or beyond the volumetric distance.
[[nodiscard]] std::optional<glm::vec3> fog_reproject(const FogParams& params,
                                                     const glm::mat3& to_previous,
                                                     const glm::vec3& previous_position,
                                                     const glm::vec3& point) noexcept;
// The exponential blend: mix(history, current, weight), weight in [0, 1] (clamped).
[[nodiscard]] glm::vec4 fog_temporal_blend(const glm::vec4& history, const glm::vec4& current,
                                           float weight) noexcept;

// What the history depends on, recorded with every fog frame.
struct FogHistoryKey {
    FogSettings settings{};
    float ev100 = 0.0F; // the volumes are pre-exposed
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    glm::vec3 camera_position{0.0F};
    glm::vec3 camera_forward{0.0F, 0.0F, -1.0F}; // unit
};
// Whether the previous fog frame's history may be blended into the current one: not when a reset is
// requested (a scene load, Play start or Stop), there is no previous frame, the settings, exposure
// or volume size changed, or the camera cut (kFogHistoryCutDistance, kFogHistoryCutCosine).
[[nodiscard]] bool fog_history_usable(const std::optional<FogHistoryKey>& previous,
                                      const FogHistoryKey& current, bool reset_requested) noexcept;

// --- The animated noise (ADR-0034 section 3, 0036:T002a) -----------------------------------------

// The noise tiles every kFogNoisePeriod lattice cells (one cell is noise_scale metres).
inline constexpr std::uint32_t kFogNoisePeriod = 32;
// Tiling 3D value noise in [0, 1) at `p` (lattice units): an integer hash of the lattice corners
// (wrapped to the period) blended with a quintic fade. Mirrored exactly by fog_common.slang.
[[nodiscard]] float fog_noise(const glm::vec3& p) noexcept;
// The noise's drift after `time_seconds`: wind * time / noise_scale in lattice units, wrapped into
// [0, kFogNoisePeriod) in double precision so a long session keeps its float precision. Zero when
// the noise is off (noise_scale <= 0).
[[nodiscard]] glm::vec3 fog_noise_offset(const FogParams& params, double time_seconds) noexcept;
// The density factor of the noise at `position`: max(0, 1 + noise_strength * (2 n - 1)) with
// n = fog_noise(position / noise_scale - noise_offset); 1 when the strength or scale is zero. Its
// mean over a period is about 1 (the lattice values are uniform), so the noise moves the fog
// around without thinning it on average.
[[nodiscard]] float fog_density_modulation(const FogParams& params, const glm::vec3& position,
                                           const glm::vec3& noise_offset) noexcept;

// The lighting of the fog at one point (ADR-0034 section 4, 0036:T002), the injection pass's
// per-froxel medium: the extinction of the height fog at `position` times `density_modulation`
// (fog_density_modulation, 1 without the noise, 0036:T002a), and the
// scattered radiance albedo * extinction * (sun_illuminance * sun_visibility *
// henyey_greenstein_phase(anisotropy, dot(view_direction, -sun_travel)) + ambient_radiance).
// `view_direction` is the unit direction from the camera to the point, `sun_travel` the unit
// direction the sunlight travels (LightData's direction), `sun_visibility` in [0, 1] the shadow
// map's verdict, `ambient_radiance` the sky's mean radiance (the isotropic phase integrated over
// the sphere: the diffuse coefficients' constant term times the environment intensity).
// `point_light_radiance` (0036:T002b) is the phase-weighted radiance the point lights bring to the
// point (fog_point_light_radiance summed over the froxel's cluster), added to the incident term.
[[nodiscard]] FogSliceMedium
fog_point_medium(const FogParams& params, const glm::vec3& position,
                 const glm::vec3& view_direction, const glm::vec3& sun_travel,
                 const glm::vec3& sun_illuminance, float sun_visibility,
                 const glm::vec3& ambient_radiance, float density_modulation = 1.0F,
                 const glm::vec3& point_light_radiance = glm::vec3(0.0F)) noexcept;

// --- Point lights in the fog (ADR-0034 section 4, 0036:T002b) ------------------------------------
//
// The injection reads the point lights the clustered culling pass listed for the froxel's cluster
// cell, the cell the lit shader would read for a surface at the same place on screen and depth, and
// lights the froxel with each one unshadowed, in physical candela, through the Henyey-Greenstein
// phase.

// The cluster cell (cluster_config.hpp's grid, index x + y * kClusterGridX + slice * kClusterGridX
// * kClusterGridY) of the screen position `uv` in [0, 1]^2 (y down, like the fragment coordinate)
// at view depth `view_z` (m along the camera's forward axis), with the camera's near and far
// planes: textured_mesh.frag.slang's mapping, a screen tile by a logarithmic depth slice, clamped
// into the grid (a depth before the near plane is slice 0, beyond the far plane the last slice).
[[nodiscard]] std::uint32_t fog_cluster_index(const glm::vec2& uv, float view_z, float near_plane,
                                              float far_plane) noexcept;

// The lit shader's windowed inverse-square falloff of a point light at `distance` (m) with `range`
// (m): saturate(1 - (d / r)^4)^2 / (d^2 + 1); zero at and beyond the range.
[[nodiscard]] float point_light_attenuation(float distance, float range) noexcept;

// The phase-weighted radiance one point light (`light`, LightData of type Point: position, range,
// colour and candela intensity) brings to `position` seen along the unit `view_direction` (camera
// to the point): colour * intensity * point_light_attenuation * henyey_greenstein_phase(anisotropy,
// dot(view_direction, direction from the point to the light)). Zero for another light type.
[[nodiscard]] glm::vec3 fog_point_light_radiance(const FogParams& params, const LightData& light,
                                                 const glm::vec3& position,
                                                 const glm::vec3& view_direction) noexcept;

// The front-to-back integration state: the in-scattered radiance gathered so far and the
// transmittance from the camera.
struct FogIntegration {
    glm::vec3 inscattering{0.0F};
    float transmittance = 1.0F;
};

// One step of Frostbite's energy-conserving integration (Hillaire 2015): across a segment of
// `length` with a constant medium, the in-scattered radiance is the closed form
// (S - S * exp(-extinction * length)) / extinction (S * length when the extinction is zero),
// attenuated by the transmittance so far, which is then multiplied by the segment's. It is
// evaluated as S * length * (1 - exp(-x)) / x with x = extinction * length, which keeps its
// precision for the optically thin froxels of a light fog (the GPU pass must do the same).
[[nodiscard]] FogIntegration integrate_fog_segment(const FogIntegration& state,
                                                   const FogSliceMedium& medium,
                                                   float length) noexcept;

// One column of the integrated volume as the integration pass computes it: `slices` (one medium per
// texel slice, at most params.slice_count are used) integrated front to back over the segments of
// fog_slice_start/fog_slice_end; element z holds the in-scattered radiance (rgb) and the
// transmittance (a) from the camera to fog_slice_end(z).
[[nodiscard]] std::vector<glm::vec4> integrate_fog_column(const FogParams& params,
                                                          std::span<const FogSliceMedium> slices);

// The analytic height fog over [start, end] (0 <= start <= end) of the ray from `origin` along the
// unit `direction`, lit by a constant phase-weighted incident radiance: the in-scattered radiance
// albedo * radiance * (1 - T) seen from `start` (rgb) and the transmittance T over the interval
// (a), T = exp(-height_fog_optical_depth over [start, end]). It is the exact integral for a
// constant radiance (the extinction is grey), so the fog beyond the volumetric distance continues
// the volume without a seam.
[[nodiscard]] glm::vec4 analytic_height_fog(const FogParams& params, const glm::vec3& origin,
                                            const glm::vec3& direction, float start, float end,
                                            const glm::vec3& incident_radiance) noexcept;

} // namespace aurore::lighting
