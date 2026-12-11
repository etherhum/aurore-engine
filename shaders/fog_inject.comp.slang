// fog_inject.comp.slang - ADR-0034 sections 1, 3, 4 and 5 (0036:T002, T002a): the per-frame
// injection of the volumetric height fog's medium and lighting into the camera froxel volume. One
// thread per froxel (x, y, z): the ray through the centre of screen column (x, y) (the camera's view
// rays in the push constants, lighting::FogViewRays) is sampled at fog_froxel_distance(z, jitter)
// from the camera, the frame's Halton jitter inside the slice, and the froxel receives the height
// fog's extinction (a), modulated by the animated tiling noise, and the radiance it scatters toward
// the camera (rgb): albedo * extinction * (the sun's illuminance, shadowed by one comparison sample
// of the cascaded shadow map, times the Henyey-Greenstein phase, plus the sky's mean radiance
// through the isotropic phase, plus, when the frame's clusters are valid, the point lights of the
// froxel's cluster cell, unshadowed, with the same phase, 0036:T002b). Pre-exposed like the lit shaders' radiance (ADR-0034 section 2
// amendment): rgb is multiplied by the scene's exposure, so RGBA16F holds it. With a usable history
// (kFogInjectHistory) the result is blended with the previous frame's injected volume, sampled where
// the froxel's centre lies in the previous camera's volume (lighting::fog_reproject), with
// lighting::kFogHistoryWeight for the new frame; a froxel that reprojects outside keeps the new
// value. Mirrors lighting::fog_point_medium, fog_density_modulation and fog_temporal_blend (the CPU
// oracle). Reads set 0 (the lights, the cascades and shadow map, the environment record, the fog
// record) and the history through the compute set's sampled-volume slot; writes its storage-volume
// slot; the shadow map is in ComputeShaderReadOnly while this runs.
#include "environment_params.slang"
#include "fog_common.slang"

// Must match aurore::lighting::LightData (lit_common.slang's copy, std430).
struct LightData {
    float3 position_or_direction;
    float range;
    float3 color;
    float intensity;
    uint type;
    float _pad0;
    float _pad1;
    float _pad2;
};

// Must match aurore::shadows::ShadowCascadeData (lit_common.slang's copy, std430).
struct ShadowCascadeData {
    float4x4 view_projection;
    float far_split_depth;
    float texel_world_size; // m: one shadow-map texel of this cascade (0038:T005b)
    float _pad1;
    float _pad2;
};

// lit_common.slang's constants (engine/shadows/cascade_data.hpp).
static const uint kCascadeCount = 4;
static const float kShadowBiasMin = 0.0015;
static const float kShadowFadeFraction = 0.1; // lit_common.slang's (ADR-0036 section 3)

// The lit shader's ambient term without an environment (lit_common.slang's kAmbientColor).
static const float3 kAmbientColor = float3(0.03, 0.03, 0.035) * kRelativeIntensityScale;

[[vk::binding(2, 0)]]
StructuredBuffer<LightData> lights;

// Must match aurore::lighting::ClusterLightRange (light_culling.comp.slang's copy).
struct ClusterLightRange {
    uint offset;
    uint count;
};

static const uint kLightTypePoint = 1;

// The clustered culling pass's output (0036:T002b), written earlier in the frame.
[[vk::binding(3, 0)]]
StructuredBuffer<ClusterLightRange> clusterRanges;

[[vk::binding(4, 0)]]
StructuredBuffer<uint> lightIndexList;

[[vk::binding(5, 0)]]
StructuredBuffer<ShadowCascadeData> shadowCascades;

[[vk::binding(6, 0)]]
Sampler2DArrayShadow shadowMap;

[[vk::binding(9, 0)]]
StructuredBuffer<EnvironmentParams> environmentParams;

[[vk::binding(16, 0)]]
StructuredBuffer<FogParams> fog;

// The previous frame's injected volume (read only when the push constants' flags say so).
[[vk::binding(3, 1)]]
Sampler3D<float4> history;

[[vk::binding(4, 1)]] [format("rgba16f")]
RWTexture3D<float4> destination;

// lighting::kFogHistoryWeight: the new frame's weight in the exponential blend.
static const float kFogHistoryWeight = 0.05;
static const uint kFogInjectShadows = 1; // the frame's cascades are valid (shadows active)
static const uint kFogInjectHistory = 2; // the history is usable (blend with it)
static const uint kFogInjectPointLights = 4; // the frame's light clusters are valid (0036:T002b)

// Matches aurore::scene_renderer's FogInjectPushConstants (128 B): the current camera's view rays
// (lighting::FogViewRays), the previous camera (its position and the rows of
// lighting::fog_reprojection_matrix) and, in the spare fourth components, the volume size, the
// jitter, the flags, the noise drift (lighting::fog_noise_offset) and the camera's near and far
// planes for the cluster lookup (0036:T002b).
struct PushConstants {
    float3 camera_position;
    uint size; // width | height << 16
    float3 ray_centre;
    float jitter; // lighting::fog_frame_jitter, in [0, 1)
    float3 ray_right;
    uint flags; // kFogInjectShadows | kFogInjectHistory
    float3 ray_up;
    float noise_offset_x;
    float3 previous_position;
    float noise_offset_y;
    float3 to_previous_row0;
    float noise_offset_z;
    float3 to_previous_row1;
    float near_plane;
    float3 to_previous_row2;
    float far_plane;
};

[[vk::push_constant]]
PushConstants pc;

