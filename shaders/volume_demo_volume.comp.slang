// volume_demo_volume.comp.slang - 0035:T001 smoke sample (samples/volume_demo): an in-frame compute
// dispatch (CommandList::bind_group) that writes a time-varying pattern into a 3D
// storage image from the two colours of the seed buffer.

import layouts.demo;

struct PassResources {
    [format("rgba16f")]
    RWTexture3D<float4> volume;
    RWStructuredBuffer<float4> seed;
};

ParameterBlock<PassResources> pass;

[[vk::push_constant]]
VolumeDemoVolumePushConstants pc;

[shader("compute")][numthreads(4, 4, 4)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.size || id.y >= pc.size || id.z >= pc.size) {
        return;
    }
    const float3 p = (float3(id) + 0.5) / float(pc.size);
    const float wave = 0.5 + 0.5 * sin(pc.time * 2.0 + (p.x + p.z) * 6.2831853);
    const float3 color = lerp(pass.seed[0].rgb, pass.seed[1].rgb, wave) * (0.35 + 0.65 * p.y);
    pass.volume[id] = float4(color, 1.0);
}
