// leaves.vert.slang - one curved leaf for each slot (ADR-0056 Decision 5). No vertex stream but the
// slots, one per instance (Leaf of layouts/leaves.slang); the vertex index gives the cross-section
// and the side. The push constants are the lit pipelines'.
import layouts.frame;
#include "leaves.slang"

[[vk::push_constant]]
LitPushConstants pc;

// Of each cross-section: its place along the leaf, and half its width as part of the length. The
// first two are the stalk.
static const float2 kSections[kLeafSections] = {
    float2(0.0, 0.012), float2(0.16, 0.014), float2(0.27, 0.17), float2(0.42, 0.27),
    float2(0.6, 0.25),  float2(0.8, 0.13),   float2(1.0, 0.0),
};

float3 turned(float4 q, float3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

[shader("vertex")] LeafVertex main(uint vertex_id : SV_VulkanVertexID,
                                   [[vk::location(0)]] float4 place : INSTANCE0,
                                   [[vk::location(1)]] float4 rotation : INSTANCE1,
                                   [[vk::location(2)]] float3 color : INSTANCE2,
                                   [[vk::location(3)]] uint2 words : INSTANCE3) {
    const uint seed = words.x;
    const float2 section = kSections[vertex_id / 3];
    const float side = float(vertex_id % 3) - 1.0;
    const float2 chance = float2(float(seed & 0xFFFFu), float(seed >> 16u)) / 65535.0;
    // Both ends curl up and the halves fold along the midrib, so that a lying leaf stands on its
    // middle.
    const float curl = lerp(0.15, 0.7, chance.x);
    const float fold = lerp(0.1, 0.5, chance.y);
    const float along = section.x - 0.5;
    const float across = side * section.y * lerp(0.85, 1.15, chance.x);
    const float3 local = float3(along, across, curl * along * along + fold * abs(across));
    const float3 normal = normalize(float3(-2.0 * curl * along, -fold * side, 1.0));

    LeafVertex output;
    output.world_position = place.xyz + turned(rotation, local * place.w);
    output.position = mul(float4(output.world_position, 1.0), pc.view_projection);
    output.place = float2(section.x, side);
    output.world_normal = turned(rotation, normal);
    output.color = color;
    return output;
}
