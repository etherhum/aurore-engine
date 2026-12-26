// cloud_shadow_blur.comp.slang - softens the clouds' shadow map (ADR-0055 Decision 5): the sun is no
// point, and a texel must not show on the ground. Every channel is weighted by what is hidden, so a
// plain average is right.
import layouts.clouds;

struct PassResources {
    Texture2D<float4> source;
    [format("rgba16f")]
    RWTexture2D<float4> destination;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
CloudShadowPushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.size || id.y >= pc.size) {
        return;
    }
    static const float kWeights[3] = {6.0 / 16.0, 4.0 / 16.0, 1.0 / 16.0};
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            const int2 texel = clamp(int2(id.xy) + int2(x, y), int2(0, 0), int2(pc.size) - 1);
            sum += pass.source.Load(int3(texel, 0)) * (kWeights[abs(x)] * kWeights[abs(y)]);
        }
    }
    pass.destination[id.xy] = sum;
}
