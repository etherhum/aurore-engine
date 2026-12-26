// cloud_march.comp.slang - the clouds beyond the camera (ADR-0055): one ray per pixel of a
// half-resolution image, or per 2 x 2 of them, from the first layer it meets to the scene's surface,
// or until nothing more shows. It writes the light the clouds send to the camera, pre-exposed (rgb),
// with their transmittance (a). The second image holds how far they are (r: kilometres, weighted by
// what each step hides, times the part of the pixel they hide, so that it may be filtered), the
// surface behind them (g: kilometres) and which pixel of the 2 x 2 it is (b). The start of the rays
// changes each frame; cloud_history.comp.slang averages the frames.
//
// The light: the sun through the atmosphere and through the clouds towards it, by two octaves of the
// Henyey-Greenstein phase, the second for light scattered many times; the sky from above and the
// ground from below. The haze in front of the clouds is the post pass's.
#include "atmosphere_common.slang"
#include "cloud_common.slang"
#include "cloud_rays.slang"
#include "environment_params.slang"
#include "fog_common.slang"
#include "frame_block.slang"

struct PassResources {
    StructuredBuffer<CloudParams> clouds; // one record
    Texture2D<float4> map;
    Texture3D<float4> shape;
    Texture3D<float4> detail;
    SamplerState linear_repeat;
    DepthTexture2D scene_depth;
    [format("rgba16f")]
    RWTexture2D<float4> color;
    [format("rgba16f")]
    RWTexture2D<float4> distance;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
CloudMarchPushConstants pc;

// lit_common.slang's ambient term without an environment.
static const float3 kAmbientColor = float3(0.03, 0.03, 0.035) * kRelativeIntensityScale;

// A step inside a cloud is this long at the camera and grows with the distance; in empty air it is
// twice as long.
static const float kNearStep = 30.0;
static const float kStepGrowth = 0.01;
static const float kSpanSteps = 16.0; // at least so many cross a layer, however thin
static const uint kEmptySteps = 4; // after so many without cloud the long steps return
// Below this transmittance a cloud is opaque.
static const float kOpaque = 0.01;

// How far towards the sun the clouds are looked up (m), in steps that double.
static const float kLightDistance = 1575.0;
// The phase of light scattered once, and of light scattered many times: the second loses less on its
// way and has less direction.
static const float kForward = 0.8;
static const float kForwardFloor = 0.05; // 1/sr, light scattered back
static const float kManyForward = 0.3;
static const float kManyExtinction = 0.12;
static const float kManyWeight = 2.0;
static const float kSkyWeight = 1.0;

// A constant value in [0, 1) per pixel, whose neighbours are spread evenly.
float pixel_offset(uint2 pixel) {
    return frac(52.9829189 * frac(dot(float2(pixel), float2(0.06711056, 0.00583715))));
}

// The sun's transmittance through the atmosphere at a point `offset` from the camera.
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
    return frame.atmosphere_transmittance
        .SampleLevel(frame.linear_clamp,
                     transmittance_lookup_uv(params, r, mu, float2(width, height)), 0.0)
        .rgb;
}

