// Terrain chunk vertex stage (ADR-0035 sections 1 and 6, 0037:T002): the continuous-LOD morph
// (CDLOD, Strugar 2009) of a chunk drawn at one level, toward the next coarser level.
//
// Streams (engine/scene_renderer/src/scene_renderer.cpp, the terrain pipelines):
//   binding 0, 16 B per vertex: location 0 = float4 (terrain-local position xyz, the height the
//     vertex takes on the next coarser level), scene_renderer::kTerrainVertexStride;
//   binding 1, 36 B per vertex: location 1 = uv, location 2 = normal (the mesh attribute stream,
//     scene_renderer::kAttributeStride; its tangent is not an input: the terrain fragment stage
//     builds its own frames);
//   binding 2, per instance (scene_renderer::InstanceData, 96 B): locations 3-6 = model columns
//     (a translation only, ADR-0035 section 1), 7 = colour, 8 = entity id, 9 = (flags, reserved)
//     where `reserved` packs the level's morph range (scene_renderer::pack_terrain_morph_range:
//     two half floats, start low, end high).
// The morph factor is 0 closer than the range's start and 1 beyond its end, by the camera's
// distance to the vertex before the morph: a fully morphed vertex lies on the coarser level's
// surface, so neighbouring levels meet without cracks and a level change pops nothing.
//
// SHADOW_DEPTH = 0: the lit stage. Its push constants are the lit mesh pipelines' (the first 96
// bytes of textured_mesh.vert.slang's block: view_projection, the texture and material indices
// the fragment stage reads, camera_position at offset 80) and its output is exactly
// textured_mesh.vert.slang's INSTANCED_TRANSFORM VertexOutput, so textured_mesh.frag.slang shades
// the terrain with the meshes' lighting, shadows, sky ambient and entity id.
// SHADOW_DEPTH = 1: the cascade depth stage. Push constants: the cascade's view_projection, then
// the camera position the morph uses (offset 64), so a caster has the same shape as the drawn
// surface.
//
// mul(vector, matrix) compiles to matrix * vector (see textured_mesh.vert.slang's header).

#ifndef SHADOW_DEPTH
#define SHADOW_DEPTH 0
#endif

#if SHADOW_DEPTH
struct PushConstants {
    float4x4 view_projection;
    float3 camera_position;
};
#else
struct PushConstants {
    float4x4 view_projection;
    uint bindless_texture_index;
    uint material_index;
    float3 camera_position;
};
#endif

[[vk::push_constant]]
PushConstants pc;

// An IEEE half float (finite, as pack_terrain_morph_range writes) decoded with 32-bit operations
// only: f16tof32 makes Slang declare the Float16/Int16 capabilities, which the device does not
// enable.
float half_to_float(uint bits) {
    const uint exponent = (bits >> 10) & 0x1Fu;
    const float mantissa = float(bits & 0x3FFu);
    const float sign = (bits & 0x8000u) != 0u ? -1.0 : 1.0;
    if (exponent == 0u) {
        return sign * mantissa * exp2(-24.0);
    }
    return sign * exp2(float(exponent) - 15.0) * (1.0 + (mantissa / 1024.0));
}

// The instance's model applied to a terrain-local point (a translation, ADR-0035 section 1).
float3 to_world(float3 local_position, float4 column0, float4 column1, float4 column2,
                float4 column3) {
    return (column0.xyz * local_position.x) + (column1.xyz * local_position.y) +
           (column2.xyz * local_position.z) + column3.xyz;
}

// The terrain-local position with the level's morph applied.
float3 morphed_position(float4 position_morph, float3 translation, uint packed_range) {
    const float morph_start = half_to_float(packed_range & 0xFFFFu);
    const float morph_end = half_to_float(packed_range >> 16);
    const float distance_to_camera = length(position_morph.xyz + translation - pc.camera_position);
    const float factor =
        saturate((distance_to_camera - morph_start) / max(morph_end - morph_start, 1e-3));
    return float3(position_morph.x, lerp(position_morph.y, position_morph.w, factor),
                  position_morph.z);
}

#if SHADOW_DEPTH
[shader("vertex")] float4 main(
    [[vk::location(0)]] float4 inPositionMorph : POSITION,
    [[vk::location(3)]] float4 inModelColumn0 : INSTANCE0,
    [[vk::location(4)]] float4 inModelColumn1 : INSTANCE1,
    [[vk::location(5)]] float4 inModelColumn2 : INSTANCE2,
    [[vk::location(6)]] float4 inModelColumn3 : INSTANCE3,
    [[vk::location(9)]] uint2 inFlags : INSTANCEFLAGS) : SV_Position {
    const float3 local_position =
        morphed_position(inPositionMorph, inModelColumn3.xyz, inFlags.y);
    return mul(float4(to_world(local_position, inModelColumn0, inModelColumn1, inModelColumn2,
                               inModelColumn3),
                      1.0),
               pc.view_projection);
}
#else
struct VertexOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float3 world_position : TEXCOORD1;
    float3 world_normal : NORMAL0;
    float4 instance_color : COLOR0;
    nointerpolation uint2 instance_entity : TEXCOORD2;
    nointerpolation uint instance_flags : TEXCOORD3;
    float3 local_position : TEXCOORD4;
};

[shader("vertex")] VertexOutput main(
    [[vk::location(0)]] float4 inPositionMorph : POSITION,
    [[vk::location(1)]] float2 inUV : TEXCOORD0,
    [[vk::location(2)]] float3 inNormal : NORMAL0,
    [[vk::location(3)]] float4 inModelColumn0 : INSTANCE0,
    [[vk::location(4)]] float4 inModelColumn1 : INSTANCE1,
    [[vk::location(5)]] float4 inModelColumn2 : INSTANCE2,
    [[vk::location(6)]] float4 inModelColumn3 : INSTANCE3,
    [[vk::location(7)]] float4 inColor : INSTANCECOLOR,
    [[vk::location(8)]] uint2 inEntity : INSTANCEENTITY,
    [[vk::location(9)]] uint2 inFlags : INSTANCEFLAGS) {
    VertexOutput output;
    // The model is a translation (ADR-0035 section 1): normals stay as they are.
    const float3 world_position =
        to_world(morphed_position(inPositionMorph, inModelColumn3.xyz, inFlags.y), inModelColumn0,
                 inModelColumn1, inModelColumn2, inModelColumn3);
    output.position = mul(float4(world_position, 1.0), pc.view_projection);
    output.uv = inUV;
    output.world_position = world_position;
    output.world_normal = inNormal;
    output.instance_color = inColor;
    output.instance_entity = inEntity;
    output.instance_flags = inFlags.x;
    output.local_position = world_position - inModelColumn3.xyz;
    return output;
}
#endif
