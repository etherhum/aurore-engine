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
// oracle). Reads the frame block (the lights with the clusters the culling pass wrote earlier in
// the frame, the cascades and shadow map, the environment and fog records) and the pass block's
// history; writes the pass block's volume. The shadow map is in ComputeShaderReadOnly while this
// runs. With clouds near the camera (kFogInjectClouds, ADR-0055) their medium is added to the
// fog's.
import layouts.lighting;
import layouts.shadows;
#include "cloud_light.slang"

// lit_common.slang's constants.
static const float kShadowBiasMin = 0.0015;
static const float kShadowFadeFraction = 0.1; // lit_common.slang's (ADR-0036 section 3)

// The lit shader's ambient term without an environment (lit_common.slang's kAmbientColor).
static const float3 kAmbientColor = float3(0.03, 0.03, 0.035) * kRelativeIntensityScale;

struct PassResources {
    // The previous frame's injected volume (read only when the push constants' flags say so).
    Texture3D<float4> history;
    [format("rgba16f")]
    RWTexture3D<float4> destination;
    SamplerState linear_clamp;
    // The clouds (ADR-0055), read only when the flags say so.
    StructuredBuffer<CloudParams> clouds; // one record
    Texture2D<float4> cloud_map;
    Texture3D<float4> cloud_shape;
    Texture3D<float4> cloud_detail;
    SamplerState linear_repeat;
};

ParameterBlock<PassResources> pass;

// lighting::kFogHistoryWeight: the new frame's weight in the exponential blend.
static const float kFogHistoryWeight = 0.05;

[[vk::push_constant]]
FogInjectPushConstants pc;

// lighting::fog_column_direction: the unit direction from the camera through the centre of volume
// column (x, y) of a width x height volume.
float3 fog_column_direction(uint2 column, uint width, uint height) {
    const float2 ndc = (float2(column) + 0.5) / float2(width, height) * 2.0 - 1.0;
    return normalize(pc.ray_centre.xyz + ndc.x * pc.ray_right.xyz + ndc.y * pc.ray_up.xyz);
}

// One comparison sample of the cascaded shadow map (1 lit, 0 shadowed), cascades selected like
// lit_common.slang's compute_shadow_factor, without its normal offset and slope bias.
float sun_visibility(float3 position) {
    if ((pc.flags & kFogInjectShadows) == 0u) {
        return 1.0;
    }
    const float view_z = dot(position - pc.camera_position.xyz, normalize(pc.ray_centre.xyz));
    // Beyond the shadow distance (the last cascade's end, ADR-0036 section 3) the sun is unshadowed,
    // faded out like lit_common.slang's compute_shadow_factor.
    const float shadow_end = frame.shadow_cascades[kCascadeCount - 1].far_split_depth;
    if (view_z >= shadow_end) {
        return 1.0;
    }
    const float fade =
        saturate((view_z - shadow_end * (1.0 - kShadowFadeFraction)) /
                 max(shadow_end * kShadowFadeFraction, 1e-4));
    uint cascade_index = kCascadeCount - 1;
    for (uint i = 0; i < kCascadeCount; ++i) {
        if (view_z <= frame.shadow_cascades[i].far_split_depth) {
            cascade_index = i;
            break;
        }
    }
    const float4 light_clip =
        mul(float4(position, 1.0), frame.shadow_cascades[cascade_index].view_projection);
    const float3 light_ndc = light_clip.xyz / light_clip.w;
    const float2 shadow_uv = light_ndc.xy * 0.5 + 0.5;
    return lerp(frame.shadow_map.SampleCmpLevelZero(frame.shadow_sampler,
                                                    float3(shadow_uv, float(cascade_index)),
                                                    light_ndc.z - kShadowBiasMin),
                1.0, fade);
}