// lighting::fog_column_direction: the unit direction from the camera through the centre of volume
// column (x, y) of a width x height volume.
float3 fog_column_direction(uint2 column, uint width, uint height) {
    const float2 ndc = (float2(column) + 0.5) / float2(width, height) * 2.0 - 1.0;
    return normalize(pc.ray_centre + ndc.x * pc.ray_right + ndc.y * pc.ray_up);
}

// One comparison sample of the cascaded shadow map (1 lit, 0 shadowed), cascades selected like
// lit_common.slang's compute_shadow_factor, without its normal offset and slope bias.
float sun_visibility(float3 position) {
    if ((pc.flags & kFogInjectShadows) == 0u) {
        return 1.0;
    }
    const float view_z = dot(position - pc.camera_position, normalize(pc.ray_centre));
    // Beyond the shadow distance (the last cascade's end, ADR-0036 section 3) the sun is unshadowed,
    // faded out like lit_common.slang's compute_shadow_factor.
    const float shadow_end = shadowCascades[kCascadeCount - 1].far_split_depth;
    if (view_z >= shadow_end) {
        return 1.0;
    }
    const float fade =
        saturate((view_z - shadow_end * (1.0 - kShadowFadeFraction)) /
                 max(shadow_end * kShadowFadeFraction, 1e-4));
    uint cascade_index = kCascadeCount - 1;
    for (uint i = 0; i < kCascadeCount; ++i) {
        if (view_z <= shadowCascades[i].far_split_depth) {
            cascade_index = i;
            break;
        }
    }
    const float4 light_clip =
        mul(float4(position, 1.0), shadowCascades[cascade_index].view_projection);
    const float3 light_ndc = light_clip.xyz / light_clip.w;
    const float2 shadow_uv = light_ndc.xy * 0.5 + 0.5;
    return lerp(shadowMap.SampleCmpLevelZero(float3(shadow_uv, float(cascade_index)),
                                             light_ndc.z - kShadowBiasMin),
                1.0, fade);
}

[shader("compute")][numthreads(4, 4, 4)] void main(uint3 id : SV_DispatchThreadID) {
    const FogParams params = fog[0];
    const uint width = pc.size & 0xffffu;
    const uint height = pc.size >> 16;
    if (id.x >= width || id.y >= height || id.z >= params.slice_count) {
        return;
    }
    const float3 direction = fog_column_direction(id.xy, width, height);
    const float3 position =
        pc.camera_position + direction * fog_froxel_distance(params, id.z, pc.jitter);
    const float3 noise_offset = float3(pc.noise_offset_x, pc.noise_offset_y, pc.noise_offset_z);
    const float extinction = height_fog_extinction(params, position.y) *
                             fog_density_modulation(params, position, noise_offset);

    const EnvironmentParams environment = environmentParams[0];
    const float3 ambient = (environment.flags & kEnvironmentFlagHasEnvironment) != 0u
                               ? max(environment.diffuse_sh[0].rgb, float3(0.0, 0.0, 0.0)) *
                                     environment.intensity
                               : kAmbientColor;
    float3 incident = ambient;
    const LightData sun = lights[0];
    const float travel_length = length(sun.position_or_direction);
    if (sun.intensity > 0.0 && travel_length > 0.0) {
        const float3 toward_sun = -sun.position_or_direction / travel_length;
        incident += sun.color * sun.intensity * sun_visibility(position) *
                    henyey_greenstein_phase(params.anisotropy, dot(direction, toward_sun));
    }
    if ((pc.flags & kFogInjectPointLights) != 0u) {
        // The point lights of the froxel's cluster cell (lighting::fog_cluster_index, the cell the
        // lit shader reads at the same screen position and depth), unshadowed, in candela
        // (lighting::fog_point_light_radiance).
        const float2 uv = (float2(id.xy) + 0.5) / float2(width, height);
        const float view_z = dot(position - pc.camera_position, normalize(pc.ray_centre));
        // Beyond the clusters' range (far_plane, SceneRenderer's cluster_range, ADR-0036 section 4)
        // no point light reaches the froxel, as in the lit shader.
        ClusterLightRange range =
            clusterRanges[fog_cluster_index(uv, view_z, pc.near_plane, pc.far_plane)];
        if (view_z > pc.far_plane) {
            range.count = 0;
        }
        for (uint i = 0; i < range.count; ++i) {
            const LightData light = lights[lightIndexList[range.offset + i]];
            if (light.type != kLightTypePoint) {
                continue;
            }
            const float3 to_light = light.position_or_direction - position;
            const float distance = length(to_light);
            const float3 toward_light = to_light / max(distance, 1e-4);
            incident += light.color * (light.intensity *
                                       point_light_attenuation(distance, light.range) *
                                       henyey_greenstein_phase(params.anisotropy,
                                                               dot(direction, toward_light)));
        }
    }
    const float3 scattered = params.albedo * extinction * incident;
    float4 result = float4(scattered * environment_exposure(environment), extinction);

    if ((pc.flags & kFogInjectHistory) != 0u) {
        // The froxel's centre (not its jittered sample) in the previous frame's volume.
        const float3 centre = pc.camera_position + direction * fog_froxel_distance(params, id.z);
        float3 coordinate;
        if (fog_reproject(params, pc.to_previous_row0, pc.to_previous_row1, pc.to_previous_row2,
                          pc.previous_position, centre, coordinate)) {
            result = lerp(history.SampleLevel(coordinate, 0.0), result, kFogHistoryWeight);
        }
    }
    destination[id] = result;
}
