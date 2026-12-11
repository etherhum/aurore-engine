// grass_shadow.vert.slang - ADR-0037 sections 1, 3 and 5 (0038:T005b): the procedural grass
// blades' shadow-caster vertex stage, depth only (no fragment stage, like shadow_depth.vert.slang).
// It reads the same streams as grass.vert.slang (stream 0 the blade strip, stream 1 per instance
// the generated GrassBlade records) and places each vertex exactly as that stage does: on its
// blade (grass_blade_vertex), bent in the scene's wind (wind_bend, fully flexible, the blade's base
// as its origin) and pushed away from the character (grass_push), so a blade's shadow stays
// attached to it. The push constants are the cascade's light view-projection
// (shadow_depth.vert.slang's 64 B).

#include "vegetation_params.slang"
#include "wind.slang"
#include "grass.slang"

[[vk::binding(18, 0)]]
StructuredBuffer<VegetationParams> vegetation_params;

struct PushConstants {
    float4x4 view_projection;
};

[[vk::push_constant]]
PushConstants pc;

[shader("vertex")] float4 main(
    [[vk::location(0)]] float2 inStrip : POSITION, [[vk::location(1)]] float4 inBase : INSTANCE0,
    [[vk::location(2)]] float2 inShape : INSTANCE1, [[vk::location(3)]] uint2 inWords : INSTANCE2)
    : SV_Position {
    const VegetationParams params = vegetation_params[0];
    const float3 base = inBase.xyz;
    float3 world_position =
        grass_blade_vertex(base, inBase.w, inShape.x, inShape.y, inWords.y, inStrip.x, inStrip.y);
    world_position = wind_bend(world_position, base, kGrassFlexibility, params.wind, params.wind_time);
    world_position = grass_push(world_position, base, params);
    return mul(float4(world_position, 1.0), pc.view_projection);
}