[shader("compute")][numthreads(4, 4, 4)] void main(uint3 id : SV_DispatchThreadID) {
    const FogParams params = frame.fog[0];
    const uint width = pc.size & 0xffffu;
    const uint height = pc.size >> 16;
    if (id.x >= width || id.y >= height || id.z >= params.slice_count) {
        return;
    }
    const float3 direction = fog_column_direction(id.xy, width, height);
    const float3 position =
        pc.camera_position.xyz + direction * fog_froxel_distance(params, id.z, pc.jitter);
    const float3 noise_offset = float3(pc.noise_offset_x, pc.noise_offset_y, pc.noise_offset_z);
    const float extinction = height_fog_extinction(params, position.y) *
                             fog_density_modulation(params, position, noise_offset);

    const EnvironmentParams environment = frame.environment[0];
    const float3 ambient = (environment.flags & kEnvironmentFlagHasEnvironment) != 0u
                               ? max(frame.environment_diffuse[0].coefficients[0].rgb, float3(0.0, 0.0, 0.0)) *
                                     environment.intensity
                               : kAmbientColor;
    float3 incident = ambient;
    const LightData sun = frame.lights[0];
    const float travel_length = length(sun.position_or_direction);
    if (sun.intensity > 0.0 && travel_length > 0.0) {
        const float3 toward_sun = -sun.position_or_direction / travel_length;
        const float clouds = cloud_shadow_visibility(
            frame.cloud_shadow[0], frame.cloud_shadow_map, frame.linear_clamp, position);
        incident += sun.color * sun.intensity * (sun_visibility(position) * clouds) *
                    henyey_greenstein_phase(params.anisotropy, dot(direction, toward_sun));
    }
    float3 points = float3(0.0, 0.0, 0.0); // for the clouds
    if ((pc.flags & kFogInjectPointLights) != 0u) {
        // The point lights of the froxel's cluster cell (lighting::fog_cluster_index, the cell the
        // lit shader reads at the same screen position and depth), unshadowed, in candela
        // (lighting::fog_point_light_radiance).
        const float2 uv = (float2(id.xy) + 0.5) / float2(width, height);
        const float view_z = dot(position - pc.camera_position.xyz, normalize(pc.ray_centre.xyz));
        // Beyond the clusters' range (far_plane, SceneRenderer's cluster_range, ADR-0036 section 4)
        // no point light reaches the froxel, as in the lit shader.
        ClusterLightRange range =
            frame.cluster_ranges[fog_cluster_index(uv, view_z, pc.near_plane, pc.far_plane)];
        if (view_z > pc.far_plane) {
            range.count = 0;
        }
        for (uint i = 0; i < range.count; ++i) {
            const LightData light = frame.lights[frame.light_indices[range.offset + i]];
            if (light.type != kLightTypePoint) {
                continue;
            }
            const float3 to_light = light.position_or_direction - position;
            const float distance = length(to_light);
            const float3 toward_light = to_light / max(distance, 1e-4);
            const float3 arriving =
                light.color * (light.intensity * point_light_attenuation(distance, light.range) *
                               henyey_greenstein_phase(params.anisotropy,
                                                       dot(direction, toward_light)));
            incident += arriving;
            points += arriving;
        }
    }
    const float3 scattered = params.albedo * extinction * incident;
    float4 result = float4(scattered * environment_exposure(environment), extinction);

    if ((pc.flags & kFogInjectClouds) != 0u) {
        // The clouds of cloud_march.comp.slang, whose rays start where the volume ends, with the
        // scene's shadows and the point lights besides.
        const AtmosphereParams air = frame.atmosphere[0];
        CloudImages images;
        images.params = pass.clouds[0];
        images.map = pass.cloud_map;
        images.shape = pass.cloud_shape;
        images.detail = pass.cloud_detail;
        images.linear_repeat = pass.linear_repeat;
        const float3 offset = position - pc.camera_position.xyz;
        const float altitude =
            cloud_altitude(offset, pc.camera_position.xyz.y, cloud_planet_radius(air));
        const float cloud = cloud_extinction(images, position, altitude, true);
        if (cloud > 0.0) {
            const float3 light =
                cloud_light(images, air, cloud_ray_light(direction, air.sun_direction),
                            pc.camera_position.xyz, offset, altitude, sun_visibility(position)) +
                points;
            result += float4(light * (cloud * environment_exposure(environment)), cloud);
        }
    }

    if ((pc.flags & kFogInjectHistory) != 0u) {
        // The froxel's centre (not its jittered sample) in the previous frame's volume.
        const float3 centre = pc.camera_position.xyz + direction * fog_froxel_distance(params, id.z);
        // A change of weather may move the end of the volume.
        FogParams last = params;
        last.volumetric_distance = params.last_volumetric_distance;
        float3 coordinate;
        if (fog_reproject(last, pc.to_previous_row0.xyz, pc.to_previous_row1.xyz, pc.to_previous_row2.xyz,
                          pc.previous_position.xyz, centre, coordinate)) {
            result = lerp(pass.history.SampleLevel(pass.linear_clamp, coordinate, 0.0), result,
                          kFogHistoryWeight);
        }
    }
    pass.destination[id] = result;
}
