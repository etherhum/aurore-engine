// cloud_sky_cube.comp.slang - the clouds in the sky that lights the scene (ADR-0055): mip 0 of the
// source cube of the sky's environment, which holds the clear sky, takes the clouds as the camera
// sees them. A simpler march than cloud_march.comp.slang: long steps and no detail noise. Below the
// horizon the ground loses the sun that the clouds take from it.
//
// The clouds are lit by the clear sky's coefficients and never by the environment they are in: it
// would darken them, and they it, from one build to the next.
#include "cloud_light.slang"
#include "cloud_rays.slang"
#include "environment_common.slang"

struct PassResources {
    StructuredBuffer<CloudParams> clouds; // one record
    Texture2D<float4> map;
    Texture3D<float4> shape;
    Texture3D<float4> detail;
    Texture2D<float4> thin; // black in a frame without thin clouds
    SamplerState linear_repeat;
    StructuredBuffer<EnvironmentDiffuse> clear_diffuse;
    [format("rgba16f")]
    RWTexture2DArray<float4> cube;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
CloudSkyCubePushConstants pc;

static const float kHalfFloatMax = 65504.0;
// The length of a step (m) at the camera, and how it grows with the distance.
static const float kNearStep = 80.0;
static const float kStepGrowth = 0.04;
static const uint kMostSteps = 40;
static const uint kLightSteps = 3;
static const float kOpaque = 0.01;
// The light of the ground under a closed cover, as a part of the sunlit ground's.
static const float kCoveredGround = 0.25;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.face_size || id.y >= pc.face_size || id.z >= 6) {
        return;
    }
    const AtmosphereParams air = frame.atmosphere[0];
    CloudImages images;
    images.params = pass.clouds[0];
    images.params.light_steps = kLightSteps;
    images.map = pass.map;
    images.shape = pass.shape;
    images.detail = pass.detail;
    images.linear_repeat = pass.linear_repeat;
    const CloudParams clouds = images.params;

    const float3 direction =
        cube_face_direction(id.z, (float2(id.xy) + 0.5) / float(pc.face_size));
    const float3 camera = pc.camera_position.xyz;
    const float radius = cloud_planet_radius(air);

    float3 behind = pass.cube[id].rgb;
    float limit = kCloudFadeEnd;
    float thin_limit = kCloudThinEnd;
    float2 ground;
    if (camera.y > 0.0 && cloud_shell_hits(camera.y, direction.y, 0.0, radius, ground) &&
        ground.x > 0.0) {
        limit = min(limit, ground.x);
        thin_limit = min(thin_limit, ground.x);
        behind *= lerp(kCoveredGround, 1.0,
                       cloud_shadow_visibility(frame.cloud_shadow[0], frame.cloud_shadow_map,
                                               frame.linear_clamp, camera + direction * ground.x));
    }

    // The layers, nearest first.
    const float2 top = clouds.base_height + float2(cloud_top(clouds.kind.x), cloud_top(clouds.kind.y)) /
                                                clouds.inverse_thickness;
    float2 spans[2];
    spans[0] = cloud_layer_span(camera.y, direction.y, clouds.base_height.x, top.x, radius);
    spans[1] = cloud_layer_span(camera.y, direction.y, clouds.base_height.y, top.y, radius);
    if (spans[1].y > spans[1].x && spans[1].x < spans[0].x) {
        const float2 first = spans[1];
        spans[1] = spans[0];
        spans[0] = first;
    }

    const CloudRayLight ray_light =
        cloud_ray_light(direction, air.sun_direction, pass.clear_diffuse[0], 1.0);
    float3 light = float3(0.0, 0.0, 0.0);
    float transmittance = 1.0;
    float weighted_distance = 0.0;
    float reached = 0.0;
    uint steps = 0;
    for (uint span = 0; span < 2; ++span) {
        const float end = min(spans[span].y, limit);
        float t = max(spans[span].x, reached);
        while (t < end && steps < kMostSteps && transmittance > kOpaque) {
            ++steps;
            const float length = min(kNearStep + t * kStepGrowth, end - t);
            const float at = t + 0.5 * length;
            const float3 offset = direction * at;
            const float altitude = cloud_altitude(offset, camera.y, radius);
            const float extinction = cloud_extinction(images, camera + offset, altitude, false);
            if (extinction > 0.0) {
                const float through = exp(-extinction * length);
                const float stopped = transmittance * (1.0 - through);
                light += cloud_light(images, air, ray_light, camera, offset, altitude, 1.0) * stopped;
                weighted_distance += at * stopped;
                transmittance *= through;
            }
            t += length;
        }
        reached = max(reached, end);
    }
    // Behind the others, even for a camera among them: at most a cloud above it shows too bright.
    const float thin = cloud_thin_distance(clouds, camera.y, direction.y, radius, thin_limit);
    if (thin < thin_limit && transmittance > kOpaque) {
        const float4 layer =
            cloud_thin_light(images, pass.thin, air, ray_light, camera, direction, thin);
        light += layer.rgb * transmittance;
        weighted_distance += min(thin, kCloudFadeStart) * transmittance * (1.0 - layer.a);
        transmittance *= layer.a;
    }
    const float stopped = 1.0 - transmittance;
    if (stopped > 0.0) {
        const float distance = weighted_distance / stopped;
        const float shown = 1.0 - smoothstep(kCloudFadeStart, kCloudFadeEnd, distance);
        // The air in front of the clouds, as thick as half way to them, turns them into the sky.
        const float height = max(camera.y + 0.5 * distance * direction.y, 0.0) *
                             kAtmosphereKilometresPerSceneUnit;
        const float3 thickness = air.rayleigh_scattering * exp(height * air.rayleigh_exp_scale) +
                                 air.mie_extinction * exp(height * air.mie_exp_scale);
        const float3 clear =
            exp(-thickness * (distance * kAtmosphereKilometresPerSceneUnit)) * shown;
        behind = lerp(behind, light + behind * transmittance, clear);
    }
    pass.cube[id] = float4(clamp(behind, 0.0, kHalfFloatMax), 1.0);
}
