#pragma once

// The physical atmosphere model (ADR-0033 section 1, 0035:T001a): Hillaire 2020's participating
// medium (Rayleigh, Mie and ozone over a spherical planet) with the Earth defaults of the reference
// source, the device-global AtmosphereParams record (set 0, binding 14) and a CPU reference
// integrator that is the test oracle of the GPU lookups (transmittance, single scattering and the
// isotropic multiple-scattering approximation). No code is copied from either reference.
//
// Frame and units (shared with atmosphere_common.slang): lengths in kilometres, coefficients in
// 1/km, the planet centre at the origin, +y up at the point (0, bottom_radius, 0). A direction's
// `mu` is the cosine of its angle with the local up vector.

#include <aurore/rhi/descriptor.hpp>

#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <vector>

namespace aurore::lighting {

// Lookup sizes (ADR-0033 section 1 working values, confirmed by 0035:T001a): the transmittance
// lookup (x: view zenith, y: altitude, Bruneton's mapping) and the multiple-scattering lookup
// (x: sun zenith cosine, y: altitude), both R16G16B16A16_SFLOAT.
inline constexpr std::uint32_t kAtmosphereTransmittanceWidth = 256;
inline constexpr std::uint32_t kAtmosphereTransmittanceHeight = 64;
inline constexpr std::uint32_t kAtmosphereMultiScatteringSize = 32;

// Integration of the GPU passes, mirrored by the CPU reference so only the transmittance lookup
// (and half-float storage) separates them: march steps of a transmittance texel, sphere directions
// and march steps per direction of a multiple-scattering texel.
inline constexpr std::uint32_t kAtmosphereTransmittanceSteps = 40;
inline constexpr std::uint32_t kAtmosphereMultiScatteringDirections = 64;
inline constexpr std::uint32_t kAtmosphereMultiScatteringSteps = 20;

// A multiple-scattering texel at altitude 0 is evaluated this far (km) above the ground, so its
// rays start strictly inside the atmosphere (Hillaire's planet radius offset).
inline constexpr float kAtmosphereGroundOffset = 0.01F;

// The per-frame sky-view lookup (ADR-0033 section 1, 0035:T002): Hillaire's 192 x 108 size,
// R16G16B16A16_SFLOAT, x from the view azimuth relative to the sun, y from the view zenith angle
// (sky_view_unit_from_view), each texel the luminance per unit sun illuminance seen from the
// camera, marched in kAtmosphereSkyViewSteps uniform steps.
inline constexpr std::uint32_t kAtmosphereSkyViewWidth = 192;
inline constexpr std::uint32_t kAtmosphereSkyViewHeight = 108;
inline constexpr std::uint32_t kAtmosphereSkyViewSteps = 32;

// The per-frame aerial-perspective volume (ADR-0033 section 3, 0035:T002a): a 32^3
// R16G16B16A16_SFLOAT froxel volume aligned to the camera frustum. Texel (x, y) follows the ray
// through that texel centre of the screen; slice z holds, along it, the in-scattered luminance per
// unit sun illuminance (rgb) and the mean transmittance (a) from the camera to the slice's
// distance (aerial_perspective_slice_distance: quadratic over kAtmosphereAerialPerspectiveRange
// km), marched in kAtmosphereAerialPerspectiveStepsPerSlice uniform steps per slice.
inline constexpr std::uint32_t kAtmosphereAerialPerspectiveSize = 32;
inline constexpr float kAtmosphereAerialPerspectiveRange = 32.0F; // km
inline constexpr std::uint32_t kAtmosphereAerialPerspectiveStepsPerSlice = 4;

// Scene units are metres; the atmosphere's are kilometres.
inline constexpr float kAtmosphereKilometresPerSceneUnit = 0.001F;

// AtmosphereParams::flags. Bit 0 describes the medium (has an atmosphere); bit 1 is per frame:
// the bound aerial-perspective volume has been written and the lit shader applies it.
inline constexpr std::uint32_t kAtmosphereFlagHasAtmosphere = 1;
inline constexpr std::uint32_t kAtmosphereFlagAerialPerspective = 2;

// The authored atmosphere (the version 2 scene's `sky` entry, ADR-0033 section 6): every other
// coefficient is the Earth default.
struct AtmosphereSettings {
    // Multiplies the Mie (aerosol) scattering and extinction; 1 = the Earth default.
    float aerosol_density = 1.0F;
    // Lambertian ground reflectance per channel, in [0, 1].
    glm::vec3 ground_albedo{0.0F, 0.0F, 0.0F};

