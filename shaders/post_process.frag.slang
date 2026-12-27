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
#include "air.slang"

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
    // What floats in front of all that (ADR-0056), black without particles: its pre-exposed light
    // (rgb), which has the air in front of it, and how much of the scene it hides (a).
    Texture2D<float4> particles;
};

ParameterBlock<PassResources> pass;

struct FragmentInput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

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
float3 apply_clouds(AirView view, float3 color, float2 uv, float3 direction, bool surface,
                    float limit, float exposure, CoveredLight under) {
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
    float3 cloud =
        apply_fog(view, clouds.rgb / hidden, uv, direction, min(distance, limit), exposure);
    cloud = apply_haze(view, cloud, uv, view.position + direction * distance, exposure, under);
    return color * clouds.a + cloud * hidden;
}

[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    const float2 uv = input.position.xy / max(pc.screen_size, float2(1.0, 1.0));
    const int3 texel = int3(int2(input.position.xy), 0);
    const float4 scene = pass.scene_color.Load(texel);
    const float4 floating = (pc.fog_flags & kPostParticles) != 0u ? pass.particles.Load(texel)
                                                                  : float4(0.0, 0.0, 0.0, 0.0);
    if (scene.a < 0.5) {
        const float3 behind = scene.rgb * (1.0 - floating.a);
        return float4(floating.a > 0.0
                          ? behind + aces_approx(floating.rgb / floating.a) * floating.a
                          : scene.rgb,
                      1.0);
    }
    AirView view;
    view.position = pc.camera_position.xyz;
    view.screen_size = pc.screen_size;
    view.flags = pc.fog_flags;
    const float exposure = environment_exposure(frame.environment[0]);
    const CoveredLight under = light_under_clouds(view);
    float3 color = scene.rgb;
    const float depth = pass.scene_depth.Load(texel);
    // Reverse-Z (ADR-0036 section 1, 0037:T003d): the scene renderer clears its depth to 0 (the far
    // plane) and surfaces write greater depths, so 0 is "no surface".
    if (depth > 0.0) {
        const float4 world = mul(float4(uv * 2.0 - 1.0, depth, 1.0), pc.inverse_view_projection);
        const float3 position = world.xyz / world.w;
        const float3 offset = position - pc.camera_position.xyz;
        const float distance = length(offset);
        color = apply_fog(view, color, uv, offset / max(distance, 1e-6), distance, exposure);
        color = apply_haze(view, color, uv, position, exposure, under);
        if ((pc.fog_flags & kPostClouds) != 0u) {
            color = apply_clouds(view, color, uv, offset / max(distance, 1e-6), true, distance,
                                 exposure, under);
        }
        color = apply_near_clouds(view, color, uv, distance);
    } else {
        // The background (no surface): fogged to the background fog distance along the pixel's ray
        // (far_plane carries SceneRenderer's background_fog_distance, ADR-0036 section 4).
        const float4 far_point =
            mul(float4(uv * 2.0 - 1.0, 0.5, 1.0), pc.inverse_view_projection);
        const float3 direction = normalize(far_point.xyz / far_point.w - pc.camera_position.xyz);
        color = cover_background(color, direction, exposure, under);
        color = apply_fog(view, color, uv, direction, pc.far_plane, exposure);
        if ((pc.fog_flags & kPostClouds) != 0u) {
            color = apply_clouds(view, color, uv, direction, false, pc.far_plane, exposure, under);
        }
        color = apply_near_clouds(view, color, uv, frame.fog[0].volumetric_distance);
    }
    color = color * (1.0 - floating.a) + floating.rgb;
    return float4(aces_approx(color), 1.0);
}
