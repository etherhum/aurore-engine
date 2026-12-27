// particles.slang - the block and the interface of the stages that draw the particles (ADR-0056).
// Included, never compiled alone.
import layouts.particles;

struct PassResources {
    StructuredBuffer<ParticleParams> params; // one record
    DepthTexture2D scene_depth;
};

ParameterBlock<PassResources> pass;

struct ParticleVertex {
    float4 position : SV_Position;
    float2 corner : TEXCOORD0; // [-1, 1] over the speck
    nointerpolation float4 color : TEXCOORD1;
    nointerpolation float view_depth : TEXCOORD2; // m
};
