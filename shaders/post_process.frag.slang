// post_process.frag.slang - the scene renderer's post pass (ADR-0034 section 2, 0036:T001). A
// full-screen triangle (environment_background.vert.slang) over the caller's output that reads the
// renderer's HDR colour and depth targets through the pass-input set (set 1, ADR-0034 section 6)
// and resolves them per pixel:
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
#include "atmosphere_common.slang"
#include "environment_params.slang"
#include "fog_common.slang"
#include "tone_mapping.slang"

// PostPushConstants::fog_flags: this frame's fog passes wrote the integrated volume (0036:T002).
static const uint kPostFogVolume = 1;

// Matches aurore::scene_renderer's PostPushConstants (96 B): the inverse of the frame's
// view-projection (the lit shaders' matrix), the camera position, the target size in pixels, the
// fog flags and the camera's far plane (the distance the background is fogged to).
struct PushConstants {
    float4x4 inverse_view_projection;
    float3 camera_position;
    uint fog_flags;
    float2 screen_size;
    float far_plane;
    float _pad1;
};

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

// The lit shader's ambient term without an environment (lit_common.slang's kAmbientColor).
static const float3 kAmbientColor = float3(0.03, 0.03, 0.035) * kRelativeIntensityScale;

[[vk::push_constant]]
PushConstants pc;

[[vk::binding(2, 0)]]
StructuredBuffer<LightData> lights;

[[vk::binding(9, 0)]]
StructuredBuffer<EnvironmentParams> environmentParams;

[[vk::binding(13, 0)]]
Sampler3D<float4> atmosphereAerialPerspective;

[[vk::binding(14, 0)]]
StructuredBuffer<AtmosphereParams> atmosphere;

[[vk::binding(15, 0)]]
Sampler3D<float4> fogVolume;

[[vk::binding(16, 0)]]
StructuredBuffer<FogParams> fog;

// The pass inputs (aurore::rhi::kPassInputDescriptorSet): nearest, clamp-to-edge samplers, read
// texel for texel at the output pixel.
[[vk::binding(0, 1)]]
Sampler2D<float4> sceneColor;

[[vk::binding(1, 1)]]
Sampler2D<float> sceneDepth;

struct FragmentInput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

// textured_mesh.frag.slang's former apply_aerial_perspective, from a reconstructed position: the
// radiance is attenuated by the mean transmittance to the camera and the in-scattered sunlight,
// times `exposure`, is added; nearer than the first slice's centre the volume fades to no effect.
float3 apply_aerial_perspective(float3 color, float2 uv, float3 world_position, float exposure) {
    const AtmosphereParams params = atmosphere[0];
    if ((params.flags & kAtmosphereFlagAerialPerspective) == 0u) {
        return color;
    }
    const float size = float(kAtmosphereAerialPerspectiveSize);
    const float distance =
        length(world_position - pc.camera_position) * kAtmosphereKilometresPerSceneUnit;
    const float w = aerial_perspective_slice_coordinate(distance);
    const float first = 0.5 / size;
    const float weight = saturate(w / first);
    const float4 haze =
        atmosphereAerialPerspective.SampleLevel(float3(uv, clamp(w, first, 1.0 - first)), 0.0);
    const float transmittance = lerp(1.0, haze.a, weight);
    const float3 inscattering = haze.rgb * params.sun_illuminance * weight;
    return color * transmittance + inscattering * exposure;
}

// The in-scattered radiance (rgb, pre-exposed) and transmittance (a) of the integrated fog volume
// from the camera to `distance` (<= the volumetric distance) along the pixel's ray. Texel z holds
// the integral to fog_slice_end(z), so the continuous slice index s = w * slice_count reaches texel
// z at s = z + 1; below s = 1 it fades from nothing (the camera) to texel 0.
float4 sample_fog_volume(FogParams params, float2 uv, float distance) {
    const float count = float(max(params.slice_count, 1u));
    const float s = fog_slice_coordinate(params, distance) * count;
    const float4 nearest = fogVolume.SampleLevel(float3(uv, 0.5 / count), 0.0);
    if (s <= 1.0) {
        return lerp(float4(0.0, 0.0, 0.0, 1.0), nearest, s);
    }
    return fogVolume.SampleLevel(float3(uv, (s - 0.5) / count), 0.0);
}

