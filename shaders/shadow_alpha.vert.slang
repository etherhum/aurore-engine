// Alpha-tested shadow caster, vertex stage (0038:T001, ADR-0037 section 2). The same transform as
// shadow_depth.vert.slang's INSTANCED_TRANSFORM = 1 permutation (stream 0 position, stream 2's
// model columns at locations 3-6), plus the UV of stream 1 (location 1) for the fragment stage's
// alpha test. The push constant starts with the cascade's light view-projection, like
// shadow_depth.vert.slang; the material and texture indices after it are read by
// shadow_alpha.frag.slang (scene_renderer.cpp's ShadowAlphaPushConstants).

// FOLIAGE (0038:T003a): 1 (compiled as foliage_shadow_alpha.vert.slang) bends a culled plant's
// vertices exactly as textured_mesh.vert.slang's FOLIAGE permutation (wind.slang), reading the
// foliage word of the instance stream (location 9 y).
#ifndef FOLIAGE
#define FOLIAGE 0
#endif

#if FOLIAGE
#include "vegetation_params.slang"
#include "wind.slang"

[[vk::binding(18, 0)]]
StructuredBuffer<VegetationParams> vegetation_params;
#endif

struct PushConstants {
    float4x4 view_projection;
    uint material_index;
    uint bindless_texture_index;
};

[[vk::push_constant]]
PushConstants pc;

struct VertexOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

[shader("vertex")] VertexOutput main(
    [[vk::location(0)]] float3 inPosition : POSITION,
    [[vk::location(1)]] float2 inUV : TEXCOORD0,
    [[vk::location(3)]] float4 inModelColumn0 : INSTANCE0,
    [[vk::location(4)]] float4 inModelColumn1 : INSTANCE1,
    [[vk::location(5)]] float4 inModelColumn2 : INSTANCE2,
    [[vk::location(6)]] float4 inModelColumn3 : INSTANCE3
#if FOLIAGE
    , [[vk::location(9)]] uint2 inFlags : INSTANCEFLAGS
#endif
    ) {
    float3 world_position = inModelColumn0.xyz * inPosition.x + inModelColumn1.xyz * inPosition.y +
                            inModelColumn2.xyz * inPosition.z + inModelColumn3.xyz;
#if FOLIAGE
    const VegetationParams vegetation = vegetation_params[0];
    world_position = wind_bend(world_position, inModelColumn3.xyz, foliage_flexibility(inFlags.y),
                               vegetation.wind, vegetation.wind_time);
#endif
    VertexOutput output;
    output.position = mul(float4(world_position, 1.0), pc.view_projection);
    output.uv = inUV;
    return output;
}
