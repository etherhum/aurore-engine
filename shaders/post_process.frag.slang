// post_process.frag.slang - the scene renderer's post pass (ADR-0034 section 2, 0036:T001). A
// full-screen triangle (environment_background.vert.slang) over the caller's output that reads the
// renderer's HDR colour and depth targets from its pass block (they have the output's extent, so
// each pixel loads its own texel) and resolves them per pixel:
//
// - alpha 1 (scene radiance, pre-exposed by the lit and background shaders): the volumetric fog
//   (ADR-0034 sections 1 and 2, 0036:T002) from the integrated froxel volume up to the volumetric
//   distance and the analytic height fog beyond it, to the surface or, for the background, to the
//   camera's far plane; then the M32 aerial perspective where the depth holds a surface (the
//   background writes no depth), with its in-scattering multiplied by the scene's exposure; then
//   ACES;
// - alpha 0 (display-referred: unlit draws, the asset-preview rig, the debug heatmap and the clear
//   colour): passed through unchanged.
//
// The alpha written to the output is always 1. Exposure is linear, so pre-exposing the radiance
// and exposing the in-scattering here equals the former order (aerial perspective, exposure, ACES)
// of textured_mesh.frag.slang.
import layouts.frame;
import layouts.lighting;
#include "atmosphere_common.slang"
#include "cloud_rays.slang"
#include "cloud_shadow.slang"
#include "environment_params.slang"
#include "frame_block.slang"
#include "fog_common.slang"
#include "tone_mapping.slang"

// The lit shader's ambient term without an environment (lit_common.slang's kAmbientColor).
static const float3 kAmbientColor = float3(0.03, 0.03, 0.035) * kRelativeIntensityScale;
static const float kInversePi = 0.31830989;
// The camera leaves the shade of the clouds over this height above their base (m).
static const float kCloudLayerDepth = 1000.0;
// Over this distance the light of the air takes the place of what lies behind (m).
static const float kHazeDistance = 20000.0;

[[vk::push_constant]]
PostPushConstants pc;

struct PassResources {
    Texture2D<float4> scene_color;
    DepthTexture2D scene_depth;
    // Half the size, black in a frame without clouds: their light (rgb, pre-exposed) with their
    // transmittance (a), how far they are (r, kilometres times 1 - transmittance) and the surface
    // they were marched to (g, kilometres).
    Texture2D<float4> cloud_color;
    Texture2D<float4> cloud_distance;
};

ParameterBlock<PassResources> pass;

struct FragmentInput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

// The light below a closed layer of clouds, which the air there has in place of a clear sky's.
struct CoveredLight {
    float closed;   // how far it takes the place of the clear sky's, 0 under an open one
    float3 air;     // the radiance of air too deep to see through, the same in every direction
    float3 ground;  // what is left of the light on the ground, as a part of a clear sky's
};

CoveredLight light_under_clouds() {
    CoveredLight light;
    light.closed = 0.0;
    light.air = float3(0.0, 0.0, 0.0);
    light.ground = float3(1.0, 1.0, 1.0);
    if ((pc.fog_flags & kPostClouds) == 0u) {
        return light;
    }
    const CloudShadowParams clouds = frame.cloud_shadow[0];
    light.closed = clouds.cover * (1.0 - smoothstep(clouds.ceiling, clouds.ceiling + kCloudLayerDepth,
                                                    pc.camera_position.xyz.y));
    if (!(light.closed > 0.0)) {
        return light;
    }
    const float3 up = float3(0.0, 1.0, 0.0);
    const float intensity = frame.environment[0].intensity;
    const LightData sun = frame.lights[0];
    const float travel_length = max(length(sun.position_or_direction), 1e-6);
    const float3 direct = sun.color * (sun.intensity * kInversePi *
                                       max(-sun.position_or_direction.y / travel_length, 0.0));
    const float3 clear =
        max(evaluate_environment_diffuse_sh(frame.clear_sky_diffuse[0], up), 0.0) * intensity + direct;
    const float3 cloudy =
        max(evaluate_environment_diffuse_sh(frame.environment_diffuse[0], up), 0.0) * intensity +
        direct * clouds.open;
    light.ground = lerp(light.ground, saturate(cloudy / max(clear, 1e-6)), light.closed);
    // The air scatters what comes from every direction: the mean of the environment, and the sun.
    light.air = max(frame.environment_diffuse[0].coefficients[0].rgb, 0.0) * intensity +
                sun.color * (sun.intensity * clouds.open * 0.25 * kInversePi);
    return light;
}

