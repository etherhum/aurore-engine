// grass.vert.slang - ADR-0037 sections 1, 5 and 6 (0038:T003b): the procedural grass blades'
// vertex stage, paired with the lit fragment stage (textured_mesh.frag.slang with
// INSTANCED_TRANSFORM = 1, opaque) like the plants. Stream 0 is the blade strip (location 0: the
// height fraction t and the side, scene_renderer::grass_blade_vertices), stream 1 per instance the
// generated blades of the grass buffer (scene_renderer::GrassBlade, 32 B: location 1 the base and
// height, 2 the width and yaw, 3 the normal and variation words).
//
// Each vertex is placed on its blade (grass_blade_vertex), bent in the scene's wind with the
// plants' function (wind.slang, fully flexible, the blade's base as its origin) and pushed away
// from the character (grass_push). The normal faces the viewer across the blade, rounded across
// its width, and leans toward the terrain normal with distance so far grass shades like the ground
// under it; the colour is the record's colour variation of the blade's hash and a darker root.
// The blades carry the vegetation's entity and instance flags. The push constants are the lit
// pipelines' (textured_mesh.vert.slang).

#include "vegetation_params.slang"
#include "wind.slang"
#include "grass.slang"

[[vk::binding(18, 0)]]
StructuredBuffer<VegetationParams> vegetation_params;

struct PushConstants {
    float4x4 view_projection;
    uint bindless_texture_index;
    uint material_index;
    float3 camera_position;
    float3 camera_forward;
    float screen_width;
    float screen_height;
};

[[vk::push_constant]]
PushConstants pc;

// textured_mesh.vert.slang's INSTANCED_TRANSFORM = 1 output.
struct VertexOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float3 world_position : TEXCOORD1;
    float3 world_normal : NORMAL0;
    float4 instance_color : COLOR0;
    nointerpolation uint2 instance_entity : TEXCOORD2;
    nointerpolation uint2 instance_flags : TEXCOORD3;
    float4 world_tangent : TANGENT0;
};

// The colour variation's ends: a drier, yellower blade and a lusher, bluer one.
static const float3 kGrassDryTint = float3(1.25, 1.1, 0.55);
static const float3 kGrassLushTint = float3(0.8, 1.0, 0.9);
// The root's darkening (a cheap occlusion of the blades around it).
static const float kGrassRootShade = 0.45;

[shader("vertex")] VertexOutput main(
    [[vk::location(0)]] float2 inStrip : POSITION, [[vk::location(1)]] float4 inBase : INSTANCE0,
    [[vk::location(2)]] float2 inShape : INSTANCE1, [[vk::location(3)]] uint2 inWords : INSTANCE2) {
    const VegetationParams params = vegetation_params[0];
    const float t = inStrip.x;
    const float side = inStrip.y;
    const float3 base = inBase.xyz;
    const float yaw = inShape.y;

    float3 world_position =
        grass_blade_vertex(base, inBase.w, inShape.x, yaw, inWords.y, t, side);
    world_position = wind_bend(world_position, base, kGrassFlexibility, params.wind, params.wind_time);
    world_position = grass_push(world_position, base, params);

    const float3 forward = float3(cos(yaw), 0.0, sin(yaw));
    const float3 across = float3(-sin(yaw), 0.0, cos(yaw));
    float3 normal = normalize(forward + across * (side * 0.4));
    if (dot(normal, pc.camera_position - world_position) < 0.0) {
        normal = -normal;
    }
    const float distance = length(pc.camera_position - base);
    const float to_ground = 0.35 + 0.55 * saturate(distance / max(params.grass_view.x, 1.0e-3));
    normal = normalize(lerp(normal, grass_unpack_normal(inWords.x), to_ground));

    const float hue = float((inWords.y >> 8u) & 0xFFu) / 255.0;
    const float3 end_tint = hue > 0.5 ? kGrassDryTint : kGrassLushTint;
    const float3 tint = lerp(float3(1.0, 1.0, 1.0), end_tint, params.grass_view.z * abs(hue * 2.0 - 1.0));
    const float shade = lerp(kGrassRootShade, 1.0, t);

    VertexOutput output;
    output.position = mul(float4(world_position, 1.0), pc.view_projection);
    output.uv = float2(side * 0.5 + 0.5, 1.0 - t);
    output.world_position = world_position;
    output.world_normal = normal;
    output.instance_color = float4(tint * shade, 1.0);
    output.instance_entity = uint2(params.entity_index, params.entity_generation);
    output.instance_flags = uint2(params.instance_flags, 0u);
    output.world_tangent = float4(0.0, 0.0, 0.0, 1.0);
    return output;
}
