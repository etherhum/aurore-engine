// cloud_map.comp.slang - the clouds seen from above (ADR-0055): how much cloud each layer holds at a
// place, over kCloudMapExtent metres that repeat. Made again when the coverage changes.
#include "cloud_common.slang"

struct PassResources {
    [format("rgba8")]
    RWTexture2DArray<float4> destination;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
CloudMapPushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const float2 p = (float2(id.xy) + 0.5) / float(pc.size);
    pass.destination[uint3(id.xy, 0)] = float4(cloud_map_texel(p, pc.coverage), 0.0, 1.0);
}