    friend bool operator==(const AtmosphereSettings&, const AtmosphereSettings&) = default;
};

// nullptr when `settings` is usable, otherwise a static description of the first problem (a
// negative or non-finite aerosol density, an albedo channel outside [0, 1] or not finite).
[[nodiscard]] const char* atmosphere_settings_error(const AtmosphereSettings& settings) noexcept;

// The atmosphere parameter record (set 0, binding 14, rhi::kAtmosphereParamsSize bytes). Must match
// AtmosphereParams of shaders/atmosphere_params.slang (tests/test_shader_ports.cpp). Nine 16-byte
// rows; a vec3 is followed by the scalar that shares its row.
struct AtmosphereParams {
    float bottom_radius = 0.0F;      // km
    float top_radius = 0.0F;         // km
    float rayleigh_exp_scale = 0.0F; // density = exp(altitude * this), -1 / scale height
    float mie_exp_scale = 0.0F;
    float rayleigh_scattering[3] = {}; // 1/km
    float mie_phase_g = 0.0F;          // Cornette-Shanks asymmetry
    float mie_scattering[3] = {};
    float ozone_center = 0.0F; // km, altitude of the ozone tent's peak
    float mie_extinction[3] = {};
    float ozone_half_width = 0.0F; // km, the tent is zero this far from its peak
    float ozone_absorption[3] = {};
    float sun_angular_radius = 0.0F; // radians
    float ground_albedo[3] = {};
    std::uint32_t flags = 0;
    // The frame's sun and camera (0035:T002, couple_sun_to_atmosphere in the scene renderer): the
    // unit direction toward the sun, its illuminance (lux per channel) at the top of the
    // atmosphere and the camera in the planet frame (km, atmosphere_camera_position).
    float sun_direction[3] = {};
    float _pad0 = 0.0F;
    float sun_illuminance[3] = {};
    float _pad1 = 0.0F;
    float camera_position[3] = {};
    float _pad2 = 0.0F;
};

static_assert(sizeof(AtmosphereParams) == rhi::kAtmosphereParamsSize);
static_assert(offsetof(AtmosphereParams, bottom_radius) == 0);
static_assert(offsetof(AtmosphereParams, rayleigh_scattering) == 16);
static_assert(offsetof(AtmosphereParams, mie_phase_g) == 28);
static_assert(offsetof(AtmosphereParams, mie_scattering) == 32);
static_assert(offsetof(AtmosphereParams, mie_extinction) == 48);
static_assert(offsetof(AtmosphereParams, ozone_absorption) == 64);
static_assert(offsetof(AtmosphereParams, ground_albedo) == 80);
static_assert(offsetof(AtmosphereParams, flags) == 92);
static_assert(offsetof(AtmosphereParams, sun_direction) == 96);
static_assert(offsetof(AtmosphereParams, sun_illuminance) == 112);
static_assert(offsetof(AtmosphereParams, camera_position) == 128);

// The Earth defaults of ADR-0033 section 1 with `settings` applied (Mie scattering and extinction
// times aerosol_density, the ground albedo) and has_atmosphere set. `settings` must be valid
// (atmosphere_settings_error); invalid values are clamped into range.
[[nodiscard]] AtmosphereParams make_atmosphere_params(const AtmosphereSettings& settings) noexcept;

// True when the two records describe the same medium (every field the settings-dependent lookups
// read: radii, coefficients, scale heights, ozone, ground albedo and the has-atmosphere flag); the
// per-frame flags and the sun and camera rows are ignored.
[[nodiscard]] bool same_atmosphere_medium(const AtmosphereParams& a,
                                          const AtmosphereParams& b) noexcept;

// The medium at an altitude (km, clamped at 0).
struct AtmosphereMedium {
    glm::vec3 rayleigh_scattering{0.0F};
    glm::vec3 mie_scattering{0.0F};
    glm::vec3 scattering{0.0F}; // Rayleigh + Mie
    glm::vec3 extinction{0.0F}; // Rayleigh + Mie extinction + ozone absorption
};
[[nodiscard]] AtmosphereMedium sample_atmosphere_medium(const AtmosphereParams& params,
                                                        float altitude) noexcept;

// Phase functions (1/sr) of the cosine between the view and the light direction.
[[nodiscard]] float rayleigh_phase(float cos_theta) noexcept;
[[nodiscard]] float cornette_shanks_phase(float g, float cos_theta) noexcept;

// Distance along a unit ray from `origin` to the sphere of `radius` around the origin: the nearest
// non-negative hit, or a negative value when there is none.
[[nodiscard]] float ray_sphere_nearest(const glm::vec3& origin, const glm::vec3& direction,
                                       float radius) noexcept;

// Distance from a point at radius r along a direction of zenith cosine mu to the top of the
// atmosphere (the far hit; the point is inside the top sphere).
[[nodiscard]] float distance_to_top(const AtmosphereParams& params, float r, float mu) noexcept;

// Texel-centre remapping of a lookup of `size` texels: unit 0 and 1 land on the first and last
// texel centres (a texel index i is unit i / (size - 1)).
[[nodiscard]] float lookup_uv_from_unit(float unit, std::uint32_t size) noexcept;
[[nodiscard]] float lookup_unit_from_uv(float uv, std::uint32_t size) noexcept;

// Bruneton's transmittance mapping: (r, mu) of a ray that does not meet the ground to the lookup's
// unit coordinates (x from mu, y from r), and back.
[[nodiscard]] glm::vec2 transmittance_unit_from_r_mu(const AtmosphereParams& params, float r,
                                                     float mu) noexcept;
struct RadiusZenith {
    float r = 0.0F;
    float mu = 0.0F;
};
[[nodiscard]] RadiusZenith transmittance_r_mu_from_unit(const AtmosphereParams& params,
                                                        glm::vec2 unit) noexcept;

// Transmittance from a point at radius r to the top of the atmosphere along zenith cosine mu, by
// a midpoint march of `steps` steps.
[[nodiscard]] glm::vec3 reference_transmittance(const AtmosphereParams& params, float r, float mu,
                                                std::uint32_t steps) noexcept;

// The transmittance lookup's texel (x, y) as the GPU pass computes it
// (kAtmosphereTransmittanceSteps steps unless overridden): the texel centre's (r, mu), then
// reference_transmittance.
[[nodiscard]] glm::vec3
reference_transmittance_texel(const AtmosphereParams& params, std::uint32_t x, std::uint32_t y,
                              std::uint32_t steps = kAtmosphereTransmittanceSteps) noexcept;

// Transmittance toward the sun from a point at radius r with sun zenith cosine mu_s, zero when the
// planet hides the sun (the ray meets the ground).
[[nodiscard]] glm::vec3 reference_sun_transmittance(const AtmosphereParams& params, float r,
                                                    float mu_s, std::uint32_t steps) noexcept;

// The multiple-scattering lookup's (sun zenith cosine, altitude) for a texel and back.
[[nodiscard]] glm::vec2 multi_scattering_mu_s_altitude(const AtmosphereParams& params,
                                                       std::uint32_t x, std::uint32_t y) noexcept;

// Sphere direction i of n (a spherical Fibonacci set, the same in the GPU pass).
[[nodiscard]] glm::vec3 multi_scattering_direction(std::uint32_t i, std::uint32_t n) noexcept;

// Hillaire's isotropic multiple-scattering term Psi_ms (luminance per unit sun illuminance) at a
// point at `altitude` with sun zenith cosine mu_s: second-order in-scattering L2 averaged over
// kAtmosphereMultiScatteringDirections directions (each marched in kAtmosphereMultiScatteringSteps
// steps, with the ground bounce) divided by (1 - f_ms). The sun transmittance at each sample is
// reference_sun_transmittance with `transmittance_steps` steps (the GPU reads its lookup instead).
[[nodiscard]] glm::vec3 reference_multi_scattering(const AtmosphereParams& params, float mu_s,
                                                   float altitude,
                                                   std::uint32_t transmittance_steps) noexcept;

// A tabulated multiple-scattering lookup (kAtmosphereMultiScatteringSize squared texels, row-major,
// y = altitude), bilinearly sampled like the GPU lookup.
struct MultiScatteringTable {
    std::uint32_t size = 0;
    std::vector<glm::vec3> texels;
    [[nodiscard]] glm::vec3 sample(const AtmosphereParams& params, float mu_s,
                                   float altitude) const noexcept;
};
[[nodiscard]] MultiScatteringTable
build_reference_multi_scattering(const AtmosphereParams& params, std::uint32_t transmittance_steps);

// Luminance and transmittance along a view ray (single scattering with the sun of unit illuminance
// along `sun_direction`, plus multiple scattering from `multi_scattering` when it is not null),
// marched in `steps` steps from `origin` to the ground or the top of the atmosphere.
struct ScatteringResult {
    glm::vec3 luminance{0.0F};
    glm::vec3 transmittance{1.0F};
};
[[nodiscard]] ScatteringResult
integrate_reference_scattering(const AtmosphereParams& params, const glm::vec3& origin,
                               const glm::vec3& direction, const glm::vec3& sun_direction,
                               std::uint32_t steps, std::uint32_t transmittance_steps,
                               const MultiScatteringTable* multi_scattering) noexcept;

// The camera in the planet frame (km): a scene position in metres (scene +y is the planet's up)
// placed above the planet's north pole, its altitude clamped into
// [kAtmosphereGroundOffset, height - kAtmosphereGroundOffset] so every view ray starts strictly
// inside the atmosphere. Only the altitude matters at scene scale: x and z are ignored. A
// non-finite height counts as 0.
[[nodiscard]] glm::vec3 atmosphere_camera_position(const AtmosphereParams& params,
                                                   const glm::vec3& scene_position) noexcept;

// Transmittance toward the sun from the camera (km, planet frame) along `to_sun` (unit): a direct
// march with the transmittance lookup's step count (kAtmosphereTransmittanceSteps), so it differs
// from a sample of the half-float lookup only by its interpolation; zero when the planet hides
// the sun. The atmosphere's attenuation of the scene's direct sunlight (ADR-0033 section 5).
[[nodiscard]] glm::vec3 sun_transmittance_at(const AtmosphereParams& params,
                                             const glm::vec3& camera_position,
                                             const glm::vec3& to_sun) noexcept;

// The sky-view mapping (0035:T002; shared with atmosphere_common.slang). A view of zenith cosine
// `mu` and of azimuth cosine `cos_azimuth` relative to the sun (both measured about the local up
// vector), seen from radius r, maps to unit coordinates: x = sqrt((1 - cos_azimuth) / 2), so x 0
// looks toward the sun and x 1 away from it; y puts the horizon of radius r at 0.5, the zenith at 0
// and the nadir at 1, with a square-root compression on both sides that gives the horizon the
// most texels. Texel (i, j) of the lookup is unit (i / (width - 1), j / (height - 1)).
struct SkyViewDirection {
    float mu = 1.0F;          // view zenith cosine
    float cos_azimuth = 1.0F; // cosine of the view's azimuth relative to the sun's
};
[[nodiscard]] glm::vec2 sky_view_unit_from_view(const AtmosphereParams& params, float r,
                                                SkyViewDirection view) noexcept;
[[nodiscard]] SkyViewDirection sky_view_view_from_unit(const AtmosphereParams& params, float r,
                                                       glm::vec2 unit) noexcept;

// The sky-view lookup's texel (x, y) as the GPU pass computes it, for the camera and sun rows of
// `params` (the sun's illuminance is ignored: the texel is per unit illuminance): the texel's view
// direction marched from the camera with integrate_reference_scattering in `steps` steps (the GPU
// reads its transmittance and multiple-scattering lookups where this computes them).
[[nodiscard]] glm::vec3
reference_sky_view_texel(const AtmosphereParams& params, std::uint32_t x, std::uint32_t y,
                         std::uint32_t steps, std::uint32_t transmittance_steps,
                         const MultiScatteringTable* multi_scattering) noexcept;

// The aerial-perspective volume's distance mapping (0035:T002a; shared with
// atmosphere_common.slang): slice coordinate w in [0, 1] lies at kAtmosphereAerialPerspectiveRange
// * w^2 km from the camera, so the near slices are the thinnest; texel z holds the slice at its
// centre w = (z + 0.5) / kAtmosphereAerialPerspectiveSize. The inverse clamps into [0, 1].
[[nodiscard]] float aerial_perspective_slice_distance(float w) noexcept;
[[nodiscard]] float aerial_perspective_slice_coordinate(float distance) noexcept;
// The world ray (unit) of the volume's texel column (x, y) for the camera ray basis of
// scene_renderer::background_basis: the texel centre's NDC (x right, y down) looks along
// forward + ndc.x * right_scaled - ndc.y * up_scaled.
[[nodiscard]] glm::vec3 aerial_perspective_ray(const glm::vec3& forward,
                                               const glm::vec3& right_scaled,
                                               const glm::vec3& up_scaled, std::uint32_t x,
                                               std::uint32_t y) noexcept;
// One column of the volume as the GPU pass computes it, for the camera and sun rows of `params`:
// along `direction` (unit, the planet frame's axes, which are the scene's) from the camera, the
// in-scattered luminance per unit sun illuminance (single scattering plus multiple scattering from
// `multi_scattering` when it is not null) and the mean transmittance at each slice's distance,
// kAtmosphereAerialPerspectiveStepsPerSlice uniform steps per slice. The march ignores the
// planet's ground (the scene's geometry ends the ray; below the ground the medium and the lookups
// are taken at the ground) and stops at the top of the atmosphere.
[[nodiscard]] std::vector<glm::vec4>
reference_aerial_perspective_column(const AtmosphereParams& params, const glm::vec3& direction,
                                    std::uint32_t transmittance_steps,
                                    const MultiScatteringTable* multi_scattering);
} // namespace aurore::lighting