// The pixel of a 2 x 2 to march. Where the four see different depths, half of the squares take the
// nearest surface and the others the farthest, by turns, so that both have fresh clouds nearby.
uint chosen_pixel(uint2 square, uint2 half_size) {
    float surfaces[4];
    float nearest = kCloudFadeEnd;
    float farthest = 0.0;
    for (uint i = 0; i < 4; ++i) {
        const uint2 pixel = min(square * 2 + kCloudQuadOrder[i], half_size - 1);
        surfaces[i] = cloud_surface_distance(pass.scene_depth, pixel,
                                             uint2(pc.scene_width, pc.scene_height), pc.depth_scale,
                                             pc.depth_offset, 1.0);
        nearest = min(nearest, surfaces[i]);
        farthest = max(farthest, surfaces[i]);
    }
    const uint first = (pc.pattern + square.x + square.y * 2) % 4;
    if (cloud_same_surface(nearest, farthest)) {
        return first;
    }
    const float wanted =
        ((square.x + square.y + pc.pattern) & 1) != 0 ? nearest : farthest;
    for (uint i = 0; i < 4; ++i) {
        const uint candidate = (first + i) % 4;
        if (cloud_same_surface(surfaces[candidate], wanted)) {
            return candidate;
        }
    }
    return first;
}

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.width || id.y >= pc.height) {
        return;
    }
    const AtmosphereParams air = frame.atmosphere[0];
    CloudImages images;
    images.params = pass.clouds[0];
    images.map = pass.map;
    images.shape = pass.shape;
    images.detail = pass.detail;
    images.linear_repeat = pass.linear_repeat;
    const CloudParams clouds = images.params;

    const uint2 scene_size = uint2(pc.scene_width, pc.scene_height);
    const uint2 half_size = cloud_half_size(scene_size);
    const uint chosen = pc.quad > 1 ? chosen_pixel(id.xy, half_size) : 0;
    const uint2 pixel =
        pc.quad > 1 ? min(id.xy * 2 + kCloudQuadOrder[chosen], half_size - 1) : id.xy;
    const float2 ndc = cloud_pixel_uv(pixel, scene_size) * 2.0 - 1.0;
    const float3 direction =
        normalize(pc.ray_centre.xyz + ndc.x * pc.ray_right.xyz + ndc.y * pc.ray_up.xyz);
    const float radius = air.bottom_radius / kAtmosphereKilometresPerSceneUnit;
    const float camera_height = pc.camera_position.xyz.y;
    const float surface =
        cloud_surface_distance(pass.scene_depth, pixel, scene_size, pc.depth_scale, pc.depth_offset,
                               dot(direction, normalize(pc.ray_centre.xyz)));
    float limit = surface;
    float2 ground;
    if (camera_height > 0.0 && cloud_shell_hits(camera_height, direction.y, 0.0, radius, ground) &&
        ground.x > 0.0) {
        limit = min(limit, ground.x);
    }

    // The layers, nearest first.
    const float2 top = clouds.base_height + float2(cloud_top(clouds.kind.x), cloud_top(clouds.kind.y)) /
                                                clouds.inverse_thickness;
    float2 spans[2];
    spans[0] = cloud_layer_span(camera_height, direction.y, clouds.base_height.x, top.x, radius);
    spans[1] = cloud_layer_span(camera_height, direction.y, clouds.base_height.y, top.y, radius);
    if (spans[1].y > spans[1].x && spans[1].x < spans[0].x) {
        const float2 first = spans[1];
        spans[1] = spans[0];
        spans[0] = first;
    }

    const EnvironmentParams environment = frame.environment[0];
    float3 sky = kAmbientColor;
    float3 ground_light = kAmbientColor;
    if ((environment.flags & kEnvironmentFlagHasEnvironment) != 0u) {
        const EnvironmentDiffuse diffuse = frame.environment_diffuse[0];
        sky = max(evaluate_environment_diffuse_sh(diffuse, float3(0.0, 1.0, 0.0)), 0.0) *
              environment.intensity;
        ground_light = max(evaluate_environment_diffuse_sh(diffuse, float3(0.0, -1.0, 0.0)), 0.0) *
                       environment.intensity;
    }
    const float cos_theta = dot(direction, air.sun_direction);
    const float phase_once = max(henyey_greenstein_phase(kForward, cos_theta), kForwardFloor);
    const float phase_many = henyey_greenstein_phase(kManyForward, cos_theta) * kManyWeight;

    float3 light = float3(0.0, 0.0, 0.0);
    float transmittance = 1.0;
    float weighted_distance = 0.0;
    float weight = 0.0;
    const float offset = frac(pixel_offset(pixel) + pc.jitter);
    const float light_first_step = kLightDistance / float((1u << pc.light_steps) - 1u);
    uint steps = 0;
    float reached = 0.0; // layers may overlap: no stretch is marched twice
    for (uint span = 0; span < 2 && transmittance > kOpaque; ++span) {
        const float start = max(spans[span].x, reached);
        const float end = min(spans[span].y, limit);
        const float longest = max(spans[span].y - spans[span].x, 0.0) / kSpanSteps;
        // Over a whole step of the empty air, or the averaged frames would all miss the same clouds.
        float t =
            start + offset * 2.0 * min(kNearStep + start * kStepGrowth, longest) * pc.step_scale;
        bool inside = false;
        uint empty = 0;
        while (t < end && steps < pc.max_steps && transmittance > kOpaque) {
            ++steps;
            const float fine = min(kNearStep + t * kStepGrowth, longest) * pc.step_scale;
            const float length = inside ? fine : fine * 2.0;
            const float3 step_offset = direction * t;
            const float altitude = cloud_altitude(step_offset, camera_height, radius);
            const float extinction =
                cloud_extinction(images, pc.camera_position.xyz + step_offset, altitude, true);
            if (!(extinction > 0.0)) {
                if (++empty >= kEmptySteps) {
                    inside = false;
                }
                t += length;
                continue;
            }
            empty = 0;
            if (!inside) {
                // The edge of a cloud: back to where it may start, and shorter steps from there.
                inside = true;
                t = max(t - fine, start);
                continue;
            }

            float towards_sun = 0.0; // the optical depth
            float light_step = light_first_step;
            float light_distance = 0.0;
            for (uint s = 0; s < pc.light_steps; ++s) {
                const float3 light_offset =
                    step_offset + air.sun_direction * (light_distance + light_step * 0.5);
                towards_sun +=
                    cloud_extinction(images, pc.camera_position.xyz + light_offset,
                                     cloud_altitude(light_offset, camera_height, radius), false) *
                    light_step;
                light_distance += light_step;
                light_step *= 2.0;
            }
            const float3 sun = air.sun_illuminance *
                               sun_through_air(air, step_offset, altitude, radius) *
                               (phase_once * exp(-towards_sun) +
                                phase_many * exp(-towards_sun * kManyExtinction));
            // How high the point lies in its layer: the sky reaches the top, the ground the base.
            const float2 heights =
                saturate((altitude - clouds.base_height) / (top - clouds.base_height));
            const float height = altitude < top.x ? heights.x : heights.y;
            const float3 around = 0.5 * kSkyWeight *
                                  (sky * lerp(0.35, 1.0, height) +
                                   ground_light * lerp(0.6, 0.1, height));

            // The exact integral over the step of light scattered with an albedo of 1.
            const float through = exp(-extinction * length);
            const float stopped = transmittance * (1.0 - through);
            light += (sun + around) * stopped;
            weighted_distance += t * stopped;
            weight += stopped;
            transmittance *= through;
            t += length;
        }
        reached = max(reached, end);
    }

    const float distance = weight > 0.0 ? weighted_distance / weight : kCloudFadeEnd;
    // An opaque cloud hides the sun's disc: what is left at kOpaque counts as nothing.
    transmittance = saturate((transmittance - kOpaque) / (1.0 - kOpaque));
    const float shown = 1.0 - smoothstep(kCloudFadeStart, kCloudFadeEnd, distance);
    const float hidden = (1.0 - transmittance) * shown;
    pass.color[id.xy] = float4(light * environment_exposure(environment) * shown,
                               1.0 - hidden);
    pass.distance[id.xy] = float4(distance * 0.001 * hidden, surface * 0.001, float(chosen), 0.0);
}
