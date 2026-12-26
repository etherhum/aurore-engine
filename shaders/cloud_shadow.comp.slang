// cloud_shadow.comp.slang - the clouds seen from the sun (ADR-0055 Decision 5): one ray per texel of
// a square map around the camera, along the light, through the layers between the sun and the ground.
// r: the part of the sun they hide. g: how deep they lie along the light from the camera's plane
// (km), weighted by what each step hides, times r, so that the map may be filtered. b: half their
// length along the light (km), times r. cloud_shadow_blur.comp.slang softens it, and
// cloud_shadow.slang reads it.
#include "cloud_common.slang"

struct PassResources {
    StructuredBuffer<CloudParams> clouds;       // one record
    StructuredBuffer<CloudShadowParams> shadow; // one record
    Texture2D<float4> map;
    Texture3D<float4> shape;
    Texture3D<float4> detail;
    SamplerState linear_repeat;
    [format("rgba16f")]
    RWTexture2D<float4> destination;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
CloudShadowPushConstants pc;

// The steps through a layer are about this long (m), but no more than so many.
static const float kStepLength = 80.0;
static const float kFewestSteps = 4.0;
static const float kMostSteps = 20.0;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.size || id.y >= pc.size) {
        return;
    }
    CloudImages images;
    images.params = pass.clouds[0];
    images.map = pass.map;
    images.shape = pass.shape;
    images.detail = pass.detail;
    images.linear_repeat = pass.linear_repeat;
    const CloudParams clouds = images.params;
    const CloudShadowParams shadow = pass.shadow[0];

    // The texel's ray crosses the camera's plane here.
    const float2 from_centre =
        ((float2(id.xy) + 0.5) / float(pc.size) - 0.5 - shadow.centre_offset) /
        shadow.inverse_extent;
    const float3 base = shadow.right * from_centre.x + shadow.up * from_centre.y;
    const float camera_height = shadow.origin.y;
    const float height = cloud_altitude(base, camera_height, pc.radius);
    const float rise =
        dot(normalize(float3(base.x, pc.radius + camera_height + base.y, base.z)), shadow.toward_sun);
    const float2 top = clouds.base_height + float2(cloud_top(clouds.kind.x), cloud_top(clouds.kind.y)) /
                                                clouds.inverse_thickness;

    // From the sun down, so the high layer first where it is above the low one.
    const bool high_first = clouds.base_height.y > clouds.base_height.x;
    float transmittance = 1.0;
    float weighted_depth = 0.0;
    float weighted_square = 0.0; // around `reference`
    float reference = 0.0;
    bool found = false;
    for (uint i = 0; i < 2; ++i) {
        const uint layer = (i == 0) == high_first ? 1 : 0;
        if (!(clouds.coverage[layer] > 0.0)) {
            continue;
        }
        const float2 span =
            cloud_rising_span(height, rise, clouds.base_height[layer], top[layer], pc.radius);
        const float steps =
            clamp(ceil((span.y - span.x) / kStepLength), kFewestSteps, kMostSteps);
        const float length = (span.y - span.x) / steps;
        if (!(length > 0.0)) {
            continue;
        }
        for (uint s = 0; s < uint(steps); ++s) {
            const float along = span.y - (float(s) + 0.5) * length;
            const float3 offset = base + shadow.toward_sun * along;
            const float extinction =
                cloud_extinction(images, shadow.origin + offset,
                                 cloud_altitude(offset, camera_height, pc.radius), false);
            if (!(extinction > 0.0)) {
                continue;
            }
            const float depth = -along * 0.001;
            if (!found) {
                found = true;
                reference = depth;
            }
            const float through = exp(-extinction * length);
            const float stopped = transmittance * (1.0 - through);
            weighted_depth += (depth - reference) * stopped;
            weighted_square += (depth - reference) * (depth - reference) * stopped;
            transmittance *= through;
        }
    }
    const float hidden = 1.0 - transmittance;
    if (!(hidden > 0.0)) {
        pass.destination[id.xy] = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }
    const float mean = weighted_depth / hidden;
    // An even spread between two ends has a third of the square of half their distance as variance.
    const float half_length = sqrt(max(weighted_square / hidden - mean * mean, 0.0) * 3.0);
    pass.destination[id.xy] = float4(hidden, (reference + mean) * hidden, half_length * hidden, 0.0);
}
