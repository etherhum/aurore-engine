// cloud_noise.comp.slang - the clouds' two tiling 3D noises (ADR-0055), computed once from integer
// hashes for the first frame with clouds.
#include "cloud_common.slang"

struct PassResources {
    [format("rgba8")]
    RWTexture3D<float4> destination;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
CloudNoisePushConstants pc;

[shader("compute")][numthreads(4, 4, 4)] void main(uint3 id : SV_DispatchThreadID) {
    const float3 p = (float3(id) + 0.5) / float(pc.size);
    pass.destination[id] = pc.kind == kCloudNoiseShape ? cloud_shape_texel(p) : cloud_detail_texel(p);
}