// The volumetric height fog (ADR-0034 sections 1 to 4) over [0, distance] of the ray from the
// camera along `direction`: the volume up to the volumetric distance (when this frame wrote it;
// before that the analytic fog covers the whole ray), the analytic fog lit by the unshadowed sun and
// the sky beyond it, composed front to back. Radiance is pre-exposed by `exposure`.
float3 apply_fog(float3 color, float2 uv, float3 direction, float distance, float exposure) {
    const FogParams params = fog[0];
    if ((params.flags & kFogFlagHasFog) == 0u || !(distance > 0.0)) {
        return color;
    }
    float3 inscattering = float3(0.0, 0.0, 0.0);
    float transmittance = 1.0;
    float analytic_start = 0.0;
    if ((pc.fog_flags & kPostFogVolume) != 0u) {
        const float4 volume = sample_fog_volume(params, uv, min(distance, params.volumetric_distance));
        inscattering = volume.rgb;
        transmittance = volume.a;
        analytic_start = params.volumetric_distance;
    }
    if (distance > analytic_start) {
        const EnvironmentParams environment = environmentParams[0];
        float3 incident = (environment.flags & kEnvironmentFlagHasEnvironment) != 0u
                              ? max(environment.diffuse_sh[0].rgb, float3(0.0, 0.0, 0.0)) *
                                    environment.intensity
                              : kAmbientColor;
        const LightData sun = lights[0];
        const float travel_length = length(sun.position_or_direction);
        if (sun.intensity > 0.0 && travel_length > 0.0) {
            incident += sun.color * sun.intensity *
                        henyey_greenstein_phase(params.anisotropy,
                                                dot(direction, -sun.position_or_direction /
                                                                   travel_length));
        }
        // lighting::analytic_height_fog: albedo * incident * (1 - T) seen from analytic_start.
        const float depth = height_fog_optical_depth(
            params, pc.camera_position + direction * analytic_start, direction,
            distance - analytic_start);
        const float beyond = exp(-depth);
        const float scattered = depth < 1e-3 ? depth * (1.0 - 0.5 * depth) : 1.0 - beyond;
        inscattering += transmittance * params.albedo * incident * (scattered * exposure);
        transmittance *= beyond;
    }
    return color * transmittance + inscattering;
}

[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    const float2 uv = input.position.xy / max(pc.screen_size, float2(1.0, 1.0));
    const float4 scene = sceneColor.SampleLevel(uv, 0.0);
    if (scene.a < 0.5) {
        return float4(scene.rgb, 1.0);
    }
    const float exposure = environment_exposure(environmentParams[0]);
    float3 color = scene.rgb;
    const float depth = sceneDepth.SampleLevel(uv, 0.0);
    // Reverse-Z (ADR-0036 section 1, 0037:T003d): the scene renderer clears its depth to 0 (the far
    // plane) and surfaces write greater depths, so 0 is "no surface".
    if (depth > 0.0) {
        const float4 world = mul(float4(uv * 2.0 - 1.0, depth, 1.0), pc.inverse_view_projection);
        const float3 position = world.xyz / world.w;
        const float3 offset = position - pc.camera_position;
        const float distance = length(offset);
        color = apply_fog(color, uv, offset / max(distance, 1e-6), distance, exposure);
        color = apply_aerial_perspective(color, uv, position, exposure);
    } else {
        // The background (no surface): fogged to the background fog distance along the pixel's ray
        // (far_plane carries SceneRenderer's background_fog_distance, ADR-0036 section 4).
        const float4 far_point =
            mul(float4(uv * 2.0 - 1.0, 0.5, 1.0), pc.inverse_view_projection);
        const float3 direction = normalize(far_point.xyz / far_point.w - pc.camera_position);
        color = apply_fog(color, uv, direction, pc.far_plane, exposure);
    }
    return float4(aces_approx(color), 1.0);
}
