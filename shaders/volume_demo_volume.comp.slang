// volume_demo_volume.comp.slang - 0035:T001 smoke sample (samples/volume_demo): an in-frame compute
// dispatch (CommandList::bind_compute_resources) that writes a time-varying pattern into a 3D
// storage image (set 1, binding 4) from the two colours of the seed buffer (set 1, binding 5).

[[vk::binding(4, 1)]] [format("rgba16f")]
RWTexture3D<float4> volume;

[[vk::binding(5, 1)]]
RWStructuredBuffer<float4> seed;

// Matches samples/volume_demo/main.cpp's ComputePushConstants (16 B).
struct PushConstants {
    float time;
    uint size;
    uint _pad0;
    uint _pad1;
};

[[vk::push_constant]]
PushConstants pc;

[shader("compute")][numthreads(4, 4, 4)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.size || id.y >= pc.size || id.z >= pc.size) {
        return;
    }
    const float3 p = (float3(id) + 0.5) / float(pc.size);
    const float wave = 0.5 + 0.5 * sin(pc.time * 2.0 + (p.x + p.z) * 6.2831853);
    const float3 color = lerp(seed[0].rgb, seed[1].rgb, wave) * (0.35 + 0.65 * p.y);
    volume[id] = float4(color, 1.0);
}
