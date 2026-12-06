// volume_demo_sky.comp.slang - 0035:T001 smoke sample (samples/volume_demo): an in-frame compute
// dispatch that writes a moving gradient into a 2D storage image (set 1, binding 2, a one-layer
// 2D array) from the colours of the seed buffer (set 1, binding 5).

[[vk::binding(2, 1)]] [format("rgba16f")]
RWTexture2DArray<float4> sky;

[[vk::binding(5, 1)]]
RWStructuredBuffer<float4> seed;

// Matches samples/volume_demo/main.cpp's ComputePushConstants (16 B).
struct PushConstants {
    float time;
    uint width;
    uint height;
    uint _pad0;
};

[[vk::push_constant]]
PushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.width || id.y >= pc.height) {
        return;
    }
    const float2 uv = (float2(id.xy) + 0.5) / float2(pc.width, pc.height);
    const float band = frac(uv.x + pc.time * 0.2);
    const float3 color = lerp(seed[1].rgb, seed[0].rgb, uv.y) * (0.5 + 0.5 * band);
    sky[uint3(id.xy, 0)] = float4(color, 1.0);
}
