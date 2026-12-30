// cloud_history.comp.slang - completes the clouds over several frames (ADR-0055): the marched pixels
// of this frame, averaged with the last frame's image where that still shows the same clouds. The
// clouds' own distance and the wind say where the last frame had them. Nothing is kept that the
// neighbours of this frame at the same depth do not show, so a cloud that a ridge has hidden, or
// that has moved on, leaves no trail.
//
// It writes the light (rgb) and the transmittance (a), and in the second image how far the clouds
// are (r: kilometres times what they hide), the surface behind them (g: kilometres) and how many
// frames the pixel has averaged (b).
#include "cloud_rays.slang"
import layouts.clouds;
import layouts.environment;

struct PassResources {
    Texture2D<float4> marched_color;
    Texture2D<float4> marched_distance;
    Texture2D<float4> previous_color;
    Texture2D<float4> previous_distance;
    DepthTexture2D scene_depth;
    StructuredBuffer<ExposureState> exposure; // this frame's
    [format("rgba16f")]
    RWTexture2DArray<float4> color;
    [format("rgba16f")]
    RWTexture2DArray<float4> distance;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
CloudHistoryPushConstants pc;

// A still pixel averages this many frames, the length of a run of the rays' starts.
static const float kMostFrames = 32.0;
// Until it has averaged so many it leans on its neighbours: one ray alone is grainy.
static const float kLeaningFrames = 4.0;
// One that moves by a pixel or more, fewer: it is filtered at each move.
static const float kMovingFrames = 8.0;
// How far past its neighbours' values the last frame may lie, as a part of their range: at rest they
// are noisier than the average, which must stay.
static const float kStillSlack = 1.0;
static const float kMovingSlack = 0.1;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.width || id.y >= pc.height) {
        return;
    }
    const uint2 pixel = id.xy;
    const uint2 scene_size = uint2(pc.scene_width, pc.scene_height);
    const int2 half_size = int2(pc.width, pc.height);
    const uint quad = (pc.flags & kCloudHistoryQuads) != 0 ? 2 : 1;
    const int2 marched_size = (half_size + int(quad) - 1) / int(quad);
    const float2 ndc = cloud_pixel_uv(pixel, scene_size) * 2.0 - 1.0;
    const float3 direction =
        normalize(pc.ray_centre.xyz + ndc.x * pc.ray_right.xyz + ndc.y * pc.ray_up.xyz);
    const float surface =
        cloud_surface_distance(pass.scene_depth, pixel, scene_size, pc.depth_scale, pc.depth_offset,
                               dot(direction, normalize(pc.ray_centre.xyz)));

    // This frame's: the neighbours before the same surface, and the pixel itself if it was marched.
    float4 low = float4(1e6, 1e6, 1e6, 1e6);
    float4 high = -low;
    float low_distance = 1e6;
    float high_distance = -1e6;
    float4 near_color = float4(0.0, 0.0, 0.0, 0.0);
    float near_distance = 0.0;
    float weights = 0.0;
    bool own = false;
    float4 own_color = float4(0.0, 0.0, 0.0, 1.0);
    float own_distance = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const int2 texel = int2(pixel / quad) + int2(x, y);
            if (any(texel < 0) || any(texel >= marched_size)) {
                continue;
            }
            const float4 color = pass.marched_color.Load(int3(texel, 0));
            const float4 distance = pass.marched_distance.Load(int3(texel, 0));
            if (!cloud_same_surface(distance.g * 1000.0, surface)) {
                continue;
            }
            int2 at = texel;
            if (quad > 1) {
                at = min(texel * 2 + int2(kCloudQuadOrder[uint(distance.b + 0.5)]), half_size - 1);
            }
            const float2 apart = float2(at - int2(pixel));
            const float weight = exp(-dot(apart, apart) * 0.5 / float(quad * quad));
            near_color += color * weight;
            near_distance += distance.r * weight;
            weights += weight;
            low = min(low, color);
            high = max(high, color);
            low_distance = min(low_distance, distance.r);
            high_distance = max(high_distance, distance.r);
            if (all(at == int2(pixel))) {
                own = true;
                own_color = color;
                own_distance = distance.r;
            }
        }
    }
    // No ray went to this surface: the last frame is all there is to go by, or no cloud.
    const bool known = weights > 0.0;
    if (known) {
        near_color /= weights;
        near_distance /= weights;
    } else {
        near_color = float4(0.0, 0.0, 0.0, 1.0);
    }

    float4 color = near_color;
    float distance = near_distance;
    float frames = own ? 1.0 : 0.0;

    if ((pc.flags & kCloudHistoryUsable) != 0) {
        // Where the last frame saw what this pixel shows.
        const float hidden = 1.0 - near_color.a;
        const float metres =
            hidden > 1e-3 ? min(near_distance / hidden * 1000.0, surface) : surface;
        const float3 offset = direction * metres + pc.to_previous_origin.xyz;
        const float3 projected =
            float3(dot(pc.to_previous_row0.xyz, offset), dot(pc.to_previous_row1.xyz, offset),
                   dot(pc.to_previous_row2.xyz, offset));
        if (projected.z > 0.0) {
            const float2 uv = projected.xy / projected.z * 0.5 + 0.5;
            const float2 position = uv * float2(scene_size) * 0.5 - 0.5;
            const float2 base = floor(position);
            const float2 part = position - base;
            float4 kept = float4(0.0, 0.0, 0.0, 0.0);
            float2 kept_distance = float2(0.0, 0.0); // and the frames
            float kept_weight = 0.0;
            for (int i = 0; i < 4; ++i) {
                const int2 corner = int2(i & 1, i >> 1);
                const int2 texel = int2(base) + corner;
                if (any(texel < 0) || any(texel >= half_size)) {
                    continue;
                }
                const float4 there = pass.previous_distance.Load(int3(texel, 0));
                if (!cloud_same_surface(there.g * 1000.0, surface)) {
                    continue;
                }
                const float2 side = lerp(1.0 - part, part, float2(corner));
                const float weight = side.x * side.y;
                kept += pass.previous_color.Load(int3(texel, 0)) * weight;
                kept_distance += there.rb * weight;
                kept_weight += weight;
            }
            if (kept_weight > 0.05) {
                kept /= kept_weight;
                kept.rgb *= pass.exposure[0].change; // it has the last frame's exposure
                kept_distance /= kept_weight;
                const float moved = saturate(length(position - float2(pixel)));
                const float slack = lerp(kStillSlack, kMovingSlack, moved);
                const float4 range = (high - low) * slack;
                const float4 limited = known ? clamp(kept, low - range, high + range) : kept;
                const float distance_range = (high_distance - low_distance) * slack;
                const float limited_distance =
                    known ? clamp(kept_distance.x, low_distance - distance_range,
                                  high_distance + distance_range)
                          : kept_distance.x;
                // What had to change much starts its average again.
                const float changed = abs(limited.a - kept.a);
                frames = min(kept_distance.y, lerp(kMostFrames, kMovingFrames, moved) - 1.0) *
                         saturate(1.0 - changed * 4.0);
                if (own) {
                    frames += 1.0;
                    const float alone = saturate(frames / kLeaningFrames);
                    color = lerp(limited, lerp(near_color, own_color, alone), 1.0 / frames);
                    distance = lerp(limited_distance, lerp(near_distance, own_distance, alone),
                                    1.0 / frames);
                } else if (frames > 0.0) {
                    color = limited;
                    distance = limited_distance;
                }
            }
        }
    }
    pass.color[uint3(pixel, 0)] = float4(max(color.rgb, 0.0), saturate(color.a));
    pass.distance[uint3(pixel, 0)] = float4(max(distance, 0.0), surface * 0.001, frames, 0.0);
}
