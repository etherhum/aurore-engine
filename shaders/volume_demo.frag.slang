// volume_demo.frag.slang - 0035:T001 smoke sample (samples/volume_demo): shows the two images the
// compute passes wrote, the 2D one in the upper half of the screen and a moving slice of the 3D one
// (trilinear) in the lower half. Drawn over the full-screen triangle of
// environment_background.vert.slang.

import layouts.demo;

struct PassResources {
    Texture2D<float4> sky;
    Texture3D<float4> volume;
    SamplerState linear_clamp;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
VolumeDemoPresentPushConstants pc;

struct FragmentInput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    const float2 uv = input.ndc * 0.5 + 0.5;
    if (uv.y < 0.5) {
        return float4(pass.sky.Sample(pass.linear_clamp, float2(uv.x, uv.y * 2.0)).rgb, 1.0);
    }
    const float slice = 0.5 + 0.5 * sin(pc.time);
    const float3 position = float3(uv.x, (uv.y - 0.5) * 2.0, slice);
    return float4(pass.volume.Sample(pass.linear_clamp, position).rgb, 1.0);
}
