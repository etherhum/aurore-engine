// fog_common.slang - the volumetric height fog's maths on the GPU (ADR-0034 sections 1, 3 and 4,
// 0036:T002). Included (never compiled alone) by the fog passes and the post pass. Every function
// mirrors its CPU reference in engine/lighting/src/fog.cpp (the test oracle) and keeps its name.
import layouts.fog;
import layouts.lighting;
#include "punctual_light.slang"

static const float kFogPi = 3.14159265358979;
static const float kFogMaxAnisotropy = 0.99;

// height_fog_extinction: the extinction (1/m) at a height, without the noise.
float height_fog_extinction(FogParams params, float height) {
    const float above = height - params.base_height;
    if (above <= 0.0) {
        return params.density;
    }
    return params.density * exp(-params.height_falloff * above);
}

// (1 - exp(-x)) / x for x >= 0, 1 at 0, without the cancellation of 1 - exp(-x) for a small x
// (the float form of fog.cpp's one_minus_exp_over_x: a two-term series below 1e-3).
float fog_one_minus_exp_over_x(float x) {
    if (x < 1e-3) {
        return 1.0 - 0.5 * x + x * x / 6.0;
    }
    return (1.0 - exp(-x)) / x;
}

// One piece of the ray on one side of the base height (fog.cpp's piece_optical_depth).
float fog_piece_optical_depth(FogParams params, bool above, float length, float low_height,
                              float rise) {
    if (!above) {
        return params.density * length;
    }
    return params.density * exp(-params.height_falloff * low_height) * length *
           fog_one_minus_exp_over_x(params.height_falloff * rise);
}

// height_fog_optical_depth: the closed-form optical depth along a ray over [0, distance], split
// where the ray crosses the base height.
float height_fog_optical_depth(FogParams params, float3 origin, float3 direction, float distance) {
    if (!(distance > 0.0)) {
        return 0.0;
    }
    const float h0 = origin.y - params.base_height;
    const float h1 = h0 + direction.y * distance;
    if ((h0 >= 0.0) == (h1 >= 0.0)) {
        return fog_piece_optical_depth(params, h0 >= 0.0, distance, min(h0, h1), abs(h1 - h0));
    }
    const float t_cross = -h0 / direction.y;
    return fog_piece_optical_depth(params, h0 >= 0.0, t_cross, 0.0, abs(h0)) +
           fog_piece_optical_depth(params, h1 >= 0.0, distance - t_cross, 0.0, abs(h1));
}

// henyey_greenstein_phase: the phase (1/sr) at the cosine between the view direction and the
// direction toward the light.
float henyey_greenstein_phase(float g, float cos_theta) {
    const float gc = clamp(g, -kFogMaxAnisotropy, kFogMaxAnisotropy);
    const float c = clamp(cos_theta, -1.0, 1.0);
    const float g2 = gc * gc;
    const float denominator = max(1.0 + g2 - 2.0 * gc * c, 1e-12);
    return (1.0 - g2) / (4.0 * kFogPi * denominator * sqrt(denominator));
}

// punctual_light_scattering: what a point light or a spot brings to `position`, seen along
// `view_direction`, through the phase of what floats there: the fog, a drop or a grain of dust.
float3 punctual_light_scattering(LightData light, float anisotropy, float3 position,
                                 float3 view_direction) {
    const float3 to_light = light.position_or_direction - position;
    const float distance = length(to_light);
    const float3 toward_light = to_light / max(distance, 1e-4);
    return light.color * (light.intensity * punctual_light_attenuation(light, toward_light, distance) *
                          henyey_greenstein_phase(anisotropy, dot(view_direction, toward_light)));
}

// fog_light_radiance: the same in the fog, which shows as much of the light as its fog strength says.
float3 fog_light_radiance(FogParams params, LightData light, float3 position, float3 view_direction) {
    return punctual_light_scattering(light, params.anisotropy, position, view_direction) *
           light.fog_strength;
}

// fog_slice_distance / fog_slice_coordinate: the exponential depth mapping of the volume.
float fog_slice_distance(FogParams params, float w) {
    const float near = params.near_distance;
    const float far = params.volumetric_distance;
    if (!(far > near) || !(near > 0.0)) {
        return near;
    }
    return near * pow(far / near, saturate(w));
}

float fog_slice_coordinate(FogParams params, float distance) {
    const float near = params.near_distance;
    const float far = params.volumetric_distance;
    if (!(far > near) || !(near > 0.0) || !(distance > near)) {
        return 0.0;
    }
    return saturate(log(distance / near) / log(far / near));
}

float fog_slice_start(FogParams params, uint z) {
    if (z == 0u || params.slice_count == 0u) {
        return 0.0;
    }
    return fog_slice_distance(params, float(z) / float(params.slice_count));
}

float fog_slice_end(FogParams params, uint z) {
    if (params.slice_count == 0u) {
        return 0.0;
    }
    return fog_slice_distance(params, float(z + 1u) / float(params.slice_count));
}

