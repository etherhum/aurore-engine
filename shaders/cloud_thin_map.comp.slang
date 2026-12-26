// cloud_thin_map.comp.slang - the pattern of the thin high clouds (ADR-0055) over kCloudMapExtent
// metres that repeat: r where they lie, g their streaks. Computed once: the coverage applies when it
// is read.
#include "cloud_common.slang"

struct PassResources {
    [format("rgba8")]
    RWTexture2DArray<float4> destination;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
CloudThinMapPushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const float2 p = (float2(id.xy) + 0.5) / float(pc.size);
    pass.destination[uint3(id.xy, 0)] = float4(cloud_thin_texel(p), 0.0, 1.0);
}
