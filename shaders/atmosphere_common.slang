// atmosphere_common.slang - the atmosphere model shared by the lookup passes, the sky background and
// the lit shader's aerial perspective (ADR-0033 sections 1 and 3, 0035:T001a, T002 and T002a): the
// medium, the ray/sphere helpers, Bruneton's transmittance mapping and the energy-conserving march
// step. Each function mirrors the CPU reference of
// engine/lighting/src/atmosphere.cpp (the test oracle), so a change here needs the same change
// there.
import layouts.atmosphere;

static const float kAtmospherePi = 3.14159265358979;
static const float kAtmosphereIsotropicPhase = 1.0 / (4.0 * kAtmospherePi);
static const float kAtmosphereMinExtinction = 1e-9;
// Multiple-scattering rays start at least this far (km) above the ground.
static const float kAtmosphereGroundOffset = 0.01;
// Scene units are metres; the atmosphere's are kilometres.
static const float kAtmosphereKilometresPerSceneUnit = 0.001;
// The aerial-perspective volume (lighting::kAtmosphereAerialPerspective*, 0035:T002a).
static const float kAtmosphereAerialPerspectiveRange = 32.0; // km

// What lights the air: the key light, and with kAtmosphereFlagNight the other of sun and moon.
struct AtmosphereSource {
    float3 direction; // unit, toward it
    float3 illuminance;
    float lookup_scale; // AtmosphereParams::sun_lookup_scale
};

AtmosphereSource atmosphere_source(AtmosphereParams params, uint index) {
    AtmosphereSource source;
    source.direction = index == 0u ? params.sun_direction : params.other_direction;
    source.illuminance = index == 0u ? params.sun_illuminance : params.other_illuminance;
    source.lookup_scale = index == 0u ? params.sun_lookup_scale : params.other_lookup_scale;
    return source;
}

struct AtmosphereMedium {
    float3 rayleigh_scattering;
    float3 mie_scattering;
    float3 scattering;
    float3 extinction;
};

AtmosphereMedium sample_atmosphere_medium(AtmosphereParams params, float altitude) {
    const float h = max(altitude, 0.0);
    const float rayleigh_density = exp(h * params.rayleigh_exp_scale);
    const float mie_density = exp(h * params.mie_exp_scale);
    const float ozone_density = params.ozone_half_width > 0.0
        ? max(0.0, 1.0 - abs(h - params.ozone_center) / params.ozone_half_width)
        : 0.0;
    AtmosphereMedium medium;
    medium.rayleigh_scattering = params.rayleigh_scattering * rayleigh_density;
    medium.mie_scattering = params.mie_scattering * mie_density;
    medium.scattering = medium.rayleigh_scattering + medium.mie_scattering;
    medium.extinction = medium.rayleigh_scattering + params.mie_extinction * mie_density +
                        params.ozone_absorption * ozone_density;
    return medium;
}

// The nearest non-negative hit distance of a unit ray with the sphere of `radius` around the
// origin, or -1.
float ray_sphere_nearest(float3 origin, float3 direction, float radius) {
    const float b = dot(origin, direction);
    const float c = dot(origin, origin) - radius * radius;
    const float discriminant = b * b - c;
    if (discriminant < 0.0) {
        return -1.0;
    }
    const float root = sqrt(discriminant);
    const float near_hit = -b - root;
    if (near_hit >= 0.0) {
        return near_hit;
    }
    const float far_hit = -b + root;
    return far_hit >= 0.0 ? far_hit : -1.0;
}

float atmosphere_distance_to_top(AtmosphereParams params, float r, float mu) {
    const float discriminant = r * r * (mu * mu - 1.0) + params.top_radius * params.top_radius;
    return max(0.0, -r * mu + sqrt(max(discriminant, 0.0)));
}

// sqrt(1 - (bottom / r)^2): the sun is hidden below zenith cosine -this.
float planet_horizon_sine(AtmosphereParams params, float r) {
    const float ratio = r > 0.0 ? params.bottom_radius / r : 1.0;
    return sqrt(max(0.0, 1.0 - ratio * ratio));
}

// Unit 0 and 1 land on the first and last texel centres of a lookup of `size` texels.
float lookup_uv_from_unit(float unit, float size) {
    return 0.5 / size + unit * (1.0 - 1.0 / size);
}

