// volume_demo.frag.slang - 0035:T001 smoke sample (samples/volume_demo): samples the device-global
// atmosphere bindings of set 0 that Device::bind_atmosphere filled: the sky-view lookup
// (binding 12, a 2D image) in the upper half of the screen and a moving slice of the aerial
// perspective volume (binding 13, a 3D image, trilinear) in the lower half. Drawn over the
// full-screen triangle of environment_background.vert.slang.

[[vk::binding(12, 0)]]
Sampler2D<float4> skyView;

[[vk::binding(13, 0)]]
Sampler3D<float4> aerialPerspective;

// Matches samples/volume_demo/main.cpp's PresentPushConstants (16 B).
struct PushConstants {
    float time;
    float _pad0;
    float _pad1;
    float _pad2;
};

[[vk::push_constant]]
PushConstants pc;

struct FragmentInput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

[shader("fragment")] float4 main(FragmentInput input) : SV_Target {
    const float2 uv = input.ndc * 0.5 + 0.5;
    if (uv.y < 0.5) {
        return float4(skyView.Sample(float2(uv.x, uv.y * 2.0)).rgb, 1.0);
    }
    const float slice = 0.5 + 0.5 * sin(pc.time);
    return float4(aerialPerspective.Sample(float3(uv.x, (uv.y - 0.5) * 2.0, slice)).rgb, 1.0);
}
