// cloud_light.slang - the light that a cloud sends to the camera (ADR-0055), the same for the march
// and for the fog's volume, so that one goes on where the other ends. Included, never compiled alone,
// by a pass with the frame block.
#include "atmosphere_common.slang"
#include "cloud_common.slang"
#include "cloud_shadow.slang"
#include "environment_params.slang"
#include "fog_common.slang"
#include "frame_block.slang"

// lit_common.slang's ambient term without an environment.
static const float3 kCloudAmbientColor = float3(0.03, 0.03, 0.035) * kRelativeIntensityScale;

// How far towards the sun the clouds are looked up (m), in steps that double. The clouds' shadow map
// holds those beyond.
static const float kLightDistance = 1575.0;
// The lookups no farther apart than this (m) see the detail noise, which gives the billows relief.
static const float kLightDetailStep = 110.0;
// The phase of light scattered once, and of light scattered many times: the second loses less on its
// way and has less direction.
static const float kForward = 0.8;
static const float kForwardFloor = 0.05; // 1/sr, light scattered back
static const float kManyForward = 0.3;
static const float kManyExtinction = 0.12;
static const float kManyWeight = 2.8;
static const float kSkyWeight = 1.0;

// The key light's transmittance through the atmosphere at a point `offset` from the camera.
float3 sun_through_air(AtmosphereParams params, float3 offset, float altitude, float radius) {
    const float r = params.bottom_radius +
                    max(altitude * kAtmosphereKilometresPerSceneUnit, kAtmosphereGroundOffset);
    const float3 up = normalize(float3(offset.x, radius + altitude, offset.z));
    const float mu = dot(up, params.sun_direction);
    if (mu < -planet_horizon_sine(params, r)) {
        return float3(0.0, 0.0, 0.0);
    }
    uint width;
    uint height;
    frame.atmosphere_transmittance.GetDimensions(width, height);
    float3 transmittance =
        frame.atmosphere_transmittance
            .SampleLevel(frame.linear_clamp,
                         transmittance_lookup_uv(params, r, mu, float2(width, height)), 0.0)
            .rgb;
    if ((params.flags & kAtmosphereFlagNight) != 0u) {
        transmittance *= params.key_strength * setting_strength(params, r, mu);
    }
    return transmittance;
}

// What does not change along a ray.
struct CloudRayLight {
    float3 sky;    // from above
    float3 ground; // from below
    float phase_once;
    float phase_many;
};

// `clear_sky` lights the clouds: the sky without them.
CloudRayLight cloud_ray_light(float3 direction, float3 sun_direction, EnvironmentDiffuse clear_sky,
                              float intensity) {
    CloudRayLight light;
    light.sky = max(evaluate_environment_diffuse_sh(clear_sky, float3(0.0, 1.0, 0.0)), 0.0) * intensity;
    light.ground =
        max(evaluate_environment_diffuse_sh(clear_sky, float3(0.0, -1.0, 0.0)), 0.0) * intensity;
    const float cos_theta = dot(direction, sun_direction);
    light.phase_once = max(henyey_greenstein_phase(kForward, cos_theta), kForwardFloor);
    light.phase_many = henyey_greenstein_phase(kManyForward, cos_theta) * kManyWeight;
    return light;
}

// The same with the frame's clear sky.
CloudRayLight cloud_ray_light(float3 direction, float3 sun_direction) {
    const EnvironmentParams environment = frame.environment[0];
    CloudRayLight light =
        cloud_ray_light(direction, sun_direction, frame.clear_sky_diffuse[0], environment.intensity);
    if ((environment.flags & kEnvironmentFlagHasEnvironment) == 0u) {
        light.sky = kCloudAmbientColor;
        light.ground = kCloudAmbientColor;
    }
    return light;
}

// The planet's radius (m).
float cloud_planet_radius(AtmosphereParams air) {
    return air.bottom_radius / kAtmosphereKilometresPerSceneUnit;
}