float2 transmittance_unit_from_r_mu(AtmosphereParams params, float r, float mu) {
    const float bottom2 = params.bottom_radius * params.bottom_radius;
    const float h = sqrt(params.top_radius * params.top_radius - bottom2);
    const float rho = sqrt(max(r * r - bottom2, 0.0));
    const float d = atmosphere_distance_to_top(params, r, mu);
    const float d_min = params.top_radius - r;
    const float d_max = rho + h;
    const float x_mu = d_max > d_min ? (d - d_min) / (d_max - d_min) : 0.0;
    return float2(saturate(x_mu), saturate(rho / h));
}

// (r, mu) of the transmittance lookup's unit coordinates.
float2 transmittance_r_mu_from_unit(AtmosphereParams params, float2 unit) {
    const float bottom2 = params.bottom_radius * params.bottom_radius;
    const float h = sqrt(params.top_radius * params.top_radius - bottom2);
    const float rho = h * unit.y;
    const float r = sqrt(rho * rho + bottom2);
    const float d_min = params.top_radius - r;
    const float d_max = rho + h;
    const float d = d_min + unit.x * (d_max - d_min);
    const float mu = d == 0.0 ? 1.0 : (h * h - rho * rho - d * d) / (2.0 * r * d);
    return float2(r, clamp(mu, -1.0, 1.0));
}

// The integral over a segment of length dt of S * exp(-extinction * s) ds, per channel.
float3 segment_integral(float3 source, float3 extinction, float3 segment_transmittance, float dt) {
    float3 result;
    [unroll]
    for (int c = 0; c < 3; ++c) {
        result[c] = extinction[c] > kAtmosphereMinExtinction
            ? (source[c] - source[c] * segment_transmittance[c]) / extinction[c]
            : source[c] * dt;
    }
    return result;
}

// Phase functions (1/sr) of the cosine between the view and the light direction.
float rayleigh_phase(float cos_theta) {
    return 3.0 / (16.0 * kAtmospherePi) * (1.0 + cos_theta * cos_theta);
}

float cornette_shanks_phase(float g, float cos_theta) {
    const float g2 = g * g;
    const float denominator = (2.0 + g2) * pow(1.0 + g2 - 2.0 * g * cos_theta, 1.5);
    return 3.0 / (8.0 * kAtmospherePi) * (1.0 - g2) * (1.0 + cos_theta * cos_theta) / denominator;
}

// The transmittance lookup's uv for (r, mu) of a ray that does not meet the ground.
float2 transmittance_lookup_uv(AtmosphereParams params, float r, float mu, float2 size) {
    const float2 unit = transmittance_unit_from_r_mu(params, r, mu);
    return float2(lookup_uv_from_unit(unit.x, size.x), lookup_uv_from_unit(unit.y, size.y));
}

// The multiple-scattering lookup's uv for a sun zenith cosine and an altitude (km).
float2 multi_scattering_lookup_uv(AtmosphereParams params, float mu_s, float altitude, float size) {
    const float x = saturate((mu_s + 1.0) * 0.5);
    const float y = saturate(altitude / (params.top_radius - params.bottom_radius));
    return float2(lookup_uv_from_unit(x, size), lookup_uv_from_unit(y, size));
}

// The multiple scattering between two neighbours along the source's zenith cosine `mu_s`, for a sky with
// a clock. The light of a source below the horizon falls by a constant factor for each degree. A linear
// mix of the lookup's steps of 3.7 degrees is up to 6 times too bright there, and the dusk would
// change its speed at every one of them.
float3 mix_multi_scattering(float3 low, float3 high, float t, float mu_s) {
    const float least = 1e-8; // below what a half float holds
    const float3 falling = exp(lerp(log(max(low, least)), log(max(high, least)), t));
    return lerp(falling, lerp(low, high, t), smoothstep(-0.05, 0.03, mu_s));
}

float3 sample_multi_scattering_at_night(Texture2D<float4> lookup, SamplerState linear_clamp,
                                        AtmosphereParams params, float mu_s, float altitude,
                                        float size) {
    const float x = saturate((mu_s + 1.0) * 0.5) * (size - 1.0);
    const float first = min(floor(x), size - 2.0);
    const float v = multi_scattering_lookup_uv(params, mu_s, altitude, size).y;
    return mix_multi_scattering(
        lookup.SampleLevel(linear_clamp, float2((first + 0.5) / size, v), 0.0).rgb,
        lookup.SampleLevel(linear_clamp, float2((first + 1.5) / size, v), 0.0).rgb, x - first, mu_s);
}

