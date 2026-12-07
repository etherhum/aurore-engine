// atmosphere_check.frag.slang - 0035:T001a, T002a and T002b GPU check (samples/atmosphere_check): copies
// the device-global transmittance (binding 10) or multiple-scattering (binding 11) lookup texel, or
// one slice of the aerial-perspective volume (binding 13) or (0036:T002) of the integrated fog volume
// (binding 15), or (0035:T002b) diffuse coefficient x of the
// environment record (binding 9, after Device::bind_environment_diffuse's copy), under each pixel into the R32G32_UINT
// attachment as raw float bits (two channels per pass), so the sample can read them back through
// Device::read_image_pixel_uint2_sync and compare them with the CPU reference. Drawn over the
// full-screen triangle of environment_background.vert.slang into a target the size of the
// transmittance lookup.

#include "environment_params.slang"

[[vk::binding(9, 0)]]
StructuredBuffer<EnvironmentParams> environmentParams;

[[vk::binding(10, 0)]]
Sampler2D<float4> atmosphereTransmittance;

[[vk::binding(11, 0)]]
Sampler2D<float4> atmosphereMultiScattering;

[[vk::binding(13, 0)]]
Sampler3D<float4> atmosphereAerialPerspective;

[[vk::binding(15, 0)]]
Sampler3D<float4> fogVolume;

// Matches samples/atmosphere_check/main.cpp's CheckPushConstants (32 B).
struct PushConstants {
    uint lookup;       // 0 = transmittance, 1 = multiple scattering, 2 = aerial perspective,
                       // 3 = the environment record's diffuse coefficients (width 9, height 1),
                       // 4 = the integrated fog volume
    uint channel_pair; // 0 = rg, 1 = ba
    uint width;        // the selected lookup's size
    uint height;
    uint depth;        // the selected volume's slices
    uint slice;        // the slice copied
    uint _pad0;
    uint _pad1;
};

[[vk::push_constant]]
PushConstants pc;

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
        value = atmosphereTransmittance.SampleLevel(uv, 0.0);
    } else if (pc.lookup == 1) {
        value = atmosphereMultiScattering.SampleLevel(uv, 0.0);
    } else if (pc.lookup == 3) {
        value = environmentParams[0].diffuse_sh[min(texel.x, 8u)];
    } else if (pc.lookup == 4) {
        const float w = (float(pc.slice) + 0.5) / float(max(pc.depth, 1u));
        value = fogVolume.SampleLevel(float3(uv, w), 0.0);
    } else {
        const float w = (float(pc.slice) + 0.5) / float(max(pc.depth, 1u));
        value = atmosphereAerialPerspective.SampleLevel(float3(uv, w), 0.0);
    }
    output.color = float4(value.rgb, 1.0);
    output.bits = pc.channel_pair == 0 ? asuint(value.rg) : asuint(value.ba);
    return output;
}
