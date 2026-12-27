// particles.slang - the block and the interface of the stages that draw the particles (ADR-0056).
// Included, never compiled alone.
import layouts.particles;

struct PassResources {
    StructuredBuffer<ParticleParams> params; // one record
    DepthTexture2D scene_depth;
};

ParameterBlock<PassResources> pass;

static const uint kShapeSpeck = 0;
static const uint kShapeStreak = 1;
static const uint kShapeSplash = 2;

struct ParticleVertex {
    float4 position : SV_Position;
    float2 corner : TEXCOORD0; // [-1, 1] over the square
    nointerpolation float4 color : TEXCOORD1;
    float view_depth : TEXCOORD2; // m
    nointerpolation uint shape : TEXCOORD3;
    nointerpolation float age : TEXCOORD4;  // of a splash, from 0 to 1
    nointerpolation uint seed : TEXCOORD5; // of a splash
};
