// fog_integrate.comp.slang - ADR-0034 section 1 (0036:T002): the front-to-back integration of the
// injected froxel volume into the integrated volume the post pass applies. One thread per column
// (x, y): slice z's medium (the injected volume's texel: pre-exposed scattered radiance rgb,
// extinction a) is integrated over its segment [fog_slice_start(z), fog_slice_end(z)] with
// Frostbite's energy-conserving closed form (Hillaire 2015), evaluated as S * L * (1 - e^-x) / x
// like the CPU reference so optically thin froxels keep their precision, and texel z receives the
// in-scattered radiance (rgb, pre-exposed) and the transmittance (a) from the camera to
// fog_slice_end(z). Mirrors lighting::integrate_fog_column (the CPU oracle). Reads the injected
// volume through the compute set's sampled-volume slot (ComputeShaderReadOnly) and the fog record
// at set 0; writes the storage-volume slot.
#include "fog_common.slang"

[[vk::binding(16, 0)]]
StructuredBuffer<FogParams> fog;

[[vk::binding(3, 1)]]
Sampler3D<float4> injected;

[[vk::binding(4, 1)]] [format("rgba16f")]
RWTexture3D<float4> destination;

// Matches aurore::scene_renderer's FogIntegratePushConstants (16 B).
struct PushConstants {
    uint width;
    uint height;
    uint _pad0;
    uint _pad1;
};

[[vk::push_constant]]
PushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.width || id.y >= pc.height) {
        return;
    }
    const FogParams params = fog[0];
    const float count = float(max(params.slice_count, 1u));
    const float2 uv = (float2(id.xy) + 0.5) / float2(pc.width, pc.height);
    float3 inscattering = float3(0.0, 0.0, 0.0);
    float transmittance = 1.0;
    for (uint z = 0; z < params.slice_count; ++z) {
        // The texel centre: the trilinear sampler returns the texel exactly.
        const float4 medium = injected.SampleLevel(float3(uv, (float(z) + 0.5) / count), 0.0);
        const float length = fog_slice_end(params, z) - fog_slice_start(params, z);
        const float optical_depth = medium.a * length;
        inscattering += transmittance * medium.rgb * (length * fog_one_minus_exp_over_x(optical_depth));
        transmittance *= exp(-optical_depth);
        destination[uint3(id.xy, z)] = float4(inscattering, transmittance);
    }
}
