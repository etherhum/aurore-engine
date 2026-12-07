// environment_background.frag.slang - ADR-0023 section 7 (0024:T005) and ADR-0033 sections 1 and 5
// (0035:T002): the visible background of the lit Renderer view. Without a sky each pixel looks up
// level 0 of the device-global prefiltered cube along the camera ray (rotated by the authored yaw)
// and scales it by the authored intensity; level 0 is a 256 px face, so it is soft at high zoom.
// With a sky (the atmosphere record's has-atmosphere flag) it instead reads the per-frame sky-view
// lookup along the ray, times the sun's illuminance, and adds the sun disc: a uniform disc of the
// sun's angular radius whose luminance is the illuminance over the disc's solid angle, attenuated
// by the transmittance lookup along the ray and hidden below the horizon. Either way it writes the
// lit shader's pre-exposed radiance (times the scene's exposure) with alpha 1 to the scene
// renderer's HDR target (0036:T001, ADR-0034 section 2), and the post pass applies ACES, so the
// background and the lighting share one colour path. The background writes no depth, so the post
// pass applies no aerial perspective to it, as before.
//
// ENTITY_ID_OUTPUT = 1 adds the R32G32_UINT id target of the editor's lit pipelines and writes the
// null entity (ecs::kNullEntity = {0xFFFFFFFF, 0}, the same as the id target's clear value) there,
// so a click on the background deselects exactly like a click on nothing. Other words would read
// back as an unknown entity and the pick would be refused.
#include "atmosphere_common.slang"
#include "environment_params.slang"

// Matches aurore::scene_renderer::BackgroundPushConstants (48 B): the camera ray basis. A pixel at
// NDC (x, y) looks along forward + x * right_scaled - y * up_scaled (NDC y is down; the scaled axes
// carry tan(fov / 2) and the aspect ratio).
struct PushConstants {
    float3 forward;
    float _pad0;
    float3 right_scaled;
    float _pad1;
    float3 up_scaled;
    float _pad2;
};

[[vk::push_constant]]
PushConstants pc;

[[vk::binding(7, 0)]]
SamplerCube<float4> environmentSpecular;

[[vk::binding(9, 0)]]
StructuredBuffer<EnvironmentParams> environmentParams;

[[vk::binding(10, 0)]]
Sampler2D<float4> atmosphereTransmittance;

[[vk::binding(12, 0)]]
Sampler2D<float4> atmosphereSkyView;

[[vk::binding(14, 0)]]
StructuredBuffer<AtmosphereParams> atmosphere;

struct FragmentInput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

// The computed sky along `ray` (world space, +y up; the planet's up at the camera).
float3 sky_radiance(AtmosphereParams params, float3 ray) {
    const float r = length(params.camera_position);
    const float3 up = r > 0.0 ? params.camera_position / r : float3(0.0, 1.0, 0.0);
    const float3 sun = params.sun_direction;
    const float mu = dot(ray, up);

    // The azimuth relative to the sun, about the local up vector (1 when either is vertical).
    const float3 ray_flat = ray - up * mu;
    const float3 sun_flat = sun - up * dot(sun, up);
    const float flat_lengths = length(ray_flat) * length(sun_flat);
    const float cos_azimuth = flat_lengths > 1e-6 ? clamp(dot(ray_flat, sun_flat) / flat_lengths, -1.0, 1.0) : 1.0;

    uint sky_width;
    uint sky_height;
    atmosphereSkyView.GetDimensions(sky_width, sky_height);
    const float2 unit = sky_view_unit_from_view(params, r, mu, cos_azimuth);
    const float2 uv = float2(lookup_uv_from_unit(unit.x, float(sky_width)),
                             lookup_uv_from_unit(unit.y, float(sky_height)));
    float3 radiance = atmosphereSkyView.SampleLevel(uv, 0.0).rgb * params.sun_illuminance;

    // The sun disc, where the ray reaches the top of the atmosphere.
    const float cos_radius = cos(params.sun_angular_radius);
    const bool below_horizon = ray_sphere_nearest(params.camera_position, ray, params.bottom_radius) >= 0.0;
    if (dot(ray, sun) >= cos_radius && !below_horizon) {
        uint transmittance_width;
        uint transmittance_height;
        atmosphereTransmittance.GetDimensions(transmittance_width, transmittance_height);
        const float3 transmittance =
            atmosphereTransmittance
                .SampleLevel(transmittance_lookup_uv(params, r, mu,
                                                     float2(transmittance_width, transmittance_height)),
                             0.0)
                .rgb;
        const float solid_angle =
            kAtmospherePi * params.sun_angular_radius * params.sun_angular_radius;
        radiance += params.sun_illuminance / solid_angle * transmittance;
    }
    return radiance;
}

float4 background_color(FragmentInput input) {
    const EnvironmentParams environment = environmentParams[0];
    const AtmosphereParams params = atmosphere[0];
    const float3 ray = normalize(pc.forward + input.ndc.x * pc.right_scaled - input.ndc.y * pc.up_scaled);
    float3 radiance;
    if ((params.flags & kAtmosphereFlagHasAtmosphere) != 0) {
        radiance = sky_radiance(params, ray);
    } else {
        radiance = environmentSpecular.SampleLevel(environment_direction(environment, ray), 0.0).rgb *
                   environment.intensity;
    }
    // The lit shader's exposure (ADR-0033 section 5); the post pass tone-maps.
    return float4(radiance * environment_exposure(environment), 1.0);
}

#if ENTITY_ID_OUTPUT
struct FragmentOutput {
    float4 color : SV_Target0;
    uint2 entity : SV_Target1;
};

[shader("fragment")] FragmentOutput main(FragmentInput input) {
    FragmentOutput output;
    output.color = background_color(input);
    output.entity = uint2(0xFFFFFFFFu, 0u); // ecs::kNullEntity, the id target's clear value
    return output;
}
#else
[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    return background_color(input);
}
#endif
