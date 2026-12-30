// exposure_histogram.comp.slang - how bright the image is (ADR-0059 Decision 5): the histogram of the
// luminance that the post pass is about to show, of one pixel in kExposurePixelStep squared. Its bins
// are steps of the scene's own light, not of the exposed one, so a still image has the same target
// whatever the exposure is on the way there. Pixels that hold no light of the scene (alpha 0) do not
// count.
import layouts.frame;
import layouts.lighting;
#include "atmosphere_common.slang"
#include "cloud_rays.slang"
#include "cloud_shadow.slang"
#include "environment_params.slang"
#include "frame_block.slang"
#include "fog_common.slang"
#include "air.slang"
#include "exposure.slang"

[[vk::push_constant]]
PostPushConstants pc;

struct PassResources {
    // The images of the post pass.
    Texture2D<float4> scene_color;
    DepthTexture2D scene_depth;
    Texture2D<float4> cloud_color;
    Texture2D<float4> cloud_distance;
    Texture2D<float4> particles;
    StructuredBuffer<ExposureParams> params; // one record
    RWStructuredBuffer<uint> histogram;      // kExposureBins, cleared
};

ParameterBlock<PassResources> pass;

#include "compose.slang"

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const uint2 pixel = id.xy * kExposurePixelStep + kExposurePixelStep / 2;
    if (any(pixel >= uint2(pc.screen_size))) {
        return;
    }
    const int3 texel = int3(int2(pixel), 0);
    const float4 scene = pass.scene_color.Load(texel);
    if (scene.a < 0.5) {
        return;
    }
    const float3 light = composed_light(float2(pixel) + 0.5, scene, floating_light(texel));
    const float bin = exposure_bin(pass.params[0], frame.exposure[0],
                                   dot(light, float3(0.2126, 0.7152, 0.0722)));
    // Over the two nearest bins, so that the mean moves evenly.
    const uint below = min(uint(bin), kExposureBins - 1);
    const uint above = min(uint(frac(bin) * float(kExposurePixelWeight)), kExposurePixelWeight);
    InterlockedAdd(pass.histogram[below], kExposurePixelWeight - above);
    InterlockedAdd(pass.histogram[min(below + 1, kExposureBins - 1)], above);
}