// The clear sky or the far ground along `direction`, pre-exposed, as it is seen from below the clouds.
float3 cover_background(float3 color, float3 direction, float exposure, CoveredLight under) {
    if (!(under.closed > 0.0)) {
        return color;
    }
    const float radius = frame.atmosphere[0].bottom_radius / kAtmosphereKilometresPerSceneUnit;
    const float height = max(pc.camera_position.xyz.y, 0.0);
    if (direction.y < -sqrt(2.0 * height / radius)) {
        return color * under.ground;
    }
    // How far the ray goes below the clouds: far away the air hides what lies behind it.
    const float room = max(frame.cloud_shadow[0].ceiling - height, 0.0);
    const float path =
        2.0 * room /
        max(direction.y + sqrt(direction.y * direction.y + 2.0 * room / radius), 1e-6);
    const float share = under.closed * (1.0 - exp(-path / kHazeDistance));
    return lerp(color, under.air * exposure, share);
}

// textured_mesh.frag.slang's former apply_aerial_perspective, from a reconstructed position: the
// radiance is attenuated by the mean transmittance to the camera and the in-scattered sunlight,
// times `exposure`, is added; nearer than the first slice's centre the volume fades to no effect.
float3 apply_aerial_perspective(float3 color, float2 uv, float3 world_position, float exposure) {
    const AtmosphereParams params = frame.atmosphere[0];
    if ((params.flags & kAtmosphereFlagAerialPerspective) == 0u) {
        return color;
    }
    const float size = float(kAtmosphereAerialPerspectiveSize);
    const float distance =
        length(world_position - pc.camera_position.xyz) * kAtmosphereKilometresPerSceneUnit;
    const float w = aerial_perspective_slice_coordinate(distance);
    const float first = 0.5 / size;
    const float weight = saturate(w / first);
    const float4 haze = frame.atmosphere_aerial_perspective.SampleLevel(
        frame.linear_clamp, float3(uv, clamp(w, first, 1.0 - first)), 0.0);
    const float transmittance = lerp(1.0, haze.a, weight);
    const float3 inscattering = haze.rgb * params.sun_illuminance * weight;
    return color * transmittance + inscattering * exposure;
}

// The same below a closed layer of clouds: the air sends their light in place of the clear sky's.
float3 apply_haze(float3 color, float2 uv, float3 world_position, float exposure,
                  CoveredLight under) {
    const float3 clear = apply_aerial_perspective(color, uv, world_position, exposure);
    if (!(under.closed > 0.0)) {
        return clear;
    }
    // The haze over white less the haze over black is its transmittance.
    const float3 through =
        apply_aerial_perspective(float3(1.0, 1.0, 1.0), uv, world_position, exposure) -
        apply_aerial_perspective(float3(0.0, 0.0, 0.0), uv, world_position, exposure);
    return lerp(clear, color * through + under.air * exposure * (1.0 - through), under.closed);
}

// The in-scattered radiance (rgb, pre-exposed) and transmittance (a) of the integrated fog volume
// from the camera to `distance` (<= the volumetric distance) along the pixel's ray. Texel z holds
// the integral to fog_slice_end(z), so the continuous slice index s = w * slice_count reaches texel
// z at s = z + 1; below s = 1 it fades from nothing (the camera) to texel 0.
float4 sample_fog_volume(FogParams params, float2 uv, float distance) {
    const float count = float(max(params.slice_count, 1u));
    const float s = fog_slice_coordinate(params, distance) * count;
    const float4 nearest =
        frame.fog_volume.SampleLevel(frame.linear_clamp, float3(uv, 0.5 / count), 0.0);
    if (s <= 1.0) {
        return lerp(float4(0.0, 0.0, 0.0, 1.0), nearest, s);
    }
    return frame.fog_volume.SampleLevel(frame.linear_clamp, float3(uv, (s - 0.5) / count), 0.0);
}