// The light scattered to the camera, over the extinction, at `offset` from it and at `altitude`.
// `sun_visibility` is the part of the sun that the scene lets through.
float3 cloud_light(CloudImages images, AtmosphereParams air, CloudRayLight ray,
                   float3 camera_position, float3 offset, float altitude, float sun_visibility) {
    const CloudParams clouds = images.params;
    const float radius = cloud_planet_radius(air);
    float towards_sun = 0.0; // the optical depth
    float light_step = kLightDistance / float((1u << clouds.light_steps) - 1u);
    float light_distance = 0.0;
    for (uint s = 0; s < clouds.light_steps; ++s) {
        const float3 light_offset =
            offset + air.sun_direction * (light_distance + light_step * 0.5);
        towards_sun += cloud_extinction(images, camera_position + light_offset,
                                        cloud_altitude(light_offset, camera_position.y, radius),
                                        light_step <= kLightDetailStep) *
                       light_step;
        light_distance += light_step;
        light_step *= 2.0;
    }
    const float beyond = cloud_shadow_visibility(
        frame.cloud_shadow[0], frame.cloud_shadow_map, frame.linear_clamp,
        camera_position + offset + air.sun_direction * kLightDistance);
    towards_sun -= log(max(beyond, 1e-4));
    const float3 sun = air.sun_illuminance * sun_through_air(air, offset, altitude, radius) *
                       ((ray.phase_once * exp(-towards_sun) +
                         ray.phase_many * exp(-towards_sun * kManyExtinction)) *
                        sun_visibility);
    // How high the point lies in its layer: the sky reaches the top, the ground the base.
    const float2 top = clouds.base_height + float2(cloud_top(clouds.kind.x), cloud_top(clouds.kind.y)) /
                                                clouds.inverse_thickness;
    const float2 heights = saturate((altitude - clouds.base_height) / (top - clouds.base_height));
    const float height = altitude < top.x ? heights.x : heights.y;
    return sun + 0.5 * kSkyWeight *
                     (ray.sky * lerp(0.35, 1.0, height) + ray.ground * lerp(0.6, 0.1, height));
}

// The thin clouds, which are high, show beyond the others (m).
static const float kCloudThinEnd = 200000.0;

// How far along a ray the thin clouds are, or `none` when it does not meet them before that.
float cloud_thin_distance(CloudParams clouds, float camera_height, float rise, float radius,
                          float none) {
    float2 hits;
    if (!(clouds.thin_coverage > 0.0) ||
        !cloud_shell_hits(camera_height, rise, kCloudThinHeight, radius, hits)) {
        return none;
    }
    const float distance = hits.x > 0.0 ? hits.x : hits.y;
    return distance > 0.0 ? min(distance, none) : none;
}

// The light that the thin clouds at `distance` send to the camera (rgb), and their transmittance (a).
float4 cloud_thin_light(CloudImages images, Texture2D<float4> pattern, AtmosphereParams air,
                        CloudRayLight ray, float3 camera_position, float3 direction, float distance) {
    const float radius = cloud_planet_radius(air);
    const float3 offset = direction * distance;
    const float2 texel =
        pattern
            .SampleLevel(images.linear_repeat,
                         (camera_position + offset - images.params.drift).xz / kCloudMapExtent, 0.0)
            .rg;
    // Far streaks are finer than a pixel: they give way to their mean, and at last all fades.
    const float streaks = lerp(texel.g, 0.5, smoothstep(40000.0, 120000.0, distance));
    const float rise =
        abs(dot(normalize(float3(offset.x, radius + kCloudThinHeight, offset.z)), direction));
    // A flat layer has no inside: it is gone where the camera passes through it.
    const float depth = cloud_thin_depth(float2(texel.r, streaks), images.params.thin_coverage) /
                        max(rise, 0.25) * smoothstep(0.0, 1500.0, distance) *
                        (1.0 - smoothstep(0.5 * kCloudThinEnd, kCloudThinEnd, distance));
    if (!(depth > 0.0)) {
        return float4(0.0, 0.0, 0.0, 1.0);
    }
    const float through = exp(-depth);
    return float4(cloud_light(images, air, ray, camera_position, offset, kCloudThinHeight, 1.0) *
                      (1.0 - through),
                  through);
}
