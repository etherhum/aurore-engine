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
#include "cloud_light.slang"
#include "cloud_rays.slang"

struct PassResources {
    StructuredBuffer<CloudParams> clouds; // one record
    Texture2D<float4> map;
    Texture3D<float4> shape;
    Texture3D<float4> detail;
    Texture2D<float4> thin; // black in a frame without thin clouds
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

// A step inside a cloud is this long at the camera and grows with the distance; in empty air it is
// twice as long.
static const float kNearStep = 30.0;
static const float kStepGrowth = 0.01;
static const float kSpanSteps = 16.0; // at least so many cross a layer, however thin
static const uint kEmptySteps = 4; // after so many without cloud the long steps return
// Below this transmittance a cloud is opaque.
static const float kOpaque = 0.01;

// A constant value in [0, 1) per pixel, whose neighbours are spread evenly.
float pixel_offset(uint2 pixel) {
    return frac(52.9829189 * frac(dot(float2(pixel), float2(0.06711056, 0.00583715))));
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

// Adds the thin clouds at `distance` behind what the ray has met. They count as no farther than where
// the others start to fade: they have a fade of their own.
void thin_layer(float4 layer, float distance, inout float3 light, inout float transmittance,
                inout float weighted_distance, inout float weight) {
    const float stopped = transmittance * (1.0 - layer.a);
    light += layer.rgb * transmittance;
    weighted_distance += min(distance, kCloudFadeStart) * stopped;
    weight += stopped;
    transmittance *= layer.a;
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
    const float radius = cloud_planet_radius(air);
    const float camera_height = pc.camera_position.xyz.y;
    const float surface =
        cloud_surface_distance(pass.scene_depth, pixel, scene_size, pc.depth_scale, pc.depth_offset,
                               dot(direction, normalize(pc.ray_centre.xyz)));
    float limit = surface;
    float thin_limit = surface < kCloudFadeEnd ? surface : kCloudThinEnd;
    float2 ground;
    if (camera_height > 0.0 && cloud_shell_hits(camera_height, direction.y, 0.0, radius, ground) &&
        ground.x > 0.0) {
        limit = min(limit, ground.x);
        thin_limit = min(thin_limit, ground.x);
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

    const CloudRayLight ray_light = cloud_ray_light(direction, air.sun_direction);
    float3 light = float3(0.0, 0.0, 0.0);
    float transmittance = 1.0;
    float weighted_distance = 0.0;
    float weight = 0.0;
    const float offset = frac(pixel_offset(pixel) + pc.jitter);
    uint steps = 0;
    // The fog's volume holds the clouds up to its end, and no stretch is marched twice where layers
    // overlap.
    float reached = pc.start;
    // The thin clouds take their turn among the steps.
    float thin = cloud_thin_distance(clouds, camera_height, direction.y, radius, thin_limit);
    for (uint span = 0; span < 3 && transmittance > kOpaque; ++span) {
        const bool last = span == 2; // only the thin clouds are left
        if (thin < thin_limit && (last || (spans[span].y > spans[span].x && spans[span].x >= thin))) {
            const float4 layer = cloud_thin_light(images, pass.thin, air, ray_light,
                                                  pc.camera_position.xyz, direction, thin);
            thin_layer(layer, thin, light, transmittance, weighted_distance, weight);
            thin = kCloudThinEnd * 2.0; // done
        }
        if (last || !(spans[span].y > spans[span].x)) {
            continue;
        }
        const float end = min(spans[span].y, limit);
        const float longest = max(spans[span].y - spans[span].x, 0.0) / kSpanSteps;
        float t = max(spans[span].x, reached);
        // The first step is only a part of one, another each frame, which moves all the others:
        // steps that ended at the same places would show as stripes.
        float part = offset;
        bool inside = false;
        uint empty = 0;
        while (t < end && steps < pc.max_steps && transmittance > kOpaque) {
            ++steps;
            if (t >= thin) {
                const float4 layer = cloud_thin_light(images, pass.thin, air, ray_light,
                                                      pc.camera_position.xyz, direction, thin);
                thin_layer(layer, thin, light, transmittance, weighted_distance, weight);
                thin = kCloudThinEnd * 2.0; // done
            }
            // A step stands for the stretch [t, t + length], looked up in its middle.
            const float fine = min(kNearStep + t * kStepGrowth, longest) * pc.step_scale;
            const float length = min((inside ? fine : fine * 2.0) * part, end - t);
            const float at = t + 0.5 * length;
            const float3 step_offset = direction * at;
            const float altitude = cloud_altitude(step_offset, camera_height, radius);
            const float extinction =
                cloud_extinction(images, pc.camera_position.xyz + step_offset, altitude, true);
            if (!(extinction > 0.0)) {
                if (++empty >= kEmptySteps) {
                    inside = false;
                }
                t += length;
                part = 1.0;
                continue;
            }
            empty = 0;
            if (!inside) {
                inside = true; // the edge of a cloud: the same stretch again, in shorter steps
                continue;
            }

            // The exact integral over the step of light scattered with an albedo of 1.
            const float through = exp(-extinction * length);
            const float stopped = transmittance * (1.0 - through);
            light += cloud_light(images, air, ray_light, pc.camera_position.xyz, step_offset,
                                 altitude, 1.0) *
                     stopped;
            weighted_distance += at * stopped;
            weight += stopped;
            transmittance *= through;
            t += length;
            part = 1.0;
        }
        reached = max(reached, end);
    }

    const float distance = weight > 0.0 ? weighted_distance / weight : kCloudFadeEnd;
    // An opaque cloud hides the sun's disc: what is left at kOpaque counts as nothing.
    transmittance = saturate((transmittance - kOpaque) / (1.0 - kOpaque));
    const float shown = 1.0 - smoothstep(kCloudFadeStart, kCloudFadeEnd, distance);
    const float hidden = (1.0 - transmittance) * shown;
    pass.color[id.xy] = float4(light * environment_exposure(frame.environment[0]) * shown,
                               1.0 - hidden);
    pass.distance[id.xy] = float4(distance * 0.001 * hidden, surface * 0.001, float(chosen), 0.0);
}