// The part of the sun that the clouds leave to the fog on a ray between two distances, by what each
// stretch sends to the camera: the shafts between clouds. The stretches grow with the distance, and
// their places change from pixel to pixel, so that their ends do not show.
float fog_cloud_visibility(FogParams params, CloudShadowParams clouds, float2 uv, float3 direction,
                           float start, float end) {
    static const uint kStretches = 16;
    const float2 pixel = floor(uv * pc.screen_size);
    const float place = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
    const float3 origin = pc.camera_position.xyz + direction * start;
    const float length = min(end - start, 1.0 / clouds.inverse_extent);
    float seen = 1.0; // the transmittance up to the stretch
    float before = 0.0;
    float lit = 0.0;
    float all = 0.0;
    for (uint i = 0; i < kStretches; ++i) {
        const float part = float(i + 1) / float(kStretches);
        const float after = length * part * part;
        const float beyond = exp(-height_fog_optical_depth(params, origin, direction, after));
        const float weight = max(seen - beyond, 1e-6);
        lit += weight * cloud_shadow_visibility(clouds, frame.cloud_shadow_map, frame.linear_clamp,
                                                origin + direction * lerp(before, after, place));
        all += weight;
        seen = beyond;
        before = after;
    }
    return lit / all;
}

// The volumetric height fog (ADR-0034 sections 1 to 4) over [0, distance] of the ray from the
// camera along `direction`: the volume up to the volumetric distance (when this frame wrote it;
// before that the analytic fog covers the whole ray), the analytic fog lit by the sun, which only clouds shade, and
// the sky beyond it, composed front to back. Radiance is pre-exposed by `exposure`.
float3 apply_fog(float3 color, float2 uv, float3 direction, float distance, float exposure) {
    const FogParams params = frame.fog[0];
    if ((params.flags & kFogFlagHasFog) == 0u || !(distance > 0.0)) {
        return color;
    }
    float3 inscattering = float3(0.0, 0.0, 0.0);
    float transmittance = 1.0;
    float analytic_start = 0.0;
    if ((pc.fog_flags & kPostFogVolume) != 0u) {
        // With clouds in it the volume is drawn last, in front of the haze and the far clouds.
        if ((pc.fog_flags & kPostNearClouds) == 0u) {
            const float4 volume =
                sample_fog_volume(params, uv, min(distance, params.volumetric_distance));
            inscattering = volume.rgb;
            transmittance = volume.a;
        }
        analytic_start = params.volumetric_distance;
    }
    if (distance > analytic_start) {
        const EnvironmentParams environment = frame.environment[0];
        float3 incident = (environment.flags & kEnvironmentFlagHasEnvironment) != 0u
                              ? max(frame.environment_diffuse[0].coefficients[0].rgb, float3(0.0, 0.0, 0.0)) *
                                    environment.intensity
                              : kAmbientColor;
        const LightData sun = frame.lights[0];
        const float travel_length = length(sun.position_or_direction);
        if (sun.intensity > 0.0 && travel_length > 0.0) {
            const CloudShadowParams clouds = frame.cloud_shadow[0];
            const float visibility =
                (clouds.flags & kCloudShadowReadable) != 0u
                    ? fog_cloud_visibility(params, clouds, uv, direction, analytic_start, distance)
                    : 1.0;
            incident += sun.color * (sun.intensity * visibility) *
                        henyey_greenstein_phase(params.anisotropy,
                                                dot(direction, -sun.position_or_direction /
                                                                   travel_length));
        }
        // lighting::analytic_height_fog: albedo * incident * (1 - T) seen from analytic_start.
        const float depth = height_fog_optical_depth(
            params, pc.camera_position.xyz + direction * analytic_start, direction,
            distance - analytic_start);
        const float beyond = exp(-depth);
        const float scattered = depth < 1e-3 ? depth * (1.0 - 0.5 * depth) : 1.0 - beyond;
        inscattering += transmittance * params.albedo * incident * (scattered * exposure);
        transmittance *= beyond;
    }
    return color * transmittance + inscattering;
}

// The clouds of the four half-resolution pixels around this one, without those that were marched to
// another surface: a ridge keeps its edge, and the sky beside it its clouds.
void enlarge_clouds(float2 uv, float surface, out float4 color, out float distance) {
    const uint2 scene_size = uint2(pc.screen_size);
    const int2 last = int2(cloud_half_size(scene_size)) - 1;
    const float2 position = uv * pc.screen_size * 0.5 - 0.5;
    const float2 base = floor(position);
    const float2 part = position - base;
    const int2 covering = int2(uv * pc.screen_size) / 2;
    color = float4(0.0, 0.0, 0.0, 0.0);
    distance = 0.0;
    float weights = 0.0;
    for (int i = 0; i < 4; ++i) {
        const int2 corner = int2(i & 1, i >> 1);
        const int2 texel = clamp(int2(base) + corner, int2(0, 0), last);
        const float2 there = pass.cloud_distance.Load(int3(texel, 0)).rg;
        const float2 side = lerp(1.0 - part, part, float2(corner));
        // The pixel that covers this one is there when no other fits: its surface is the farthest.
        const float weight = cloud_same_surface(there.g * 1000.0, surface) ? side.x * side.y
                             : all(texel == covering)                      ? 1e-4
                                                                           : 0.0;
        color += pass.cloud_color.Load(int3(texel, 0)) * weight;
        distance += there.r * weight;
        weights += weight;
    }
    if (weights > 0.0) {
        color /= weights;
        distance /= weights;
    } else {
        color = float4(0.0, 0.0, 0.0, 1.0);
    }
}

