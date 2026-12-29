// atmosphere_check.frag.slang - 0035:T001a, T002a and T002b GPU check (samples/atmosphere_check): copies
// the frame block's transmittance or multiple-scattering lookup texel, or one slice of its
// aerial-perspective volume or (0036:T002) of its integrated fog volume, or one layer of its sky view, or (0035:T002b) diffuse
// coefficient x of its environment, under each pixel into the R32G32_UINT
// attachment as raw float bits (two channels per pass), so the sample can read them back through
// Device::read_image_pixel_uint2_sync and compare them with the CPU reference. Drawn over the
// full-screen triangle of environment_background.vert.slang into a target the size of the
// transmittance lookup.

import layouts.demo;
#include "frame_block.slang"

[[vk::push_constant]]
AtmosphereCheckPushConstants pc;

struct FragmentInput {
    float4 position : SV_Position;
    float2 ndc : TEXCOORD0;
};

struct FragmentOutput {
    float4 color : SV_Target0;
    uint2 bits : SV_Target1;
};

[shader("fragment")] FragmentOutput main(FragmentInput input) {
    const uint2 texel = uint2(input.position.xy);
    FragmentOutput output;
    output.color = float4(0.0, 0.0, 0.0, 1.0);
    output.bits = uint2(0, 0);
    if (texel.x >= pc.width || texel.y >= pc.height) {
        return output;
    }
    // The texel centre: bilinear (trilinear) filtering returns the texel itself.
    const float2 uv = (float2(texel) + 0.5) / float2(pc.width, pc.height);
    float4 value;
    if (pc.lookup == 0) {
        value = frame.atmosphere_transmittance.SampleLevel(frame.linear_clamp, uv, 0.0);
    } else if (pc.lookup == 1) {
        value = frame.atmosphere_multi_scattering.SampleLevel(frame.linear_clamp, uv, 0.0);
    } else if (pc.lookup == 3) {
        value = frame.environment_diffuse[0].coefficients[min(texel.x, 8u)];
    } else if (pc.lookup == 5) {
        value = frame.atmosphere_sky_view.SampleLevel(frame.linear_clamp,
                                                      float3(uv, float(pc.slice)), 0.0);
    } else if (pc.lookup == 4) {
        const float w = (float(pc.slice) + 0.5) / float(max(pc.depth, 1u));
        value = frame.fog_volume.SampleLevel(frame.linear_clamp, float3(uv, w), 0.0);
    } else {
        const float w = (float(pc.slice) + 0.5) / float(max(pc.depth, 1u));
        value = frame.atmosphere_aerial_perspective.SampleLevel(frame.linear_clamp,
                                                                float3(uv, w), 0.0);
    }
    output.color = float4(value.rgb, 1.0);
    output.bits = pc.channel_pair == 0 ? asuint(value.rg) : asuint(value.ba);
    return output;
}
