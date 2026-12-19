// volume_demo_sky.comp.slang - 0035:T001 smoke sample (samples/volume_demo): an in-frame compute
// dispatch that writes a moving gradient into a 2D storage image (a one-layer
// 2D array) from the colours of the seed buffer.

import layouts.demo;

struct PassResources {
    [format("rgba16f")]
    RWTexture2DArray<float4> sky;
    RWStructuredBuffer<float4> seed;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
VolumeDemoSkyPushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.width || id.y >= pc.height) {
        return;
    }
    const float2 uv = (float2(id.xy) + 0.5) / float2(pc.width, pc.height);
    const float band = frac(uv.x + pc.time * 0.2);
    const float3 color = lerp(pass.seed[1].rgb, pass.seed[0].rgb, uv.y) * (0.5 + 0.5 * band);
    pass.sky[uint3(id.xy, 0)] = float4(color, 1.0);
}
