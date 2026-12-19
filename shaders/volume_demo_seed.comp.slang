// volume_demo_seed.comp.slang - 0035:T001 smoke sample (samples/volume_demo): the blocking compute
// job that writes the seed storage buffer once at start. The two colours it
// writes tint the in-frame volume and sky dispatches, which read the buffer back.

struct PassResources {
    RWStructuredBuffer<float4> seed;
};

ParameterBlock<PassResources> pass;

[shader("compute")][numthreads(1, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x == 0) {
        pass.seed[0] = float4(0.10, 0.45, 1.00, 1.0);
        pass.seed[1] = float4(1.00, 0.55, 0.15, 1.0);
    }
}