// With a clock a sun or moon sets behind a soft edge: over its last two degrees (lighting::kSettingSine)
// a point loses the light, instead of all points at one height at once.
static const float kSettingSine = 0.035;

float setting_strength(AtmosphereParams params, float r, float mu_s) {
    return smoothstep(0.0, kSettingSine, mu_s + planet_horizon_sine(params, r));
}

// The sky-view mapping (lighting::sky_view_unit_from_view and its inverse): x from the view's
// azimuth cosine relative to the sun, y from its zenith angle with the horizon of radius r at 0.5.
float horizon_zenith_angle(AtmosphereParams params, float r) {
    return acos(-planet_horizon_sine(params, r));
}

float2 sky_view_unit_from_view(AtmosphereParams params, float r, float mu, float cos_azimuth) {
    const float horizon = horizon_zenith_angle(params, r);
    const float theta = acos(clamp(mu, -1.0, 1.0));
    float y;
    if (theta <= horizon) {
        y = 0.5 * (1.0 - sqrt(max(0.0, 1.0 - theta / horizon)));
    } else {
        y = 0.5 + 0.5 * sqrt(max(0.0, (theta - horizon) / (kAtmospherePi - horizon)));
    }
    const float x = sqrt(saturate((1.0 - cos_azimuth) * 0.5));
    return float2(x, saturate(y));
}

// (mu, cos_azimuth) of the sky-view unit coordinates.
float2 sky_view_view_from_unit(AtmosphereParams params, float r, float2 unit) {
    const float horizon = horizon_zenith_angle(params, r);
    const float y = saturate(unit.y);
    float theta;
    if (y < 0.5) {
        const float s = 1.0 - 2.0 * y;
        theta = horizon * (1.0 - s * s);
    } else {
        const float s = 2.0 * y - 1.0;
        theta = horizon + s * s * (kAtmospherePi - horizon);
    }
    const float x = saturate(unit.x);
    return float2(cos(theta), 1.0 - 2.0 * x * x);
}

// The sky view's uv along `ray` for a source: `up` is the planet's at the camera, `r` its radius.
// The azimuth relative to the source is about `up`, and 0 when either is vertical.
float2 sky_view_lookup_uv(AtmosphereParams params, float r, float3 up, float3 ray,
                          float3 source_direction, float2 size) {
    const float mu = dot(ray, up);
    const float3 ray_flat = ray - up * mu;
    const float3 source_flat = source_direction - up * dot(source_direction, up);
    const float flat_lengths = length(ray_flat) * length(source_flat);
    const float cos_azimuth =
        flat_lengths > 1e-6 ? clamp(dot(ray_flat, source_flat) / flat_lengths, -1.0, 1.0) : 1.0;
    const float2 unit = sky_view_unit_from_view(params, r, mu, cos_azimuth);
    return float2(lookup_uv_from_unit(unit.x, size.x), lookup_uv_from_unit(unit.y, size.y));
}

// Sphere direction i of n (a spherical Fibonacci set), y up.
float3 multi_scattering_direction(uint i, uint n) {
    const float golden_angle = kAtmospherePi * (3.0 - sqrt(5.0));
    const float y = 1.0 - (2.0 * float(i) + 1.0) / float(n);
    const float radius = sqrt(max(0.0, 1.0 - y * y));
    const float phi = golden_angle * float(i);
    return float3(radius * cos(phi), y, radius * sin(phi));
}

// The aerial-perspective volume's distance mapping (lighting::aerial_perspective_slice_distance and
// its inverse): slice coordinate w lies at kAtmosphereAerialPerspectiveRange * w^2 km.
float aerial_perspective_slice_distance(float w) {
    return kAtmosphereAerialPerspectiveRange * w * w;
}

float aerial_perspective_slice_coordinate(float distance) {
    return distance > 0.0 ? sqrt(min(distance / kAtmosphereAerialPerspectiveRange, 1.0)) : 0.0;
}
