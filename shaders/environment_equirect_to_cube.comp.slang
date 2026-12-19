// environment_equirect_to_cube.comp.slang - ADR-0023 section 3 (0024:T003): converts the
// half-float equirect source into mip 0 of the source cube. One job (Device::run_compute_job)
// writes the six faces of one mip; the equirect is in the pass block.
import layouts.environment;
#include "environment_common.slang"

struct PassResources {
    Texture2DArray<float4> equirect;
    [format("rgba16f")]
    RWTexture2DArray<float4> destination;
    SamplerState linear_clamp;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
FaceSizePushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.face_size || id.y >= pc.face_size || id.z >= 6) {
        return;
    }
    const float2 st = (float2(id.xy) + 0.5) / float(pc.face_size);
    const float3 direction = cube_face_direction(id.z, st);
    const float3 radiance =
        pass.equirect.SampleLevel(pass.linear_clamp, float3(equirect_uv(direction), 0.0), 0.0).rgb;
    pass.destination[id] = float4(radiance, 1.0);
}
