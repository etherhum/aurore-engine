// environment_background.frag.slang - ADR-0023 section 7 (0024:T005) and ADR-0033 sections 1 and 5
// (0035:T002): the visible background of the lit Renderer view. Without a sky each pixel looks up
// level 0 of the frame's prefiltered cube along the camera ray (rotated by the authored yaw)
// and scales it by the authored intensity; level 0 is a 256 px face, so it is soft at high zoom.
// With a sky (the atmosphere record's has-atmosphere flag) it instead reads the per-frame sky-view
// lookup along the ray, times the sun's illuminance, and adds the sun disc: a uniform disc of the
// sun's angular radius whose luminance is the illuminance over the disc's solid angle, attenuated
// by the transmittance lookup along the ray and hidden below the horizon. A sky with a clock has the
// moon and the stars there too (night_sky.slang, ADR-0059). Either way it writes the
// lit shader's pre-exposed radiance (times the scene's exposure) with alpha 1 to the scene
// renderer's HDR target (0036:T001, ADR-0034 section 2), and the post pass applies ACES, so the
// background and the lighting share one colour path. The background writes no depth, so the post
// pass applies no aerial perspective to it, as before.
//
// ENTITY_ID_OUTPUT = 1 adds the R32G32_UINT id target of the editor's lit pipelines and writes the
// null entity (ecs::kNullEntity = {0xFFFFFFFF, 0}, the same as the id target's clear value) there,
// so a click on the background deselects exactly like a click on nothing. Other words would read
// back as an unknown entity and the pick would be refused.
import layouts.frame;
#include "atmosphere_common.slang"
#include "environment_params.slang"
#include "frame_block.slang"
#include "night_sky.slang"

[[vk::push_constant]]
BackgroundPushConstants pc;

struct FragmentInput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

// The stars show, if the sky is dark enough, once the sun is this low (a sine). Above it the sky
// outshines the brightest of them a hundredfold.
static const float kStarSunSine = 0.15;
// More than any exposure needs, and what a half float still holds.
static const float kBrightest = 60000.0;

// The transmittance from the camera to the top of the atmosphere.
float3 transmittance_to_space(AtmosphereParams params, float r, float mu) {
    uint transmittance_width;
    uint transmittance_height;
    frame.atmosphere_transmittance.GetDimensions(transmittance_width, transmittance_height);
    return frame.atmosphere_transmittance
        .SampleLevel(frame.linear_clamp,
                     transmittance_lookup_uv(params, r, mu,
                                             float2(transmittance_width, transmittance_height)),
                     0.0)
        .rgb;
}

// The computed sky along `ray` (world space, +y up; the planet's up at the camera). `night_radiance`
// is apart from it so that a sky without a clock rounds as it always did.
float3 sky_radiance(AtmosphereParams params, float3 ray) {
    const float r = length(params.camera_position);
    const float3 up = r > 0.0 ? params.camera_position / r : float3(0.0, 1.0, 0.0);
    const float3 sun = params.sun_direction;
    const float mu = dot(ray, up);

    uint sky_width;
    uint sky_height;
    uint sky_layers;
    frame.atmosphere_sky_view.GetDimensions(sky_width, sky_height, sky_layers);
    const float2 uv = sky_view_lookup_uv(params, r, up, ray, sun, float2(sky_width, sky_height));
    float3 radiance =
        frame.atmosphere_sky_view.SampleLevel(frame.linear_clamp, float3(uv, 0.0), 0.0).rgb *
        params.sun_illuminance;

    // The sun disc, where the ray reaches the top of the atmosphere.
    const float cos_radius = cos(params.sun_angular_radius);
    const bool below_horizon = ray_sphere_nearest(params.camera_position, ray, params.bottom_radius) >= 0.0;
    if (dot(ray, sun) >= cos_radius && !below_horizon) {
        const float solid_angle =
            kAtmospherePi * params.sun_angular_radius * params.sun_angular_radius;
        radiance += params.sun_illuminance / solid_angle * transmittance_to_space(params, r, mu);
    }
    return radiance;
}

// The same with a clock: the light of the sun and the moon in the air and, behind it, the sun, the
// moon and the stars. `dx` and `dy` lead to the rays of the next pixels.
float3 night_radiance(AtmosphereParams params, float3 ray, float3 dx, float3 dy) {
    const float r = length(params.camera_position);
    const float3 up = r > 0.0 ? params.camera_position / r : float3(0.0, 1.0, 0.0);
    const float mu = dot(ray, up);

    uint sky_width;
    uint sky_height;
    uint sky_layers;
    frame.atmosphere_sky_view.GetDimensions(sky_width, sky_height, sky_layers);
    float3 radiance = float3(0.0, 0.0, 0.0);
    for (uint i = 0u; i < 2u; ++i) {
        const AtmosphereSource source = atmosphere_source(params, i);
        const float2 uv =
            sky_view_lookup_uv(params, r, up, ray, source.direction, float2(sky_width, sky_height));
        radiance += frame.atmosphere_sky_view.SampleLevel(frame.linear_clamp, float3(uv, i), 0.0).rgb *
                    (source.illuminance / source.lookup_scale);
    }
    if (ray_sphere_nearest(params.camera_position, ray, params.bottom_radius) >= 0.0) {
        return radiance;
    }

    const bool moon_is_key = (params.flags & kAtmosphereFlagMoonIsKey) != 0u;
    const AtmosphereSource sun = atmosphere_source(params, moon_is_key ? 1u : 0u);
    const float3 to_moon = moon_is_key ? params.sun_direction : params.other_direction;
    const float4 moon = moon_disc(ray, to_moon, sun.direction, sun.illuminance,
                                  params.sun_angular_radius, max(length(dx), length(dy)));
    float3 behind = moon.rgb;
    if (dot(ray, sun.direction) >= cos(params.sun_angular_radius)) {
        behind += sun.illuminance /
                  (kAtmospherePi * params.sun_angular_radius * params.sun_angular_radius);
    }
    if (sun.direction.y < kStarSunSine) {
        behind += star_light(params.stars, ray, dx, dy) * (1.0 - moon.a);
    }
    return radiance + behind * transmittance_to_space(params, r, mu);
}

float4 background_color(FragmentInput input) {
    const EnvironmentParams environment = frame.environment[0];
    const AtmosphereParams params = frame.atmosphere[0];
    const float3 ray = normalize(pc.forward.xyz + input.ndc.x * pc.right_scaled.xyz - input.ndc.y * pc.up_scaled.xyz);
    const float3 dx = ddx(ray);
    const float3 dy = ddy(ray);
    const float exposure = exposure_multiplier(frame.exposure[0]);
    float3 radiance;
    if ((params.flags & kAtmosphereFlagHasAtmosphere) != 0) {
        if ((params.flags & kAtmosphereFlagNight) != 0u) {
            // The limit is for a low sun at an exposure for the night.
            radiance = min(night_radiance(params, ray, dx, dy), kBrightest / exposure);
        } else {
            radiance = sky_radiance(params, ray);
        }
    } else {
        radiance = frame.environment_specular
                       .SampleLevel(frame.linear_clamp, environment_direction(environment, ray), 0.0)
                       .rgb *
                   environment.intensity;
    }
    // The lit shader's exposure (ADR-0033 section 5); the post pass tone-maps.
    return float4(radiance * exposure, 1.0);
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
