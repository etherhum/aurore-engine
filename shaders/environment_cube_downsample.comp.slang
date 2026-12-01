// environment_cube_downsample.comp.slang - ADR-0023 section 3 (0024:T003): one 2 x 2 box
// downsample step of the source cube's mip chain. The previous mip is bound at the job's 2D-array
// sampler slot (the six faces as layers); a bilinear sample at the centre of a destination texel
// lands on the corner shared by exactly the four source texels it covers, inside one face, so the
// result is their exact average.

[[vk::binding(0, 1)]]
Sampler2DArray<float4> source;

[[vk::binding(2, 1)]] [format("rgba16f")]
RWTexture2DArray<float4> destination;

struct PushConstants {
    uint face_size; // the destination mip's face size
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

[[vk::push_constant]]
PushConstants pc;

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.face_size || id.y >= pc.face_size || id.z >= 6) {
        return;
    }
    const float2 uv = (float2(id.xy) + 0.5) / float(pc.face_size);
    destination[id] = float4(source.SampleLevel(float3(uv, float(id.z)), 0.0).rgb, 1.0);
}