// The clouds (ADR-0055) over `color`, which is final but for the tone map: `limit` is how far the
// surface behind them is, or how far the background is fogged. The fog and the haze in front of the
// clouds cover them as they would a surface at the clouds' distance.
float3 apply_clouds(float3 color, float2 uv, float3 direction, bool surface, float limit,
                    float exposure, CoveredLight under) {
    float4 clouds;
    float weighted_distance;
    enlarge_clouds(uv, surface ? min(limit, kCloudFadeEnd) : kCloudFadeEnd, clouds,
                   weighted_distance);
    const float hidden = 1.0 - clouds.a;
    if (!(hidden > 1e-3)) {
        return color;
    }
    const float distance = weighted_distance / hidden * 1000.0;
    if (surface && distance > limit) {
        return color; // the surface is in front of them
    }
    float3 cloud = apply_fog(clouds.rgb / hidden, uv, direction, min(distance, limit), exposure);
    cloud = apply_haze(cloud, uv, pc.camera_position.xyz + direction * distance, exposure, under);
    return color * clouds.a + cloud * hidden;
}

// The volume with the fog and the clouds near the camera, in front of `color`.
float3 apply_near_clouds(float3 color, float2 uv, float distance) {
    if ((pc.fog_flags & kPostNearClouds) == 0u) {
        return color;
    }
    const FogParams params = frame.fog[0];
    const float4 volume =
        sample_fog_volume(params, uv, min(distance, params.volumetric_distance));
    return color * volume.a + volume.rgb;
}

[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    const float2 uv = input.position.xy / max(pc.screen_size, float2(1.0, 1.0));
    const int3 texel = int3(int2(input.position.xy), 0);
    const float4 scene = pass.scene_color.Load(texel);
    if (scene.a < 0.5) {
        return float4(scene.rgb, 1.0);
    }
    const float exposure = environment_exposure(frame.environment[0]);
    const CoveredLight under = light_under_clouds();
    float3 color = scene.rgb;
    const float depth = pass.scene_depth.Load(texel);
    // Reverse-Z (ADR-0036 section 1, 0037:T003d): the scene renderer clears its depth to 0 (the far
    // plane) and surfaces write greater depths, so 0 is "no surface".
    if (depth > 0.0) {
        const float4 world = mul(float4(uv * 2.0 - 1.0, depth, 1.0), pc.inverse_view_projection);
        const float3 position = world.xyz / world.w;
        const float3 offset = position - pc.camera_position.xyz;
        const float distance = length(offset);
        color = apply_fog(color, uv, offset / max(distance, 1e-6), distance, exposure);
        color = apply_haze(color, uv, position, exposure, under);
        if ((pc.fog_flags & kPostClouds) != 0u) {
            color = apply_clouds(color, uv, offset / max(distance, 1e-6), true, distance, exposure,
                                 under);
        }
        color = apply_near_clouds(color, uv, distance);
    } else {
        // The background (no surface): fogged to the background fog distance along the pixel's ray
        // (far_plane carries SceneRenderer's background_fog_distance, ADR-0036 section 4).
        const float4 far_point =
            mul(float4(uv * 2.0 - 1.0, 0.5, 1.0), pc.inverse_view_projection);
        const float3 direction = normalize(far_point.xyz / far_point.w - pc.camera_position.xyz);
        color = cover_background(color, direction, exposure, under);
        color = apply_fog(color, uv, direction, pc.far_plane, exposure);
        if ((pc.fog_flags & kPostClouds) != 0u) {
            color = apply_clouds(color, uv, direction, false, pc.far_plane, exposure, under);
        }
        color = apply_near_clouds(color, uv, frame.fog[0].volumetric_distance);
    }
    return float4(aces_approx(color), 1.0);
}