// fog_froxel_distance: where the injection pass samples texel slice z.
float fog_froxel_distance(FogParams params, uint z) {
    return fog_slice_distance(params, (float(z) + 0.5) / float(max(params.slice_count, 1u)));
}

// The second form of fog_froxel_distance (0036:T002a): sampled at (z + jitter) / slice_count.
float fog_froxel_distance(FogParams params, uint z, float jitter) {
    return fog_slice_distance(params,
                              (float(z) + saturate(jitter)) / float(max(params.slice_count, 1u)));
}

// fog_reproject (0036:T002a): the coordinate of `point` in the previous frame's volume through the
// previous camera (to_previous's rows, previous_position), or false when it is behind that camera,
// outside its view or beyond the volumetric distance.
bool fog_reproject(FogParams params, float3 row0, float3 row1, float3 row2,
                   float3 previous_position, float3 point, out float3 coordinate) {
    coordinate = float3(0.0, 0.0, 0.0);
    const float3 offset = point - previous_position;
    const float3 projected = float3(dot(row0, offset), dot(row1, offset), dot(row2, offset));
    if (!(projected.z > 0.0)) {
        return false;
    }
    const float2 uv = (projected.xy / projected.z) * 0.5 + 0.5;
    const float distance = length(offset);
    if (!(uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0) ||
        !(distance <= params.volumetric_distance)) {
        return false;
    }
    coordinate = float3(uv, fog_slice_coordinate(params, distance));
    return true;
}

// The cluster grid (lighting/cluster_config.hpp, lit_common.slang's copy).

// fog_cluster_index (0036:T002b): the cluster cell of screen position uv (y down) at view depth
// view_z, the lit shader's screen tile by logarithmic depth slice, clamped into the grid.
uint fog_cluster_index(float2 uv, float view_z, float near_plane, float far_plane) {
    const uint tile_x = min(uint(max(uv.x, 0.0) * float(kClusterGridX)), kClusterGridX - 1);
    const uint tile_y = min(uint(max(uv.y, 0.0) * float(kClusterGridY)), kClusterGridY - 1);
    uint slice = 0;
    if (near_plane > 0.0 && far_plane > near_plane) {
        const float depth = max(view_z, near_plane);
        const float log_ratio = log(depth / near_plane) / log(far_plane / near_plane);
        slice = min(uint(max(log_ratio, 0.0) * float(kClusterGridZ)), kClusterGridZ - 1);
    }
    return tile_x + tile_y * kClusterGridX + slice * kClusterGridX * kClusterGridY;
}

// The noise's period in lattice cells (lighting::kFogNoisePeriod).

// fog.cpp's lattice_value, bit for bit: the corner wrapped to the period, a linear mix and a 32-bit
// avalanche; 24 bits as a float in [0, 1). The corners arrive already in [0, period].
float fog_lattice_value(uint x, uint y, uint z) {
    uint h = (x % kFogNoisePeriod) * 0x8da6b343u + (y % kFogNoisePeriod) * 0xd8163841u +
             (z % kFogNoisePeriod) * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return float(h >> 8) * (1.0 / 16777216.0);
}

float fog_quintic_fade(float t) {
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

// fog_noise: tiling 3D value noise in [0, 1) at p (lattice units).
float fog_noise(float3 p) {
    const float3 cell = floor(p);
    const float3 f = p - cell;
    const float period = float(kFogNoisePeriod);
    const float3 wrapped = cell - period * floor(cell / period);
    const uint x = uint(wrapped.x);
    const uint y = uint(wrapped.y);
    const uint z = uint(wrapped.z);
    const float3 t = float3(fog_quintic_fade(f.x), fog_quintic_fade(f.y), fog_quintic_fade(f.z));
    const float x00 = lerp(fog_lattice_value(x, y, z), fog_lattice_value(x + 1u, y, z), t.x);
    const float x10 = lerp(fog_lattice_value(x, y + 1u, z), fog_lattice_value(x + 1u, y + 1u, z), t.x);
    const float x01 = lerp(fog_lattice_value(x, y, z + 1u), fog_lattice_value(x + 1u, y, z + 1u), t.x);
    const float x11 =
        lerp(fog_lattice_value(x, y + 1u, z + 1u), fog_lattice_value(x + 1u, y + 1u, z + 1u), t.x);
    return lerp(lerp(x00, x10, t.y), lerp(x01, x11, t.y), t.z);
}

// fog_density_modulation: the noise's density factor at `position` for the drift `noise_offset`.
float fog_density_modulation(FogParams params, float3 position, float3 noise_offset) {
    if (!(params.noise_strength > 0.0) || !(params.noise_scale > 0.0)) {
        return 1.0;
    }
    const float n = fog_noise(position / params.noise_scale - noise_offset);
    return max(0.0, 1.0 + params.noise_strength * (2.0 * n - 1.0));
}
